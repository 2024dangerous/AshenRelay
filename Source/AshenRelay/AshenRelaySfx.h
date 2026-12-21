// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/** D11-03: logical gameplay cues mapped to short synthesized PCM tones (no audio assets required). */
enum class EAshenRelaySfxKind : uint8
{
	PlayerSwing = 0,
	PlayerHit = 1,
	EmberNova = 2,
	CinderLance = 3,
	EmberMend = 4,
	CinderFlare = 5,
	EmberRequiem = 6,
	CinderCataclysm = 7,
	EnemySwing = 8,
	EnemyHeavy = 9,
	EnemyStagger = 10,
	EnemyDeath = 11,
	BossWarning = 12,
	BossImpact = 13,
	GripStart = 14,
	GripEnd = 15
};

/**
 *  D11-03 client-only procedural sound effects.
 *
 *  Each cue synthesizes a short mono 16-bit PCM clip at runtime and plays it through USoundWaveProcedural, so no
 *  audio assets or cook step are needed. Authority worlds (listen server / dedicated server) never play or count
 *  cues; generated waves are kept alive by AAshenRelayGameState until the clip has finished.
 */
class FAshenRelaySfx
{
public:
	static constexpr int32 SampleRate = 22050;

	/** Synthesize the PCM samples for one cue. Returns false for an unknown kind. */
	static bool Synthesize(EAshenRelaySfxKind Kind, TArray<int16>& OutSamples);

	/** Play one cue on a non-authoritative world. Returns true when the cue was created (for probe counters). */
	static bool Play(const AActor* Context, EAshenRelaySfxKind Kind);
};
