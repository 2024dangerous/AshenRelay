// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameMode.h"
#include "AshenRelay.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayEnemy.h"
#include "AshenRelayBoss.h"
#include "AshenRelayGameState.h"
#include "AshenRelayPlayerController.h"
#include "AshenRelayPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AshenRelayGameplayTags.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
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

void AAshenRelayGameMode::Admit(APlayerController* NewPlayer)
{
	// AController::InitPlayerState created the server PlayerState while the PlayerController was spawned,
	// so it already exists here, before Super::PostLogin calls HandleStartingNewPlayer -> RestartPlayer.
	// Assigning the seat now means the first pawn spawn and the first replication both see the final slot.
	AAshenRelayPlayerState* RelayPlayerState = NewPlayer ? NewPlayer->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
	if (RelayPlayerState)
	{
		const auto* GS = GetGameState<AAshenRelayGameState>();
		const bool Locked = GS && (GS->Lobby.Phase == ERelayMatchPhase::InCombat || GS->Lobby.Phase == ERelayMatchPhase::Countdown);
		int32 Slot = INDEX_NONE;
		if (!MustSpectate(NewPlayer) && RelayPlayerState->GetUniqueId().IsValid())
		{
			for (const auto& Item : Reservations)
			{
				auto* Old = Item.Value.State.Get();
				if (Old && Item.Value.Expiry > GetWorld()->GetTimeSeconds() && Old->GetUniqueId() == RelayPlayerState->GetUniqueId())
				{
					Slot = Item.Key;
					break;
				}
			}
		}
		if (Slot != INDEX_NONE)
		{
			const FReservation Saved = Reservations.FindAndRemoveChecked(Slot);
			auto* Old = Saved.State.Get();
			// Keep the original ASC, attributes, identity and cooldowns; only the avatar is rebuilt.
			Old->SetOwner(NewPlayer);
			NewPlayer->SetPlayerState(Old);
			RelayPlayerState->Destroy();
			RelayPlayerState = Old;
			GetGameState<AAshenRelayGameState>()->Lobby.Seats[Slot].AwayUntil = 0;
			if (Old->IsDead() && GS->Lobby.Result == ERelayResult::None)
			{
				ScheduleRespawn(NewPlayer, FMath::Max(0.1, Saved.RespawnAt - GetWorld()->GetTimeSeconds()));
			}
			Old->ForceNetUpdate();
		}
		else if (!Locked && !MustSpectate(NewPlayer))
		{
			Slot = FindFreePlayerSlot(RelayPlayerState);
			if (Slot != INDEX_NONE && Reservations.Contains(Slot)) ReleaseReservation(Slot);
		}
		if (Slot == INDEX_NONE)
		{
			// MustSpectate reads IsOnlyASpectator during Super::PostLogin.
			NewPlayer->StartSpectatingOnly();
		}
		else
		{
			RelayPlayerState->SetPlayerSlot(Slot);
		}
		RefreshLobby();
	}
}

void AAshenRelayGameMode::PostLogin(APlayerController* NewPlayer)
{
	Admit(NewPlayer);
	const auto* RelayPlayerState = NewPlayer ? NewPlayer->GetPlayerState<AAshenRelayPlayerState>() : nullptr;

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

void AAshenRelayGameMode::Reserve(APlayerController* ExitingPC)
{
	auto* RelayPlayerState = ExitingPC->GetPlayerState<AAshenRelayPlayerState>();
	auto* GS = GetGameState<AAshenRelayGameState>();
	const int32 Slot = RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE;
	if (GS && GS->Lobby.Seats.IsValidIndex(Slot) && !GetWorld()->bIsTearingDown)
	{
		if (GS->Lobby.Phase == ERelayMatchPhase::Countdown || GS->Lobby.Phase == ERelayMatchPhase::Preparing) CancelCountdown();
		FRelaySeat& Seat = GS->Lobby.Seats[Slot];
		Seat.bReady = Seat.bRematch = false;
		const double Now = GetWorld()->GetTimeSeconds();
		Seat.AwayUntil = Now + FMath::Max(1.f, ReconnectGraceSeconds);
		auto& Saved = Reservations.FindOrAdd(Slot);
		Saved.State = ExitingPC->GetPlayerState<AAshenRelayPlayerState>();
		Saved.Expiry = Seat.AwayUntil;
		if (const auto* Handle = PendingRespawnTimers.Find(ExitingPC))
			Saved.RespawnAt = Now + GetWorldTimerManager().GetTimerRemaining(*Handle);
	}
	ClearPendingRespawn(ExitingPC);
}

void AAshenRelayGameMode::Logout(AController* Exiting)
{
	const APlayerState* PlayerState = Exiting ? Exiting->GetPlayerState<APlayerState>() : nullptr;
	const AAshenRelayPlayerState* RelayPlayerState = Exiting ? Exiting->GetPlayerState<AAshenRelayPlayerState>() : nullptr;

	if (APlayerController* ExitingPC = Cast<APlayerController>(Exiting)) Reserve(ExitingPC);

	// The departing PlayerState can still be in PlayerArray during Logout.
	RefreshLobby(PlayerState);
	Super::Logout(Exiting);
	if (RelayPlayerState && Reservations.Contains(RelayPlayerState->GetPlayerSlot()))
	{
		// CleanupPlayerState normally destroys the ASC immediately after Logout.
		Exiting->SetPlayerState(nullptr);
		Reservations[RelayPlayerState->GetPlayerSlot()].State->SetOwner(nullptr);
	}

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

	if (!RelayPlayerState || RelayPlayerState->GetPlayerSlot() == INDEX_NONE || RelayPlayerState->IsOnlyASpectator())
	{
		return;
	}
	Super::RestartPlayer(NewPlayer);

	if (AllowsDebugEncounter() && !bEncounterStarted && NewPlayer && NewPlayer->IsPlayerController() && NewPlayer->GetPawn())
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("AshenBoss")))
		{
			bEncounterStarted = AAshenRelayBoss::SpawnEncounter(NewPlayer->GetPawn()) != nullptr;
		}
		else if (FParse::Param(FCommandLine::Get(), TEXT("AshenEncounter")))
		{
			bEncounterStarted = AAshenRelayEnemy::SpawnFacing(NewPlayer->GetPawn()) != nullptr;
		}
	}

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
	const auto* GS = GetGameState<AAshenRelayGameState>();
	if (!HasAuthority() || !IsValid(PlayerController) || (GS && GS->Lobby.Result != ERelayResult::None))
	{
		return false;
	}

	AAshenRelayPlayerState* RelayPlayerState = PlayerController->GetPlayerState<AAshenRelayPlayerState>();
	if (!IsValid(RelayPlayerState) || RelayPlayerState->GetPlayerSlot() == INDEX_NONE || RelayPlayerState->IsOnlyASpectator())
	{
		return false;
	}

	ClearPendingRespawn(PlayerController);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][RespawnPlayer] World=%s Controller=%s PlayerId=%d CurrentPawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(PlayerController), RelayPlayerState->GetPlayerId(),
		*GetNameSafe(PlayerController->GetPawn()));

	// The ASC survives even if the pawn disappeared during the death delay.
	APawn* OldPawn = PlayerController->GetPawn();
	RelayPlayerState->PrepareForRespawn(IsValid(OldPawn) ? OldPawn : nullptr);
	if (IsValid(OldPawn) && PlayerController->GetPawn() == OldPawn)
	{
		PlayerController->UnPossess();
		OldPawn->Destroy();
	}

	return TrySpawnReplacement(PlayerController, 3);
}

bool AAshenRelayGameMode::TrySpawnReplacement(APlayerController* Player, int32 RetriesLeft)
{
	AAshenRelayPlayerState* State = Player->GetPlayerState<AAshenRelayPlayerState>();
	if (!IsValid(State) || State->IsDead() || Player->GetPawn())
	{
		return false;
	}
	RestartPlayer(Player);
	if (IsValid(Player->GetPawn()))
	{
		State->LogAbilitySystemState(TEXT("ServerRespawnEnd"));
		return true;
	}
	UE_LOG(LogAshenRelay, Warning, TEXT("Respawn failed PlayerId=%d RetriesLeft=%d"), State->GetPlayerId(), RetriesLeft);
	if (RetriesLeft > 0 && !State->IsDead())
	{
		// Reuse the logout-cancelled timer slot. Never repeat ASC cleanup on a retry.
		const TWeakObjectPtr<APlayerController> Key(Player);
		const TWeakObjectPtr<AAshenRelayPlayerState> Expected(State);
		FTimerDelegate Retry = FTimerDelegate::CreateWeakLambda(this, [this, Key, Expected, RetriesLeft]()
		{
			PendingRespawnTimers.Remove(Key);
			APlayerController* Current = Key.Get();
			if (Current && Expected.IsValid() && Current->GetPlayerState<AAshenRelayPlayerState>() == Expected.Get())
			{
				TrySpawnReplacement(Current, RetriesLeft - 1);
			}
		});
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, Retry, 0.5f, false);
		PendingRespawnTimers.Add(Key, Handle);
	}
	return false;
}

void AAshenRelayGameMode::NotifyPlayerDied(APlayerController* PlayerController)
{
	if (!PlayerController || !HasAuthority())
	{
		return;
	}

	auto* GS = GetGameState<AAshenRelayGameState>();
	if (GS && GS->Lobby.Result != ERelayResult::None) return;
	if (GS && GS->Lobby.Phase == ERelayMatchPhase::InCombat)
	{
		auto* PS = PlayerController->GetPlayerState<AAshenRelayPlayerState>();
		if (PS && GS->Lobby.Seats.IsValidIndex(PS->GetPlayerSlot()))
		{
			++GS->Lobby.Seats[PS->GetPlayerSlot()].Deaths;
			GS->ForceNetUpdate();
		}
	}
	ScheduleRespawn(PlayerController, RespawnDelay);
}

void AAshenRelayGameMode::ScheduleRespawn(APlayerController* PlayerController, float Seconds)
{
	ClearPendingRespawn(PlayerController);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Delay = FMath::Max(0.1f, Seconds);
	FTimerHandle TimerHandle;
	const TWeakObjectPtr<APlayerController> WeakController(PlayerController);
	FTimerDelegate RespawnDelegate = FTimerDelegate::CreateWeakLambda(this, [this, WeakController]()
	{
		HandleScheduledRespawn(WeakController);
	});
	World->GetTimerManager().SetTimer(TimerHandle, RespawnDelegate, Delay, false);
	PendingRespawnTimers.Add(WeakController, TimerHandle);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][NotifyPlayerDied] World=%s Controller=%s RespawnDelay=%.2f"),
		*GetPathNameSafe(World), *GetNameSafe(PlayerController), Delay);
}

void AAshenRelayGameMode::ClearPendingRespawn(APlayerController* PlayerController)
{
	if (!PlayerController)
	{
		return;
	}

	const TWeakObjectPtr<APlayerController> Key(PlayerController);
	if (FTimerHandle* TimerHandle = PendingRespawnTimers.Find(Key))
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(*TimerHandle);
		}
		PendingRespawnTimers.Remove(Key);
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][ClearPendingRespawn] World=%s Controller=%s"),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(PlayerController));
	}
}

void AAshenRelayGameMode::HandleScheduledRespawn(TWeakObjectPtr<APlayerController> WeakController)
{
	APlayerController* PlayerController = WeakController.Get();
	if (!PlayerController)
	{
		PendingRespawnTimers.Remove(WeakController);
		return;
	}

	PendingRespawnTimers.Remove(WeakController);
	AAshenRelayPlayerState* RelayPlayerState = PlayerController->GetPlayerState<AAshenRelayPlayerState>();
	if (!RelayPlayerState || !RelayPlayerState->IsDead())
	{
		return;
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][ScheduledRespawn] World=%s Controller=%s PlayerId=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(PlayerController), RelayPlayerState->GetPlayerId());
	RespawnPlayer(PlayerController);
}

void AAshenRelayGameMode::BeginPlay()
{
	Super::BeginPlay();
	FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &AAshenRelayGameMode::EvaluateRound);
	RefreshLobby();

#if !UE_BUILD_SHIPPING
	// External dedicated-server acceptance automation: only armed by the explicit -AshenD03Probe switch.
	UWorld* World = GetWorld();
	if (HasAuthority() && World && FParse::Param(FCommandLine::Get(), TEXT("AshenD03Probe")))
	{
		D03ProbeStage = 0;
		D03ProbeElapsed = 0.f;
		bD03ProbeAutoRespawnLogged = false;
		World->GetTimerManager().SetTimer(D03ProbeTimer, this, &AAshenRelayGameMode::TickD03Probe, 0.25f, true);
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][D03Probe][Armed] World=%s"), *GetPathNameSafe(World));
	}
#endif
}

int32 AAshenRelayGameMode::FindFreePlayerSlot(const AAshenRelayPlayerState* IgnoredPlayerState) const
{
	TSet<int32> UsedSlots;
	if (const AGameStateBase* CurrentGameState = GetGameState<AGameStateBase>())
	{
		for (const APlayerState* PlayerState : CurrentGameState->PlayerArray)
		{
			const AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(PlayerState);
			if (RelayPlayerState && RelayPlayerState != IgnoredPlayerState && !Reservations.Contains(RelayPlayerState->GetPlayerSlot()) && RelayPlayerState->GetPlayerSlot() >= 0)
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
	return Slot < FMath::Max(1, MaxCombatants) ? Slot : INDEX_NONE;
}

void AAshenRelayGameMode::RefreshLobby(const APlayerState* Leaving)
{
	AAshenRelayGameState* State = GetGameState<AAshenRelayGameState>();
	if (!State) return;

	FRelayLobbyState& Lobby = State->Lobby;
	Lobby.Capacity = FMath::Max(1, MaxCombatants);
	Lobby.Seats.SetNum(Lobby.Capacity);
	Lobby.Combatants = 0;
	for (const APlayerState* Entry : State->PlayerArray)
	{
		const auto* Player = Cast<AAshenRelayPlayerState>(Entry);
		if (IsValid(Player) && Player != Leaving && !Reservations.Contains(Player->GetPlayerSlot()) && Player->GetPlayerSlot() >= 0 && !Player->IsOnlyASpectator())
		{
			++Lobby.Combatants;
		}
	}
	if (Lobby.Phase == ERelayMatchPhase::WaitingForPlayers || Lobby.Phase == ERelayMatchPhase::Preparing)
	{
		Lobby.Phase = Lobby.Combatants >= Lobby.Capacity ? ERelayMatchPhase::Preparing : ERelayMatchPhase::WaitingForPlayers;
	}
	State->ForceNetUpdate();
}

void AAshenRelayGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	FWorldDelegates::OnWorldPostActorTick.RemoveAll(this);
	Super::EndPlay(Reason);
}

bool AAshenRelayGameMode::AllowsDebugEncounter() const
{
	const auto* GS = GetGameState<AAshenRelayGameState>();
	return GS && (GS->Lobby.Phase == ERelayMatchPhase::WaitingForPlayers || GS->Lobby.Phase == ERelayMatchPhase::Preparing);
}

void AAshenRelayGameMode::ReleaseReservation(int32 Slot)
{
	auto* GS = GetGameState<AAshenRelayGameState>();
	auto Saved = Reservations.FindAndRemoveChecked(Slot);
	if (auto* Old = Saved.State.Get()) Old->Destroy();
	auto& Seat = GS->Lobby.Seats[Slot];
	Seat.AwayUntil = 0;
	if (GS->Lobby.Phase == ERelayMatchPhase::InCombat) bDisconnectLoss = true;
	else if (GS->Lobby.Result == ERelayResult::None) Seat = FRelaySeat();
	GS->ForceNetUpdate();
}

void AAshenRelayGameMode::CancelCountdown()
{
	auto* GS = GetGameState<AAshenRelayGameState>();
	for (auto& Seat : GS->Lobby.Seats) Seat.bReady = false;
	GS->Lobby.PhaseEndTime = 0;
	GS->Lobby.Phase = ERelayMatchPhase::Preparing;
	RefreshLobby();
}

void AAshenRelayGameMode::RequestRound(APlayerController* Sender, int32 MatchId, uint8 Action)
{
	auto* GS = GetGameState<AAshenRelayGameState>();
	auto* PS = Sender ? Sender->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
	if (!GS || !PS || PS->GetOwner() != Sender || PS->IsOnlyASpectator()) return;
	auto& L = GS->Lobby;
	const int32 Slot = PS->GetPlayerSlot();
	if (MatchId != L.MatchId || !L.Seats.IsValidIndex(Slot) || Reservations.Contains(Slot)) return;
	auto& Seat = L.Seats[Slot];
	if (Action == 2 && L.Result != ERelayResult::None && !Seat.bRematch)
	{
		Seat.bRematch = true;
		GS->ForceNetUpdate();
		if (L.Combatants == L.Capacity && !L.Seats.ContainsByPredicate([](const auto& S){ return !S.bRematch; }))
			ResetRound();
		return;
	}
	if (Action == 0 && Seat.bReady && (L.Phase == ERelayMatchPhase::Countdown || AllowsDebugEncounter()))
	{
		if (L.Phase == ERelayMatchPhase::Countdown) CancelCountdown();
		else Seat.bReady = false;
		GS->ForceNetUpdate();
		return;
	}
	if (Action != 1 || L.Phase != ERelayMatchPhase::Preparing || Seat.bReady || PS->IsDead() || !Sender->GetPawn()) return;
	for (TActorIterator<AAshenRelayEnemy> It(GetWorld()); It; ++It)
		if (It->GetEnemyHealth() > 0) return;
	Seat.bReady = true;
	if (L.Combatants == L.Capacity && !L.Seats.ContainsByPredicate([](const auto& S){ return !S.bReady; }))
	{
		L.Phase = ERelayMatchPhase::Countdown;
		L.PhaseEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(1.f, CountdownSeconds);
	}
	GS->ForceNetUpdate();
}

void AAshenRelayGameMode::CreditHit(AAshenRelayBoss* Boss, AAshenRelayPlayerState* Player, float Damage, bool Contribution, bool Trigger)
{
	auto* GS = GetGameState<AAshenRelayGameState>();
	if (!GS || GS->Lobby.Phase != ERelayMatchPhase::InCombat || RoundBoss.Get() != Boss || !Player) return;
	const int32 Slot = Player->GetPlayerSlot();
	if (!GS->Lobby.Seats.IsValidIndex(Slot) || Reservations.Contains(Slot)) return;
	auto& Seat = GS->Lobby.Seats[Slot];
	Seat.DamageDealt += Damage;
	if (Contribution) ++Seat.BreakContributions;
	if (Trigger) ++Seat.BreakTriggers;
	GS->ForceNetUpdate();
}

void AAshenRelayGameMode::ResetRound()
{
	auto* GS = GetGameState<AAshenRelayGameState>();
	auto& L = GS->Lobby;
	for (TActorIterator<AAshenRelayEnemy> It(GetWorld()); It; ++It) It->Destroy();
	RoundBoss.Reset();
	bDisconnectLoss = false;
	++L.MatchId;
	L.Result = ERelayResult::None;
	L.bSpecialVictory = false;
	L.Phase = ERelayMatchPhase::WaitingForPlayers;
	L.PhaseEndTime = 0;
	for (auto& Seat : L.Seats) Seat = FRelaySeat();
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		if (PC && PC->PlayerState && !PC->PlayerState->IsOnlyASpectator()) RespawnPlayer(PC);
	}
	RefreshLobby();
}

bool AAshenRelayGameMode::ProbeRound(FName Scenario, int32 Slot)
{
#if WITH_EDITOR
	// Local editor only. Never expose damage or identity selection through an RPC.
	if (GetWorld()->WorldType != EWorldType::PIE || !HasAuthority()) return false;
	if (Scenario == TEXT("return") || Scenario == TEXT("replace"))
	{
		auto* Record = Reservations.Find(Slot);
		auto* PC = SimulatedDepartures.FindRef(Slot).Get();
		if (!PC || PC->PlayerState || !Record || !Record->State.IsValid()) return false;
		auto* Fresh = GetWorld()->SpawnActor<AAshenRelayPlayerState>(PlayerStateClass);
		if (!Fresh) return false;
		Fresh->SetOwner(PC);
		if (Scenario == TEXT("return")) Fresh->SetUniqueId(Record->State->GetUniqueId());
		else Fresh->SetPlayerId(Record->State->GetPlayerId() + 10000);
		PC->SetPlayerState(Fresh);
		Admit(PC);
		RestartPlayer(PC);
		SimulatedDepartures.Remove(Slot);
		return PC->GetPawn() != nullptr || (PC->PlayerState && PC->PlayerState->IsOnlyASpectator());
	}
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		auto* PS = PC ? PC->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
		if (!PS || PS->GetPlayerSlot() != Slot || Slot < 0) continue;
		if (Scenario == TEXT("leave"))
		{
			SimulatedDepartures.Add(Slot, PC);
			if (APawn* Pawn = PC->GetPawn()) { PC->UnPossess(); Pawn->Destroy(); }
			Reserve(PC);
			PC->SetPlayerState(nullptr);
			PS->SetOwner(nullptr);
			RefreshLobby();
			return true;
		}
		if (Scenario == TEXT("tie") && RoundBoss.IsValid())
		{
			if (!UAshenRelayCombatStatics::ApplyDamage(PS->GetAbilitySystemComponent(), RoundBoss->GetAbilitySystemComponent(), 10000.f)) return false;
			for (APlayerState* Entry : GameState->PlayerArray)
			{
				auto* Player = Cast<AAshenRelayPlayerState>(Entry);
				if (Player && Player->GetPlayerSlot() >= 0) Player->ApplyDamageToSelfForTest(10000.f);
			}
			return true;
		}
	}
#endif
	return false;
}

void AAshenRelayGameMode::EvaluateRound(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld() || World->bIsTearingDown || TickType == LEVELTICK_PauseTick) return;
	auto* GS = GetGameState<AAshenRelayGameState>();
	if (!GS) return;
	auto& L = GS->Lobby;
	const double Now = World->GetTimeSeconds();
	TArray<int32> Expired;
	for (const auto& Entry : Reservations)
		if (Now >= Entry.Value.Expiry) Expired.Add(Entry.Key);
	for (int32 Slot : Expired) ReleaseReservation(Slot);

	if (L.Phase == ERelayMatchPhase::Countdown && Now >= L.PhaseEndTime)
	{
		APawn* Anchor = nullptr;
		int32 Alive = 0;
		for (APlayerState* Entry : GS->PlayerArray)
		{
			auto* PS = Cast<AAshenRelayPlayerState>(Entry);
			if (!PS || PS->GetPlayerSlot() < 0 || PS->IsDead() || !PS->GetPawn()) continue;
			if (PS->GetPlayerSlot() == 0) Anchor = PS->GetPawn();
			++Alive;
		}
		if (!Anchor || Alive != L.Capacity) { CancelCountdown(); return; }
		L.Phase = ERelayMatchPhase::InCombat;
		L.PhaseEndTime = 0;
		RoundBoss = AAshenRelayBoss::SpawnEncounter(Anchor, 160.f);
		if (!RoundBoss.IsValid()) { CancelCountdown(); return; }
		GS->ForceNetUpdate();
	}
	if (L.Phase != ERelayMatchPhase::InCombat) return;

	// All damage callbacks for this world tick have completed. Victory wins ties.
	bool AllDead = true;
	for (const APlayerState* Entry : GS->PlayerArray)
	{
		const auto* PS = Cast<AAshenRelayPlayerState>(Entry);
		if (PS && PS->GetPlayerSlot() >= 0 && !PS->IsDead()) AllDead = false;
	}
	const bool Won = RoundBoss.IsValid() && RoundBoss->GetEnemyHealth() <= 0;
	if (!Won && !AllDead && !bDisconnectLoss && RoundBoss.IsValid()) return;
	L.Result = Won ? ERelayResult::Victory : ERelayResult::Defeat;
	L.Phase = Won ? ERelayMatchPhase::Victory : ERelayMatchPhase::Defeat;
	L.bSpecialVictory = Won && AllDead && !bDisconnectLoss;
	for (auto& Seat : L.Seats) Seat.bReady = false;
	for (auto& Timer : PendingRespawnTimers) GetWorldTimerManager().ClearTimer(Timer.Value);
	PendingRespawnTimers.Reset();
	if (RoundBoss.IsValid()) RoundBoss->Destroy();
	RoundBoss.Reset();
	GS->ForceNetUpdate();
	UE_LOG(LogAshenRelay, Log, TEXT("Round settled Match=%d Victory=%d LastEmber=%d Disconnect=%d"), L.MatchId, Won, L.bSpecialVictory, bDisconnectLoss);
}

#if !UE_BUILD_SHIPPING
void AAshenRelayGameMode::CollectD03ProbePlayers(TArray<AAshenRelayPlayerState*>& OutStates, TArray<APawn*>& OutPawns) const
{
	OutStates.Reset();
	OutPawns.Reset();

	const AGameStateBase* CurrentGameState = GetGameState<AGameStateBase>();
	if (!CurrentGameState)
	{
		return;
	}

	for (APlayerState* PlayerState : CurrentGameState->PlayerArray)
	{
		AAshenRelayPlayerState* RelayState = Cast<AAshenRelayPlayerState>(PlayerState);
		APlayerController* Controller = RelayState ? Cast<APlayerController>(RelayState->GetOwner()) : nullptr;
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (RelayState && Pawn && RelayState->GetAbilitySystemComponent() && RelayState->GetGrantedAbilityCount() >= 1)
		{
			OutStates.Add(RelayState);
			OutPawns.Add(Pawn);
		}
	}
}

void AAshenRelayGameMode::LogD03ProbeAttempt(const TCHAR* Action, int32 PlayerId, bool bResult, float Value)
{
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][D03Probe][Attempt] Action=%s PlayerId=%d Result=%d Value=%.1f"),
		Action, PlayerId, bResult ? 1 : 0, Value);
}

void AAshenRelayGameMode::TickD03Probe()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<AAshenRelayPlayerState*> States;
	TArray<APawn*> Pawns;
	CollectD03ProbePlayers(States, Pawns);
	if (States.Num() < 2 || Pawns.Num() < 2)
	{
		return;
	}

	AAshenRelayPlayerState* S0 = States[0];
	AAshenRelayPlayerState* S1 = States[1];

	switch (D03ProbeStage)
	{
	case 0:
	{
		// Give every client time to finish local map entry and initial replication before the probe starts.
		D03ProbeElapsed += 0.25f;
		if (D03ProbeElapsed < 10.f)
		{
			return;
		}
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][D03Probe][Stage] Name=LowCostSetup World=%s P0=%d P1=%d"),
			*GetPathNameSafe(World), S0->GetPlayerId(), S1->GetPlayerId());
		S0->SetStaminaForTest(10.f);
		S1->SetStaminaForTest(10.f);
		D03ProbeStage = 1;
		return;
	}
	case 1:
	{
		const bool bLow0 = S0->ActivateStrikeForTest(Pawns[1]);
		LogD03ProbeAttempt(TEXT("LowCostStrike"), S0->GetPlayerId(), bLow0, S0->GetStaminaValue());
		const bool bLow1 = S1->ActivateStrikeForTest(Pawns[0]);
		LogD03ProbeAttempt(TEXT("LowCostStrike"), S1->GetPlayerId(), bLow1, S1->GetStaminaValue());
		S0->LogAbilitySystemState(TEXT("D03ProbeLowCost"));
		S1->LogAbilitySystemState(TEXT("D03ProbeLowCost"));
		S0->SetStaminaForTest(25.f);
		S1->SetStaminaForTest(25.f);
		D03ProbeStage = 2;
		return;
	}
	case 2:
	{
		// Isolate each blocker before the first paid strike creates a cooldown.
		for (int32 Index = 0; Index < 2; ++Index)
		{
			AAshenRelayPlayerState* Source = States[Index];
			UAbilitySystemComponent* ASC = Source->GetAbilitySystemComponent();
			auto CheckBlocker = [&](const FGameplayTag& Tag, const TCHAR* Label)
			{
				if (!ASC || Source->GetStrikeCooldownRemaining() > 0.f || Source->GetStaminaValue() < 20.f
					|| Source->GetTemporaryStateTagCount() || Source->IsDead() || States[1 - Index]->IsDead())
				{
					UE_LOG(LogAshenRelay, Error, TEXT("D03Probe invalid baseline for %s"), Label);
					return;
				}
				ASC->AddLooseGameplayTag(Tag);
				const float Before = Source->GetStaminaValue();
				const float TargetBefore = States[1 - Index]->GetHealthValue();
				const bool bActivated = Source->ActivateStrikeForTest(Pawns[1 - Index]);
				ASC->RemoveLooseGameplayTag(Tag);
				if (bActivated || Source->GetStaminaValue() != Before || Source->GetStrikeCooldownRemaining() > 0.f
					|| States[1 - Index]->GetHealthValue() != TargetBefore)
				{
					UE_LOG(LogAshenRelay, Error, TEXT("D03Probe unexpected activation or side effect for %s"), Label);
				}
				LogD03ProbeAttempt(Label, Source->GetPlayerId(), bActivated, Source->GetStaminaValue());
			};
			CheckBlocker(AshenRelayGameplayTags::State_Control_Stunned, TEXT("ControlStrike"));
			CheckBlocker(AshenRelayGameplayTags::State_Downed, TEXT("DownedStrike"));
		}
		const bool bStrike0 = S0->ActivateStrikeForTest(Pawns[1]);
		LogD03ProbeAttempt(TEXT("Strike"), S0->GetPlayerId(), bStrike0, S0->GetStrikeCooldownRemaining());
		const bool bStrike1 = S1->ActivateStrikeForTest(Pawns[0]);
		LogD03ProbeAttempt(TEXT("Strike"), S1->GetPlayerId(), bStrike1, S1->GetStrikeCooldownRemaining());
		D03ProbeElapsed = 0.f;
		D03ProbeStage = 3;
		return;
	}
	case 3:
	{
		// Hold the 60-health window long enough for at least one replication update to reach both clients.
		D03ProbeElapsed += 0.25f;
		if (D03ProbeElapsed < 1.f)
		{
			return;
		}
		S0->LogAbilitySystemState(TEXT("D03ProbeStrike"));
		S1->LogAbilitySystemState(TEXT("D03ProbeStrike"));
		S0->SetStaminaForTest(50.f);
		S1->SetStaminaForTest(50.f);

		const bool bCooldown0 = S0->ActivateStrikeForTest(Pawns[1]);
		LogD03ProbeAttempt(TEXT("CooldownStrike"), S0->GetPlayerId(), bCooldown0, S0->GetStrikeCooldownRemaining());
		const bool bCooldown1 = S1->ActivateStrikeForTest(Pawns[0]);
		LogD03ProbeAttempt(TEXT("CooldownStrike"), S1->GetPlayerId(), bCooldown1, S1->GetStrikeCooldownRemaining());

		const bool bTemp0 = S0->ApplyTemporaryStateForTest();
		LogD03ProbeAttempt(TEXT("TempState"), S0->GetPlayerId(), bTemp0, S0->GetMaxStaminaValue());
		const bool bTemp1 = S1->ApplyTemporaryStateForTest();
		LogD03ProbeAttempt(TEXT("TempState"), S1->GetPlayerId(), bTemp1, S1->GetMaxStaminaValue());

		S0->LogAbilitySystemState(TEXT("D03ProbeTempState"));
		S1->LogAbilitySystemState(TEXT("D03ProbeTempState"));

		D03ProbeOldPawns[0] = Pawns[0];
		D03ProbeOldPawns[1] = Pawns[1];
		const bool bKill0 = S0->ApplyDamageToSelfForTest(200.f);
		LogD03ProbeAttempt(TEXT("Kill"), S0->GetPlayerId(), bKill0, S0->GetHealthValue());
		const bool bKill1 = S1->ApplyDamageToSelfForTest(200.f);
		LogD03ProbeAttempt(TEXT("Kill"), S1->GetPlayerId(), bKill1, S1->GetHealthValue());
		S0->LogAbilitySystemState(TEXT("D03ProbeDeath"));
		S1->LogAbilitySystemState(TEXT("D03ProbeDeath"));

		const bool bDeadDamage0 = S0->ApplyDamageToSelfForTest(10.f);
		LogD03ProbeAttempt(TEXT("DeadDamage"), S0->GetPlayerId(), bDeadDamage0, S0->GetHealthValue());
		const bool bDeadDamage1 = S1->ApplyDamageToSelfForTest(10.f);
		LogD03ProbeAttempt(TEXT("DeadDamage"), S1->GetPlayerId(), bDeadDamage1, S1->GetHealthValue());
		const bool bDeadStrike0 = S0->ActivateStrikeForTest(Pawns[1]);
		LogD03ProbeAttempt(TEXT("DeadStrike"), S0->GetPlayerId(), bDeadStrike0, S0->GetStaminaValue());
		const bool bDeadStrike1 = S1->ActivateStrikeForTest(Pawns[0]);
		LogD03ProbeAttempt(TEXT("DeadStrike"), S1->GetPlayerId(), bDeadStrike1, S1->GetStaminaValue());

		D03ProbeStage = 4;
		D03ProbeElapsed = 0.f;
		return;
	}
	case 4:
	{
		// Wait for the automatic respawn after death, log it once, then wait for the kept cooldown to expire.
		if (Pawns[0] == D03ProbeOldPawns[0].Get() || Pawns[1] == D03ProbeOldPawns[1].Get())
		{
			return;
		}
		if (S0->IsDead() || S1->IsDead() || S0->GetHealthValue() < 99.9f || S1->GetHealthValue() < 99.9f)
		{
			return;
		}
		if (!bD03ProbeAutoRespawnLogged)
		{
			S0->LogAbilitySystemState(TEXT("D03ProbeAutoRespawn"));
			S1->LogAbilitySystemState(TEXT("D03ProbeAutoRespawn"));
			bD03ProbeAutoRespawnLogged = true;
		}
		// Wait until the cooldown effect is actually removed, not just nearly expired: GAS blocks
		// activation for the entire time the cooldown effect is active.
		if (S0->GetStrikeCooldownRemaining() > 0.f || S1->GetStrikeCooldownRemaining() > 0.f
			|| S0->GetActiveEffectCount() > 0 || S1->GetActiveEffectCount() > 0)
		{
			return;
		}

		D03ProbeOldPawns[0] = Pawns[0];
		D03ProbeOldPawns[1] = Pawns[1];
		const bool bPost0 = S0->ActivateStrikeForTest(Pawns[1]);
		LogD03ProbeAttempt(TEXT("PostRespawnStrike"), S0->GetPlayerId(), bPost0, S0->GetStrikeCooldownRemaining());
		const bool bPost1 = S1->ActivateStrikeForTest(Pawns[0]);
		LogD03ProbeAttempt(TEXT("PostRespawnStrike"), S1->GetPlayerId(), bPost1, S1->GetStrikeCooldownRemaining());
		const bool bSecondKill0 = S0->ApplyDamageToSelfForTest(200.f);
		LogD03ProbeAttempt(TEXT("SecondKill"), S0->GetPlayerId(), bSecondKill0, S0->GetHealthValue());
		const bool bSecondKill1 = S1->ApplyDamageToSelfForTest(200.f);
		LogD03ProbeAttempt(TEXT("SecondKill"), S1->GetPlayerId(), bSecondKill1, S1->GetHealthValue());
		S0->LogAbilitySystemState(TEXT("D03ProbeSecondDeath"));
		S1->LogAbilitySystemState(TEXT("D03ProbeSecondDeath"));
		D03ProbeStage = 5;
		return;
	}
	case 5:
	{
		if (Pawns[0] == D03ProbeOldPawns[0].Get() || Pawns[1] == D03ProbeOldPawns[1].Get())
		{
			return;
		}
		if (S0->IsDead() || S1->IsDead() || S0->GetHealthValue() < 99.9f || S1->GetHealthValue() < 99.9f)
		{
			return;
		}
		S0->LogAbilitySystemState(TEXT("D03ProbeCooldownRespawn"));
		S1->LogAbilitySystemState(TEXT("D03ProbeCooldownRespawn"));
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameMode][D03Probe][Complete] World=%s"), *GetPathNameSafe(World));
		World->GetTimerManager().ClearTimer(D03ProbeTimer);
		D03ProbeStage = 6;
		return;
	}
	default:
		return;
	}
}
#endif
