// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameMode.h"
#include "AshenRelay.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

AAshenRelayGameMode::AAshenRelayGameMode()
{
	// stub
}

void AAshenRelayGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	const APlayerState* PlayerState = NewPlayer->GetPlayerState<APlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][PostLogin] World=%s Controller=%s PlayerId=%d"),
		*GetNameSafe(GetWorld()), *GetNameSafe(NewPlayer),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE);
}
