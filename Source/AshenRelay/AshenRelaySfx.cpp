// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelaySfx.h"
#include "AshenRelayGameState.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundGroups.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	constexpr float SfxTwoPi = 6.28318530718f;

	void AppendTone(TArray<int16>& Out, float FreqStart, float FreqEnd, float StartSeconds, float DurationSeconds, float Amplitude)
	{
		const int32 StartSample = FMath::Max(0, FMath::RoundToInt(StartSeconds * FAshenRelaySfx::SampleRate));
		const int32 SampleCount = FMath::Max(1, FMath::RoundToInt(DurationSeconds * FAshenRelaySfx::SampleRate));
		if (Out.Num() < StartSample + SampleCount)
		{
			Out.SetNumZeroed(StartSample + SampleCount);
		}
		double Phase = 0.0;
		const int32 AttackSamples = FMath::Max(1, FMath::RoundToInt(0.006f * FAshenRelaySfx::SampleRate));
		for (int32 Index = 0; Index < SampleCount; ++Index)
		{
			const float T = float(Index) / float(SampleCount);
			const float Frequency = FMath::Lerp(FreqStart, FreqEnd, T);
			Phase += double(SfxTwoPi) * double(Frequency) / double(FAshenRelaySfx::SampleRate);
			const float Envelope = FMath::Min(1.f, float(Index) / float(AttackSamples)) * FMath::Pow(1.f - T, 1.5f);
			const float Mixed = FMath::Clamp(Out[StartSample + Index] / 32767.f + FMath::Sin(float(Phase)) * Amplitude * Envelope, -1.f, 1.f);
			Out[StartSample + Index] = int16(Mixed * 32767.f);
		}
	}

	void AppendNoise(TArray<int16>& Out, float StartSeconds, float DurationSeconds, float Amplitude, int32 Seed)
	{
		const int32 StartSample = FMath::Max(0, FMath::RoundToInt(StartSeconds * FAshenRelaySfx::SampleRate));
		const int32 SampleCount = FMath::Max(1, FMath::RoundToInt(DurationSeconds * FAshenRelaySfx::SampleRate));
		if (Out.Num() < StartSample + SampleCount)
		{
			Out.SetNumZeroed(StartSample + SampleCount);
		}
		for (int32 Index = 0; Index < SampleCount; ++Index)
		{
			const float T = float(Index) / float(SampleCount);
			const float Hash = FMath::Frac(FMath::Sin(float((Index + Seed) * 7919)) * 43758.5453f) * 2.f - 1.f;
			const float Envelope = FMath::Pow(1.f - T, 2.f);
			const float Mixed = FMath::Clamp(Out[StartSample + Index] / 32767.f + Hash * Amplitude * Envelope, -1.f, 1.f);
			Out[StartSample + Index] = int16(Mixed * 32767.f);
		}
	}
}

bool FAshenRelaySfx::Synthesize(EAshenRelaySfxKind Kind, TArray<int16>& OutSamples)
{
	OutSamples.Reset();
	switch (Kind)
	{
	case EAshenRelaySfxKind::PlayerSwing:
		AppendTone(OutSamples, 620.f, 240.f, 0.f, 0.11f, 0.35f);
		AppendNoise(OutSamples, 0.f, 0.05f, 0.12f, 11);
		break;
	case EAshenRelaySfxKind::PlayerHit:
		AppendTone(OutSamples, 190.f, 70.f, 0.f, 0.16f, 0.55f);
		AppendNoise(OutSamples, 0.f, 0.08f, 0.28f, 23);
		break;
	case EAshenRelaySfxKind::EmberNova:
		AppendTone(OutSamples, 180.f, 520.f, 0.f, 0.24f, 0.5f);
		AppendTone(OutSamples, 90.f, 60.f, 0.f, 0.24f, 0.35f);
		AppendNoise(OutSamples, 0.f, 0.12f, 0.2f, 31);
		break;
	case EAshenRelaySfxKind::CinderLance:
		AppendTone(OutSamples, 760.f, 1180.f, 0.f, 0.16f, 0.45f);
		AppendNoise(OutSamples, 0.f, 0.06f, 0.15f, 37);
		break;
	case EAshenRelaySfxKind::EmberMend:
		AppendTone(OutSamples, 523.f, 523.f, 0.f, 0.14f, 0.4f);
		AppendTone(OutSamples, 784.f, 784.f, 0.12f, 0.18f, 0.4f);
		break;
	case EAshenRelaySfxKind::CinderFlare:
		AppendTone(OutSamples, 420.f, 940.f, 0.f, 0.2f, 0.45f);
		AppendNoise(OutSamples, 0.f, 0.1f, 0.22f, 41);
		break;
	case EAshenRelaySfxKind::EmberRequiem:
		AppendTone(OutSamples, 196.f, 196.f, 0.f, 0.42f, 0.4f);
		AppendTone(OutSamples, 392.f, 392.f, 0.f, 0.42f, 0.28f);
		AppendTone(OutSamples, 587.f, 587.f, 0.f, 0.42f, 0.24f);
		break;
	case EAshenRelaySfxKind::CinderCataclysm:
		AppendTone(OutSamples, 90.f, 180.f, 0.f, 0.44f, 0.5f);
		AppendNoise(OutSamples, 0.f, 0.3f, 0.3f, 53);
		break;
	case EAshenRelaySfxKind::EnemySwing:
		AppendTone(OutSamples, 320.f, 180.f, 0.f, 0.12f, 0.35f);
		break;
	case EAshenRelaySfxKind::EnemyHeavy:
		AppendTone(OutSamples, 150.f, 65.f, 0.f, 0.22f, 0.55f);
		AppendNoise(OutSamples, 0.f, 0.1f, 0.22f, 61);
		break;
	case EAshenRelaySfxKind::EnemyStagger:
		AppendTone(OutSamples, 380.f, 240.f, 0.f, 0.15f, 0.4f);
		break;
	case EAshenRelaySfxKind::EnemyDeath:
		AppendTone(OutSamples, 300.f, 80.f, 0.f, 0.34f, 0.45f);
		AppendNoise(OutSamples, 0.f, 0.16f, 0.18f, 67);
		break;
	case EAshenRelaySfxKind::BossWarning:
		AppendTone(OutSamples, 330.f, 330.f, 0.f, 0.12f, 0.4f);
		AppendTone(OutSamples, 330.f, 330.f, 0.18f, 0.16f, 0.4f);
		break;
	case EAshenRelaySfxKind::BossImpact:
		AppendTone(OutSamples, 110.f, 42.f, 0.f, 0.36f, 0.6f);
		AppendNoise(OutSamples, 0.f, 0.2f, 0.3f, 73);
		break;
	case EAshenRelaySfxKind::GripStart:
		AppendTone(OutSamples, 240.f, 560.f, 0.f, 0.18f, 0.45f);
		AppendTone(OutSamples, 360.f, 820.f, 0.16f, 0.2f, 0.4f);
		AppendNoise(OutSamples, 0.f, 0.1f, 0.16f, 79);
		break;
	case EAshenRelaySfxKind::GripEnd:
		AppendTone(OutSamples, 340.f, 92.f, 0.f, 0.28f, 0.5f);
		AppendTone(OutSamples, 170.f, 64.f, 0.06f, 0.24f, 0.32f);
		AppendNoise(OutSamples, 0.f, 0.14f, 0.18f, 83);
		break;
	default:
		return false;
	}
	return OutSamples.Num() > 0;
}

bool FAshenRelaySfx::Play(const AActor* Context, EAshenRelaySfxKind Kind)
{
	if (!Context || Context->HasAuthority() || Context->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}
	UWorld* World = Context->GetWorld();
	AAshenRelayGameState* RelayState = World ? World->GetGameState<AAshenRelayGameState>() : nullptr;
	if (!RelayState)
	{
		return false;
	}
	TArray<int16> Samples;
	if (!Synthesize(Kind, Samples))
	{
		return false;
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(RelayState);
	Wave->NumChannels = 1;
	Wave->SetSampleRate(SampleRate);
	Wave->Duration = float(Samples.Num()) / float(SampleRate);
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * int32(sizeof(int16)));
	RelayState->RegisterClientSfxWave(Wave);
	UGameplayStatics::PlaySound2D(World, Wave, 0.3f, 1.f, 0.f, nullptr, nullptr, false);
	return true;
}
