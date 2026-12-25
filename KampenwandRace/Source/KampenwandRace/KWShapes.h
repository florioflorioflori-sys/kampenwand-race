#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInstanceDynamic;
class USceneComponent;

/** Hilfsfunktionen fuer die Engine-Grundformen (Cube/Cylinder/Sphere/Cone aus /Engine/BasicShapes).
 *  Alle Formen sind 100 cm gross und mittig ausgerichtet; der Zylinder steht entlang +Z. */
namespace KWShapes
{
	UStaticMesh* Cube();
	UStaticMesh* Cylinder();
	UStaticMesh* Sphere();
	UStaticMesh* Cone();

	/** Detailliertes Modell aus Content/KampenwandData/meshes.bin (erzeugt von Tools/make_ue_meshes.py), z. B.
	 *  "RiderTorso", "HeadPony", "Spruce0". Masse in cm, Blickrichtung +X. Wird beim ersten Abruf gebaut. */
	UStaticMesh* Mesh(const TCHAR* Name);
	/** false, wenn meshes.bin fehlt oder beschaedigt ist. */
	bool MeshesAvailable();

	/** Glied (Ursprung = Gelenk, Laenge RestLen entlang +Z) von A nach B legen; seine Vorderseite (+X) zeigt moeglichst nach Fwd. */
	FTransform Limb(const FVector& A, const FVector& B, float RestLen, const FVector& Fwd, float Thickness = 1.f);

	/** Einfarbiges Material (Parameter "Color"). Nimmt /Game/Kampenwand/M_Kampenwand_Farbe, falls vorhanden
	 *  (erzeugt von Content/Python/kampenwand_setup.py), sonst BasicShapeMaterial der Engine.
	 *  SwayCm > 0 laesst das Teil im Wind schwanken (nur mit M_Kampenwand_Farbe): Auslenkung in cm;
	 *  SwayGradient 1 = unten fest, oben voll (Staemme), 0 = das ganze Teil wandert mit (Kronen). */
	UMaterialInstanceDynamic* Color(UObject* Outer, const FLinearColor& InColor, float SwayCm = 0.f, float SwayGradient = 0.f);

	/** Transform fuer einen Zylinder von A nach B mit Radius (cm). */
	FTransform Between(const FVector& A, const FVector& B, float RadiusX, float RadiusY = -1.f);

	/** Setzt den relativen Transform einer Komponente so, dass ein Zylinder A und B verbindet. */
	void PlaceBetween(USceneComponent* Comp, const FVector& A, const FVector& B, float RadiusX, float RadiusY = -1.f);

	/** Quader mit Mittelpunkt, Groesse in cm und Rotation. */
	FTransform Box(const FVector& Center, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator);
}
