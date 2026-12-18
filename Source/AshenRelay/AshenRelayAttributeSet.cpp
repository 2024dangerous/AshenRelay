// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayAttributeSet.h"
#include "AshenRelay.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

namespace
{
	FString DescribeAttributeOwner(const UAttributeSet* Set)
	{
		const UAbilitySystemComponent* ASC = Set ? Set->GetOwningAbilitySystemComponent() : nullptr;
		return GetNameSafe(ASC ? ASC->GetOwnerActor() : nullptr);
	}

	FString DescribeAttributeWorld(const UAttributeSet* Set)
	{
		const UAbilitySystemComponent* ASC = Set ? Set->GetOwningAbilitySystemComponent() : nullptr;
		const AActor* Owner = ASC ? ASC->GetOwnerActor() : nullptr;
		return GetPathNameSafe(Owner ? Owner->GetWorld() : nullptr);
	}
}

UAshenRelayAttributeSet::UAshenRelayAttributeSet()
{
	// Placeholder starting values for D01-02. D03 replaces this with data-driven initialization and rules.
	InitHealth(100.f);
	InitMaxHealth(100.f);
	InitStamina(100.f);
	InitMaxStamina(100.f);
}

void UAshenRelayAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// COND_None: every client mirrors the attribute. REPNOTIFY_Always: even a value that returns to the
	// previously seen number fires OnRep, so "changed then changed back" is never silently dropped.
	DOREPLIFETIME_CONDITION_NOTIFY(UAshenRelayAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAshenRelayAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAshenRelayAttributeSet, Stamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAshenRelayAttributeSet, MaxStamina, COND_None, REPNOTIFY_Always);
}

void UAshenRelayAttributeSet::OnRep_Health(const FGameplayAttributeData& OldHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAshenRelayAttributeSet, Health, OldHealth);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][OnRep_Health] World=%s Owner=%s Old=%.1f New=%.1f"),
		*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), OldHealth.GetCurrentValue(), Health.GetCurrentValue());
}

void UAshenRelayAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAshenRelayAttributeSet, MaxHealth, OldMaxHealth);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][OnRep_MaxHealth] World=%s Owner=%s Old=%.1f New=%.1f"),
		*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), OldMaxHealth.GetCurrentValue(), MaxHealth.GetCurrentValue());
}

void UAshenRelayAttributeSet::OnRep_Stamina(const FGameplayAttributeData& OldStamina)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAshenRelayAttributeSet, Stamina, OldStamina);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][OnRep_Stamina] World=%s Owner=%s Old=%.1f New=%.1f"),
		*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), OldStamina.GetCurrentValue(), Stamina.GetCurrentValue());
}

void UAshenRelayAttributeSet::OnRep_MaxStamina(const FGameplayAttributeData& OldMaxStamina)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAshenRelayAttributeSet, MaxStamina, OldMaxStamina);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][OnRep_MaxStamina] World=%s Owner=%s Old=%.1f New=%.1f"),
		*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), OldMaxStamina.GetCurrentValue(), MaxStamina.GetCurrentValue());
}
