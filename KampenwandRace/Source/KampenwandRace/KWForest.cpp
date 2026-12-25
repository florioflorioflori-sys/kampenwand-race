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
	// Wind: Staemme biegen sich dezent (unten fest, oben ~9 cm), die Kronen wandern passend mit
	UHierarchicalInstancedStaticMeshComponent* TrunkNear = MakeHISM(TEXT("TrunkNear"), KWShapes::Cylinder(), FLinearColor(0.16f, 0.1f, 0.06f), true, 0.f, 9.f, 1.f);
	UHierarchicalInstancedStaticMeshComponent* TrunkFar = MakeHISM(TEXT("TrunkFar"), KWShapes::Cylinder(), FLinearColor(0.16f, 0.1f, 0.06f), false, 120000.f, 9.f, 1.f);
	UHierarchicalInstancedStaticMeshComponent* Spruce1 = MakeHISM(TEXT("SpruceLow"), KWShapes::Cone(), FLinearColor(0.035f, 0.11f, 0.05f), false, 0.f, 7.f, 0.f);
	UHierarchicalInstancedStaticMeshComponent* Spruce2 = MakeHISM(TEXT("SpruceMid"), KWShapes::Cone(), FLinearColor(0.045f, 0.13f, 0.055f), false, 0.f, 14.f, 0.f);
	UHierarchicalInstancedStaticMeshComponent* Spruce3 = MakeHISM(TEXT("SpruceTop"), KWShapes::Cone(), FLinearColor(0.05f, 0.15f, 0.06f), false, 200000.f, 22.f, 0.f);
	UHierarchicalInstancedStaticMeshComponent* Beech = MakeHISM(TEXT("BeechCrown"), KWShapes::Sphere(), FLinearColor(0.12f, 0.24f, 0.05f), false, 0.f, 13.f, 0.f);
	UHierarchicalInstancedStaticMeshComponent* Beech2 = MakeHISM(TEXT("BeechCrown2"), KWShapes::Sphere(), FLinearColor(0.16f, 0.28f, 0.06f), false, 150000.f, 18.f, 0.f);

	// Abstand zur Strecke grob pruefen: Baeume nahe der Strecke bekommen Kollision (Sturz bei Kontakt)
	auto NearTrack = [&Data](const FVector& P)
	{
		for (int32 i = 0; i < Data.Track.Num(); i += 3)
		{
			if (FVector::DistSquared2D(Data.Track[i], P) < FMath::Square(3500.f)) return true;
		}
		return false;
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

	TArray<FTransform> TN, TF, S1, S2, S3, B1, B2;
	for (const FKWTree& T : Data.Trees)
	{
		const float Sc = T.Scale;
		const FRotator Yaw(0.f, T.YawDeg, 0.f);
		const FVector P = T.Pos;
		if (InPodiumArea(P)) continue;
		const bool bNear = NearTrack(P);
		if (T.Kind == 0)
		{
			// Fichte ~ 20-30 m: Stamm + drei gestaffelte Kegel
			const float H = 2400.f * Sc;
			(bNear ? TN : TF).Add(FTransform(Yaw, P + FVector(0, 0, H * 0.25f), FVector(0.5f * Sc, 0.5f * Sc, H * 0.5f / 100.f)));
			S1.Add(FTransform(Yaw, P + FVector(0, 0, H * 0.36f), FVector(6.4f * Sc, 6.4f * Sc, H * 0.5f / 100.f)));
			S2.Add(FTransform(Yaw, P + FVector(0, 0, H * 0.58f), FVector(4.6f * Sc, 4.6f * Sc, H * 0.42f / 100.f)));
			S3.Add(FTransform(Yaw, P + FVector(0, 0, H * 0.8f), FVector(2.6f * Sc, 2.6f * Sc, H * 0.36f / 100.f)));
		}
		else
		{
			// Buche ~ 18-25 m: Stamm + zwei Kronenkugeln
			const float H = 2000.f * Sc;
			(bNear ? TN : TF).Add(FTransform(Yaw, P + FVector(0, 0, H * 0.3f), FVector(0.7f * Sc, 0.7f * Sc, H * 0.6f / 100.f)));
			B1.Add(FTransform(Yaw, P + FVector(0, 0, H * 0.68f), FVector(9.f * Sc, 8.f * Sc, 8.f * Sc)));
			B2.Add(FTransform(Yaw, P + FVector(250.f * Sc, -150.f * Sc, H * 0.82f), FVector(6.f * Sc, 6.f * Sc, 5.5f * Sc)));
		}
	}
	TrunkNear->AddInstances(TN, false);
	TrunkFar->AddInstances(TF, false);
	Spruce1->AddInstances(S1, false);
	Spruce2->AddInstances(S2, false);
	Spruce3->AddInstances(S3, false);
	Beech->AddInstances(B1, false);
	Beech2->AddInstances(B2, false);
	// Zuschauer stehen in AKWCrowd (animiert).
}
