#include "KWSound.h"
#include "KWGameMode.h"
#include "KWBike.h"
#include "KWCrowd.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "Engine/World.h"
#include <cmath>

namespace
{
	constexpr int32 SampleRate = 22050;
	constexpr float InvSR = 1.f / SampleRate;
	constexpr int32 KWChunkSamples = 1024;

	struct FChord { float RootHz; bool bMinor; };
	// Rennen: a-Moll, F, C, G  |  Siegerehrung: C, F, G, C  |  Intro: a-Moll, F
	const FChord RaceChords[4] = { { 110.f, true }, { 87.31f, false }, { 130.81f, false }, { 98.f, false } };
	const FChord WinChords[4] = { { 130.81f, false }, { 87.31f, false }, { 98.f, false }, { 130.81f, false } };
	const FChord IntroChords[4] = { { 110.f, true }, { 110.f, true }, { 87.31f, false }, { 87.31f, false } };
	const int32 ArpPattern[8] = { 0, 1, 2, 3, 2, 1, 2, 3 };

	FORCEINLINE float Wrap(float P) { return P >= 1.f ? P - 1.f : P; }
	FORCEINLINE float ChordTone(const FChord& C, int32 i)
	{
		switch (i & 3)
		{
		case 0: return 1.f;
		case 1: return C.bMinor ? 1.2f : 1.25f;
		case 2: return 1.5f;
		default: return 2.f;
		}
	}
}

AKWSound::AKWSound()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Audio = CreateDefaultSubobject<UAudioComponent>(TEXT("Audio"));
	Audio->SetupAttachment(RootComponent);
	Audio->bAutoActivate = false;
	Audio->bAllowSpatialization = false;
	Audio->bIsUISound = true;
	Buffer.SetNumZeroed(KWChunkSamples);
}

void AKWSound::BeginPlay()
{
	Super::BeginPlay();
	Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(SampleRate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;

	for (int32 i = 0; i < 4; ++i)
	{
		Generate(KWChunkSamples);
		Wave->QueueAudio((const uint8*)Buffer.GetData(), KWChunkSamples * (int32)sizeof(int16));
	}
	Audio->SetSound(Wave);
	Audio->Play();
}

float AKWSound::Noise()
{
	Rng = Rng * 1664525u + 1013904223u;
	return ((Rng >> 9) & 0x7FFF) / 16383.5f - 1.f;
}

void AKWSound::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Wave) return;

	if (AKWGameMode* GM = GetWorld()->GetAuthGameMode<AKWGameMode>())
	{
		Phase = GM->IsCeremony() ? 2 : (GM->IsRaceRunning() ? 1 : 0);

		// Countdown: drei tiefe Toene, zum Start ein hoher
		if (!GM->IsIntro() && GM->GetCountdown() > -0.5f)
		{
			const int32 N = FMath::CeilToInt(GM->GetCountdown() - 1.f);
			if (N != LastCountdown && N <= 3 && N >= 0)
			{
				Beep = N > 0 ? 0.6f : 0.9f;
				BeepHz = N > 0 ? 880.f : 1320.f;
				LastCountdown = N;
			}
		}

		if (AKWBike* Me = GM->GetPlayerBike())
		{
			SpeedMS = Me->GetSpeedKmh() / 3.6f;
			Ground = Me->IsAirborne() ? 0.f : 1.f;
			const float Impact = Me->ConsumeLandingImpact();
			if (Impact > 1.f) Thump = FMath::Max(Thump, FMath::Clamp(Impact / 7.f, 0.15f, 1.f));
		}
		if (const AKWCrowd* Crowd = GM->GetCrowd())
		{
			Cheer = Crowd->GetCheerLevel();
		}
	}

	// immer rund 0,15 s Vorrat halten
	const int32 Target = (int32)(SampleRate * 0.15f) * (int32)sizeof(int16);
	int32 Avail = Wave->GetAvailableAudioByteCount();
	for (int32 Guard = 0; Avail < Target && Guard < 24; ++Guard)
	{
		Generate(KWChunkSamples);
		Wave->QueueAudio((const uint8*)Buffer.GetData(), KWChunkSamples * (int32)sizeof(int16));
		Avail += KWChunkSamples * (int32)sizeof(int16);
	}
}

void AKWSound::Generate(int32 NumSamples)
{
	if (Buffer.Num() < NumSamples) Buffer.SetNumZeroed(NumSamples);
	if (SongPhase != Phase)
	{
		SongPhase = Phase;
		SongTime = 0.0;      // neues Stueck beginnt auf der Eins
	}
	const float Bpm = SongPhase == 1 ? 132.f : (SongPhase == 2 ? 108.f : 92.f);
	const FChord* Chords = SongPhase == 1 ? RaceChords : (SongPhase == 2 ? WinChords : IntroChords);
	const float MusicTarget = bMusic ? (SongPhase == 1 ? 0.2f : 0.28f) : 0.f;
	const float ThumpDecay = std::exp(-1.f / (0.12f * SampleRate));
	const float BeepDecay = std::exp(-1.f / (0.16f * SampleRate));

	for (int32 i = 0; i < NumSamples; ++i)
	{
		SpeedS += (SpeedMS - SpeedS) * 0.0005f;
		GroundS += (Ground - GroundS) * 0.002f;
		CheerS += (Cheer - CheerS) * 0.0003f;
		MusicGain += (MusicTarget - MusicGain) * 0.0002f;

		// ---------------- Musik ----------------
		const float Beat = (float)(SongTime * Bpm / 60.0);
		const int32 Bar = ((int32)(Beat / 4.f)) & 3;
		const FChord& Ch = Chords[Bar];
		const float BeatFrac = Beat - FMath::FloorToFloat(Beat);
		const float Step16 = Beat * 4.f;
		const int32 Step = (int32)Step16;
		const float StepFrac = Step16 - Step;
		float Music = 0.f;

		if (SongPhase == 1)
		{
			// Bass in Achteln, jede vierte Note eine Oktave hoeher
			const int32 Eighth = Step / 2;
			const float EighthFrac = (Step16 * 0.5f) - Eighth;
			BassPh = Wrap(BassPh + Ch.RootHz * ((Eighth & 3) == 3 ? 2.f : 1.f) * InvSR);
			BassLP += 0.12f * ((2.f * BassPh - 1.f) - BassLP);
			Music += BassLP * (1.f - 0.6f * EighthFrac) * 0.9f;
			// Kick auf jedem Schlag, Hi-Hat auf den Zwischenschlaegen
			const float KickEnv = std::exp(-BeatFrac * 9.f);
			KickPh = Wrap(KickPh + (45.f + 90.f * KickEnv) * InvSR);
			Music += FMath::Sin(2.f * PI * KickPh) * KickEnv * 1.1f;
			if ((Step & 1) == 1) Music += Noise() * std::exp(-StepFrac * 14.f) * 0.12f;
		}
		if (SongPhase >= 1)
		{
			// Melodie als Akkordbrechung; bei der Siegerehrung feierlich in halbem Tempo
			const int32 Div = SongPhase == 2 ? 2 : 1;
			const int32 ArpStep = Step / Div;
			const float ArpFrac = (Step16 / Div) - ArpStep;
			const float Hz = Ch.RootHz * 4.f * ChordTone(Ch, ArpPattern[ArpStep & 7]);
			LeadPh = Wrap(LeadPh + Hz * InvSR);
			const float Tri = 4.f * FMath::Abs(LeadPh - 0.5f) - 1.f;
			const float Sq = LeadPh < 0.5f ? 0.35f : -0.35f;
			Music += (SongPhase == 2 ? Tri : (Tri * 0.5f + Sq)) * (1.f - 0.75f * ArpFrac) * (SongPhase == 2 ? 0.8f : 0.4f);
		}
		if (SongPhase != 1)
		{
			// Flaeche aus drei Akkordtoenen fuer Intro und Siegerehrung
			float Pad = 0.f;
			for (int32 k = 0; k < 3; ++k)
			{
				PadPh[k] = Wrap(PadPh[k] + Ch.RootHz * 2.f * ChordTone(Ch, k) * InvSR);
				Pad += FMath::Sin(2.f * PI * PadPh[k]);
			}
			Music += Pad * 0.3f * (0.8f + 0.2f * FMath::Sin((float)SongTime * 2.1f));
		}
		SongTime += InvSR;

		// ---------------- Fahrgeraeusche ----------------
		const float V = FMath::Clamp(SpeedS / 18.f, 0.f, 1.5f);
		const float N1 = Noise();
		WindLP += (0.03f + 0.1f * V) * (N1 - WindLP);
		WindLP2 += 0.3f * (WindLP - WindLP2);
		const float Wind = WindLP2 * V * FMath::Sqrt(V) * 1.6f;

		TireLP += 0.07f * (Noise() - TireLP);
		const float Tire = TireLP * GroundS * FMath::Clamp(SpeedS / 12.f, 0.f, 1.f) * 1.3f;

		ThumpPh = Wrap(ThumpPh + (50.f + 40.f * Thump) * InvSR);
		const float ThumpS = FMath::Sin(2.f * PI * ThumpPh) * Thump * 0.9f;
		Thump *= ThumpDecay;

		// ---------------- Publikum ----------------
		CrowdLP += 0.35f * (Noise() - CrowdLP);
		CrowdHP += 0.05f * (CrowdLP - CrowdHP);
		const float Crowd = (CrowdLP - CrowdHP) * CheerS * (0.75f + 0.25f * FMath::Sin((float)SongTime * 5.3f)) * 0.9f;

		// ---------------- Countdown ----------------
		BeepPh = Wrap(BeepPh + BeepHz * InvSR);
		const float BeepS = FMath::Sin(2.f * PI * BeepPh) * Beep * 0.5f;
		Beep *= BeepDecay;

		const float Mix = Music * MusicGain + Wind * 0.35f + Tire * 0.4f + ThumpS + Crowd * 0.5f + BeepS;
		Buffer[i] = (int16)(std::tanh(Mix) * 30000.f);
	}
}
