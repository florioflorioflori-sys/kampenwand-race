#include "KWForest.h"
#include "KWWorldData.h"
#include "KWShapes.h"
#include "Engine/StaticMesh.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

AKWForest::AKWForest()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UHierarchicalInstancedStaticMeshComponent* AKWForest::MakeHISM(const TCHAR* Name, UStaticMesh* Mesh, const FLinearColor& Color, bool bCollision, float CullCm, float SwayCm, float SwayGradient)
{
	UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, Name);
	C->SetStaticMesh(Mesh);
	C->SetMaterial(0, KWShapes::Color(this, Color, SwayCm, SwayGradient));
	C->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bCollision) C->SetCollisionProfileName(TEXT("BlockAll"));
	if (CullCm > 0.f) C->SetCullDistances(0, (int32)CullCm);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	Parts.Add(C);
	return C;
}

void AKWForest::Build(const FKWWorldData& Data)
{
	// --- Baeume ---
	// Nahe der Strecke ausgearbeitete Baeume, dahinter vereinfachte. Wind: unten fest, Spitze schwankt dezent.
	const FLinearColor White(1.f, 1.f, 1.f);
	UHierarchicalInstancedStaticMeshComponent* Near[2][2];
	Near[0][0] = MakeHISM(TEXT("SpruceNear0"), KWShapes::Mesh(TEXT("Spruce0")), White, false, 0.f, 20.f, 1.f);
	Near[0][1] = MakeHISM(TEXT("SpruceNear1"), KWShapes::Mesh(TEXT("Spruce1")), White, false, 0.f, 24.f, 1.f);
	Near[1][0] = MakeHISM(TEXT("BeechNear0"), KWShapes::Mesh(TEXT("Beech0")), White, false, 0.f, 16.f, 1.f);
	Near[1][1] = MakeHISM(TEXT("BeechNear1"), KWShapes::Mesh(TEXT("Beech1")), White, false, 0.f, 19.f, 1.f);
	UHierarchicalInstancedStaticMeshComponent* Far[2];
	Far[0] = MakeHISM(TEXT("SpruceFar"), KWShapes::Mesh(TEXT("SpruceFar")), White, false);
	Far[1] = MakeHISM(TEXT("BeechFar"), KWShapes::Mesh(TEXT("BeechFar")), White, false);
	// unsichtbare Zylinder als Kollision der Staemme direkt an der Strecke (Sturz bei Kontakt)
	UHierarchicalInstancedStaticMeshComponent* TrunkHit = MakeHISM(TEXT("TrunkCollision"), KWShapes::Cylinder(), White, true);
	TrunkHit->SetVisibility(false);

	auto TrackDistSq = [&Data](const FVector& P)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 i = 0; i < Data.Track.Num(); i += 3) Best = FMath::Min(Best, FVector::DistSquared2D(Data.Track[i], P));
		return Best;
	};

	// Podest und Blickachse der Siegerehrungs-Kamera freihalten (Lage wie in AKWCrowd::BuildFinishArea)
	FVector2D Podium(1e9, 1e9), PodiumCam(1e9, 1e9);
	if (Data.Track.Num() > 1)
	{
		const FVector End = Data.Track.Last();
		const FVector D = End - Data.Track[Data.Track.Num() - 2];
		const FVector2D Fwd = FVector2D(D.X, D.Y).GetSafeNormal();
		const FVector2D Rgt(-Fwd.Y, Fwd.X);
		Podium = FVector2D(End.X, End.Y) + Fwd * 1500.0 + Rgt * 800.0;
		PodiumCam = Podium - Rgt * 780.0;
	}
	auto InPodiumArea = [&](const FVector& P)
	{
		const FVector2D Q(P.X, P.Y);
		return FVector2D::DistSquared(Q, Podium) < FMath::Square(1300.0) || FVector2D::DistSquared(Q, PodiumCam) < FMath::Square(1000.0);
	};

	TArray<FTransform> NearT[2][2], FarT[2], HitT;
	int32 Idx = 0;
	for (const FKWTree& T : Data.Trees)
	{
		if (InPodiumArea(T.Pos)) continue;
		++Idx;
		const int32 Kind = T.Kind == 0 ? 0 : 1;      // 0 = Fichte ~24 m, 1 = Buche ~20 m
		const double DistSq = TrackDistSq(T.Pos);
		const FTransform Tr(FRotator(0.f, T.YawDeg, 0.f), T.Pos, FVector(T.Scale));
		if (DistSq < FMath::Square(9000.0)) NearT[Kind][Idx % 2].Add(Tr);
		else FarT[Kind].Add(Tr);
		if (DistSq < FMath::Square(3500.0))
		{
			const float R = (Kind == 0 ? 0.5f : 0.7f) * T.Scale;
			HitT.Add(FTransform(FRotator::ZeroRotator, T.Pos + FVector(0, 0, 400.f), FVector(R, R, 10.f)));
		}
	}
	for (int32 k = 0; k < 2; ++k)
	{
		for (int32 v = 0; v < 2; ++v) Near[k][v]->AddInstances(NearT[k][v], false);
		Far[k]->AddInstances(FarT[k], false);
	}
	TrunkHit->AddInstances(HitT, false);
	// Zuschauer stehen in AKWCrowd (animiert).
}
