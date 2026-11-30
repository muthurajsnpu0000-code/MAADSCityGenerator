#pragma once

#include "CoreMinimal.h"
#include "MCGLibraryTypes.h"

/** One-stop access to the MAADS library for the UI and the console: catalogue, install with progress, installed state.
 *  Install = download every file (size + SHA-256 checked), install as a content plugin, then mount it right away. */
struct FMCGLibraryService
{
	/** MCG_LIBRARY env, else Settings "LibraryRoot", else D:/MAADS_Library. Folder path or https URL. */
	static FString LibraryLocation();

	static void FetchCatalog(bool bDrafts, TFunction<void(bool bOk, const FMCGCatalog& Cat, const FString& Error)> Done);

	/** Progress 0..1 with a short status line; Done(true, message) when installed and mounted. */
	static void Install(const FString& PackId, bool bDrafts, const FString& InstallRoot,
		TFunction<void(float Fraction, const FString& Status)> Progress, TFunction<void(bool bOk, const FString& Message)> Done);

	/** Installed version ("" if not installed), from Config/MCG/InstalledPacks.json. */
	static FString InstalledVersion(const FString& PackId);
	/** Version of a pack that is already present as a plugin in this project (built here), "" if none. */
	static FString LocalPackVersion(const FString& PackName);
};
