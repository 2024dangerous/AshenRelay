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
#include "AshenRelayCharacter.h"
#include "AshenRelayEnemy.h"
#include "AshenRelayGameMode.h"
#include "AshenRelayGameState.h"
#include "Components/InputComponent.h"
#include "AshenRelayHUD.h"
#include "AshenRelayPlayerState.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "InputKeyEventArgs.h"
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

	// D07: replace the engine's default client HUD with the project HUD on locally controlled non-dedicated
	// controllers (network clients, listen hosts and standalone). Server worlds keep no HUD; every drawn value
	// on the client comes from replicated state. D10-01 uses the same HUD for the login panel.
	if (IsLocalPlayerController() && GetNetMode() != NM_DedicatedServer)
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
	SyncLoginInputMode();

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

bool AAshenRelayPlayerController::IsLoginUiActive() const
{
	if (!IsLocalController() || GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}
	const UWorld* World = GetWorld();
	const AAshenRelayGameState* GS = World ? World->GetGameState<AAshenRelayGameState>() : nullptr;
	const AAshenRelayPlayerState* PS = GetPlayerState<AAshenRelayPlayerState>();
	return GS && GS->ReadLobby().bLoginRequired && PS && !PS->IsLoggedIn();
}

void AAshenRelayPlayerController::SubmitLogin(const FString& Account, const FString& Password, bool bRegister)
{
	if (!IsLocalController() || bLoginPending)
	{
		return;
	}
	const FString Trimmed = Account.TrimStartAndEnd();
	if (Trimmed.IsEmpty() || Password.IsEmpty())
	{
		LoginStatusText = TEXT("Enter account and password");
		LastLoginCode = ERelayLoginCode::BadInput;
		return;
	}
	bLoginPending = true;
	LoginPendingAccount = Trimmed;
	LoginPendingPassword = Password;
	bLoginRegisterQueued = bRegister;
	LoginStatusText = bRegister ? TEXT("Registering...") : TEXT("Signing in...");
	if (UWorld* World = GetWorld())
	{
		// Defer one tick so editor scripting guards cannot turn the Server RPC into a local call.
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &AAshenRelayPlayerController::SendLoginRequest));
	}
}

void AAshenRelayPlayerController::SendLoginRequest()
{
	ServerLogin(LoginPendingAccount, LoginPendingPassword, bLoginRegisterQueued);
}

void AAshenRelayPlayerController::ServerLogin_Implementation(const FString& Account, const FString& Password, bool bRegister)
{
	if (AAshenRelayGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AAshenRelayGameMode>() : nullptr)
	{
		Mode->RequestLogin(this, Account, Password, bRegister);
	}
}

void AAshenRelayPlayerController::ClientLoginResult_Implementation(uint8 RawCode, const FString& Message, const FString& AccountName)
{
	const ERelayLoginCode Code = static_cast<ERelayLoginCode>(RawCode);
	LastLoginCode = Code;
	bLoginPending = false;
	LoginPendingPassword.Empty();
	LoginStatusText = Message;
	if (Code == ERelayLoginCode::Success || Code == ERelayLoginCode::Registered)
	{
		LoginPasswordInput.Empty();
		bShowMouseCursor = false;
	}
	else
	{
		if (Code == ERelayLoginCode::BadCredentials)
		{
			LoginPasswordInput.Empty();
		}
		LoginFocus = 1;
	}
	UE_LOG(LogAshenRelay, Log, TEXT("[Login] Client Controller=%s Code=%s Account=%s"), *GetNameSafe(this),
		LoginCodeName(Code), *AccountName);
}

#if WITH_EDITOR
void AAshenRelayPlayerController::TypeLoginKeysForTest(const FString& Account, const FString& Password, bool bRegister)
{
	if (!IsLocalController() || !IsLoginUiActive())
	{
		return;
	}
	LoginFocus = 0;
	LoginAccountInput.Reset();
	LoginPasswordInput.Reset();
	LoginStatusText.Reset();
	LastLoginCode = ERelayLoginCode::None;
	const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
	auto Tap = [this, Device](const FKey& Key, EInputEvent Event)
	{
		InputKey(FInputKeyEventArgs(nullptr, Device, Key, Event, FPlatformTime::Cycles64()));
	};
	auto TypeChar = [&Tap](TCHAR Char)
	{
		static const FKey Letters[26] = {
			EKeys::A, EKeys::B, EKeys::C, EKeys::D, EKeys::E, EKeys::F, EKeys::G, EKeys::H, EKeys::I,
			EKeys::J, EKeys::K, EKeys::L, EKeys::M, EKeys::N, EKeys::O, EKeys::P, EKeys::Q, EKeys::R,
			EKeys::S, EKeys::T, EKeys::U, EKeys::V, EKeys::W, EKeys::X, EKeys::Y, EKeys::Z };
		static const FKey Digits[10] = {
			EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
			EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		if (Char >= 'a' && Char <= 'z')
		{
			Tap(Letters[Char - 'a'], IE_Pressed);
			Tap(Letters[Char - 'a'], IE_Released);
		}
		else if (Char >= 'A' && Char <= 'Z')
		{
			Tap(EKeys::LeftShift, IE_Pressed);
			Tap(Letters[Char - 'A'], IE_Pressed);
			Tap(Letters[Char - 'A'], IE_Released);
			Tap(EKeys::LeftShift, IE_Released);
		}
		else if (Char >= '0' && Char <= '9')
		{
			Tap(Digits[Char - '0'], IE_Pressed);
			Tap(Digits[Char - '0'], IE_Released);
		}
	};
	for (const TCHAR Char : Account)
	{
		TypeChar(Char);
	}
	Tap(EKeys::Tab, IE_Pressed);
	Tap(EKeys::Tab, IE_Released);
	for (const TCHAR Char : Password)
	{
		TypeChar(Char);
	}
	Tap(EKeys::Tab, IE_Pressed);
	Tap(EKeys::Tab, IE_Released);
	if (bRegister)
	{
		Tap(EKeys::Tab, IE_Pressed);
		Tap(EKeys::Tab, IE_Released);
	}
	Tap(EKeys::Enter, IE_Pressed);
	Tap(EKeys::Enter, IE_Released);
}
#endif

void AAshenRelayPlayerController::SyncLoginInputMode()
{
	if (!IsLocalController())
	{
		return;
	}
	const bool bActive = IsLoginUiActive();
	if (bActive == bLoginInputModeActive)
	{
		return;
	}
	bLoginInputModeActive = bActive;
	if (bActive)
	{
		bShowMouseCursor = true;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		LoginFocus = 0;
		LoginAccountInput.Reset();
		LoginPasswordInput.Reset();
		LoginStatusText.Reset();
		LastLoginCode = ERelayLoginCode::None;
	}
	else
	{
		bShowMouseCursor = false;
		SetInputMode(FInputModeGameOnly());
	}
}

bool AAshenRelayPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (IsLoginUiActive() && IsLocalController())
	{
		if (Params.Key == EKeys::LeftShift || Params.Key == EKeys::RightShift)
		{
			if (Params.Event == IE_Pressed)
			{
				bLoginShift = true;
			}
			else if (Params.Event == IE_Released)
			{
				bLoginShift = false;
			}
			return true;
		}
		if (Params.Event == IE_Pressed || Params.Event == IE_Repeat)
		{
			HandleLoginKey(Params);
		}
		return true;
	}
	return Super::InputKey(Params);
}

void AAshenRelayPlayerController::HandleLoginKey(const FInputKeyEventArgs& Params)
{
	const FKey Key = Params.Key;
	const bool bPressed = Params.Event == IE_Pressed;
	if (Key == EKeys::CapsLock)
	{
		if (bPressed)
		{
			bLoginCaps = !bLoginCaps;
		}
		return;
	}
	if (Key == EKeys::Tab)
	{
		if (bPressed)
		{
			LoginFocus = (LoginFocus + 1) % 4;
		}
		return;
	}
	if (Key == EKeys::Enter)
	{
		if (bPressed && !bLoginPending)
		{
			SubmitLogin(LoginAccountInput, LoginPasswordInput, LoginFocus == 3);
		}
		return;
	}
	if (Key == EKeys::BackSpace)
	{
		if (LoginFocus == 0 && !LoginAccountInput.IsEmpty())
		{
			LoginAccountInput = LoginAccountInput.LeftChop(1);
		}
		else if (LoginFocus == 1 && !LoginPasswordInput.IsEmpty())
		{
			LoginPasswordInput = LoginPasswordInput.LeftChop(1);
		}
		return;
	}
	if (Key == EKeys::LeftMouseButton)
	{
		if (!bPressed || bLoginPending)
		{
			return;
		}
		float MouseX = 0.f, MouseY = 0.f;
		int32 ViewX = 0, ViewY = 0;
		const bool bHasMouse = GetMousePosition(MouseX, MouseY);
		if (bHasMouse)
		{
			GetViewportSize(ViewX, ViewY);
		}
		if (bHasMouse && ViewX > 0 && ViewY > 0)
		{
			const FAshenRelayLoginRects R = AshenRelayLoginLayout::Compute(float(ViewX), float(ViewY));
			const FVector2D Point(MouseX, MouseY);
			if (R.Account.IsInside(Point))
			{
				LoginFocus = 0;
			}
			else if (R.Password.IsInside(Point))
			{
				LoginFocus = 1;
			}
			else if (R.LoginButton.IsInside(Point))
			{
				LoginFocus = 2;
				SubmitLogin(LoginAccountInput, LoginPasswordInput, false);
			}
			else if (R.RegisterButton.IsInside(Point))
			{
				LoginFocus = 3;
				SubmitLogin(LoginAccountInput, LoginPasswordInput, true);
			}
		}
		return;
	}
	if (LoginFocus != 0 && LoginFocus != 1)
	{
		return;
	}

	static const FKey Letters[26] = {
		EKeys::A, EKeys::B, EKeys::C, EKeys::D, EKeys::E, EKeys::F, EKeys::G, EKeys::H, EKeys::I,
		EKeys::J, EKeys::K, EKeys::L, EKeys::M, EKeys::N, EKeys::O, EKeys::P, EKeys::Q, EKeys::R,
		EKeys::S, EKeys::T, EKeys::U, EKeys::V, EKeys::W, EKeys::X, EKeys::Y, EKeys::Z };
	static const FKey Digits[10] = {
		EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
		EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
	TCHAR Char = 0;
	for (int32 Index = 0; Index < 26 && Char == 0; ++Index)
	{
		if (Key == Letters[Index])
		{
			const bool bUpper = bLoginShift != bLoginCaps;
			Char = TCHAR((bUpper ? 'A' : 'a') + Index);
		}
	}
	for (int32 Index = 0; Index < 10 && Char == 0; ++Index)
	{
		if (Key == Digits[Index])
		{
			Char = TCHAR('0' + Index);
		}
	}
	if (Char == 0)
	{
		return;
	}
	if (LoginFocus == 0 && LoginAccountInput.Len() < 20)
	{
		LoginAccountInput.AppendChar(Char);
	}
	else if (LoginFocus == 1 && LoginPasswordInput.Len() < 32)
	{
		LoginPasswordInput.AppendChar(Char);
	}
}

void AAshenRelayPlayerController::ReadyInput()
{
	// D12-09/D12-10: the R key already readies the round from the controller input component; during a
	// fight it forwards to the pawn's seat ultimate instead so both bindings share the same key. The
	// PIE debug encounter keeps the lobby phase at Preparing/WaitingForPlayers while the boss is alive,
	// so a live boss also counts as an active fight.
	UWorld* World = GetWorld();
	const auto* GS = World ? World->GetGameState<AAshenRelayGameState>() : nullptr;
	bool bFightActive = GS && GS->ReadLobby().Phase == ERelayMatchPhase::InCombat;
	if (!bFightActive && World)
	{
		for (TActorIterator<AAshenRelayBoss> It(World); It; ++It)
		{
			if (IsValid(*It) && It->GetEnemyHealth() > 0.f)
			{
				bFightActive = true;
				break;
			}
		}
	}
	if (bFightActive)
	{
		if (AAshenRelayCharacter* RelayCharacter = Cast<AAshenRelayCharacter>(GetPawn()))
		{
			UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][ReadyInput] World=%s Controller=%s Pawn=%s Phase=%d Action=Ultimate"),
				*GetPathNameSafe(World), *GetNameSafe(this), *GetNameSafe(RelayCharacter), GS ? int32(GS->ReadLobby().Phase) : -1);
			RelayCharacter->RequestUltimate();
			return;
		}
	}
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerController][ReadyInput] World=%s Controller=%s Phase=%d Action=ReadyRound"),
		*GetPathNameSafe(World), *GetNameSafe(this), GS ? int32(GS->ReadLobby().Phase) : -1);
	SendRoundInput(1);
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
