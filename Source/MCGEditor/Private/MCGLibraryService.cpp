#include "MCGLibraryService.h"
#include "MCGLibrarySource.h"
#include "MCGManifest.h"
#include "MCGPackDownload.h"
#include "MCGPackInstaller.h"
#include "MCGAssetRegistrySubsystem.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/EngineVersion.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "Editor.h"

FString FMCGLibraryService::LibraryLocation()
{
	FString V = FPlatformMisc::GetEnvironmentVariable(TEXT("MCG_LIBRARY"));
	if (V.IsEmpty() && GConfig) GConfig->GetString(TEXT("MCG.Settings"), TEXT("LibraryRoot"), V, GEditorPerProjectIni);
	return V.IsEmpty() ? FString(TEXT("https://raw.githubusercontent.com/muthurajsnpu0000-code/MAADS-Library/main")) : V;
}

static TSharedRef<IMCGLibrarySource> MakeSource()
{
	const FString Loc = FMCGLibraryService::LibraryLocation();
	if (!Loc.StartsWith(TEXT("http"))) return MakeShared<FMCGLocalFolderSource>(Loc, false);   // async: keeps the editor responsive
	return IMCGLibrarySource::Create(Loc).ToSharedRef();
}

void FMCGLibraryService::FetchCatalog(bool bDrafts, TFunction<void(bool, const FMCGCatalog&, const FString&)> Done)
{
	TSharedRef<IMCGLibrarySource> Source = MakeSource();
	Source->FetchText(TEXT("MANIFEST/catalog.json"), [Source, bDrafts, Done](bool bOk, const FString& Text, const FString& Err)
	{
		FMCGCatalog Cat; TArray<FString> Errors;
		if (bOk) FMCGManifest::ParseCatalog(Text, Cat, Errors, bDrafts);
		Done(bOk, Cat, bOk ? FString() : FString::Printf(TEXT("No catalogue at %s (%s)"), *Source->Describe(), *Err));
	});
}

FString FMCGLibraryService::InstalledVersion(const FString& PackId)
{
	FMCGInstallDatabase Db; Db.Load(FMCGInstallDatabase::DefaultPath());
	if (const FMCGInstalledPack* P = Db.Find(PackId)) return P->Version.ToString();
	return FString();
}

FString FMCGLibraryService::LocalPackVersion(const FString& PackName)
{
	// Packs built in this project (the publisher's machine) are already mounted as plugins named "MCG Pack - <name>".
	for (const TSharedRef<IPlugin>& P : IPluginManager::Get().GetDiscoveredPlugins())
		if (P->GetDescriptor().FriendlyName == TEXT("MCG Pack - ") + PackName) return P->GetDescriptor().VersionName;
	return FString();
}

void FMCGLibraryService::Install(const FString& PackId, bool bDrafts, const FString& InstallRootArg,
	TFunction<void(float, const FString&)> Progress, TFunction<void(bool, const FString&)> Done)
{
	TSharedRef<IMCGLibrarySource> Source = MakeSource();
	Progress(0.f, TEXT("Reading catalogue..."));
	Source->FetchText(TEXT("MANIFEST/catalog.json"), [=](bool bOk, const FString& CatText, const FString& Err)
	{
		if (!bOk) { Done(false, FString::Printf(TEXT("No catalogue at %s (%s)"), *Source->Describe(), *Err)); return; }
		FMCGCatalog Cat; TArray<FString> Errors;
		FMCGManifest::ParseCatalog(CatText, Cat, Errors, bDrafts);
		const FMCGCatalogPack* Entry = Cat.FindPack(PackId);
		if (!Entry) { Done(false, FString::Printf(TEXT("%s is not in the catalogue"), *PackId)); return; }
		Source->FetchText(Entry->ManifestPath, [=](bool bOk2, const FString& PackText, const FString& Err2)
		{
			FMCGPackManifest M; TArray<FString> PErrors;
			if (!bOk2 || !FMCGManifest::ParsePack(PackText, M, PErrors)) { Done(false, TEXT("Bad pack manifest: ") + Err2 + FString::Join(PErrors, TEXT("; "))); return; }
			const FString Want = FString::Printf(TEXT("ue%d.%d"), FEngineVersion::Current().GetMajor(), FEngineVersion::Current().GetMinor());
			FString Key = M.FindPayload(Want) ? Want : FString();
			for (const FMCGPackPayload& P : M.Payloads) if (Key.IsEmpty() && P.Key.StartsWith(TEXT("ue"))) Key = P.Key;
			if (Key.IsEmpty()) { Done(false, PackId + TEXT(" has no Unreal payload")); return; }
			const FString Staging = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MCG/Staging"), PackId, M.Version.ToString());
			const FString Root = InstallRootArg.IsEmpty() ? FMCGPackInstaller::DefaultInstallRoot() : InstallRootArg;
			TSharedRef<FMCGPackDownload> Job = FMCGPackDownload::Create(Source, M, Key, Staging);
			Job->OnProgress = [Progress](const FMCGDownloadProgress& P)
			{
				Progress(P.Fraction() * 0.9f, FString::Printf(TEXT("Downloading %d / %d files"), P.FileIndex, P.FileCount));
			};
			Job->OnFinished = [Job, M, Key, Staging, Root, PackId, Progress, Done](EMCGJobState State, const FString& JobErr)
			{
				if (State != EMCGJobState::Completed) { Done(false, TEXT("Download failed: ") + JobErr); return; }
				Progress(0.92f, TEXT("Installing..."));
				FMCGInstallDatabase Db; const FString DbPath = FMCGInstallDatabase::DefaultPath(); Db.Load(DbPath);
				FMCGInstallOptions Opt;
				if (TSharedPtr<IPlugin> Me = IPluginManager::Get().FindPlugin(TEXT("MAADSCityGenerator"))) FMCGVersion::Parse(Me->GetDescriptor().VersionName, Opt.PluginVersion);
				FMCGInstallReport R = FMCGPackInstaller::Install(M, Key, Staging, Root, Db, Opt);
				if (!R.bOk) { Done(false, FString::Join(R.Errors, TEXT("; "))); return; }
				Db.Save(DbPath);
				// Mount the new content plugin now, so its assets show up without restarting the editor.
				const FMCGPackPayload* P = M.FindPayload(Key);
				const FString Folder = P ? P->FolderName() : FString();
				const FString Uplugin = FPaths::Combine(Root, Folder, Folder + TEXT(".uplugin"));
				if (!IPluginManager::Get().FindPlugin(Folder).IsValid() && FPaths::FileExists(Uplugin))
				{
					IPluginManager::Get().AddToPluginsList(Uplugin);
					IPluginManager::Get().MountNewlyCreatedPlugin(Folder);
				}
				if (GEngine) if (UMCGAssetRegistrySubsystem* Reg = GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>()) Reg->Refresh();
				Progress(1.f, TEXT("Installed"));
				Done(true, FString::Printf(TEXT("%s %s installed (%d files)"), *PackId, *M.Version.ToString(), R.FilesWritten + R.FilesUnchanged));
			};
			Job->Start();
		});
	});
}
