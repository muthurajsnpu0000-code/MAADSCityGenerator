#include "SMCGBuildingStudio.h"
#include "SMCGPreviewViewport.h"
#include "SMCGThumbnail.h"
#include "SMCGLivery.h"
#include "MCGThumbnails.h"
#include "MCGStyle.h"
#include "MCGAssetCategory.h"
#include "MCGAssetRegistrySubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Engine.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MCGBuildingStudio"

namespace MCGBS
{
	using namespace MCGStyle::Dash;
	FSlateFontInfo H(float Px) { return MCGStyle::Heading(MCGStyle::Px(Px)); }
	FSlateFontInfo B(float Px, bool bStrong = false) { return MCGStyle::Body(MCGStyle::Px(Px), bStrong); }
	UMCGAssetRegistrySubsystem* Reg() { return GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr; }

	TSharedRef<SWidget> Panel(TSharedRef<SWidget> Content, FMargin Pad = FMargin(14))
	{
		return SNew(SBorder).BorderImage(MCGStyle::Round(14)).BorderBackgroundColor(PanelStroke).Padding(1)
			[SNew(SBorder).BorderImage(MCGStyle::Round(13)).BorderBackgroundColor(PanelFill).Padding(Pad)[Content]];
	}
	TSharedRef<SWidget> Pill(const FText& Label, TFunction<bool()> On, TFunction<void()> Click, float Px = 13)
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(8)).Padding(FMargin(14, 6))
				.BorderBackgroundColor_Lambda([On]() { return On() ? Accent : ItemFill; })
				[SNew(STextBlock).Text(Label).Font(B(Px, true)).ColorAndOpacity_Lambda([On]() { return FSlateColor(On() ? OnAccent : DWhite); })]
			];
	}
	TSharedRef<SWidget> BigButton(const FText& Label, bool bPrimary, TFunction<void()> Click, TFunction<bool()> Enabled = nullptr)
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
			.IsEnabled_Lambda([Enabled]() { return !Enabled || Enabled(); })
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[
				SNew(SBox).HeightOverride(42)
				[
					SNew(SBorder).BorderImage(MCGStyle::Round(10)).Padding(1).BorderBackgroundColor(Accent)
					[
						SNew(SBorder).BorderImage(MCGStyle::Round(9)).HAlign(HAlign_Center).VAlign(VAlign_Center)
						.BorderBackgroundColor(bPrimary ? Accent : DBg)
						[SNew(STextBlock).Text(Label).Font(B(15, true)).ColorAndOpacity(bPrimary ? OnAccent : DWhite)]
					]
				]
			];
	}
}
using namespace MCGBS;

SMCGBuildingStudio::~SMCGBuildingStudio()
{
	if (UMCGAssetRegistrySubsystem* R = Reg()) R->OnRegistryChanged.Remove(ChangedHandle);
}

void SMCGBuildingStudio::Construct(const FArguments&)
{
	const TArray<FString> Views = { TEXT("Front"), TEXT("Back"), TEXT("Left"), TEXT("Right"), TEXT("Top"), TEXT("Bottom"), TEXT("ISO") };
	TSharedRef<SVerticalBox> ViewButtons = SNew(SVerticalBox);
	for (const FString& V : Views)
	{
		ViewButtons->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
			.OnClicked_Lambda([this, V]() { if (Preview.IsValid()) Preview->SetView(V); return FReply::Handled(); })
			[SNew(SBox).WidthOverride(64).HeightOverride(28)[SNew(SBorder).BorderImage(MCGStyle::Round(6)).BorderBackgroundColor(ToolFill).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(STextBlock).Text(FText::FromString(V)).Font(B(12)).ColorAndOpacity(DWhite)]]]
		];
	}

	ChildSlot
	[
		SNew(SBox).Padding(FMargin(10, 10, 10, 10))
		[
			SNew(SHorizontalBox)
			// Library: filters + grid
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
			[
				SNew(SBox).WidthOverride(620)
				[
					Panel(
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(LOCTEXT("Lib", "Building Library")).Font(H(22)).ColorAndOpacity(DWhite)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10, 0, 0, 2)
							[SNew(STextBlock).Font(B(14)).ColorAndOpacity(DMuted).Text_Lambda([this]() { return FText::Format(LOCTEXT("N", "({0} assets)"), Filtered.Num()); })]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)
						[SNew(SSearchBox).HintText(LOCTEXT("Hint", "Search buildings, e.g. 'apartment, shop, darshini...'"))
							.OnTextChanged_Lambda([this](const FText& T) { Search = T.ToString(); ApplyFilter(); })]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Pill(LOCTEXT("TB", "Buildings"), [this]() { return bBuildings; }, [this]() { bBuildings = true; CatOn.Reset(); RebuildFilters(); ApplyFilter(); })]
							+ SHorizontalBox::Slot().AutoWidth()[Pill(LOCTEXT("TC", "Components"), [this]() { return !bBuildings; }, [this]() { bBuildings = false; CatOn.Reset(); RebuildFilters(); ApplyFilter(); })]
						]
						+ SVerticalBox::Slot().FillHeight(1.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
							[SNew(SBox).WidthOverride(200)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(FilterBox, SVerticalBox)]]]
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								SAssignNew(Tiles, STileView<FMCGStudioItem>).ListItemsSource(&Filtered)
								.OnGenerateTile(this, &SMCGBuildingStudio::MakeTile).ItemWidth(122).ItemHeight(168).SelectionMode(ESelectionMode::Single)
								.OnSelectionChanged_Lambda([this](FMCGStudioItem I, ESelectInfo::Type) { if (I.IsValid()) Select(I); })
								.OnMouseButtonDoubleClick_Lambda([](FMCGStudioItem I) { if (I.IsValid()) FMCGPlacement::PlaceInLevel(*I); })
							]
						])
				]
			]
			// Live 3D preview
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 10, 0)
			[
				Panel(
					SNew(SOverlay)
					+ SOverlay::Slot()[SAssignNew(Preview, SMCGPreviewViewport)]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(10)[ViewButtons]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(10)
					[
						SNew(SBorder).BorderImage(MCGStyle::Round(10)).BorderBackgroundColor(ToolFill.CopyWithNewOpacity(0.9f)).Padding(FMargin(16, 8))
						[SNew(STextBlock).Font(B(13)).ColorAndOpacity(Desc)
							.Text(LOCTEXT("Help", "Orbit: left drag   ·   Pan: middle drag   ·   Zoom: wheel   ·   Double-click a tile to place it"))]
					], FMargin(6))
			]
			// Details
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(366)
				[Panel(SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(DetailsBox, SBox)])]
			]
		]
	];

	if (UMCGAssetRegistrySubsystem* R = Reg()) ChangedHandle = R->OnRegistryChanged.AddSP(this, &SMCGBuildingStudio::Reload);
	Reload();
}

int32 SMCGBuildingStudio::Floors(const FMCGAssetRecord& R) const
{
	return FMath::Max(0, FMath::RoundToInt(R.Size.Z / 330.f) - 1);   // G = 0
}

void SMCGBuildingStudio::Reload()
{
	All.Reset();
	if (UMCGAssetRegistrySubsystem* R = Reg()) for (const FMCGAssetRecord& Rec : R->GetAllRecords()) All.Add(MakeShared<FMCGAssetRecord>(Rec));
	CatNames.Reset();
	TArray<FAssetData> Cats;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().GetAssetsByClass(UMCGAssetCategory::StaticClass()->GetClassPathName(), Cats, true);
	for (const FAssetData& D : Cats) if (const UMCGAssetCategory* C = Cast<UMCGAssetCategory>(D.GetAsset())) CatNames.Add(C->CategoryId, C->DisplayName);
	RebuildFilters();
	ApplyFilter();
}

static bool IsBuilding(const FMCGAssetRecord& R) { return R.AssetType.Contains(TEXT("CompleteBuilding")) || R.IsAssembly(); }

void SMCGBuildingStudio::RebuildFilters()
{
	if (!FilterBox.IsValid()) return;
	FilterBox->ClearChildren();
	auto Label = [](const FText& T) { return SNew(STextBlock).Text(T).Font(B(13, true)).ColorAndOpacity(Desc); };

	FilterBox->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Label(LOCTEXT("City", "City / Region"))];
	FilterBox->AddSlot().AutoHeight().Padding(0, 0, 0, 14)
	[SNew(SBorder).BorderImage(MCGStyle::Round(6)).BorderBackgroundColor(ItemFill).Padding(FMargin(10, 6))[SNew(STextBlock).Text(LOCTEXT("Blr", "Bengaluru")).Font(B(13)).ColorAndOpacity(DWhite)]];

	FilterBox->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Label(LOCTEXT("Cat", "Category"))];
	TMap<FName, int32> Counts;
	for (const FMCGStudioItem& R : All) if (IsBuilding(*R) == bBuildings) Counts.FindOrAdd(R->CategoryId)++;
	TArray<FName> Keys; Counts.GetKeys(Keys);
	auto Pretty = [this](FName C)
	{
		if (const FText* N = CatNames.Find(C)) if (!N->IsEmpty()) return N->ToString();
		FString S = C.ToString(); int32 D; if (S.FindChar(TEXT('-'), D)) S = S.Mid(D + 1);
		S.ReplaceInline(TEXT("_"), TEXT(" ")); return S.Left(1).ToUpper() + S.Mid(1).ToLower();
	};
	Keys.Sort([&](const FName& A, const FName& B) { return Pretty(A) < Pretty(B); });
	for (const FName& C : Keys)
	{
		FilterBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SCheckBox).IsChecked_Lambda([this, C]() { return CatOn.Contains(C) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, C](ECheckBoxState S) { if (S == ECheckBoxState::Checked) CatOn.Add(C); else CatOn.Remove(C); ApplyFilter(); })
			[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s (%d)"), *Pretty(C), Counts[C]))).Font(B(12)).ColorAndOpacity(Desc)]
		];
	}

	FilterBox->AddSlot().AutoHeight().Padding(0, 14, 0, 6)[Label(LOCTEXT("Floors", "Floors"))];
	TSharedRef<SWrapBox> FB = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	const TCHAR* Bands[] = { TEXT("Any"), TEXT("G–G+1"), TEXT("G+2–4"), TEXT("G+5–9"), TEXT("G+10+") };
	for (int32 i = 0; i < 5; ++i) FB->AddSlot()[Pill(FText::FromString(Bands[i]), [this, i]() { return FloorBand == i; }, [this, i]() { FloorBand = i; ApplyFilter(); }, 11)];
	FilterBox->AddSlot().AutoHeight()[FB];

	FilterBox->AddSlot().AutoHeight().Padding(0, 16, 0, 0)
	[
		SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.OnClicked_Lambda([this]() { CatOn.Reset(); FloorBand = 0; ApplyFilter(); return FReply::Handled(); })
		[SNew(STextBlock).Text(LOCTEXT("Reset", "✕  Reset Filters")).Font(B(12)).ColorAndOpacity(DMuted)]
	];
}

void SMCGBuildingStudio::ApplyFilter()
{
	Filtered.Reset();
	for (const FMCGStudioItem& R : All)
	{
		if (IsBuilding(*R) != bBuildings) continue;
		if (CatOn.Num() && !CatOn.Contains(R->CategoryId)) continue;
		if (FloorBand)
		{
			const int32 F = Floors(*R);
			const bool bOk = FloorBand == 1 ? F <= 1 : FloorBand == 2 ? (F >= 2 && F <= 4) : FloorBand == 3 ? (F >= 5 && F <= 9) : F >= 10;
			if (!bOk) continue;
		}
		if (!Search.IsEmpty() && !R->DisplayName.Contains(Search) && !R->AssetId.Contains(Search) && !R->CompatibilityTags.Contains(Search)) continue;
		Filtered.Add(R);
	}
	if (Tiles.IsValid()) Tiles->RequestListRefresh();
	if ((!Selected.IsValid() || !Filtered.Contains(Selected)) && Filtered.Num()) { Selected = Filtered[0]; if (Tiles.IsValid()) Tiles->SetSelection(Selected, ESelectInfo::Direct); Select(Selected); }
}

TSharedRef<ITableRow> SMCGBuildingStudio::MakeTile(FMCGStudioItem Item, const TSharedRef<STableViewBase>& Owner)
{
	FString Name = Item->DisplayName;
	return SNew(STableRow<FMCGStudioItem>, Owner).Padding(3)
	[
		SNew(SBorder).BorderImage(MCGStyle::Round(8)).Padding(1)
		.BorderBackgroundColor_Lambda([this, Item]() { return Selected == Item ? Accent : ItemStroke; })
		[
			SNew(SBorder).BorderImage(MCGStyle::Round(7)).BorderBackgroundColor(ItemFill).Padding(4)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SMCGThumbnail).Path(Item->ThumbnailPath).Size(106).Fallback(Item->SourceKit)]
				+ SVerticalBox::Slot().AutoHeight().Padding(2, 6, 2, 0)
				[SNew(STextBlock).Text(FText::FromString(Name)).Font(B(11, true)).ColorAndOpacity(DWhite).AutoWrapText(true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(2, 2, 2, 0)
				[SNew(STextBlock).Text(FText::FromString(Item->AssetId)).Font(B(10)).ColorAndOpacity(DMuted)]
			]
		]
	];
}

void SMCGBuildingStudio::Select(FMCGStudioItem Item)
{
	Selected = Item;
	if (Preview.IsValid() && Item.IsValid()) Preview->ShowRecord(*Item);
	RebuildDetails();
}

void SMCGBuildingStudio::RebuildDetails()
{
	if (!DetailsBox.IsValid()) return;
	if (!Selected.IsValid()) { DetailsBox->SetContent(SNew(STextBlock).Text(LOCTEXT("None", "Select a building.")).Font(B(14)).ColorAndOpacity(DMuted)); return; }
	const FMCGAssetRecord& R = *Selected;
	const FMCGStudioItem Item = Selected;
	const int32 F = Floors(R);
	auto Row = [](const FText& K, const FString& V)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f)[SNew(STextBlock).Text(K).Font(B(13)).ColorAndOpacity(DMuted)]
			+ SHorizontalBox::Slot().FillWidth(0.58f)[SNew(STextBlock).Text(FText::FromString(V)).Font(B(13)).ColorAndOpacity(DWhite).AutoWrapText(true)];
	};
	const FText* Cat = CatNames.Find(R.CategoryId);
	TSharedRef<SVerticalBox> B0 = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(200).HAlign(HAlign_Center)[SNew(SMCGThumbnail).Path(R.ThumbnailPath).Size(200).Fallback(R.SourceKit)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 6)[SNew(STextBlock).Text(FText::FromString(R.DisplayName)).Font(H(22)).ColorAndOpacity(DWhite).AutoWrapText(true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12).HAlign(HAlign_Left)
		[SNew(SBorder).BorderImage(MCGStyle::Round(6)).BorderBackgroundColor(TabFill).Padding(FMargin(10, 3))[SNew(STextBlock).Text(LOCTEXT("Inst", "✓ Installed")).Font(B(12, true)).ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0x3B, 0xD4, 0x6A)))]];
	const TPair<FText, FString> Stats[] = {
		{ LOCTEXT("SId", "Asset ID"), R.AssetId }, { LOCTEXT("SCat", "Category"), Cat ? Cat->ToString() : R.CategoryId.ToString() },
		{ LOCTEXT("SDim", "Dimensions"), FString::Printf(TEXT("%.1f x %.1f x %.1f m"), R.Size.X / 100, R.Size.Y / 100, R.Size.Z / 100) },
		{ LOCTEXT("SFl", "Floors"), F == 0 ? FString(TEXT("G (ground only)")) : FString::Printf(TEXT("G + %d"), F) },
		{ LOCTEXT("SKit", "Pack / Kit"), R.SourceKit }, { LOCTEXT("SQ", "Quality"), R.Quality }, { LOCTEXT("SLic", "Licence"), R.Licence } };
	for (const TPair<FText, FString>& S : Stats) B0->AddSlot().AutoHeight().Padding(0, 3)[Row(S.Key, S.Value)];
	if (IsBuilding(R))
	{
		B0->AddSlot().AutoHeight().Padding(0, 16, 0, 6)[SNew(STextBlock).Text(LOCTEXT("Paint", "Paint Colour (selected in level)")).Font(B(14, true)).ColorAndOpacity(DWhite)];
		B0->AddSlot().AutoHeight()[SMCGLivery::MakeWallPaintRow()];
	}
	B0->AddSlot().AutoHeight().Padding(0, 18, 0, 8)[BigButton(LOCTEXT("Add", "+  Add to Project"), true, [Item]() { FMCGPlacement::PlaceInLevel(*Item); })];
	B0->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 4, 0)[BigButton(LOCTEXT("Dl", "Installed"), false, []() {}, []() { return false; })]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4, 0, 0, 0)[BigButton(LOCTEXT("Fav", "☆ Favourite"), false, [Item]() { FMCGUserLists::ToggleFavourite(Item->AssetId); })]
	];
	DetailsBox->SetContent(B0);
}

#undef LOCTEXT_NAMESPACE
