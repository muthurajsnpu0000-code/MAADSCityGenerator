#pragma once

#include "CoreMinimal.h"
#include "MCGLibraryTypes.h"

/** Parses and validates catalog.json / pack.json. Never trusts the file: every path and hash is checked. */
struct MCGASSETS_API FMCGManifest
{
	static constexpr const TCHAR* CatalogSchema = TEXT("maads.catalog/1");
	static constexpr const TCHAR* PackSchema = TEXT("maads.pack/1");

	/** Drafts are skipped unless bIncludeDrafts (publisher use only). Returns false on fatal errors. */
	static bool ParseCatalog(const FString& Json, FMCGCatalog& Out, TArray<FString>& OutErrors, bool bIncludeDrafts = false);
	static bool ParsePack(const FString& Json, FMCGPackManifest& Out, TArray<FString>& OutErrors);

	/** Relative, forward-slash, no "..", no drive or root, no code folders, allowed extension only. */
	static bool IsSafePayloadPath(const FString& Path, FString& OutReason);
	static bool IsValidPackId(const FString& Id);
	static bool IsValidMount(const FString& Mount);
};
