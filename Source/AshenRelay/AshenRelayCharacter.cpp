// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayCharacter.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerState.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "AshenRelay.h"
#include "AshenRelayPlayerState.h"
#include "AshenRelayAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AshenRelayGameplayTags.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayProbeTarget.h"
#include "AshenRelayGameMode.h"
#include "AshenRelayGameState.h"
#include "AshenRelayEnemy.h"
#include "AshenRelayBoss.h"
#include "AshenRelaySfx.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "TimerManager.h"
#include "AbilitySystemGlobals.h"
#include "Engine/OverlapResult.h"
#include "CollisionShape.h"
#include "GameFramework/RootMotionSource.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName DodgeSourceName(TEXT("AshenDodge"));
	constexpr double SwingDuration = 0.55;
	constexpr double BufferOpen = 0.16;
	constexpr uint8 LastStep = 3;
}

AAshenRelayCharacter::AAshenRelayCharacter()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> First(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Second(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Third(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Hit(TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_01"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SkillNova(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SkillLance(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SkillMend(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SkillFlare(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03"));
	AttackClips = { First.Object, Second.Object, Third.Object };
	HitClip = Hit.Object;
	SkillClips = { SkillNova.Object, SkillLance.Object, SkillMend.Object, SkillFlare.Object, First.Object, Third.Object };
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SkillFxMesh(TEXT("/Engine/BasicShapes/Cube"));
	SkillFx = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SkillFx"));
	SkillFx->SetupAttachment(GetRootComponent());
	SkillFx->SetRelativeLocation(FVector(0.f, 0.f, -92.f));
	SkillFx->SetStaticMesh(SkillFxMesh.Object);
	SkillFx->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkillFx->SetCanEverAffectNavigation(false);
	SkillFx->SetCastShadow(false);
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
		
	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f;
	CameraBoom->bUsePawnControlRotation = true;

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// Note: The skeletal mesh and anim blueprint references on the Mesh component (inherited from Character) 
	// are set in the derived blueprint asset named ThirdPersonCharacter (to avoid direct content references in C++)
}

UAbilitySystemComponent* AAshenRelayCharacter::GetAbilitySystemComponent() const
{
	// Forward to the player's persistent ASC. Before the PlayerState arrives (early BeginPlay / a lookup while
	// the client has not received its PlayerState) this returns null; callers must treat null as "not ready".
	const AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>();
	return RelayPlayerState ? RelayPlayerState->GetAbilitySystemComponent() : nullptr;
}

void AAshenRelayCharacter::ApplyDeadState(bool bDead)
{
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (bDead)
		{
			ReleaseCameraLock();
			CloseAttackWindow();
			Movement->RemoveRootMotionSource(DodgeSourceName);
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
		else if (Movement->MovementMode == MOVE_None)
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][ApplyDeadState] World=%s Pawn=%s LocalRole=%s Dead=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), bDead ? 1 : 0);
}

void AAshenRelayCharacter::TryBindAbilitySystem()
{
	if (AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>())
	{
		// PlayerState::BindAbilitySystemToAvatar validates that this pawn carries that PlayerState, calls
		// InitAbilityActorInfo(PlayerState, this) only when the binding changed, and grants starter abilities once.
		RelayPlayerState->BindAbilitySystemToAvatar(this);
		// Late replication or a reconnect during the death delay can bind a new pawn to a dead state.
		if (RelayPlayerState->IsDead())
		{
			ApplyDeadState(true);
		}
	}
}

void AAshenRelayCharacter::BeginPlay()
{
	Super::BeginPlay();

	// At this point the server pawn is spawned but not yet possessed (BeginPlay runs inside SpawnActor,
	// before GameMode::RestartPlayer calls Possess). Clients see this when the replicated pawn first appears.
	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][BeginPlay] World=%s Pawn=%s LocalRole=%s Controller=%s PlayerId=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()),
		*GetNameSafe(GetController()), CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE);
}

void AAshenRelayCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// Server only. APawn::PossessedBy has already set Controller and copied Controller->PlayerState onto the pawn.
	const APlayerState* PossessedPlayerState = GetPlayerState();
	const AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(PossessedPlayerState);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][PossessedBy] World=%s Pawn=%s Controller=%s PlayerId=%d PlayerSlot=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(NewController),
		PossessedPlayerState ? PossessedPlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*UEnum::GetValueAsString(GetLocalRole()));

	// Server-side binding: Super has already set this pawn's Controller and copied Controller->PlayerState.
	TryBindAbilitySystem();
}

void AAshenRelayCharacter::UnPossessed()
{
	CloseAttackWindow();
	ReleaseCameraLock();
	// Old binding is cleared in APawn::UnPossessed. Capture the identity first for the log.
	const AController* OldController = GetController();
	APlayerState* OldPlayerState = GetPlayerState<APlayerState>();

	Super::UnPossessed();

	// The Pawn loses its PlayerState reference in Super, so use the captured pointer. The PlayerState only clears
	// its ASC avatar if it still points at this pawn; a newer pawn's binding is never touched.
	if (AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(OldPlayerState))
	{
		RelayPlayerState->UnbindAbilitySystemAvatar(this);
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][UnPossessed] World=%s Pawn=%s OldController=%s PlayerId=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(OldController),
		OldPlayerState ? OldPlayerState->GetPlayerId() : INDEX_NONE, *UEnum::GetValueAsString(GetLocalRole()));
}

void AAshenRelayCharacter::OnRep_Controller()
{
	Super::OnRep_Controller();

	// Owning client: Controller arrives via replication (autonomous proxy). Simulated proxies on other clients
	// do not receive a Controller here; they only see the replicated Pawn and PlayerState.
	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][OnRep_Controller] World=%s Pawn=%s LocalRole=%s Controller=%s IsLocallyControlled=%d PlayerId=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()),
		*GetNameSafe(GetController()), IsLocallyControlled() ? 1 : 0,
		CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE);

	// If PlayerState arrived before Controller, this is the first moment both references exist on the owning client.
	TryBindAbilitySystem();
}

void AAshenRelayCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	// Runs on clients when the Pawn learns which PlayerState owns it. This is the client-side counterpart
	// of the server's PossessedBy and is what links a replicated pawn to its stable PlayerId/PlayerSlot.
	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	const AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][OnRep_PlayerState] World=%s Pawn=%s LocalRole=%s Controller=%s IsLocallyControlled=%d PlayerId=%d PlayerSlot=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()),
		*GetNameSafe(GetController()), IsLocallyControlled() ? 1 : 0,
		CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE);

	// Client-side binding (the review's required hook): Super has already copied PlayerState onto the pawn.
	TryBindAbilitySystem();
}

void AAshenRelayCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseAttackWindow();
	// Safety net for a pawn destroyed without UnPossessed (e.g. PIE shutdown or a future direct Destroy):
	// clear the ASC avatar only if it still points at this pawn.
	if (AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>())
	{
		RelayPlayerState->UnbindAbilitySystemAvatar(this);
	}

	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][EndPlay] World=%s Pawn=%s LocalRole=%s Controller=%s PlayerId=%d Reason=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()),
		*GetNameSafe(GetController()), CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE,
		*UEnum::GetValueAsString(EndPlayReason));

	Super::EndPlay(EndPlayReason);
}

void AAshenRelayCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &AAshenRelayCharacter::RequestDodge);
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AAshenRelayCharacter::RequestBasicAttack);
	PlayerInputComponent->BindKey(EKeys::E, IE_Pressed, this, &AAshenRelayCharacter::RequestSkill);
	PlayerInputComponent->BindKey(EKeys::Q, IE_Pressed, this, &AAshenRelayCharacter::RequestSkill2);
	PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &AAshenRelayCharacter::RequestUltimate);
	PlayerInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &AAshenRelayCharacter::ToggleLock);
	PlayerInputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AAshenRelayCharacter::CycleLock);
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AAshenRelayCharacter::Move);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AAshenRelayCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AAshenRelayCharacter::Look);
	}
	else
	{
		UE_LOG(LogAshenRelay, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void AAshenRelayCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	// route the input
	DoMove(MovementVector.X, MovementVector.Y);
}

void AAshenRelayCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void AAshenRelayCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void AAshenRelayCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() && !LockTarget.IsValid())
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AAshenRelayCharacter::DoJumpStart()
{
	// signal the character to jump
	Jump();
}

void AAshenRelayCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
}

void AAshenRelayCharacter::RequestDodge()
{
	if (!IsLocallyControlled() || !GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}
	FVector Direction = GetPendingMovementInputVector();
	if (Direction.IsNearlyZero())
	{
		Direction = GetLastMovementInputVector();
	}
	ServerDodge(Direction.IsNearlyZero() ? GetActorForwardVector() : Direction.GetSafeNormal2D());
}

bool AAshenRelayCharacter::CanPerformGroundAction() const
{
	const auto* State = GetPlayerState<AAshenRelayPlayerState>();
	const auto* ASC = GetAbilitySystemComponent();
	const auto* GS = GetWorld()->GetGameState<AAshenRelayGameState>();
	return HasAuthority() && (!GS || GS->ReadLobby().Result == ERelayResult::None) && Controller && State && !State->IsDead() && ASC && ASC->GetAvatarActor() == this
		&& GetCharacterMovement()->IsMovingOnGround()
		&& !ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead)
		&& !ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Downed)
		&& !ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Control_Stunned);
}

void AAshenRelayCharacter::ServerDodge_Implementation(FVector_NetQuantizeNormal Direction)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextDodgeTime || !CanPerformGroundAction() || Direction.ContainsNaN() || Direction.SizeSquared2D() < 0.01)
	{
		return;
	}
	CloseAttackWindow();
	NextDodgeTime = Now + 0.8;
	const FVector Horizontal = Direction.GetSafeNormal2D();
	StartDodge(Horizontal);
	if (!IsLocallyControlled())
	{
		ClientStartDodge(Horizontal);
	}
}

void AAshenRelayCharacter::ClientStartDodge_Implementation(FVector_NetQuantizeNormal Direction)
{
	if (IsLocallyControlled() && GetCharacterMovement()->MovementMode != MOVE_None
		&& !GetCharacterMovement()->GetRootMotionSource(DodgeSourceName).IsValid())
	{
		StartDodge(Direction.GetSafeNormal2D());
	}
}

void AAshenRelayCharacter::StartDodge(const FVector& Direction)
{
	// CharacterMovement handles collision, simulated proxies and owner corrections.
	auto Force = MakeShared<FRootMotionSource_ConstantForce>();
	Force->InstanceName = DodgeSourceName;
	Force->Priority = 500;
	Force->AccumulateMode = ERootMotionAccumulateMode::Override;
	Force->Force = Direction * 1400.f;
	Force->Duration = 0.2f;
	Force->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Force->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Force->FinishVelocityParams.ClampVelocity = GetCharacterMovement()->MaxWalkSpeed;
	GetCharacterMovement()->ApplyRootMotionSource(Force);
}

bool AAshenRelayCharacter::IsLockCandidate(const APawn* Candidate) const
{
	if (!IsValid(Candidate) || Candidate == this || Candidate->IsActorBeingDestroyed()
		|| GetSquaredDistanceTo(Candidate) > FMath::Square(2000.f))
	{
		return false;
	}
	const auto* State = Candidate->GetPlayerState<AAshenRelayPlayerState>();
	return State ? !State->IsDead() : Candidate->ActorHasTag(TEXT("Lockable"));
}

void AAshenRelayCharacter::RequestBasicAttack()
{
	if (IsLocallyControlled())
	{
		ServerBasicAttack();
	}
}

void AAshenRelayCharacter::RequestSkill()
{
	if (IsLocallyControlled())
	{
		ServerSkill();
	}
}

void AAshenRelayCharacter::ServerSkill_Implementation()
{
	if (!CanPerformGroundAction() || GetCharacterMovement()->GetRootMotionSource(DodgeSourceName).IsValid())
	{
		return;
	}
	auto* State = GetPlayerState<AAshenRelayPlayerState>();
	if (!State || !State->IsSkillReady())
	{
		// Rejected before touching the current combo: cooldown, insufficient stamina or dead.
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][ServerSkill][Rejected] Pawn=%s PlayerId=%d PlayerSlot=%d Stamina=%.1f Cooldown=%.2f Ready=0"),
			*GetName(), State ? State->GetPlayerId() : INDEX_NONE, State ? State->GetPlayerSlot() : INDEX_NONE,
			State ? State->GetStaminaValue() : 0.f, State ? State->GetSkillCooldownRemaining() : 0.f);
		return;
	}
	// A committed skill cancels an in-flight melee swing first; the GAS ability then consumes stamina and cooldown.
	CloseAttackWindow();
	State->TryActivateSkillForServer();
}

void AAshenRelayCharacter::RequestSkill2()
{
	if (IsLocallyControlled())
	{
		ServerSkill2();
	}
}

void AAshenRelayCharacter::ServerSkill2_Implementation()
{
	if (!CanPerformGroundAction() || GetCharacterMovement()->GetRootMotionSource(DodgeSourceName).IsValid())
	{
		return;
	}
	auto* State = GetPlayerState<AAshenRelayPlayerState>();
	if (!State || !State->IsSecondSkillReady())
	{
		// Rejected before touching the current combo: cooldown, insufficient stamina or dead.
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][ServerSkill2][Rejected] Pawn=%s PlayerId=%d PlayerSlot=%d Stamina=%.1f Cooldown=%.2f Ready=0"),
			*GetName(), State ? State->GetPlayerId() : INDEX_NONE, State ? State->GetPlayerSlot() : INDEX_NONE,
			State ? State->GetStaminaValue() : 0.f, State ? State->GetSecondSkillCooldownRemaining() : 0.f);
		return;
	}
	// A committed skill cancels an in-flight melee swing first; the GAS ability then consumes stamina and cooldown.
	CloseAttackWindow();
	State->TryActivateSecondSkillForServer();
}

void AAshenRelayCharacter::RequestUltimate()
{
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][RequestUltimate] Pawn=%s World=%s Local=%d NetMode=%d Controller=%s"),
		*GetName(), *GetPathNameSafe(GetWorld()), IsLocallyControlled() ? 1 : 0, int32(GetNetMode()), *GetNameSafe(Controller));
	if (IsLocallyControlled())
	{
		ServerUltimate();
	}
}

void AAshenRelayCharacter::ServerUltimate_Implementation()
{
	const bool bCanAct = CanPerformGroundAction();
	const bool bDodging = GetCharacterMovement()->GetRootMotionSource(DodgeSourceName).IsValid();
	const auto* LogState = GetPlayerState<AAshenRelayPlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][ServerUltimate] Pawn=%s World=%s CanAct=%d Dodging=%d Ready=%d EmberEnergy=%.1f Cooldown=%.2f"),
		*GetName(), *GetPathNameSafe(GetWorld()), bCanAct ? 1 : 0, bDodging ? 1 : 0,
		LogState && LogState->IsUltimateReady() ? 1 : 0, LogState ? LogState->GetEmberEnergyValue() : 0.f, LogState ? LogState->GetUltimateCooldownRemaining() : 0.f);
	if (!bCanAct || bDodging)
	{
		return;
	}
	auto* State = GetPlayerState<AAshenRelayPlayerState>();
	if (!State || !State->IsUltimateReady())
	{
		// D12-09: rejected before touching the current combo: less than 100 Ember Energy, cooldown or dead.
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][ServerUltimate][Rejected] Pawn=%s PlayerId=%d PlayerSlot=%d EmberEnergy=%.1f Cooldown=%.2f Ready=0"),
			*GetName(), State ? State->GetPlayerId() : INDEX_NONE, State ? State->GetPlayerSlot() : INDEX_NONE,
			State ? State->GetEmberEnergyValue() : 0.f, State ? State->GetUltimateCooldownRemaining() : 0.f);
		return;
	}
	CloseAttackWindow();
	State->TryActivateUltimateForServer();
}

void AAshenRelayCharacter::MulticastSkill_Implementation(uint8 Kind)
{
	// Cosmetic only: authoritative worlds (including a PIE listen-server and a dedicated server) skip the
	// cue; owning clients and simulated proxies play it once.
	if (HasAuthority())
	{
		return;
	}
	PlaySkillCue(Kind);
}

void AAshenRelayCharacter::PlaySkillCue(uint8 Kind)
{
	if (Kind > 5)
	{
		return;
	}
	++PlayedSkills;
	if (Kind >= 2 && Kind <= 3)
	{
		++PlayedSkill2;
	}
	else if (Kind >= 4)
	{
		++PlayedUltimates;
	}
	BuildSkillFx(Kind);
	UAnimSequence* Clip = SkillClips.IsValidIndex(Kind) ? SkillClips[Kind].Get() : nullptr;
	PlayCombatClip(Clip, false);
	const EAshenRelaySfxKind Sfx = static_cast<EAshenRelaySfxKind>(int32(EAshenRelaySfxKind::EmberNova) + int32(Kind));
	if (FAshenRelaySfx::Play(this, Sfx))
	{
		++PlayedSfx;
		LastSfxKind = int32(Sfx);
	}
	if (Kind >= 4)
	{
		TriggerCameraShake(0.9f, 0.5f);
	}
}

void AAshenRelayCharacter::BuildSkillFx(uint8 Kind)
{
	if (!SkillFx)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	LastSkillFxKind = int32(Kind);
	SkillFx->ClearInstances();
	if (Kind == 0)
	{
		// Ember Nova: ring matching the 340 cm damage radius.
		constexpr int32 Count = 48;
		constexpr float Radius = 340.f;
		const float Arc = 2.f * PI * Radius / Count;
		SkillFx->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(1.0, 0.42, 0.08));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FRotator Rotation(0.f, 360.f * Index / Count, 0.f);
			SkillFx->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius, FVector(0.075, Arc * 0.0095, 0.025)));
		}
	}
	else if (Kind == 1)
	{
		// Cinder Lance: forward lane matching the 620 cm range and 180 cm width.
		constexpr int32 Count = 22;
		constexpr float Range = 620.f;
		const float Length = Range / Count;
		SkillFx->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(0.15, 0.72, 1.0));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector Location(Length * (Index + 0.5f), 0.f, 0.f);
			SkillFx->AddInstance(FTransform(FRotator::ZeroRotator, Location, FVector(Length / 100.f * 0.9f, 0.9f, 0.03)));
		}
	}
	else if (Kind == 2)
	{
		// Ember Mend: green/gold ring matching the 520 cm heal radius.
		constexpr int32 Count = 56;
		constexpr float Radius = 520.f;
		const float Arc = 2.f * PI * Radius / Count;
		SkillFx->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(0.3, 1.0, 0.45));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FRotator Rotation(0.f, 360.f * Index / Count, 0.f);
			SkillFx->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius, FVector(0.075, Arc * 0.0095, 0.025)));
		}
	}
	else if (Kind == 3)
	{
		// Cinder Flare: orange forward cone outline matching 520 cm range and +-70 degrees.
		constexpr float Radius = 520.f;
		constexpr float HalfAngle = 70.f;
		constexpr int32 ArcCount = 32;
		SkillFx->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(1.0, 0.36, 0.05));
		for (int32 Index = 0; Index < ArcCount; ++Index)
		{
			const float Angle = -HalfAngle + (2.f * HalfAngle) * (Index + 0.5f) / ArcCount;
			const FRotator Rotation(0.f, Angle, 0.f);
			const float Arc = 2.f * PI * Radius * (2.f * HalfAngle / 360.f) / ArcCount;
			SkillFx->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius, FVector(0.075, Arc * 0.0095, 0.03)));
		}
		for (int32 Spoke = 0; Spoke < 5; ++Spoke)
		{
			const float Angle = -HalfAngle + (2.f * HalfAngle) * Spoke / 4.f;
			const FRotator Rotation(0.f, Angle, 0.f);
			SkillFx->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius * 0.5f,
				FVector(Radius / 100.f * 0.95f, 0.08f, 0.03f)));
		}
	}
	else if (Kind == 4)
	{
		// D11-02 Ember Requiem: outer green ally radius (700 cm) plus inner amber enemy radius (500 cm).
		const auto AddRing = [this](float Radius, int32 Count)
		{
			const float Arc = 2.f * PI * Radius / Count;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FRotator Rotation(0.f, 360.f * Index / Count, 0.f);
				SkillFx->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius, FVector(0.075, Arc * 0.0095, 0.03)));
			}
		};
		SkillFx->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(0.3, 1.0, 0.45));
		AddRing(700.f, 64);
		SkillFx->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(1.0, 0.72, 0.12));
		AddRing(500.f, 48);
	}
	else if (Kind == 5)
	{
		// D11-02 Cinder Cataclysm: crimson forward cone outline matching 700 cm range and +-80 degrees.
		constexpr float Radius = 700.f;
		constexpr float HalfAngle = 80.f;
		constexpr int32 ArcCount = 40;
		SkillFx->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(1.0, 0.12, 0.04));
		for (int32 Index = 0; Index < ArcCount; ++Index)
		{
			const float Angle = -HalfAngle + (2.f * HalfAngle) * (Index + 0.5f) / ArcCount;
			const FRotator Rotation(0.f, Angle, 0.f);
			const float Arc = 2.f * PI * Radius * (2.f * HalfAngle / 360.f) / ArcCount;
			SkillFx->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius, FVector(0.075, Arc * 0.0095, 0.035)));
		}
		for (int32 Spoke = 0; Spoke < 6; ++Spoke)
		{
			const float Angle = -HalfAngle + (2.f * HalfAngle) * Spoke / 5.f;
			const FRotator Rotation(0.f, Angle, 0.f);
			SkillFx->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius * 0.5f,
				FVector(Radius / 100.f * 0.95f, 0.09f, 0.035f)));
		}
	}
	SkillFxUntil = World->GetTimeSeconds() + 0.35;
}

int32 AAshenRelayCharacter::GetProbeSkillFxInstances() const
{
	return SkillFx ? SkillFx->GetInstanceCount() : 0;
}

void AAshenRelayCharacter::ServerBasicAttack_Implementation()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!CanPerformGroundAction()
		|| GetCharacterMovement()->GetRootMotionSource(DodgeSourceName).IsValid())
	{
		return;
	}
	if (ComboStep && Now < NextAttackTime)
	{
		if (ComboStep < LastStep && Now - SwingStart >= BufferOpen)
		{
			bBufferedAttack = true;
		}
		return;
	}
	if (Now < NextAttackTime) return;
	// A request can arrive just before the tick that resolves a queued follow-up.
	if (ComboStep && bBufferedAttack) return;
	CloseAttackWindow();
	BeginSwing(1);
}

void AAshenRelayCharacter::BeginSwing(uint8 Step)
{
	if (Step == 1)
	{
		ComboASC = GetAbilitySystemComponent();
		ComboASC->AddLooseGameplayTag(AshenRelayGameplayTags::State_Combo);
	}
	SwingTargets.Reset();
	bBufferedAttack = false;
	ComboStep = Step;
	SwingStart = GetWorld()->GetTimeSeconds();
	NextAttackTime = SwingStart + SwingDuration;
	++SwingId;
	MulticastSwing(Step);
	UE_LOG(LogAshenRelay, Log, TEXT("BasicAttack Begin Pawn=%s Swing=%u Step=%d ServerTime=%.3f"), *GetName(), SwingId, Step, SwingStart);
}

void AAshenRelayCharacter::CloseAttackWindow()
{
	if (!ComboStep) return;
	ComboStep = 0;
	bBufferedAttack = false;
	SwingStart = -1.0;
	SwingTargets.Reset();
	if (ComboASC.IsValid())
	{
		ComboASC->RemoveLooseGameplayTag(AshenRelayGameplayTags::State_Combo);
	}
	ComboASC.Reset();
	MulticastSwing(0);
}

void AAshenRelayCharacter::ReactToDamage()
{
	if (HasAuthority())
	{
		CloseAttackWindow();
		NextAttackTime = FMath::Max(NextAttackTime, GetWorld()->GetTimeSeconds() + 0.25);
	}
	PlayCombatClip(HitClip.Get(), true);
	if (FAshenRelaySfx::Play(this, EAshenRelaySfxKind::PlayerHit))
	{
		++PlayedSfx;
		LastSfxKind = int32(EAshenRelaySfxKind::PlayerHit);
	}
	TriggerCameraShake(0.55f, 0.35f);
}

void AAshenRelayCharacter::TriggerCameraShake(float Strength, float Duration)
{
	if (!IsLocallyControlled() || GetNetMode() == NM_DedicatedServer || Strength <= 0.f || Duration <= 0.f)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	ShakeStart = Now;
	ShakeEnd = Now + Duration;
	ShakeDuration = Duration;
	ShakeStrength = Strength;
	PeakShake = Strength;
	++ShakeCount;
}

void AAshenRelayCharacter::UpdateCameraShake()
{
	UWorld* World = GetWorld();
	if (!World || !FollowCamera)
	{
		return;
	}
	if (!IsLocallyControlled())
	{
		CurrentShake = 0.f;
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (ShakeStart >= 0.0 && Now < ShakeEnd)
	{
		const float Remaining = float(1.0 - (Now - ShakeStart) / ShakeDuration);
		CurrentShake = ShakeStrength * Remaining * Remaining;
		const float Phase = float(Now - ShakeStart) * 48.f;
		FollowCamera->SetRelativeLocation(FVector(0.f, 0.f, FMath::Sin(Phase * 1.7f) * CurrentShake * 9.f));
		FollowCamera->SetRelativeRotation(FRotator(FMath::Sin(Phase * 1.3f) * CurrentShake * 2.2f, 0.f, FMath::Sin(Phase) * CurrentShake * 2.8f));
	}
	else if (ShakeStart >= 0.0)
	{
		ShakeStart = -1.0;
		CurrentShake = 0.f;
		FollowCamera->SetRelativeLocation(FVector::ZeroVector);
		FollowCamera->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void AAshenRelayCharacter::MulticastSwing_Implementation(uint8 Step)
{
	// A late stop from the attack channel must not cut off a newer hit reaction.
	if (!Step && bPlayingHit) return;
	PlayCombatClip(AttackClips.IsValidIndex(Step - 1) ? AttackClips[Step - 1].Get() : nullptr, false);
	if (Step > 0 && FAshenRelaySfx::Play(this, EAshenRelaySfxKind::PlayerSwing))
	{
		++PlayedSfx;
		LastSfxKind = int32(EAshenRelaySfxKind::PlayerSwing);
	}
}

void AAshenRelayCharacter::PlayCombatClip(UAnimSequence* Clip, bool bHit)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	if (!Anim) return;
	bPlayingHit = bHit;
	if (CombatMontage.IsValid())
	{
		Anim->Montage_Stop(0.06f, CombatMontage.Get());
		CombatMontage.Reset();
	}
	if (!Clip) return;
	const float Rate = Clip->GetPlayLength() / (bHit ? 0.35f : float(SwingDuration));
	CombatMontage = Anim->PlaySlotAnimationAsDynamicMontage(Clip, TEXT("DefaultSlot"), 0.05f, 0.08f, Rate);
	if (CombatMontage.IsValid())
	{
		if (bHit) ++PlayedHits;
		else ++PlayedAttacks;
	}
}

void AAshenRelayCharacter::UpdateAttackWindow()
{
	UWorld* World = GetWorld();
	const double Elapsed = World->GetTimeSeconds() - SwingStart;
	if (!CanPerformGroundAction())
	{
		CloseAttackWindow();
		return;
	}
	if (Elapsed >= SwingDuration)
	{
		if (bBufferedAttack && ComboStep < LastStep) BeginSwing(ComboStep + 1);
		else CloseAttackWindow();
		return;
	}
	if (Elapsed < 0.12 || Elapsed >= 0.32)
	{
		return;
	}

	const FVector Origin = GetActorLocation();
	const FVector Forward = GetActorForwardVector();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AshenBasicAttack), false, this);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Origin + Forward * 100.f, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(90.f), Query);

	UAbilitySystemComponent* Source = GetAbilitySystemComponent();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		APawn* Target = Cast<APawn>(Overlap.GetActor());
		if (!IsValid(Target) || Target == this || Target->IsPlayerControlled() || Target->GetPlayerState<AAshenRelayPlayerState>()
			|| !Target->ActorHasTag(TEXT("MeleeTarget"))
			|| FVector::DotProduct(Target->GetActorLocation() - Origin, Forward) <= 0.0)
		{
			continue;
		}
		auto* Victim = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		const TWeakObjectPtr<UAbilitySystemComponent> Key(Victim);
		if (!IsValid(Victim) || Victim == Source || Victim->GetAvatarActor() != Target || SwingTargets.Contains(Key)
			|| Cast<AAshenRelayPlayerState>(Victim->GetOwnerActor())
			|| Victim->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead))
		{
			continue;
		}
		FHitResult Block;
		if (World->LineTraceSingleByChannel(Block, Origin, Target->GetActorLocation(), ECC_Visibility, Query)
			&& Block.GetActor() != Target)
		{
			continue;
		}
		// Reserve before GAS callbacks, including blocked or immune hits.
		SwingTargets.Add(Key);
		float Damage = ComboStep == LastStep ? 30.f : 20.f;
		if (const AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target))
		{
			Damage *= Enemy->GetIncomingDamageMultiplier();
		}
		const bool bDamaged = UAshenRelayCombatStatics::ApplyDamage(Source, Victim, Damage, EAshenRelayHitFeedbackKind::PlayerBasic);
		// D12-09: a landed basic attack charges Ember Energy (skills and Ember Echo charge in their own paths).
		if (bDamaged)
		{
			UAshenRelayCombatStatics::AddEmberEnergy(Source, 10.f);
		}
		UE_LOG(LogAshenRelay, Log, TEXT("BasicAttack Pawn=%s Swing=%u Target=%s Elapsed=%.3f Damaged=%d EmberEnergy=%.1f"),
			*GetName(), SwingId, *GetNameSafe(Target), Elapsed, bDamaged ? 1 : 0,
			UAshenRelayCombatStatics::GetAttributeSet(Source) ? UAshenRelayCombatStatics::GetAttributeSet(Source)->GetEmberEnergy() : 0.f);
		if (SwingStart < 0.0 || !CanPerformGroundAction())
		{
			CloseAttackWindow();
			return;
		}
	}
}

void AAshenRelayCharacter::ReleaseCameraLock()
{
	LockTarget.Reset();
	if (bCameraLocked)
	{
		CameraBoom->SetUsingAbsoluteRotation(bSavedAbsoluteRotation);
		CameraBoom->SetRelativeRotation(SavedBoomRotation);
		CameraBoom->bUsePawnControlRotation = bSavedUseControlRotation;
		bCameraLocked = false;
	}
}

void AAshenRelayCharacter::ToggleLock()
{
	if (LockTarget.IsValid())
	{
		ReleaseCameraLock();
	}
	else
	{
		CycleLock();
	}
}

void AAshenRelayCharacter::CycleLock()
{
	const auto* State = GetPlayerState<AAshenRelayPlayerState>();
	if (!IsLocallyControlled() || !State || State->IsDead())
	{
		return;
	}
	// D02-01: Lockable non-player targets (enemies, probe targets) take priority; living teammates are only
	// a fallback when no such target is in range. Camera lock still stays local to the owning client.
	TArray<APawn*> EnemyCandidates;
	TArray<APawn*> TeammateCandidates;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (!IsLockCandidate(*It))
		{
			continue;
		}
		if (It->GetPlayerState<AAshenRelayPlayerState>() != nullptr)
		{
			TeammateCandidates.Add(*It);
		}
		else
		{
			EnemyCandidates.Add(*It);
		}
	}
	TArray<APawn*>& Candidates = EnemyCandidates.IsEmpty() ? TeammateCandidates : EnemyCandidates;
	if (Candidates.IsEmpty())
	{
		ReleaseCameraLock();
		return;
	}
	Candidates.Sort([this](const APawn& A, const APawn& B)
	{
		const double DA = GetSquaredDistanceTo(&A);
		const double DB = GetSquaredDistanceTo(&B);
		return DA == DB ? A.GetUniqueID() < B.GetUniqueID() : DA < DB;
	});
	const int32 Index = Candidates.IndexOfByKey(LockTarget.Get());
	if (!bCameraLocked)
	{
		// Keep the movement input basis and networked control rotation untouched.
		const FRotator View = CameraBoom->GetTargetRotation();
		SavedBoomRotation = CameraBoom->GetRelativeRotation();
		bSavedAbsoluteRotation = CameraBoom->IsUsingAbsoluteRotation();
		bSavedUseControlRotation = CameraBoom->bUsePawnControlRotation;
		CameraBoom->bUsePawnControlRotation = false;
		CameraBoom->SetUsingAbsoluteRotation(true);
		CameraBoom->SetWorldRotation(View);
		bCameraLocked = true;
	}
	LockTarget = Candidates[(Index + 1) % Candidates.Num()];
}

bool AAshenRelayCharacter::QueuePieAction(FName Action)
{
#if WITH_EDITOR
	if (GetWorld()->WorldType != EWorldType::PIE)
	{
		return false;
	}
	if (Action == TEXT("boss") || Action == TEXT("boss_cover") || Action == TEXT("enemy") || Action == TEXT("target") || Action == TEXT("target_side"))
	{
		auto* Mode = GetWorld()->GetAuthGameMode<AAshenRelayGameMode>();
		if (!Mode || !Mode->AllowsDebugEncounter()) return false;
	}
	if (Action == TEXT("boss") || Action == TEXT("boss_cover"))
	{
		if (!HasAuthority()) return false;
		for (TActorIterator<AAshenRelayEnemy> It(GetWorld()); It; ++It) return false;
		AAshenRelayCharacter* Other = nullptr;
		for (TActorIterator<AAshenRelayCharacter> It(GetWorld()); It; ++It)
		{
			if (*It != this && It->IsPlayerControlled()) Other = *It;
		}
		if (!Other) return false;
		const FVector Axis = GetActorForwardVector();
		const FVector Center = GetActorLocation() + Axis * 150.f;
		const FVector StageLocation = Center + Axis * 180.f;
		// TeleportTo reports false when the pawn already stands at the destination (zero move),
		// which happens between consecutive PIE rounds; verify the resulting location instead.
		Other->TeleportTo(StageLocation, (-Axis).Rotation());
		if (!Other->GetActorLocation().Equals(StageLocation, 5.f)) return false;
		if (Action == TEXT("boss_cover"))
		{
			// A PIE-only visibility blocker between the second player and the impact.
			AActor* Blocker = GetWorld()->SpawnActor<AActor>();
			if (!Blocker) return false;
			auto* Wall = NewObject<UBoxComponent>(Blocker);
			Blocker->SetRootComponent(Wall);
			Wall->SetBoxExtent(FVector(6, 65, 120));
			Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
			Wall->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Wall->SetWorldLocationAndRotation(Center + Axis * 95.f, Axis.Rotation());
			Wall->RegisterComponent();
		}
		return AAshenRelayBoss::SpawnEncounter(this, 150.f) != nullptr;
	}
	if (Action == TEXT("enemy"))
	{
		if (!HasAuthority()) return false;
		for (TActorIterator<AAshenRelayEnemy> It(GetWorld()); It; ++It)
		{
			if (It->GetEnemyHealth() > 0.f) return false;
		}
		return AAshenRelayEnemy::SpawnFacing(this) != nullptr;
	}
	if (Action == TEXT("away"))
	{
		// D14-01 PIE fixture: authoritative dodge directly away from the Boss using server positions (no client yaw dependency).
		if (!HasAuthority()) return false;
		AAshenRelayBoss* Boss = nullptr;
		for (TActorIterator<AAshenRelayBoss> It(GetWorld()); It; ++It)
		{
			Boss = *It;
			break;
		}
		if (!Boss) return false;
		const FVector Direction = (GetActorLocation() - Boss->GetActorLocation()).GetSafeNormal2D();
		if (Direction.IsNearlyZero()) return false;
		ServerDodge(Direction);
		return true;
	}
	if (Action == TEXT("target") || Action == TEXT("target_side"))
	{
		if (!HasAuthority())
		{
			return false;
		}
		int32 ExistingTargets = 0;
		for (TActorIterator<AAshenRelayProbeTarget> It(GetWorld()); It; ++It)
		{
			++ExistingTargets;
		}
		// "target" is the single standard forward fixture; "target_side" adds one lateral lock-cycle fixture beside it.
		if ((Action == TEXT("target") && ExistingTargets > 0) || (Action == TEXT("target_side") && ExistingTargets != 1))
		{
			return false;
		}
		const FVector Offset = Action == TEXT("target")
			? GetActorForwardVector() * 135.f
			: GetActorForwardVector() * 135.f + GetActorRightVector() * 450.f;
		return GetWorld()->SpawnActor<AAshenRelayProbeTarget>(GetActorLocation() + Offset, GetActorRotation()) != nullptr;
	}
	if (!IsLocallyControlled() || GetNetMode() != NM_Client)
	{
		return false;
	}
	if (Action == TEXT("key_e") || Action == TEXT("key_q") || Action == TEXT("key_r"))
	{
		// D12-08/D12-09: drive the real key binding (SetupPlayerInputComponent BindKey) through the
		// player controller input stack instead of calling RequestSkill/RequestUltimate directly.
		APlayerController* PC = Cast<APlayerController>(Controller);
		if (!PC || !PC->PlayerInput) return false;
		const FKey Key = Action == TEXT("key_e") ? EKeys::E : (Action == TEXT("key_q") ? EKeys::Q : EKeys::R);
		TWeakObjectPtr<APlayerController> WeakPC(PC);
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakPC, Key]()
		{
			APlayerController* PressPC = WeakPC.Get();
			if (!PressPC || !PressPC->PlayerInput) return;
			UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayCharacter][PieKey] Pawn=%s Key=%s Event=Pressed"),
				*GetNameSafe(this), *Key.GetFName().ToString());
			PressPC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
			FTimerHandle ReleaseHandle;
			GetWorldTimerManager().SetTimer(ReleaseHandle, FTimerDelegate::CreateWeakLambda(this, [WeakPC, Key]()
			{
				APlayerController* ReleasePC = WeakPC.Get();
				if (ReleasePC && ReleasePC->PlayerInput)
				{
					ReleasePC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
				}
			}), 0.1f, false);
		}));
		return true;
	}
	// Run outside the editor Python execution guard so RPCs reach the server.
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Action]()
	{
		if (!IsLocallyControlled()) return;
		if (Action == TEXT("approach")) ProbeApproachUntil = GetWorld()->GetTimeSeconds() + 3.0;
		else if (Action == TEXT("move")) ProbeMoveUntil = GetWorld()->GetTimeSeconds() + 0.6;
		else if (Action == TEXT("dodge")) RequestDodge();
		else if (Action == TEXT("retreat")) ServerDodge(-GetActorForwardVector());
		else if (Action == TEXT("lock")) ToggleLock();
		else if (Action == TEXT("cycle")) CycleLock();
		else if (Action == TEXT("attack")) RequestBasicAttack();
		else if (Action == TEXT("skill")) RequestSkill();
		else if (Action == TEXT("skill2")) RequestSkill2();
		else if (Action == TEXT("ultimate")) RequestUltimate();
		else if (Action == TEXT("combo") || Action == TEXT("cancel"))
		{
			RequestBasicAttack();
			FTimerHandle Follow, Finish;
			GetWorldTimerManager().SetTimer(Follow, this, &AAshenRelayCharacter::RequestBasicAttack, 0.30f, false);
			if (Action == TEXT("cancel"))
				GetWorldTimerManager().SetTimer(Finish, this, &AAshenRelayCharacter::RequestDodge, 0.41f, false);
			else
				GetWorldTimerManager().SetTimer(Finish, this, &AAshenRelayCharacter::RequestBasicAttack, 0.86f, false);
		}
	}));
	return true;
#else
	return false;
#endif
}

void AAshenRelayCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (SkillFxUntil >= 0.0 && GetWorld()->GetTimeSeconds() >= SkillFxUntil)
	{
		if (SkillFx)
		{
			SkillFx->ClearInstances();
		}
		SkillFxUntil = -1.0;
	}
	UpdateCameraShake();
#if WITH_EDITOR
	if (IsLocallyControlled() && GetWorld()->GetTimeSeconds() < ProbeApproachUntil)
	{
		AAshenRelayBoss* Boss = nullptr;
		for (TActorIterator<AAshenRelayBoss> It(GetWorld()); It; ++It)
		{
			Boss = *It;
			break;
		}
		if (Boss)
		{
			const FVector Offset = Boss->GetActorLocation() - GetActorLocation();
			if (Offset.Size2D() > 145.f) AddMovementInput(Offset.GetSafeNormal2D());
			else ProbeApproachUntil = 0;
		}
		else
		{
			// D12-08: without a Boss, approach stops at Ember Nova range (300 cm) so the caster stays clear of the enemy and its target.
			for (TActorIterator<AAshenRelayEnemy> It(GetWorld()); It; ++It)
			{
				if (!(It->GetEnemyHealth() > 0.f)) continue;
				const FVector Offset = It->GetActorLocation() - GetActorLocation();
				if (Offset.Size2D() > 300.f) AddMovementInput(Offset.GetSafeNormal2D());
				else ProbeApproachUntil = 0;
				break;
			}
		}
	}
	if (IsLocallyControlled() && GetWorld()->GetTimeSeconds() < ProbeMoveUntil)
	{
		DoMove(0.f, 1.f);
	}
#endif
	if (HasAuthority() && SwingStart >= 0.0)
	{
		UpdateAttackWindow();
	}
	if (!bCameraLocked)
	{
		return;
	}
	APawn* Target = LockTarget.Get();
	const auto* State = GetPlayerState<AAshenRelayPlayerState>();
	if (!IsLocallyControlled() || !Controller || !State || State->IsDead() || !IsLockCandidate(Target))
	{
		ReleaseCameraLock();
		return;
	}
	FRotator Aim = (Target->GetActorLocation() - GetActorLocation()).Rotation();
	Aim.Pitch = FMath::Clamp(Aim.Pitch - 10.0, -60.0, 45.0);
	CameraBoom->SetWorldRotation(FMath::RInterpTo(CameraBoom->GetComponentRotation(), Aim, DeltaSeconds, 12.f));
}
