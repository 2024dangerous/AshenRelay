#include "AshenRelayHUD.h"
#include "AshenRelay.h"
#include "AshenRelayBoss.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayGameState.h"
#include "AshenRelayPlayerController.h"
#include "AshenRelayPlayerState.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"

AAshenRelayHUD::AAshenRelayHUD()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AAshenRelayHUD::BeginPlay()
{
	Super::BeginPlay();

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayHUD][BeginPlay] World=%s HUD=%s Owner=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(GetOwningPlayerController()));
}

void AAshenRelayHUD::RefreshSnapshot()
{
	FAshenRelayHudSnapshot Next;
	UWorld* World = GetWorld();
	if (!World)
	{
		Snapshot = Next;
		return;
	}

	const APlayerController* PC = GetOwningPlayerController();
	const AAshenRelayPlayerState* LocalState = PC ? PC->GetPlayerState<AAshenRelayPlayerState>() : nullptr;
	if (LocalState)
	{
		Next.LocalSlot = LocalState->GetPlayerSlot();
		Next.LocalHealth = LocalState->GetHealthValue();
		Next.LocalMaxHealth = LocalState->GetMaxHealthValue();
		Next.LocalStamina = LocalState->GetStaminaValue();
		Next.LocalMaxStamina = LocalState->GetMaxStaminaValue();
		Next.LocalDead = LocalState->IsDead();
		Next.PingMs = LocalState->GetPingInMilliseconds();
		Next.LocalSkillName = LocalState->GetSkillName();
		Next.LocalSkillCost = LocalState->GetSkillStaminaCost();
		Next.LocalSkillCooldown = LocalState->GetSkillCooldownRemaining();
		Next.bLocalSkillReady = LocalState->IsSkillReady();
		Next.LocalSkill2Name = LocalState->GetSecondSkillName();
		Next.LocalSkill2Cost = LocalState->GetSecondSkillStaminaCost();
		Next.LocalSkill2Cooldown = LocalState->GetSecondSkillCooldownRemaining();
		Next.bLocalSkill2Ready = LocalState->IsSecondSkillReady();
		Next.LocalEmberEnergy = LocalState->GetEmberEnergyValue();
		Next.LocalMaxEmberEnergy = LocalState->GetMaxEmberEnergyValue();
		Next.LocalUltimateName = LocalState->GetUltimateName();
		Next.LocalUltimateCost = LocalState->GetUltimateEnergyCost();
		Next.LocalUltimateCooldown = LocalState->GetUltimateCooldownRemaining();
		Next.bLocalUltimateReady = LocalState->IsUltimateReady();
		Next.LocalEmberWard = LocalState->IsEmberWardActive();
		Next.LocalEmberWardSeconds = LocalState->GetEmberWardSeconds();
	}

	bool bHasTeammate = false;
	for (TActorIterator<AAshenRelayPlayerState> It(World); It; ++It)
	{
		const AAshenRelayPlayerState* State = *It;
		if (!IsValid(State) || State->GetPlayerSlot() == INDEX_NONE)
		{
			continue;
		}
		++Next.PlayerRows;
		if (State == LocalState)
		{
			continue;
		}
		// On a two-player client there is exactly one other replicated PlayerState.
		if (!bHasTeammate)
		{
			bHasTeammate = true;
			Next.TeammateHealth = State->GetHealthValue();
			Next.TeammateMaxHealth = State->GetMaxHealthValue();
			Next.TeammateStamina = State->GetStaminaValue();
			Next.TeammateMaxStamina = State->GetMaxStaminaValue();
			Next.TeammateEmberEnergy = State->GetEmberEnergyValue();
			Next.TeammateMaxEmberEnergy = State->GetMaxEmberEnergyValue();
			Next.TeammateDead = State->IsDead();
			Next.TeammateEmberWard = State->IsEmberWardActive();
			Next.TeammateEmberWardSeconds = State->GetEmberWardSeconds();
		}
	}

	for (TActorIterator<AAshenRelayBoss> It(World); It; ++It)
	{
		const AAshenRelayBoss* Boss = *It;
		if (!IsValid(Boss) || Boss->GetEnemyHealth() <= 0.f)
		{
			continue;
		}
		Next.BossVisible = true;
		Next.BossHealth = Boss->GetEnemyHealth();
		Next.BossMaxHealth = Boss->GetEnemyMaxHealth();
		Next.BossPhase = Boss->GetEnemyPhase();
		Next.BossAction = Boss->GetEnemyAction();
		Next.BossWarningSeconds = Boss->GetWarningSeconds();
		Next.BossWarningRadius = Boss->GetWarningRadius();
		Next.BossWarningCone = Next.BossAction == TEXT("Cleave");
		const APawn* LocalPawn = PC ? PC->GetPawn() : nullptr;
		Next.LocalInBossWarning = LocalState && !Next.LocalDead && LocalPawn && Next.BossWarningRadius > 0.f
			&& Boss->IsLocationInWarning(LocalPawn->GetActorLocation());
		Next.BossBroken = Boss->IsBossBroken();
		Next.BossBrokenSeconds = Boss->GetBrokenSeconds();
		Next.BossBreakProgress = Boss->GetBossBreakProgress();
		Next.BossBreakCount = Boss->GetBossBreakCount();
		Next.BossBreakInterrupted = Boss->GetBossBreakInterruptedCount();
		Next.BossEmberMarked = Boss->IsEmberMarked();
		Next.BossEmberMarkSeconds = Boss->GetEmberMarkSeconds();
		break;
	}

	const AAshenRelayGameState* RelayState = World->GetGameState<AAshenRelayGameState>();
	if (RelayState)
	{
		Next.bLoginRequired = RelayState->ReadLobby().bLoginRequired;
		Next.FrameAvgMs = RelayState->GetFrameAvgMs();
		Next.FrameP95Ms = RelayState->GetFrameP95Ms();
		Next.FrameMaxMs = RelayState->GetFrameMaxMs();
		Next.FrameFps = RelayState->GetFrameFps();
		Next.FrameSamples = RelayState->GetFrameSampleCount();
		const double Now = World->GetTimeSeconds();
		int32 ActiveFeedbacks = 0;
		for (const FRelayHitFeedback& Entry : RelayState->GetHitFeedbacks())
		{
			if (Now - Entry.ReceivedAt <= RelayState->GetHitFeedbackLifetime())
			{
				++ActiveFeedbacks;
			}
		}
		Next.HitFeedbackCount = ActiveFeedbacks;
		Next.HitFeedbackTotal = RelayState->GetHitFeedbackTotal();
		Next.HitFeedbackLastAmount = RelayState->GetHitFeedbackLastAmount();
		Next.HitFeedbackLastKind = int32(RelayState->GetHitFeedbackLastKind());
		Next.HitFeedbackLastAge = RelayState->HasHitFeedback()
			? float(Now - RelayState->GetHitFeedbackLastReceivedAt()) : -1.f;
	}
	if (LocalState)
	{
		Next.bLocalLoggedIn = LocalState->IsLoggedIn();
		Next.LocalAccount = LocalState->GetAccountName();
	}
	if (const AAshenRelayPlayerController* RelayPC = Cast<AAshenRelayPlayerController>(PC))
	{
		Next.bLoginUiActive = RelayPC->IsLoginUiActive();
		Next.bLoginPending = RelayPC->IsLoginPending();
		Next.LoginStatus = RelayPC->GetLoginStatusText();
		Next.LoginCode = int32(RelayPC->GetLastLoginCode());
	}

	Snapshot = Next;
}

void AAshenRelayHUD::DrawLoginPanel(float SizeX, float SizeY, const AAshenRelayPlayerController* PC) const
{
	const FAshenRelayLoginRects R = AshenRelayLoginLayout::Compute(SizeX, SizeY);
	const FLinearColor White(1.f, 1.f, 1.f, 1.f);
	const FLinearColor Dim(0.72f, 0.74f, 0.78f, 1.f);
	const FLinearColor Accent(0.95f, 0.78f, 0.2f, 1.f);
	const FLinearColor Field(0.06f, 0.07f, 0.1f, 0.96f);
	const FLinearColor Button(0.16f, 0.3f, 0.5f, 1.f);
	const FLinearColor ButtonIdle(0.18f, 0.19f, 0.22f, 1.f);
	const float X = R.Panel.Min.X;
	const float Y = R.Panel.Min.Y;
	const float W = R.Panel.Max.X - R.Panel.Min.X;

	DrawPanel(0.f, 0.f, SizeX, SizeY, FLinearColor(0.f, 0.f, 0.f, 0.58f));
	DrawPanel(X, Y, W, 236.f, FLinearColor(0.03f, 0.04f, 0.06f, 0.97f));
	DrawPanel(X, Y, W, 3.f, Accent);

	auto Outline = [this](const FBox2D& Box, const FLinearColor& Color, float T)
	{
		const float Wd = Box.Max.X - Box.Min.X;
		const float Ht = Box.Max.Y - Box.Min.Y;
		DrawPanel(Box.Min.X - T, Box.Min.Y - T, Wd + T * 2.f, T, Color);
		DrawPanel(Box.Min.X - T, Box.Max.Y, Wd + T * 2.f, T, Color);
		DrawPanel(Box.Min.X - T, Box.Min.Y, T, Ht, Color);
		DrawPanel(Box.Max.X, Box.Min.Y, T, Ht, Color);
	};

	DrawLabel(X + 24.f, Y + 14.f, TEXT("ASHEN RELAY"), White, 1.35f);
	DrawLabel(X + 24.f, Y + 42.f, TEXT("Sign in to enter the Proving Ground"), Dim);

	const int32 Focus = PC ? PC->GetLoginFocus() : -1;
	const FString Account = PC ? PC->GetLoginAccountInput() : FString();
	const int32 PasswordLength = PC ? PC->GetLoginPasswordLength() : 0;

	DrawLabel(X + 24.f, Y + 72.f, TEXT("ACCOUNT"), Focus == 0 ? Accent : White);
	DrawLabel(X + 24.f, Y + 120.f, TEXT("PASSWORD"), Focus == 1 ? Accent : White);
	DrawPanel(R.Account.Min.X, R.Account.Min.Y, R.Account.Max.X - R.Account.Min.X, 30.f, Field);
	DrawPanel(R.Password.Min.X, R.Password.Min.Y, R.Password.Max.X - R.Password.Min.X, 30.f, Field);
	Outline(R.Account, Focus == 0 ? Accent : FLinearColor(0.35f, 0.37f, 0.42f, 1.f), 1.5f);
	Outline(R.Password, Focus == 1 ? Accent : FLinearColor(0.35f, 0.37f, 0.42f, 1.f), 1.5f);
	FString AccountText = Account.IsEmpty() && Focus != 0 ? FString(TEXT("3-20 letters or digits")) : Account;
	if (Focus == 0)
	{
		AccountText += TEXT("_");
	}
	DrawLabel(R.Account.Min.X + 10.f, R.Account.Min.Y + 7.f, AccountText,
		Account.IsEmpty() && Focus != 0 ? FLinearColor(0.45f, 0.47f, 0.52f, 1.f) : White);
	FString PasswordText;
	for (int32 Index = 0; Index < PasswordLength; ++Index)
	{
		PasswordText += TEXT("*");
	}
	if (Focus == 1)
	{
		PasswordText += TEXT("_");
	}
	DrawLabel(R.Password.Min.X + 10.f, R.Password.Min.Y + 7.f,
		PasswordLength == 0 && Focus != 1 ? FString(TEXT("4-32 letters or digits")) : PasswordText,
		PasswordLength == 0 && Focus != 1 ? FLinearColor(0.45f, 0.47f, 0.52f, 1.f) : White);

	DrawPanel(R.LoginButton.Min.X, R.LoginButton.Min.Y, R.LoginButton.Max.X - R.LoginButton.Min.X, 38.f,
		Focus == 2 ? Accent : Button);
	DrawLabel(R.LoginButton.Min.X + 30.f, R.LoginButton.Min.Y + 10.f, TEXT("LOGIN"), Focus == 2 ? FLinearColor(0.05f, 0.05f, 0.06f, 1.f) : White);
	DrawPanel(R.RegisterButton.Min.X, R.RegisterButton.Min.Y, R.RegisterButton.Max.X - R.RegisterButton.Min.X, 38.f,
		Focus == 3 ? Accent : ButtonIdle);
	DrawLabel(R.RegisterButton.Min.X + 16.f, R.RegisterButton.Min.Y + 10.f, TEXT("REGISTER"), Focus == 3 ? FLinearColor(0.05f, 0.05f, 0.06f, 1.f) : White);

	FString Status = PC && !PC->GetLoginStatusText().IsEmpty() ? PC->GetLoginStatusText() : FString(TEXT("Enter: login   Tab: next field   Mouse: click fields/buttons"));
	FLinearColor StatusColor = Dim;
	if (PC)
	{
		const ERelayLoginCode Code = PC->GetLastLoginCode();
		if (Code != ERelayLoginCode::None && Code != ERelayLoginCode::Success && Code != ERelayLoginCode::Registered)
		{
			StatusColor = FLinearColor(1.f, 0.42f, 0.36f, 1.f);
		}
		else if (Code == ERelayLoginCode::Success || Code == ERelayLoginCode::Registered)
		{
			StatusColor = FLinearColor(0.45f, 0.9f, 0.5f, 1.f);
		}
	}
	FString StatusLine = Status;
	if (PC && PC->IsLoginPending())
	{
		StatusLine = TEXT("Signing in...");
	}
	DrawLabel(X + 24.f, Y + 208.f, StatusLine, StatusColor);
}

void AAshenRelayHUD::DrawPanel(float X, float Y, float W, float H, const FLinearColor& Color) const
{
	if (!Canvas)
	{
		return;
	}
	FCanvasTileItem Tile(FVector2D(X, Y), FVector2D(W, H), Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

void AAshenRelayHUD::DrawBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Color) const
{
	DrawPanel(X, Y, W, H, FLinearColor(0.1f, 0.1f, 0.1f, 0.85f));
	const float Fill = W * FMath::Clamp(Fraction, 0.f, 1.f);
	if (Fill > 0.f)
	{
		DrawPanel(X, Y, Fill, H, Color);
	}
}

void AAshenRelayHUD::DrawLabel(float X, float Y, const FString& Text, const FLinearColor& Color, float Scale) const
{
	if (!Canvas || !GEngine)
	{
		return;
	}
	FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Text), GEngine->GetMediumFont(), Color);
	Item.Scale = FVector2D(Scale, Scale);
	Canvas->DrawItem(Item);
}

void AAshenRelayHUD::DrawHitFeedbacks() const
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = GetOwningPlayerController();
	const AAshenRelayGameState* RelayState = World ? World->GetGameState<AAshenRelayGameState>() : nullptr;
	if (!Canvas || !PC || !RelayState)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const float Lifetime = RelayState->GetHitFeedbackLifetime();
	for (const FRelayHitFeedback& Entry : RelayState->GetHitFeedbacks())
	{
		const float Age = float(Now - Entry.ReceivedAt);
		if (Age < 0.f || Age > Lifetime)
		{
			continue;
		}
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Entry.Location, Screen, false)
			|| Screen.X < 0.f || Screen.Y < 0.f || Screen.X > Canvas->SizeX || Screen.Y > Canvas->SizeY)
		{
			continue;
		}
		FLinearColor Color;
		float Scale = 1.f;
		switch (Entry.Kind)
		{
		case EAshenRelayHitFeedbackKind::PlayerSkill:
			Color = FLinearColor(1.f, 0.55f, 0.15f, 1.f);
			Scale = 1.15f;
			break;
		case EAshenRelayHitFeedbackKind::EnemyMelee:
			Color = FLinearColor(1.f, 0.35f, 0.25f, 1.f);
			break;
		case EAshenRelayHitFeedbackKind::BossAttack:
			Color = FLinearColor(1.f, 0.2f, 0.1f, 1.f);
			Scale = 1.15f;
			break;
		case EAshenRelayHitFeedbackKind::Debug:
			Color = FLinearColor(0.7f, 0.7f, 0.7f, 1.f);
			break;
		case EAshenRelayHitFeedbackKind::PlayerUltimate:
			Color = FLinearColor(1.f, 0.82f, 0.25f, 1.f);
			Scale = 1.35f;
			break;
		default:
			Color = FLinearColor(1.f, 0.92f, 0.55f, 1.f);
			break;
		}
		Color.A = FMath::Clamp((Lifetime - Age) / 0.35f, 0.f, 1.f);
		const float Rise = 28.f + 42.f * (Age / Lifetime);
		const float Rounded = float(FMath::RoundToInt(Entry.Amount));
		const FString Text = FMath::Abs(Entry.Amount - Rounded) < 0.05f
			? FString::Printf(TEXT("%.0f"), Rounded)
			: FString::Printf(TEXT("%.1f"), Entry.Amount);
		DrawLabel(float(Screen.X) - 4.f * Text.Len() * Scale, float(Screen.Y) - Rise, Text, Color, Scale);
	}
}

void AAshenRelayHUD::DrawWarningBanner(float SizeX) const
{
	if (!Canvas || !Snapshot.LocalInBossWarning || Snapshot.BossWarningSeconds <= 0.f)
	{
		return;
	}
	const FString Text = Snapshot.BossAction == TEXT("Grip")
		? FString::Printf(TEXT("GRIP WARNING  %.2fs   TEAMMATE HIT THE BOSS TO FREE"), Snapshot.BossWarningSeconds)
		: FString::Printf(TEXT("%s WARNING  %.2fs   MOVE OUT OR DODGE"),
			*Snapshot.BossAction.ToUpper(), Snapshot.BossWarningSeconds);
	const float W = FMath::Min(SizeX - 40.f, 460.f);
	const float X = (SizeX - W) * 0.5f;
	DrawPanel(X, 2.f, W, 22.f, FLinearColor(0.35f, 0.03f, 0.02f, 0.82f));
	DrawLabel(X + 12.f, 5.f, Text, FLinearColor(1.f, 0.72f, 0.2f, 1.f));
}

void AAshenRelayHUD::DrawHUD()
{
	if (!Canvas)
	{
		return;
	}

	RefreshSnapshot();
	++DrawCount;
	Snapshot.DrawCount = DrawCount;

	const float SizeX = float(Canvas->SizeX);
	const float SizeY = float(Canvas->SizeY);
	if (Snapshot.bLoginUiActive)
	{
		DrawLoginPanel(SizeX, SizeY, Cast<AAshenRelayPlayerController>(GetOwningPlayerController()));
		return;
	}
	const FLinearColor White(1.f, 1.f, 1.f, 1.f);
	const FLinearColor Dim(0.75f, 0.75f, 0.75f, 1.f);
	const FLinearColor HealthColor(0.25f, 0.85f, 0.35f, 1.f);
	const FLinearColor StaminaColor(0.95f, 0.78f, 0.2f, 1.f);
	const FLinearColor EnergyColor(0.72f, 0.38f, 1.f, 1.f);
	const FLinearColor BossColor(0.9f, 0.2f, 0.15f, 1.f);
	const FLinearColor BrokenColor(0.65f, 0.35f, 0.95f, 1.f);
	const FLinearColor WarnColor(1.f, 0.6f, 0.1f, 1.f);
	const float PanelAlpha = 0.62f;

	// Local player panel.
	const float LeftX = 24.f;
	const float PlayerPanelW = 330.f;
	const auto* MatchState = GetWorld()->GetGameState<AAshenRelayGameState>();
	const bool Settled = MatchState && MatchState->ReadLobby().Result != ERelayResult::None;
	if (!Settled && Snapshot.LocalSlot == INDEX_NONE)
	{
		DrawPanel(LeftX, 24.f, PlayerPanelW, 44.f, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
		DrawLabel(LeftX + 10.f, 34.f, Snapshot.LocalAccount.IsEmpty()
			? FString(TEXT("Spectating"))
			: FString::Printf(TEXT("Spectating  <%s>"), *Snapshot.LocalAccount), White);
	}
	else if (!Settled)
	{
		DrawPanel(LeftX, 24.f, PlayerPanelW, 132.f, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
		FString PlayerTitle = FString::Printf(TEXT("Player %d%s"), Snapshot.LocalSlot,
			Snapshot.LocalDead ? TEXT("  [DEAD]") : TEXT(""));
		if (!Snapshot.LocalAccount.IsEmpty())
		{
			PlayerTitle += FString::Printf(TEXT("  <%s>"), *Snapshot.LocalAccount);
		}
		if (Snapshot.LocalEmberWard)
		{
			PlayerTitle += FString::Printf(TEXT("  Ward %.1fs"), Snapshot.LocalEmberWardSeconds);
		}
		DrawLabel(LeftX + 10.f, 29.f, PlayerTitle, White);
		DrawBar(LeftX + 10.f, 48.f, 220.f, 12.f,
			Snapshot.LocalMaxHealth > 0.f ? Snapshot.LocalHealth / Snapshot.LocalMaxHealth : 0.f, HealthColor);
		DrawLabel(LeftX + 238.f, 43.f, FString::Printf(TEXT("HP %.0f/%.0f"), Snapshot.LocalHealth, Snapshot.LocalMaxHealth), White);
		DrawBar(LeftX + 10.f, 68.f, 220.f, 10.f,
			Snapshot.LocalMaxStamina > 0.f ? Snapshot.LocalStamina / Snapshot.LocalMaxStamina : 0.f, StaminaColor);
		DrawLabel(LeftX + 238.f, 63.f, FString::Printf(TEXT("ST %.0f/%.0f"), Snapshot.LocalStamina, Snapshot.LocalMaxStamina), Dim);
		DrawBar(LeftX + 10.f, 88.f, 220.f, 8.f,
			Snapshot.LocalMaxEmberEnergy > 0.f ? Snapshot.LocalEmberEnergy / Snapshot.LocalMaxEmberEnergy : 0.f, EnergyColor);
		DrawLabel(LeftX + 238.f, 83.f, FString::Printf(TEXT("EN %.0f/%.0f"), Snapshot.LocalEmberEnergy, Snapshot.LocalMaxEmberEnergy), Dim);
		if (!Snapshot.LocalSkillName.IsEmpty())
		{
			const bool bCooling = Snapshot.LocalSkillCooldown > 0.f;
			const FString SkillText = bCooling
				? FString::Printf(TEXT("[E] %s   Cooldown %.1fs"), *Snapshot.LocalSkillName, Snapshot.LocalSkillCooldown)
				: Snapshot.bLocalSkillReady
					? FString::Printf(TEXT("[E] %s   Ready"), *Snapshot.LocalSkillName)
					: FString::Printf(TEXT("[E] %s   Need %.0f stamina"), *Snapshot.LocalSkillName, Snapshot.LocalSkillCost);
			DrawLabel(LeftX + 10.f, 101.f, SkillText, bCooling ? Dim : (Snapshot.bLocalSkillReady ? White : WarnColor));
		}
		if (!Snapshot.LocalSkill2Name.IsEmpty())
		{
			const bool bCooling = Snapshot.LocalSkill2Cooldown > 0.f;
			const FString SkillText = bCooling
				? FString::Printf(TEXT("[Q] %s   Cooldown %.1fs"), *Snapshot.LocalSkill2Name, Snapshot.LocalSkill2Cooldown)
				: Snapshot.bLocalSkill2Ready
					? FString::Printf(TEXT("[Q] %s   Ready"), *Snapshot.LocalSkill2Name)
					: FString::Printf(TEXT("[Q] %s   Need %.0f stamina"), *Snapshot.LocalSkill2Name, Snapshot.LocalSkill2Cost);
			DrawLabel(LeftX + 10.f, 118.f, SkillText, bCooling ? Dim : (Snapshot.bLocalSkill2Ready ? White : WarnColor));
		}
		if (!Snapshot.LocalUltimateName.IsEmpty())
		{
			const bool bCooling = Snapshot.LocalUltimateCooldown > 0.f;
			const FString UltimateText = bCooling
				? FString::Printf(TEXT("[R] %s   Cooldown %.1fs"), *Snapshot.LocalUltimateName, Snapshot.LocalUltimateCooldown)
				: Snapshot.bLocalUltimateReady
					? FString::Printf(TEXT("[R] %s   Ready"), *Snapshot.LocalUltimateName)
					: FString::Printf(TEXT("[R] %s   Need %.0f energy"), *Snapshot.LocalUltimateName, Snapshot.LocalUltimateCost);
			DrawLabel(LeftX + 10.f, 135.f, UltimateText, bCooling ? Dim : (Snapshot.bLocalUltimateReady ? White : WarnColor));
		}

		// Teammate panel.
		DrawPanel(LeftX, 164.f, PlayerPanelW, 88.f, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
		FString TeammateTitle = FString::Printf(TEXT("Teammate%s"), Snapshot.TeammateDead ? TEXT("  [DEAD]") : TEXT(""));
		if (Snapshot.TeammateEmberWard)
		{
			TeammateTitle += FString::Printf(TEXT("  Ward %.1fs"), Snapshot.TeammateEmberWardSeconds);
		}
		DrawLabel(LeftX + 10.f, 170.f, TeammateTitle, White);
		DrawBar(LeftX + 10.f, 192.f, 220.f, 12.f,
			Snapshot.TeammateMaxHealth > 0.f ? Snapshot.TeammateHealth / Snapshot.TeammateMaxHealth : 0.f, HealthColor);
		DrawLabel(LeftX + 238.f, 187.f, FString::Printf(TEXT("HP %.0f/%.0f"), Snapshot.TeammateHealth, Snapshot.TeammateMaxHealth), White);
		DrawBar(LeftX + 10.f, 212.f, 220.f, 10.f,
			Snapshot.TeammateMaxStamina > 0.f ? Snapshot.TeammateStamina / Snapshot.TeammateMaxStamina : 0.f, StaminaColor);
		DrawLabel(LeftX + 238.f, 207.f, FString::Printf(TEXT("ST %.0f/%.0f"), Snapshot.TeammateStamina, Snapshot.TeammateMaxStamina), Dim);
		DrawBar(LeftX + 10.f, 232.f, 220.f, 8.f,
			Snapshot.TeammateMaxEmberEnergy > 0.f ? Snapshot.TeammateEmberEnergy / Snapshot.TeammateMaxEmberEnergy : 0.f, EnergyColor);
		DrawLabel(LeftX + 238.f, 227.f, FString::Printf(TEXT("EN %.0f/%.0f"), Snapshot.TeammateEmberEnergy, Snapshot.TeammateMaxEmberEnergy), Dim);
	}

	// Boss and performance panels form a second column when the viewport is wide enough;
	// on narrow viewports (e.g. the floating PIE client window) they stack below the player panels.
	const float BossW = 460.f;
	const float BossH = 92.f;
	const bool bWideLayout = SizeX >= 840.f;
	const float RightX = FMath::Max(370.f, (SizeX - BossW) * 0.5f);
	const float BossX = bWideLayout ? RightX : LeftX;
	const float BossY = bWideLayout ? 24.f : 262.f;
	const float PerfX = bWideLayout ? RightX : LeftX;
	const float PerfY = BossY + BossH + 10.f;

	// Boss panel (only while a living Boss exists).
	if (!Settled && Snapshot.BossVisible)
	{
		DrawPanel(BossX, BossY, BossW, BossH, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
		FString BossTitle = FString::Printf(TEXT("Boss  HP %.0f/%.0f  Phase %d  %s"),
			Snapshot.BossHealth, Snapshot.BossMaxHealth, Snapshot.BossPhase, *Snapshot.BossAction);
		if (Snapshot.BossEmberMarked)
		{
			BossTitle += FString::Printf(TEXT("   Ember Mark %.1fs"), Snapshot.BossEmberMarkSeconds);
		}
		DrawLabel(BossX + 12.f, BossY + 6.f, BossTitle, White);
		DrawBar(BossX + 12.f, BossY + 30.f, BossW - 24.f, 16.f,
			Snapshot.BossMaxHealth > 0.f ? Snapshot.BossHealth / Snapshot.BossMaxHealth : 0.f,
			Snapshot.BossBroken ? BrokenColor : BossColor);
		if (Snapshot.BossBroken)
		{
			DrawLabel(BossX + 12.f, BossY + 54.f, FString::Printf(TEXT("BROKEN %.1fs   Break x%d   Interrupted %d"),
				Snapshot.BossBrokenSeconds, Snapshot.BossBreakCount, Snapshot.BossBreakInterrupted), BrokenColor);
		}
		else
		{
			DrawLabel(BossX + 12.f, BossY + 54.f, FString::Printf(TEXT("Warning %.2fs   Break %d/2   Breaks %d   Interrupted %d"),
				Snapshot.BossWarningSeconds, Snapshot.BossBreakProgress, Snapshot.BossBreakCount,
				Snapshot.BossBreakInterrupted), Snapshot.BossWarningSeconds > 0.f ? WarnColor : Dim);
		}
	}

	const auto* GS = GetWorld()->GetGameState<AAshenRelayGameState>();
	if (GS && (Settled || !Snapshot.BossVisible))
	{
		const auto& L = GS->ReadLobby();
		const bool Playing = L.Seats.IsValidIndex(Snapshot.LocalSlot);
		const bool Finished = L.Result != ERelayResult::None;
		const int32 Width = FMath::Min(460, FMath::Max(120, int32(SizeX - 48)));
		int32 Confirmed = 0;
		for (const auto& S : L.Seats)
			if (Finished ? S.bRematch : S.bReady) ++Confirmed;
		const auto* Away = L.Seats.FindByPredicate([](const auto& S){ return S.AwayUntil > 0; });
		FString Title, Hint;
		switch (L.Phase)
		{
		case ERelayMatchPhase::WaitingForPlayers:
			Title = FString::Printf(TEXT("Waiting for players  %d/%d"), L.Combatants, L.Capacity);
			break;
		case ERelayMatchPhase::Preparing:
			Title = FString::Printf(TEXT("Ready  %d/%d"), Confirmed, L.Capacity);
			if (Playing) Hint = L.Seats[Snapshot.LocalSlot].bReady ? TEXT("Ready   [C] Cancel") : TEXT("[R] Ready");
			break;
		case ERelayMatchPhase::Countdown:
			Title = FString::Printf(TEXT("Battle in %.1f s"), FMath::Max(0., L.PhaseEndTime - GS->GetServerWorldTimeSeconds()));
			if (Playing) Hint = TEXT("[C] Cancel");
			break;
		case ERelayMatchPhase::InCombat: Title = TEXT("In combat"); break;
		default:
			Title = L.bSpecialVictory ? TEXT("余烬同归  /  Last Ember") : L.Result == ERelayResult::Victory ? TEXT("Victory") : TEXT("Defeat");
			Hint = FString::Printf(TEXT("%s  %d/%d"), !Playing ? TEXT("Rematch") : L.Seats[Snapshot.LocalSlot].bRematch ? TEXT("Rematch confirmed") : TEXT("[Y] Rematch"), Confirmed, L.Capacity);
			break;
		}
		if (Away) Hint += FString::Printf(TEXT("   Reconnect %.0fs"), FMath::Max(0., Away->AwayUntil - GS->GetServerWorldTimeSeconds()));
		const float Height = Finished ? 88.f + 23.f * L.Seats.Num() : 66.f;
		const float X = Finished ? (SizeX - Width) / 2.f : BossX;
		const float Y = Finished ? FMath::Max(0.f, (Canvas->SizeY - Height) / 2.f) : BossY;
		DrawPanel(X, Y, Width, Height, FLinearColor(0.02f, 0.025f, 0.04f, 0.96f));
		DrawLabel(X+12, Y+8, FString::Printf(TEXT("#%d   %s"), L.MatchId, *Title), L.bSpecialVictory ? BrokenColor : White);
		DrawLabel(X+12, Y+34, Hint, Dim);
		if (Finished)
		{
			for (int32 I = 0; I < L.Seats.Num(); ++I)
			{
				const auto& S = L.Seats[I];
				DrawLabel(X+12, Y+66+I*23, FString::Printf(TEXT("P%d   DMG %.0f   Assist %d   Break %d   Death %d"),
					I, S.DamageDealt, S.BreakContributions, S.BreakTriggers, S.Deaths), White);
			}
			return;
		}
	}
	if (GS && Snapshot.BossVisible)
	{
		const auto& L = GS->ReadLobby();
		for (const auto& S : L.Seats)
			if (S.AwayUntil > 0) DrawLabel(LeftX, 4, FString::Printf(TEXT("Reconnect %.1fs"), FMath::Max(0., S.AwayUntil - GS->GetServerWorldTimeSeconds())), WarnColor);
	}

	// D11-03: local danger banner for the Boss telegraph, then D11-01 floating damage numbers.
	if (!Settled)
	{
		DrawWarningBanner(SizeX);
	}
	DrawHitFeedbacks();

	// Local performance panel.
	DrawPanel(PerfX, PerfY, 440.f, 72.f, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
	DrawLabel(PerfX + 10.f, PerfY + 8.f, FString::Printf(TEXT("FPS %.1f   Frame %.1f ms   P95 %.1f ms   Max %.1f ms"),
		Snapshot.FrameFps, Snapshot.FrameAvgMs, Snapshot.FrameP95Ms, Snapshot.FrameMaxMs), White);
	DrawLabel(PerfX + 10.f, PerfY + 34.f, FString::Printf(TEXT("Samples %d   Ping %.0f ms"),
		Snapshot.FrameSamples, Snapshot.PingMs), Dim);
}
