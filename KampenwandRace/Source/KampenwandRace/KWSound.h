#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KWSound.generated.h"

class UAudioComponent;
class USoundWaveProcedural;

/**
 * Kompletter Ton ohne Audio-Dateien: alles wird zur Laufzeit synthetisch erzeugt.
 *  - Musik passend zur Spielphase (Intro, Rennen, Siegerehrung)
 *  - Fahrtwind und Reifen abhaengig vom Tempo, dumpfer Schlag bei Landungen
 *  - Publikum, das lauter wird, wenn Fahrer vorbeikommen
 *  - Countdown-Toene
 */
UCLASS()
class KAMPENWANDRACE_API AKWSound : public AActor
{
	GENERATED_BODY()

public:
	AKWSound();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void ToggleMusic() { bMusic = !bMusic; }

private:
	void Generate(int32 NumSamples);
	float Noise();

	UPROPERTY() UAudioComponent* Audio = nullptr;
	UPROPERTY() USoundWaveProcedural* Wave = nullptr;

	// Vom Spiel gesetzte Zielwerte (pro Tick)
	int32 Phase = 0;            // 0 Intro/Countdown, 1 Rennen, 2 Siegerehrung
	float SpeedMS = 0.f;
	float Ground = 0.f;         // 1 = Reifen am Boden
	float Cheer = 0.f;
	float Thump = 0.f;          // Landung, klingt ab
	float Beep = 0.f;           // Countdown-Ton, klingt ab
	float BeepHz = 880.f;
	float Skid = 0.f;
	int32 LastCountdown = 99;
	bool bMusic = true;

	// Synthesizer-Zustand
	TArray<int16> Buffer;
	uint32 Rng = 0x1234567u;
	double SongTime = 0.0;
	int32 SongPhase = -1;
	float BassPh = 0.f, LeadPh = 0.f, PadPh[3] = { 0.f, 0.f, 0.f }, ThumpPh = 0.f, BeepPh = 0.f, KickPh = 0.f;
	float WindLP = 0.f, WindLP2 = 0.f, TireLP = 0.f, CrowdLP = 0.f, CrowdHP = 0.f, BassLP = 0.f;
	float SpeedS = 0.f, GroundS = 0.f, CheerS = 0.f, MusicGain = 0.f;
};
