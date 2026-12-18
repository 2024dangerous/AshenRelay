// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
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
	 *  the D01 "state survives the pawn" rule. Later the death system will call this after a respawn delay.
	 */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|Flow")
	bool RespawnPlayer(APlayerController* PlayerController);

protected:
	/** Lowest non-negative slot not used by another player in this match. */
	int32 FindFreePlayerSlot(const AAshenRelayPlayerState* IgnoredPlayerState) const;
};
