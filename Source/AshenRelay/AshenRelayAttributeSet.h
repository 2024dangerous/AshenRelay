// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AshenRelayAttributeSet.generated.h"

#define ASHENRELAY_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 *  Player attribute set owned by AAshenRelayPlayerState's AbilitySystemComponent.
 *
 *  D01-02 only establishes the data + replication plumbing (separate RepNotify per attribute) so that
 *  attribute changes can be observed on every client before gameplay rules exist. The starting values are
 *  placeholders; D03 defines how health/stamina are consumed, restored and clamped by rules.
 */
UCLASS()
class UAshenRelayAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UAshenRelayAttributeSet();

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|Attributes", ReplicatedUsing = OnRep_Health)
	FGameplayAttributeData Health;
	ASHENRELAY_ATTRIBUTE_ACCESSORS(UAshenRelayAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|Attributes", ReplicatedUsing = OnRep_MaxHealth)
	FGameplayAttributeData MaxHealth;
	ASHENRELAY_ATTRIBUTE_ACCESSORS(UAshenRelayAttributeSet, MaxHealth)

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|Attributes", ReplicatedUsing = OnRep_Stamina)
	FGameplayAttributeData Stamina;
	ASHENRELAY_ATTRIBUTE_ACCESSORS(UAshenRelayAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|Attributes", ReplicatedUsing = OnRep_MaxStamina)
	FGameplayAttributeData MaxStamina;
	ASHENRELAY_ATTRIBUTE_ACCESSORS(UAshenRelayAttributeSet, MaxStamina)

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	/** Each attribute has its own RepNotify (rather than one coarse "all attributes changed") so D03/D07 can measure per-attribute update timing. */
	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldHealth);

	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth);

	UFUNCTION()
	void OnRep_Stamina(const FGameplayAttributeData& OldStamina);

	UFUNCTION()
	void OnRep_MaxStamina(const FGameplayAttributeData& OldMaxStamina);
};
