// Copyright Epic Games, Inc. All Rights Reserved.


#include "AshenRelayPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"
#include "InputMappingContext.h"
#include "Blueprint/UserWidget.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "AshenRelay.h"
#include "AshenRelayBoss.h"
#include "AshenRelayEnemy.h"
#include "AshenRelayGameMode.h"
#include "AshenRelayGameState.h"
#include "Components/InputComponent.h"
#include "AshenRelayHUD.h"
#include "AshenRelayPlayerState.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Widgets/Input/SVirtualJoystick.h"

void AAshenRelayPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// only spawn touch controls on local player controllers
	if (IsLocalPlayerController() && ShouldUseTouchControls())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);

		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogAshenRelay, Error, TEXT("Could not spawn mobile controls widget."));

		}

	}

	// D07: replace the engine's default client HUD with the project HUD on local network clients only.
	// Server worlds keep no HUD; every drawn value on the client comes from replicated state.
	if (IsLocalPlayerController() && GetNetMode() == NM_Client)
	{
		if (MyHUD)
		{
			MyHUD->Destroy();
			MyHUD = nullptr;
		}
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.Instigator = GetInstigator();
		SpawnParams.ObjectFlags |= RF_Transient;
		MyHUD = GetWorld()->SpawnActor<AAshenRelayHUD>(SpawnParams);
	}

	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	const AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][BeginPlay] World=%s Controller=%s LocalRole=%s IsLocal=%d PlayerState=%s PlayerId=%d PlayerSlot=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), IsLocalPlayerController() ? 1 : 0,
		*GetNameSafe(CurrentPlayerState), CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE);

#if !UE_BUILD_SHIPPING
	if (IsLocalPlayerController() && FParse::Param(FCommandLine::Get(), TEXT("AshenNetProbe")))
	{
		// External dedicated-server acceptance automation: a real client process logs its ASC state, requests a
		// respawn through the normal Server RPC path, and logs again once the new pawn is bound. Only active when
		// the process is started with -AshenNetProbe; normal play and shipping builds never enter this path.
		NetProbeStage = 1;
		NetProbeElapsed = 0.f;
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][NetProbe] Armed World=%s Controller=%s"),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(this));
	}
#endif
}

void AAshenRelayPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (NetProbeStage == 0)
	{
		return;
	}

	AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>();
	UWorld* CurrentWorld = GetWorld();
	const AGameStateBase* CurrentGameState = CurrentWorld ? CurrentWorld->GetGameState<AGameStateBase>() : nullptr;

	if (NetProbeStage == 1)
	{
		// Wait until both players exist, this client owns a pawn and its replicated starter ability is present.
		const bool bReady = RelayPlayerState && GetPawn() && RelayPlayerState->GetAbilitySystemComponent()
			&& RelayPlayerState->GetGrantedAbilityCount() >= 1
			&& CurrentGameState && CurrentGameState->PlayerArray.Num() >= 2;
		if (!bReady)
		{
			NetProbeElapsed = 0.f;
			return;
		}
		NetProbeElapsed += DeltaTime;
		if (NetProbeElapsed < 2.0f)
		{
			return;
		}

		RelayPlayerState->LogAbilitySystemState(TEXT("ClientProbeBeforeRespawn"));
		NetProbeInitialPawn = GetPawn();
		NetProbeStage = 2;
		NetProbeElapsed = 0.f;
		AshenRespawn();
		return;
	}

	if (NetProbeStage == 2)
	{
		// Wait until the server-authoritative respawn produced a new pawn and the ASC's Avatar points at it.
		const bool bNewPawnBound = RelayPlayerState && GetPawn() && GetPawn() != NetProbeInitialPawn.Get()
			&& RelayPlayerState->GetAbilitySystemAvatarActor() == GetPawn();
		if (!bNewPawnBound)
		{
			NetProbeElapsed = 0.f;
			return;
		}
		NetProbeElapsed += DeltaTime;
		if (NetProbeElapsed < 1.5f)
		{
			return;
		}

		RelayPlayerState->LogAbilitySystemState(TEXT("ClientProbeAfterRespawn"));
		NetProbeStage = 3;
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][NetProbe][Complete] World=%s PlayerId=%d Pawn=%s"),
			*GetPathNameSafe(CurrentWorld), RelayPlayerState->GetPlayerId(), *GetNameSafe(GetPawn()));
	}
}

void AAshenRelayPlayerController::SendRoundInput(uint8 Action)
{
	if (const auto* GS = GetWorld()->GetGameState<AAshenRelayGameState>())
		RequestRoundAction(GS->GetLobbyState().MatchId, Action);
}

void AAshenRelayPlayerController::RequestRoundAction(int32 MatchId, uint8 Action)
{
	if (!IsLocalController()) return;
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, MatchId, Action]()
	{
		ServerRoundAction(MatchId, Action);
	}));
}

void AAshenRelayPlayerController::ServerRoundAction_Implementation(int32 MatchId, uint8 Action)
{
	if (auto* Mode = GetWorld()->GetAuthGameMode<AAshenRelayGameMode>())
		Mode->RequestRound(this, MatchId, Action);
}

void AAshenRelayPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &AAshenRelayPlayerController::ReadyInput);
	InputComponent->BindKey(EKeys::C, IE_Pressed, this, &AAshenRelayPlayerController::CancelInput);
	InputComponent->BindKey(EKeys::Y, IE_Pressed, this, &AAshenRelayPlayerController::RematchInput);

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		// Add Input Mapping Contexts
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}

			// only add these IMCs if we're not using mobile touch input
			if (!ShouldUseTouchControls())
			{
				for (UInputMappingContext* CurrentContext : MobileExcludedMappingContexts)
				{
					Subsystem->AddMappingContext(CurrentContext, 0);
				}
			}
		}
	}
}

void AAshenRelayPlayerController::OnPossess(APawn* InPawn)
{
	// Super sets the pawn, calls Pawn->PossessedBy (server-side) and sends ClientRestart to the owning client.
	Super::OnPossess(InPawn);

	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	const AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][OnPossess] World=%s Controller=%s LocalRole=%s IsLocal=%d PlayerId=%d PlayerSlot=%d Pawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), IsLocalPlayerController() ? 1 : 0,
		CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*GetNameSafe(GetPawn()));
}

void AAshenRelayPlayerController::OnUnPossess()
{
	APawn* PreviousPawn = GetPawn();
	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	const AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>();

	Super::OnUnPossess();

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][OnUnPossess] World=%s Controller=%s LocalRole=%s IsLocal=%d PlayerId=%d PlayerSlot=%d OldPawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), IsLocalPlayerController() ? 1 : 0,
		CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*GetNameSafe(PreviousPawn));
}

void AAshenRelayPlayerController::AcknowledgePossession(APawn* P)
{
	// Runs on the owning client: the local controller now drives P. Super also tells the server it was acknowledged.
	Super::AcknowledgePossession(P);

	const APlayerState* CurrentPlayerState = GetPlayerState<APlayerState>();
	const AAshenRelayPlayerState* RelayPlayerState = GetPlayerState<AAshenRelayPlayerState>();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][AcknowledgePossession] World=%s Controller=%s LocalRole=%s IsLocal=%d PlayerId=%d PlayerSlot=%d Pawn=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), IsLocalPlayerController() ? 1 : 0,
		CurrentPlayerState ? CurrentPlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		*GetNameSafe(P));

	if (AAshenRelayPlayerState* AcknowledgedState = GetPlayerState<AAshenRelayPlayerState>())
	{
		AcknowledgedState->LogAbilitySystemState(TEXT("ClientAcknowledge"));
	}
}

void AAshenRelayPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][EndPlay] World=%s Controller=%s LocalRole=%s IsLocal=%d Reason=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), IsLocalPlayerController() ? 1 : 0,
		*UEnum::GetValueAsString(EndPlayReason));
}

void AAshenRelayPlayerController::AshenRespawn()
{
	// Development helper. On a client this is sent to the server; the server never trusts a client-specified pawn.
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][AshenRespawn] World=%s Controller=%s NetMode=%d LocalRole=%s RemoteRole=%s HasConnection=%d AuthGameMode=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), static_cast<int32>(GetNetMode()),
		*UEnum::GetValueAsString(GetLocalRole()), *UEnum::GetValueAsString(GetRemoteRole()),
		GetNetConnection() ? 1 : 0, GetWorld() && GetWorld()->GetAuthGameMode() ? 1 : 0);

	// Editor Python (and Blueprint editor utilities) run under FEditorScriptExecutionGuard, which makes
	// AActor::GetFunctionCallspace report Local and would execute this Server RPC on the client itself.
	// Deferring one tick lets the command work identically from the PIE console and from editor automation.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &AAshenRelayPlayerController::SendRespawnRequest));
	}
}

void AAshenRelayPlayerController::SendRespawnRequest()
{
	ServerAshenRespawn();
}

void AAshenRelayPlayerController::ServerAshenRespawn_Implementation()
{
#if !UE_BUILD_SHIPPING
	// Only a deliberately configured development server may accept the D01 probe.
	// Never interrupt the death timer, even on a probe server.
	const auto* State = GetPlayerState<AAshenRelayPlayerState>();
	if (!HasAuthority() || !FParse::Param(FCommandLine::Get(), TEXT("AshenAllowManualRespawn"))
		|| !State || State->IsDead() || !IsValid(GetPawn()))
	{
		return;
	}
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][ServerAshenRespawn] World=%s Controller=%s NetMode=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), static_cast<int32>(GetNetMode()),
		*UEnum::GetValueAsString(GetLocalRole()));

	// Uses "this" (the RPC's owning controller) instead of a client-supplied target, so a client can only respawn itself.
	if (AAshenRelayGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AAshenRelayGameMode>() : nullptr)
	{
		if (GameMode->AllowsDebugEncounter()) GameMode->RespawnPlayer(this);
	}
#endif
}

void AAshenRelayPlayerController::AshenBoss()
{
#if WITH_EDITOR
	// Development console helper for manual PIE play. The client only requests a spawn; the server
	// decides using its own pawn for this controller. Ignored outside editor PIE worlds.
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][AshenBoss] World=%s Controller=%s NetMode=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), static_cast<int32>(GetNetMode()),
		*UEnum::GetValueAsString(GetLocalRole()));

	// Defer one tick like AshenRespawn so the Server RPC also works when invoked under an editor scripting guard.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &AAshenRelayPlayerController::SendBossRequest));
	}
#endif
}

void AAshenRelayPlayerController::SendBossRequest()
{
	ServerAshenBoss();
}

void AAshenRelayPlayerController::ServerAshenBoss_Implementation()
{
#if WITH_EDITOR
	if (!HasAuthority() || !GetWorld() || GetWorld()->WorldType != EWorldType::PIE)
	{
		return;
	}
	const auto* Mode = GetWorld()->GetAuthGameMode<AAshenRelayGameMode>();
	if (!Mode || !Mode->AllowsDebugEncounter()) return;
	APawn* SpawnPawn = GetPawn();
	if (!SpawnPawn)
	{
		UE_LOG(LogAshenRelay, Warning, TEXT("[PIE Net][AAshenRelayPlayerController][ServerAshenBoss] Refused: no pawn World=%s Controller=%s"),
			*GetPathNameSafe(GetWorld()), *GetNameSafe(this));
		return;
	}
	for (TActorIterator<AAshenRelayEnemy> It(GetWorld()); It; ++It)
	{
		if (It->GetEnemyHealth() > 0.f)
		{
			UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][ServerAshenBoss] Refused: enemy alive Enemy=%s World=%s"),
				*GetNameSafe(*It), *GetPathNameSafe(GetWorld()));
			ClientMessage(TEXT("AshenBoss: an enemy is still alive."));
			return;
		}
	}
	AAshenRelayBoss* Boss = AAshenRelayBoss::SpawnEncounter(SpawnPawn);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][ServerAshenBoss] World=%s Controller=%s Pawn=%s Spawned=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(SpawnPawn), Boss ? 1 : 0);
	ClientMessage(Boss ? TEXT("AshenBoss: Boss spawned.") : TEXT("AshenBoss: spawn failed."));
#endif
}

bool AAshenRelayPlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}
