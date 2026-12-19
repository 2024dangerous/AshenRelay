// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayCombatStatics.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayGameplayEffects.h"
#include "AshenRelayGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

const UAshenRelayAttributeSet* UAshenRelayCombatStatics::GetAttributeSet(UAbilitySystemComponent* ASC)
{
	return ASC ? ASC->GetSet<UAshenRelayAttributeSet>() : nullptr;
}

bool UAshenRelayCombatStatics::ApplyDamage(UAbilitySystemComponent* SourceASC, UAbilitySystemComponent* TargetASC, float Amount)
{
	if (!IsValid(TargetASC) || !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return false;
	}

	AActor* TargetOwner = TargetASC->GetOwnerActor();
	if (!IsValid(TargetOwner) || !TargetOwner->HasAuthority())
	{
		return false;
	}

	if (TargetASC->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead))
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayCombatStatics][ApplyDamage][RejectedDead] World=%s Target=%s Amount=%.1f"),
			*GetPathNameSafe(TargetOwner->GetWorld()), *GetNameSafe(TargetOwner), Amount);
		return false;
	}

	if (!SourceASC)
	{
		SourceASC = TargetASC;
	}

	AActor* SourceOwner = IsValid(SourceASC) ? SourceASC->GetOwnerActor() : nullptr;
	const UAshenRelayAttributeSet* AttributeSet = GetAttributeSet(TargetASC);
	if (!IsValid(SourceOwner) || !SourceOwner->HasAuthority() || SourceOwner->GetWorld() != TargetOwner->GetWorld()
		|| !AttributeSet || !(AttributeSet->GetHealth() > 0.f))
	{
		return false;
	}
	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	Context.AddInstigator(SourceOwner, SourceOwner);

	FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(UAshenRelayDamageEffect::StaticClass(), 1.f, Context);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		return false;
	}

	SpecHandle.Data->SetSetByCallerMagnitude(AshenRelayGameplayTags::Data_Damage, Amount);

	const float HealthBefore = AttributeSet->GetHealth();

	SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data, TargetASC);

	const float HealthAfter = AttributeSet->GetHealth();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][UAshenRelayCombatStatics][ApplyDamage] World=%s Source=%s Target=%s Amount=%.1f HealthBefore=%.1f HealthAfter=%.1f"),
		*GetPathNameSafe(TargetOwner->GetWorld()), *GetNameSafe(SourceOwner), *GetNameSafe(TargetOwner), Amount, HealthBefore, HealthAfter);
	return HealthAfter < HealthBefore;
}
