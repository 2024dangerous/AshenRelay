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

/** D12-01 Ember Nova stamina cost (-30): instant additive modifier, checked by GAS CheckCost before commit. */
UCLASS()
class UAshenRelayNovaCostEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayNovaCostEffect();
};

/**
 * D12-01 Ember Nova cooldown (5 s). Grants Cooldown.Nova and carries Effect.Respawn.Persist so the remaining
 * cooldown is kept by PrepareForRespawn while the skill itself stays granted.
 */
UCLASS()
class UAshenRelayNovaCooldownEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayNovaCooldownEffect();
};

/** D12-01 Cinder Lance stamina cost (-25). */
UCLASS()
class UAshenRelayLanceCostEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayLanceCostEffect();
};

/** D12-01 Cinder Lance cooldown (4 s), granting Cooldown.Lance and persisting across respawns. */
UCLASS()
class UAshenRelayLanceCooldownEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayLanceCooldownEffect();
};

/** D12-03 Ember Mend 体力消耗（-20）。 */
UCLASS()
class UAshenRelayEmberMendCostEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayEmberMendCostEffect();
};

/** D12-03 Ember Mend 冷却（8 秒），授予 Cooldown.EmberMend，跨重生保留剩余时间。 */
UCLASS()
class UAshenRelayEmberMendCooldownEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayEmberMendCooldownEffect();
};

/** D12-03 通用体力恢复：Instant 加法修改 Stamina，数值由 Data.Heal SetByCaller 提供。 */
UCLASS()
class UAshenRelayStaminaRestoreEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayStaminaRestoreEffect();
};

/**
 * D12-06 余烬护幕：4 秒临时防御状态，授予 State.EmberWard（受击伤害 -30%）。带 Effect.Respawn.Clear，
 * 重生时随其它临时效果一并清除（区别于跨重生保留的冷却）。
 */
UCLASS()
class UAshenRelayEmberWardEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	/** Shared duration used by the GE and the replicated HUD state (D12-07). */
	static constexpr float WardDurationSeconds = 4.f;

	UAshenRelayEmberWardEffect();
};

/** D12-03 Cinder Flare 体力消耗（-15）。 */
UCLASS()
class UAshenRelayCinderFlareCostEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayCinderFlareCostEffect();
};

/** D12-03 Cinder Flare 冷却（6 秒），授予 Cooldown.CinderFlare，跨重生保留剩余时间。 */
UCLASS()
class UAshenRelayCinderFlareCooldownEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayCinderFlareCooldownEffect();
};

/** D12-09 终极技能能量消耗（-100 Ember Energy），由 GAS CheckCost 校验能量是否充满。 */
UCLASS()
class UAshenRelayUltimateCostEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayUltimateCostEffect();
};

/** D12-09 余烬能量获取：Instant 加法修改 EmberEnergy，数值由 Data.Energy SetByCaller 提供，BaseValue 截断到 MaxEmberEnergy。 */
UCLASS()
class UAshenRelayEmberEnergyGainEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayEmberEnergyGainEffect();
};

/** D12-09 Ember Requiem 冷却（12 秒），授予 Cooldown.EmberRequiem，跨重生保留剩余时间。 */
UCLASS()
class UAshenRelayRequiemCooldownEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayRequiemCooldownEffect();
};

/** D12-09 Cinder Cataclysm 冷却（10 秒），授予 Cooldown.CinderCataclysm，跨重生保留剩余时间。 */
UCLASS()
class UAshenRelayCataclysmCooldownEffect : public UAshenRelayGameplayEffectBase
{
	GENERATED_BODY()

public:
	UAshenRelayCataclysmCooldownEffect();
};
