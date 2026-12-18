// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AshenRelayStarterAbility.generated.h"

/**
 *  Lightweight long-term starter ability for D01-02.
 *
 *  It exists to prove the grant/delegate/activation plumbing: the server grants it exactly once when the
 *  PlayerState's ASC first binds an avatar, it survives pawn respawns and its activation is observed by the
 *  PlayerState's callback. It is server-only and ends immediately; D03 replaces it with real combat abilities.
 */
UCLASS()
class UAshenRelayStarterAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenRelayStarterAbility();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
};
