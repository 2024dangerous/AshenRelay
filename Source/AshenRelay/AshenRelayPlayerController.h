// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenRelayAccountStore.h"
#include "GameFramework/PlayerController.h"
#include "AshenRelayPlayerController.generated.h"

class UInputMappingContext;
class UUserWidget;

/**
 *  Project PlayerController: the bridge between a player's input and the server-authoritative pawn.
 *
 *  It owns local-only concerns (Enhanced Input mapping contexts, touch controls) and is the place where
 *  future client input is turned into server RPCs. D01 adds lifecycle logs for the client-side possession
 *  handshake and a development respawn console command; gameplay rules stay in the GameMode.
 */
UCLASS()
class AAshenRelayPlayerController : public APlayerController
{
	GENERATED_BODY()
	
protected:

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category ="Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category="Input|Input Mappings")
	TArray<UInputMappingContext*> MobileExcludedMappingContexts;

	/** Mobile controls widget to spawn */
	UPROPERTY(EditAnywhere, Category="Input|Touch Controls")
	TSubclassOf<UUserWidget> MobileControlsWidgetClass;

	/** Pointer to the mobile controls widget */
	UPROPERTY()
	TObjectPtr<UUserWidget> MobileControlsWidget;

	/** If true, the player will use UMG touch controls even if not playing on mobile platforms */
	UPROPERTY(EditAnywhere, Config, Category = "Input|Touch Controls")
	bool bForceTouchControls = false;

	/** Gameplay initialization */
	virtual void BeginPlay() override;

	/** Input mapping context setup */
	virtual void SetupInputComponent() override;

	/** Server-side hook: the controller starts possessing a pawn. */
	virtual void OnPossess(APawn* InPawn) override;

	/** Server-side hook: the controller is about to lose its pawn (logout, respawn, destroy). */
	virtual void OnUnPossess() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Per-frame dev automation for external-process acceptance (-AshenNetProbe): log state, respawn once, log again. */
	virtual void PlayerTick(float DeltaTime) override;

	/** Returns true if the player should use UMG touch controls */
	bool ShouldUseTouchControls() const;

public:
	/**
	 *  Client-side hook called by ClientRestart when the locally controlled player receives its pawn.
	 *  This is where an owning client finally knows "my pawn" before the server acknowledges it.
	 */
	virtual void AcknowledgePossession(APawn* P) override;

	// 0 = cancel, 1 = ready, 2 = rematch. Never accept a caller-supplied seat.
	UFUNCTION(BlueprintCallable, Category="AshenRelay|Flow")
	void RequestRoundAction(int32 MatchId, uint8 Action);

	// --- D10-01 login (local UI state + server-authoritative account RPCs) ---
	/** Submits account/password from the login panel; bRegister creates the account and signs in. */
	UFUNCTION(BlueprintCallable, Category="AshenRelay|Login")
	void SubmitLogin(const FString& Account, const FString& Password, bool bRegister);

	/** True on a local non-dedicated controller while login is required and this player is not signed in. */
	bool IsLoginUiActive() const;
	bool IsLoginPending() const { return bLoginPending; }
	ERelayLoginCode GetLastLoginCode() const { return LastLoginCode; }
	const FString& GetLoginStatusText() const { return LoginStatusText; }
	int32 GetLoginFocus() const { return LoginFocus; }
	const FString& GetLoginAccountInput() const { return LoginAccountInput; }
	int32 GetLoginPasswordLength() const { return LoginPasswordInput.Len(); }

	/** Server -> owning client login result; GameMode::RequestLogin is the only caller. */
	UFUNCTION(Client, Reliable)
	void ClientLoginResult(uint8 Code, const FString& Message, const FString& AccountName);

#if WITH_EDITOR
	/** PIE-only: feed account/password through InputKey like a real keyboard (letters, Tab, Shift, Enter). */
	UFUNCTION(BlueprintCallable, Category="AshenRelay|Login")
	void TypeLoginKeysForTest(const FString& Account, const FString& Password, bool bRegister);
#endif

protected:
	/** D10-01: while the login panel is active, consume keys/mouse for the form instead of gameplay input. */
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

private:
	void SendRoundInput(uint8 Action);
	void ReadyInput();
	void CancelInput() { SendRoundInput(0); }
	void RematchInput() { SendRoundInput(2); }

	UFUNCTION(Server, Reliable)
	void ServerRoundAction(int32 MatchId, uint8 Action);

	UFUNCTION(Server, Reliable)
	void ServerLogin(const FString& Account, const FString& Password, bool bRegister);
	void SendLoginRequest();
	void SyncLoginInputMode();
	void HandleLoginKey(const FInputKeyEventArgs& Params);
	FString LoginAccountInput;
	FString LoginPasswordInput;
	FString LoginPendingAccount;
	FString LoginPendingPassword;
	FString LoginStatusText;
	ERelayLoginCode LastLoginCode = ERelayLoginCode::None;
	bool bLoginRegisterQueued = false;
	bool bLoginPending = false;
	bool bLoginShift = false;
	bool bLoginCaps = false;
	bool bLoginInputModeActive = false;
	int32 LoginFocus = 0;
public:

	/**
	 *  Development console command (Exec): "AshenRespawn" in a client console asks the server to respawn
	 *  a living pawn only on non-shipping servers started with -AshenAllowManualRespawn.
	 */
	UFUNCTION(Exec)
	void AshenRespawn();

	/**
	 *  Development console command (Exec) for PIE: "AshenBoss" in the client console asks the server to
	 *  spawn a Boss in front of that player's pawn. Editor PIE only; ignored in packaged builds.
	 */
	UFUNCTION(Exec)
	void AshenBoss();

private:
	/** Reliable client -> server request. The server validates ownership by using the sending controller. */
	UFUNCTION(Server, Reliable)
	void ServerAshenRespawn();

	/** Reliable client -> server dev spawn request; server uses this controller's authoritative pawn (PIE only). */
	UFUNCTION(Server, Reliable)
	void ServerAshenBoss();

	/** Runs on the next tick, outside any editor scripting guard, and sends ServerAshenRespawn. */
	void SendRespawnRequest();

	/** Runs on the next tick, outside any editor scripting guard, and sends ServerAshenBoss. */
	void SendBossRequest();

	// -AshenNetProbe state (command-line dev switch; unused in normal play and shipping builds).
	int32 NetProbeStage = 0;
	float NetProbeElapsed = 0.f;
	TWeakObjectPtr<APawn> NetProbeInitialPawn;
};
