#include "KWTerrain.h"
#include "KWWorldData.h"
#include "KWShapes.h"
#include "KampenwandRace.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

AKWTerrain::AKWTerrain()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool AKWTerrain::Build(const FKWWorldData& Data)
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("KampenwandData/heightmap_2017.r16");
	TArray<uint8> Raw;
	if (!FFileHelper::LoadFileToArray(Raw, *Path))
	{
		UE_LOG(LogKampenwand, Error, TEXT("Hoehendaten fehlen: %s"), *Path);
		return false;
	}
	const int32 N = FMath::RoundToInt(FMath::Sqrt((float)(Raw.Num() / 2)));
	if (N < 65 || N * N * 2 != Raw.Num())
	{
		UE_LOG(LogKampenwand, Error, TEXT("Hoehendaten haben ein unerwartetes Format: %s"), *Path);
		return false;
	}
	const uint16* H = reinterpret_cast<const uint16*>(Raw.GetData());

	// Jeder zweite Hoehenpunkt (~4 m Raster), 8 x 8 Kacheln mit eigener Kollision
	const int32 Stride = 2;
	const int32 G = (N - 1) / Stride + 1;
	const int32 ChunksPerSide = 8;
	const int32 Q = (G - 1) / ChunksPerSide;          // Quads je Kachel und Richtung
	const FVector Loc = Data.LandscapeLocation;
	const FVector Sc = Data.LandscapeScale;

	auto HeightAt = [&](int32 gx, int32 gy)
	{
		const int32 x = FMath::Clamp(gx * Stride, 0, N - 1), y = FMath::Clamp(gy * Stride, 0, N - 1);
		return (float)(Loc.Z + ((double)H[y * N + x] - 32768.0) / 128.0 * Sc.Z);
	};
	const float Cell = (float)(Sc.X * Stride);
	const float Extent = (float)(Sc.X * (N - 1));

	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Kampenwand/M_Kampenwand_Gelaende.M_Kampenwand_Gelaende"));
	if (!Mat)
	{
		UE_LOG(LogKampenwand, Warning, TEXT("Gelaendematerial /Game/Kampenwand/M_Kampenwand_Gelaende fehlt - einfarbiges Ersatzmaterial."));
		Mat = KWShapes::Color(this, FLinearColor(0.13f, 0.22f, 0.06f));
	}

	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	const TArray<FLinearColor> NoColors;
	const TArray<FProcMeshTangent> NoTangents;

	for (int32 cy = 0; cy < ChunksPerSide; ++cy)
	{
		for (int32 cx = 0; cx < ChunksPerSide; ++cx)
		{
			const int32 X0 = cx * Q, Y0 = cy * Q;
			// die letzte Kachel nimmt den Rest bis zum Rand mit
			const int32 QX = (cx == ChunksPerSide - 1) ? (G - 1 - X0) : Q;
			const int32 QY = (cy == ChunksPerSide - 1) ? (G - 1 - Y0) : Q;
			const int32 VX = QX + 1, VY = QY + 1;

			Verts.Reset(VX * VY);
			Normals.Reset(VX * VY);
			UVs.Reset(VX * VY);
			Tris.Reset(QX * QY * 6);

			for (int32 j = 0; j < VY; ++j)
			{
				for (int32 i = 0; i < VX; ++i)
				{
					const int32 gx = X0 + i, gy = Y0 + j;
					const float Z = HeightAt(gx, gy);
					Verts.Add(FVector(Loc.X + gx * Cell, Loc.Y + gy * Cell, Z));
					const float Dx = (HeightAt(gx + 1, gy) - HeightAt(gx - 1, gy)) / (2.f * Cell);
					const float Dy = (HeightAt(gx, gy + 1) - HeightAt(gx, gy - 1)) / (2.f * Cell);
					Normals.Add(FVector(-Dx, -Dy, 1.f).GetSafeNormal());
					UVs.Add(FVector2D(gx * Cell / Extent, gy * Cell / Extent));
				}
			}
			for (int32 j = 0; j < QY; ++j)
			{
				for (int32 i = 0; i < QX; ++i)
				{
					const int32 A = j * VX + i;          // (x, y)
					const int32 B = A + VX;              // (x, y+1)
					const int32 C = A + 1;               // (x+1, y)
					const int32 D = B + 1;               // (x+1, y+1)
					// Vorderseite zeigt nach oben (+Z)
					Tris.Add(A); Tris.Add(B); Tris.Add(C);
					Tris.Add(C); Tris.Add(B); Tris.Add(D);
				}
			}

			UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(this, FName(*FString::Printf(TEXT("Terrain_%d_%d"), cx, cy)));
			PMC->bUseComplexAsSimpleCollision = true;
			PMC->bUseAsyncCooking = false;
			PMC->SetupAttachment(RootComponent);
			PMC->RegisterComponent();
			PMC->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, NoColors, NoTangents, true);
			PMC->SetMaterial(0, Mat);
			PMC->SetCollisionProfileName(TEXT("BlockAll"));
			PMC->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Chunks.Add(PMC);
		}
	}
	UE_LOG(LogKampenwand, Log, TEXT("Gelaende gebaut: %d x %d Punkte in %d Kacheln"), G, G, Chunks.Num());
	return true;
}
