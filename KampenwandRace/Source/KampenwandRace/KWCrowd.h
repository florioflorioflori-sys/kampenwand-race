#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KWCrowd.generated.h"

class UStaticMesh;
class UInstancedStaticMeshComponent;
class UTextRenderComponent;
class AKWTrack;
class AKWBike;
struct FKWWorldData;

/** Ein Zuschauer aus Grundformen. Die Instanz-Indizes zeigen in die ISM-Komponenten von AKWCrowd. */
struct FKWPerson
{
	FVector Home = FVector::ZeroVector;   // Standplatz
	FVector Out = FVector::ZeroVector;    // Fluchtpunkt neben der Strecke (nur Filmer)
	float HomeYaw = 0.f;
	float Height = 1.f;
	float Phase = 0.f;
	int32 Shirt = 0;
	int32 Gear = 0;          // 0 nichts, 1 Regenschirm, 2 Regenhaut
	bool bPhone = false;     // filmt mit dem Handy
	bool bHat = false;       // Trachtenhut statt Haare
	bool bFilmer = false;    // steht auf der Fahrbahn und springt weg
	bool bAlwaysCheer = false;
	int32 Style = 0;         // Art des Wegspringens: 0 Hupfer, 1 Hechtsprung, 2 Rueckwaertsstolpern
	float TrackM = 0.f;

	// Zustand
	float Yaw = 0.f;
	float Cheer = 0.f;
	float Jump = 0.f;        // 0 = auf der Fahrbahn, 1 = in Sicherheit
	float SafeTimer = 0.f;
	bool bFleeing = false;
	bool bPosed = false;

	int32 Idx[12] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
};

/**
 * Publikum und Rahmenprogramm: Zuschauer, die den Fahrern nachschauen und jubeln, Regenschirme und
 * Regenhaeute, filmende Zuschauer auf der Fahrbahn, Gaemsen abseits der Zuschauer, Zielbereich mit
 * Betreuern, Reporter und Podest sowie die Siegerehrung.
 */
UCLASS()
class KAMPENWANDRACE_API AKWCrowd : public AActor
{
	GENERATED_BODY()

public:
	AKWCrowd();

	void Build(const FKWWorldData& Data, AKWTrack* Track);
	virtual void Tick(float DeltaSeconds) override;

	/** Stellt die drei Besten aufs Podest. Liefert Kameraposition und -blick fuer die Siegerehrung. */
	void StartCeremony(const TArray<AKWBike*>& Top3, FVector& OutCamLoc, FRotator& OutCamRot);

	/** 0..1: wie laut das Publikum rund um den Spieler gerade jubelt (fuer den Sound). */
	float GetCheerLevel() const { return CheerLevel; }

private:
	UInstancedStaticMeshComponent* MakeISM(const FString& Name, UStaticMesh* Mesh, const FLinearColor& Color);
	int32 AddPerson(const FVector& Pos, float YawDeg, int32 Seed);
	void Pose(FKWPerson& P, const FVector& Pos, float YawDeg, float PitchDeg, float Cheer, float Time, bool bAdd);
	void Emit(UInstancedStaticMeshComponent* C, int32& Idx, int32 Offset, const FTransform& T, bool bAdd);
	FVector GroundAt(const FVector& P) const;
	void BuildChamois(const FKWWorldData& Data);
	void BuildFinishArea();
	UTextRenderComponent* MakeText(const FString& S, const FVector& Loc, const FRotator& Rot, float Size, const FColor& Color);

	UPROPERTY() TArray<UInstancedStaticMeshComponent*> All;
	UPROPERTY() TArray<UInstancedStaticMeshComponent*> Shirts;
	UPROPERTY() UInstancedStaticMeshComponent* Legs = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* Heads = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* Hair = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* Hats = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* Sticks = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* Phones = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* Ponchos = nullptr;
	UPROPERTY() TArray<UInstancedStaticMeshComponent*> Umbrellas;
	UPROPERTY() UInstancedStaticMeshComponent* Props = nullptr;       // Podest, Stative, Rueckwand
	UPROPERTY() UInstancedStaticMeshComponent* PropsDark = nullptr;
	UPROPERTY() TArray<UTextRenderComponent*> Texts;
	UPROPERTY() AKWTrack* Track = nullptr;

	TArray<FKWPerson> People;
	float Time = 0.f;
	float CheerLevel = 0.f;

	FVector PodiumC = FVector::ZeroVector;
	FVector PodiumFace = FVector::ForwardVector;
	bool bCeremony = false;
};
