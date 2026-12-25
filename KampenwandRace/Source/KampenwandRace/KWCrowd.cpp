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
	const FLinearColor ShirtColors[8] = {
		FLinearColor(0.75f, 0.06f, 0.05f), FLinearColor(0.05f, 0.2f, 0.6f), FLinearColor(0.85f, 0.6f, 0.06f),
		FLinearColor(0.07f, 0.35f, 0.12f), FLinearColor(0.85f, 0.85f, 0.85f), FLinearColor(0.75f, 0.12f, 0.35f),
		FLinearColor(0.04f, 0.42f, 0.48f), FLinearColor(0.2f, 0.08f, 0.35f) };
	const FLinearColor HairColors[4] = {
		FLinearColor(0.035f, 0.022f, 0.015f), FLinearColor(0.12f, 0.06f, 0.028f), FLinearColor(0.55f, 0.36f, 0.13f), FLinearColor(0.27f, 0.09f, 0.03f) };
	const FLinearColor UmbrellaColors[3] = { FLinearColor(0.7f, 0.05f, 0.08f), FLinearColor(0.08f, 0.2f, 0.7f), FLinearColor(0.1f, 0.45f, 0.18f) };
	const TCHAR* LowerMesh[4] = { TEXT("Lower_jeans"), TEXT("Lower_shorts"), TEXT("Lower_leder"), TEXT("Lower_dirndl") };
	const TCHAR* UpperMesh[4] = { TEXT("Upper_shirt"), TEXT("Upper_top"), TEXT("Upper_leder"), TEXT("Upper_dirndl") };
	const TCHAR* HeadMesh[4] = { TEXT("HeadM"), TEXT("HeadPony"), TEXT("HeadHat"), TEXT("HeadLong") };

	/** Ellbogen zwischen Schulter und Hand; Pole gibt an, wohin er zeigt. Zu weit entfernte Haende werden herangeholt. */
	FVector CrowdElbow(const FVector& Shoulder, FVector& Hand, double Upper, double Fore, const FVector& Pole)
	{
		FVector D = Hand - Shoulder;
		const double Dist = FMath::Clamp(D.Size(), FMath::Abs(Upper - Fore) + 1.0, Upper + Fore - 0.3);
		D = D.GetSafeNormal();
		Hand = Shoulder + D * Dist;
		const double Along = (Upper * Upper - Fore * Fore + Dist * Dist) / (2.0 * Dist);
		const double Out = FMath::Sqrt(FMath::Max(Upper * Upper - Along * Along, 0.0));
		return Shoulder + D * Along + (Pole - D * FVector::DotProduct(Pole, D)).GetSafeNormal() * Out;
	}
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
	C->SetCullDistances(0, 35000);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	All.Add(C);
	return C;
}

UInstancedStaticMeshComponent* AKWCrowd::Part(const TCHAR* MeshName, const FLinearColor& Color)
{
	const FString Key = FString::Printf(TEXT("%s_%s"), MeshName, *Color.ToFColor(true).ToHex());
	if (UInstancedStaticMeshComponent** Found = PartComps.Find(FName(*Key))) return *Found;
	UInstancedStaticMeshComponent* C = MakeISM(Key, KWShapes::Mesh(MeshName), Color);
	PartComps.Add(FName(*Key), C);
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
	P.Kind = (Seed + Seed / 8) % 4;      // gegen die Regenkleidung versetzt, damit alle Typen beides tragen
	P.ShirtColor = ShirtColors[(Seed * 5 + Seed / 8) % 8];
	P.HairColor = HairColors[(Seed / 4 + Seed) % 4];
	P.Gear = (Seed % 8 == 3) ? 2 : (Seed % 8 == 6 ? 1 : 0);      // jeder 8. Regenhaut, jeder 8. Regenschirm
	P.bPhone = (Seed % 5 == 2) && P.Gear != 1;
	return People.Add(P);
}

void AKWCrowd::Pose(FKWPerson& P, const FVector& Pos, float YawDeg, float PitchDeg, float Cheer, float InTime, bool bAdd)
{
	const bool bFemale = (P.Kind % 2) == 1;
	const float H = P.Height;
	const float Bob = (P.Kind == 1 || P.bAlwaysCheer) ? Cheer * FMath::Abs(FMath::Sin(InTime * 7.f + P.Phase)) * 10.f : 0.f;
	const FTransform Base(FRotator(PitchDeg, YawDeg, 0.f), Pos + FVector(0, 0, Bob));
	const FQuat Q = Base.GetRotation();
	auto L = [&](float X, float Y, float Z) { return Base.TransformPosition(FVector(X, Y, Z) * H); };
	const FVector Fwd = Q.GetForwardVector(), Up = Q.GetUpVector(), Right = Q.GetRightVector();

	// Teile kommen immer in derselben Reihenfolge: beim Aufbau anlegen, danach nur verschieben
	int32 Cursor = 0;
	auto Emit = [&](UInstancedStaticMeshComponent* C, const FTransform& T)
	{
		if (!C) return;
		if (bAdd)
		{
			FKWPerson::FPart NewPart;
			NewPart.Comp = C;
			NewPart.Index = C->AddInstance(T);
			P.Parts.Add(NewPart);
		}
		else if (P.Parts.IsValidIndex(Cursor))
		{
			P.Parts[Cursor].Comp->UpdateInstanceTransform(P.Parts[Cursor].Index, T, false, false, true);
		}
		++Cursor;
	};
	auto Place = [&](const TCHAR* Name, const FLinearColor& Color, const FTransform& T)
	{
		Emit(bAdd ? Part(Name, Color) : (P.Parts.IsValidIndex(Cursor) ? P.Parts[Cursor].Comp : nullptr), T);
	};

	const FTransform Body(Q, Pos + FVector(0, 0, Bob), FVector(H));
	Place(LowerMesh[P.Kind], P.Kind == 3 ? P.ShirtColor : FLinearColor::White, Body);
	Place(UpperMesh[P.Kind], P.ShirtColor, Body);

	// Kopf nickt beim Jubeln leicht und legt sich etwas zur Seite
	const FQuat HeadQ = Q * FQuat(FRotator(4.f * Cheer * FMath::Sin(InTime * 5.f + P.Phase), 0.f, 5.f * FMath::Sin(InTime * 0.8f + P.Phase)));
	Place(HeadMesh[P.Kind], P.HairColor, FTransform(HeadQ, L(0, 0, bFemale ? 165.f : 166.f), FVector(H)));

	const FLinearColor Sleeve = P.Kind == 3 ? FLinearColor(0.85f, 0.85f, 0.83f) : P.ShirtColor;
	const float Thick = H * (bFemale ? 0.8f : 1.f);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Wave = FMath::Sin(InTime * 9.f + P.Phase + Side);
		const FVector Shoulder = L(-2, Side * (bFemale ? 14.5f : 18.5f), 140);
		// Haltung: Arme haengen -> Klatschen vor der Brust -> Arme hoch
		const float ToClap = FMath::Clamp(Cheer * 2.f, 0.f, 1.f), ToUp = FMath::Clamp(Cheer * 2.f - 1.f, 0.f, 1.f);
		const float Clap = FMath::Abs(FMath::Sin(InTime * 8.f + P.Phase));
		const FVector WristClap = L(31.f, Side * (5.f + 9.f * Clap), 124.f), WristUp = L(10, Side * (30.f + 8.f * Wave), 187.f + 5.f * Wave);
		const FVector PoleClap = Right * (Side * 0.7f) - Up;
		FVector Wrist = FMath::Lerp(FMath::Lerp(L(5, Side * 23.f, 89.f), WristClap, ToClap), WristUp, ToUp);
		FVector Pole = FMath::Lerp(FMath::Lerp(-Fwd + Right * (Side * 0.4f), PoleClap, ToClap), Right * Side - Up * 0.3f + Fwd * 0.3f, ToUp);
		if (Side > 0 && P.bPhone) { Wrist = L(31, 9, 142); Pole = Right - Up; }           // filmt
		if (Side < 0 && P.Gear == 1) { Wrist = L(22, -19, 118); Pole = -Up - Right * 0.5f; }  // haelt den Schirm
		const FVector Elb = CrowdElbow(Shoulder, Wrist, 28.0 * H, 24.0 * H, Pole);
		Place(TEXT("UpperArm"), Sleeve, KWShapes::Limb(Shoulder, Elb, 28.f, Fwd, Thick));
		Place(TEXT("ForeArm"), FLinearColor::White, KWShapes::Limb(Elb, Wrist, 24.f, Fwd, Thick));
	}

	if (P.Gear == 1)
	{
		Place(TEXT("Umbrella"), UmbrellaColors[FMath::FloorToInt(P.Phase) % 3], FTransform(Q, L(23, -19, 200), FVector(H)));
		Emit(Sticks, KWShapes::Between(L(23, -19, 112), L(23, -19, 222), 1.f));
	}
	else if (P.Gear == 2)
	{
		Place(TEXT("Poncho"), FLinearColor(0.85f, 0.62f, 0.04f), Body);
	}
	if (P.bPhone)
	{
		Emit(Phones, FTransform(Q, L(35, 8, 157), FVector(0.012f, 0.075f, 0.15f)));
	}
	P.bPosed = true;
}

void AKWCrowd::Build(const FKWWorldData& Data, AKWTrack* InTrack)
{
	Track = InTrack;

	Sticks = MakeISM(TEXT("Sticks"), KWShapes::Cylinder(), FLinearColor(0.05f, 0.05f, 0.05f));
	Phones = MakeISM(TEXT("Phones"), KWShapes::Cube(), FLinearColor(0.02f, 0.02f, 0.03f));
	Props = MakeISM(TEXT("Props"), KWShapes::Cube(), FLinearColor(0.85f, 0.85f, 0.88f));
	PropsDark = MakeISM(TEXT("PropsDark"), KWShapes::Cylinder(), FLinearColor(0.04f, 0.04f, 0.05f));

	// --- Zuschauer aus world.json, Anzahl verdoppelt (jeder bringt eine Begleitung mit) ---
	int32 Seed = 0;
	for (const FKWSpectator& S : Data.Spectators)
	{
		AddPerson(GroundAt(S.Pos), S.YawDeg, Seed++);      // Hoehe vom tatsaechlichen Gelaende, sonst steckt mancher im Hang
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
		const FVector Pos = PodiumC + Side * Offs[i] + Up * Heights[i];
		const int32 Idx = AddPerson(Pos, Rot.Yaw, 1000 + i);
		FKWPerson& P = People[Idx];
		P.Kind = (B->RiderName.StartsWith(TEXT("Vroni")) || B->RiderName.StartsWith(TEXT("Resi"))) ? 1 : 0;
		P.ShirtColor = B->GetJerseyColor();
		P.Gear = 0;
		P.bPhone = false;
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
