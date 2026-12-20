// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelaySkillAbilities.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayEnemy.h"
#include "AshenRelayGameplayEffects.h"
#include "AshenRelayGameplayTags.h"
#include "AshenRelayPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"

namespace
{
	constexpr float SkillVerticalTolerance = 160.f;
}

UAshenRelayPlayerSkillAbility::UAshenRelayPlayerSkillAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

	ActivationBlockedTags.AddTag(AshenRelayGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(AshenRelayGameplayTags::State_Downed);
	ActivationBlockedTags.AddTag(AshenRelayGameplayTags::State_Control_Stunned);
}

bool UAshenRelayPlayerSkillAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!AvatarActor || !ASC || !AvatarActor->HasAuthority())
	{
		return false;
	}

	return !ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead);
}

void UAshenRelayPlayerSkillAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	UAbilitySystemComponent* SourceASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const UAshenRelayAttributeSet* SourceAttributes = UAshenRelayCombatStatics::GetAttributeSet(SourceASC);

	auto Reject = [&](const TCHAR* Reason)
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][%s][Rejected] World=%s Source=%s Reason=%s Stamina=%.1f"), *GetClass()->GetName(),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(AvatarActor), Reason, SourceAttributes ? SourceAttributes->GetStamina() : 0.f);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	};

	if (!AvatarActor || !SourceASC || !AvatarActor->HasAuthority()
		|| SourceASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead)
		|| SourceASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Downed)
		|| SourceASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Control_Stunned))
	{
		Reject(TEXT("InvalidSourceOrControlState"));
		return;
	}

	// Authoritative cost/cooldown gate: on failure nothing is consumed and no cue is sent.
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		Reject(TEXT("CommitFailed"));
		return;
	}

	TArray<AActor*> Targets;
	CollectSkillTargets(AvatarActor, Targets);
	const float RawAmount = GetSkillDamage();
	const float EnergyPerHit = GetHitEnergyGain();
	int32 Hits = 0;
	float AppliedAmount = 0.f;
	float EnergyGained = 0.f;
	for (AActor* Target : Targets)
	{
		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (!IsValid(TargetASC))
		{
			continue;
		}
		const float Applied = ApplySkillToTarget(SourceASC, Target, RawAmount);
		if (Applied > 0.f)
		{
			++Hits;
			AppliedAmount += Applied;
			OnSkillHit(SourceASC, Target);
			// D12-09: damaging non-player targets charges Ember Energy; heals/wards on players do not.
			if (EnergyPerHit > 0.f && !Cast<AAshenRelayPlayerState>(TargetASC->GetOwnerActor()))
			{
				EnergyGained += UAshenRelayCombatStatics::AddEmberEnergy(SourceASC, EnergyPerHit);
			}
		}
	}

	// Cosmetic cue (animation + local FX) is replicated; damage/cost/heal above are already authoritative.
	if (AAshenRelayCharacter* Character = Cast<AAshenRelayCharacter>(AvatarActor))
	{
		Character->MulticastSkill(GetSkillKind());
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][%s][Activated] World=%s Source=%s Kind=%d Candidates=%d Hits=%d Applied=%.1f Stamina=%.1f EnergyGained=%.1f EmberEnergy=%.1f"),
		*GetClass()->GetName(), *GetPathNameSafe(GetWorld()), *GetNameSafe(AvatarActor), int32(GetSkillKind()),
		Targets.Num(), Hits, AppliedAmount, SourceAttributes ? SourceAttributes->GetStamina() : 0.f,
		EnergyGained, SourceAttributes ? SourceAttributes->GetEmberEnergy() : 0.f);

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

float UAshenRelayPlayerSkillAbility::ApplySkillToTarget(UAbilitySystemComponent* SourceASC, AActor* Target, float RawAmount) const
{
	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (!IsValid(TargetASC))
	{
		return 0.f;
	}

	float Damage = RawAmount;
	if (const AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target))
	{
		Damage *= Enemy->GetIncomingDamageMultiplier();
	}
	const float Resonance = GetTargetDamageMultiplier(Target);
	if (FMath::IsFinite(Resonance) && Resonance > 0.f)
	{
		Damage *= Resonance;
	}
	return UAshenRelayCombatStatics::ApplyDamage(SourceASC, TargetASC, Damage, GetHitFeedbackKind()) ? Damage : 0.f;
}

void UAshenRelayPlayerSkillAbility::AppendSkillTarget(const AActor* Avatar, const FVector& Origin, APawn* Candidate, TArray<AActor*>& OutTargets) const
{
	if (!IsValid(Candidate) || Candidate == Avatar || Candidate->IsActorBeingDestroyed())
	{
		return;
	}
	if (!Candidate->ActorHasTag(TEXT("MeleeTarget")) || Candidate->IsPlayerControlled()
		|| Candidate->GetPlayerState<AAshenRelayPlayerState>())
	{
		return;
	}

	UAbilitySystemComponent* Victim = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Candidate);
	if (!IsValid(Victim) || Victim->GetAvatarActor() != Candidate
		|| Victim->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead)
		|| Cast<AAshenRelayPlayerState>(Victim->GetOwnerActor()))
	{
		return;
	}

	const UAshenRelayAttributeSet* TargetAttributes = UAshenRelayCombatStatics::GetAttributeSet(Victim);
	if (!TargetAttributes || !(TargetAttributes->GetHealth() > 0.f))
	{
		return;
	}

	// Same line-of-sight rule as basic attacks: a wall or another body in the way protects the target.
	UWorld* World = Candidate->GetWorld();
	if (World)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AshenPlayerSkill), false, Avatar);
		FHitResult Block;
		if (World->LineTraceSingleByChannel(Block, Origin, Candidate->GetActorLocation(), ECC_Visibility, Query)
			&& Block.GetActor() != Candidate)
		{
			return;
		}
	}

	OutTargets.Add(Candidate);
}

UAshenRelayEmberNovaAbility::UAshenRelayEmberNovaAbility()
{
	CostGameplayEffectClass = UAshenRelayNovaCostEffect::StaticClass();
	CooldownGameplayEffectClass = UAshenRelayNovaCooldownEffect::StaticClass();
	SetAssetTags(FGameplayTagContainer(AshenRelayGameplayTags::Ability_Nova));
}

void UAshenRelayEmberNovaAbility::CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const
{
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FVector Origin = Avatar->GetActorLocation();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		const FVector Delta = Candidate->GetActorLocation() - Origin;
		if (FMath::Abs(Delta.Z) > SkillVerticalTolerance || Delta.SizeSquared2D() > Radius * Radius)
		{
			continue;
		}
		AppendSkillTarget(Avatar, Origin, Candidate, OutTargets);
	}
}

void UAshenRelayEmberNovaAbility::OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target)
{
	if (AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target))
	{
		// A lethal hit has no surviving mark to carry over.
		if (Enemy->GetEnemyHealth() > 0.f)
		{
			Enemy->ApplyEmberMark(EmberMarkDuration);
		}
	}
}

UAshenRelayCinderLanceAbility::UAshenRelayCinderLanceAbility()
{
	CostGameplayEffectClass = UAshenRelayLanceCostEffect::StaticClass();
	CooldownGameplayEffectClass = UAshenRelayLanceCooldownEffect::StaticClass();
	SetAssetTags(FGameplayTagContainer(AshenRelayGameplayTags::Ability_Lance));
}

void UAshenRelayCinderLanceAbility::CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const
{
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FVector Origin = Avatar->GetActorLocation();
	const FVector Forward = Avatar->GetActorForwardVector().GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		return;
	}
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		const FVector Delta = Candidate->GetActorLocation() - Origin;
		const FVector Delta2D(Delta.X, Delta.Y, 0.f);
		const float Along = FVector::DotProduct(Delta2D, Forward);
		if (FMath::Abs(Delta.Z) > SkillVerticalTolerance || Along < 20.f || Along > Range)
		{
			continue;
		}
		if ((Delta2D - Forward * Along).SizeSquared() > HalfWidth * HalfWidth)
		{
			continue;
		}
		AppendSkillTarget(Avatar, Origin, Candidate, OutTargets);
	}
}

float UAshenRelayCinderLanceAbility::GetTargetDamageMultiplier(const AActor* Target) const
{
	const AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target);
	return Enemy && Enemy->IsEmberMarked() ? ResonanceMultiplier : 1.f;
}

void UAshenRelayPlayerSkillAbility::ConsumeEmberMarkAndEcho(UAbilitySystemComponent* SourceASC, AActor* Target, float EchoStamina) const
{
	AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target);
	if (!Enemy || !Enemy->ConsumeEmberMark())
	{
		return;
	}

	// D12-04/D12-05 Ember Echo: consuming the mark refunds stamina to every living seated player (caster included).
	UWorld* World = SourceASC ? Enemy->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* PlayerPawn = *It;
		const AAshenRelayPlayerState* State = IsValid(PlayerPawn) ? PlayerPawn->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
		if (!State || (State->GetPlayerSlot() != 0 && State->GetPlayerSlot() != 1) || State->IsDead())
		{
			continue;
		}

		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PlayerPawn);
		const UAshenRelayAttributeSet* BeforeAttributes = TargetASC ? UAshenRelayCombatStatics::GetAttributeSet(TargetASC) : nullptr;
		if (!IsValid(TargetASC) || !BeforeAttributes)
		{
			continue;
		}

		const float Before = BeforeAttributes->GetStamina();
		FGameplayEffectSpecHandle Handle = SourceASC->MakeOutgoingSpec(UAshenRelayStaminaRestoreEffect::StaticClass(), 1.f, SourceASC->MakeEffectContext());
		if (!Handle.IsValid() || !Handle.Data.IsValid())
		{
			continue;
		}
		Handle.Data->SetSetByCallerMagnitude(AshenRelayGameplayTags::Data_Heal, FMath::Max(0.f, EchoStamina));
		SourceASC->ApplyGameplayEffectSpecToTarget(*Handle.Data, TargetASC);

		const UAshenRelayAttributeSet* AfterAttributes = UAshenRelayCombatStatics::GetAttributeSet(TargetASC);
		const float After = AfterAttributes ? AfterAttributes->GetStamina() : Before;
		// D12-09: an Ember Echo also charges Ember Energy for the echoing player.
		UAshenRelayCombatStatics::AddEmberEnergy(TargetASC, EmberEchoEnergy);
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][%s][EmberEcho] World=%s Source=%s Target=%s PlayerSlot=%d Before=%.1f After=%.1f Restored=%.1f EmberEnergy=%.1f"),
			*GetClass()->GetName(), *GetPathNameSafe(GetWorld()), *GetNameSafe(SourceASC->GetAvatarActor()), *GetNameSafe(PlayerPawn), State->GetPlayerSlot(), Before, After, After - Before,
			AfterAttributes ? AfterAttributes->GetEmberEnergy() : 0.f);
	}
}

void UAshenRelayCinderLanceAbility::OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target)
{
	ConsumeEmberMarkAndEcho(SourceASC, Target, EmberEchoStamina);
}

UAshenRelayEmberMendAbility::UAshenRelayEmberMendAbility()
{
	CostGameplayEffectClass = UAshenRelayEmberMendCostEffect::StaticClass();
	CooldownGameplayEffectClass = UAshenRelayEmberMendCooldownEffect::StaticClass();
	SetAssetTags(FGameplayTagContainer(AshenRelayGameplayTags::Ability_EmberMend));
}

void UAshenRelayEmberMendAbility::CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const
{
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FVector Origin = Avatar->GetActorLocation();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		if (!IsValid(Candidate) || Candidate->IsActorBeingDestroyed())
		{
			continue;
		}
		const AAshenRelayPlayerState* State = Candidate->GetPlayerState<AAshenRelayPlayerState>();
		if (!State || (State->GetPlayerSlot() != 0 && State->GetPlayerSlot() != 1) || State->IsDead())
		{
			continue;
		}
		// The caster always receives the mend; a living teammate must be inside the heal radius.
		if (Candidate != Avatar)
		{
			const FVector Delta = Candidate->GetActorLocation() - Origin;
			if (FMath::Abs(Delta.Z) > SkillVerticalTolerance || Delta.SizeSquared2D() > HealRadius * HealRadius)
			{
				continue;
			}
		}
		OutTargets.AddUnique(Candidate);
	}
}

float UAshenRelayEmberMendAbility::ApplySkillToTarget(UAbilitySystemComponent* SourceASC, AActor* Target, float RawAmount) const
{
	UAbilitySystemComponent* TargetASC = SourceASC && Target ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target) : nullptr;
	const UAshenRelayAttributeSet* BeforeAttributes = TargetASC ? UAshenRelayCombatStatics::GetAttributeSet(TargetASC) : nullptr;
	if (!IsValid(TargetASC) || !SourceASC || !BeforeAttributes)
	{
		return 0.f;
	}

	const float Before = BeforeAttributes->GetStamina();
	FGameplayEffectSpecHandle Handle = SourceASC->MakeOutgoingSpec(UAshenRelayStaminaRestoreEffect::StaticClass(), 1.f, SourceASC->MakeEffectContext());
	if (!Handle.IsValid() || !Handle.Data.IsValid())
	{
		return 0.f;
	}
	Handle.Data->SetSetByCallerMagnitude(AshenRelayGameplayTags::Data_Heal, FMath::Max(0.f, RawAmount));
	SourceASC->ApplyGameplayEffectSpecToTarget(*Handle.Data, TargetASC);

	// D12-06 余烬护幕：Ember Mend 同时为被治疗目标施加约 4 秒的减伤状态（State.EmberWard，受击 -30%）。
	{
		FGameplayEffectSpecHandle WardHandle = SourceASC->MakeOutgoingSpec(UAshenRelayEmberWardEffect::StaticClass(), 1.f, SourceASC->MakeEffectContext());
		if (WardHandle.IsValid() && WardHandle.Data.IsValid())
		{
			SourceASC->ApplyGameplayEffectSpecToTarget(*WardHandle.Data, TargetASC);
			if (AAshenRelayPlayerState* TargetState = Cast<AAshenRelayPlayerState>(TargetASC->GetOwnerActor()))
			{
				TargetState->ApplyEmberWard(UAshenRelayEmberWardEffect::WardDurationSeconds);
			}
		}
	}

	const UAshenRelayAttributeSet* AfterAttributes = UAshenRelayCombatStatics::GetAttributeSet(TargetASC);
	const float After = AfterAttributes ? AfterAttributes->GetStamina() : Before;
	return FMath::Max(0.f, After - Before);
}

UAshenRelayCinderFlareAbility::UAshenRelayCinderFlareAbility()
{
	CostGameplayEffectClass = UAshenRelayCinderFlareCostEffect::StaticClass();
	CooldownGameplayEffectClass = UAshenRelayCinderFlareCooldownEffect::StaticClass();
	SetAssetTags(FGameplayTagContainer(AshenRelayGameplayTags::Ability_CinderFlare));
}

void UAshenRelayCinderFlareAbility::CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const
{
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FVector Origin = Avatar->GetActorLocation();
	const FVector Forward = Avatar->GetActorForwardVector().GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		return;
	}
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(HalfAngleDegrees, 0.f, 180.f)));
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		const FVector Delta = Candidate->GetActorLocation() - Origin;
		const FVector Delta2D(Delta.X, Delta.Y, 0.f);
		const float Distance = Delta2D.Size();
		if (FMath::Abs(Delta.Z) > SkillVerticalTolerance || Distance > Range || Distance <= 1.f)
		{
			continue;
		}
		if (FVector::DotProduct(Delta2D / Distance, Forward) < MinDot)
		{
			continue;
		}
		AppendSkillTarget(Avatar, Origin, Candidate, OutTargets);
	}
}

float UAshenRelayCinderFlareAbility::GetTargetDamageMultiplier(const AActor* Target) const
{
	const AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target);
	return Enemy && Enemy->IsEmberMarked() ? ResonanceMultiplier : 1.f;
}

void UAshenRelayCinderFlareAbility::OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target)
{
	ConsumeEmberMarkAndEcho(SourceASC, Target, EmberEchoStamina);
}

UAshenRelayEmberRequiemAbility::UAshenRelayEmberRequiemAbility()
{
	CostGameplayEffectClass = UAshenRelayUltimateCostEffect::StaticClass();
	CooldownGameplayEffectClass = UAshenRelayRequiemCooldownEffect::StaticClass();
	SetAssetTags(FGameplayTagContainer(AshenRelayGameplayTags::Ability_EmberRequiem));
}

void UAshenRelayEmberRequiemAbility::CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const
{
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FVector Origin = Avatar->GetActorLocation();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		if (!IsValid(Candidate) || Candidate->IsActorBeingDestroyed())
		{
			continue;
		}
		const FVector Delta = Candidate->GetActorLocation() - Origin;
		if (const AAshenRelayPlayerState* State = Candidate->GetPlayerState<AAshenRelayPlayerState>())
		{
			if ((State->GetPlayerSlot() != 0 && State->GetPlayerSlot() != 1) || State->IsDead())
			{
				continue;
			}
			// The caster always receives the heal/ward; a living seated teammate must be inside AllyRadius.
			if (Candidate != Avatar && (FMath::Abs(Delta.Z) > SkillVerticalTolerance || Delta.SizeSquared2D() > AllyRadius * AllyRadius))
			{
				continue;
			}
			OutTargets.AddUnique(Candidate);
			continue;
		}
		if (FMath::Abs(Delta.Z) > SkillVerticalTolerance || Delta.SizeSquared2D() > EnemyRadius * EnemyRadius)
		{
			continue;
		}
		AppendSkillTarget(Avatar, Origin, Candidate, OutTargets);
	}
}

float UAshenRelayEmberRequiemAbility::ApplySkillToTarget(UAbilitySystemComponent* SourceASC, AActor* Target, float RawAmount) const
{
	UAbilitySystemComponent* TargetASC = SourceASC && Target ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target) : nullptr;
	const APawn* TargetPawn = Cast<APawn>(Target);
	if (TargetPawn && TargetPawn->GetPlayerState<AAshenRelayPlayerState>())
	{
		const UAshenRelayAttributeSet* BeforeAttributes = TargetASC ? UAshenRelayCombatStatics::GetAttributeSet(TargetASC) : nullptr;
		if (!IsValid(TargetASC) || !BeforeAttributes)
		{
			return 0.f;
		}
		const float Before = BeforeAttributes->GetStamina();
		FGameplayEffectSpecHandle HealHandle = SourceASC->MakeOutgoingSpec(UAshenRelayStaminaRestoreEffect::StaticClass(), 1.f, SourceASC->MakeEffectContext());
		if (!HealHandle.IsValid() || !HealHandle.Data.IsValid())
		{
			return 0.f;
		}
		HealHandle.Data->SetSetByCallerMagnitude(AshenRelayGameplayTags::Data_Heal, FMath::Max(0.f, AllyHeal));
		SourceASC->ApplyGameplayEffectSpecToTarget(*HealHandle.Data, TargetASC);

		FGameplayEffectSpecHandle WardHandle = SourceASC->MakeOutgoingSpec(UAshenRelayEmberWardEffect::StaticClass(), 1.f, SourceASC->MakeEffectContext());
		if (WardHandle.IsValid() && WardHandle.Data.IsValid())
		{
			SourceASC->ApplyGameplayEffectSpecToTarget(*WardHandle.Data, TargetASC);
			if (AAshenRelayPlayerState* TargetState = Cast<AAshenRelayPlayerState>(TargetASC->GetOwnerActor()))
			{
				TargetState->ApplyEmberWard(UAshenRelayEmberWardEffect::WardDurationSeconds);
			}
		}

		const UAshenRelayAttributeSet* AfterAttributes = UAshenRelayCombatStatics::GetAttributeSet(TargetASC);
		const float After = AfterAttributes ? AfterAttributes->GetStamina() : Before;
		return FMath::Max(0.f, After - Before);
	}
	return Super::ApplySkillToTarget(SourceASC, Target, RawAmount);
}

void UAshenRelayEmberRequiemAbility::OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target)
{
	if (AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target))
	{
		if (Enemy->GetEnemyHealth() > 0.f)
		{
			Enemy->ApplyEmberMark(EmberMarkDuration);
		}
	}
}

UAshenRelayCinderCataclysmAbility::UAshenRelayCinderCataclysmAbility()
{
	CostGameplayEffectClass = UAshenRelayUltimateCostEffect::StaticClass();
	CooldownGameplayEffectClass = UAshenRelayCataclysmCooldownEffect::StaticClass();
	SetAssetTags(FGameplayTagContainer(AshenRelayGameplayTags::Ability_CinderCataclysm));
}

void UAshenRelayCinderCataclysmAbility::CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const
{
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FVector Origin = Avatar->GetActorLocation();
	const FVector Forward = Avatar->GetActorForwardVector().GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		return;
	}
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(HalfAngleDegrees, 0.f, 180.f)));
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		const FVector Delta = Candidate->GetActorLocation() - Origin;
		const FVector Delta2D(Delta.X, Delta.Y, 0.f);
		const float Distance = Delta2D.Size();
		if (FMath::Abs(Delta.Z) > SkillVerticalTolerance || Distance > Range || Distance <= 1.f)
		{
			continue;
		}
		if (FVector::DotProduct(Delta2D / Distance, Forward) < MinDot)
		{
			continue;
		}
		AppendSkillTarget(Avatar, Origin, Candidate, OutTargets);
	}
}

float UAshenRelayCinderCataclysmAbility::GetTargetDamageMultiplier(const AActor* Target) const
{
	const AAshenRelayEnemy* Enemy = Cast<AAshenRelayEnemy>(Target);
	return Enemy && Enemy->IsEmberMarked() ? ResonanceMultiplier : 1.f;
}

void UAshenRelayCinderCataclysmAbility::OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target)
{
	ConsumeEmberMarkAndEcho(SourceASC, Target, EmberEchoStamina);
}
