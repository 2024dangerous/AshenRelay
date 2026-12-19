// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshenRelayCombatStatics.generated.h"

class UAbilitySystemComponent;
class UAshenRelayAttributeSet;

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
	static bool ApplyDamage(UAbilitySystemComponent* SourceASC, UAbilitySystemComponent* TargetASC, float Amount);

	static const UAshenRelayAttributeSet* GetAttributeSet(UAbilitySystemComponent* ASC);
};
