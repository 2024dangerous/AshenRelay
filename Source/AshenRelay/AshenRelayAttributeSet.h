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

DECLARE_MULTICAST_DELEGATE(FOnAshenRelayHealthDepleted);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnRelayDamageResolved, AActor*, float);

/**
 *  Player attribute set owned by AAshenRelayPlayerState's AbilitySystemComponent.
 *
 *  D03 defines the rules: Health/Stamina are clamped to their maxima, IncomingDamage is a non-replicated meta
 *  attribute that converts an instant damage GameplayEffect into Health loss, and reaching zero Health notifies
 *  the owning PlayerState (server only) through OnHealthDepleted.
 */
UCLASS()
class UAshenRelayAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UAshenRelayAttributeSet();

	static constexpr float DefaultMaxHealth = 100.f;
	static constexpr float DefaultMaxStamina = 100.f;
	static constexpr float DefaultMaxEmberEnergy = 100.f;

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

	/** D12-09 Ember Energy: 0..MaxEmberEnergy, gained from hits/Echo, spent by the R ultimate; cleared on respawn. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|Attributes", ReplicatedUsing = OnRep_EmberEnergy)
	FGameplayAttributeData EmberEnergy;
	ASHENRELAY_ATTRIBUTE_ACCESSORS(UAshenRelayAttributeSet, EmberEnergy)

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|Attributes", ReplicatedUsing = OnRep_MaxEmberEnergy)
	FGameplayAttributeData MaxEmberEnergy;
	ASHENRELAY_ATTRIBUTE_ACCESSORS(UAshenRelayAttributeSet, MaxEmberEnergy)

	/** Meta attribute: never replicated; consumed and cleared inside PostGameplayEffectExecute. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|Attributes")
	FGameplayAttributeData IncomingDamage;
	ASHENRELAY_ATTRIBUTE_ACCESSORS(UAshenRelayAttributeSet, IncomingDamage)

	/** Server-side notification on a positive-to-zero Health transition. */
	FOnAshenRelayHealthDepleted OnHealthDepleted;
	FOnRelayDamageResolved OnDamageResolved;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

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

	UFUNCTION()
	void OnRep_EmberEnergy(const FGameplayAttributeData& OldEmberEnergy);

	UFUNCTION()
	void OnRep_MaxEmberEnergy(const FGameplayAttributeData& OldMaxEmberEnergy);
};
