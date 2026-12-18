// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameState.h"
#include "AshenRelay.h"
#include "AshenRelayPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"

AAshenRelayGameState::AAshenRelayGameState()
{
}

void AAshenRelayGameState::BeginPlay()
{
	Super::BeginPlay();

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][BeginPlay] World=%s GameState=%s LocalRole=%s Players=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), PlayerArray.Num());
}

void AAshenRelayGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);

	const AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(PlayerState);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][AddPlayerState] World=%s GameState=%s PlayerState=%s PlayerId=%d PlayerSlot=%d Players=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(PlayerState),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		PlayerArray.Num(), *UEnum::GetValueAsString(GetLocalRole()));
}

void AAshenRelayGameState::RemovePlayerState(APlayerState* PlayerState)
{
	Super::RemovePlayerState(PlayerState);

	const AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(PlayerState);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][RemovePlayerState] World=%s GameState=%s PlayerState=%s PlayerId=%d PlayerSlot=%d Players=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(PlayerState),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		PlayerArray.Num(), *UEnum::GetValueAsString(GetLocalRole()));
}
