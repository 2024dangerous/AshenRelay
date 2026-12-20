#include "AshenRelayGameState.h"

#if !UE_BUILD_SHIPPING
#include "AshenRelay.h"
#include "AshenRelayBoss.h"
#include "AshenRelayPlayerController.h"
#include "AshenRelayPlayerState.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Opt-in standalone acceptance run. The dedicated server observes only. Client actions go through
// normal input, movement and replication; no test RPCs, health edits or spawn commands.
void AAshenRelayGameState::TickNetworkExercise()
{
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const bool Changed = ObservedMatch != Lobby.MatchId || ObservedPhase != Lobby.Phase;
	if (Changed)
	{
		ObservedMatch = Lobby.MatchId;
		ObservedPhase = Lobby.Phase;
		PhaseStarted = Now;
		NextKey = Now + 0.25;
	}

	const bool Listen = GetNetMode() == NM_ListenServer;
	auto* PC = GetNetMode() == NM_DedicatedServer ? nullptr : World->GetFirstPlayerController();
	auto* RelayPC = Cast<AAshenRelayPlayerController>(PC);
	auto* PS = PC ? PC->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
	const int32 Slot = PS ? PS->GetPlayerSlot() : INDEX_NONE;
	if (RelayPC && RelayPC->IsLocalController() && Lobby.bLoginRequired && PS && !PS->IsLoggedIn() && !RelayPC->IsLoginPending() && Now >= NextLoginTry)
	{
		// D10-01: this probe runs with the default login requirement. One account per client process;
		// try registration first and fall back to login when the account already exists.
		static FString ProbeAccount;
		if (ProbeAccount.IsEmpty())
		{
			ProbeAccount = FString::Printf(TEXT("d10p%u"), FPlatformProcess::GetCurrentProcessId());
		}
		const ERelayLoginCode Last = RelayPC->GetLastLoginCode();
		if (Last == ERelayLoginCode::None)
		{
			RelayPC->SubmitLogin(ProbeAccount, TEXT("d10pass1"), true);
			NextLoginTry = Now + 0.4;
		}
		else if (Last == ERelayLoginCode::AccountExists)
		{
			RelayPC->SubmitLogin(ProbeAccount, TEXT("d10pass1"), false);
			NextLoginTry = Now + 0.4;
		}
	}
	if (Changed || Now >= NextReport)
	{
		NextReport = Now + 0.5;
		int32 Lag = -1, Loss = -1;
#if DO_ENABLE_NET_TEST
		if (const auto* Driver = World->GetNetDriver())
		{
			Lag = Driver->PacketSimulationSettings.PktLag;
			Loss = Driver->PacketSimulationSettings.PktLoss;
		}
#endif
		FString Stats;
		for (const auto& Seat : Lobby.Seats)
		{
			Stats += FString::Printf(TEXT(" %.0f,%d,%d,%d,%d"), Seat.DamageDealt, Seat.BreakContributions,
				Seat.BreakTriggers, Seat.Deaths, Seat.AwayUntil > 0 ? 1 : 0);
		}
		UE_LOG(LogAshenRelay, Log, TEXT("D10 role=%s slot=%d id=%d match=%d phase=%s result=%s count=%d lag=%d loss=%d ping=%.1f time=%.2f stats=%s"),
			Listen ? TEXT("listen") : HasAuthority() ? TEXT("server") : TEXT("client"), Slot, PS ? PS->GetPlayerId() : -1, Lobby.MatchId,
			*UEnum::GetValueAsString(Lobby.Phase), *UEnum::GetValueAsString(Lobby.Result), Lobby.Combatants,
			Lag, Loss, PS ? PS->GetPingInMilliseconds() : 0.f, Now, *Stats);
	}
	if (!PC || !PC->IsLocalController() || !Lobby.Seats.IsValidIndex(Slot) || Lobby.MatchId > 3) return;

	const bool Reconnect = FParse::Param(FCommandLine::Get(), TEXT("AshenD10Reconnect"));
	const double Elapsed = Now - PhaseStarted;
	if (Reconnect && Lobby.Phase == ERelayMatchPhase::InCombat && Slot == 1 && Lobby.MatchId <= 2 && Elapsed > 0.6)
	{
		// One client per process. Remember departures across world travel, not gameplay rounds.
		static int32 Departed = 0;
		int32 Port = 0;
		if (Departed < Lobby.MatchId && FParse::Value(FCommandLine::Get(), TEXT("AshenD10Port="), Port)
			&& Port > 0 && Port <= 65535 && World->URL.Host == TEXT("127.0.0.1"))
		{
			Departed = Lobby.MatchId;
			bNetworkExercise = false;
			// 15 s grace: exceed it so the reconnect is a new identity, then rematch in the same process.
			const float Wait = Lobby.MatchId == 1 ? 2.f : 18.f;
			TWeakObjectPtr<UGameInstance> Instance = World->GetGameInstance();
			UE_LOG(LogAshenRelay, Log, TEXT("D10 leave match=%d slot=%d id=%d wait=%.0f"), Lobby.MatchId, Slot, PS->GetPlayerId(), Wait);
			UGameplayStatics::OpenLevel(World, TEXT("/Engine/Maps/Entry"), true);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Instance, Port](float)
			{
				if (Instance.IsValid())
				{
					if (auto* Local = Instance->GetFirstLocalPlayerController())
						Local->ClientTravel(FString::Printf(TEXT("127.0.0.1:%d"), Port), TRAVEL_Absolute);
				}
				return false;
			}), Wait);
			return;
		}
	}

	auto Press = [PC](FKey Key)
	{
		const auto Device = FInputDeviceId::CreateFromInternalId(0);
		PC->InputKey(FInputKeyEventArgs(nullptr, Device, Key, IE_Pressed, FPlatformTime::Cycles64()));
		PC->InputKey(FInputKeyEventArgs(nullptr, Device, Key, IE_Released, FPlatformTime::Cycles64()));
	};
	const auto& Seat = Lobby.Seats[Slot];
	if (Lobby.Phase == ERelayMatchPhase::Preparing && !Seat.bReady && Now >= NextKey)
	{
		Press(EKeys::R);
		NextKey = Now + 1;
	}
	if (Lobby.Result != ERelayResult::None && Lobby.MatchId < 3 && !Seat.bRematch && Elapsed >= 1.5 && Now >= NextKey)
	{
		Press(EKeys::Y);
		NextKey = Now + 1;
	}
	APawn* Pawn = PC->GetPawn();
	if (Lobby.Phase != ERelayMatchPhase::InCombat || !Pawn || PS->IsDead() || Lobby.Combatants < Lobby.Capacity) return;
	for (TActorIterator<AAshenRelayBoss> It(World); It; ++It)
	{
		const FVector Offset = It->GetActorLocation() - Pawn->GetActorLocation();
		if (Offset.Size2D() > 150.f) Pawn->AddMovementInput(Offset.GetSafeNormal2D());
		if (Lobby.MatchId != 2 && Offset.Size2D() < 185.f && Now >= NextKey && (!Reconnect || Elapsed > 0.9))
		{
			Press(EKeys::LeftMouseButton);
			NextKey = Now + 0.29;
		}
		break;
	}
}
#endif
