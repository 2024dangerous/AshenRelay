#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AshenRelayHUD.generated.h"

/**
 *  Client-only snapshot of what the HUD last rendered.
 *
 *  D07: the local client draws its own copy of replicated state on a Canvas HUD (no UMG asset needed).
 *  The snapshot mirrors rendered values so the in-process PIE diagnostics can verify the client HUD
 *  agrees with each world's replicated players, Boss and GameState without reading pixels.
 */
USTRUCT(BlueprintType)
struct FAshenRelayHudSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 DrawCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 PlayerRows = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 LocalSlot = -1;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalHealth = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalMaxHealth = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalStamina = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalMaxStamina = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool LocalDead = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float TeammateHealth = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float TeammateMaxHealth = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float TeammateStamina = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float TeammateMaxStamina = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool TeammateDead = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool BossVisible = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float BossHealth = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float BossMaxHealth = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 BossPhase = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	FString BossAction;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float BossWarningSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool BossBroken = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float BossBrokenSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 BossBreakProgress = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 BossBreakCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 BossBreakInterrupted = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float FrameAvgMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float FrameP95Ms = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float FrameMaxMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float FrameFps = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 FrameSamples = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float PingMs = 0.f;
};

/**
 *  D07 local-client Canvas HUD. Spawned by AAshenRelayPlayerController only on a local PIE/network client
 *  (NM_Client) and registered as that controller's MyHUD. It only reads already-replicated data:
 *  player health/stamina/dead from the client's PlayerStates, Boss bar/phase/warning/break state,
 *  local frame timing from AAshenRelayGameState and ping from the local PlayerState. No rules live here.
 */
UCLASS(NotBlueprintable)
class AAshenRelayHUD : public AHUD
{
	GENERATED_BODY()

public:
	AAshenRelayHUD();

	virtual void DrawHUD() override;

	/** Last rendered values (updated once per DrawHUD), used by MCP PIE checks. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|HUD")
	FAshenRelayHudSnapshot GetHudSnapshot() const { return Snapshot; }

	UFUNCTION(BlueprintPure, Category = "AshenRelay|HUD")
	int32 GetHudDrawCount() const { return DrawCount; }

protected:
	virtual void BeginPlay() override;

private:
	void RefreshSnapshot();
	void DrawPanel(float X, float Y, float W, float H, const FLinearColor& Color) const;
	void DrawBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Color) const;
	void DrawLabel(float X, float Y, const FString& Text, const FLinearColor& Color, float Scale = 1.f) const;

	FAshenRelayHudSnapshot Snapshot;
	int32 DrawCount = 0;
};
