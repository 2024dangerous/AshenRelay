// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayGameState.generated.h"

UENUM(BlueprintType)
enum class ERelayMatchPhase : uint8
{
	WaitingForPlayers,
	Preparing,
	Countdown,
	InCombat,
	Victory,
	Defeat
};

UENUM(BlueprintType)
enum class ERelayResult : uint8 { None, Victory, Defeat };

USTRUCT(BlueprintType)
struct FRelaySeat
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	bool bReady = false;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	bool bRematch = false;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	double AwayUntil = 0;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	float DamageDealt = 0;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	int32 BreakContributions = 0;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	int32 BreakTriggers = 0;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	int32 Deaths = 0;
};

USTRUCT(BlueprintType)
struct FRelayLobbyState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	ERelayMatchPhase Phase = ERelayMatchPhase::WaitingForPlayers;

	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	int32 Combatants = 0;

	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	int32 Capacity = 2;

	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	int32 MatchId = 1;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	double PhaseEndTime = 0;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	ERelayResult Result = ERelayResult::None;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	bool bSpecialVictory = false;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	bool bLoginRequired = true;
	UPROPERTY(BlueprintReadOnly, Category="AshenRelay|Flow")
	TArray<FRelaySeat> Seats;
};

/** D11-01: one authoritative damage event delivered to clients for the local HUD floating damage number. */
struct FRelayHitFeedback
{
	FVector Location = FVector::ZeroVector;
	float Amount = 0.f;
	EAshenRelayHitFeedbackKind Kind = EAshenRelayHitFeedbackKind::PlayerBasic;
	double ReceivedAt = 0.0;
};

/**
 *  Match state shared by the server and all clients.
 *
 *  The GameMode exists only on the server and owns rules. AGameStateBase is replicated to every client and owns
 *  data the clients may read (player list, match phase, timers). D01 only establishes the class boundary and logs
 *  player registration; D07 adds local per-world frame timing samples for the HUD and MCP perf reporting.
 */
UCLASS()
class AAshenRelayGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AAshenRelayGameState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category="AshenRelay|Flow")
	FRelayLobbyState GetLobbyState() const { return Lobby; }

	const FRelayLobbyState& ReadLobby() const { return Lobby; }

private:
	friend class AAshenRelayGameMode;

	UPROPERTY(Replicated)
	FRelayLobbyState Lobby;

public:

	/** Called on server and clients when a PlayerState registers with this GameState. */
	virtual void AddPlayerState(APlayerState* PlayerState) override;

	/** Called on server and clients when a PlayerState leaves this GameState. */
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	/** Samples local frame delta once per world tick; stats are local (not replicated) and diagnostics-only. */
	virtual void Tick(float DeltaSeconds) override;

	/** Rolling-window frame timing over the last up to 4096 samples of this world. */
	UFUNCTION(BlueprintPure, Category="AshenRelay|Perf")
	float GetFrameAvgMs() const;

	/** D11-01: reliable server-to-clients hit feedback for floating damage numbers. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastHitFeedback(FVector_NetQuantize Location, float Amount, EAshenRelayHitFeedbackKind Kind);

	/** D11-01: authority-side entry; queued and sent from Tick so every caller context (ability, enemy, debug probe) broadcasts consistently. */
	void QueueHitFeedback(const FVector& Location, float Amount, EAshenRelayHitFeedbackKind Kind);

	/** D11-01: client-side hit feedback entries still within the display lifetime (oldest first). */
	float GetHitFeedbackLifetime() const { return HitFeedbackLifetimeSeconds; }
	const TArray<FRelayHitFeedback>& GetHitFeedbacks() const { return HitFeedbacks; }
	int32 GetHitFeedbackTotal() const { return HitFeedbackTotal; }
	float GetHitFeedbackLastAmount() const { return LastHitFeedbackAmount; }
	EAshenRelayHitFeedbackKind GetHitFeedbackLastKind() const { return LastHitFeedbackKind; }
	double GetHitFeedbackLastReceivedAt() const { return LastHitFeedbackReceivedAt; }
	bool HasHitFeedback() const { return bHasHitFeedback; }

	/** D11-03: keeps a client-only procedural sound wave alive until its short clip has finished. */
	void RegisterClientSfxWave(class USoundBase* Wave);

	UFUNCTION(BlueprintPure, Category="AshenRelay|Perf")
	float GetFrameP95Ms() const;

	UFUNCTION(BlueprintPure, Category="AshenRelay|Perf")
	float GetFrameMaxMs() const;

	UFUNCTION(BlueprintPure, Category="AshenRelay|Perf")
	float GetFrameFps() const;

	UFUNCTION(BlueprintPure, Category="AshenRelay|Perf")
	int32 GetFrameSampleCount() const { return FrameSamples.Num(); }

	/** Number of windowed frames slower than 33.3 ms (below 30 FPS). */
	UFUNCTION(BlueprintPure, Category="AshenRelay|Perf")
	int32 GetFrameSlowCount() const;

	/** Clears the local rolling window, e.g. before a scripted battle measurement. */
	UFUNCTION(BlueprintCallable, Category="AshenRelay|Perf")
	void ResetFrameStats();

protected:
	virtual void BeginPlay() override;

private:
#if !UE_BUILD_SHIPPING
	void TickNetworkExercise();
	bool bNetworkExercise = false;
	double NextReport = 0;
	double NextKey = 0;
	double NextLoginTry = 0;
	double PhaseStarted = 0;
	int32 ObservedMatch = 0;
	ERelayMatchPhase ObservedPhase = ERelayMatchPhase::WaitingForPlayers;
#endif
	void EnsureFrameStatsCached() const;
	void LogFrameStats(const TCHAR* Stage) const;
	static constexpr int32 FrameWindow = 4096;
	// D11-01: queued on the server, cached locally on clients (never replicated as properties).
	static constexpr float HitFeedbackLifetimeSeconds = 1.1f;
	TArray<FRelayHitFeedback> PendingHitFeedbacks;
	TArray<FRelayHitFeedback> HitFeedbacks;
	int32 HitFeedbackTotal = 0;
	float LastHitFeedbackAmount = 0.f;
	EAshenRelayHitFeedbackKind LastHitFeedbackKind = EAshenRelayHitFeedbackKind::PlayerBasic;
	double LastHitFeedbackReceivedAt = -1.0;
	bool bHasHitFeedback = false;
	void PruneHitFeedbacks(double Now);
	// D11-03: generated procedural sound waves (client worlds only; never replicated).
	UPROPERTY()
	TArray<TObjectPtr<class USoundBase>> ClientSfxWaves;
	TArray<double> ClientSfxWaveTimes;
	TArray<float> FrameSamples;
	int32 FrameWrite = 0;
	int32 FrameTotalSamples = 0;
	int32 FrameNextLogAt = 600;
	mutable bool bStatsCacheValid = false;
	mutable double StatsCacheTime = 0.0;
	mutable float CachedAvgMs = 0.f;
	mutable float CachedP95Ms = 0.f;
	mutable float CachedMaxMs = 0.f;
	mutable int32 CachedOver33 = 0;
};
