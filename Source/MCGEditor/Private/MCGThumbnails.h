#pragma once

#include "CoreMinimal.h"

class UMCGAssetDefinition;
class UTexture2D;
class UObject;
struct FMCGAssetRecord;

/**
 * Renders a 256 px thumbnail texture for every library asset (mesh pieces and whole assemblies)
 * and stores it on the definition, so browsing shows pictures without loading meshes.
 * Needs a real renderer: run it in the open editor (console: MCG.Thumbnails.Generate).
 */
struct FMCGThumbnails
{
	/** Returns how many thumbnails were written. bOnlyMissing skips assets that already have one. */
	static int32 GenerateAll(bool bOnlyMissing, const FString& IdFilter = FString());
	static UTexture2D* GenerateFor(UMCGAssetDefinition& Def, int32 Size = 512);

	/** The object the engine renders: the mesh, or a temporary Blueprint holding every piece of an assembly. */
	static UObject* MakePreviewObject(const UMCGAssetDefinition& Def);
};

/** Places library assets into the current level in front of the editor camera. */
struct FMCGPlacement
{
	/** Spawns the asset (single mesh or full assembly), selects it and records it as recently used. Returns the actor. */
	static class AActor* PlaceInLevel(const FMCGAssetRecord& Record);
};

/** Per-user favourites and recently placed assets (EditorPerProjectUserSettings). */
struct FMCGUserLists
{
	static TArray<FString> Get(const TCHAR* Key);
	static void Set(const TCHAR* Key, const TArray<FString>& Ids);
	static bool IsFavourite(const FString& Id);
	static void ToggleFavourite(const FString& Id);
	static void AddRecent(const FString& Id);

	static constexpr const TCHAR* Favourites = TEXT("Favourites");
	static constexpr const TCHAR* Recent = TEXT("RecentlyPlaced");
};
