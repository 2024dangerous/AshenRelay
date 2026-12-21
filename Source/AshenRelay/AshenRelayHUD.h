#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AshenRelayHUD.generated.h"

class AAshenRelayPlayerController;

/** D10-01 login panel geometry shared by the HUD renderer and the PlayerController mouse hit-testing. */
struct FAshenRelayLoginRects
{
	FBox2D Panel;
	FBox2D Account;
	FBox2D Password;
	FBox2D LoginButton;
	FBox2D RegisterButton;
};

namespace AshenRelayLoginLayout
{
	inline FAshenRelayLoginRects Compute(float ScreenW, float ScreenH)
	{
		const float W = FMath::Clamp(ScreenW - 40.f, 320.f, 500.f);
		const float H = 236.f;
		const float X = FMath::Max(0.f, (ScreenW - W) * 0.5f);
		const float Y = FMath::Max(0.f, (ScreenH - H) * 0.5f);
		FAshenRelayLoginRects R;
		R.Panel = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
		R.Account = FBox2D(FVector2D(X + 118.f, Y + 64.f), FVector2D(X + W - 24.f, Y + 94.f));
		R.Password = FBox2D(FVector2D(X + 118.f, Y + 112.f), FVector2D(X + W - 24.f, Y + 142.f));
		R.LoginButton = FBox2D(FVector2D(X + 24.f, Y + 164.f), FVector2D(X + 150.f, Y + 202.f));
		R.RegisterButton = FBox2D(FVector2D(X + 162.f, Y + 164.f), FVector2D(X + 300.f, Y + 202.f));
		return R;
	}
}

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

	/** D12-01 local seat active skill panel values. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	FString LocalSkillName;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalSkillCost = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalSkillCooldown = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool bLocalSkillReady = false;

	/** D12-03 local seat second (Q) skill panel values. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	FString LocalSkill2Name;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalSkill2Cost = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalSkill2Cooldown = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool bLocalSkill2Ready = false;

	/** D12-09 local seat Ember Energy and R ultimate panel values. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalEmberEnergy = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalMaxEmberEnergy = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	FString LocalUltimateName;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalUltimateCost = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalUltimateCooldown = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool bLocalUltimateReady = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float TeammateEmberEnergy = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float TeammateMaxEmberEnergy = 0.f;

	/** D12-07 Ember Ward (Ember Mend damage-reduction shield) for the local seat and the teammate. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool LocalEmberWard = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float LocalEmberWardSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool TeammateEmberWard = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float TeammateEmberWardSeconds = 0.f;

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

	/** D11-03: warning geometry and whether the local player pawn currently stands inside the danger area. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float BossWarningRadius = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool BossWarningCone = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool LocalInBossWarning = false;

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

	/** D12-02: Ember Nova's mark on the living Boss (Cinder Lance resonates with it for +50% damage). */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool BossEmberMarked = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float BossEmberMarkSeconds = 0.f;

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

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool bLoginRequired = true;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool bLocalLoggedIn = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	FString LocalAccount;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool bLoginUiActive = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	bool bLoginPending = false;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	FString LoginStatus;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 LoginCode = 0;

	/** D11-01: floating hit-feedback numbers received from the authoritative GameState multicast. */
	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 HitFeedbackCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 HitFeedbackTotal = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float HitFeedbackLastAmount = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	int32 HitFeedbackLastKind = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AshenRelay|HUD")
	float HitFeedbackLastAge = -1.f;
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
	void DrawLoginPanel(float SizeX, float SizeY, const AAshenRelayPlayerController* PC) const;
	void DrawHitFeedbacks() const;
	void DrawWarningBanner(float SizeX) const;

	FAshenRelayHudSnapshot Snapshot;
	int32 DrawCount = 0;
};
