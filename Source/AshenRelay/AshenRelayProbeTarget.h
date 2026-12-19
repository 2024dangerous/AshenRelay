#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "AshenRelayProbeTarget.generated.h"

/** Stationary GAS fixture spawned only in the PIE server world. */
UCLASS(Transient, NotBlueprintable, NotPlaceable)
class AAshenRelayProbeTarget : public APawn, public IAbilitySystemInterface
{
	GENERATED_BODY()
public:
	AAshenRelayProbeTarget();
	virtual void BeginPlay() override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	UFUNCTION(BlueprintPure, Category="Probe")
	float GetProbeHealth() const;
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeReactions() const { return Reactions; }
private:
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Body;
	int32 Reactions = 0;
	FTimerHandle ResetPulse;
	void OnHealthChanged(const struct FOnAttributeChangeData& Change);
	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> ASC;
	UPROPERTY()
	TObjectPtr<class UAshenRelayAttributeSet> Attributes;
};
