#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KWBike.h"
#include "KWGameMode.generated.h"

class AKWTrack;
class AKWBike;
class AKWGondolaLift;
class AKWForest;
class AKWCrowd;
class AKWTerrain;
class AKWSound;
class ACameraActor;

/** Baut die Welt aus world.json, setzt Fahrer an den Start, zaehlt runter, misst Zeiten und Platzierungen. */
UCLASS()
class KAMPENWANDRACE_API AKWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKWGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	AKWTrack* GetTrack() const { return Track; }
	const TArray<AKWBike*>& GetBikes() const { return Bikes; }
	AKWBike* GetPlayerBike() const { return PlayerBike; }
	float GetRaceTime() const { return RaceTime; }
	float GetCountdown() const { return Countdown; }
	bool IsRaceRunning() const { return Countdown <= 0.f; }
	/** Vorspann "Oischi Production praesentiert: Downhill Kampenwand" vor dem Countdown. */
	bool IsIntro() const { return IntroTime > 0.f; }
	float GetIntroElapsed() const { return IntroLength - IntroTime; }
	float GetIntroLength() const { return IntroLength; }
	void SkipIntro() { IntroTime = FMath::Min(IntroTime, 0.6f); }
	bool IsCeremony() const { return bCeremony; }
	float GetCeremonyTime() const { return CeremonyTime; }
	AKWCrowd* GetCrowd() const { return Crowd; }

	/** Zusammenfassung: die besten Szenen des Spielers aus 16 Kamerapositionen. */
	void StartReplay();
	bool IsReplay() const { return bReplay; }
	int32 GetReplayShot() const { return ReplayShot + 1; }
	int32 GetReplayShotCount() const { return Shots.Num(); }
	AKWSound* GetSound() const { return Sound; }
	const FString& GetWorldError() const { return WorldError; }

	void RestartRace();

private:
	void EnsureWorld();
	void SpawnEnvironmentIfMissing();
	FTransform GridTransform(int32 Slot, float& OutLane) const;
	void UpdateStandings();
	void StartCeremony();
	void RecordFrame();
	void TickReplay(float Dt);

	UPROPERTY() AKWTrack* Track = nullptr;
	UPROPERTY() AKWGondolaLift* Gondola = nullptr;
	UPROPERTY() AKWForest* Forest = nullptr;
	UPROPERTY() AKWCrowd* Crowd = nullptr;
	UPROPERTY() AKWTerrain* Terrain = nullptr;
	UPROPERTY() AKWSound* Sound = nullptr;
	UPROPERTY() ACameraActor* CeremonyCam = nullptr;
	UPROPERTY() TArray<AKWBike*> Bikes;
	UPROPERTY() AKWBike* PlayerBike = nullptr;

	static constexpr float IntroLength = 7.5f;
	float IntroTime = 7.5f;
	float Countdown = 4.f;
	float FinishedFor = 0.f;
	float CeremonyTime = 0.f;
	bool bCeremony = false;

	// Aufzeichnung fuer die Zusammenfassung (30 Bilder pro Sekunde)
	struct FKWShot { float T0 = 0.f; float T1 = 0.f; FVector CamLoc = FVector::ZeroVector; float Fov = 60.f; };
	TArray<TArray<FKWBikeSnapshot>> Recording;      // [Bike][Bild]
	TArray<FKWShot> Shots;
	float RecordAccum = 0.f;
	float ReplayT = 0.f;
	int32 ReplayShot = 0;
	bool bReplay = false;
	bool bReplayShown = false;
	UPROPERTY() ACameraActor* ReplayCam = nullptr;
	float RaceTime = 0.f;
	bool bWorldBuilt = false;
	bool bAISpawned = false;
	FString WorldError;
};
