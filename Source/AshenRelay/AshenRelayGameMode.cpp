// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameMode.h"
#include "AshenRelay.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayEnemy.h"
#include "AshenRelayBoss.h"
#include "AshenRelayGameState.h"
#include "AshenRelayPlayerController.h"
#include "AshenRelayPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AshenRelayGameplayTags.h"
#include "Engine/World.h"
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

	if (APlayerController* ExitingPC = Cast<APlayerController>(Exiting))
	{
		ClearPendingRespawn(ExitingPC);
	}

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

	if (!bEncounterStarted && NewPlayer && NewPlayer->IsPlayerController() && NewPlayer->GetPawn())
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
	if (!HasAuthority() || !IsValid(PlayerController))
	{
		return false;
	}

	AAshenRelayPlayerState* RelayPlayerState = PlayerController->GetPlayerState<AAshenRelayPlayerState>();
	if (!IsValid(RelayPlayerState))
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

	ClearPendingRespawn(PlayerController);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Delay = FMath::Max(0.1f, RespawnDelay);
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
