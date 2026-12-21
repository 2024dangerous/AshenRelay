#pragma once

#include "AshenRelayEnemy.h"
#include "AshenRelayBoss.generated.h"

/** Stationary during telegraphs. Hit tests and preview use the same local geometry. */
UCLASS()
class AAshenRelayBoss : public AAshenRelayEnemy
{
	GENERATED_BODY()
public:
	AAshenRelayBoss();
	static AAshenRelayBoss* SpawnEncounter(APawn* Player, float Distance = 560.f);
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category="Boss")
	float GetWarningRadius() const;
	UFUNCTION(BlueprintPure, Category="Boss")
	int32 GetWarningSegments() const;
	UFUNCTION(BlueprintPure, Category="Boss")
	float GetWarningSeconds() const;
	/** D11-03: true when a world location is inside the current warning's damage area (radius, height and Cleave cone). */
	bool IsLocationInWarning(const FVector& Location) const;
	/** Distinct players that have struck this Boss during the current attack warning (0..2). */
	UFUNCTION(BlueprintPure, Category="Boss")
	int32 GetBossBreakProgress() const { return BreakProgress; }
	/** Number of successful co-op breaks this Boss has suffered. */
	UFUNCTION(BlueprintPure, Category="Boss")
	int32 GetBossBreakCount() const { return BreakCount; }
	/** Number of partial break attempts lost to a downed contributor or a phase shift. */
	UFUNCTION(BlueprintPure, Category="Boss")
	int32 GetBossBreakInterruptedCount() const { return BreakInterruptedCount; }
	/** D14-01 Ember Grip: teammates that hit the Boss during the warning and freed the snared player. */
	UFUNCTION(BlueprintPure, Category="Boss")
	int32 GetBossGripRescuedCount() const { return GripRescuedCount; }
	/** D14-01 Ember Grip: warnings that expired without a rescue and damaged the snared player. */
	UFUNCTION(BlueprintPure, Category="Boss")
	int32 GetBossGripFailedCount() const { return GripFailedCount; }
	/** D14-01 Ember Grip: attempts lost because the snared player or the rescuer went down during the warning. */
	UFUNCTION(BlueprintPure, Category="Boss")
	int32 GetBossGripInterruptedCount() const { return GripInterruptedCount; }
	/** True while the Boss is staggered in the post-break damage window. */
	UFUNCTION(BlueprintPure, Category="Boss")
	bool IsBossBroken() const;
	/** Remaining seconds of the current Broken window, measured on the replicated server clock. */
	UFUNCTION(BlueprintPure, Category="Boss")
	float GetBrokenSeconds() const;
	virtual float GetIncomingDamageMultiplier() const override;

private:
	virtual bool StartSpecial() override;
	virtual bool ResolveSpecial() override;
	virtual float TargetScore(AAshenRelayCharacter* Candidate) const override;
	virtual void OnHealthChanged(const FOnAttributeChangeData& Change) override;
	virtual void OnRep_Action() override;
	void RecordThreat(AActor* Source, float Damage);
	bool TryStartGrip(double Now);
	void BuildWarning();
	void PruneBreakContributors();
	void ResetBreakProgress();
	void InterruptBreakProgress();
	void TriggerBreak(double Now);
	struct FThreat
	{
		float Damage = 0;
		double Updated = 0;
		float Remaining(double Now) const;
	};
	TMap<TWeakObjectPtr<AAshenRelayCharacter>, FThreat> Threat;
	/** Players counted toward the current warning's break; distinct sources only. */
	TSet<TWeakObjectPtr<AAshenRelayCharacter>> BreakContributors;
	bool bNextCleave = false;
	double NextBreakAllowed = 0;
	/** D14-01: phase-two Ember Grip state (server-only timing; counters replicate for probes/HUD checks). */
	double NextGripAllowed = 0;
	bool bGripRescued = false;
	bool bGripInterrupted = false;
	FVector LastGripRingCenter = FVector(1.0e9);
	UPROPERTY(Replicated)
	int32 GripRescuedCount = 0;
	UPROPERTY(Replicated)
	int32 GripFailedCount = 0;
	UPROPERTY(Replicated)
	int32 GripInterruptedCount = 0;
	UPROPERTY(Replicated)
	double ImpactTime = 0;
	UPROPERTY(Replicated)
	int32 BreakProgress = 0;
	UPROPERTY(Replicated)
	int32 BreakCount = 0;
	UPROPERTY(Replicated)
	int32 BreakInterruptedCount = 0;
	UPROPERTY(Replicated)
	double BrokenUntil = 0;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UInstancedStaticMeshComponent> Outline;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UInstancedStaticMeshComponent> Pulse;
};
