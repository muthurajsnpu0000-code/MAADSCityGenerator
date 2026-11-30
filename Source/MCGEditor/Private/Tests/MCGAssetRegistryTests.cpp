#include "Misc/AutomationTest.h"
#include "MCGAssetDefinition.h"
#include "MCGAssetCategory.h"
#include "MCGAssetRegistrySubsystem.h"
#include "AssetRegistry/AssetData.h"
#include "Engine/StaticMesh.h"
#include "SMCGAssetBrowser.h"
#include "MCGAssetAudit.h"
#include "Framework/Docking/TabManager.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace MCGTest
{
	static UMCGAssetCategory* MakeCategory(FName Id)
	{
		UMCGAssetCategory* C = NewObject<UMCGAssetCategory>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UMCGAssetCategory::StaticClass()));
		C->CategoryId = Id;
		return C;
	}

	static UMCGAssetDefinition* MakeDef(const FString& Id, UMCGAssetCategory* Cat, EMCGAssetType Type)
	{
		UMCGAssetDefinition* D = NewObject<UMCGAssetDefinition>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UMCGAssetDefinition::StaticClass()));
		D->AssetId = Id;
		D->DisplayName = FText::FromString(Id);
		D->Category = Cat;
		D->AssetType = Type;
		D->SourceKit = TEXT("BCB-01");
		D->Licence = TEXT("MAADS internal");
		if (Type != EMCGAssetType::CompleteBuilding)
		{
			D->Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));
		}
		return D;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGAssetIdTest, "MCG.Registry.AssetIdFormat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGAssetIdTest::RunTest(const FString&)
{
	TestTrue(TEXT("building id"), FMCGAssetValidation::IsValidAssetId(TEXT("MCG-BLD-RES-001")));
	TestTrue(TEXT("mesh id"), FMCGAssetValidation::IsValidAssetId(TEXT("MCG-MESH-WIN-001")));
	TestFalse(TEXT("two-digit number"), FMCGAssetValidation::IsValidAssetId(TEXT("MCG-ELEC-01")));
	TestFalse(TEXT("lower case"), FMCGAssetValidation::IsValidAssetId(TEXT("mcg-bld-res-001")));
	TestFalse(TEXT("no number"), FMCGAssetValidation::IsValidAssetId(TEXT("MCG-BLD-RES")));
	TestFalse(TEXT("empty"), FMCGAssetValidation::IsValidAssetId(TEXT("")));
	TestTrue(TEXT("category"), FMCGAssetValidation::IsValidCategoryId(TEXT("BLD-RES")));
	TestFalse(TEXT("bad category"), FMCGAssetValidation::IsValidCategoryId(TEXT("bld res")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGDefinitionValidationTest, "MCG.Registry.DefinitionValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGDefinitionValidationTest::RunTest(const FString&)
{
	UMCGAssetCategory* Cat = MCGTest::MakeCategory(TEXT("MESH-WIN"));
	TArray<FText> Errors;

	UMCGAssetDefinition* Good = MCGTest::MakeDef(TEXT("MCG-MESH-WIN-001"), Cat, EMCGAssetType::KitMesh);
	TestTrue(TEXT("valid kit mesh"), FMCGAssetValidation::ValidateDefinition(*Good, Errors));

	UMCGAssetDefinition* NoMesh = MCGTest::MakeDef(TEXT("MCG-MESH-WIN-002"), Cat, EMCGAssetType::KitMesh);
	NoMesh->Mesh.Reset();
	Errors.Reset();
	TestFalse(TEXT("kit mesh without mesh"), FMCGAssetValidation::ValidateDefinition(*NoMesh, Errors));

	UMCGAssetDefinition* EmptyBuilding = MCGTest::MakeDef(TEXT("MCG-BLD-RES-001"), Cat, EMCGAssetType::CompleteBuilding);
	Errors.Reset();
	TestFalse(TEXT("empty building"), FMCGAssetValidation::ValidateDefinition(*EmptyBuilding, Errors));

	EmptyBuilding->Pieces.Add({ TEXT("MCG-MESH-WIN-001"), FTransform::Identity });
	Errors.Reset();
	TestTrue(TEXT("building made of pieces"), FMCGAssetValidation::ValidateDefinition(*EmptyBuilding, Errors));

	EmptyBuilding->Pieces.Add({ TEXT("MCG-BLD-RES-001"), FTransform::Identity });
	Errors.Reset();
	TestFalse(TEXT("self-referencing building"), FMCGAssetValidation::ValidateDefinition(*EmptyBuilding, Errors));

	Good->DimensionsCm = FVector(0, 100, 100);
	Errors.Reset();
	TestFalse(TEXT("zero dimension"), FMCGAssetValidation::ValidateDefinition(*Good, Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGRegistryIndexTest, "MCG.Registry.IndexAndQuery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGRegistryIndexTest::RunTest(const FString&)
{
	UMCGAssetCategory* Win = MCGTest::MakeCategory(TEXT("MESH-WIN"));
	UMCGAssetCategory* Res = MCGTest::MakeCategory(TEXT("BLD-RES"));

	UMCGAssetDefinition* WinDef = MCGTest::MakeDef(TEXT("MCG-MESH-WIN-001"), Win, EMCGAssetType::KitMesh);
	UMCGAssetDefinition* Dup = MCGTest::MakeDef(TEXT("MCG-MESH-WIN-001"), Win, EMCGAssetType::KitMesh);
	UMCGAssetDefinition* Bld = MCGTest::MakeDef(TEXT("MCG-BLD-RES-001"), Res, EMCGAssetType::CompleteBuilding);
	Bld->Pieces.Add({ TEXT("MCG-MESH-WIN-001"), FTransform::Identity });
	Bld->Pieces.Add({ TEXT("MCG-MESH-DOR-001"), FTransform::Identity }); // missing on purpose
	UMCGAssetDefinition* BadId = MCGTest::MakeDef(TEXT("bad"), Win, EMCGAssetType::KitMesh);

	TArray<FAssetData> Data = { FAssetData(WinDef), FAssetData(Dup), FAssetData(Bld), FAssetData(BadId) };

	UMCGAssetRegistrySubsystem* Reg = NewObject<UMCGAssetRegistrySubsystem>();
	Reg->RebuildFromAssetData(Data);

	TestEqual(TEXT("two unique valid ids registered"), Reg->GetAllRecords().Num(), 2);
	FMCGAssetRecord Rec;
	TestTrue(TEXT("find building"), Reg->FindRecord(TEXT("MCG-BLD-RES-001"), Rec));
	TestEqual(TEXT("category from tag"), Rec.CategoryId, FName(TEXT("BLD-RES")));
	TestEqual(TEXT("query by category"), Reg->Query(TEXT("MESH-WIN"), FString(), FString()).Num(), 1);
	TestEqual(TEXT("query by kit"), Reg->Query(NAME_None, TEXT("bcb-01"), FString()).Num(), 2);
	TestEqual(TEXT("text search"), Reg->Query(NAME_None, FString(), TEXT("RES")).Num(), 1);

	const TArray<FString> Issues = Reg->GetRegistryIssues();
	auto HasIssue = [&Issues](const TCHAR* Needle) { return Issues.ContainsByPredicate([Needle](const FString& S) { return S.Contains(Needle); }); };
	TestTrue(TEXT("duplicate reported"), HasIssue(TEXT("Duplicate Asset ID MCG-MESH-WIN-001")));
	TestTrue(TEXT("missing piece reported"), HasIssue(TEXT("MCG-MESH-DOR-001 is not registered")));
	TestTrue(TEXT("bad id reported"), HasIssue(TEXT("invalid or missing Asset ID 'bad'")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGAuditTest, "MCG.Integrate.AuditMesh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGAuditTest::RunTest(const FString&)
{
	// Engine cube: 100 cm, centred pivot, named "Cube", 1 slot, 1 LOD.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("cube"), Cube)) return false;

	UMCGAssetCategory* Cat = MCGTest::MakeCategory(TEXT("COMP"));
	UMCGAssetDefinition* Def = MCGTest::MakeDef(TEXT("MCG-TEST-001"), Cat, EMCGAssetType::KitMesh);
	Def->Pivot = EMCGPivot::Center;
	Def->Collision = EMCGCollision::None;
	Def->Quality = EMCGQuality::Draft;
	Def->MaterialSlots.Add({ Cube->GetStaticMaterials()[0].MaterialSlotName, nullptr });

	auto Has = [](const TArray<FMCGAuditFinding>& F, const TCHAR* Check) { return F.ContainsByPredicate([Check](const FMCGAuditFinding& X) { return X.Check == Check; }); };

	TArray<FMCGAuditFinding> Good;
	FMCGAssetAudit::AuditMesh(Def->AssetId, *Def, *Cube, Good);
	TestTrue(TEXT("naming flagged (Cube has no SM_)"), Has(Good, TEXT("Naming")));
	TestFalse(TEXT("centred pivot accepted"), Has(Good, TEXT("Pivot")));
	TestFalse(TEXT("100 cm dimensions match"), Has(Good, TEXT("Dimensions")));
	TestFalse(TEXT("scale ok"), Has(Good, TEXT("Scale")));
	TestFalse(TEXT("slots match"), Has(Good, TEXT("Materials")));

	Def->Pivot = EMCGPivot::BottomLeftOuter;
	Def->DimensionsCm = FVector(400, 100, 100);
	Def->Quality = EMCGQuality::Production;
	TArray<FMCGAuditFinding> Bad;
	FMCGAssetAudit::AuditMesh(Def->AssetId, *Def, *Cube, Bad);
	TestTrue(TEXT("wrong pivot flagged"), Has(Bad, TEXT("Pivot")));
	TestTrue(TEXT("wrong dimensions flagged"), Has(Bad, TEXT("Dimensions")));
	TestTrue(TEXT("production without LOD2 flagged"), Has(Bad, TEXT("LODs")));
	TestTrue(TEXT("csv has header"), FMCGAssetAudit::ToCsv(Bad).StartsWith(TEXT("AssetId,Severity")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMCGLibraryTabTest, "MCG.Editor.AssetLibraryTab",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMCGLibraryTabTest::RunTest(const FString&)
{
	TestTrue(TEXT("tab spawner registered"), FGlobalTabmanager::Get()->HasTabSpawner(TEXT("MCGAssetLibrary")));
	TSharedRef<SMCGAssetBrowser> Browser = SNew(SMCGAssetBrowser); // builds against the live registry, loads no meshes
	TestTrue(TEXT("browser constructed"), Browser->GetChildren()->Num() > 0);
	return true;
}

#endif
