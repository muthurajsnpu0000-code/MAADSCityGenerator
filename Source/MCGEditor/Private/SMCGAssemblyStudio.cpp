#include "SMCGAssemblyStudio.h"
#include "SMCGPreviewViewport.h"
#include "SMCGThumbnail.h"
#include "SMCGLivery.h"
#include "MCGStyle.h"
#include "MCGAssetRegistrySubsystem.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MCGAssembly"

namespace MCGAS
{
	using namespace MCGStyle::Dash;
	FSlateFontInfo H(float Px) { return MCGStyle::Heading(MCGStyle::Px(Px)); }
	FSlateFontInfo BF(float Px, bool bStrong = false) { return MCGStyle::Body(MCGStyle::Px(Px), bStrong); }

	TSharedRef<SWidget> Panel(TSharedRef<SWidget> C, FMargin Pad = FMargin(14))
	{
		return SNew(SBorder).BorderImage(MCGStyle::Round(14)).BorderBackgroundColor(PanelStroke).Padding(1)
			[SNew(SBorder).BorderImage(MCGStyle::Round(13)).BorderBackgroundColor(PanelFill).Padding(Pad)[C]];
	}
	TSharedRef<SWidget> Btn(const FText& L, TFunction<void()> Do, TFunction<bool()> On = nullptr, bool bPrimary = false, float Px = 13, FMargin Pad = FMargin(12, 7))
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).OnClicked_Lambda([Do]() { Do(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(8)).Padding(1)
				.BorderBackgroundColor_Lambda([On, bPrimary]() { return bPrimary || (On && On()) ? Accent : ItemStroke; })
				[
					SNew(SBorder).BorderImage(MCGStyle::Round(7)).Padding(Pad).HAlign(HAlign_Center)
					.BorderBackgroundColor_Lambda([On, bPrimary]() { return bPrimary ? Accent : (On && On()) ? TabFill : ItemFill; })
					[SNew(STextBlock).Text(L).Font(BF(Px, true)).ColorAndOpacity_Lambda([On, bPrimary]() { return FSlateColor(bPrimary ? OnAccent : (On && On()) ? TabText : DWhite); })]
				]
			];
	}
	FString Nice(FString P)
	{
		P.RemoveFromStart(TEXT("MC_")); P.RemoveFromStart(TEXT("WT_")); P.ReplaceInline(TEXT("_4m"), TEXT("")); P.ReplaceInline(TEXT("_"), TEXT(" "));
		return P;
	}
	struct FCat { const TCHAR* Name; TArray<FString> Pieces; };
	const TArray<FCat>& Cats()
	{
		static TArray<FCat> C = {
			{ TEXT("Walls"), { TEXT("MC_Wall_Plain_4m"), TEXT("MC_Wall_Window_4m"), TEXT("MC_Wall_Door_4m"), TEXT("MC_Wall_BalconyDoor_4m") } },
			{ TEXT("Balconies"), { TEXT("MC_Balcony_MSRailing"), TEXT("MC_Balcony_SSRailing"), TEXT("MC_Balcony_GlassRailing"), TEXT("MC_Balcony_GrillCage"), TEXT("MC_Balcony_RCC"), TEXT("MC_Balcony_Enclosed") } },
			{ TEXT("Shop Awnings"), { TEXT("MC_Awning_MetalSheet"), TEXT("MC_Awning_FabricSolid"), TEXT("MC_Awning_Polycarbonate"), TEXT("MC_Awning_Retractable") } },
			{ TEXT("Shop Signs"), { TEXT("MC_Sign_Board_darshini"), TEXT("MC_Sign_Board_bakery"), TEXT("MC_Sign_Board_hardware"), TEXT("MC_Sign_Board_sweets") } },
			{ TEXT("Water Tanks"), { TEXT("WT_WaterTank_500L_Black"), TEXT("WT_WaterTank_1000L_Black"), TEXT("WT_WaterTank_1000L_BlackDusty"), TEXT("WT_WaterTank_1000L_Blue"),
				TEXT("WT_WaterTank_1000L_Cream"), TEXT("WT_WaterTank_1000L_Green"), TEXT("WT_WaterTank_1000L_Yellow"), TEXT("WT_WaterTank_2000L_Black") } } };
		return C;
	}
	FSoftObjectPath ThumbFor(const FString& Piece)
	{
		static TMap<FString, FSoftObjectPath> Map;
		if (Map.Num() == 0)
			if (UMCGAssetRegistrySubsystem* R = GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr)
				for (const FMCGAssetRecord& Rec : R->GetAllRecords())
				{
					FString M = Rec.MeshPath.GetAssetName(); M.RemoveFromStart(TEXT("SM_"));
					if (!M.IsEmpty()) Map.Add(M, Rec.ThumbnailPath);
				}
		const FSoftObjectPath* P = Map.Find(Piece); return P ? *P : FSoftObjectPath();
	}
}
using namespace MCGAS;

void SMCGAssemblyStudio::Construct(const FArguments&)
{
	B = FMCGAsmBuilding::Preset(TEXT("Standard"));
	auto Section = [](const FText& T) { return SNew(STextBlock).Text(T).Font(BF(15, true)).ColorAndOpacity(DWhite); };

	ChildSlot
	[
		SNew(SBox).Padding(10)
		[
			SNew(SHorizontalBox)
			// ---------------- Component library
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
			[
				SNew(SBox).WidthOverride(400)
				[
					Panel(SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[SNew(STextBlock).Text(LOCTEXT("Lib", "Component Library")).Font(H(22)).ColorAndOpacity(DWhite)]
						+ SVerticalBox::Slot().FillHeight(1.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(140)[SAssignNew(CatBox, SVerticalBox)]]
							+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(PieceGrid, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6))]]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
						[SNew(STextBlock).Font(BF(12)).ColorAndOpacity(DMuted).AutoWrapText(true)
							.Text(LOCTEXT("How", "Pick a floor and bay on the right, then click a wall here. Balconies, awnings and signs apply to the selected floor; tanks to the roof."))])
				]
			]
			// ---------------- Preview
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 10, 0)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.f)[Panel(SAssignNew(Preview, SMCGPreviewViewport), FMargin(6))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
				[Panel(SNew(STextBlock).Font(BF(15, true)).ColorAndOpacity(DWhite).Text_Lambda([this]() { return StatsText(); }), FMargin(18, 14))]
			]
			// ---------------- Assembly panel
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(380)
				[
					Panel(SNew(SScrollBox) + SScrollBox::Slot()
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Asm", "Assembly")).Font(H(24)).ColorAndOpacity(DWhite)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 6)[Section(LOCTEXT("Var", "Variants"))]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)[Btn(LOCTEXT("V1", "Standard"), [this]() { B = FMCGAsmBuilding::Preset(TEXT("Standard")); Changed(true); }, [this]() { return B.Name == TEXT("Standard"); })]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)[Btn(LOCTEXT("V2", "Premium"), [this]() { B = FMCGAsmBuilding::Preset(TEXT("Premium")); Changed(true); }, [this]() { return B.Name == TEXT("Premium"); })]
							+ SHorizontalBox::Slot().FillWidth(1.3f)[Btn(LOCTEXT("V3", "Bengaluru Classic"), [this]() { B = FMCGAsmBuilding::Preset(TEXT("Bengaluru Classic")); Changed(true); }, [this]() { return B.Name == TEXT("Bengaluru Classic"); })]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Section(LOCTEXT("Plot", "Plot (4 m bays)"))]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(STextBlock).Text(LOCTEXT("W", "Width")).Font(BF(13)).ColorAndOpacity(Desc)]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 14, 0)[SNew(SSpinBox<int32>).MinValue(1).MaxValue(6).Value_Lambda([this]() { return B.WidthBays; })
								.OnValueChanged_Lambda([this](int32 V) { if (V != B.WidthBays) { B.WidthBays = V; Changed(); } })]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(STextBlock).Text(LOCTEXT("D", "Depth")).Font(BF(13)).ColorAndOpacity(Desc)]
							+ SHorizontalBox::Slot().FillWidth(1)[SNew(SSpinBox<int32>).MinValue(1).MaxValue(8).Value_Lambda([this]() { return B.DepthBays; })
								.OnValueChanged_Lambda([this](int32 V) { if (V != B.DepthBays) { B.DepthBays = V; Changed(); } })]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Section(LOCTEXT("Floors", "Floor Setup"))]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(FloorBox, SVerticalBox)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)[Btn(LOCTEXT("Add", "+ Add Floor"), [this]() { B.AddFloor(); SelFloor = B.Floors.Num() - 1; Changed(true); })]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)[Btn(LOCTEXT("Rem", "Remove Top"), [this]() { if (B.Floors.Num() > 1) { B.Floors.Pop(); SelFloor = FMath::Min(SelFloor, B.Floors.Num() - 1); Changed(true); } })]
							+ SHorizontalBox::Slot().FillWidth(1)[Btn(LOCTEXT("Mir", "Mirror"), [this]() { B.MirrorFronts(); Changed(); })]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Section(LOCTEXT("Roof", "Roof"))]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)[Btn(LOCTEXT("Svc", "Stair Room"), [this]() { B.bServiceRoom = !B.bServiceRoom; Changed(); }, [this]() { return B.bServiceRoom; })]
							+ SHorizontalBox::Slot().FillWidth(1)[Btn(LOCTEXT("Tank", "Water Tank"), [this]() { B.Tank = B.Tank.IsEmpty() ? TEXT("WT_WaterTank_1000L_Black") : FString(); Changed(); }, [this]() { return !B.Tank.IsEmpty(); })]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Section(LOCTEXT("Paint", "Wall Paint (click after Build)"))]
						+ SVerticalBox::Slot().AutoHeight()[SMCGLivery::MakeWallPaintRow()]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Section(LOCTEXT("Presets", "Presets"))]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 6, 0)[SNew(SEditableTextBox).Text_Lambda([this]() { return FText::FromString(PresetName); })
								.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { PresetName = T.ToString(); })]
							+ SHorizontalBox::Slot().AutoWidth()[Btn(LOCTEXT("Save", "Save Preset"), [this]()
							{
								FMCGAsmBuilding C = B; C.Name = PresetName;
								const FString File = FPaths::Combine(FMCGAsmBuilding::PresetDir(), PresetName.Replace(TEXT(" "), TEXT("_")) + TEXT(".json"));
								IFileManager::Get().MakeDirectory(*FMCGAsmBuilding::PresetDir(), true);
								Status = FFileHelper::SaveStringToFile(C.ToJson(), *File) ? FText::Format(LOCTEXT("Saved", "Saved {0}"), FText::FromString(PresetName)) : LOCTEXT("SaveFail", "Could not save preset");
								RebuildPresets();
							})]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SAssignNew(PresetBox, SVerticalBox)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 6)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(STextBlock).Text(LOCTEXT("Arr", "Array copies")).Font(BF(13)).ColorAndOpacity(Desc)]
							+ SHorizontalBox::Slot().FillWidth(1)[SNew(SSpinBox<int32>).MinValue(1).MaxValue(12).Value_Lambda([this]() { return Copies; }).OnValueChanged_Lambda([this](int32 V) { Copies = V; })]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
						[Btn(LOCTEXT("Build", "Build / Update in Level"), [this]()
						{
							if (LastBuilt.IsValid() && GEditor) { GEditor->GetEditorWorldContext().World()->EditorDestroyActor(LastBuilt.Get(), true); }
							AActor* A = FMCGAssembler::SpawnInLevel(B, Copies);
							LastBuilt = A;
							if (A && B.bPaint) SMCGLivery::PaintSelectedWalls(B.Paint);
							Status = A ? FText::Format(LOCTEXT("Built", "Built {0} as one actor ({1} pieces, instanced)."), FText::FromString(A->GetActorLabel()), B.PieceCount() * Copies)
								: LOCTEXT("NoBuild", "Could not build: is the Modular pack installed?");
						}, nullptr, true, 15, FMargin(12, 11))]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Font(BF(12)).ColorAndOpacity(Desc).AutoWrapText(true).Text_Lambda([this]() { return Status; })]
					])
				]
			]
		]
	];
	RebuildLibrary(); RebuildPresets(); Changed(true);
}

FText SMCGAssemblyStudio::StatsText() const
{
	TArray<FMCGAssembler::FPart> P; FMCGAssembler::Build(B, P);
	TSet<FString> Meshes; for (const FMCGAssembler::FPart& X : P) Meshes.Add(X.Piece);
	return FText::FromString(FString::Printf(TEXT("Floors  G + %d      Footprint  %d x %d m      Height  %.1f m      Pieces  %d      Draw calls  %d (instanced)"),
		B.Floors.Num() - 1, B.WidthBays * 4, B.DepthBays * 4, (B.Floors.Num() * FMCGAssembler::FloorH + 106) / 100.f, P.Num(), Meshes.Num()));
}

void SMCGAssemblyStudio::Changed(bool bReframe)
{
	for (FMCGAsmFloor& F : B.Floors) while (F.Bays.Num() < B.WidthBays) F.Bays.Add(F.Use == TEXT("Shop") ? TEXT("MC_Wall_Door_4m") : TEXT("MC_Wall_Window_4m"));
	SelFloor = FMath::Clamp(SelFloor, 0, B.Floors.Num() - 1); SelBay = FMath::Clamp(SelBay, 0, B.WidthBays - 1);
	if (Preview.IsValid())
	{
		TArray<FMCGAssembler::FPart> P; FMCGAssembler::Build(B, P);
		TArray<TPair<UStaticMesh*, FTransform>> M; TArray<TArray<UMaterialInterface*>> Mats;
		for (const FMCGAssembler::FPart& X : P) { M.Add({ X.Mesh, X.Xf }); Mats.Add(X.Mats); }
		Preview->ShowMeshes(M, Mats, bReframe);
	}
	RebuildFloors();
}

void SMCGAssemblyStudio::RebuildLibrary()
{
	CatBox->ClearChildren();
	for (const FCat& C : Cats())
	{
		const FString N = C.Name;
		CatBox->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Btn(FText::FromString(FString::Printf(TEXT("%s  (%d)"), C.Name, C.Pieces.Num())), [this, N]() { Category = N; RebuildLibrary(); }, [this, N]() { return Category == N; }, false, 12)];
	}
	PieceGrid->ClearChildren();
	for (const FCat& C : Cats())
	{
		if (Category != C.Name) continue;
		for (const FString& P : C.Pieces)
		{
			PieceGrid->AddSlot()
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(FText::FromString(P))
				.OnClicked_Lambda([this, P]() { PickPiece(P); return FReply::Handled(); })
				[
					SNew(SBorder).BorderImage(MCGStyle::Round(8)).BorderBackgroundColor(ItemFill).Padding(4)
					[
						SNew(SBox).WidthOverride(100)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[SNew(SMCGThumbnail).Path(ThumbFor(P)).Size(92).Fallback(TEXT("MCG"))]
							+ SVerticalBox::Slot().AutoHeight().Padding(2, 4)[SNew(STextBlock).Text(FText::FromString(Nice(P))).Font(BF(11, true)).ColorAndOpacity(DWhite).AutoWrapText(true)]
						]
					]
				]
			];
		}
	}
}

void SMCGAssemblyStudio::PickPiece(const FString& P)
{
	if (!B.Floors.IsValidIndex(SelFloor)) return;
	FMCGAsmFloor& F = B.Floors[SelFloor];
	if (P.StartsWith(TEXT("MC_Wall_"))) { if (F.Bays.IsValidIndex(SelBay)) F.Bays[SelBay] = P; }
	else if (P.StartsWith(TEXT("MC_Balcony_"))) F.Balcony = P;
	else if (P.StartsWith(TEXT("MC_Awning_"))) F.Awning = P;
	else if (P.StartsWith(TEXT("MC_Sign_"))) F.Sign = P;
	else if (P.StartsWith(TEXT("WT_"))) B.Tank = P;
	Status = FText::Format(LOCTEXT("Set", "{0} → floor {1}, bay {2}"), FText::FromString(Nice(P)), SelFloor == 0 ? FText::FromString(TEXT("G")) : FText::AsNumber(SelFloor), SelBay + 1);
	Changed();
}

void SMCGAssemblyStudio::RebuildFloors()
{
	if (!FloorBox.IsValid()) return;
	FloorBox->ClearChildren();
	for (int32 f = B.Floors.Num() - 1; f >= 0; --f)
	{
		const FMCGAsmFloor& F = B.Floors[f];
		const FString Title = f == 0 ? FString(TEXT("Ground Floor")) : FString::Printf(TEXT("Floor %d"), f);
		TSharedRef<SHorizontalBox> Bays = SNew(SHorizontalBox);
		for (int32 i = 0; i < F.Bays.Num() && i < B.WidthBays; ++i)
		{
			FString Short = Nice(F.Bays[i]).Replace(TEXT("Wall "), TEXT(""));
			Bays->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
			[Btn(FText::FromString(Short), [this, f, i]() { SelFloor = f; SelBay = i; RebuildFloors(); }, [this, f, i]() { return SelFloor == f && SelBay == i; }, false, 11, FMargin(8, 4))];
		}
		FloorBox->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SBorder).BorderImage(MCGStyle::Round(8)).Padding(FMargin(10, 8))
			.BorderBackgroundColor_Lambda([this, f]() { return SelFloor == f ? TabFill : ItemFill; })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Title)).Font(BF(14, true)).ColorAndOpacity(SelFloor == f ? TabText : DWhite)]
					+ SHorizontalBox::Slot().AutoWidth()[Btn(FText::FromString(F.Use), [this, f]()
					{
						FMCGAsmFloor& X = B.Floors[f];
						X.Use = X.Use == TEXT("Shop") ? TEXT("Residence") : X.Use == TEXT("Residence") ? TEXT("Office") : TEXT("Shop");
						for (FString& S : X.Bays) S = X.Use == TEXT("Shop") ? TEXT("MC_Wall_Door_4m") : TEXT("MC_Wall_Window_4m");
						SelFloor = f; Changed();
					}, nullptr, false, 11, FMargin(8, 3))]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Bays]
			]
		];
	}
}

void SMCGAssemblyStudio::RebuildPresets()
{
	if (!PresetBox.IsValid()) return;
	PresetBox->ClearChildren();
	TArray<FString> Files; IFileManager::Get().FindFiles(Files, *FPaths::Combine(FMCGAsmBuilding::PresetDir(), TEXT("*.json")), true, false);
	TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 4));
	for (const FString& F : Files)
	{
		const FString Path = FPaths::Combine(FMCGAsmBuilding::PresetDir(), F);
		W->AddSlot()[Btn(FText::FromString(FPaths::GetBaseFilename(F).Replace(TEXT("_"), TEXT(" "))), [this, Path]()
		{
			FString J; FMCGAsmBuilding L;
			if (FFileHelper::LoadFileToString(J, *Path) && FMCGAsmBuilding::FromJson(J, L)) { B = L; PresetName = L.Name; Changed(true); }
		}, nullptr, false, 11, FMargin(8, 4))];
	}
	PresetBox->AddSlot().AutoHeight()[W];
}

#undef LOCTEXT_NAMESPACE
