// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "AshenRelayGameState.generated.h"

/**
 *  Match state shared by the server and all clients.
 *
 *  The GameMode exists only on the server and owns rules. AGameStateBase is replicated to every client and owns
 *  data the clients may read (player list, match phase, timers). D01 only establishes the class boundary and logs
 *  player registration; match flow data will be added here rather than in the GameMode.
 */
UCLASS()
class AAshenRelayGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AAshenRelayGameState();

	/** Called on server and clients when a PlayerState registers with this GameState. */
	virtual void AddPlayerState(APlayerState* PlayerState) override;

	/** Called on server and clients when a PlayerState leaves this GameState. */
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

protected:
	virtual void BeginPlay() override;
};
