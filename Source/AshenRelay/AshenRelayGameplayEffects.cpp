// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameplayEffects.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayGameplayTags.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

void UAshenRelayGameplayEffectBase::AddAssetTag(const FGameplayTag& Tag)
{
	AddAssetTags({ Tag });
}

void UAshenRelayGameplayEffectBase::AddAssetTags(const TArray<FGameplayTag>& Tags)
{
	FInheritedTagContainer TagChanges;
	for (const FGameplayTag& Tag : Tags)
	{
		TagChanges.AddTag(Tag);
	}

	UAssetTagsGameplayEffectComponent* Component = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("AssetTags"));
	Component->SetAndApplyAssetTagChanges(TagChanges);
	GEComponents.Add(Component);
}

void UAshenRelayGameplayEffectBase::AddGrantedTags(const TArray<FGameplayTag>& Tags)
{
	FInheritedTagContainer TagChanges;
	for (const FGameplayTag& Tag : Tags)
	{
		TagChanges.AddTag(Tag);
	}

	UTargetTagsGameplayEffectComponent* Component = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTags"));
	Component->SetAndApplyTargetTagChanges(TagChanges);
	GEComponents.Add(Component);
}

namespace
{
	FGameplayModifierInfo MakeAdditiveModifier(const FGameplayAttribute& Attribute, float Magnitude)
	{
		FGameplayModifierInfo Modifier;
		Modifier.Attribute = Attribute;
		Modifier.ModifierOp = EGameplayModOp::Additive;
		Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(Magnitude));
		return Modifier;
	}

	FGameplayModifierInfo MakeSetByCallerModifier(const FGameplayAttribute& Attribute, const FGameplayTag& DataTag)
	{
		FSetByCallerFloat SetByCaller;
		SetByCaller.DataTag = DataTag;

		FGameplayModifierInfo Modifier;
		Modifier.Attribute = Attribute;
		Modifier.ModifierOp = EGameplayModOp::Additive;
		Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);
		return Modifier;
	}
}

UAshenRelayStrikeCostEffect::UAshenRelayStrikeCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeAdditiveModifier(UAshenRelayAttributeSet::GetStaminaAttribute(), -20.f));
}

UAshenRelayStrikeCooldownEffect::UAshenRelayStrikeCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(5.f));

	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
	AddGrantedTags({ AshenRelayGameplayTags::Cooldown_Strike });
}

UAshenRelayDamageEffect::UAshenRelayDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeSetByCallerModifier(UAshenRelayAttributeSet::GetIncomingDamageAttribute(), AshenRelayGameplayTags::Data_Damage));
}

UAshenRelayDeathStateEffect::UAshenRelayDeathStateEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Clear);
	AddGrantedTags({ AshenRelayGameplayTags::State_Dead });
}

UAshenRelayTemporaryCombatStateEffect::UAshenRelayTemporaryCombatStateEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(60.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Clear);
	AddGrantedTags({
		AshenRelayGameplayTags::State_Downed,
		AshenRelayGameplayTags::State_Control_Stunned,
		AshenRelayGameplayTags::State_Combo
	});
}

UAshenRelayTemporaryBuffEffect::UAshenRelayTemporaryBuffEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(60.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Clear);
	Modifiers.Add(MakeAdditiveModifier(UAshenRelayAttributeSet::GetMaxStaminaAttribute(), 20.f));
}

UAshenRelayNovaCostEffect::UAshenRelayNovaCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeAdditiveModifier(UAshenRelayAttributeSet::GetStaminaAttribute(), -30.f));
}

UAshenRelayNovaCooldownEffect::UAshenRelayNovaCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(5.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
	AddGrantedTags({ AshenRelayGameplayTags::Cooldown_Nova });
}

UAshenRelayLanceCostEffect::UAshenRelayLanceCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeAdditiveModifier(UAshenRelayAttributeSet::GetStaminaAttribute(), -25.f));
}

UAshenRelayLanceCooldownEffect::UAshenRelayLanceCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(4.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
	AddGrantedTags({ AshenRelayGameplayTags::Cooldown_Lance });
}

UAshenRelayEmberMendCostEffect::UAshenRelayEmberMendCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeAdditiveModifier(UAshenRelayAttributeSet::GetStaminaAttribute(), -20.f));
}

UAshenRelayEmberMendCooldownEffect::UAshenRelayEmberMendCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(8.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
	AddGrantedTags({ AshenRelayGameplayTags::Cooldown_EmberMend });
}

UAshenRelayStaminaRestoreEffect::UAshenRelayStaminaRestoreEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeSetByCallerModifier(UAshenRelayAttributeSet::GetStaminaAttribute(), AshenRelayGameplayTags::Data_Heal));
}

UAshenRelayEmberWardEffect::UAshenRelayEmberWardEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(UAshenRelayEmberWardEffect::WardDurationSeconds));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Clear);
	AddGrantedTags({ AshenRelayGameplayTags::State_EmberWard });
}

UAshenRelayCinderFlareCostEffect::UAshenRelayCinderFlareCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeAdditiveModifier(UAshenRelayAttributeSet::GetStaminaAttribute(), -15.f));
}

UAshenRelayCinderFlareCooldownEffect::UAshenRelayCinderFlareCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(6.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
	AddGrantedTags({ AshenRelayGameplayTags::Cooldown_CinderFlare });
}

UAshenRelayUltimateCostEffect::UAshenRelayUltimateCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeAdditiveModifier(UAshenRelayAttributeSet::GetEmberEnergyAttribute(), -100.f));
}

UAshenRelayEmberEnergyGainEffect::UAshenRelayEmberEnergyGainEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(MakeSetByCallerModifier(UAshenRelayAttributeSet::GetEmberEnergyAttribute(), AshenRelayGameplayTags::Data_Energy));
}

UAshenRelayRequiemCooldownEffect::UAshenRelayRequiemCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(12.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
	AddGrantedTags({ AshenRelayGameplayTags::Cooldown_EmberRequiem });
}

UAshenRelayCataclysmCooldownEffect::UAshenRelayCataclysmCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(10.f));
	AddAssetTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
	AddGrantedTags({ AshenRelayGameplayTags::Cooldown_CinderCataclysm });
}
