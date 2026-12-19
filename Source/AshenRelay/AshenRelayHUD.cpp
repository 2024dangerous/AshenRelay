#include "AshenRelayHUD.h"
#include "AshenRelay.h"
#include "AshenRelayBoss.h"
#include "AshenRelayGameState.h"
#include "AshenRelayPlayerController.h"
#include "AshenRelayPlayerState.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"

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
			Next.TeammateDead = State->IsDead();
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
		Next.BossBroken = Boss->IsBossBroken();
		Next.BossBrokenSeconds = Boss->GetBrokenSeconds();
		Next.BossBreakProgress = Boss->GetBossBreakProgress();
		Next.BossBreakCount = Boss->GetBossBreakCount();
		Next.BossBreakInterrupted = Boss->GetBossBreakInterruptedCount();
		break;
	}

	if (const AAshenRelayGameState* RelayState = World->GetGameState<AAshenRelayGameState>())
	{
		Next.FrameAvgMs = RelayState->GetFrameAvgMs();
		Next.FrameP95Ms = RelayState->GetFrameP95Ms();
		Next.FrameMaxMs = RelayState->GetFrameMaxMs();
		Next.FrameFps = RelayState->GetFrameFps();
		Next.FrameSamples = RelayState->GetFrameSampleCount();
	}

	Snapshot = Next;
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
	const FLinearColor White(1.f, 1.f, 1.f, 1.f);
	const FLinearColor Dim(0.75f, 0.75f, 0.75f, 1.f);
	const FLinearColor HealthColor(0.25f, 0.85f, 0.35f, 1.f);
	const FLinearColor StaminaColor(0.95f, 0.78f, 0.2f, 1.f);
	const FLinearColor BossColor(0.9f, 0.2f, 0.15f, 1.f);
	const FLinearColor BrokenColor(0.65f, 0.35f, 0.95f, 1.f);
	const FLinearColor WarnColor(1.f, 0.6f, 0.1f, 1.f);
	const float PanelAlpha = 0.62f;

	// Local player panel.
	const float LeftX = 24.f;
	const float PlayerPanelW = 330.f;
	DrawPanel(LeftX, 24.f, PlayerPanelW, 92.f, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
	DrawLabel(LeftX + 10.f, 30.f, FString::Printf(TEXT("Player %d%s"), Snapshot.LocalSlot,
		Snapshot.LocalDead ? TEXT("  [DEAD]") : TEXT("")), White);
	DrawBar(LeftX + 10.f, 56.f, 220.f, 12.f,
		Snapshot.LocalMaxHealth > 0.f ? Snapshot.LocalHealth / Snapshot.LocalMaxHealth : 0.f, HealthColor);
	DrawLabel(LeftX + 238.f, 51.f, FString::Printf(TEXT("HP %.0f/%.0f"), Snapshot.LocalHealth, Snapshot.LocalMaxHealth), White);
	DrawBar(LeftX + 10.f, 80.f, 220.f, 10.f,
		Snapshot.LocalMaxStamina > 0.f ? Snapshot.LocalStamina / Snapshot.LocalMaxStamina : 0.f, StaminaColor);
	DrawLabel(LeftX + 238.f, 75.f, FString::Printf(TEXT("ST %.0f/%.0f"), Snapshot.LocalStamina, Snapshot.LocalMaxStamina), Dim);

	// Teammate panel.
	DrawPanel(LeftX, 126.f, PlayerPanelW, 92.f, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
	DrawLabel(LeftX + 10.f, 132.f, FString::Printf(TEXT("Teammate%s"), Snapshot.TeammateDead ? TEXT("  [DEAD]") : TEXT("")), White);
	DrawBar(LeftX + 10.f, 158.f, 220.f, 12.f,
		Snapshot.TeammateMaxHealth > 0.f ? Snapshot.TeammateHealth / Snapshot.TeammateMaxHealth : 0.f, HealthColor);
	DrawLabel(LeftX + 238.f, 153.f, FString::Printf(TEXT("HP %.0f/%.0f"), Snapshot.TeammateHealth, Snapshot.TeammateMaxHealth), White);
	DrawBar(LeftX + 10.f, 182.f, 220.f, 10.f,
		Snapshot.TeammateMaxStamina > 0.f ? Snapshot.TeammateStamina / Snapshot.TeammateMaxStamina : 0.f, StaminaColor);
	DrawLabel(LeftX + 238.f, 177.f, FString::Printf(TEXT("ST %.0f/%.0f"), Snapshot.TeammateStamina, Snapshot.TeammateMaxStamina), Dim);

	// Boss and performance panels form a second column when the viewport is wide enough;
	// on narrow viewports (e.g. the floating PIE client window) they stack below the player panels.
	const float BossW = 460.f;
	const float BossH = 92.f;
	const bool bWideLayout = SizeX >= 840.f;
	const float RightX = FMath::Max(370.f, (SizeX - BossW) * 0.5f);
	const float BossX = bWideLayout ? RightX : LeftX;
	const float BossY = bWideLayout ? 24.f : 228.f;
	const float PerfX = bWideLayout ? RightX : LeftX;
	const float PerfY = BossY + BossH + 10.f;

	// Boss panel (only while a living Boss exists).
	if (Snapshot.BossVisible)
	{
		DrawPanel(BossX, BossY, BossW, BossH, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
		DrawLabel(BossX + 12.f, BossY + 6.f, FString::Printf(TEXT("Boss  HP %.0f/%.0f  Phase %d  %s"),
			Snapshot.BossHealth, Snapshot.BossMaxHealth, Snapshot.BossPhase, *Snapshot.BossAction), White);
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

	// Local performance panel.
	DrawPanel(PerfX, PerfY, 440.f, 72.f, FLinearColor(0.f, 0.f, 0.f, PanelAlpha));
	DrawLabel(PerfX + 10.f, PerfY + 8.f, FString::Printf(TEXT("FPS %.1f   Frame %.1f ms   P95 %.1f ms   Max %.1f ms"),
		Snapshot.FrameFps, Snapshot.FrameAvgMs, Snapshot.FrameP95Ms, Snapshot.FrameMaxMs), White);
	DrawLabel(PerfX + 10.f, PerfY + 34.f, FString::Printf(TEXT("Samples %d   Ping %.0f ms"),
		Snapshot.FrameSamples, Snapshot.PingMs), Dim);
}
