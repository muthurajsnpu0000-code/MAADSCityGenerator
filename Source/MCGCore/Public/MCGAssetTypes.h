#pragma once

#include "CoreMinimal.h"
#include "MCGAssetTypes.generated.h"

class UMaterialInterface;

/** Broad structural kind. Fine-grained grouping lives in UMCGAssetCategory data assets (addable without C++). */
UENUM(BlueprintType)
enum class EMCGAssetType : uint8
{
	CompleteBuilding,
	KitMesh,
	StreetProp,
	Vegetation,
	Vehicle,
	Other
};

UENUM(BlueprintType)
enum class EMCGPivot : uint8
{
	BottomLeftOuter,
	BottomCenter,
	Center,
	Custom
};

UENUM(BlueprintType)
enum class EMCGCollision : uint8
{
	None,
	SimpleUCX,
	SimpleAuto,
	ComplexAsSimple
};

UENUM(BlueprintType)
enum class EMCGQuality : uint8
{
	Blockout,
	Draft,
	Production,
	Hero
};

USTRUCT(BlueprintType)
struct MCGCORE_API FMCGMaterialSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	FName SlotName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	TSoftObjectPtr<UMaterialInterface> DefaultMaterial;
};

USTRUCT(BlueprintType)
struct MCGCORE_API FMCGPlacementRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	bool bSnapToGrid = true;

	/** Grid step in cm (kits use a 1 m grid). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG", meta = (ClampMin = "0"))
	float GridSizeCm = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	bool bAlignToRoad = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG", meta = (ClampMin = "0"))
	float MinRoadSetbackCm = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	bool bAllowFreeRotation = false;

	/** Zone names (data-defined, e.g. Residential, Commercial) where this asset may be generated. Empty = any. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	TArray<FName> AllowedZones;
};

/** A piece of a complete building, referenced by stable Asset ID so buildings never duplicate kit meshes. */
USTRUCT(BlueprintType)
struct MCGCORE_API FMCGBuildingPiece
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	FString PieceAssetId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	FTransform Transform;

	/** Per-slot material overrides for this piece in this building (e.g. its colour palette). Empty = mesh defaults. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	TArray<TSoftObjectPtr<UMaterialInterface>> MaterialOverrides;
};

/** Lightweight, load-free view of a registered asset built from asset-registry tags. */
USTRUCT(BlueprintType)
struct MCGCORE_API FMCGAssetRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString AssetId;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FName CategoryId;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString AssetType;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString SourceKit;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString CompatibilityTags;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString PieceIds;

	/** Soft paths read from tags so browsers can stream visuals without loading the definition. */
	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FSoftObjectPath ThumbnailPath;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FSoftObjectPath MeshPath;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString DimensionsCm;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FVector Size = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	int32 NumLODs = 0;

	/** Floors above ground for buildings (0 = ground only, -1 = not a building). */
	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	int32 Floors = -1;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString Collision;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString Quality;

	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FString Licence;

	int32 PieceCount() const { return PieceIds.IsEmpty() ? 0 : 1 + PieceIds.Len() - PieceIds.Replace(TEXT(","), TEXT("")).Len(); }
	bool IsAssembly() const { return !PieceIds.IsEmpty(); }

	/** Path to the definition data asset (not loaded). */
	UPROPERTY(BlueprintReadOnly, Category = "MCG")
	FSoftObjectPath DefinitionPath;
};
