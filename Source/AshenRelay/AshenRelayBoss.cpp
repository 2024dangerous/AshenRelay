#include "AshenRelayBoss.h"
#include "AshenRelayGameMode.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayPlayerState.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Animation/AnimSequence.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float HalfArc = 60.f;
	constexpr int32 RequiredBreakContributors = 2;
	constexpr float BreakDuration = 3.f;
	constexpr float BreakCooldown = 4.f;
	constexpr float BrokenDamageMultiplier = 1.5f;
	float Windup(bool Enraged) { return Enraged ? 1.35f : 1.9f; }
}

AAshenRelayBoss::AAshenRelayBoss()
{
	GetMesh()->SetRelativeScale3D(FVector(1.4));
	GetCapsuleComponent()->SetCapsuleRadius(56.f);
	Clips.Add(ERelayEnemyAction::Quake, Clips.FindRef(ERelayEnemyAction::Heavy));
	Clips.Add(ERelayEnemyAction::Cleave, Clips.FindRef(ERelayEnemyAction::Jab));
	Clips.Add(ERelayEnemyAction::Shift, Clips.FindRef(ERelayEnemyAction::Stagger));
	Clips.Add(ERelayEnemyAction::Broken, Clips.FindRef(ERelayEnemyAction::Stagger));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Segment(TEXT("/Engine/BasicShapes/Cube"));
	Outline = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Boundary"));
	Pulse = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Countdown"));
	for (auto* Part : {Outline.Get(), Pulse.Get()})
	{
		Part->SetupAttachment(GetRootComponent());
		Part->SetRelativeLocation(FVector(0, 0, -88));
		Part->SetStaticMesh(Segment.Object);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
	}
}

AAshenRelayBoss* AAshenRelayBoss::SpawnEncounter(APawn* Player, float Distance)
{
	if (!IsValid(Player) || !Player->HasAuthority()) return nullptr;
	const FVector Forward = Player->GetActorForwardVector();
	return Player->GetWorld()->SpawnActor<AAshenRelayBoss>(
		Player->GetActorLocation() + Forward * Distance + FVector(0,0,5), (-Forward).Rotation());
}

void AAshenRelayBoss::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Attributes->SetMaxHealth(240.f);
		Attributes->SetHealth(240.f);
		Attributes->OnDamageResolved.AddUObject(this, &AAshenRelayBoss::RecordThreat);
	}
}

void AAshenRelayBoss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshenRelayBoss, ImpactTime);
	DOREPLIFETIME(AAshenRelayBoss, BreakProgress);
	DOREPLIFETIME(AAshenRelayBoss, BreakCount);
	DOREPLIFETIME(AAshenRelayBoss, BreakInterruptedCount);
	DOREPLIFETIME(AAshenRelayBoss, BrokenUntil);
}

float AAshenRelayBoss::FThreat::Remaining(double Now) const
{
	return Damage * FMath::Exp2(float((Updated - Now) / 6.0));
}

bool AAshenRelayBoss::IsBossBroken() const
{
	return Action == ERelayEnemyAction::Broken;
}

float AAshenRelayBoss::GetBrokenSeconds() const
{
	const auto* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return GS && Action == ERelayEnemyAction::Broken
		? FMath::Max(0.f, float(BrokenUntil - GS->GetServerWorldTimeSeconds())) : 0.f;
}

float AAshenRelayBoss::GetIncomingDamageMultiplier() const
{
	return Action == ERelayEnemyAction::Broken ? BrokenDamageMultiplier : 1.f;
}

void AAshenRelayBoss::PruneBreakContributors()
{
	const int32 Before = BreakContributors.Num();
	for (auto It = BreakContributors.CreateIterator(); It; ++It)
	{
		AAshenRelayCharacter* Player = It->Get();
		const auto* State = IsValid(Player) ? Player->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
		if (!State || State->IsDead() || State->GetPawn() != Player)
		{
			It.RemoveCurrent();
		}
	}
	const int32 Count = BreakContributors.Num();
	if (Count != Before && (Action == ERelayEnemyAction::Quake || Action == ERelayEnemyAction::Cleave))
	{
		// A contributor left mid-warning: this attempt is interrupted, not merely failed.
		++BreakInterruptedCount;
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayBoss][BreakInterrupted] World=%s Boss=%s Remaining=%d Interrupted=%d"),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(this), Count, BreakInterruptedCount);
		ForceNetUpdate();
	}
	if (Count != Before || BreakProgress != Count)
	{
		BreakProgress = Count;
		ForceNetUpdate();
	}
}

void AAshenRelayBoss::ResetBreakProgress()
{
	BreakContributors.Reset();
	if (BreakProgress != 0)
	{
		BreakProgress = 0;
		ForceNetUpdate();
	}
}

void AAshenRelayBoss::InterruptBreakProgress()
{
	if (BreakContributors.Num() > 0 || BreakProgress > 0)
	{
		++BreakInterruptedCount;
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayBoss][BreakInterrupted] World=%s Boss=%s PhaseShift=1 Interrupted=%d"),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(this), BreakInterruptedCount);
		ForceNetUpdate();
	}
	ResetBreakProgress();
}

void AAshenRelayBoss::TriggerBreak(double Now)
{
	BreakContributors.Reset();
	BreakProgress = 0;
	++BreakCount;
	BrokenUntil = Now + BreakDuration;
	NextBreakAllowed = BrokenUntil + BreakCooldown;
	ImpactTime = 0;
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayBoss][Break] World=%s Boss=%s Count=%d Duration=%.2f"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), BreakCount, BreakDuration);
	Enter(ERelayEnemyAction::Broken, BreakDuration);
	ForceNetUpdate();
}

void AAshenRelayBoss::RecordThreat(AActor* Source, float Damage)
{
	auto* State = Cast<AAshenRelayPlayerState>(Source);
	auto* Attacker = State ? Cast<AAshenRelayCharacter>(State->GetPawn()) : nullptr;
	if (!HasAuthority() || !IsValid(Attacker)) return;
	auto* Mode = GetWorld()->GetAuthGameMode<AAshenRelayGameMode>();
	if (Mode) Mode->CreditHit(this, State, Damage, false, false);
	if (Action == ERelayEnemyAction::Dead) return;
	for (auto It = Threat.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
	const double Now = GetWorld()->GetTimeSeconds();
	FThreat& Entry = Threat.FindOrAdd(Attacker);
	Entry.Damage = Entry.Remaining(Now) + Damage;
	Entry.Updated = Now;

	// Co-op break: only during an active attack warning, one contribution per distinct player.
	if ((Action == ERelayEnemyAction::Quake || Action == ERelayEnemyAction::Cleave) && Now >= NextBreakAllowed)
	{
		PruneBreakContributors();
		if (BreakContributors.Contains(Attacker)) return;
		BreakContributors.Add(Attacker);
		if (Mode) Mode->CreditHit(this, State, 0, true, BreakContributors.Num() >= RequiredBreakContributors);
		const int32 Count = BreakContributors.Num();
		if (BreakProgress != Count)
		{
			BreakProgress = Count;
			ForceNetUpdate();
		}
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayBoss][BreakProgress] World=%s Boss=%s Player=%s Progress=%d"),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(Attacker), Count);
		if (Count >= RequiredBreakContributors)
		{
			TriggerBreak(Now);
		}
	}
}

float AAshenRelayBoss::TargetScore(AAshenRelayCharacter* Candidate) const
{
	const FThreat* Entry = Threat.Find(Candidate);
	const float Bonus = Entry ? Entry->Remaining(GetWorld()->GetTimeSeconds()) * 8.f : 0.f;
	return GetDistanceTo(Candidate) - Bonus;
}

void AAshenRelayBoss::OnHealthChanged(const FOnAttributeChangeData& Change)
{
	// Only crossing half health interrupts a boss cast. No flinch lock from repeated light attacks.
	if (!bEnraged && Change.NewValue > 0 && Change.NewValue <= Attributes->GetMaxHealth() * 0.5f
		&& Change.NewValue < Change.OldValue && Action != ERelayEnemyAction::Dead)
	{
		InterruptBreakProgress();
		BrokenUntil = 0;
		bEnraged = true;
		bNextCleave = false;
		NextScan = 0;
		Enter(ERelayEnemyAction::Shift, 1.2);
	}
}

float AAshenRelayBoss::GetWarningRadius() const
{
	if (Action == ERelayEnemyAction::Quake) return bEnraged ? 380.f : 300.f;
	if (Action == ERelayEnemyAction::Cleave) return bEnraged ? 460.f : 380.f;
	return 0;
}

float AAshenRelayBoss::GetWarningSeconds() const
{
	const auto* GS = GetWorld()->GetGameState();
	return GS && GetWarningRadius() > 0 ? FMath::Max(0.f, float(ImpactTime - GS->GetServerWorldTimeSeconds())) : 0.f;
}

int32 AAshenRelayBoss::GetWarningSegments() const { return Outline->GetInstanceCount(); }

bool AAshenRelayBoss::IsLocationInWarning(const FVector& Location) const
{
	const float Radius = GetWarningRadius();
	if (Radius <= 0.f)
	{
		return false;
	}
	const FVector Delta = Location - GetActorLocation();
	if (Delta.SizeSquared2D() > Radius * Radius || FMath::Abs(Delta.Z) > 130.f)
	{
		return false;
	}
	if (Action == ERelayEnemyAction::Cleave && Delta.SizeSquared2D() > 1.f
		&& FVector::DotProduct(GetActorForwardVector(), Delta.GetSafeNormal2D()) < FMath::Cos(FMath::DegreesToRadians(HalfArc)))
	{
		return false;
	}
	return true;
}

bool AAshenRelayBoss::StartSpecial()
{
	if (GetDistanceTo(FocusPawn) > 220.f || !CanSee(FocusPawn)) return false;
	ResetBreakProgress();
	BrokenUntil = 0;
	const float Duration = Windup(bEnraged);
	ImpactTime = GetWorld()->GetTimeSeconds() + Duration;
	Enter(bNextCleave ? ERelayEnemyAction::Cleave : ERelayEnemyAction::Quake, Duration);
	bNextCleave = !bNextCleave;
	return true;
}

bool AAshenRelayBoss::ResolveSpecial()
{
	if (Action != ERelayEnemyAction::Quake && Action != ERelayEnemyAction::Cleave) return false;
	const bool Cone = Action == ERelayEnemyAction::Cleave;
	const float Radius = GetWarningRadius();
	const float Damage = (Cone ? 22.f : 16.f) + (bEnraged ? 6.f : 0.f);
	// Natural resolution is a failed break attempt: discard any partial contributions.
	ResetBreakProgress();
	BrokenUntil = 0;
	Enter(ERelayEnemyAction::Recover, bEnraged ? 1.45 : 2.2);
	NextScan = 0;
	for (TActorIterator<AAshenRelayCharacter> It(GetWorld()); It; ++It)
	{
		const FVector Delta = It->GetActorLocation() - GetActorLocation();
		if (Delta.SizeSquared2D() > Radius * Radius || FMath::Abs(Delta.Z) > 130.f || !CanSee(*It)) continue;
		if (Cone && FVector::DotProduct(GetActorForwardVector(), Delta.GetSafeNormal2D())
			< FMath::Cos(FMath::DegreesToRadians(HalfArc))) continue;
		if (UAshenRelayCombatStatics::ApplyDamage(ASC, It->GetAbilitySystemComponent(), Damage, EAshenRelayHitFeedbackKind::BossAttack)) ++LandedHits;
	}
	ForceNetUpdate();
	return true;
}

void AAshenRelayBoss::OnRep_Action()
{
	Super::OnRep_Action();
	if (Action == ERelayEnemyAction::Dead)
	{
		BreakContributors.Reset();
		BreakProgress = 0;
		BrokenUntil = 0;
	}
	if (GetNetMode() != NM_DedicatedServer) BuildWarning();
}

void AAshenRelayBoss::BuildWarning()
{
	Outline->ClearInstances();
	Pulse->ClearInstances();
	const float Radius = GetWarningRadius();
	if (Radius <= 0) return;
	const bool Cone = Action == ERelayEnemyAction::Cleave;
	const float Limit = Cone ? HalfArc : 180.f;
	const int32 Count = Cone ? 20 : 60;
	const float Step = 2.f * Limit / Count;
	const float Width = Radius * FMath::DegreesToRadians(Step);
	for (auto* Part : {Outline.Get(), Pulse.Get()})
	{
		Part->SetVectorParameterValueOnMaterials(TEXT("Color"), Part == Outline.Get()
			? FVector(1.0, 0.045, 0.01) : FVector(1.0, 0.58, 0.04));
		for (int32 i = 0; i < Count; ++i)
		{
			const FRotator Rotation(0, -Limit + (i + 0.5f) * Step, 0);
			Part->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius,
				FVector(0.075, Width * 0.0095, 0.025)));
		}
	}
	if (Cone)
	{
		for (float Angle : {-Limit, Limit})
		{
			const FRotator Rotation(0, Angle, 0);
			Outline->AddInstance(FTransform(Rotation, Rotation.Vector() * Radius * 0.5f,
				FVector(Radius * 0.01f, 0.06, 0.025)));
		}
	}
}

void AAshenRelayBoss::Tick(float DeltaSeconds)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (HasAuthority() && Action == ERelayEnemyAction::Broken && Now >= StateEnd)
	{
		// End of the damage window: recover before picking the next target or attack.
		ResetBreakProgress();
		BrokenUntil = 0;
		Enter(ERelayEnemyAction::Recover, bEnraged ? 1.45 : 2.2);
		NextScan = 0;
	}
	else if (HasAuthority() && (Action == ERelayEnemyAction::Quake || Action == ERelayEnemyAction::Cleave))
	{
		// Drop contributions from players who died or lost their pawn mid-warning.
		PruneBreakContributors();
	}
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer && GetWarningRadius() > 0)
	{
		const float Scale = FMath::Clamp(1.f - GetWarningSeconds() / Windup(bEnraged), 0.05f, 1.f);
		Pulse->SetRelativeScale3D(FVector(Scale, Scale, 1));
	}
}
