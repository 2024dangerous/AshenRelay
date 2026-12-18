// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "AshenRelayGameplayEffects.generated.h"

/**
 * Native GameplayEffect definitions for D03 combat rules. Keeping the core numbers and tag policy in C++
 * means the rules work in a headless dedicated server without depending on content assets.
 */

/**
 * Shared base for native GameplayEffects. GameplayEffectComponents must be created as default subobjects
 * inside constructors (UGameplayEffect::AddComponent uses NewObject, which is rejected during construction),
 * and then registered in GEComponents as UGameplayEffect::PostInitProperties expects.
 */
UCLASS(Abstract)
class UAshenRelayGameplayEffectBase : public UGameplayEffect
{
	GENERATED_BODY()

protected:
	void AddAssetTag(const FGameplayTag& Tag);
	void AddAssetTags(const TArray<FGameplayTag>& Tags);
	void AddGrantedTags(const TArray<FGameplayTag>& Tags);
};

/**
 * Instant stamina cost for the strike ability. The modifier is negative because GAS's CheckCost verifies
 * that current attribute + additive cost stays >= 0.
 */
UCLASS()
class UAshenRelayStrikeCostEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayStrikeCostEffect();
};

/**
 * Timed strike cooldown. It grants Cooldown.Strike to the target (GAS cooldown lookup matches owning tags)
 * and carries Effect.Respawn.Persist so PrepareForRespawn keeps it (and its remaining time) across respawns.
 */
UCLASS()
class UAshenRelayStrikeCooldownEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayStrikeCooldownEffect();
};

/**
 * Server-applied instant damage. It modifies the non-replicated IncomingDamage meta attribute by the
 * Data.Damage SetByCaller value; the AttributeSet converts it into Health loss in PostGameplayEffectExecute.
 */
UCLASS()
class UAshenRelayDamageEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayDamageEffect();
};

/**
 * Infinite death state. It grants State.Dead (blocking abilities and further damage) and is deliberately
 * left without Effect.Respawn.Persist, so PrepareForRespawn removes it together with the dead state.
 */
UCLASS()
class UAshenRelayDeathStateEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayDeathStateEffect();
};

/**
 * Temporary combat state used by D03 tests (downed/stunned/combo tags). It expires by duration and has no
 * Effect.Respawn.Persist tag, so the respawn cleanup path must remove it.
 */
UCLASS()
class UAshenRelayTemporaryCombatStateEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayTemporaryCombatStateEffect();
};

/**
 * Temporary stamina buff used by D03 tests. It has no Effect.Respawn.Persist tag, so respawn cleanup removes
 * it and the attribute returns to its unbuffed maximum.
 */
UCLASS()
class UAshenRelayTemporaryBuffEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayTemporaryBuffEffect();
};
