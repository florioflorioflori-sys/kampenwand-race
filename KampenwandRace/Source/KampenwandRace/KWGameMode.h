#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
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
	AKWSound* GetSound() const { return Sound; }
	const FString& GetWorldError() const { return WorldError; }

	void RestartRace();

private:
	void EnsureWorld();
	void SpawnEnvironmentIfMissing();
	FTransform GridTransform(int32 Slot, float& OutLane) const;
	void UpdateStandings();
	void StartCeremony();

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
	float RaceTime = 0.f;
	bool bWorldBuilt = false;
	bool bAISpawned = false;
	FString WorldError;
};
