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
	/** Applies an instant Data.Damage effect to TargetASC. Returns false on non-authority, dead target, invalid amount or missing ASC. */
	static bool ApplyDamage(UAbilitySystemComponent* SourceASC, UAbilitySystemComponent* TargetASC, float Amount);

	static const UAshenRelayAttributeSet* GetAttributeSet(UAbilitySystemComponent* ASC);
};
