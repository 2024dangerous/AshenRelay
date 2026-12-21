#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "AshenRelayEnemy.generated.h"

class AAshenRelayCharacter;
class UAshenRelayAttributeSet;
class UAnimSequence;

UENUM()
enum class ERelayEnemyAction : uint8
{
	Idle, Chase, Jab, Heavy, Recover, Stagger, Dead, Quake, Cleave, Shift, Broken, Grip
};

/** Arena melee enemy. Only authority advances the combat state machine. */
UCLASS()
class AAshenRelayEnemy : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()
public:
	AAshenRelayEnemy();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	static AAshenRelayEnemy* SpawnFacing(APawn* Player);

	UFUNCTION(BlueprintPure, Category="Enemy")
	float GetEnemyHealth() const;
	UFUNCTION(BlueprintPure, Category="Enemy")
	float GetEnemyMaxHealth() const;
	UFUNCTION(BlueprintPure, Category="Enemy")
	FString GetEnemyAction() const;
	UFUNCTION(BlueprintPure, Category="Enemy")
	int32 GetEnemyTargetSlot() const;
	UFUNCTION(BlueprintPure, Category="Enemy")
	int32 GetEnemyPhase() const { return bEnraged ? 2 : 1; }
	UFUNCTION(BlueprintPure, Category="Enemy")
	int32 GetEnemyHits() const { return LandedHits; }
	UFUNCTION(BlueprintPure, Category="Enemy")
	bool HasEnemyDeadTag() const;
	UFUNCTION(BlueprintPure, Category="Enemy")
	int32 GetEnemyCueCount() const { return CueCount; }
	/** D11-03 probes: client-only sound cues triggered by replicated action changes. */
	UFUNCTION(BlueprintPure, Category="Enemy")
	int32 GetEnemySfxCount() const { return SfxCueCount; }
	UFUNCTION(BlueprintPure, Category="Enemy")
	int32 GetEnemySfxKind() const { return LastSfxKind; }
	/** Damage scaling applied by melee hits; Boss returns >1 while Broken. */
	virtual float GetIncomingDamageMultiplier() const { return 1.f; }
	/** D12-02 Ember Mark: applied by Ember Nova; Cinder Lance resonates with a marked target and consumes the mark. */
	void ApplyEmberMark(float Duration);
	bool ConsumeEmberMark();
	void ClearEmberMark();
	UFUNCTION(BlueprintPure, Category="Enemy")
	bool IsEmberMarked() const;
	UFUNCTION(BlueprintPure, Category="Enemy")
	float GetEmberMarkSeconds() const;

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAbilitySystemComponent> ASC;
	UPROPERTY()
	TObjectPtr<UAshenRelayAttributeSet> Attributes;
	UPROPERTY(Replicated)
	TObjectPtr<AAshenRelayCharacter> FocusPawn;
	UPROPERTY(ReplicatedUsing=OnRep_Action)
	ERelayEnemyAction Action = ERelayEnemyAction::Idle;
	UPROPERTY(Replicated)
	bool bEnraged = false;
	UPROPERTY(Replicated)
	int32 LandedHits = 0;
	/** D12-02: replicated Ember Mark flag and client-visible expiry on the synchronized server clock. */
	UPROPERTY(Replicated)
	bool bEmberMarked = false;
	UPROPERTY(Replicated)
	double EmberMarkUntil = 0.0;
	double EmberMarkEnd = 0.0;
	UPROPERTY()
	TMap<ERelayEnemyAction, TObjectPtr<UAnimSequence>> Clips;
	int32 CueCount = 0;
	int32 SfxCueCount = 0;
	int32 LastSfxKind = -1;
	ERelayEnemyAction LastRepAction = ERelayEnemyAction::Idle;

	double StateEnd = 0;
	double NextScan = 0;
	bool CanSee(const AAshenRelayCharacter* Candidate) const;
	void SelectTarget();
	void Enter(ERelayEnemyAction Next, double Duration = 0);
	virtual void OnHealthChanged(const struct FOnAttributeChangeData& Change);
	virtual float TargetScore(AAshenRelayCharacter* Candidate) const;
	virtual bool ResolveSpecial() { return false; }
	virtual bool StartSpecial() { return false; }
	void Die();
	UFUNCTION()
	virtual void OnRep_Action();
};
