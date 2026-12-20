// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayStrikeAbility.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayGameplayEffects.h"
#include "AshenRelayGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UAshenRelayStrikeAbility::UAshenRelayStrikeAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

	CostGameplayEffectClass = UAshenRelayStrikeCostEffect::StaticClass();
	CooldownGameplayEffectClass = UAshenRelayStrikeCooldownEffect::StaticClass();

	SetAssetTags(FGameplayTagContainer(AshenRelayGameplayTags::Ability_Strike));
	ActivationBlockedTags.AddTag(AshenRelayGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(AshenRelayGameplayTags::State_Downed);
	ActivationBlockedTags.AddTag(AshenRelayGameplayTags::State_Control_Stunned);
}

bool UAshenRelayStrikeAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// Guard against a missing/mismatched avatar or no authority; ServerOnly GAS checks handle most of this,
	// but keeping the check here gives a clear diagnostic before any resource is committed.
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!AvatarActor || !ASC || !AvatarActor->HasAuthority())
	{
		return false;
	}

	if (ASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead))
	{
		return false;
	}

	return true;
}

void UAshenRelayStrikeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	UAbilitySystemComponent* SourceASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	AActor* TargetActor = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;

	const UAshenRelayAttributeSet* SourceAttributes = UAshenRelayCombatStatics::GetAttributeSet(SourceASC);
	UAbilitySystemComponent* TargetASC = IsValid(TargetActor) ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor) : nullptr;
	const UAshenRelayAttributeSet* TargetAttributes = UAshenRelayCombatStatics::GetAttributeSet(TargetASC);

	auto Reject = [&](const TCHAR* Reason)
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayStrikeAbility][Rejected] World=%s Source=%s Target=%s Reason=%s Stamina=%.1f"),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(AvatarActor), *GetNameSafe(TargetActor), Reason,
			SourceAttributes ? SourceAttributes->GetStamina() : 0.f);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	};

	if (!AvatarActor || !SourceASC || !TargetASC || TargetActor == AvatarActor || SourceASC == TargetASC
		|| !AvatarActor->HasAuthority() || !TargetAttributes || !(TargetAttributes->GetHealth() > 0.f)
		|| !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f)
	{
		Reject(TEXT("InvalidTargetOrAuthority"));
		return;
	}

	if (TargetASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead))
	{
		Reject(TEXT("TargetDead"));
		return;
	}

	if (SourceASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Downed)
		|| SourceASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Control_Stunned))
	{
		Reject(TEXT("SourceControlState"));
		return;
	}

	// CommitAbility validates cost and cooldown one last time and applies both GameplayEffects. If it fails,
	// neither stamina nor cooldown nor damage is changed.
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		Reject(TEXT("CommitFailed"));
		return;
	}

	const bool bApplied = UAshenRelayCombatStatics::ApplyDamage(SourceASC, TargetASC, DamageAmount, EAshenRelayHitFeedbackKind::PlayerBasic);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayStrikeAbility][Activated] World=%s Source=%s Target=%s Damage=%.1f Applied=%d SourceStamina=%.1f TargetHealth=%.1f"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(AvatarActor), *GetNameSafe(TargetActor), DamageAmount, bApplied ? 1 : 0,
		SourceAttributes ? SourceAttributes->GetStamina() : 0.f, TargetAttributes ? TargetAttributes->GetHealth() : 0.f);

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
