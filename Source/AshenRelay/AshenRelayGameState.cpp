// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameState.h"
#include "AshenRelay.h"
#include "AshenRelayPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "Sound/SoundBase.h"

#include "Net/UnrealNetwork.h"

void AAshenRelayGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshenRelayGameState, Lobby);
}

AAshenRelayGameState::AAshenRelayGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AAshenRelayGameState::BeginPlay()
{
	Super::BeginPlay();
#if !UE_BUILD_SHIPPING
	bNetworkExercise = FParse::Param(FCommandLine::Get(), TEXT("AshenD10Probe"))
		&& (GetNetMode() == NM_DedicatedServer || GetNetMode() == NM_ListenServer || GetNetMode() == NM_Client);
#endif

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][BeginPlay] World=%s GameState=%s LocalRole=%s Players=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *UEnum::GetValueAsString(GetLocalRole()), PlayerArray.Num());
}

void AAshenRelayGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
	if (bNetworkExercise) TickNetworkExercise();
#endif

	if (GetNetMode() == NM_Client && HitFeedbacks.Num() > 0)
	{
		PruneHitFeedbacks(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
	}
	if (ClientSfxWaves.Num() > 0)
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		while (ClientSfxWaves.Num() > 0 && (Now - ClientSfxWaveTimes[0] > 2.5 || ClientSfxWaves.Num() > 24))
		{
			ClientSfxWaves.RemoveAt(0);
			ClientSfxWaveTimes.RemoveAt(0);
		}
	}
	if (GetNetMode() != NM_Client && PendingHitFeedbacks.Num() > 0)
	{
		// D11-01: flush queued damage events from the server tick so NetMulticast always runs in a normal world-tick context.
		TArray<FRelayHitFeedback> Batch = MoveTemp(PendingHitFeedbacks);
		PendingHitFeedbacks.Reset();
		for (const FRelayHitFeedback& Entry : Batch)
		{
			MulticastHitFeedback(Entry.Location, Entry.Amount, Entry.Kind);
		}
	}

	if (FMath::IsFinite(DeltaSeconds) && DeltaSeconds > 0.f)
	{
		const float FrameMs = DeltaSeconds * 1000.f;
		if (FrameMs <= 1000.f)
		{
			if (FrameSamples.Num() < FrameWindow)
			{
				FrameSamples.Add(FrameMs);
			}
			else
			{
				FrameSamples[FrameWrite] = FrameMs;
			}
			FrameWrite = (FrameWrite + 1) % FrameWindow;
			++FrameTotalSamples;
			bStatsCacheValid = false;
			if (FrameTotalSamples >= FrameNextLogAt)
			{
				LogFrameStats(TEXT("Periodic"));
				FrameNextLogAt += 600;
			}
		}
	}
}

void AAshenRelayGameState::RegisterClientSfxWave(USoundBase* Wave)
{
	if (!Wave || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ClientSfxWaves.Add(Wave);
	ClientSfxWaveTimes.Add(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
}

void AAshenRelayGameState::PruneHitFeedbacks(double Now)
{
	HitFeedbacks.RemoveAll([this, Now](const FRelayHitFeedback& Entry)
	{
		return Now - Entry.ReceivedAt > HitFeedbackLifetimeSeconds;
	});
}

void AAshenRelayGameState::QueueHitFeedback(const FVector& Location, float Amount, EAshenRelayHitFeedbackKind Kind)
{
	if (GetNetMode() == NM_Client)
	{
		return;
	}
	if (PendingHitFeedbacks.Num() >= 32)
	{
		PendingHitFeedbacks.RemoveAt(0);
	}
	FRelayHitFeedback Entry;
	Entry.Location = Location;
	Entry.Amount = Amount;
	Entry.Kind = Kind;
	PendingHitFeedbacks.Add(Entry);
}

void AAshenRelayGameState::MulticastHitFeedback_Implementation(FVector_NetQuantize Location, float Amount, EAshenRelayHitFeedbackKind Kind)
{
	// The server is the only sender; clients cache the event locally for the HUD floating number.
	if (GetNetMode() != NM_Client || !GetWorld())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	PruneHitFeedbacks(Now);
	if (HitFeedbacks.Num() >= 16)
	{
		HitFeedbacks.RemoveAt(0);
	}
	FRelayHitFeedback Entry;
	Entry.Location = Location;
	Entry.Amount = Amount;
	Entry.Kind = Kind;
	Entry.ReceivedAt = Now;
	HitFeedbacks.Add(Entry);
	++HitFeedbackTotal;
	LastHitFeedbackAmount = Amount;
	LastHitFeedbackKind = Kind;
	LastHitFeedbackReceivedAt = Now;
	bHasHitFeedback = true;
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][HitFeedback] World=%s Amount=%.1f Kind=%d Location=%s Active=%d Total=%d"),
		*GetPathNameSafe(GetWorld()), Amount, int32(Kind), *Location.ToString(), HitFeedbacks.Num(), HitFeedbackTotal);
}

void AAshenRelayGameState::EnsureFrameStatsCached() const
{
	const double Now = FPlatformTime::Seconds();
	if (bStatsCacheValid && Now - StatsCacheTime < 0.25)
	{
		return;
	}

	CachedAvgMs = 0.f;
	CachedP95Ms = 0.f;
	CachedMaxMs = 0.f;
	CachedOver33 = 0;
	const int32 Count = FrameSamples.Num();
	if (Count > 0)
	{
		double Sum = 0.0;
		for (float Value : FrameSamples)
		{
			Sum += Value;
			CachedMaxMs = FMath::Max(CachedMaxMs, Value);
			if (Value > 33.3333f)
			{
				++CachedOver33;
			}
		}
		CachedAvgMs = float(Sum / Count);
		TArray<float> Sorted = FrameSamples;
		Sorted.Sort();
		const int32 Index = FMath::Clamp(FMath::CeilToInt(Sorted.Num() * 0.95f) - 1, 0, Sorted.Num() - 1);
		CachedP95Ms = Sorted[Index];
	}
	bStatsCacheValid = true;
	StatsCacheTime = Now;
}

float AAshenRelayGameState::GetFrameAvgMs() const
{
	EnsureFrameStatsCached();
	return CachedAvgMs;
}

float AAshenRelayGameState::GetFrameP95Ms() const
{
	EnsureFrameStatsCached();
	return CachedP95Ms;
}

float AAshenRelayGameState::GetFrameMaxMs() const
{
	EnsureFrameStatsCached();
	return CachedMaxMs;
}

float AAshenRelayGameState::GetFrameFps() const
{
	EnsureFrameStatsCached();
	return CachedAvgMs > 0.f ? 1000.f / CachedAvgMs : 0.f;
}

int32 AAshenRelayGameState::GetFrameSlowCount() const
{
	EnsureFrameStatsCached();
	return CachedOver33;
}

void AAshenRelayGameState::ResetFrameStats()
{
	FrameSamples.Reset();
	FrameWrite = 0;
	FrameTotalSamples = 0;
	FrameNextLogAt = 600;
	bStatsCacheValid = false;
}

void AAshenRelayGameState::LogFrameStats(const TCHAR* Stage) const
{
	// Force a fresh computation at the moment the periodic stats are logged.
	bStatsCacheValid = false;
	EnsureFrameStatsCached();
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][FrameStats] Stage=%s World=%s Samples=%d AvgMs=%.2f P95Ms=%.2f MaxMs=%.2f Fps=%.1f Over33=%d"),
		Stage, *GetPathNameSafe(GetWorld()), FrameSamples.Num(), CachedAvgMs, CachedP95Ms, CachedMaxMs,
		CachedAvgMs > 0.f ? 1000.f / CachedAvgMs : 0.f, CachedOver33);
}

void AAshenRelayGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);

	const AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(PlayerState);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][AddPlayerState] World=%s GameState=%s PlayerState=%s PlayerId=%d PlayerSlot=%d Players=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(PlayerState),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		PlayerArray.Num(), *UEnum::GetValueAsString(GetLocalRole()));
}

void AAshenRelayGameState::RemovePlayerState(APlayerState* PlayerState)
{
	Super::RemovePlayerState(PlayerState);

	const AAshenRelayPlayerState* RelayPlayerState = Cast<AAshenRelayPlayerState>(PlayerState);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayGameState][RemovePlayerState] World=%s GameState=%s PlayerState=%s PlayerId=%d PlayerSlot=%d Players=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), *GetNameSafe(PlayerState),
		PlayerState ? PlayerState->GetPlayerId() : INDEX_NONE,
		RelayPlayerState ? RelayPlayerState->GetPlayerSlot() : INDEX_NONE,
		PlayerArray.Num(), *UEnum::GetValueAsString(GetLocalRole()));
}
