// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AshenRelayCombatStatics.h"

class UAbilitySystemComponent;

#include "AshenRelaySkillAbilities.generated.h"

/**
 * D12-01 base for the two player-role active skills.
 *
 * ServerOnly GAS ability: stamina cost and cooldown are native GameplayEffects committed before any damage,
 * so TryActivateAbility/CommitAbility perform the authoritative checks. Targets are non-player MeleeTarget
 * actors with a living AbilitySystemComponent (the same friendly-fire exclusion as basic attacks); each
 * subclass defines its own hit geometry. Damage goes through UAshenRelayCombatStatics so the Boss threat and
 * co-op break contributions use the existing damage pipeline. A successful cast multicasts a cosmetic cue.
 */
UCLASS(Abstract)
class UAshenRelayPlayerSkillAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenRelayPlayerSkillAbility();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	/** Base power before target multipliers (e.g. Boss Broken). For Ember Mend this is the stamina restored. */
	virtual float GetSkillDamage() const PURE_VIRTUAL(UAshenRelayPlayerSkillAbility::GetSkillDamage, return 0.f;);

	/** Cosmetic cue kind passed to AAshenRelayCharacter::MulticastSkill: 0 Ember Nova, 1 Cinder Lance, 2 Ember Mend, 3 Cinder Flare, 4 Ember Requiem, 5 Cinder Cataclysm. */
	virtual uint8 GetSkillKind() const PURE_VIRTUAL(UAshenRelayPlayerSkillAbility::GetSkillKind, return 255;);

	/** D11-02: hit-feedback floating number kind for damage dealt by this skill. */
	virtual EAshenRelayHitFeedbackKind GetHitFeedbackKind() const { return EAshenRelayHitFeedbackKind::PlayerSkill; }

	/**
	 * D12-09: Ember Energy gained per damaging hit on a non-player target. R ultimates override this to 0
	 * (spending energy must not refund itself).
	 */
	virtual float GetHitEnergyGain() const { return 15.f; }

	/** Gather living targets inside this skill's geometry (enemies for damage skills, players for Ember Mend). */
	virtual void CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const PURE_VIRTUAL(UAshenRelayPlayerSkillAbility::CollectSkillTargets, return;);

	/** Extra damage multiplier applied to this target on top of the base and Boss Broken multiplier. */
	virtual float GetTargetDamageMultiplier(const AActor* Target) const { return 1.f; }

	/**
	 * Server: apply this skill's effect to one collected target and return the applied amount (0 = no effect).
	 * Default deals damage through the shared combat pipeline; support skills such as Ember Mend override it.
	 */
	virtual float ApplySkillToTarget(UAbilitySystemComponent* SourceASC, AActor* Target, float RawAmount) const;

	/** Called on the server after damage was actually applied to this target (SourceASC is the caster's ASC). */
	virtual void OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target) {}

	/** Shared target validation (non-player MeleeTarget, living ASC, line of sight from Origin). */
	void AppendSkillTarget(const AActor* Avatar, const FVector& Origin, APawn* Candidate, TArray<AActor*>& OutTargets) const;

	/**
	 * D12-04/D12-05: consume Ember Mark on a living marked enemy and restore EchoStamina to every living seated
	 * player (caster included). No-op when the target is not a marked living enemy.
	 */
	void ConsumeEmberMarkAndEcho(UAbilitySystemComponent* SourceASC, AActor* Target, float EchoStamina) const;

	/** D12-09: Ember Energy restored to every living seated player when an Ember Echo triggers. */
	static constexpr float EmberEchoEnergy = 10.f;
};

/** Slot 0 skill: Ember Nova, a ground slam that damages every enemy around the caster and applies Ember Mark. */
UCLASS()
class UAshenRelayEmberNovaAbility : public UAshenRelayPlayerSkillAbility
{
	GENERATED_BODY()

public:
	UAshenRelayEmberNovaAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Damage = 30.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Radius = 340.f;

	/** Seconds a surviving hit enemy keeps the mark that Cinder Lance and Cinder Flare resonate with. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float EmberMarkDuration = 6.f;

protected:
	virtual float GetSkillDamage() const override { return Damage; }
	virtual uint8 GetSkillKind() const override { return 0; }
	virtual void CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const override;
	virtual void OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target) override;
};

/** Slot 1 skill: Cinder Lance, a forward lane strike; deals bonus damage to a marked enemy and consumes the mark (D12-04: consuming the mark also triggers Ember Echo for the team). */
UCLASS()
class UAshenRelayCinderLanceAbility : public UAshenRelayPlayerSkillAbility
{
	GENERATED_BODY()

public:
	UAshenRelayCinderLanceAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Damage = 40.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Range = 620.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float HalfWidth = 90.f;

	/** Damage multiplier against a target carrying Ember Nova's Ember Mark (40 -> 60 at 1.5). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float ResonanceMultiplier = 1.5f;

	/** D12-04 Ember Echo: stamina restored to every living seated player when a resonance hit consumes an Ember Mark. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float EmberEchoStamina = 10.f;

protected:
	virtual float GetSkillDamage() const override { return Damage; }
	virtual uint8 GetSkillKind() const override { return 1; }
	virtual void CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const override;
	virtual float GetTargetDamageMultiplier(const AActor* Target) const override;
	virtual void OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target) override;
};

/**
 * D12-03 slot 0 second skill (Q): Ember Mend. Restores stamina to the caster and every living seated
 * player within HealRadius, costs 20 stamina and has an 8 s cooldown.
 */
UCLASS()
class UAshenRelayEmberMendAbility : public UAshenRelayPlayerSkillAbility
{
	GENERATED_BODY()

public:
	UAshenRelayEmberMendAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float HealAmount = 30.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float HealRadius = 520.f;

protected:
	virtual float GetSkillDamage() const override { return HealAmount; }
	virtual uint8 GetSkillKind() const override { return 2; }
	virtual void CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const override;
	virtual float ApplySkillToTarget(UAbilitySystemComponent* SourceASC, AActor* Target, float RawAmount) const override;
};

/**
 * D12-03 slot 1 second skill (Q): Cinder Flare. Damages every enemy in a forward Range / +-HalfAngleDegrees
 * cone for 20, costs 15 stamina and has a 6 s cooldown. It never applies Ember Mark; D12-05: against a marked
 * enemy it resonates (x1.5, 20 -> 30), consumes the mark and triggers Ember Echo like Cinder Lance.
 */
UCLASS()
class UAshenRelayCinderFlareAbility : public UAshenRelayPlayerSkillAbility
{
	GENERATED_BODY()

public:
	UAshenRelayCinderFlareAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Damage = 20.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Range = 520.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float HalfAngleDegrees = 70.f;

	/** D12-05: damage multiplier against a target carrying Ember Mark (20 -> 30 at 1.5). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float ResonanceMultiplier = 1.5f;

	/** D12-05: Ember Echo stamina restored to every living seated player when a resonance hit consumes the mark. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float EmberEchoStamina = 10.f;

protected:
	virtual float GetSkillDamage() const override { return Damage; }
	virtual uint8 GetSkillKind() const override { return 3; }
	virtual void CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const override;
	virtual float GetTargetDamageMultiplier(const AActor* Target) const override;
	virtual void OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target) override;
};

/**
 * D12-09 slot 0 third skill (R): Ember Requiem. Costs 100 Ember Energy and has a 12 s respawn-persistent
 * cooldown. Damages every living enemy within 500 cm for 40, marks surviving enemies with Ember Mark (6 s),
 * restores 40 stamina to every living seated player within 700 cm and grants them Ember Ward (4 s, -30%
 * incoming damage). Damage uses the PlayerUltimate hit-feedback kind; the cast itself gains no energy.
 */
UCLASS()
class UAshenRelayEmberRequiemAbility : public UAshenRelayPlayerSkillAbility
{
	GENERATED_BODY()

public:
	UAshenRelayEmberRequiemAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Damage = 40.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float EnemyRadius = 500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float AllyHeal = 40.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float AllyRadius = 700.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float EmberMarkDuration = 6.f;

protected:
	virtual float GetSkillDamage() const override { return Damage; }
	virtual uint8 GetSkillKind() const override { return 4; }
	virtual EAshenRelayHitFeedbackKind GetHitFeedbackKind() const override { return EAshenRelayHitFeedbackKind::PlayerUltimate; }
	virtual float GetHitEnergyGain() const override { return 0.f; }
	virtual void CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const override;
	virtual float ApplySkillToTarget(UAbilitySystemComponent* SourceASC, AActor* Target, float RawAmount) const override;
	virtual void OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target) override;
};

/**
 * D12-09 slot 1 third skill (R): Cinder Cataclysm. Costs 100 Ember Energy and has a 10 s respawn-persistent
 * cooldown. Damages every living enemy in a forward 700 cm / +-80 degree cone for 60; a target carrying
 * Ember Mark takes x1.5 (90), loses the mark and triggers Ember Echo (D12-04: +10 stamina and +10 energy
 * to every living seated player). It never applies Ember Mark.
 */
UCLASS()
class UAshenRelayCinderCataclysmAbility : public UAshenRelayPlayerSkillAbility
{
	GENERATED_BODY()

public:
	UAshenRelayCinderCataclysmAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Damage = 60.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float Range = 700.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float HalfAngleDegrees = 80.f;

	/** Damage multiplier against a target carrying Ember Mark (60 -> 90 at 1.5). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float ResonanceMultiplier = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Skill")
	float EmberEchoStamina = 10.f;

protected:
	virtual float GetSkillDamage() const override { return Damage; }
	virtual uint8 GetSkillKind() const override { return 5; }
	virtual EAshenRelayHitFeedbackKind GetHitFeedbackKind() const override { return EAshenRelayHitFeedbackKind::PlayerUltimate; }
	virtual float GetHitEnergyGain() const override { return 0.f; }
	virtual void CollectSkillTargets(const AActor* Avatar, TArray<AActor*>& OutTargets) const override;
	virtual float GetTargetDamageMultiplier(const AActor* Target) const override;
	virtual void OnSkillHit(UAbilitySystemComponent* SourceASC, AActor* Target) override;
};
