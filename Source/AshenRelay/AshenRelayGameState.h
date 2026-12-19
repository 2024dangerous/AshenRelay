// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "AshenRelayGameState.generated.h"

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

	/** Called on server and clients when a PlayerState registers with this GameState. */
	virtual void AddPlayerState(APlayerState* PlayerState) override;

	/** Called on server and clients when a PlayerState leaves this GameState. */
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	/** Samples local frame delta once per world tick; stats are local (not replicated) and diagnostics-only. */
	virtual void Tick(float DeltaSeconds) override;

	/** Rolling-window frame timing over the last up to 4096 samples of this world. */
	UFUNCTION(BlueprintPure, Category="AshenRelay|Perf")
	float GetFrameAvgMs() const;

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
	void EnsureFrameStatsCached() const;
	void LogFrameStats(const TCHAR* Stage) const;
	static constexpr int32 FrameWindow = 4096;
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
