#include "KWShapes.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SceneComponent.h"
#include "KampenwandRace.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	UStaticMesh* LoadMesh(const TCHAR* Path)
	{
		return LoadObject<UStaticMesh>(nullptr, Path);
	}
}

namespace
{
	struct FKWMeshData
	{
		TArray<FVector3f> Pos, Nrm;
		TArray<FColor> Col;
		TArray<uint32> Idx;
	};

	/** Liest meshes.bin einmal ein (Format siehe Tools/make_ue_meshes.py). */
	const TMap<FName, FKWMeshData>& MeshLibrary()
	{
		static TMap<FName, FKWMeshData> Lib;
		static bool bTried = false;
		if (bTried) return Lib;
		bTried = true;

		const FString Path = FPaths::ProjectContentDir() / TEXT("KampenwandData/meshes.bin");
		TArray<uint8> Raw;
		if (!FFileHelper::LoadFileToArray(Raw, *Path) || Raw.Num() < 8 || FMemory::Memcmp(Raw.GetData(), "KWM1", 4) != 0)
		{
			UE_LOG(LogKampenwand, Error, TEXT("Modelle fehlen oder sind beschaedigt: %s"), *Path);
			return Lib;
		}
		int64 At = 4;
		bool bOk = true;
		auto Read = [&](void* Dst, int64 Bytes)
		{
			if (!bOk || Bytes < 0 || At + Bytes > Raw.Num()) { bOk = false; return; }
			FMemory::Memcpy(Dst, Raw.GetData() + At, Bytes);
			At += Bytes;
		};
		uint32 Count = 0;
		Read(&Count, 4);
		for (uint32 m = 0; m < Count && bOk; ++m)
		{
			uint32 Len = 0, NV = 0, NT = 0;
			ANSICHAR Name[64] = {};
			Read(&Len, 4);
			if (Len >= 64) { bOk = false; break; }
			Read(Name, Len);
			Read(&NV, 4);
			Read(&NT, 4);
			if (!bOk || NV > 1000000u || NT > 1000000u) { bOk = false; break; }
			FKWMeshData D;
			D.Pos.SetNumUninitialized(NV);
			D.Nrm.SetNumUninitialized(NV);
			D.Idx.SetNumUninitialized(NT * 3);
			TArray<uint8> Rgba;
			Rgba.SetNumUninitialized(NV * 4);
			Read(D.Pos.GetData(), (int64)NV * 12);
			Read(D.Nrm.GetData(), (int64)NV * 12);
			Read(Rgba.GetData(), (int64)NV * 4);
			Read(D.Idx.GetData(), (int64)NT * 12);
			for (uint32 I : D.Idx) if (I >= NV) { bOk = false; break; }
			if (!bOk) break;
			D.Col.Reserve(NV);
			for (uint32 i = 0; i < NV; ++i) D.Col.Add(FColor(Rgba[i * 4], Rgba[i * 4 + 1], Rgba[i * 4 + 2], Rgba[i * 4 + 3]));
			Lib.Add(FName(ANSI_TO_TCHAR(Name)), MoveTemp(D));
		}
		if (!bOk)
		{
			UE_LOG(LogKampenwand, Error, TEXT("Modelle sind unvollstaendig: %s"), *Path);
			Lib.Reset();
		}
		return Lib;
	}

	UStaticMesh* BuildMesh(const FKWMeshData& D)
	{
		FMeshDescription Desc;
		FStaticMeshAttributes Attr(Desc);
		Attr.Register();
		TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attr.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attr.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector4f> Colors = Attr.GetVertexInstanceColors();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();

		const int32 NV = D.Pos.Num(), NT = D.Idx.Num() / 3;
		Desc.ReserveNewVertices(NV);
		Desc.ReserveNewVertexInstances(NV);
		Desc.ReserveNewTriangles(NT);
		const FPolygonGroupID Group = Desc.CreatePolygonGroup();
		Attr.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Main");

		TArray<FVertexInstanceID> Inst;
		Inst.Reserve(NV);
		for (int32 i = 0; i < NV; ++i)
		{
			const FVertexID Vert = Desc.CreateVertex();
			Positions[Vert] = D.Pos[i];
			const FVertexInstanceID VI = Desc.CreateVertexInstance(Vert);
			const FVector3f N = D.Nrm[i];
			const FVector3f Side = FMath::Abs(N.Z) < 0.9f ? FVector3f(0.f, 0.f, 1.f) : FVector3f(1.f, 0.f, 0.f);
			Normals[VI] = N;
			Tangents[VI] = FVector3f::CrossProduct(Side, N).GetSafeNormal();
			Signs[VI] = 1.f;
			// FromSRGBColor hebt die sRGB-Kodierung beim Bauen auf: im Material kommen genau die Bytes aus der Datei an
			const FLinearColor C = FLinearColor::FromSRGBColor(D.Col[i]);
			Colors[VI] = FVector4f(C.R, C.G, C.B, D.Col[i].A / 255.f);
			UVs.Set(VI, 0, FVector2f(D.Pos[i].X, D.Pos[i].Y) / 100.f);
			Inst.Add(VI);
		}
		for (int32 t = 0; t < NT; ++t)
		{
			const FVertexInstanceID Tri[3] = { Inst[D.Idx[t * 3]], Inst[D.Idx[t * 3 + 1]], Inst[D.Idx[t * 3 + 2]] };
			Desc.CreateTriangle(Group, MakeArrayView(Tri, 3));
		}

		UStaticMesh* M = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
		M->GetStaticMaterials().Add(FStaticMaterial(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), TEXT("Main"), TEXT("Main")));
		M->NeverStream = true;
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bFastBuild = true;              // einziger Weg im gepackten Spiel
		Params.bBuildSimpleCollision = false;
		Params.bCommitMeshDescription = false;
		Params.bMarkPackageDirty = false;
		TArray<const FMeshDescription*> Descs;
		Descs.Add(&Desc);
		M->BuildFromMeshDescriptions(Descs, Params);
		M->AddToRoot();                        // bleibt ueber Levelwechsel (Neustart des Rennens) erhalten
		return M;
	}
}

bool KWShapes::MeshesAvailable()
{
	return MeshLibrary().Num() > 0;
}

UStaticMesh* KWShapes::Mesh(const TCHAR* Name)
{
	static TMap<FName, TWeakObjectPtr<UStaticMesh>> Built;
	const FName Key(Name);
	if (const TWeakObjectPtr<UStaticMesh>* Found = Built.Find(Key))
	{
		if (Found->IsValid()) return Found->Get();
	}
	const FKWMeshData* D = MeshLibrary().Find(Key);
	if (!D)
	{
		UE_LOG(LogKampenwand, Error, TEXT("Modell '%s' fehlt in meshes.bin"), Name);
		return nullptr;
	}
	UStaticMesh* M = BuildMesh(*D);
	Built.Add(Key, M);
	return M;
}

FTransform KWShapes::Limb(const FVector& A, const FVector& B, float RestLen, const FVector& Fwd, float Thickness)
{
	const FVector D = B - A;
	const double Len = FMath::Max(D.Size(), 0.1);
	return FTransform(FRotationMatrix::MakeFromZX(D / Len, Fwd).ToQuat(), A, FVector(Thickness, Thickness, Len / RestLen));
}

UStaticMesh* KWShapes::Cube()     { static TWeakObjectPtr<UStaticMesh> M; if (!M.IsValid()) M = LoadMesh(TEXT("/Engine/BasicShapes/Cube.Cube")); return M.Get(); }
UStaticMesh* KWShapes::Cylinder() { static TWeakObjectPtr<UStaticMesh> M; if (!M.IsValid()) M = LoadMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")); return M.Get(); }
UStaticMesh* KWShapes::Sphere()   { static TWeakObjectPtr<UStaticMesh> M; if (!M.IsValid()) M = LoadMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere")); return M.Get(); }
UStaticMesh* KWShapes::Cone()     { static TWeakObjectPtr<UStaticMesh> M; if (!M.IsValid()) M = LoadMesh(TEXT("/Engine/BasicShapes/Cone.Cone")); return M.Get(); }

UMaterialInstanceDynamic* KWShapes::Color(UObject* Outer, const FLinearColor& InColor, float SwayCm, float SwayGradient)
{
	static TWeakObjectPtr<UMaterialInterface> Base;
	static bool bTried = false;
	if (!Base.IsValid())
	{
		if (!bTried)
		{
			bTried = true;
			Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Kampenwand/M_Kampenwand_Farbe.M_Kampenwand_Farbe"), nullptr, LOAD_NoWarn);
		}
		if (!Base.IsValid())
		{
			Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		}
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base.Get(), Outer);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), InColor);
		MID->SetScalarParameterValue(TEXT("SwayCm"), SwayCm);
		MID->SetScalarParameterValue(TEXT("SwayGradient"), SwayGradient);
	}
	return MID;
}

FTransform KWShapes::Between(const FVector& A, const FVector& B, float RadiusX, float RadiusY)
{
	const FVector D = B - A;
	const float Len = D.Size();
	const FVector Dir = Len > KINDA_SMALL_NUMBER ? D / Len : FVector::UpVector;
	const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Dir);
	if (RadiusY < 0.f) RadiusY = RadiusX;
	return FTransform(Q, (A + B) * 0.5f, FVector(RadiusX / 50.f, RadiusY / 50.f, FMath::Max(Len, 0.1f) / 100.f));
}

void KWShapes::PlaceBetween(USceneComponent* Comp, const FVector& A, const FVector& B, float RadiusX, float RadiusY)
{
	if (Comp)
	{
		Comp->SetRelativeTransform(Between(A, B, RadiusX, RadiusY));
	}
}

FTransform KWShapes::Box(const FVector& Center, const FVector& SizeCm, const FRotator& Rot)
{
	return FTransform(Rot, Center, SizeCm / 100.f);
}
