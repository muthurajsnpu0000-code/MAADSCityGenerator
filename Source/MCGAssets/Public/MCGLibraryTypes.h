#pragma once

#include "CoreMinimal.h"

/** MAJOR.MINOR.PATCH. Pre-release tags are not supported (rejected by the parser). */
struct MCGASSETS_API FMCGVersion
{
	int32 Major = 0, Minor = 0, Patch = 0;

	static bool Parse(const FString& Text, FMCGVersion& Out);
	FString ToString() const { return FString::Printf(TEXT("%d.%d.%d"), Major, Minor, Patch); }
	int32 Compare(const FMCGVersion& O) const
	{
		if (Major != O.Major) return Major < O.Major ? -1 : 1;
		if (Minor != O.Minor) return Minor < O.Minor ? -1 : 1;
		if (Patch != O.Patch) return Patch < O.Patch ? -1 : 1;
		return 0;
	}
	bool operator<(const FMCGVersion& O) const { return Compare(O) < 0; }
	bool operator==(const FMCGVersion& O) const { return Compare(O) == 0; }
};

enum class EMCGPackStatus : uint8 { Draft, Published, Deprecated, Withdrawn };

/** One pack as listed in catalog.json. */
struct MCGASSETS_API FMCGCatalogPack
{
	FString Id;
	FString Name;
	FMCGVersion Version;
	EMCGPackStatus Status = EMCGPackStatus::Published;
	FMCGVersion MinMcg;
	FString City;
	TArray<FString> Categories;
	int64 SizeBytes = 0;
	FString Licence;
	FString ManifestPath; // relative to the library MANIFEST root
};

/** One asset as listed in catalog.json (enough to browse without installing). */
struct MCGASSETS_API FMCGCatalogAsset
{
	FString Id;
	FString PackId;
	FString Name;
	FString Type;
	FString Category;
	FString City;
	TArray<FString> Tags;
	FVector DimensionsCm = FVector::ZeroVector;
	FString ThumbnailPath; // relative to the library root
	FMCGVersion Version;
	bool bDeprecated = false;
};

struct MCGASSETS_API FMCGCatalog
{
	FString Generated;
	TArray<FMCGCatalogPack> Packs;
	TArray<FMCGCatalogAsset> Assets;

	const FMCGCatalogPack* FindPack(const FString& Id) const { return Packs.FindByPredicate([&Id](const FMCGCatalogPack& P) { return P.Id == Id; }); }
};

struct MCGASSETS_API FMCGPackFile
{
	FString Path;   // relative to the payload root, forward slashes
	int64 Size = 0;
	FString Sha256; // lower-case hex
};

struct MCGASSETS_API FMCGPackPayload
{
	FString Key;    // "ue5.7", "blender"
	FString Mount;  // "/MCGPack_BlrShops" for Unreal payloads
	TArray<FMCGPackFile> Files;

	int64 TotalBytes() const { int64 T = 0; for (const FMCGPackFile& F : Files) T += F.Size; return T; }
	/** Folder name under the install root, e.g. MCGPack_BlrShops. */
	FString FolderName() const { FString M = Mount; M.RemoveFromStart(TEXT("/")); return M; }
};

struct MCGASSETS_API FMCGPackDependency
{
	FString Id;
	FString VersionRange;
};

/** pack.json: everything needed to download, verify and install one pack version. */
struct MCGASSETS_API FMCGPackManifest
{
	FString Id;
	FMCGVersion Version;
	FMCGVersion MinMcg;
	TArray<FMCGPackDependency> Depends;
	TArray<FMCGPackPayload> Payloads;
	TArray<FString> AssetIds;
	FString LicenceId;
	bool bRedistributable = false;
	FString Changelog;

	const FMCGPackPayload* FindPayload(const FString& Key) const { return Payloads.FindByPredicate([&Key](const FMCGPackPayload& P) { return P.Key == Key; }); }
};

/** What is installed, recorded per project in Config/MCG/InstalledPacks.json. */
struct MCGASSETS_API FMCGInstalledPack
{
	FString Id;
	FMCGVersion Version;
	FString PayloadKey;
	FString Folder;
	FString InstalledAt;
	TArray<FString> AssetIds;
	TMap<FString, FString> FileHashes; // path -> sha256 at install time
};
