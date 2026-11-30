#pragma once

#include "CoreMinimal.h"
#include "MCGLibraryTypes.h"

/** Config/MCG/InstalledPacks.json: the only record of what MCG installed into a project. */
class MCGASSETS_API FMCGInstallDatabase
{
public:
	TArray<FMCGInstalledPack> Packs;

	bool Load(const FString& Path, FString* OutError = nullptr);
	/** Writes to a temp file first, then replaces, so a crash never leaves half a record. */
	bool Save(const FString& Path) const;
	FMCGInstalledPack* Find(const FString& PackId);
	const FMCGInstalledPack* Find(const FString& PackId) const;
	/** Which installed pack (other than ExceptPack) already provides this asset ID. */
	const FMCGInstalledPack* FindAssetOwner(const FString& AssetId, const FString& ExceptPack) const;

	static FString DefaultPath(); // <Project>/Config/MCG/InstalledPacks.json
};

struct MCGASSETS_API FMCGInstallReport
{
	bool bOk = false;
	TArray<FString> Errors;
	/** Files the user changed since install; new version saved beside them as "<file>.mcgnew". */
	TArray<FString> Conflicts;
	/** Files from the previous version that the new version no longer lists; left on disk. */
	TArray<FString> Orphans;
	int32 FilesWritten = 0;
	int32 FilesUnchanged = 0;
};

struct MCGASSETS_API FMCGInstallOptions
{
	FMCGVersion PluginVersion;
	bool bAllowDowngrade = false;
	bool bDeleteStagingOnSuccess = true;
};

/**
 * Installs a verified staged payload into InstallRoot/<MCGPack_Name>/.
 * Order: re-verify everything, check compatibility and asset-ID conflicts, copy files,
 * write the .uplugin descriptor last (so a half-installed pack never mounts), then record it.
 */
struct MCGASSETS_API FMCGPackInstaller
{
	static FMCGInstallReport Install(const FMCGPackManifest& Manifest, const FString& PayloadKey, const FString& StagingDir,
		const FString& InstallRoot, FMCGInstallDatabase& Db, const FMCGInstallOptions& Options);

	/** Default install root: <Project>/Plugins/MAADS. */
	static FString DefaultInstallRoot();
};
