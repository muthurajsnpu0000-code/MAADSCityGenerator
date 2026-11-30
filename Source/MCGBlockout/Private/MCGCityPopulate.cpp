// City fill: replace blockout masses with library buildings (Milestone 8, blockout -> detailed).
#include "MCGCityBlockout.h"
#include "MCGAssetRegistrySubsystem.h"
#include "MCGAssetDefinition.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

DEFINE_LOG_CATEGORY_STATIC(LogMCGPopulate, Log, All);

namespace
{
	FName CategoryForZone(FName Zone)
	{
		if (Zone == TEXT("Commercial")) return TEXT("BLD-COM");
		if (Zone == TEXT("Corporate")) return TEXT("BLD-CORP");
		if (Zone == TEXT("Industrial")) return TEXT("BLD-IND");
		if (Zone == TEXT("Public") || Zone == TEXT("Religious")) return TEXT("BLD-PUB");
		return TEXT("BLD-RES");
	}

	struct FCandidate
	{
		FString Id;
		FVector Size; // cm
		int32 Floors = 0;
	};

	/** Oriented box of a footprint: axis U along its longest edge, extents along U and V, centre. */
	void OrientedBox(const TArray<FVector2D>& P, FVector2D& OutU, FVector2D& OutV, float& OutLu, float& OutLv, FVector2D& OutCentre)
	{
		int32 Best = 0;
		float BestLen = -1.f;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			const float L = FVector2D::Distance(P[i], P[(i + 1) % P.Num()]);
			if (L > BestLen) { BestLen = L; Best = i; }
		}
		OutU = (P[(Best + 1) % P.Num()] - P[Best]).GetSafeNormal();
		OutV = FVector2D(-OutU.Y, OutU.X);
		float MinU = FLT_MAX, MaxU = -FLT_MAX, MinV = FLT_MAX, MaxV = -FLT_MAX;
		for (const FVector2D& Q : P)
		{
			const float u = Q | OutU, v = Q | OutV;
			MinU = FMath::Min(MinU, u); MaxU = FMath::Max(MaxU, u);
			MinV = FMath::Min(MinV, v); MaxV = FMath::Max(MaxV, v);
		}
		OutLu = MaxU - MinU;
		OutLv = MaxV - MinV;
		OutCentre = OutU * ((MinU + MaxU) * 0.5f) + OutV * ((MinV + MaxV) * 0.5f);
	}

	FVector2D ClosestOnSegment(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const float T = FMath::Clamp(((P - A) | AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
		return A + AB * T;
	}
}

FString AMCGCityBlockout::PopulateBuildings()
{
	UMCGAssetRegistrySubsystem* Reg = GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr;
	if (!Reg) return TEXT("Asset registry unavailable.");
	Reg->Refresh();

	// Library buildings by category (no loading: sizes and floors come from registry tags).
	TMap<FName, TArray<FCandidate>> ByCat;
	for (const FMCGAssetRecord& R : Reg->GetAllRecords())
	{
		if (!R.AssetType.Contains(TEXT("CompleteBuilding")) || R.Size.IsNearlyZero() || !R.IsAssembly()) continue;
		FCandidate C;
		C.Id = R.AssetId;
		C.Size = R.Size;
		FString F;
		for (const FString& T : TArray<FString>({ R.CompatibilityTags }))
		{
			int32 Plus = T.Find(TEXT("G+"));
			C.Floors = Plus != INDEX_NONE ? FCString::Atoi(*T.Mid(Plus + 2)) : 0;
		}
		ByCat.FindOrAdd(R.CategoryId).Add(C);
	}
	if (ByCat.Num() == 0) return TEXT("No library buildings found (generate building variations first).");

	Modify();
	int32 Placed = 0, Kept = 0, NoFit = 0;
	for (FMCGBlockoutBuilding& B : Buildings)
	{
		if (B.bLocked) { ++Kept; continue; }
		B.ReplacedWithAssetId.Reset();
		if (B.Footprint.Num() < 3) continue;

		FVector2D U, V, Centre;
		float Lu, Lv;
		OrientedBox(B.Footprint, U, V, Lu, Lv, Centre);

		// Face the nearest road: front direction F is the box axis pointing toward the road.
		FVector2D Near = Centre + V * 100000.f;
		float NearD = FLT_MAX;
		// Shops face the main road they front; everything else faces its nearest road.
		for (int32 Pass = (B.bMainRoadFrontage ? 0 : 1); Pass < 2 && NearD == FLT_MAX; ++Pass)
		for (const FMCGBlockoutRoad& R : Roads)
		{
			if (Pass == 0 && !R.IsMainRoad()) continue;
			for (int32 i = 0; i + 1 < R.Points.Num(); ++i)
			{
				const FVector2D Q = ClosestOnSegment(Centre, R.Points[i], R.Points[i + 1]);
				const float D = FVector2D::DistSquared(Q, Centre);
				if (D < NearD) { NearD = D; Near = Q; }
			}
		}
		const FVector2D ToRoad = (Near - Centre).GetSafeNormal();
		const FVector2D Axes[4] = { V, -V, U, -U };
		FVector2D F = V;
		float BestDot = -2.f;
		for (const FVector2D& A : Axes) { const float d = A | ToRoad; if (d > BestDot) { BestDot = d; F = A; } }
		const bool bFrontAlongV = FMath::Abs(F | V) > 0.5f;
		const float Width = bFrontAlongV ? Lu : Lv;  // along the street
		const float Depth = bFrontAlongV ? Lv : Lu;  // away from the street

		// Best fitting building: right category, fits the plot, closest floor count (stable choice per OSM id).
		const TArray<FCandidate>* Pool = ByCat.Find(CategoryForZone(B.Zone));
		if (!Pool) Pool = ByCat.Find(TEXT("BLD-RES"));
		if (!Pool) { ++NoFit; continue; }
		const int32 WantFloors = FMath::Max(0, B.Levels - 1);
		TArray<TPair<float, const FCandidate*>> Scored;
		for (const FCandidate& C : *Pool)
		{
			if (C.Size.X > Width * 1.05f || C.Size.Y > Depth * 1.05f) continue;
			const float Fill = (C.Size.X * C.Size.Y) / FMath::Max(Width * Depth, 1.f);
			Scored.Emplace(FMath::Abs(C.Floors - WantFloors) * 2.f + (1.f - Fill) * 4.f, &C);
		}
		if (Scored.Num() == 0) { ++NoFit; continue; }
		Scored.Sort([](const TPair<float, const FCandidate*>& A, const TPair<float, const FCandidate*>& Bb) { return A.Key < Bb.Key; });
		const int32 Top = FMath::Min(5, Scored.Num());
		const FCandidate* Pick = Scored[GetTypeHash(B.StableId) % Top].Value;

		// Building local frame: X along the street, front (+Y) toward the road, footprint x 0..W, y -D..0.
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(F.Y, F.X)) - 90.f;
		const FRotator Rot(0.f, Yaw, 0.f);
		const FVector2D FrontCentre = Centre + F * (Depth * 0.5f);            // plot's street edge
		const FVector LocalCentreFront(Pick->Size.X * 0.5f, 0.f, 0.f);        // building front-centre
		const FVector Origin = FVector(FrontCentre, 0.f) - Rot.RotateVector(LocalCentreFront);
		B.PlacedTransform = FTransform(Rot, Origin);
		B.ReplacedWithAssetId = Pick->Id;
		++Placed;
	}
	RebuildBuildingInstances();
	RebuildMeshes();
	const FString Summary = FString::Printf(TEXT("%d footprints filled with library buildings, %d kept as masses (no fitting building), %d locked untouched"), Placed, NoFit, Kept);
	UE_LOG(LogMCGPopulate, Display, TEXT("MCG populate: %s"), *Summary);
	return Summary;
}

void AMCGCityBlockout::ClearBuildings()
{
	Modify();
	for (FMCGBlockoutBuilding& B : Buildings) if (!B.bLocked) B.ReplacedWithAssetId.Reset();
	RebuildBuildingInstances();
	RebuildMeshes();
}

void AMCGCityBlockout::RebuildBuildingInstances()
{
	for (UHierarchicalInstancedStaticMeshComponent* C : BuildingInstances) if (C) C->DestroyComponent();
	BuildingInstances.Reset();

	UMCGAssetRegistrySubsystem* Reg = GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr;
	if (!Reg) return;

	struct FPiece { UStaticMesh* Mesh; FTransform T; TArray<UMaterialInterface*> Mats; FString Key; };
	TMap<FString, TArray<FPiece>> DefCache;   // building asset id -> its pieces
	TMap<FString, UStaticMesh*> MeshCache;    // piece asset id -> mesh
	auto LoadDef = [Reg](const FString& Id) -> const UMCGAssetDefinition*
	{
		FMCGAssetRecord R;
		return Reg->FindRecord(Id, R) ? Cast<UMCGAssetDefinition>(R.DefinitionPath.TryLoad()) : nullptr;
	};

	// Gather every instance per mesh+material key first, then add them in one batch per component.
	// Generated components are not transactional (they are rebuilt from data, so undo never needs them),
	// have no collision (the blockout masses keep collision) and cull small pieces at distance.
	struct FGroup { const FPiece* Piece = nullptr; TArray<FTransform> Xf; };
	TMap<FString, FGroup> Groups;
	int32 Instances = 0;
	for (const FMCGBlockoutBuilding& B : Buildings)
	{
		if (B.ReplacedWithAssetId.IsEmpty()) continue;
		TArray<FPiece>* Pieces = DefCache.Find(B.ReplacedWithAssetId);
		if (!Pieces)
		{
			Pieces = &DefCache.Add(B.ReplacedWithAssetId);
			if (const UMCGAssetDefinition* Def = LoadDef(B.ReplacedWithAssetId))
			{
				for (const FMCGBuildingPiece& P : Def->Pieces)
				{
					UStaticMesh*& M = MeshCache.FindOrAdd(P.PieceAssetId);
					if (!M) { if (const UMCGAssetDefinition* PD = LoadDef(P.PieceAssetId)) M = PD->Mesh.LoadSynchronous(); }
					if (!M) continue;
					FPiece Piece{ M, P.Transform, {}, M->GetPathName() };
					for (const TSoftObjectPtr<UMaterialInterface>& Mat : P.MaterialOverrides)
					{
						UMaterialInterface* MI = Mat.LoadSynchronous();
						Piece.Mats.Add(MI);
						Piece.Key += TEXT("|") + (MI ? MI->GetName() : FString());
					}
					Pieces->Add(MoveTemp(Piece));
				}
			}
		}
		for (const FPiece& P : *Pieces)
		{
			FGroup& G = Groups.FindOrAdd(P.Key);
			G.Piece = &P;
			G.Xf.Add(P.T * B.PlacedTransform);
			++Instances;
		}
	}

	for (TPair<FString, FGroup>& KV : Groups)
	{
		const FPiece& P = *KV.Value.Piece;
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		C->SetupAttachment(GetRootComponent());
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(P.Mesh);
		for (int32 i = 0; i < P.Mats.Num(); ++i) if (P.Mats[i]) C->SetMaterial(i, P.Mats[i]);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->bAffectDistanceFieldLighting = false;
		// Small parts (railings, frames, AC units) vanish beyond 250 m; small and medium parts lose shadows past that size.
		const float Size = P.Mesh->GetBounds().SphereRadius * 2.f;
		if (Size < 400.f) { C->SetCullDistances(0, 25000); C->SetCastShadow(Size > 150.f); }
		else if (Size < 1200.f) { C->SetCullDistances(0, 60000); }
		C->RegisterComponent();
		AddInstanceComponent(C);
		BuildingInstances.Add(C);
		C->AddInstances(KV.Value.Xf, false, true);
	}
	UE_LOG(LogMCGPopulate, Display, TEXT("MCG city: %d piece instances in %d instanced components"), Instances, BuildingInstances.Num());
}
