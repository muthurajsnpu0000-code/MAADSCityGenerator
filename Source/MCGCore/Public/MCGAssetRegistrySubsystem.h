#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "Engine/StreamableManager.h"
#include "MCGAssetTypes.h"
#include "MCGAssetRegistrySubsystem.generated.h"

class UMCGAssetDefinition;
struct FAssetData;

DECLARE_DYNAMIC_DELEGATE_OneParam(FMCGOnDefinitionLoaded, UMCGAssetDefinition*, Definition);
DECLARE_MULTICAST_DELEGATE(FMCGOnRegistryChanged);

/**
 * Discovers every UMCGAssetDefinition from the engine asset registry (tags only, nothing loaded),
 * indexes them by Asset ID and loads definitions/meshes asynchronously on demand.
 */
UCLASS()
class MCGCORE_API UMCGAssetRegistrySubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Rebuild the index from asset-registry tags. Cheap; loads no assets. */
	UFUNCTION(BlueprintCallable, Category = "MCG|Registry")
	void Refresh();

	UFUNCTION(BlueprintCallable, Category = "MCG|Registry")
	bool FindRecord(const FString& AssetId, FMCGAssetRecord& OutRecord);

	UFUNCTION(BlueprintCallable, Category = "MCG|Registry")
	TArray<FMCGAssetRecord> GetAllRecords();

	/** Empty filter args are ignored. SearchText matches id, name, kit and tags (case-insensitive). */
	UFUNCTION(BlueprintCallable, Category = "MCG|Registry")
	TArray<FMCGAssetRecord> Query(FName CategoryId, const FString& SourceKit, const FString& SearchText);

	/** Registry-level problems: duplicate IDs, malformed IDs, building pieces pointing at missing IDs. */
	UFUNCTION(BlueprintCallable, Category = "MCG|Registry")
	TArray<FString> GetRegistryIssues();

	/** Asynchronously loads the definition (not its mesh). Calls back on game thread. */
	UFUNCTION(BlueprintCallable, Category = "MCG|Registry")
	bool LoadDefinitionAsync(const FString& AssetId, FMCGOnDefinitionLoaded OnLoaded);

	/** Native variant that also loads the mesh and thumbnail when bWithVisuals. */
	TSharedPtr<FStreamableHandle> LoadDefinitionAsyncNative(const FString& AssetId, bool bWithVisuals, TFunction<void(UMCGAssetDefinition*)> OnLoaded);

	/** Builds an index from explicit asset data (used by Refresh and by tests). */
	void RebuildFromAssetData(const TArray<FAssetData>& Assets);

	FMCGOnRegistryChanged OnRegistryChanged;

private:
	void EnsureIndexed();
	void MarkDirty(const FAssetData&) { bDirty = true; }

	TMap<FString, FMCGAssetRecord> Records;
	TArray<FString> Issues;
	bool bDirty = true;
	FStreamableManager Streamable;
	FDelegateHandle AddedHandle, RemovedHandle, UpdatedHandle;
};
