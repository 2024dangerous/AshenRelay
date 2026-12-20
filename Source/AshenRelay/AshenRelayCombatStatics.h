// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshenRelayCombatStatics.generated.h"

class UAbilitySystemComponent;
class UAshenRelayAttributeSet;

/** D11-01: source of a damage event, used to color the client-side floating damage number. */
UENUM(BlueprintType)
enum class EAshenRelayHitFeedbackKind : uint8
{
	PlayerBasic,
	PlayerSkill,
	EnemyMelee,
	BossAttack,
	Debug,
	/** D11-02: R ultimate skill damage (larger, hotter floating number). */
	PlayerUltimate
};

/**
 * Server-authoritative combat helpers shared by abilities and diagnostics. All damage enters the GAS pipeline
 * through UAshenRelayDamageEffect; only the authority is allowed to send the request.
 */
UCLASS()
class UAshenRelayCombatStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** True only when the instant Data.Damage effect causes a net Health decrease. */
	static bool ApplyDamage(UAbilitySystemComponent* SourceASC, UAbilitySystemComponent* TargetASC, float Amount,
		EAshenRelayHitFeedbackKind FeedbackKind = EAshenRelayHitFeedbackKind::PlayerBasic);

	/**
	 * D12-09: server-authoritative Ember Energy gain. Applies the native Data.Energy instant effect to TargetASC
	 * (clamped by AttributeSet to [0, MaxEmberEnergy]) and returns the actual increase (0 when rejected).
	 */
	static float AddEmberEnergy(UAbilitySystemComponent* TargetASC, float Amount);

	static const UAshenRelayAttributeSet* GetAttributeSet(UAbilitySystemComponent* ASC);
};
