// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "AbilitySystemInterface.h"
#include "AshenRelayCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class UAbilitySystemComponent;
class UAnimSequence;
class UInstancedStaticMeshComponent;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/**
 *  A simple player-controllable third person character
 *  Implements a controllable orbiting camera.
 *
 *  This is the player Pawn: a disposable avatar for one player. It owns movement, camera and input
 *  bindings, while persistent per-player data lives in AAshenRelayPlayerState. Possession is granted by
 *  the server and replicated down; the OnRep hooks below only observe that replication on clients.
 *
 *  D01-02: the Character also implements IAbilitySystemInterface, but its implementation forwards to the
 *  PlayerState's ASC. A damage system can therefore ask any target Actor for its ASC and get the right one:
 *  the player Character forwards to PlayerState, while a future enemy Character will return its own ASC.
 */
UCLASS()
class AAshenRelayCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

	virtual void Tick(float DeltaSeconds) override;
	void RequestDodge();
	void StartDodge(const FVector& Direction);
	double NextDodgeTime = 0.0;

	void RequestBasicAttack();
	UFUNCTION(Server, Reliable)
	void ServerBasicAttack();
	void RequestSkill();
	UFUNCTION(Server, Reliable)
	void ServerSkill();
	void RequestSkill2();
	UFUNCTION(Server, Reliable)
	void ServerSkill2();
public:
	void RequestUltimate();
	UFUNCTION(Server, Reliable)
	void ServerUltimate();
private:
	void PlaySkillCue(uint8 Kind);
	void BuildSkillFx(uint8 Kind);
	bool CanPerformGroundAction() const;
	void UpdateAttackWindow();
	void BeginSwing(uint8 Step);
	void CloseAttackWindow();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSwing(uint8 Step);
	void PlayCombatClip(UAnimSequence* Clip, bool bHit);
	/** D11-03: local-only camera shake triggered by damage taken and ultimate casts. */
	void TriggerCameraShake(float Strength, float Duration = 0.35f);
	void UpdateCameraShake();
	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TArray<TObjectPtr<UAnimSequence>> AttackClips;
	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TObjectPtr<class UAnimSequence> HitClip;
	TWeakObjectPtr<class UAnimMontage> CombatMontage;
	bool bPlayingHit = false;
	uint8 ComboStep = 0;
	bool bBufferedAttack = false;
	TWeakObjectPtr<UAbilitySystemComponent> ComboASC;
	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TArray<TObjectPtr<UAnimSequence>> SkillClips;
	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<UInstancedStaticMeshComponent> SkillFx;
	double SkillFxUntil = -1.0;
	int32 PlayedSkills = 0;
	int32 PlayedSkill2 = 0;
	int32 PlayedUltimates = 0;
	/** D11-02 probe: last BuildSkillFx kind executed on this world (cosmetic outline shape selector). */
	int32 LastSkillFxKind = -1;

	// Server-only, per avatar. One damage attempt per ASC per swing.
	TSet<TWeakObjectPtr<UAbilitySystemComponent>> SwingTargets;
	uint32 SwingId = 0;
	double SwingStart = -1.0;
	double NextAttackTime = 0.0;

	UFUNCTION(Server, Reliable)
	void ServerDodge(FVector_NetQuantizeNormal Direction);

	UFUNCTION(Client, Reliable)
	void ClientStartDodge(FVector_NetQuantizeNormal Direction);

	void ToggleLock();
	void ReleaseCameraLock();
	bool bCameraLocked = false;
	bool bSavedUseControlRotation = false;
	bool bSavedAbsoluteRotation = false;
	FRotator SavedBoomRotation = FRotator::ZeroRotator;
	void CycleLock();
	bool IsLockCandidate(const APawn* Candidate) const;
	TWeakObjectPtr<APawn> LockTarget;

	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USpringArmComponent* CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FollowCamera;
	
protected:

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MouseLookAction;

public:

	/** Constructor */
	AAshenRelayCharacter();	

	UFUNCTION(BlueprintCallable, Category="Probe")
	bool QueuePieAction(FName Action);
	UFUNCTION(BlueprintPure, Category="Probe")
	APawn* GetProbeLock() const { return LockTarget.Get(); }
	void ReactToDamage();
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeSwingCount() const { return SwingId; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeComboStep() const { return ComboStep; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeAttackClips() const { return PlayedAttacks; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeHitClips() const { return PlayedHits; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeSkillCasts() const { return PlayedSkills; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeSkill2Casts() const { return PlayedSkill2; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeUltimateCasts() const { return PlayedUltimates; }
	/** D11-03 probes: client-only sound cues and local camera shake. */
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeSfxCount() const { return PlayedSfx; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeSfxKind() const { return LastSfxKind; }
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeShakeCount() const { return ShakeCount; }
	UFUNCTION(BlueprintPure, Category="Probe")
	float GetProbeShakeIntensity() const { return CurrentShake; }
	/** D11-03 probe: peak strength of the latest local camera shake (survives the short 0.35 s decay for polling). */
	UFUNCTION(BlueprintPure, Category="Probe")
	float GetProbeShakePeak() const { return PeakShake; }
	/** D11-02 probe: current ground-FX instance count (0 when the short 0.35 s cue finished). */
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeSkillFxInstances() const;
	UFUNCTION(BlueprintPure, Category="Probe")
	int32 GetProbeSkillFxKind() const { return LastSkillFxKind; }

	/** D12-01: server -> all clients cosmetic cue (skill animation + short-lived local ground FX). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSkill(uint8 Kind);

private:
	double ProbeMoveUntil = 0.0;
	double ProbeApproachUntil = 0.0;
	int32 PlayedAttacks = 0;
	int32 PlayedHits = 0;
	int32 PlayedSfx = 0;
	int32 LastSfxKind = -1;
	int32 ShakeCount = 0;
	double ShakeStart = -1.0;
	double ShakeEnd = -1.0;
	float ShakeStrength = 0.f;
	float ShakeDuration = 0.35f;
	float CurrentShake = 0.f;
	float PeakShake = 0.f;
public:

	/** IAbilitySystemInterface: forwards to the PlayerState ASC; returns null until the PlayerState is available. */
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	/** Stops or restores locomotion while the owning PlayerState is dead; safe to call on server and clients. */
	void ApplyDeadState(bool bDead);

	virtual void PossessedBy(AController* NewController) override;

	virtual void UnPossessed() override;

	/** Client-side: the replicated Controller arrived. */
	virtual void OnRep_Controller() override;

	/** Client-side: the replicated PlayerState arrived. */
	virtual void OnRep_PlayerState() override;

protected:

	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Server: after PossessedBy. Client: after OnRep_PlayerState / OnRep_Controller. Safe to call repeatedly. */
	void TryBindAbilitySystem();

	/** Initialize input action bindings */
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

protected:

	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

public:

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles look inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(float Yaw, float Pitch);

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

public:

	/** Returns CameraBoom subobject **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/** Returns FollowCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }
};
