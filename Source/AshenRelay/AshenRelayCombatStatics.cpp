// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayCombatStatics.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayGameState.h"
#include "AshenRelayGameplayEffects.h"
#include "AshenRelayGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

const UAshenRelayAttributeSet* UAshenRelayCombatStatics::GetAttributeSet(UAbilitySystemComponent* ASC)
{
	return ASC ? ASC->GetSet<UAshenRelayAttributeSet>() : nullptr;
}

bool UAshenRelayCombatStatics::ApplyDamage(UAbilitySystemComponent* SourceASC, UAbilitySystemComponent* TargetASC, float Amount,
	EAshenRelayHitFeedbackKind FeedbackKind)
{
	if (!IsValid(TargetASC) || !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return false;
	}

	AActor* TargetOwner = TargetASC->GetOwnerActor();
	if (!IsValid(TargetOwner) || !TargetOwner->HasAuthority())
	{
		return false;
	}

	if (TargetASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead))
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayCombatStatics][ApplyDamage][RejectedDead] World=%s Target=%s Amount=%.1f"),
			*GetPathNameSafe(TargetOwner->GetWorld()), *GetNameSafe(TargetOwner), Amount);
		return false;
	}

	if (!SourceASC)
	{
		SourceASC = TargetASC;
	}

	AActor* SourceOwner = IsValid(SourceASC) ? SourceASC->GetOwnerActor() : nullptr;
	const UAshenRelayAttributeSet* AttributeSet = GetAttributeSet(TargetASC);
	if (!IsValid(SourceOwner) || !SourceOwner->HasAuthority() || SourceOwner->GetWorld() != TargetOwner->GetWorld()
		|| !AttributeSet || !(AttributeSet->GetHealth() > 0.f))
	{
		return false;
	}
	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	Context.AddInstigator(SourceOwner, SourceOwner);

	FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(UAshenRelayDamageEffect::StaticClass(), 1.f, Context);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		return false;
	}

	// D12-06 余烬护幕：目标携带 State.EmberWard 时，实际受到伤害减 30%（例如 20 -> 14）。减伤在进入
	// SetByCaller 前完成，因此只影响对玩家（护幕仅施加给 Ember Mend 治疗的玩家）的受击，不改变技能/普攻输出。
	const bool bEmberWard = TargetASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_EmberWard);
	if (bEmberWard)
	{
		Amount *= 0.7f;
	}

	SpecHandle.Data->SetSetByCallerMagnitude(AshenRelayGameplayTags::Data_Damage, Amount);

	const float HealthBefore = AttributeSet->GetHealth();

	SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data, TargetASC);

	const float HealthAfter = AttributeSet->GetHealth();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayCombatStatics][ApplyDamage] World=%s Source=%s Target=%s Amount=%.1f Ward=%d HealthBefore=%.1f HealthAfter=%.1f"),
		*GetPathNameSafe(TargetOwner->GetWorld()), *GetNameSafe(SourceOwner), *GetNameSafe(TargetOwner), Amount, bEmberWard ? 1 : 0, HealthBefore, HealthAfter);
	if (HealthAfter < HealthBefore)
	{
		// D11-01: broadcast the authoritative damage event once so every client shows the same floating damage
		// number above the victim. Only real damage (net Health loss) produces feedback; rejected/immune hits do not.
		if (UWorld* World = TargetOwner->GetWorld())
		{
			if (AAshenRelayGameState* RelayState = World->GetGameState<AAshenRelayGameState>())
			{
				// Player ASCs live on the PlayerState (at the world origin); anchor the floater above the
				// visible avatar Pawn instead so both clients draw it over the victim.
				AActor* FeedbackTarget = TargetASC->GetAvatarActor();
				if (!IsValid(FeedbackTarget))
				{
					FeedbackTarget = TargetOwner;
				}
				const float HalfHeight = FMath::Max(80.f, FeedbackTarget->GetSimpleCollisionHalfHeight());
				const FVector Location = FeedbackTarget->GetActorLocation() + FVector(0.f, 0.f, HalfHeight + 20.f);
				RelayState->QueueHitFeedback(Location, Amount, FeedbackKind);
			}
		}
	}
	return HealthAfter < HealthBefore;
}

float UAshenRelayCombatStatics::AddEmberEnergy(UAbilitySystemComponent* TargetASC, float Amount)
{
	if (!IsValid(TargetASC) || !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return 0.f;
	}
	AActor* TargetOwner = TargetASC->GetOwnerActor();
	const UAshenRelayAttributeSet* AttributeSet = TargetOwner && TargetOwner->HasAuthority() ? GetAttributeSet(TargetASC) : nullptr;
	if (!AttributeSet)
	{
		return 0.f;
	}
	FGameplayEffectSpecHandle SpecHandle = TargetASC->MakeOutgoingSpec(UAshenRelayEmberEnergyGainEffect::StaticClass(), 1.f, TargetASC->MakeEffectContext());
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		return 0.f;
	}
	SpecHandle.Data->SetSetByCallerMagnitude(AshenRelayGameplayTags::Data_Energy, Amount);
	const float Before = AttributeSet->GetEmberEnergy();
	TargetASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data);
	const float After = AttributeSet->GetEmberEnergy();
	const float Gained = FMath::Max(0.f, After - Before);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayCombatStatics][EmberEnergy] World=%s Target=%s Requested=%.1f Before=%.1f After=%.1f Gained=%.1f"),
		*GetPathNameSafe(TargetOwner->GetWorld()), *GetNameSafe(TargetOwner), Amount, Before, After, Gained);
	return Gained;
}
