#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MCGAssetCategory.generated.h"

/** A library category. Create new ones in the Content Browser (Data Asset > MCGAssetCategory); no C++ needed. */
UCLASS(BlueprintType)
class MCGCORE_API UMCGAssetCategory : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable identifier, e.g. BLD-RES, MESH-WIN, ELEC. Upper-case letters, digits and dashes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AssetRegistrySearchable, Category = "MCG")
	FName CategoryId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG", meta = (MultiLine = true))
	FText Description;

	/** Optional parent for tree browsing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MCG")
	TSoftObjectPtr<UMCGAssetCategory> Parent;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
