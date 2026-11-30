#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MCGAssetTypes.h"
#include "MCGAssetDefinition.generated.h"

class UMCGAssetCategory;
class UStaticMesh;
class UTexture2D;

/**
 * One library entry (complete building, kit mesh, street prop...).
 * All heavy references are soft so browsing never loads meshes.
 */
UCLASS(BlueprintType)
class MCGCORE_API UMCGAssetDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable ID, e.g. MCG-BLD-RES-001, MCG-MESH-WIN-001. Never reuse or rename once published. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AssetRegistrySearchable, Category = "Identity")
	FString AssetId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	TSoftObjectPtr<UMCGAssetCategory> Category;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, AssetRegistrySearchable, Category = "Identity")
	EMCGAssetType AssetType = EMCGAssetType::KitMesh;

	/** Source kit, e.g. BCB-01, ELEC01. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AssetRegistrySearchable, Category = "Identity")
	FString SourceKit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<UTexture2D> Thumbnail;

	/** Bounding size in cm (X width, Y depth, Z height). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geometry")
	FVector DimensionsCm = FVector(100.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geometry")
	EMCGPivot Pivot = EMCGPivot::BottomLeftOuter;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geometry")
	EMCGCollision Collision = EMCGCollision::SimpleUCX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TArray<FMCGMaterialSlot> MaterialSlots;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "1"))
	int32 NumLODs = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	EMCGQuality Quality = EMCGQuality::Draft;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	FMCGPlacementRules Placement;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	TArray<FName> CompatibilityTags;

	/** Complete buildings: kit pieces referenced by Asset ID (shared with the kit, never duplicated). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Building")
	TArray<FMCGBuildingPiece> Pieces;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meta", meta = (ClampMin = "1"))
	int32 Version = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meta")
	FString Licence;

	/** Generated buildings: the parameters that produced them (JSON: kit, seed, footprint, floors, facade, roof...). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Building", meta = (MultiLine = true))
	FString Configuration;

	/** Floors above ground (0 = ground only). Used for search and city placement. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AssetRegistrySearchable, Category = "Building")
	int32 Floors = 0;

	/** Original source file, relative to the manifest source root (traceability; never loaded at runtime). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meta")
	FString SourceFile;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	/** Tag names written to the asset registry so records can be built without loading. */
	static const FName TagCategoryId;
	static const FName TagDisplayName;
	static const FName TagCompatibility;
	static const FName TagPieceIds;
	static const FName TagThumbnail;
	static const FName TagMesh;
	static const FName TagDimensions;
	static const FName TagSize;
	static const FName TagLODs;
	static const FName TagCollision;
	static const FName TagQuality;
	static const FName TagLicence;
};

/** Pure validation helpers (no loading). Shared by IsDataValid, the registry and tests. */
struct MCGCORE_API FMCGAssetValidation
{
	/** MCG-<SEG>(-<SEG>)*-<3+ digits>, segments upper-case alphanumeric. */
	static bool IsValidAssetId(const FString& AssetId);
	static bool IsValidCategoryId(const FName CategoryId);
	/** Appends human-readable problems; returns true if none. */
	static bool ValidateDefinition(const UMCGAssetDefinition& Def, TArray<FText>& OutErrors);
};
