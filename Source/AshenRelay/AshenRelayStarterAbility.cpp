// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayStarterAbility.h"
#include "AshenRelay.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UAshenRelayStarterAbility::UAshenRelayStarterAbility()
{
	// One instance per player: the same instance is reused after a respawn and gets OnAvatarSet with the new pawn.
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// Only the server activates and ends this probe ability; clients only see its replicated ability spec.
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void UAshenRelayStarterAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const AActor* OwnerActor = ActorInfo ? ActorInfo->OwnerActor.Get() : nullptr;
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayStarterAbility][ActivateAbility] World=%s OwnerActor=%s AvatarActor=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(OwnerActor), *GetNameSafe(AvatarActor));

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// The probe has no duration or montage; end in the same frame so the next test activation is independent.
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UAshenRelayStarterAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayStarterAbility][EndAbility] World=%s AvatarActor=%s WasCancelled=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(AvatarActor), bWasCancelled ? 1 : 0);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
