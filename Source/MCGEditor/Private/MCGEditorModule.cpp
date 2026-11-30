#include "Modules/ModuleManager.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Engine.h"
#include "MCGAssetRegistrySubsystem.h"
#include "MCGAssetDefinition.h"
#include "SMCGAssetBrowser.h"
#include "MCGAssetAudit.h"
#include "MCGThumbnails.h"
#include "MCGOsm.h"
#include "MCGCityBuilder.h"
#include "ToolMenus.h"
#include "Styling/AppStyle.h"
#include "SMCGMainWindow.h"
#include "MCGCityBlockout.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "MCGLibrarySource.h"
#include "MCGManifest.h"
#include "MCGPackDownload.h"
#include "MCGPackInstaller.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/EngineVersion.h"
#include "HAL/FileManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogMCGEditor, Log, All);

class FMCGEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		ReportCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.Registry.Report"),
			TEXT("List every registered MCG asset and registry issues (loads nothing)."),
			FConsoleCommandDelegate::CreateStatic(&FMCGEditorModule::Report));
		ValidateCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.Registry.ValidateAll"),
			TEXT("Load every MCG asset definition and run full validation."),
			FConsoleCommandDelegate::CreateStatic(&FMCGEditorModule::ValidateAll));

		AuditCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.Integrate.Audit"),
			TEXT("Audit every registered asset against its mesh (scale, pivot, dimensions, naming, slots, UVs, collision, LODs). Writes Saved/MCG/IntegrationAudit.csv."),
			FConsoleCommandDelegate::CreateStatic(&FMCGEditorModule::Audit));

		ThumbsCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.Thumbnails.Generate"),
			TEXT("Render thumbnails for library assets. Arg 'all' re-renders every asset; default renders only missing ones."),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				const bool bAll = Args.Num() && Args[0] == TEXT("all");
				FMCGThumbnails::GenerateAll(!bAll, (Args.Num() && !bAll) ? Args[0] : FString());
			}));
		FetchCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.City.FetchOSM"),
			TEXT("MCG.City.FetchOSM <lat> <lon> <radius_m>  Download real roads/buildings around a point (cached for offline use) and build a blockout."),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				if (Args.Num() < 3) { UE_LOG(LogMCGEditor, Error, TEXT("Usage: MCG.City.FetchOSM <lat> <lon> <radius_m>")); return; }
				const double Lat = FCString::Atod(*Args[0]), Lon = FCString::Atod(*Args[1]), R = FMath::Clamp(FCString::Atod(*Args[2]), 50.0, 3000.0);
				UE_LOG(LogMCGEditor, Display, TEXT("MCG: fetching OpenStreetMap data, %.0f m around %.5f, %.5f ..."), R, Lat, Lon);
				FMCGOsmFetch::FetchCircle(Lat, Lon, R, [Lat, Lon](bool bOk, const FString& PathOrError) mutable
				{
					if (!bOk) { UE_LOG(LogMCGEditor, Error, TEXT("MCG: %s"), *PathOrError); return; }
					BuildBlockout(PathOrError, Lat, Lon);
				});
			}));
		ImportCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.City.ImportOSM"),
			TEXT("MCG.City.ImportOSM <file.osm>  Build a blockout from a local OpenStreetMap file (fully offline)."),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				if (Args.Num() < 1) { UE_LOG(LogMCGEditor, Error, TEXT("Usage: MCG.City.ImportOSM <file.osm>")); return; }
				BuildBlockout(FString::Join(Args, TEXT(" ")).TrimQuotes(), TNumericLimits<double>::Max(), 0);
			}));
		InstallCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.Library.Install"),
			TEXT("MCG.Library.Install <pack-id> [install-folder] [-drafts]  Download a pack from the MAADS library (MCG_LIBRARY / Settings), verify and install it."),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				if (Args.Num() < 1) { UE_LOG(LogMCGEditor, Error, TEXT("Usage: MCG.Library.Install <pack-id> [install-folder] [-drafts]")); return; }
				const bool bDrafts = Args.Contains(TEXT("-drafts"));
				const FString Folder = (Args.Num() > 1 && Args[1] != TEXT("-drafts")) ? Args[1] : FString();
				InstallPack(Args[0], Folder, bDrafts);
			}));
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&FMCGEditorModule::RegisterToolbar));
		PopulateCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.City.Populate"),
			TEXT("Fill the selected MCG city blockout (or all in the level) with library buildings."),
			FConsoleCommandDelegate::CreateLambda([]() { UE_LOG(LogMCGEditor, Display, TEXT("%s"), *FMCGCityBuilder::PopulateSelected()); }));
		MainCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.Open"),
			TEXT("Open the MAADS City Generator window."),
			FConsoleCommandDelegate::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(FTabId(MainTab)); }));
		OpenCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("MCG.Library.Open"),
			TEXT("Open the MCG Asset Library tab."),
			FConsoleCommandDelegate::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(FTabId(LibraryTab)); }));

		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->RegisterNomadTabSpawner(LibraryTab, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
			{
				return SNew(SDockTab).TabRole(ETabRole::NomadTab)[ SNew(SMCGAssetBrowser) ];
			}))
			.SetDisplayName(NSLOCTEXT("MCG", "LibraryTab", "MCG Asset Library"))
			.SetTooltipText(NSLOCTEXT("MCG", "LibraryTabTip", "Browse MAADS City Generator buildings and kit meshes"))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory());

			FGlobalTabmanager::Get()->RegisterNomadTabSpawner(MainTab, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
			{
				return SNew(SDockTab).TabRole(ETabRole::NomadTab)[ SNew(SMCGMainWindow) ];
			}))
			.SetDisplayName(NSLOCTEXT("MCG", "MainTab", "MAADS City Generator"))
			.SetTooltipText(NSLOCTEXT("MCG", "MainTabTip", "Create cities from real map data and browse the MCG library"))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory());
		}
	}

	static inline const FName MainTab = TEXT("MCGMain");

	/** Big "MCG" button on the main level-editor toolbar: opens the MAADS City Generator window. */
	static void RegisterToolbar()
	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.User");
		FToolMenuSection& Section = Menu->FindOrAddSection("MCG");
		FToolMenuEntry Entry = FToolMenuEntry::InitToolBarButton(
			"MCGOpen",
			FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(FTabId(MainTab)); })),
			NSLOCTEXT("MCG", "ToolbarLabel", "MCG"),
			NSLOCTEXT("MCG", "ToolbarTip", "MAADS City Generator: create cities, browse buildings and kits"),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Levels"));
		Entry.StyleNameOverride = "CalloutToolbar";
		Section.AddEntry(Entry);
	}

	static inline const FName LibraryTab = TEXT("MCGAssetLibrary");

	virtual void ShutdownModule() override
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(LibraryTab);
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(MainTab);
		}
		IConsoleManager::Get().UnregisterConsoleObject(ReportCmd);
		IConsoleManager::Get().UnregisterConsoleObject(ValidateCmd);
		IConsoleManager::Get().UnregisterConsoleObject(AuditCmd);
		IConsoleManager::Get().UnregisterConsoleObject(ThumbsCmd);
		IConsoleManager::Get().UnregisterConsoleObject(OpenCmd);
		IConsoleManager::Get().UnregisterConsoleObject(FetchCmd);
		IConsoleManager::Get().UnregisterConsoleObject(MainCmd);
		IConsoleManager::Get().UnregisterConsoleObject(PopulateCmd);
		IConsoleManager::Get().UnregisterConsoleObject(ImportCmd);
		IConsoleManager::Get().UnregisterConsoleObject(InstallCmd);
	}

private:
	static UMCGAssetRegistrySubsystem* Registry()
	{
		return GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr;
	}

	static void Report()
	{
		UMCGAssetRegistrySubsystem* R = Registry();
		if (!R) return;
		R->Refresh();
		for (const FMCGAssetRecord& Rec : R->GetAllRecords())
		{
			UE_LOG(LogMCGEditor, Display, TEXT("%s | %s | cat=%s | kit=%s | %s"), *Rec.AssetId, *Rec.DisplayName, *Rec.CategoryId.ToString(), *Rec.SourceKit, *Rec.DefinitionPath.ToString());
		}
		for (const FString& Issue : R->GetRegistryIssues())
		{
			UE_LOG(LogMCGEditor, Warning, TEXT("Issue: %s"), *Issue);
		}
	}

	static void ValidateAll()
	{
		UMCGAssetRegistrySubsystem* R = Registry();
		if (!R) return;
		R->Refresh();
		int32 Bad = 0;
		for (const FMCGAssetRecord& Rec : R->GetAllRecords())
		{
			const UMCGAssetDefinition* Def = Cast<UMCGAssetDefinition>(Rec.DefinitionPath.TryLoad());
			TArray<FText> Errors;
			if (!Def || !FMCGAssetValidation::ValidateDefinition(*Def, Errors))
			{
				++Bad;
				for (const FText& E : Errors) UE_LOG(LogMCGEditor, Error, TEXT("%s: %s"), *Rec.AssetId, *E.ToString());
			}
		}
		UE_LOG(LogMCGEditor, Display, TEXT("MCG validation: %d invalid, %d registry issues"), Bad, R->GetRegistryIssues().Num());
	}

	static void Audit()
	{
		UMCGAssetRegistrySubsystem* R = Registry();
		if (!R) return;
		R->Refresh();
		TArray<FMCGAuditFinding> Findings;
		int32 Count = 0;
		for (const FMCGAssetRecord& Rec : R->GetAllRecords())
		{
			if (const UMCGAssetDefinition* Def = Cast<UMCGAssetDefinition>(Rec.DefinitionPath.TryLoad()))
			{
				FMCGAssetAudit::AuditDefinition(*Def, Findings);
				++Count;
			}
		}
		for (const FString& Issue : R->GetRegistryIssues())
		{
			Findings.Add({ TEXT("-"), EMCGAuditSeverity::Error, TEXT("Registry"), Issue });
		}
		TMap<FString, int32> ByCheck;
		int32 Errors = 0, Warnings = 0;
		for (const FMCGAuditFinding& F : Findings)
		{
			if (F.Severity == EMCGAuditSeverity::Info) continue;
			ByCheck.FindOrAdd(F.Check)++;
			(F.Severity == EMCGAuditSeverity::Error ? Errors : Warnings)++;
		}
		const FString CsvPath = FPaths::ProjectSavedDir() / TEXT("MCG/IntegrationAudit.csv");
		FFileHelper::SaveStringToFile(FMCGAssetAudit::ToCsv(Findings), *CsvPath);
		UE_LOG(LogMCGEditor, Display, TEXT("MCG audit: %d assets, %d errors, %d warnings -> %s"), Count, Errors, Warnings, *CsvPath);
		for (const TPair<FString, int32>& P : ByCheck)
		{
			UE_LOG(LogMCGEditor, Display, TEXT("MCG audit:   %s: %d"), *P.Key, P.Value);
		}
	}

	/** Loads an OSM file and builds a city blockout actor in the open level. Lat = Max means "use the data's centre". */
	static void BuildBlockout(const FString& Path, double Lat, double Lon)
	{
		bool bOk = false;
		const FString Msg = FMCGCityBuilder::BuildFromFile(Path, Lat, Lon, bOk);
		if (bOk) { UE_LOG(LogMCGEditor, Display, TEXT("MCG blockout built: %s"), *Msg); }
		else { UE_LOG(LogMCGEditor, Error, TEXT("MCG: %s"), *Msg); }
	}

	IConsoleObject* MainCmd = nullptr;
	IConsoleObject* PopulateCmd = nullptr;
	IConsoleObject* FetchCmd = nullptr;
	IConsoleObject* ImportCmd = nullptr;
	IConsoleObject* InstallCmd = nullptr;

	/** Library location: MCG_LIBRARY env, else Settings "LibraryRoot", else the local publisher folder. Folder path or https URL. */
	static FString LibraryLocation()
	{
		FString V = FPlatformMisc::GetEnvironmentVariable(TEXT("MCG_LIBRARY"));
		if (V.IsEmpty() && GConfig) GConfig->GetString(TEXT("MCG.Settings"), TEXT("LibraryRoot"), V, GEditorPerProjectIni);
		return V.IsEmpty() ? FString(TEXT("https://raw.githubusercontent.com/muthurajsnpu0000-code/MAADS-Library/main")) : V;
	}

	/** Download one pack from the library, verify every file (size + SHA-256) and install it as a content plugin. */
	static void InstallPack(const FString& PackId, const FString& InstallRootArg, bool bDrafts)
	{
		TSharedPtr<IMCGLibrarySource> Src = IMCGLibrarySource::Create(LibraryLocation());
		const bool bLocal = !LibraryLocation().StartsWith(TEXT("http"));
		if (bLocal) Src = MakeShared<FMCGLocalFolderSource>(LibraryLocation(), true); // synchronous for the command line
		TSharedRef<IMCGLibrarySource> Source = Src.ToSharedRef();
		Source->FetchText(TEXT("MANIFEST/catalog.json"), [=](bool bOk, const FString& CatText, const FString& Err)
		{
			if (!bOk) { UE_LOG(LogMCGEditor, Error, TEXT("MCG install: no catalogue at %s (%s)"), *Source->Describe(), *Err); return; }
			FMCGCatalog Cat; TArray<FString> Errors;
			FMCGManifest::ParseCatalog(CatText, Cat, Errors, bDrafts);
			const FMCGCatalogPack* Entry = Cat.Packs.FindByPredicate([&](const FMCGCatalogPack& P) { return P.Id == PackId; });
			if (!Entry) { UE_LOG(LogMCGEditor, Error, TEXT("MCG install: pack %s is not in the catalogue%s"), *PackId, bDrafts ? TEXT("") : TEXT(" (drafts hidden: add -drafts)")); return; }
			Source->FetchText(Entry->ManifestPath, [=](bool bOk2, const FString& PackText, const FString& Err2)
			{
				FMCGPackManifest M; TArray<FString> PErrors;
				if (!bOk2 || !FMCGManifest::ParsePack(PackText, M, PErrors))
				{
					UE_LOG(LogMCGEditor, Error, TEXT("MCG install: bad pack manifest %s %s"), *Err2, *FString::Join(PErrors, TEXT("; ")));
					return;
				}
				const FString Want = FString::Printf(TEXT("ue%d.%d"), FEngineVersion::Current().GetMajor(), FEngineVersion::Current().GetMinor());
				FString Key = M.FindPayload(Want) ? Want : FString();
				for (const FMCGPackPayload& P : M.Payloads) if (Key.IsEmpty() && P.Key.StartsWith(TEXT("ue"))) Key = P.Key;
				if (Key.IsEmpty()) { UE_LOG(LogMCGEditor, Error, TEXT("MCG install: %s has no Unreal payload"), *PackId); return; }
				const FString Staging = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MCG/Staging"), PackId, M.Version.ToString());
				const FString Root = InstallRootArg.IsEmpty() ? FMCGPackInstaller::DefaultInstallRoot() : InstallRootArg;
				TSharedRef<FMCGPackDownload> Job = FMCGPackDownload::Create(Source, M, Key, Staging);
				Job->OnFinished = [Job, M, Key, Staging, Root, PackId](EMCGJobState State, const FString& JobErr)
				{
					if (State != EMCGJobState::Completed) { UE_LOG(LogMCGEditor, Error, TEXT("MCG install: download failed: %s"), *JobErr); return; }
					FMCGInstallDatabase Db; const FString DbPath = FMCGInstallDatabase::DefaultPath(); Db.Load(DbPath);
					FMCGInstallOptions Opt;
					if (TSharedPtr<IPlugin> Me = IPluginManager::Get().FindPlugin(TEXT("MAADSCityGenerator"))) FMCGVersion::Parse(Me->GetDescriptor().VersionName, Opt.PluginVersion);
					FMCGInstallReport R = FMCGPackInstaller::Install(M, Key, Staging, Root, Db, Opt);
					if (R.bOk) Db.Save(DbPath);
					UE_LOG(LogMCGEditor, Display, TEXT("[MCGINSTALL] %s %s (%s) -> %s: %s, %d files written, %d unchanged, %d conflicts%s"),
						*PackId, *M.Version.ToString(), *Key, *Root, R.bOk ? TEXT("OK") : TEXT("FAILED"), R.FilesWritten, R.FilesUnchanged, R.Conflicts.Num(),
						R.Errors.Num() ? *(TEXT(" | ") + FString::Join(R.Errors, TEXT("; "))) : TEXT(""));
				};
				Job->OnProgress = [](const FMCGDownloadProgress& P) { if (P.FileIndex % 10 == 0) UE_LOG(LogMCGEditor, Display, TEXT("MCG install: %d/%d files, %.0f%%"), P.FileIndex, P.FileCount, P.Fraction() * 100.f); };
				Job->Start();
			});
		});
	}
	IConsoleObject* AuditCmd = nullptr;
	IConsoleObject* ThumbsCmd = nullptr;
	IConsoleObject* OpenCmd = nullptr;
	IConsoleObject* ReportCmd = nullptr;
	IConsoleObject* ValidateCmd = nullptr;
};

IMPLEMENT_MODULE(FMCGEditorModule, MCGEditor)
