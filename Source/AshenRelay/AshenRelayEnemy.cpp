#include "AshenRelayEnemy.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayGameplayEffects.h"
#include "AshenRelayGameplayTags.h"
#include "AshenRelayPlayerState.h"
#include "AshenRelaySfx.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AAshenRelayEnemy::AAshenRelayEnemy()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	SetReplicateMovement(true);
	AutoPossessAI = EAutoPossessAI::Disabled;
	GetCharacterMovement()->bRunPhysicsWithNoController = true;
	GetCharacterMovement()->MaxWalkSpeed = 270.f;
	GetCapsuleComponent()->InitCapsuleSize(42.f, 92.f);
	Tags.Add(TEXT("Lockable"));
	Tags.Add(TEXT("MeleeTarget"));
	ASC = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("EnemyASC"));
	ASC->SetIsReplicated(true);
	ASC->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	Attributes = CreateDefaultSubobject<UAshenRelayAttributeSet>(TEXT("Attributes"));
	ASC->AddAttributeSetSubobject(Attributes.Get());

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MeshAsset(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
	GetMesh()->SetSkeletalMesh(MeshAsset.Object);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0,0,-92), FRotator(0,-90,0));
	static ConstructorHelpers::FClassFinder<UAnimInstance> Locomotion(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	GetMesh()->SetAnimInstanceClass(Locomotion.Class);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Jab(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Heavy(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Hit(TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_01"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Death(TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Back_01"));
	Clips.Add(ERelayEnemyAction::Jab, Jab.Object);
	Clips.Add(ERelayEnemyAction::Heavy, Heavy.Object);
	Clips.Add(ERelayEnemyAction::Stagger, Hit.Object);
	Clips.Add(ERelayEnemyAction::Dead, Death.Object);
}

AAshenRelayEnemy* AAshenRelayEnemy::SpawnFacing(APawn* Player)
{
	if (!IsValid(Player) || !Player->HasAuthority()) return nullptr;
	const FVector Forward = Player->GetActorForwardVector();
	return Player->GetWorld()->SpawnActor<AAshenRelayEnemy>(
		Player->GetActorLocation() + Forward * 510.f + FVector(0,0,5), (-Forward).Rotation());
}

void AAshenRelayEnemy::BeginPlay()
{
	Super::BeginPlay();
	ASC->InitAbilityActorInfo(this, this);
	if (HasAuthority())
	{
		Attributes->OnHealthDepleted.AddUObject(this, &AAshenRelayEnemy::Die);
		ASC->GetGameplayAttributeValueChangeDelegate(UAshenRelayAttributeSet::GetHealthAttribute())
			.AddUObject(this, &AAshenRelayEnemy::OnHealthChanged);
	}
	OnRep_Action();
}

void AAshenRelayEnemy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshenRelayEnemy, Action);
	DOREPLIFETIME(AAshenRelayEnemy, FocusPawn);
	DOREPLIFETIME(AAshenRelayEnemy, bEnraged);
	DOREPLIFETIME(AAshenRelayEnemy, LandedHits);
	DOREPLIFETIME(AAshenRelayEnemy, bEmberMarked);
	DOREPLIFETIME(AAshenRelayEnemy, EmberMarkUntil);
}

void AAshenRelayEnemy::ApplyEmberMark(float Duration)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !IsValid(Attributes) || !(Attributes->GetHealth() > 0.f) || !World || !FMath::IsFinite(Duration) || Duration <= 0.f)
	{
		return;
	}
	const AGameStateBase* GS = World->GetGameState();
	const double ServerNow = GS ? GS->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	bEmberMarked = true;
	EmberMarkEnd = World->GetTimeSeconds() + Duration;
	EmberMarkUntil = ServerNow + Duration;
	ForceNetUpdate();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayEnemy][EmberMark][Applied] World=%s Enemy=%s Duration=%.2f"), *GetPathNameSafe(World), *GetName(), Duration);
}

void AAshenRelayEnemy::ClearEmberMark()
{
	if (!HasAuthority() || !bEmberMarked)
	{
		return;
	}
	bEmberMarked = false;
	EmberMarkEnd = 0.0;
	EmberMarkUntil = 0.0;
	ForceNetUpdate();
}

bool AAshenRelayEnemy::ConsumeEmberMark()
{
	if (!HasAuthority() || !IsEmberMarked())
	{
		return false;
	}
	ClearEmberMark();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayEnemy][EmberMark][Consumed] World=%s Enemy=%s"), *GetPathNameSafe(GetWorld()), *GetName());
	return true;
}

bool AAshenRelayEnemy::IsEmberMarked() const
{
	if (!bEmberMarked)
	{
		return false;
	}
	if (HasAuthority())
	{
		const UWorld* World = GetWorld();
		return World && World->GetTimeSeconds() < EmberMarkEnd;
	}
	return true;
}

float AAshenRelayEnemy::GetEmberMarkSeconds() const
{
	if (!bEmberMarked)
	{
		return 0.f;
	}
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const AGameStateBase* GS = World->GetGameState();
	if (GS)
	{
		return FMath::Max(0.f, float(EmberMarkUntil - GS->GetServerWorldTimeSeconds()));
	}
	return FMath::Max(0.f, float(EmberMarkEnd - World->GetTimeSeconds()));
}

UAbilitySystemComponent* AAshenRelayEnemy::GetAbilitySystemComponent() const { return ASC.Get(); }
float AAshenRelayEnemy::GetEnemyHealth() const { return Attributes->GetHealth(); }
float AAshenRelayEnemy::GetEnemyMaxHealth() const { return Attributes->GetMaxHealth(); }
bool AAshenRelayEnemy::HasEnemyDeadTag() const { return ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead); }
FString AAshenRelayEnemy::GetEnemyAction() const { return StaticEnum<ERelayEnemyAction>()->GetNameStringByValue(int64(Action)); }
int32 AAshenRelayEnemy::GetEnemyTargetSlot() const
{
	const auto* State = IsValid(FocusPawn) ? FocusPawn->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
	return State ? State->GetPlayerSlot() : INDEX_NONE;
}

bool AAshenRelayEnemy::CanSee(const AAshenRelayCharacter* Candidate) const
{
	if (!IsValid(Candidate) || !Candidate->IsPlayerControlled() || GetSquaredDistanceTo(Candidate) > 2000.f * 2000.f) return false;
	const auto* State = Candidate->GetPlayerState<AAshenRelayPlayerState>();
	if (!State || State->IsDead() || State->GetPawn() != Candidate || State->GetHealthValue() <= 0.f) return false;
	FHitResult Block;
	return !GetWorld()->LineTraceSingleByChannel(Block, GetActorLocation(), Candidate->GetActorLocation(),
		ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(EnemySight), false, this)) || Block.GetActor() == Candidate;
}

float AAshenRelayEnemy::TargetScore(AAshenRelayCharacter* Candidate) const
{
	return GetDistanceTo(Candidate);
}

void AAshenRelayEnemy::SelectTarget()
{
	// Keep focus unless a challenger is at least 100 cm closer.
	AAshenRelayCharacter* Best = CanSee(FocusPawn) ? FocusPawn.Get() : nullptr;
	float Score = Best ? TargetScore(Best) - 100.f : MAX_flt;
	for (TActorIterator<AAshenRelayCharacter> It(GetWorld()); It; ++It)
	{
		const float CandidateScore = TargetScore(*It);
		if (CandidateScore < Score && CanSee(*It))
		{
			Best = *It;
			Score = CandidateScore;
		}
	}
	if (FocusPawn != Best)
	{
		FocusPawn = Best;
		ForceNetUpdate();
	}
}

void AAshenRelayEnemy::Enter(ERelayEnemyAction Next, double Duration)
{
	StateEnd = GetWorld()->GetTimeSeconds() + Duration;
	if (Next != ERelayEnemyAction::Chase) GetCharacterMovement()->StopMovementImmediately();
	if (Action == Next) return;
	Action = Next;
	OnRep_Action();
	ForceNetUpdate();
}

void AAshenRelayEnemy::OnRep_Action()
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay()) return;
	if (Action == ERelayEnemyAction::Dead)
	{
		Tags.Remove(TEXT("Lockable"));
		Tags.Remove(TEXT("MeleeTarget"));
		SetActorEnableCollision(false);
		GetCharacterMovement()->DisableMovement();
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	const ERelayEnemyAction PrevAction = LastRepAction;
	LastRepAction = Action;
	if (!HasAuthority())
	{
		bool bCue = true;
		EAshenRelaySfxKind Sfx = EAshenRelaySfxKind::EnemySwing;
		switch (Action)
		{
		case ERelayEnemyAction::Jab: Sfx = EAshenRelaySfxKind::EnemySwing; break;
		case ERelayEnemyAction::Heavy: Sfx = EAshenRelaySfxKind::EnemyHeavy; break;
		case ERelayEnemyAction::Stagger: Sfx = EAshenRelaySfxKind::EnemyStagger; break;
		case ERelayEnemyAction::Broken: Sfx = EAshenRelaySfxKind::EnemyStagger; break;
		case ERelayEnemyAction::Dead: Sfx = EAshenRelaySfxKind::EnemyDeath; break;
		case ERelayEnemyAction::Quake:
		case ERelayEnemyAction::Cleave: Sfx = EAshenRelaySfxKind::BossWarning; break;
		case ERelayEnemyAction::Grip: Sfx = EAshenRelaySfxKind::GripStart; break;
		case ERelayEnemyAction::Recover:
			if (PrevAction == ERelayEnemyAction::Grip)
			{
				Sfx = EAshenRelaySfxKind::GripEnd;
			}
			else if (PrevAction == ERelayEnemyAction::Quake || PrevAction == ERelayEnemyAction::Cleave)
			{
				Sfx = EAshenRelaySfxKind::BossImpact;
			}
			else
			{
				bCue = false;
			}
			break;
		default: bCue = false; break;
		}
		if (bCue && FAshenRelaySfx::Play(this, Sfx))
		{
			++SfxCueCount;
			LastSfxKind = int32(Sfx);
		}
	}
	UAnimSequence* Clip = Clips.FindRef(Action);
	if (Action == ERelayEnemyAction::Dead && Clip)
	{
		GetMesh()->PlayAnimation(Clip, false);
		return;
	}
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
	{
		Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
		if (!Clip)
		{
			Anim->StopSlotAnimation(0.08f, TEXT("DefaultSlot"));
			return;
		}
		if (Anim->PlaySlotAnimationAsDynamicMontage(Clip, TEXT("DefaultSlot"), 0.06f, 0.08f))
		{
			++CueCount;
		}
	}
}

void AAshenRelayEnemy::OnHealthChanged(const FOnAttributeChangeData& Change)
{
	if (Change.NewValue <= 0 || Change.NewValue >= Change.OldValue || Action == ERelayEnemyAction::Dead) return;
	bEnraged |= Change.NewValue <= Attributes->GetMaxHealth() * 0.5f;
	Enter(ERelayEnemyAction::Stagger, 0.74);
}

void AAshenRelayEnemy::Die()
{
	if (Action == ERelayEnemyAction::Dead) return;
	ClearEmberMark();
	FocusPawn = nullptr;
	Enter(ERelayEnemyAction::Dead);
	ASC->CancelAllAbilities();
	ASC->ApplyGameplayEffectToSelf(GetDefault<UAshenRelayDeathStateEffect>(), 1.f, ASC->MakeEffectContext());
	SetActorTickEnabled(false);
	SetLifeSpan(5.f);
}

void AAshenRelayEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	if (HasAuthority() && bEmberMarked && Now >= EmberMarkEnd)
	{
		ClearEmberMark();
	}
	if (!HasAuthority() || Action == ERelayEnemyAction::Dead) return;
	if (ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Control_Stunned)
		|| ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Downed))
	{
		Enter(ERelayEnemyAction::Stagger, 0.2);
		return;
	}
	if (Now < StateEnd)
	{
		if (Action == ERelayEnemyAction::Recover && Now >= NextScan)
		{
			SelectTarget();
			NextScan = Now + 0.2;
		}
		return;
	}
	if (ResolveSpecial()) return;
	if (Action == ERelayEnemyAction::Jab || Action == ERelayEnemyAction::Heavy)
	{
		// Never redirect a committed attack. Recheck target, arc and cover at impact.
		const bool Heavy = Action == ERelayEnemyAction::Heavy;
		Enter(ERelayEnemyAction::Recover, Heavy ? 1.6 : 1.9);
		if (CanSee(FocusPawn) && GetDistanceTo(FocusPawn) <= 170.f
			&& FVector::DotProduct(GetActorForwardVector(), (FocusPawn->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()) >= 0.5
			&& UAshenRelayCombatStatics::ApplyDamage(ASC, FocusPawn->GetAbilitySystemComponent(), Heavy ? 18.f : 10.f, EAshenRelayHitFeedbackKind::EnemyMelee))
		{
			++LandedHits;
			ForceNetUpdate();
		}
		NextScan = 0;
		return;
	}
	if (Now >= NextScan)
	{
		SelectTarget();
		NextScan = Now + 0.2;
	}
	if (!IsValid(FocusPawn))
	{
		Enter(ERelayEnemyAction::Idle);
		return;
	}
	const FVector Direction = (FocusPawn->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	SetActorRotation(Direction.Rotation());
	if (StartSpecial()) return;
	if (GetDistanceTo(FocusPawn) > 130.f)
	{
		if (Action != ERelayEnemyAction::Chase) Enter(ERelayEnemyAction::Chase);
		AddMovementInput(Direction, 1.f, true);
	}
	else if (CanSee(FocusPawn))
	{
		Enter(bEnraged ? ERelayEnemyAction::Heavy : ERelayEnemyAction::Jab, bEnraged ? 0.85 : 0.65);
	}
}
