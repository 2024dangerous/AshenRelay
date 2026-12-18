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
