// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameModeBase.h"
#include "AshenRelayGameMode.generated.h"

class AAshenRelayPlayerState;

/**
 *  Server-authoritative rules and player lifecycle for AshenRelay.
 *
 *  The GameMode lives only on the server. It selects the project's Pawn, Controller, PlayerState and GameState
 *  classes, assigns each joining player a stable PlayerSlot and owns the respawn path. Clients never run these
 *  rules; they only see the replicated results through GameState, PlayerState and the Pawn.
 */
UCLASS()
class AAshenRelayGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	/** Constructor: installs AshenRelay class defaults so the native classes work without a Blueprint. */
	AAshenRelayGameMode();

	/**
	 *  Called on the server after a PlayerController and its PlayerState exist and after the login handshake.
	 *  We assign the PlayerSlot here before Super::PostLogin triggers the first pawn spawn.
	 */
	virtual void PostLogin(APlayerController* NewPlayer) override;

	/** Called on the server when a player leaves. Logs the identity so disconnects can be matched with logins. */
	virtual void Logout(AController* Exiting) override;

	/**
	 *  Called on the server for initial login and for respawns. Spawns the DefaultPawnClass at a PlayerStart,
	 *  then hands it to the controller (Possess). We only bracket Super with logs to observe that order.
	 */
	virtual void RestartPlayer(AController* NewPlayer) override;

	/**
	 *  Server-only respawn entry point. Unpossesses and destroys the current pawn, then spawns a fresh one
	 *  through RestartPlayer. The PlayerController and PlayerState (PlayerId, PlayerSlot) are kept, which is
	 *  the D01 "state survives the pawn" rule. Death schedules this through NotifyPlayerDied after RespawnDelay.
	 */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|Flow")
	bool RespawnPlayer(APlayerController* PlayerController);

	/** Server-only: called when a player's Health reaches zero; starts the delayed respawn timer. */
	void NotifyPlayerDied(APlayerController* PlayerController);

	/** Delay between death and automatic respawn. Manual probes cannot shorten this delay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|Flow")
	float RespawnDelay = 3.f;

protected:
	bool bEncounterStarted = false;
	virtual void BeginPlay() override;

	/** Lowest non-negative slot not used by another player in this match. */
	int32 FindFreePlayerSlot(const AAshenRelayPlayerState* IgnoredPlayerState) const;

	/** Cancels a pending delayed respawn (manual respawn, logout) and removes its map entry. */
	void ClearPendingRespawn(APlayerController* PlayerController);

	/** Timer callback: respawns only if the controller still exists and its PlayerState is still dead. */
	void HandleScheduledRespawn(TWeakObjectPtr<APlayerController> WeakController);

	bool TrySpawnReplacement(APlayerController* Player, int32 RetriesLeft);

	/** One pending respawn timer per controller; keyed weakly so a disconnected client never blocks shutdown. */
	TMap<TWeakObjectPtr<APlayerController>, FTimerHandle> PendingRespawnTimers;

#if !UE_BUILD_SHIPPING
	/**
	 *  Dev-only (-AshenD03Probe) server automation for external dedicated-server acceptance. It drives the real
	 *  strike/damage/temp-state/respawn entry points on the two server players and logs StateDump stages; it is
	 *  never armed without the command-line switch and is compiled out of Shipping builds.
	 */
	void TickD03Probe();
	void CollectD03ProbePlayers(TArray<AAshenRelayPlayerState*>& OutStates, TArray<APawn*>& OutPawns) const;
	void LogD03ProbeAttempt(const TCHAR* Action, int32 PlayerId, bool bResult, float Value);
	FTimerHandle D03ProbeTimer;
	int32 D03ProbeStage = 0;
	float D03ProbeElapsed = 0.f;
	bool bD03ProbeAutoRespawnLogged = false;
	TWeakObjectPtr<APawn> D03ProbeOldPawns[2];
#endif
};
