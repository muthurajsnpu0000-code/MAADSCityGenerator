#include "Misc/AutomationTest.h"
#include "MCGSha256.h"
#include "MCGManifest.h"
#include "MCGLibrarySource.h"
#include "MCGPackDownload.h"
#include "MCGPackInstaller.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MCGOsm.h"
#include "MCGCityBlockout.h"
#include "Editor.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace MCGLibTest
{
	const FString PackId = TEXT("maads.test.pack");

	FString Sandbox() { return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MCGTest")); }

	void Put(const FString& Path, const FString& Text)
	{
		FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	struct FFile { FString Path; FString Text; };

	/** Writes payload files into Library/PACKS/<id>/<ver>/ue5.7 and returns pack.json text. */
	FString BuildPack(const FString& Lib, const FString& Version, const TArray<FFile>& Files, const TArray<FString>& Assets, const FString& MinMcg = TEXT("0.1.0"))
	{
		FString FilesJson;
		for (const FFile& F : Files)
		{
			const FString Abs = FPaths::Combine(Lib, TEXT("PACKS"), PackId, Version, TEXT("ue5.7"), F.Path);
			Put(Abs, F.Text);
			const FTCHARToUTF8 U(*F.Text);
			FilesJson += FString::Printf(TEXT("%s{\"path\":\"%s\",\"size\":%d,\"sha256\":\"%s\"}"),
				FilesJson.IsEmpty() ? TEXT("") : TEXT(","), *F.Path, U.Length(), *FMCGSha256::HashString(F.Text));
		}
		FString AssetsJson;
		for (const FString& A : Assets) AssetsJson += (AssetsJson.IsEmpty() ? TEXT("\"") : TEXT(",\"")) + A + TEXT("\"");
		return FString::Printf(TEXT("{\"schema\":\"maads.pack/1\",\"id\":\"%s\",\"version\":\"%s\",\"min_mcg\":\"%s\",")
			TEXT("\"payloads\":{\"ue5.7\":{\"mount\":\"/MCGPack_Test\",\"files\":[%s]}},\"assets\":[%s],")
			TEXT("\"licence\":{\"id\":\"MAADS-EULA-1.0\",\"redistributable\":true}}"), *PackId, *Version, *MinMcg, *FilesJson, *AssetsJson);
	}

	TArray<FFile> V1Files()
	{
		return {
			{ TEXT("MCGPack_Test.uplugin"), TEXT("{\"FileVersion\":3,\"FriendlyName\":\"MCG Test Pack\",\"CanContainContent\":true}") },
			{ TEXT("Content/Meshes/shell.txt"), FString::ChrN(3000, 'S') },
			{ TEXT("Content/Meshes/sign.txt"), TEXT("sign v1") },
			{ TEXT("Content/old.txt"), TEXT("dropped in v2") } };
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGShaTest, "MCG.Library.Sha256", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGShaTest::RunTest(const FString&)
{
	TestEqual(TEXT("empty"), FMCGSha256::HashString(TEXT("")), FString(TEXT("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855")));
	TestEqual(TEXT("abc"), FMCGSha256::HashString(TEXT("abc")), FString(TEXT("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")));
	TestEqual(TEXT("two blocks"), FMCGSha256::HashString(TEXT("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")),
		FString(TEXT("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1")));
	const FString P = FPaths::Combine(MCGLibTest::Sandbox(), TEXT("sha.txt"));
	MCGLibTest::Put(P, TEXT("abc"));
	TestEqual(TEXT("file"), FMCGSha256::HashFile(P), FMCGSha256::HashString(TEXT("abc")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGManifestTest, "MCG.Library.Manifest", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGManifestTest::RunTest(const FString&)
{
	FMCGVersion A, B;
	TestTrue(TEXT("parse"), FMCGVersion::Parse(TEXT("1.2.10"), A));
	TestTrue(TEXT("parse2"), FMCGVersion::Parse(TEXT("1.10.0"), B));
	TestTrue(TEXT("compare numeric not text"), A < B);
	TestFalse(TEXT("reject 1.2"), FMCGVersion::Parse(TEXT("1.2"), A));
	TestFalse(TEXT("reject prerelease"), FMCGVersion::Parse(TEXT("1.2.3-beta"), A));

	FString Why;
	TestTrue(TEXT("normal path"), FMCGManifest::IsSafePayloadPath(TEXT("Content/Meshes/SM_A.uasset"), Why));
	TestFalse(TEXT("parent dir"), FMCGManifest::IsSafePayloadPath(TEXT("Content/../../evil.uasset"), Why));
	TestFalse(TEXT("absolute"), FMCGManifest::IsSafePayloadPath(TEXT("C:/Windows/x.uasset"), Why));
	TestFalse(TEXT("code folder"), FMCGManifest::IsSafePayloadPath(TEXT("Binaries/Win64/x.uasset"), Why));
	TestFalse(TEXT("dll"), FMCGManifest::IsSafePayloadPath(TEXT("Content/x.dll"), Why));
	TestTrue(TEXT("pack id"), FMCGManifest::IsValidPackId(TEXT("maads.blr.street-props")));
	TestFalse(TEXT("bad pack id"), FMCGManifest::IsValidPackId(TEXT("Shops")));

	const FString Catalog = TEXT("{\"schema\":\"maads.catalog/1\",\"packs\":[")
		TEXT("{\"id\":\"maads.blr.shops\",\"version\":\"1.0.0\",\"status\":\"published\",\"manifest\":\"packs/maads.blr.shops/1.0.0/pack.json\"},")
		TEXT("{\"id\":\"maads.blr.wip\",\"version\":\"0.1.0\",\"status\":\"draft\",\"manifest\":\"packs/maads.blr.wip/0.1.0/pack.json\"}],")
		TEXT("\"assets\":[{\"id\":\"MCG-SHOP-001\",\"pack\":\"maads.blr.shops\",\"name\":\"Udupi Darshini\",\"dimensions_cm\":[480,320,420]},")
		TEXT("{\"id\":\"MCG-WIP-001\",\"pack\":\"maads.blr.wip\"}]}");
	FMCGCatalog Cat;
	TArray<FString> Errors;
	TestTrue(TEXT("catalog parses"), FMCGManifest::ParseCatalog(Catalog, Cat, Errors));
	TestEqual(TEXT("draft pack hidden"), Cat.Packs.Num(), 1);
	TestEqual(TEXT("draft asset hidden"), Cat.Assets.Num(), 1);
	TestEqual(TEXT("dimensions"), Cat.Assets[0].DimensionsCm.X, 480.0);
	FMCGCatalog All;
	FMCGManifest::ParseCatalog(Catalog, All, Errors, true);
	TestEqual(TEXT("publisher sees drafts"), All.Packs.Num(), 2);

	const FString Bad = TEXT("{\"schema\":\"maads.pack/1\",\"id\":\"maads.test.bad\",\"version\":\"1.0.0\",")
		TEXT("\"payloads\":{\"ue5.7\":{\"mount\":\"/MCGPack_Bad\",\"files\":[{\"path\":\"../x.uasset\",\"size\":1,\"sha256\":\"00\"}]}},")
		TEXT("\"licence\":{\"redistributable\":false}}");
	FMCGPackManifest PM;
	Errors.Reset();
	TestFalse(TEXT("bad pack rejected"), FMCGManifest::ParsePack(Bad, PM, Errors));
	auto Has = [&Errors](const TCHAR* S) { return Errors.ContainsByPredicate([S](const FString& E) { return E.Contains(S); }); };
	TestTrue(TEXT("unsafe path reported"), Has(TEXT("unsafe file")));
	TestTrue(TEXT("no descriptor reported"), Has(TEXT(".uplugin")));
	TestTrue(TEXT("licence reported"), Has(TEXT("redistribution")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGDownloadInstallTest, "MCG.Library.DownloadAndInstall", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGDownloadInstallTest::RunTest(const FString&)
{
	using namespace MCGLibTest;
	IFileManager& FM = IFileManager::Get();
	const FString Root = Sandbox();
	FM.DeleteDirectory(*Root, false, true);
	const FString Lib = FPaths::Combine(Root, TEXT("Library"));
	const FString Staging = FPaths::Combine(Root, TEXT("Staging"));
	const FString InstallRoot = FPaths::Combine(Root, TEXT("Project/Plugins/MAADS"));
	const FString DbPath = FPaths::Combine(Root, TEXT("Project/Config/MCG/InstalledPacks.json"));
	const FString Target = FPaths::Combine(InstallRoot, TEXT("MCGPack_Test"));
	TSharedRef<IMCGLibrarySource> Source = MakeShared<FMCGLocalFolderSource>(Lib, true);

	FMCGPackManifest V1;
	TArray<FString> Errors;
	TestTrue(TEXT("v1 manifest valid"), FMCGManifest::ParsePack(BuildPack(Lib, TEXT("1.0.0"), V1Files(), { TEXT("MCG-TEST-001") }), V1, Errors));
	for (const FString& E : Errors) AddError(E);

	// Resume: half of shell.txt is already on disk from an "interrupted" run.
	Put(FPaths::Combine(Staging, TEXT("Content/Meshes/shell.txt.part")), FString::ChrN(1500, 'S'));

	// Cancel during the first file, then retry.
	TSharedRef<FMCGPackDownload> Job = FMCGPackDownload::Create(Source, V1, TEXT("ue5.7"), Staging);
	bool bCancelOnce = true;
	Job->OnProgress = [&](const FMCGDownloadProgress&) { if (bCancelOnce) { bCancelOnce = false; Job->Cancel(); } };
	Job->Start();
	TestEqual(TEXT("cancelled"), (int32)Job->GetState(), (int32)EMCGJobState::Cancelled);
	Job->Retry();
	TestEqual(TEXT("retry completes"), (int32)Job->GetState(), (int32)EMCGJobState::Completed);
	TestEqual(TEXT("all bytes"), Job->GetProgress().BytesDone, V1.Payloads[0].TotalBytes());
	TestFalse(TEXT("no part files left"), FM.FileExists(*FPaths::Combine(Staging, TEXT("Content/Meshes/shell.txt.part"))));

	// Install v1.
	FMCGInstallDatabase Db;
	FMCGInstallOptions Opt;
	FMCGVersion::Parse(TEXT("0.2.0"), Opt.PluginVersion);
	FMCGInstallReport R1 = FMCGPackInstaller::Install(V1, TEXT("ue5.7"), Staging, InstallRoot, Db, Opt);
	for (const FString& E : R1.Errors) AddError(E);
	TestTrue(TEXT("v1 installed"), R1.bOk);
	TestTrue(TEXT("descriptor present"), FM.FileExists(*FPaths::Combine(Target, TEXT("MCGPack_Test.uplugin"))));
	TestTrue(TEXT("db saved"), Db.Save(DbPath));
	FMCGInstallDatabase Db2;
	Db2.Load(DbPath);
	TestTrue(TEXT("db reloads"), Db2.Find(PackId) && Db2.Find(PackId)->Version.ToString() == TEXT("1.0.0"));

	// User edits sign.txt; v2 changes sign.txt and shell.txt, drops old.txt.
	Put(FPaths::Combine(Target, TEXT("Content/Meshes/sign.txt")), TEXT("my custom sign"));
	TArray<FFile> V2Files = V1Files();
	V2Files.RemoveAt(3);
	V2Files[1].Text = FString::ChrN(3000, 'T');
	V2Files[2].Text = TEXT("sign v2");
	V2Files.Add({ TEXT("Content/Meshes/new.txt"), TEXT("new in v2") });
	FMCGPackManifest V2;
	Errors.Reset();
	FMCGManifest::ParsePack(BuildPack(Lib, TEXT("1.1.0"), V2Files, { TEXT("MCG-TEST-001"), TEXT("MCG-TEST-002") }), V2, Errors);

	// Only changed files download: the unchanged descriptor is reused from the install.
	int64 Downloaded = 0;
	TSharedRef<FMCGPackDownload> Job2 = FMCGPackDownload::Create(Source, V2, TEXT("ue5.7"), Staging, Target);
	Job2->Start();
	TestEqual(TEXT("v2 download completes"), (int32)Job2->GetState(), (int32)EMCGJobState::Completed);
	TestFalse(TEXT("unchanged descriptor not re-downloaded"), FM.FileExists(*FPaths::Combine(Staging, TEXT("MCGPack_Test.uplugin"))));

	FMCGInstallReport R2 = FMCGPackInstaller::Install(V2, TEXT("ue5.7"), Staging, InstallRoot, Db2, Opt);
	for (const FString& E : R2.Errors) AddError(E);
	TestTrue(TEXT("v2 installed"), R2.bOk);
	FString Sign;
	FFileHelper::LoadFileToString(Sign, *FPaths::Combine(Target, TEXT("Content/Meshes/sign.txt")));
	TestEqual(TEXT("user edit kept"), Sign, FString(TEXT("my custom sign")));
	TestTrue(TEXT("new version beside it"), FM.FileExists(*FPaths::Combine(Target, TEXT("Content/Meshes/sign.txt.mcgnew"))));
	TestTrue(TEXT("conflict reported"), R2.Conflicts.Contains(TEXT("Content/Meshes/sign.txt")));
	TestTrue(TEXT("orphan reported"), R2.Orphans.Contains(TEXT("Content/old.txt")));
	TestTrue(TEXT("orphan not deleted"), FM.FileExists(*FPaths::Combine(Target, TEXT("Content/old.txt"))));
	FString Shell;
	FFileHelper::LoadFileToString(Shell, *FPaths::Combine(Target, TEXT("Content/Meshes/shell.txt")));
	TestTrue(TEXT("unmodified file updated"), Shell.StartsWith(TEXT("TTT")));

	// Downgrade, plugin too old, and duplicate asset IDs are refused.
	FMCGInstallReport R3 = FMCGPackInstaller::Install(V1, TEXT("ue5.7"), Staging, InstallRoot, Db2, Opt);
	TestFalse(TEXT("downgrade refused"), R3.bOk);
	FMCGPackManifest Other = V2;
	Other.Id = TEXT("maads.test.other");
	FMCGInstallReport R4 = FMCGPackInstaller::Install(Other, TEXT("ue5.7"), Staging, InstallRoot, Db2, Opt);
	TestTrue(TEXT("duplicate asset id refused"), !R4.bOk && R4.Errors.Num() > 0 && R4.Errors[0].Contains(TEXT("already provided")));
	FMCGInstallOptions Old = Opt;
	FMCGVersion::Parse(TEXT("0.0.1"), Old.PluginVersion);
	FMCGInstallReport R5 = FMCGPackInstaller::Install(V2, TEXT("ue5.7"), Staging, InstallRoot, Db2, Old);
	TestFalse(TEXT("old plugin refused"), R5.bOk);

	// A damaged library file fails its checksum and is never installed.
	FMCGPackManifest V3;
	Errors.Reset();
	TArray<FFile> V3Files = V2Files;
	V3Files[2].Text = TEXT("sign v3");
	FMCGManifest::ParsePack(BuildPack(Lib, TEXT("1.2.0"), V3Files, { TEXT("MCG-TEST-001"), TEXT("MCG-TEST-002") }), V3, Errors);
	Put(FPaths::Combine(Lib, TEXT("PACKS"), PackId, TEXT("1.2.0/ue5.7/Content/Meshes/sign.txt")), TEXT("tampered"));
	const FString Staging3 = Staging + TEXT("3");
	TSharedRef<FMCGPackDownload> Job3 = FMCGPackDownload::Create(Source, V3, TEXT("ue5.7"), Staging3, Target);
	Job3->Start();
	TestEqual(TEXT("checksum failure"), (int32)Job3->GetState(), (int32)EMCGJobState::Failed);
	TestTrue(TEXT("error names the file"), Job3->GetError().Contains(TEXT("sign.txt")));
	FMCGInstallReport R6 = FMCGPackInstaller::Install(V3, TEXT("ue5.7"), Staging3, InstallRoot, Db2, Opt);
	TestFalse(TEXT("incomplete download not installable"), R6.bOk);
	TestEqual(TEXT("record still says 1.1.0"), Db2.Find(PackId)->Version.ToString(), FString(TEXT("1.1.0")));

	FM.DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGBlockoutTest, "MCG.Blockout.FromOsm", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGBlockoutTest::RunTest(const FString&)
{
	// A 20 m x 10 m shop with 3 levels, a residential road, a footpath (ignored) and a landuse zone.
	const FString Xml = TEXT("<?xml version='1.0'?><osm version='0.6'>")
		TEXT("<node id='1' lat='12.97000' lon='77.59000'/><node id='2' lat='12.97000' lon='77.590184'/>")
		TEXT("<node id='3' lat='12.96991' lon='77.590184'/><node id='4' lat='12.96991' lon='77.59000'/>")
		TEXT("<node id='5' lat='12.9698' lon='77.5895'/><node id='6' lat='12.9698' lon='77.5910'/>")
		TEXT("<way id='100'><nd ref='1'/><nd ref='2'/><nd ref='3'/><nd ref='4'/><nd ref='1'/><tag k='building' v='retail'/><tag k='building:levels' v='3'/></way>")
		TEXT("<way id='200'><nd ref='5'/><nd ref='6'/><tag k='highway' v='residential'/></way>")
		TEXT("<way id='201'><nd ref='5'/><nd ref='6'/><tag k='highway' v='footway'/></way>")
		TEXT("</osm>");
	FMCGOsmData Data;
	FString Err;
	if (!TestTrue(TEXT("parse"), FMCGOsmData::ParseXml(Xml, Data, Err))) { AddError(Err); return false; }
	TestEqual(TEXT("nodes"), Data.Nodes.Num(), 6);
	TestEqual(TEXT("ways"), Data.Ways.Num(), 3);

	FMCGGeoOrigin O{ 12.97, 77.59 };
	const FVector2D East = O.ToLocal(12.97, 77.590184);
	TestTrue(TEXT("~20 m east"), FMath::IsNearlyEqual(East.X, 2000.0, 30.0) && FMath::IsNearlyZero(East.Y, 1.0));
	const FVector2D South = O.ToLocal(12.96991, 77.59);
	TestTrue(TEXT("~10 m south is +Y"), FMath::IsNearlyEqual(South.Y, 995.0, 20.0));

	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("world"), World)) return false;
	AMCGCityBlockout* A = World->SpawnActor<AMCGCityBlockout>();
	A->BuildFromOsm(Data, 12.97, 77.59, TEXT("test"));
	TestEqual(TEXT("one building"), A->Buildings.Num(), 1);
	TestEqual(TEXT("footpath skipped"), A->Roads.Num(), 1);
	if (A->Buildings.Num())
	{
		const FMCGBlockoutBuilding& B = A->Buildings[0];
		TestEqual(TEXT("stable id"), B.StableId, FString(TEXT("OSM-W100")));
		TestEqual(TEXT("commercial zone"), B.Zone, FName(TEXT("Commercial")));
		TestEqual(TEXT("3 levels -> 9.6 m"), B.HeightCm, 960.f);
		TestTrue(TEXT("~200 m2"), FMath::IsNearlyEqual(B.AreaCm2() / 10000.f, 200.f, 10.f));
	}
	// Locked buildings survive regeneration untouched.
	A->Buildings[0].bLocked = true;
	A->Buildings[0].ReplacedWithAssetId = TEXT("MCG-SHOP-001");
	A->BuildFromOsm(Data, 12.97, 77.59, TEXT("test"));
	TestEqual(TEXT("locked kept"), A->Buildings[0].ReplacedWithAssetId, FString(TEXT("MCG-SHOP-001")));
	A->Destroy();
	return true;
}

#endif
