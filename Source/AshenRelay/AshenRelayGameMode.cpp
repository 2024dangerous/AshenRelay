// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameMode.h"
#include "AshenRelay.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayGameState.h"
#include "AshenRelayPlayerController.h"
#include "AshenRelayPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

AAshenRelayGameMode::AAshenRelayGameMode()
{
	// Native defaults keep the C++ classes usable without any content on disk.
	// BP_AshenRelayGameMode overrides the Pawn and Controller with the Blueprint children that carry
	// the skeletal mesh, animation blueprint and Enhanced Input assets; PlayerState and GameState stay native.
	DefaultPawnClass = AAshenRelayCharacter::StaticClass();
	PlayerControllerClass = AAshenRelayPlayerController::StaticClass();
	PlayerStateClass = AAshenRelayPlayerState::StaticClass();
	GameStateClass = AAshenRelayGameState::StaticClass();
}

void AAshenRelayGameMode::PostLogin(APlayerController* NewPlayer)
{
	// AController::InitPlayerState created the server PlayerState while the PlayerController was spawned,
	// so it already exists here, before Super::PostLogin calls HandleStartingNewPlayer -> RestartPlayer.
	// Assigning the seat now means the first pawn spawn and the first replication both see the final slot.
	AAshenRelayPlayerState* RelayPlayerState = NewPlayer ? NewPlayer->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
	if (RelayPlayerState)
	{
		RelayPlayerState->SetPlayerSlot(FindFreePlayerSlot(RelayPlayerState));
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][PostLogin][Begin] World=%s Controller=%s PlayerId=%d PlayerSlot=%d ExistingPawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(NewPlayer),
		RelayPlayerState ? RelayPlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*GetNameSafe(NewPlayer ? NewPlayer->GetPawn() : nullptr));

	// AGameModeBase::PostLogin ends with HandleStartingNewPlayer -> RestartPlayer -> Possess, so the pawn and
	// the PlayerController<->Pawn binding already exist when Super returns.
	Super::PostLogin(NewPlayer);

	const APlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<APlayerState>() : nullptr;
	const APawn* Pawn = NewPlayer ? NewPlayer->GetPawn() : nullptr;
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][PostLogin][End] World=%s Controller=%s PlayerId=%d PlayerSlot=%d PlayerStateClass=%s Pawn=%s PawnClass=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(NewPlayer),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		PlayerState ? *PlayerState->GetClass()->GetName() : TEXT("None"),
		*GetNameSafe(Pawn), Pawn ? *Pawn->GetClass()->GetName() : TEXT("None"));

	if (RelayPlayerState)
	{
		RelayPlayerState->LogAbilitySystemState(TEXT("PostLoginEnd"));
	}
}

void AAshenRelayGameMode::Logout(AController* Exiting)
{
	const APlayerState* PlayerState = Exiting ? Exiting->GetPlayerState<APlayerState>() : nullptr;
	const AAshenRelayPlayerState* RelayPlayerState = Exiting ? Exiting->GetPlayerState<AAshenRelayPlayerState>() : nullptr;

	Super::Logout(Exiting);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][Logout] World=%s Controller=%s PlayerId=%d PlayerSlot=%d Pawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(Exiting),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*GetNameSafe(Exiting ? Exiting->GetPawn() : nullptr));
}

void AAshenRelayGameMode::RestartPlayer(AController* NewPlayer)
{
	const APlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<APlayerState>() : nullptr;
	const AAshenRelayPlayerState* RelayPlayerState = NewPlayer ? NewPlayer->GetPlayerState<AAshenRelayPlayerState>() : nullptr;

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][RestartPlayer][Begin] World=%s Controller=%s PlayerId=%d PlayerSlot=%d ExistingPawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(NewPlayer),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*GetNameSafe(NewPlayer ? NewPlayer->GetPawn() : nullptr));

	Super::RestartPlayer(NewPlayer);

	const APawn* Pawn = NewPlayer ? NewPlayer->GetPawn() : nullptr;
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][RestartPlayer][End] World=%s Controller=%s PlayerId=%d PlayerSlot=%d Pawn=%s PawnClass=%s LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(NewPlayer),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*GetNameSafe(Pawn), Pawn ? *Pawn->GetClass()->GetName() : TEXT("None"),
		*UEnum::GetValueAsString(Pawn ? Pawn->GetLocalRole() : ROLE_None));
}

bool AAshenRelayGameMode::RespawnPlayer(APlayerController* PlayerController)
{
	if (!PlayerController || !PlayerController->GetPlayerState<APlayerState>())
	{
		return false;
	}

	const APlayerState* PlayerState = PlayerController->GetPlayerState<APlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][RespawnPlayer] World=%s Controller=%s PlayerId=%d CurrentPawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(PlayerController), PlayerState->GetPlayerId(),
		*GetNameSafe(PlayerController->GetPawn()));

	// The Pawn is the disposable avatar. UnPossess calls Pawn::UnPossessed (old binding cleared) and
	// Destroy ends its lifetime; the Controller and PlayerState are intentionally left untouched.
	if (APawn* OldPawn = PlayerController->GetPawn())
	{
		// Respawn cleanup entry: PlayerState and its ASC survive, so this is where temporary combat state
		// is cleared before the old avatar goes away. D01-02 cancels still-running abilities; D03 extends it.
		if (AAshenRelayPlayerState* RelayPlayerState = PlayerController->GetPlayerState<AAshenRelayPlayerState>())
		{
			RelayPlayerState->PrepareForRespawn(OldPawn);
		}

		PlayerController->UnPossess();
		OldPawn->Destroy();
	}

	// Spawns a new pawn at a PlayerStart and calls Possess on the same controller.
	RestartPlayer(PlayerController);

	if (AAshenRelayPlayerState* RelayPlayerState = PlayerController->GetPlayerState<AAshenRelayPlayerState>())
	{
		RelayPlayerState->LogAbilitySystemState(TEXT("ServerRespawnEnd"));
	}

	return PlayerController->GetPawn() != nullptr;
}

int32 AAshenRelayGameMode::FindFreePlayerSlot(const AAshenRelayPlayerState* IgnoredPlayerState) const
{
	TSet<int32> UsedSlots;
	if (const AGameStateBase* CurrentGameState = GetGameState<AGameStateBase>())
	{
		for (const APlayerState* PlayerState : CurrentGameState->PlayerArray)
		{
			const AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(PlayerState);
			if (RelayPlayerState && RelayPlayerState != IgnoredPlayerState && RelayPlayerState->GetPlayerSlot() >= 0)
			{
				UsedSlots.Add(RelayPlayerState->GetPlayerSlot());
			}
		}
	}

	// Reuse the lowest free seat so a disconnect and reconnect does not grow the slot number forever.
	int32 Slot = 0;
	while (UsedSlots.Contains(Slot))
	{
		++Slot;
	}
	return Slot;
}
