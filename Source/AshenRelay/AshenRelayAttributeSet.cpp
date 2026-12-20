// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayAttributeSet.h"
#include "AshenRelay.h"
#include "AshenRelayGameplayTags.h"
#include "GameplayEffectExtension.h"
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
	InitHealth(DefaultMaxHealth);
	InitMaxHealth(DefaultMaxHealth);
	InitStamina(DefaultMaxStamina);
	InitMaxStamina(DefaultMaxStamina);
	InitEmberEnergy(0.f);
	InitMaxEmberEnergy(DefaultMaxEmberEnergy);
	InitIncomingDamage(0.f);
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
	DOREPLIFETIME_CONDITION_NOTIFY(UAshenRelayAttributeSet, EmberEnergy, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAshenRelayAttributeSet, MaxEmberEnergy, COND_None, REPNOTIFY_Always);
}

namespace
{
	template <typename AttributeSetT>
	void ClampAshenRelayBaseAttribute(const AttributeSetT& Set, const FGameplayAttribute& Attribute, float& NewValue)
	{
		if (Attribute == Set.GetHealthAttribute())
		{
			NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(0.f, Set.GetMaxHealth()));
		}
		else if (Attribute == Set.GetStaminaAttribute())
		{
			NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(0.f, Set.GetMaxStamina()));
		}
		else if (Attribute == Set.GetEmberEnergyAttribute())
		{
			NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(0.f, Set.GetMaxEmberEnergy()));
		}
		else if (Attribute == Set.GetMaxHealthAttribute() || Attribute == Set.GetMaxStaminaAttribute()
			|| Attribute == Set.GetMaxEmberEnergyAttribute())
		{
			NewValue = FMath::Max(0.f, NewValue);
		}
		else if (Attribute == Set.GetIncomingDamageAttribute())
		{
			NewValue = FMath::Max(0.f, NewValue);
		}
	}
}

void UAshenRelayAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	// D12-08: instant GE modifiers (Ember Echo / Ember Mend stamina restore, IncomingDamage) write the BaseValue
	// through SetAttributeBaseValue, which only invokes PreAttributeBaseChange. Clamp the base here too so overheal
	// at full stamina/health never becomes hidden resource that later costs could consume.
	ClampAshenRelayBaseAttribute(*this, Attribute, NewValue);
}

void UAshenRelayAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	ClampAshenRelayBaseAttribute(*this, Attribute, NewValue);
}

void UAshenRelayAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	// Damage, direct base writes and max-health clamps all converge here.
	if (Attribute == GetHealthAttribute() && OldValue > 0.f && NewValue <= 0.f)
	{
		const auto* ASC = GetOwningAbilitySystemComponent();
		const AActor* Owner = ASC ? ASC->GetOwnerActor() : nullptr;
		if (Owner && Owner->HasAuthority())
		{
			OnHealthDepleted.Broadcast();
		}
	}
	// Keep current resources within their maxima if a max attribute is lowered by an effect. Setting Health/Stamina
	// here only triggers their own PostAttributeChange, so there is no recursion.
	if (Attribute == GetMaxHealthAttribute() && GetHealth() > NewValue)
	{
		SetHealth(FMath::Max(0.f, NewValue));
	}
	else if (Attribute == GetMaxStaminaAttribute() && GetStamina() > NewValue)
	{
		SetStamina(FMath::Max(0.f, NewValue));
	}
	else if (Attribute == GetMaxEmberEnergyAttribute() && GetEmberEnergy() > NewValue)
	{
		SetEmberEnergy(FMath::Max(0.f, NewValue));
	}

	if (Attribute == GetHealthAttribute() || Attribute == GetStaminaAttribute()
		|| Attribute == GetMaxHealthAttribute() || Attribute == GetMaxStaminaAttribute())
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][PostAttributeChange] World=%s Owner=%s Attribute=%s Old=%.1f New=%.1f"),
			*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), *Attribute.GetName(), OldValue, NewValue);
	}
}

void UAshenRelayAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	if (Data.EvaluatedData.Attribute != GetIncomingDamageAttribute())
	{
		return;
	}

	const float LocalDamage = FMath::Max(0.f, GetIncomingDamage());
	SetIncomingDamage(0.f);

	if (LocalDamage <= 0.f)
	{
		return;
	}

	const float OldHealth = GetHealth();
	const float NewHealth = FMath::Clamp(OldHealth - LocalDamage, 0.f, FMath::Max(0.f, GetMaxHealth()));
	SetHealth(NewHealth);

	AActor* SourceActor = Data.EffectSpec.GetContext().GetInstigator();
	if (OldHealth > GetHealth())
	{
		OnDamageResolved.Broadcast(SourceActor, OldHealth - GetHealth());
	}
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][DamageApplied] World=%s Owner=%s Source=%s Damage=%.1f OldHealth=%.1f NewHealth=%.1f"),
		*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), *GetNameSafe(SourceActor), LocalDamage, OldHealth, NewHealth);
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

void UAshenRelayAttributeSet::OnRep_EmberEnergy(const FGameplayAttributeData& OldEmberEnergy)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAshenRelayAttributeSet, EmberEnergy, OldEmberEnergy);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][OnRep_EmberEnergy] World=%s Owner=%s Old=%.1f New=%.1f"),
		*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), OldEmberEnergy.GetCurrentValue(), EmberEnergy.GetCurrentValue());
}

void UAshenRelayAttributeSet::OnRep_MaxEmberEnergy(const FGameplayAttributeData& OldMaxEmberEnergy)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAshenRelayAttributeSet, MaxEmberEnergy, OldMaxEmberEnergy);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayAttributeSet][OnRep_MaxEmberEnergy] World=%s Owner=%s Old=%.1f New=%.1f"),
		*DescribeAttributeWorld(this), *DescribeAttributeOwner(this), OldMaxEmberEnergy.GetCurrentValue(), MaxEmberEnergy.GetCurrentValue());
}
