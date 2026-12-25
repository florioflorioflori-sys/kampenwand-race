#include "KWGameMode.h"
#include "KWBike.h"
#include "KWTrack.h"
#include "KWGondolaLift.h"
#include "KWForest.h"
#include "KWCrowd.h"
#include "KWShapes.h"
#include "KWTerrain.h"
#include "KWSound.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "KWHUD.h"
#include "KWPlayerController.h"
#include "KWWorldData.h"
#include "KampenwandRace.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LightComponent.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	struct FRiderDef { const TCHAR* Name; FLinearColor Jersey; FLinearColor Pants; FLinearColor Bike; float Skill; };
	const FRiderDef Riders[] = {
		{ TEXT("Du"),             FLinearColor(0.85f, 0.08f, 0.05f), FLinearColor(0.04f, 0.04f, 0.05f), FLinearColor(0.92f, 0.92f, 0.94f), 1.0f },
		{ TEXT("Sepp Huber"),     FLinearColor(0.05f, 0.22f, 0.65f), FLinearColor(0.2f, 0.2f, 0.22f),   FLinearColor(0.08f, 0.08f, 0.09f), 1.05f },
		{ TEXT("Vroni Maier"),    FLinearColor(0.95f, 0.55f, 0.05f), FLinearColor(0.05f, 0.05f, 0.05f), FLinearColor(0.15f, 0.45f, 0.75f), 0.98f },
		{ TEXT("Maxl Gruber"),    FLinearColor(0.1f, 0.5f, 0.15f),   FLinearColor(0.3f, 0.22f, 0.12f),  FLinearColor(0.85f, 0.1f, 0.1f),   0.92f },
		{ TEXT("Resi Brandl"),    FLinearColor(0.75f, 0.15f, 0.55f), FLinearColor(0.08f, 0.08f, 0.12f), FLinearColor(0.95f, 0.8f, 0.1f),   0.95f },
		{ TEXT("Toni Kirchberger"), FLinearColor(0.9f, 0.9f, 0.9f),  FLinearColor(0.1f, 0.15f, 0.35f),  FLinearColor(0.2f, 0.6f, 0.25f),   1.1f  },
	};
	constexpr int32 NumRiders = UE_ARRAY_COUNT(Riders);
}

AKWGameMode::AKWGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AKWBike::StaticClass();
	PlayerControllerClass = AKWPlayerController::StaticClass();
	HUDClass = AKWHUD::StaticClass();
}

void AKWGameMode::EnsureWorld()
{
	if (bWorldBuilt) return;
	bWorldBuilt = true;

	const FKWWorldData& Data = FKWWorldData::Get();
	if (!Data.bLoaded)
	{
		WorldError = Data.Error;
		return;
	}

	if (!KWShapes::MeshesAvailable())
	{
		WorldError = TEXT("Content/KampenwandData/meshes.bin fehlt");
		return;
	}

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Gelaende: liegt im Level schon eine Landscape (Editor-Import), wird sie benutzt, sonst wird es jetzt gebaut
	bool bHasLandscape = false;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->GetClass()->GetName().Contains(TEXT("Landscape"))) { bHasLandscape = true; break; }
	}
	if (!bHasLandscape)
	{
		Terrain = GetWorld()->SpawnActor<AKWTerrain>(AKWTerrain::StaticClass(), FTransform::Identity, P);
		if (!Terrain->Build(Data))
		{
			WorldError = TEXT("Content/KampenwandData/heightmap_2017.r16 fehlt");
			return;
		}
	}
	Track = GetWorld()->SpawnActor<AKWTrack>(AKWTrack::StaticClass(), FTransform::Identity, P);
	Track->Build(Data);
	Gondola = GetWorld()->SpawnActor<AKWGondolaLift>(AKWGondolaLift::StaticClass(), FTransform::Identity, P);
	Gondola->Build(Data);
	Forest = GetWorld()->SpawnActor<AKWForest>(AKWForest::StaticClass(), FTransform::Identity, P);
	Forest->Build(Data);
	Crowd = GetWorld()->SpawnActor<AKWCrowd>(AKWCrowd::StaticClass(), FTransform::Identity, P);
	Crowd->Build(Data, Track);
	Sound = GetWorld()->SpawnActor<AKWSound>(AKWSound::StaticClass(), FTransform::Identity, P);
	SpawnEnvironmentIfMissing();
}

void AKWGameMode::SpawnEnvironmentIfMissing()
{
	UWorld* W = GetWorld();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (!TActorIterator<ADirectionalLight>(W))
	{
		// Nachmittagssonne aus Suedwest
		ADirectionalLight* Sun = W->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0, 0, 200000.f), FRotator(-34.f, -40.f, 0.f), P);
		if (UDirectionalLightComponent* DL = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			DL->SetMobility(EComponentMobility::Movable);
			DL->SetAtmosphereSunLight(true);
			DL->SetIntensity(10.f);
			DL->SetLightSourceAngle(0.6f);
		}
	}
	bool bHasAtmosphere = false;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		if (It->FindComponentByClass<USkyAtmosphereComponent>()) { bHasAtmosphere = true; break; }
	}
	if (!bHasAtmosphere)
	{
		W->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FTransform::Identity, P);
	}
	if (!TActorIterator<ASkyLight>(W))
	{
		ASkyLight* Sky = W->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0, 0, 100000.f), FRotator::ZeroRotator, P);
		if (USkyLightComponent* SL = Sky->GetLightComponent())
		{
			SL->SetMobility(EComponentMobility::Movable);
			SL->bRealTimeCapture = true;
			SL->MarkRenderStateDirty();
			SL->RecaptureSky();
		}
	}
	if (!TActorIterator<AExponentialHeightFog>(W))
	{
		AExponentialHeightFog* Fog = W->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector(0, 0, 0), FRotator::ZeroRotator, P);
		if (UExponentialHeightFogComponent* F = Fog->GetComponent())
		{
			F->SetFogDensity(0.012f);
			F->SetFogHeightFalloff(0.08f);
			F->SetVolumetricFog(true);
		}
	}
	bool bHasClouds = false;
	for (TActorIterator<AVolumetricCloud> It(W); It; ++It) { bHasClouds = true; break; }
	if (!bHasClouds)
	{
		W->SpawnActor<AVolumetricCloud>(AVolumetricCloud::StaticClass(), FTransform::Identity, P);
	}
}

FTransform AKWGameMode::GridTransform(int32 Slot, float& OutLane) const
{
	// 2 Reihen a 3 Fahrer, versetzt
	const int32 Row = Slot / 3, Col = Slot % 3;
	const float D = 9.f - Row * 4.f;
	OutLane = (Col - 1) * 1.3f;
	const FVector Dir = Track->GetDirectionAtM(D);
	const FVector Loc = Track->GetLocationAtM(D) + Track->GetRightAtM(D) * (OutLane * 100.f) + FVector(0, 0, 60.f);
	return FTransform(FRotationMatrix::MakeFromXZ(Dir, FVector::UpVector).Rotator(), Loc);
}

void AKWGameMode::RestartPlayer(AController* NewPlayer)
{
	EnsureWorld();
	if (!NewPlayer || !Track)
	{
		Super::RestartPlayer(NewPlayer);
		return;
	}
	float Lane = 0.f;
	const FTransform T = GridTransform(4, Lane);   // Spieler startet hinten in der Mitte
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AKWBike* Bike = GetWorld()->SpawnActor<AKWBike>(AKWBike::StaticClass(), T, P);
	const FRiderDef& R = Riders[0];
	Bike->SetupRider(R.Name, R.Jersey, R.Pants, R.Bike, false, 1.f, Lane);
	Bike->SetFrozen(true);
	NewPlayer->Possess(Bike);
	PlayerBike = Bike;
	Bikes.AddUnique(Bike);
}

void AKWGameMode::StartPlay()
{
	EnsureWorld();
	Super::StartPlay();

	if (Track && !bAISpawned)
	{
		bAISpawned = true;
		const int32 Slots[] = { 0, 1, 2, 3, 5 };
		for (int32 i = 1; i < NumRiders; ++i)
		{
			float Lane = 0.f;
			const FTransform T = GridTransform(Slots[i - 1], Lane);
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AKWBike* Bike = GetWorld()->SpawnActor<AKWBike>(AKWBike::StaticClass(), T, P);
			const FRiderDef& R = Riders[i];
			Bike->SetupRider(R.Name, R.Jersey, R.Pants, R.Bike, true, R.Skill, Lane);
			Bike->SetFrozen(true);
			Bikes.Add(Bike);
		}
	}
	if (!WorldError.IsEmpty())
	{
		UE_LOG(LogKampenwand, Error, TEXT("%s"), *WorldError);
	}
}

void AKWGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Track) return;

	if (IntroTime > 0.f)
	{
		IntroTime -= DeltaSeconds;
	}
	else if (Countdown > 0.f)
	{
		Countdown -= DeltaSeconds;
		if (Countdown <= 0.f)
		{
			for (AKWBike* B : Bikes) if (B) B->SetFrozen(false);
		}
	}
	else
	{
		RaceTime += DeltaSeconds;
	}

	if (bReplay)
	{
		TickReplay(DeltaSeconds);
		if (bCeremony) CeremonyTime += DeltaSeconds;
		return;
	}

	const float L = Track->GetLengthM();
	for (AKWBike* B : Bikes)
	{
		if (!B) continue;
		float Lat = 0.f;
		const float D = Track->GetDistanceM(B->GetActorLocation(), &Lat);
		// Fortschritt nur plausibel uebernehmen (kein Sprung durch Abkuerzen ueber Serpentinen)
		if (FMath::Abs(D - B->RaceDistanceM) < 60.f || B->RaceDistanceM < 1.f) B->RaceDistanceM = D;
		B->LateralOffsetM = Lat;
		if (B->FinishTime < 0.f && IsRaceRunning() && B->RaceDistanceM >= L - 3.f)
		{
			B->FinishTime = RaceTime;
		}
	}
	UpdateStandings();

	// Siegerehrung: sobald der Spieler im Ziel ist und die ersten Drei feststehen (spaetestens nach 8 s)
	if (PlayerBike && PlayerBike->FinishTime >= 0.f)
	{
		FinishedFor += DeltaSeconds;
		int32 NumFinished = 0;
		for (const AKWBike* B : Bikes) if (B && B->FinishTime >= 0.f) ++NumFinished;
		const bool bPodiumKnown = NumFinished >= FMath::Min(3, Bikes.Num());
		if (!bCeremony && ((bPodiumKnown && FinishedFor > 3.5f) || FinishedFor > 8.f))
		{
			StartCeremony();
		}
	}
	if (bCeremony) CeremonyTime += DeltaSeconds;

	// Aufzeichnen, bis der Spieler 2 s im Ziel ist; die Zusammenfassung laeuft einmal von selbst nach der Siegerehrung
	if (IsRaceRunning() && FinishedFor < 2.f)
	{
		RecordAccum += DeltaSeconds;
		if (RecordAccum >= 1.f / 30.f)
		{
			RecordAccum = FMath::Fmod(RecordAccum, 1.f / 30.f);
			RecordFrame();
		}
	}
	if (bCeremony && !bReplayShown && CeremonyTime > 12.f)
	{
		StartReplay();
	}
}

void AKWGameMode::RecordFrame()
{
	if (Recording.Num() != Bikes.Num()) Recording.SetNum(Bikes.Num());
	if (Recording.Num() > 0 && Recording[0].Num() > 30 * 60 * 20) return;   // hoechstens 20 Minuten
	for (int32 i = 0; i < Bikes.Num(); ++i)
	{
		FKWBikeSnapshot S;
		if (Bikes[i]) Bikes[i]->CaptureSnapshot(S);
		Recording[i].Add(S);
	}
}

void AKWGameMode::StartReplay()
{
	bReplayShown = true;
	const int32 Me = Bikes.IndexOfByKey(PlayerBike);
	if (!Track || Me == INDEX_NONE || !Recording.IsValidIndex(Me) || Recording[Me].Num() < 90) return;
	const TArray<FKWBikeSnapshot>& Rec = Recording[Me];
	const float L = Track->GetLengthM();
	const FKWWorldData& Data = FKWWorldData::Get();

	// 16 Kamerapositionen: alle Spruenge, der Rest gleichmaessig ueber die Strecke verteilt
	TArray<float> CamM;
	for (const FKWJump& J : Data.Jumps) CamM.Add(J.DistM + 6.f);
	const int32 Wanted = 16;
	for (int32 i = 0; CamM.Num() < Wanted && i < 64; ++i)
	{
		const float M = L * (0.03f + 0.94f * FMath::Frac(i * 0.618034f));
		bool bFree = true;
		for (float C : CamM) if (FMath::Abs(C - M) < 60.f) { bFree = false; break; }
		if (bFree) CamM.Add(M);
	}
	CamM.Sort();
	if (CamM.Num() > Wanted) CamM.SetNum(Wanted);

	Shots.Reset();
	int32 Frame = 0;
	for (int32 i = 0; i < CamM.Num(); ++i)
	{
		const float M = FMath::Clamp(CamM[i], 5.f, L - 5.f);
		while (Frame < Rec.Num() && Rec[Frame].DistM < M) ++Frame;
		if (Frame >= Rec.Num()) break;
		const float T = Frame / 30.f;
		const FVector C = Track->GetLocationAtM(M), Right = Track->GetRightAtM(M), Dir = Track->GetDirectionAtM(M);
		FKWShot S;
		S.T0 = FMath::Max(0.f, T - 1.7f);
		S.T1 = FMath::Min((Rec.Num() - 1) / 30.f, T + 1.5f);
		switch (i % 4)
		{
		case 0:  S.CamLoc = C + Right * 750.f + FVector(0, 0, 170.f); S.Fov = 55.f; break;               // tief am Streckenrand
		case 1:  S.CamLoc = C - Right * 420.f + FVector(0, 0, 950.f); S.Fov = 70.f; break;               // Kran von oben
		case 2:  S.CamLoc = C + Dir * 1700.f + Right * 160.f + FVector(0, 0, 150.f); S.Fov = 32.f; break; // Tele von vorn
		default: S.CamLoc = C - Right * 800.f - Dir * 500.f + FVector(0, 0, 260.f); S.Fov = 48.f; break;  // schraeg von hinten
		}
		Shots.Add(S);
	}
	if (Shots.Num() == 0) return;

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (!ReplayCam) ReplayCam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Shots[0].CamLoc, FRotator::ZeroRotator, P);
	if (!ReplayCam) return;
	ReplayCam->GetCameraComponent()->bConstrainAspectRatio = false;
	for (AKWBike* B : Bikes) if (B) B->SetReplayMode(true);
	bReplay = true;
	ReplayShot = 0;
	ReplayT = Shots[0].T0;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTarget(ReplayCam);
}

void AKWGameMode::TickReplay(float Dt)
{
	if (!Shots.IsValidIndex(ReplayShot) || !ReplayCam || !PlayerBike)
	{
		bReplay = false;
		return;
	}
	ReplayT += Dt;
	if (ReplayT >= Shots[ReplayShot].T1)
	{
		++ReplayShot;
		if (!Shots.IsValidIndex(ReplayShot))
		{
			// zurueck zur Siegerehrung
			bReplay = false;
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			{
				if (CeremonyCam) PC->SetViewTargetWithBlend(CeremonyCam, 1.f);
			}
			return;
		}
		ReplayT = Shots[ReplayShot].T0;
	}
	const float F = ReplayT * 30.f;
	for (int32 i = 0; i < Bikes.Num(); ++i)
	{
		if (!Bikes[i] || !Recording.IsValidIndex(i) || Recording[i].Num() < 2) continue;
		const int32 A = FMath::Clamp(FMath::FloorToInt(F), 0, Recording[i].Num() - 2);
		Bikes[i]->ApplySnapshot(Recording[i][A], Recording[i][A + 1], FMath::Clamp(F - A, 0.f, 1.f));
	}
	const FKWShot& S = Shots[ReplayShot];
	const FVector Target = PlayerBike->GetActorLocation() + FVector(0, 0, 60.f);
	ReplayCam->SetActorLocationAndRotation(S.CamLoc, (Target - S.CamLoc).Rotation());
	ReplayCam->GetCameraComponent()->SetFieldOfView(S.Fov);
}

void AKWGameMode::StartCeremony()
{
	bCeremony = true;
	if (!Crowd) return;
	TArray<AKWBike*> Sorted = Bikes;
	Sorted.RemoveAll([](const AKWBike* B) { return B == nullptr; });
	Sorted.Sort([](const AKWBike& A, const AKWBike& B) { return A.Place < B.Place; });
	if (Sorted.Num() > 3) Sorted.SetNum(3);

	FVector CamLoc;
	FRotator CamRot;
	Crowd->StartCeremony(Sorted, CamLoc, CamRot);

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CeremonyCam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), CamLoc, CamRot, P);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (CeremonyCam)
		{
			CeremonyCam->GetCameraComponent()->bConstrainAspectRatio = false;
			PC->SetViewTargetWithBlend(CeremonyCam, 2.f);
		}
	}
}

void AKWGameMode::UpdateStandings()
{
	TArray<AKWBike*> Sorted = Bikes;
	Sorted.RemoveAll([](const AKWBike* B) { return B == nullptr; });
	Sorted.Sort([](const AKWBike& A, const AKWBike& B)
	{
		const bool FA = A.FinishTime >= 0.f, FB = B.FinishTime >= 0.f;
		if (FA && FB) return A.FinishTime < B.FinishTime;
		if (FA != FB) return FA;
		return A.RaceDistanceM > B.RaceDistanceM;
	});
	for (int32 i = 0; i < Sorted.Num(); ++i) Sorted[i]->Place = i + 1;
}

void AKWGameMode::RestartRace()
{
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}
