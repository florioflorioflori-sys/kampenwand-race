#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KWTerrain.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
struct FKWWorldData;

/**
 * Gelaende zur Laufzeit aus Content/KampenwandData/heightmap_2017.r16 (gleiche Daten und gleiche
 * Lage wie die Landscape aus dem Editor-Import). Damit laeuft das Spiel in jedem leeren Level und
 * als gepackte EXE, ohne dass im Editor ein Level gebaut werden muss.
 */
UCLASS()
class KAMPENWANDRACE_API AKWTerrain : public AActor
{
	GENERATED_BODY()

public:
	AKWTerrain();

	/** Baut das Gelaende mit Kollision. Liefert false, wenn die Hoehendaten fehlen. */
	bool Build(const FKWWorldData& Data);

private:
	UPROPERTY() TArray<UProceduralMeshComponent*> Chunks;
};
