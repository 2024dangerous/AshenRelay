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
#include "AbilitySystemComponent.h"

AAshenRelayCharacter::AAshenRelayCharacter()
{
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
	if (GetController() != nullptr)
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
