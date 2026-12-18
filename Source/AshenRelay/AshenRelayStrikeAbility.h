// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AshenRelayStrikeAbility.generated.h"

/**
 * D03 server-authoritative strike skill.
 *
 * Design:
 * - ServerOnly: only the server spends resources, starts cooldowns and applies damage. Clients receive the
 *   replicated ability spec and observe results through attributes/active effects.
 * - Cost (stamina) and cooldown are standard GAS GameplayEffects configured in the constructor, so
 *   TryActivateAbility/CommitAbility perform the authoritative checks before the ability executes.
 * - The target is supplied through FGameplayEventData::Target when the server triggers the ability (the D03
 *   diagnostic entry point uses this; D04's real input/target acquisition can use the same payload).
 * - The ability checks the target before committing, blocks while dead/downed/stunned, applies damage through
 *   UAshenRelayCombatStatics and ends in the same frame.
 */
UCLASS()
class UAshenRelayStrikeAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenRelayStrikeAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Combat")
	float DamageAmount = 40.f;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
