#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MCGCityBlockout.generated.h"

class UProceduralMeshComponent;
struct FMCGOsmData;

/** One real-world building footprint. StableId comes from OSM, so regeneration keeps the same identity. */
USTRUCT(BlueprintType)
struct MCGBLOCKOUT_API FMCGBlockoutBuilding
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") FString StableId;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") TArray<FVector2D> Footprint; // cm, local, closed loop without repeat
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") float HeightCm = 640.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") int32 Levels = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") FName Zone = TEXT("Residential");
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") FString OsmType; // value of the building tag
	/** Library asset that replaced this footprint (Milestone 8). Empty = still blockout. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") FString ReplacedWithAssetId;
	/** Where the replacing library building sits (actor space): faces the nearest road, on the plot's street edge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") FTransform PlacedTransform;
	/** Set when a person edited or replaced it: regeneration never touches locked entries. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") bool bLocked = false;
	/** Faces a main road (trunk/primary/secondary/tertiary): gets a shop ground floor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") bool bMainRoadFrontage = false;

	FVector2D Centroid() const;
	float AreaCm2() const;
};

USTRUCT(BlueprintType)
struct MCGBLOCKOUT_API FMCGBlockoutRoad
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") FString StableId;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") FName Kind; // OSM highway value
	/** Kerb-to-kerb width including any median (cm). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") float WidthCm = 700.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") TArray<FVector2D> Points;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") int32 Lanes = 2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") bool bOneWay = false;
	/** Raised divider in the middle (0 = none). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") float MedianCm = 0.f;
	/** Footpath on each side, outside the kerb (0 = none). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") float FootpathCm = 0.f;
	/** OSM node ids of Points (same order); used to find junctions. Not saved. */
	TArray<int64> NodeIds;

	float CorridorHalfCm() const { return WidthCm * 0.5f + FootpathCm; }
	bool IsMainRoad() const;
};

/** Street furniture placed from map data or road rules. */
USTRUCT(BlueprintType)
struct MCGBLOCKOUT_API FMCGStreetProp
{
	GENERATED_BODY()

	/** StreetLight, StreetLightDual, Signal */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") FName Kind;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") FVector2D Location = FVector2D::ZeroVector;
	/** Direction the arm / signal head points (degrees). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") float Yaw = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG") bool bFromMap = false;
};

/** Greybox city generated from real map data: roads, building masses coloured by zone, ground plane. */
UCLASS()
class MCGBLOCKOUT_API AMCGCityBlockout : public AActor
{
	GENERATED_BODY()

public:
	AMCGCityBlockout();

	/** Reads OSM data into Buildings/Roads (keeps locked buildings), then rebuilds the meshes. Returns a summary. */
	FString BuildFromOsm(const FMCGOsmData& Data, double OriginLat, double OriginLon, const FString& SourceLabel);

	/** Regenerates the greybox meshes from the stored data (cheap; no map access). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "MCG")
	void RebuildMeshes();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG|Source") double OriginLat = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG|Source") double OriginLon = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG|Source") FString Source;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG|Source") FString Attribution = TEXT("Map data (c) OpenStreetMap contributors, ODbL");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") TArray<FMCGBlockoutBuilding> Buildings;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") TArray<FMCGBlockoutRoad> Roads;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG") TArray<FMCGStreetProp> StreetProps;

	/** Size of a mesh chunk (cm). Each chunk is its own component so large cities stream and cull well. */
	UPROPERTY(EditAnywhere, Category = "MCG") float ChunkSizeCm = 25000.f;

	static FLinearColor ZoneColor(FName Zone);

	/**
	 * Replaces blockout masses with library buildings that fit each footprint (zone category, size, floors),
	 * turned to face the nearest road. Locked entries are kept as they are. Returns a summary.
	 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "MCG")
	FString PopulateBuildings();

	/** Clears every non-locked replacement (back to greybox masses). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "MCG")
	void ClearBuildings();

	/** Rebuilds the instanced building geometry from Buildings[].ReplacedWithAssetId / PlacedTransform. */
	void RebuildBuildingInstances();

	/** Street rules after a build: buildings off road corridors, main-road frontage, lights and signals. Returns a summary. */
	FString LayoutStreets(const FMCGOsmData* Data);

private:
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Chunks;
	UPROPERTY() TArray<TObjectPtr<class UHierarchicalInstancedStaticMeshComponent>> BuildingInstances;
	UPROPERTY() TObjectPtr<USceneComponent> Root;
};
