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
	bool CanPerformGroundAction() const;
	void UpdateAttackWindow();
	void BeginSwing(uint8 Step);
	void CloseAttackWindow();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSwing(uint8 Step);
	void PlayCombatClip(UAnimSequence* Clip, bool bHit);
	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TArray<TObjectPtr<UAnimSequence>> AttackClips;
	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TObjectPtr<class UAnimSequence> HitClip;
	TWeakObjectPtr<class UAnimMontage> CombatMontage;
	bool bPlayingHit = false;
	uint8 ComboStep = 0;
	bool bBufferedAttack = false;
	TWeakObjectPtr<UAbilitySystemComponent> ComboASC;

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

private:
	double ProbeMoveUntil = 0.0;
	double ProbeApproachUntil = 0.0;
	int32 PlayedAttacks = 0;
	int32 PlayedHits = 0;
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
