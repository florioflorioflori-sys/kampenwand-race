#include "KWCrowd.h"
#include "KWWorldData.h"
#include "KWShapes.h"
#include "KWTrack.h"
#include "KWBike.h"
#include "KWGameMode.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr int32 SlotLegs = 0, SlotShirt = 1, SlotHead = 2, SlotTop = 3, SlotGear = 4, SlotStick = 5, SlotPhone = 6;
	constexpr int32 NumBaseShirts = 8;
}

AKWCrowd::AKWCrowd()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UInstancedStaticMeshComponent* AKWCrowd::MakeISM(const FString& Name, UStaticMesh* Mesh, const FLinearColor& Color)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, FName(*Name));
	C->SetStaticMesh(Mesh);
	C->SetMaterial(0, KWShapes::Color(this, Color));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCullDistances(0, 45000);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	All.Add(C);
	return C;
}

UTextRenderComponent* AKWCrowd::MakeText(const FString& S, const FVector& Loc, const FRotator& Rot, float Size, const FColor& Color)
{
	UTextRenderComponent* T = NewObject<UTextRenderComponent>(this);
	T->SetupAttachment(RootComponent);
	T->RegisterComponent();
	T->SetText(FText::FromString(S));
	T->SetHorizontalAlignment(EHTA_Center);
	T->SetVerticalAlignment(EVRTA_TextCenter);
	T->SetWorldSize(Size);
	T->SetTextRenderColor(Color);
	T->SetWorldLocationAndRotation(Loc, Rot);
	Texts.Add(T);
	return T;
}

FVector AKWCrowd::GroundAt(const FVector& P) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KWCrowdGround), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 3000.f), P - FVector(0, 0, 3000.f), ECC_Visibility, Params))
	{
		return Hit.ImpactPoint;
	}
	return P;
}

int32 AKWCrowd::AddPerson(const FVector& Pos, float YawDeg, int32 Seed)
{
	FKWPerson P;
	P.Home = Pos;
	P.Out = Pos;
	P.HomeYaw = YawDeg;
	P.Yaw = YawDeg;
	P.Height = 0.9f + 0.14f * ((Seed * 37) % 10) / 10.f;
	P.Phase = Seed * 1.7f;
	P.Shirt = Seed % NumBaseShirts;
	P.Gear = (Seed % 8 == 3) ? 2 : (Seed % 8 == 6 ? 1 : 0);      // jeder 8. Regenhaut, jeder 8. Regenschirm
	P.bPhone = (Seed % 5 == 2) && P.Gear != 1;
	P.bHat = (Seed % 4 == 1);
	return People.Add(P);
}

void AKWCrowd::Emit(UInstancedStaticMeshComponent* C, int32& Idx, int32 Offset, const FTransform& T, bool bAdd)
{
	if (!C) return;
	if (bAdd)
	{
		const int32 N = C->AddInstance(T);
		if (Offset == 0) Idx = N;
	}
	else if (Idx >= 0)
	{
		C->UpdateInstanceTransform(Idx + Offset, T, false, false, true);
	}
}

void AKWCrowd::Pose(FKWPerson& P, const FVector& Pos, float YawDeg, float PitchDeg, float Cheer, float InTime, bool bAdd)
{
	const float H = P.Height;
	const float Bob = (P.Shirt % 3 == 0 || P.bAlwaysCheer) ? Cheer * FMath::Abs(FMath::Sin(InTime * 7.f + P.Phase)) * 10.f : 0.f;
	const FTransform Base(FRotator(PitchDeg, YawDeg, 0.f), Pos + FVector(0, 0, Bob));
	const FQuat Q = Base.GetRotation();
	auto L = [&](float X, float Y, float Z) { return Base.TransformPosition(FVector(X, Y, Z) * H); };

	Emit(Legs, P.Idx[SlotLegs], 0, KWShapes::Between(L(0, -9, 0), L(0, -9, 90), 6.5f), bAdd);
	Emit(Legs, P.Idx[SlotLegs], 1, KWShapes::Between(L(0, 9, 0), L(0, 9, 90), 6.5f), bAdd);

	UInstancedStaticMeshComponent* Sh = Shirts.IsValidIndex(P.Shirt) ? Shirts[P.Shirt] : Shirts[0];
	Emit(Sh, P.Idx[SlotShirt], 0, KWShapes::Between(L(0, 0, 85), L(0, 0, 150), 17.f, 13.f), bAdd);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Wave = FMath::Sin(InTime * 9.f + P.Phase + Side);
		const FVector Sh0 = L(0, Side * 20.f, 145);
		FVector Hand = FMath::Lerp(L(5, Side * 24.f, 95), L(10, Side * (30.f + 8.f * Wave), 198.f + 6.f * Wave), Cheer);
		if (Side > 0 && P.bPhone) Hand = L(30, 10, 152);          // filmt
		if (Side < 0 && P.Gear == 1) Hand = L(15, -22, 125);      // haelt den Schirm
		Emit(Sh, P.Idx[SlotShirt], Side < 0 ? 1 : 2, KWShapes::Between(Sh0, Hand, 4.5f), bAdd);
	}

	Emit(Heads, P.Idx[SlotHead], 0, FTransform(Q, L(0, 0, 165), FVector(0.22f * H)), bAdd);
	if (P.bHat)
	{
		Emit(Hats, P.Idx[SlotTop], 0, KWShapes::Between(L(0, 0, 172), L(0, 0, 182), 13.f), bAdd);
	}
	else
	{
		Emit(Hair, P.Idx[SlotTop], 0, FTransform(Q, L(-3, 0, 168), FVector(0.235f * H)), bAdd);
	}

	if (P.Gear == 1 && Umbrellas.Num() > 0)
	{
		Emit(Umbrellas[P.Shirt % Umbrellas.Num()], P.Idx[SlotGear], 0, FTransform(Q, L(15, -22, 226), FVector(1.4f * H, 1.4f * H, 0.3f * H)), bAdd);
		Emit(Sticks, P.Idx[SlotStick], 0, KWShapes::Between(L(15, -22, 120), L(15, -22, 218), 1.2f), bAdd);
	}
	else if (P.Gear == 2)
	{
		Emit(Ponchos, P.Idx[SlotGear], 0, FTransform(Q, L(0, 0, 118), FVector(0.8f * H, 0.8f * H, 0.95f * H)), bAdd);
	}
	if (P.bPhone)
	{
		Emit(Phones, P.Idx[SlotPhone], 0, FTransform(Q, L(33, 10, 154), FVector(0.015f, 0.08f, 0.15f)), bAdd);
	}
	P.bPosed = true;
}

void AKWCrowd::Build(const FKWWorldData& Data, AKWTrack* InTrack)
{
	Track = InTrack;

	const FLinearColor ShirtColors[NumBaseShirts] = {
		FLinearColor(0.75f, 0.06f, 0.05f), FLinearColor(0.05f, 0.2f, 0.6f), FLinearColor(0.85f, 0.75f, 0.1f),
		FLinearColor(0.1f, 0.45f, 0.15f), FLinearColor(0.9f, 0.9f, 0.9f), FLinearColor(0.8f, 0.25f, 0.5f),
		FLinearColor(0.05f, 0.5f, 0.55f), FLinearColor(0.35f, 0.2f, 0.1f) };
	for (int32 i = 0; i < NumBaseShirts; ++i)
	{
		Shirts.Add(MakeISM(FString::Printf(TEXT("Shirt%d"), i), KWShapes::Cylinder(), ShirtColors[i]));
	}
	Legs = MakeISM(TEXT("Legs"), KWShapes::Cylinder(), FLinearColor(0.12f, 0.1f, 0.08f));
	Heads = MakeISM(TEXT("Heads"), KWShapes::Sphere(), FLinearColor(0.72f, 0.5f, 0.38f));
	Hair = MakeISM(TEXT("Hair"), KWShapes::Sphere(), FLinearColor(0.1f, 0.06f, 0.03f));
	Hats = MakeISM(TEXT("Hats"), KWShapes::Cylinder(), FLinearColor(0.15f, 0.25f, 0.12f));
	Sticks = MakeISM(TEXT("Sticks"), KWShapes::Cylinder(), FLinearColor(0.05f, 0.05f, 0.05f));
	Phones = MakeISM(TEXT("Phones"), KWShapes::Cube(), FLinearColor(0.02f, 0.02f, 0.03f));
	Ponchos = MakeISM(TEXT("Ponchos"), KWShapes::Cone(), FLinearColor(0.9f, 0.8f, 0.1f));
	Umbrellas.Add(MakeISM(TEXT("UmbrellaRed"), KWShapes::Cone(), FLinearColor(0.7f, 0.05f, 0.08f)));
	Umbrellas.Add(MakeISM(TEXT("UmbrellaBlue"), KWShapes::Cone(), FLinearColor(0.08f, 0.2f, 0.7f)));
	Umbrellas.Add(MakeISM(TEXT("UmbrellaGreen"), KWShapes::Cone(), FLinearColor(0.1f, 0.5f, 0.2f)));
	Props = MakeISM(TEXT("Props"), KWShapes::Cube(), FLinearColor(0.85f, 0.85f, 0.88f));
	PropsDark = MakeISM(TEXT("PropsDark"), KWShapes::Cylinder(), FLinearColor(0.04f, 0.04f, 0.05f));

	// --- Zuschauer aus world.json, Anzahl verdoppelt (jeder bringt eine Begleitung mit) ---
	int32 Seed = 0;
	for (const FKWSpectator& S : Data.Spectators)
	{
		AddPerson(S.Pos, S.YawDeg, Seed++);
		const FRotator R(0.f, S.YawDeg, 0.f);
		const FVector Fwd = R.RotateVector(FVector::ForwardVector), Right = R.RotateVector(FVector::RightVector);
		const FVector P2 = S.Pos + Right * ((Seed % 2 ? 1.f : -1.f) * (95.f + (Seed * 13) % 50)) - Fwd * (40.f + (Seed * 7) % 60);
		const float Yaw2 = S.YawDeg + ((Seed * 11) % 30) - 15.f;
		AddPerson(GroundAt(P2), Yaw2, Seed);
		++Seed;
	}

	// --- Filmer auf der Fahrbahn: springen erst im letzten Moment weg, jeder auf seine Art ---
	if (Track)
	{
		const float L = Track->GetLengthM();
		int32 i = 0;
		for (float D = 140.f; D < L - 120.f; D += 190.f + (i * 53) % 90, ++i)
		{
			bool bNearJump = false;
			for (const FKWJump& J : Data.Jumps) if (FMath::Abs(J.DistM - D) < 28.f) { bNearJump = true; break; }
			if (bNearJump) continue;
			const float Side = (i % 2) ? 1.f : -1.f;
			const FVector C = Track->GetLocationAtM(D), Right = Track->GetRightAtM(D), Dir = Track->GetDirectionAtM(D);
			const int32 Idx = AddPerson(GroundAt(C + Right * (Side * 120.f)), (-Dir).Rotation().Yaw, Seed++);
			FKWPerson& P = People[Idx];
			P.Out = GroundAt(C + Right * (Side * 470.f));
			P.bFilmer = true;
			P.bPhone = true;
			P.Gear = 0;
			P.Style = i % 3;
			P.TrackM = D;
		}
	}

	BuildFinishArea();
	BuildChamois(Data);

	for (FKWPerson& P : People)
	{
		Pose(P, P.Home, P.HomeYaw, 0.f, 0.f, 0.f, true);
	}
}

void AKWCrowd::BuildFinishArea()
{
	if (!Track) return;
	const float L = Track->GetLengthM();
	const FVector F = Track->GetLocationAtM(L);
	FVector Dir = Track->GetDirectionAtM(L);
	Dir = FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal();
	const FVector Right = Track->GetRightAtM(L);
	const FVector Up = FVector::UpVector;

	// Podest im Auslauf hinter dem Ziel, Blick zur Strecke
	PodiumC = GroundAt(F + Dir * 1500.f + Right * 800.f);
	PodiumFace = -Right;
	const FVector Side = FVector::CrossProduct(Up, PodiumFace).GetSafeNormal();
	const FRotator Rot = FRotationMatrix::MakeFromXZ(PodiumFace, Up).Rotator();
	const float Heights[3] = { 90.f, 60.f, 40.f };
	const float Offs[3] = { 0.f, -130.f, 130.f };
	const TCHAR* Numbers[3] = { TEXT("1"), TEXT("2"), TEXT("3") };
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector C = PodiumC + Side * Offs[i];
		Props->AddInstance(FTransform(Rot, C + Up * (Heights[i] * 0.5f), FVector(1.2f, 1.28f, Heights[i] / 100.f)));
		MakeText(Numbers[i], C + PodiumFace * 62.f + Up * (Heights[i] * 0.5f), Rot, 34.f, FColor(20, 20, 30));
	}
	// Rueckwand mit Spielname
	const FVector Wall = PodiumC - PodiumFace * 160.f;
	PropsDark->AddInstance(KWShapes::Between(Wall - Side * 340.f - Up * 20.f, Wall - Side * 340.f + Up * 520.f, 5.f));
	PropsDark->AddInstance(KWShapes::Between(Wall + Side * 340.f - Up * 20.f, Wall + Side * 340.f + Up * 520.f, 5.f));
	UInstancedStaticMeshComponent* WallISM = MakeISM(TEXT("PodiumWall"), KWShapes::Cube(), FLinearColor(0.03f, 0.1f, 0.3f));
	WallISM->AddInstance(FTransform(Rot, Wall + Up * 300.f, FVector(0.06f, 6.8f, 4.2f)));
	MakeText(TEXT("DOWNHILL KAMPENWAND"), Wall + PodiumFace * 5.f + Up * 470.f, Rot, 48.f, FColor::White);
	MakeText(TEXT("OISCHI PRODUCTION"), Wall + PodiumFace * 5.f + Up * 420.f, Rot, 30.f, FColor(255, 215, 60));
	MakeText(TEXT("SIEGEREHRUNG"), Wall + PodiumFace * 5.f + Up * 383.f, Rot, 24.f, FColor::White);

	// Reporter mit Kamera auf Stativ direkt hinter der Ziellinie
	const FVector RepPos = GroundAt(F + Dir * 450.f - Right * 520.f);
	const float RepYaw = (F - RepPos).Rotation().Yaw;
	const int32 Rep = AddPerson(RepPos, RepYaw, 4);
	People[Rep].bPhone = false;
	People[Rep].Gear = 0;
	const FVector ToLine = FRotator(0.f, RepYaw, 0.f).RotateVector(FVector::ForwardVector);
	const FVector Tri = RepPos + ToLine * 70.f;
	const FVector Top = Tri + Up * 150.f;
	for (int32 k = 0; k < 3; ++k)
	{
		const FVector Foot = Tri + FRotator(0.f, k * 120.f, 0.f).RotateVector(FVector(45.f, 0.f, 0.f));
		PropsDark->AddInstance(KWShapes::Between(Foot, Top, 1.6f));
	}
	UInstancedStaticMeshComponent* CamISM = MakeISM(TEXT("TvCamera"), KWShapes::Cube(), FLinearColor(0.05f, 0.05f, 0.06f));
	const FRotator CamRot(0.f, RepYaw, 0.f);
	CamISM->AddInstance(FTransform(CamRot, Top + Up * 12.f, FVector(0.5f, 0.18f, 0.22f)));
	CamISM->AddInstance(FTransform(CamRot, Top + Up * 12.f + ToLine * 32.f, FVector(0.2f, 0.12f, 0.12f)));

	// Betreuer am Zielauslauf
	for (int32 k = 0; k < 6; ++k)
	{
		const FVector P = GroundAt(F + Dir * (260.f + k * 140.f) + Right * (k % 2 ? 520.f : -560.f));
		const int32 Idx = AddPerson(P, (F + Dir * (260.f + k * 140.f) - P).Rotation().Yaw, 40 + k);
		People[Idx].Gear = 0;
	}
}

void AKWCrowd::BuildChamois(const FKWWorldData& Data)
{
	if (!Track) return;
	UInstancedStaticMeshComponent* Body = MakeISM(TEXT("ChamoisBody"), KWShapes::Cube(), FLinearColor(0.3f, 0.2f, 0.11f));
	Body->SetCullDistances(0, 90000);
	const float L = Track->GetLengthM();
	int32 i = 0;
	// Gaemsen nur im felsigen oberen Teil und nur dort, wo keine Zuschauer stehen
	for (float D = L * 0.04f; D < L * 0.45f; D += 95.f, ++i)
	{
		const float Side = (i % 2) ? 1.f : -1.f;
		const FVector P0 = Track->GetLocationAtM(D) + Track->GetRightAtM(D) * (Side * (2800.f + (i * 977) % 3500));
		bool bCrowded = false;
		for (const FKWPerson& S : People)
		{
			if (FVector::DistSquared2D(S.Home, P0) < FMath::Square(6000.f)) { bCrowded = true; break; }
		}
		if (bCrowded) continue;
		const FVector P = GroundAt(P0);
		const FRotator R(0.f, (float)((i * 73) % 360), 0.f);
		const FTransform Base(R, P);
		auto W = [&](float X, float Y, float Z) { return Base.TransformPosition(FVector(X, Y, Z)); };
		Body->AddInstance(FTransform(R, W(0, 0, 72), FVector(0.95f, 0.34f, 0.42f)));
		Body->AddInstance(FTransform(R.Quaternion() * FQuat(FRotator(50.f, 0, 0)), W(52, 0, 98), FVector(0.4f, 0.16f, 0.18f)));   // Hals
		Body->AddInstance(FTransform(R, W(70, 0, 118), FVector(0.3f, 0.15f, 0.17f)));                                           // Kopf
		for (int32 Lx = -1; Lx <= 1; Lx += 2) for (int32 Ly = -1; Ly <= 1; Ly += 2)
		{
			PropsDark->AddInstance(KWShapes::Between(W(Lx * 36.f, Ly * 11.f, 0), W(Lx * 36.f, Ly * 11.f, 55), 3.2f));
		}
		for (int32 Ly = -1; Ly <= 1; Ly += 2)
		{
			PropsDark->AddInstance(KWShapes::Between(W(66, Ly * 4.f, 126), W(58, Ly * 6.f, 148), 1.3f));   // Krucken
		}
	}
}

void AKWCrowd::StartCeremony(const TArray<AKWBike*>& Top3, FVector& OutCamLoc, FRotator& OutCamRot)
{
	const FVector Up = FVector::UpVector;
	OutCamLoc = PodiumC + PodiumFace * 780.f + Up * 210.f;
	OutCamRot = (PodiumC + Up * 150.f - OutCamLoc).Rotation();
	if (bCeremony) return;
	bCeremony = true;

	const FVector Side = FVector::CrossProduct(Up, PodiumFace).GetSafeNormal();
	const FRotator Rot = FRotationMatrix::MakeFromXZ(PodiumFace, Up).Rotator();
	const float Heights[3] = { 90.f, 60.f, 40.f };
	const float Offs[3] = { 0.f, -130.f, 130.f };
	for (int32 i = 0; i < 3 && i < Top3.Num(); ++i)
	{
		const AKWBike* B = Top3[i];
		if (!B) continue;
		Shirts.Add(MakeISM(FString::Printf(TEXT("Winner%d"), i), KWShapes::Cylinder(), B->GetJerseyColor()));
		const FVector Pos = PodiumC + Side * Offs[i] + Up * Heights[i];
		const int32 Idx = AddPerson(Pos, Rot.Yaw, 1000 + i);
		FKWPerson& P = People[Idx];
		P.Shirt = Shirts.Num() - 1;
		P.Gear = 0;
		P.bPhone = false;
		P.bHat = false;
		P.bAlwaysCheer = true;
		P.Cheer = 1.f;
		Pose(P, P.Home, P.HomeYaw, 0.f, 1.f, Time, true);
		MakeText(B->RiderName, Pos + Up * 225.f, Rot, 26.f, i == 0 ? FColor(255, 215, 60) : FColor::White);
	}
}

void AKWCrowd::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;

	const AKWGameMode* GM = GetWorld()->GetAuthGameMode<AKWGameMode>();
	if (!GM) return;
	const TArray<AKWBike*>& Bikes = GM->GetBikes();
	const AKWBike* Me = GM->GetPlayerBike();
	const FVector View = Me ? Me->GetActorLocation() : FVector::ZeroVector;

	float CheerSum = 0.f;
	bool bAnyChanged = false;
	for (FKWPerson& P : People)
	{
		if (!P.bAlwaysCheer && FVector::DistSquared(P.Home, View) > FMath::Square(20000.f)) continue;

		// naechster Fahrer
		const AKWBike* Near = nullptr;
		float NearD = 1e9f;
		for (const AKWBike* B : Bikes)
		{
			if (!B) continue;
			const float D = FVector::Dist(B->GetActorLocation(), P.Home);
			if (D < NearD) { NearD = D; Near = B; }
		}

		const float CheerTarget = P.bAlwaysCheer ? 1.f : FMath::Clamp(1.f - (NearD - 600.f) / 3500.f, 0.f, 1.f);
		float YawTarget = P.HomeYaw;
		if (!P.bAlwaysCheer && Near && NearD < 7000.f)
		{
			YawTarget = (Near->GetActorLocation() - P.Home).Rotation().Yaw;   // Aufmerksamkeit auf den Fahrer
		}

		FVector Pos = P.Home;
		float Pitch = 0.f;
		bool bMoving = false;
		if (P.bFilmer)
		{
			bool bThreat = false, bNearAny = false;
			for (const AKWBike* B : Bikes)
			{
				if (!B) continue;
				const float Ahead = P.TrackM - B->RaceDistanceM;
				const float V = B->GetSpeedKmh() / 3.6f;
				if (Ahead > -4.f && Ahead < 10.f + 1.2f * V && V > 1.5f) bThreat = true;
				if (FMath::Abs(Ahead) < 45.f) bNearAny = true;
			}
			if (bThreat) P.bFleeing = true;
			if (P.bFleeing)
			{
				P.Jump = FMath::Min(1.f, P.Jump + DeltaSeconds / (P.Style == 2 ? 0.75f : 0.5f));
				P.SafeTimer = bNearAny ? 0.f : P.SafeTimer + DeltaSeconds;
				if (P.Jump >= 1.f && P.SafeTimer > 5.f) P.bFleeing = false;
			}
			else
			{
				P.Jump = FMath::Max(0.f, P.Jump - DeltaSeconds / 2.5f);
			}
			const float J = P.Jump;
			Pos = FMath::Lerp(P.Home, P.Out, FMath::SmoothStep(0.f, 1.f, J));
			bMoving = J > 0.f && J < 1.f;
			if (P.bFleeing && J < 1.f)
			{
				const float Arc = FMath::Sin(PI * J);
				const FVector Away = P.Out - P.Home;
				if (P.Style == 0)      { Pos.Z += Arc * 70.f; YawTarget = Away.Rotation().Yaw; }                       // Hupfer zur Seite
				else if (P.Style == 1) { Pos.Z += Arc * 45.f; Pitch = -65.f * Arc; YawTarget = Away.Rotation().Yaw; }  // Hechtsprung
				else                   { Pos.Z += Arc * 12.f; Pitch = 25.f * Arc; YawTarget = (-Away).Rotation().Yaw; } // stolpert rueckwaerts
			}
		}

		const float YawDelta = FMath::FindDeltaAngleDegrees(P.Yaw, YawTarget);
		const bool bIdle = P.Cheer < 0.01f && CheerTarget < 0.01f && FMath::Abs(YawDelta) < 0.5f && !bMoving;
		if (bIdle && P.bPosed) continue;

		P.Cheer = FMath::FInterpTo(P.Cheer, CheerTarget, DeltaSeconds, 4.f);
		P.Yaw += YawDelta * FMath::Min(1.f, DeltaSeconds * (bMoving ? 14.f : 5.f));
		Pose(P, Pos, P.Yaw, Pitch, P.Cheer, Time, false);
		bAnyChanged = true;

		if (!P.bAlwaysCheer)
		{
			CheerSum += P.Cheer * FMath::Clamp(1.f - FVector::Dist(P.Home, View) / 6000.f, 0.f, 1.f);
		}
	}
	CheerLevel = FMath::FInterpTo(CheerLevel, FMath::Clamp(CheerSum / 6.f + (bCeremony ? 0.7f : 0.f), 0.f, 1.f), DeltaSeconds, 3.f);

	if (bAnyChanged)
	{
		for (UInstancedStaticMeshComponent* C : All)
		{
			if (C) C->MarkRenderStateDirty();
		}
	}
}
