#include "SMCGAssetBrowser.h"
#include "SMCGThumbnail.h"
#include "SMCGWebImage.h"
#include "MCGStyle.h"
#include "MCGThumbnails.h"
#include "MCGAssetRegistrySubsystem.h"
#include "MCGAssetCategory.h"
#include "SMCGLivery.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/StreamableManager.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"

#define LOCTEXT_NAMESPACE "SMCGAssetBrowser"

namespace MCGUI
{
	const FLinearColor Panel = MCGStyle::Panel;
	const FLinearColor Card = MCGStyle::Card;
	const FLinearColor CardHi = MCGStyle::CardHi;
	const FLinearColor Accent = MCGStyle::Accent;
	const FLinearColor Place = MCGStyle::Accent;
	const FLinearColor Muted = MCGStyle::Muted;
	const FLinearColor Text = MCGStyle::Text;

	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
	FSlateFontInfo Font(int32 Size, const char* Weight = "Regular")
	{
		return FCStringAnsi::Strcmp(Weight, "Bold") == 0 ? MCGStyle::Heading(Size) : MCGStyle::Body(Size);
	}

	FString Metres(const FVector& Cm)
	{
		return FString::Printf(TEXT("%.2f m x %.2f m x %.2f m"), Cm.X / 100.0, Cm.Y / 100.0, Cm.Z / 100.0);
	}

	FString TypeLabel(const FMCGAssetRecord& R)
	{
		if (R.AssetType.Contains(TEXT("CompleteBuilding"))) return TEXT("Building");
		if (R.AssetType.Contains(TEXT("StreetProp"))) return TEXT("Street Prop");
		if (R.AssetType.Contains(TEXT("KitMesh"))) return TEXT("Kit Piece");
		return R.AssetType;
	}
}

// ---------------- Thumbnail ----------------

static FStreamableManager& ThumbStreamer()
{
	static FStreamableManager Manager;
	return Manager;
}

void SMCGThumbnail::Construct(const FArguments& Args)
{
	const float S = Args._Size;
	Brush.ImageSize = FVector2D(S, S);
	const FString Fallback = Args._Fallback.IsEmpty() ? TEXT("MCG") : Args._Fallback;
	ChildSlot
	[
		SNew(SBox).WidthOverride(S).HeightOverride(S)
		[
			SAssignNew(Holder, SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(Fallback)).ColorAndOpacity(MCGUI::Muted).Font(MCGUI::Font(FMath::Clamp(int32(S / 9.f), 8, 18), "Bold"))
			]
		]
	];
	if (Args._Path.IsNull())
	{
		if (!Args._CloudPath.IsEmpty())
		{
			Holder->SetHAlign(HAlign_Fill); Holder->SetVAlign(VAlign_Fill);
			Holder->SetContent(SNew(SMCGWebImage).RelPath(Args._CloudPath).Size(S));
		}
		return;
	}

	TWeakPtr<SMCGThumbnail> Weak = SharedThis(this);
	const FSoftObjectPath Path = Args._Path;
	Handle = ThumbStreamer().RequestAsyncLoad(Path, FStreamableDelegate::CreateLambda([Weak, Path]()
	{
		if (TSharedPtr<SMCGThumbnail> Self = Weak.Pin())
		{
			if (UTexture2D* Tex = Cast<UTexture2D>(Path.ResolveObject()))
			{
				Self->Brush.SetResourceObject(Tex);
				Self->Holder->SetHAlign(HAlign_Fill);
				Self->Holder->SetVAlign(VAlign_Fill);
				Self->Holder->SetContent(SNew(SImage).Image(&Self->Brush));
			}
		}
	}));
}

SMCGThumbnail::~SMCGThumbnail()
{
	if (Handle.IsValid()) Handle->CancelHandle();
}

// ---------------- Browser ----------------

void SMCGAssetBrowser::Construct(const FArguments&)
{
	if (UMCGAssetRegistrySubsystem* R = Registry())
	{
		ChangedHandle = R->OnRegistryChanged.AddSP(this, &SMCGAssetBrowser::Reload);
	}

	ChildSlot
	[
		SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(MCGUI::Panel).Padding(0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SSplitter)
				// Left: navigation (fixed width so labels never clip)
				+ SSplitter::Slot().SizeRule(SSplitter::ESizeRule::SizeToContent)
				[
					SNew(SBox).WidthOverride(250)
					[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(12, 12, 12, 6)
					[
						SNew(STextBlock).Text(LOCTEXT("Title", "Asset Library")).Font(MCGUI::Font(15, "Bold")).ColorAndOpacity(MCGUI::Text)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(10, 4, 10, 8)
					[
						SNew(SSearchBox)
						.HintText(LOCTEXT("SearchHint", "Search buildings, kits, meshes..."))
						.OnTextChanged_Lambda([this](const FText& T) { SearchText = T.ToString(); ApplyFilter(); })
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SAssignNew(NavBox, SScrollBox)
					]
					]
				]
				// Centre: grid
				+ SSplitter::Slot().Value(0.62f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(12, 12, 12, 0)[MakeTabs()]
					+ SVerticalBox::Slot().AutoHeight().Padding(12, 8, 12, 0)[MakeFloorFilter()]
					+ SVerticalBox::Slot().AutoHeight().Padding(12, 10, 12, 8)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SAssignNew(GridTitle, STextBlock).Font(MCGUI::Font(14, "Bold")).ColorAndOpacity(MCGUI::Text)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).Text(LOCTEXT("Refresh", "Refresh")).OnClicked_Lambda([this]() { if (UMCGAssetRegistrySubsystem* R = Registry()) R->Refresh(); return FReply::Handled(); })
						]
					]
					+ SVerticalBox::Slot().FillHeight(1.f).Padding(8, 0)
					[
						SAssignNew(Tiles, STileView<FMCGRecordPtr>)
						.ListItemsSource(&Filtered)
						.OnGenerateTile(this, &SMCGAssetBrowser::MakeTile)
						.OnSelectionChanged_Lambda([this](FMCGRecordPtr Item, ESelectInfo::Type) { if (Item.IsValid()) Select(Item); })
						.OnMouseButtonDoubleClick_Lambda([this](FMCGRecordPtr Item) { if (Item.IsValid()) FMCGPlacement::PlaceInLevel(*Item); })
						.ItemWidth(176)
						.ItemHeight(214)
						.SelectionMode(ESelectionMode::Single)
					]
				]
				// Right: details
				+ SSplitter::Slot().Value(0.38f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot().Padding(12)
					[
						SAssignNew(DetailsBox, SBox)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(MCGUI::Card).Padding(FMargin(12, 5))
				[
					SNew(STextBlock).Text(this, &SMCGAssetBrowser::StatusText).ColorAndOpacity(MCGUI::Muted).Font(MCGUI::Font(9))
				]
			]
		]
	];

	Reload();
}

SMCGAssetBrowser::~SMCGAssetBrowser()
{
	if (UMCGAssetRegistrySubsystem* R = Registry()) R->OnRegistryChanged.Remove(ChangedHandle);
}

UMCGAssetRegistrySubsystem* SMCGAssetBrowser::Registry() const
{
	return GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr;
}

FMCGRecordPtr SMCGAssetBrowser::FindById(const FString& Id) const
{
	const FMCGRecordPtr* P = AllItems.FindByPredicate([&Id](const FMCGRecordPtr& R) { return R->AssetId == Id; });
	return P ? *P : nullptr;
}

void SMCGAssetBrowser::Reload()
{
	const FString Keep = Selected.IsValid() ? Selected->AssetId : FString();
	AllItems.Reset();
	if (UMCGAssetRegistrySubsystem* R = Registry())
	{
		for (const FMCGAssetRecord& Rec : R->GetAllRecords()) AllItems.Add(MakeShared<FMCGAssetRecord>(Rec));
	}
	// Category display names (tiny data assets).
	CategoryNames.Reset();
	if (IAssetRegistry* AR = IAssetRegistry::Get())
	{
		TArray<FAssetData> Cats;
		AR->GetAssetsByClass(UMCGAssetCategory::StaticClass()->GetClassPathName(), Cats, true);
		for (const FAssetData& D : Cats)
		{
			if (const UMCGAssetCategory* C = Cast<UMCGAssetCategory>(D.GetAsset())) CategoryNames.Add(C->CategoryId, C->DisplayName);
		}
	}
	RebuildNav();
	ApplyFilter();
	Selected = Keep.IsEmpty() ? nullptr : FindById(Keep);
	if (!Selected.IsValid() && Filtered.Num()) Selected = Filtered[0];
	if (Selected.IsValid() && Tiles.IsValid()) Tiles->SetSelection(Selected, ESelectInfo::Direct);
	RebuildDetails();
}

void SMCGAssetBrowser::RebuildNav()
{
	Nav.Reset();
	FString CurGroup;
	auto Add = [this, &CurGroup](const FText& Label, int32 Indent, TFunction<bool(const FMCGAssetRecord&)> Match)
	{
		FMCGNavItem N;
		N.Label = Label;
		N.Indent = Indent;
		N.Match = Match;
		N.Group = Indent > 0 ? CurGroup : FString();
		for (const FMCGRecordPtr& R : AllItems) if (Match(*R)) ++N.Count;
		if (N.Count > 0 || Indent == 0) Nav.Add(MoveTemp(N));
	};
	// A header is a dropdown: click to open/close the rows under it.
	auto Header = [this, &CurGroup](const FText& Label) { FMCGNavItem N; N.Label = Label; N.bHeader = true; N.Group = Label.ToString(); CurGroup = N.Group; Nav.Add(MoveTemp(N)); };

	Add(LOCTEXT("All", "All Assets"), 0, [](const FMCGAssetRecord&) { return true; });
	Add(LOCTEXT("Buildings", "Buildings"), 0, [](const FMCGAssetRecord& R) { return R.AssetType.Contains(TEXT("CompleteBuilding")); });
	Add(LOCTEXT("StreetProps", "Street Props"), 0, [](const FMCGAssetRecord& R) { return R.AssetType.Contains(TEXT("StreetProp")); });
	Add(LOCTEXT("Pieces", "Individual Meshes"), 0, [](const FMCGAssetRecord& R) { return R.AssetType.Contains(TEXT("KitMesh")); });

	// Categories grouped like a building library: buildings, street props, components.
	TArray<FName> Cats;
	for (const FMCGRecordPtr& R : AllItems) Cats.AddUnique(R->CategoryId);
	Cats.Sort([this](const FName& A, const FName& B)
	{
		const FText* NA = CategoryNames.Find(A);
		const FText* NB = CategoryNames.Find(B);
		return (NA ? NA->ToString() : A.ToString()) < (NB ? NB->ToString() : B.ToString());
	});
	const TPair<const TCHAR*, FText> Groups[] = {
		{ TEXT("BLD"), LOCTEXT("GBld", "BUILDINGS") },
		{ TEXT("STREET"), LOCTEXT("GStreet", "STREET PROPS") },
		{ TEXT("COMP"), LOCTEXT("GComp", "COMPONENTS") } };
	for (const TPair<const TCHAR*, FText>& G : Groups)
	{
		bool bHeader = false;
		for (const FName& C : Cats)
		{
			if (!C.ToString().StartsWith(G.Key)) continue;
			if (!bHeader) { Header(G.Value); bHeader = true; }
			const FText* Name = CategoryNames.Find(C);
			Add(Name && !Name->IsEmpty() ? *Name : FText::FromName(C), 1, [C](const FMCGAssetRecord& R) { return R.CategoryId == C; });
		}
	}

	// One dropdown per kit / installed pack, with that pack's own categories inside.
	TArray<FString> Kits;
	for (const FMCGRecordPtr& R : AllItems) if (!R->SourceKit.IsEmpty()) Kits.AddUnique(R->SourceKit);
	Kits.Sort();
	auto KitTitle = [](const FString& K)
	{
		static const TMap<FString, FString> Names = {
			{ TEXT("maads.blr.street"), TEXT("Bengaluru Street") }, { TEXT("maads.blr.roads"), TEXT("Bengaluru Roads") },
			{ TEXT("maads.blr.shops"), TEXT("Shops & Darshini") }, { TEXT("maads.blr.modular"), TEXT("Modular Components") },
			{ TEXT("maads.blr.neighbourhood"), TEXT("Neighbourhood Houses") }, { TEXT("maads.blr.commercial"), TEXT("Commercial & Retail") },
			{ TEXT("maads.blr.flyover"), TEXT("Flyover & Bridges") } };
		const FString* N = Names.Find(K);
		return (N ? *N : K).ToUpper();
	};
	auto Pretty = [](FString C)
	{
		int32 Dash; if (C.FindChar(TEXT('-'), Dash)) C = C.Mid(Dash + 1);   // BOARD04-RESIDENTIAL -> RESIDENTIAL
		C.ReplaceInline(TEXT("_"), TEXT(" "));
		return FText::FromString(C.Left(1).ToUpper() + C.Mid(1).ToLower());
	};
	for (const FString& K : Kits)
	{
		Header(FText::FromString(KitTitle(K)));
		Add(LOCTEXT("KitAll", "All in this pack"), 1, [K](const FMCGAssetRecord& R) { return R.SourceKit == K; });
		TArray<FName> KCats;
		for (const FMCGRecordPtr& R : AllItems) if (R->SourceKit == K) KCats.AddUnique(R->CategoryId);
		KCats.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		for (const FName& C : KCats)
		{
			const FText* Name = CategoryNames.Find(C);
			Add(Name && !Name->IsEmpty() ? *Name : Pretty(C.ToString()), 1, [K, C](const FMCGAssetRecord& R) { return R.SourceKit == K && R.CategoryId == C; });
		}
	}

	Header(LOCTEXT("Mine", "MY LIBRARY"));
	const TArray<FString> Fav = FMCGUserLists::Get(FMCGUserLists::Favourites);
	const TArray<FString> Rec = FMCGUserLists::Get(FMCGUserLists::Recent);
	Add(LOCTEXT("Fav", "Favourites"), 0, [Fav](const FMCGAssetRecord& R) { return Fav.Contains(R.AssetId); });
	Add(LOCTEXT("Recent", "Recently Placed"), 0, [Rec](const FMCGAssetRecord& R) { return Rec.Contains(R.AssetId); });

	ActiveNav = FMath::Clamp(ActiveNav, 0, Nav.Num() - 1);
	if (Nav.IsValidIndex(ActiveNav) && Nav[ActiveNav].bHeader) ActiveNav = 0;

	if (!NavBox.IsValid()) return;
	NavBox->ClearChildren();
	for (int32 i = 0; i < Nav.Num(); ++i)
	{
		const FMCGNavItem& N = Nav[i];
		if (N.bHeader)
		{
			const FString G = N.Group;
			const bool bOpen = Open.Contains(G);
			NavBox->AddSlot().Padding(6, 8, 6, 2)
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.OnClicked_Lambda([this, G]() { if (Open.Contains(G)) Open.Remove(G); else Open.Add(G); RebuildNav(); return FReply::Handled(); })
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 8, 0)
					[SNew(STextBlock).Text(FText::FromString(bOpen ? TEXT("▾") : TEXT("▸"))).Font(MCGUI::Font(10, "Bold")).ColorAndOpacity(MCGUI::Accent)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[SNew(STextBlock).Text(N.Label).Font(MCGUI::Font(9, "Bold")).ColorAndOpacity(bOpen ? MCGUI::Text : MCGUI::Muted)]
				]
			];
			continue;
		}
		if (!N.Group.IsEmpty() && !Open.Contains(N.Group) && i != ActiveNav) continue;   // inside a closed dropdown
		NavBox->AddSlot().Padding(6, 1)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.OnClicked_Lambda([this, i]() { ActiveNav = i; RebuildNav(); ApplyFilter(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round())
				.BorderBackgroundColor(i == ActiveNav ? MCGUI::Accent : FLinearColor::Transparent)
				.Padding(FMargin(10.f + N.Indent * 14.f, 6, 10, 6))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(STextBlock).Text(N.Label).ColorAndOpacity(MCGUI::Text).Font(MCGUI::Font(10, i == ActiveNav ? "Bold" : "Regular"))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(STextBlock).Text(FText::AsNumber(N.Count)).ColorAndOpacity(i == ActiveNav ? MCGUI::Text : MCGUI::Muted).Font(MCGUI::Font(10))
					]
				]
			]
		];
	}
}

void SMCGAssetBrowser::ApplyFilter()
{
	Filtered.Reset();
	const FMCGNavItem* N = Nav.IsValidIndex(ActiveNav) ? &Nav[ActiveNav] : nullptr;
	for (const FMCGRecordPtr& R : AllItems)
	{
		if (N && N->Match && !N->Match(*R)) continue;
		const bool bBuilding = R->AssetType.Contains(TEXT("CompleteBuilding"));
		if (ActiveTab == 1 && !bBuilding) continue;
		if (ActiveTab == 2 && !R->AssetType.Contains(TEXT("KitMesh"))) continue;
		if (ActiveTab == 3 && !R->AssetType.Contains(TEXT("StreetProp"))) continue;
		if (FloorBand > 0)
		{
			static const int32 Lo[] = { 0, 0, 2, 5, 10 }, Hi[] = { 999, 1, 4, 9, 999 };
			if (!bBuilding || R->Floors < Lo[FloorBand] || R->Floors > Hi[FloorBand]) continue;
		}
		if (!SearchText.IsEmpty() && !R->AssetId.Contains(SearchText) && !R->DisplayName.Contains(SearchText)
			&& !R->SourceKit.Contains(SearchText) && !R->CompatibilityTags.Contains(SearchText)) continue;
		Filtered.Add(R);
	}
	// Whole buildings and props first, then pieces.
	Filtered.StableSort([](const FMCGRecordPtr& A, const FMCGRecordPtr& B) { return A->IsAssembly() && !B->IsAssembly(); });
	if (GridTitle.IsValid() && N)
	{
		static const FText TabNames[] = { FText::GetEmpty(), LOCTEXT("GT1", "Buildings"), LOCTEXT("GT2", "Components"), LOCTEXT("GT3", "Street Props") };
		const FText Title = (ActiveTab > 0 && ActiveNav == 0) ? TabNames[ActiveTab] : N->Label;
		GridTitle->SetText(FText::Format(LOCTEXT("GridTitle", "{0} ({1})"), Title, FText::AsNumber(Filtered.Num())));
	}
	if (Tiles.IsValid()) Tiles->RequestListRefresh();
}

TSharedRef<ITableRow> SMCGAssetBrowser::MakeTile(FMCGRecordPtr Item, const TSharedRef<STableViewBase>& Owner)
{
	const bool bFav = FMCGUserLists::IsFavourite(Item->AssetId);
	return SNew(STableRow<FMCGRecordPtr>, Owner).Padding(5)
	[
		SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(MCGUI::Card).Padding(6)
		.ToolTipText(FText::FromString(Item->DisplayName + TEXT("\n") + Item->AssetId + TEXT("\nDouble-click to place in the level")))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(MCGUI::CardHi).Padding(0)
					[
						SNew(SMCGThumbnail).Path(Item->ThumbnailPath).Size(152).Fallback(Item->SourceKit).CloudPath(SMCGWebImage::InstalledThumb(Item->SourceKit, Item->AssetId))
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(4)
				[
					SNew(STextBlock).Text(FText::FromString(bFav ? TEXT("★") : TEXT(""))).ColorAndOpacity(FLinearColor(1.f, 0.8f, 0.2f)).Font(MCGUI::Font(12))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2, 6, 2, 0)
			[
				SNew(STextBlock).Text(FText::FromString(Item->AssetId)).Font(MCGUI::Font(8, "Bold")).ColorAndOpacity(MCGUI::Accent * 1.6f)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2, 1, 2, 0)
			[
				SNew(STextBlock).Text(FText::FromString(Item->DisplayName)).Font(MCGUI::Font(9)).ColorAndOpacity(MCGUI::Text).AutoWrapText(true)
			]
		]
	];
}

TSharedRef<SWidget> SMCGAssetBrowser::MakeTabs()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const FText Names[] = { LOCTEXT("TAll", "All"), LOCTEXT("TBld", "Buildings"), LOCTEXT("TComp", "Components"), LOCTEXT("TProps", "Street Props") };
	for (int32 i = 0; i < 4; ++i)
	{
		Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)
		[
			SNew(SButton).ContentPadding(FMargin(14, 5))
			.ButtonColorAndOpacity_Lambda([this, i]() { return ActiveTab == i ? MCGUI::Accent : MCGUI::CardHi; })
			.OnClicked_Lambda([this, i]() { ActiveTab = i; if (i != 1 && i != 0) FloorBand = 0; ApplyFilter(); return FReply::Handled(); })
			[SNew(STextBlock).Text(Names[i]).Font(MCGUI::Font(10, "Bold")).ColorAndOpacity(MCGUI::Text)]
		];
	}
	return Row;
}

TSharedRef<SWidget> SMCGAssetBrowser::MakeFloorFilter()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
	[
		SNew(STextBlock).Text(LOCTEXT("Floors", "FLOORS")).Font(MCGUI::Font(8, "Bold")).ColorAndOpacity(MCGUI::Muted)
	];
	const FText Bands[] = { LOCTEXT("FAny", "Any"), LOCTEXT("F1", "G – G+1"), LOCTEXT("F2", "G+2 – G+4"), LOCTEXT("F3", "G+5 – G+9"), LOCTEXT("F4", "G+10+") };
	for (int32 i = 0; i < 5; ++i)
	{
		Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
		[
			SNew(SButton).ContentPadding(FMargin(10, 3))
			.ButtonColorAndOpacity_Lambda([this, i]() { return FloorBand == i ? MCGUI::Accent * 0.8f : MCGUI::Card; })
			.OnClicked_Lambda([this, i]() { FloorBand = i; if (i > 0 && ActiveTab != 0) ActiveTab = 1; ApplyFilter(); return FReply::Handled(); })
			[SNew(STextBlock).Text(Bands[i]).Font(MCGUI::Font(9)).ColorAndOpacity(MCGUI::Text)]
		];
	}
	return Row;
}

TSharedRef<SWidget> SMCGAssetBrowser::MakeStatRow(const FText& Label, const FString& Value) const
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.42f).Padding(0, 3)
		[
			SNew(STextBlock).Text(Label).ColorAndOpacity(MCGUI::Muted).Font(MCGUI::Font(9))
		]
		+ SHorizontalBox::Slot().FillWidth(0.58f).Padding(0, 3)
		[
			SNew(STextBlock).Text(FText::FromString(Value.IsEmpty() ? TEXT("-") : Value)).ColorAndOpacity(MCGUI::Text).Font(MCGUI::Font(9)).AutoWrapText(true)
		];
}

TSharedRef<SWidget> SMCGAssetBrowser::MakeChip(const FString& Text, const FLinearColor& Color) const
{
	return SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(Color).Padding(FMargin(8, 3))
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(MCGUI::Font(8, "Bold")).ColorAndOpacity(MCGUI::Text)
		];
}

void SMCGAssetBrowser::Select(FMCGRecordPtr Item)
{
	Selected = Item;
	RebuildDetails();
}

void SMCGAssetBrowser::RebuildDetails()
{
	if (!DetailsBox.IsValid()) return;
	if (!Selected.IsValid())
	{
		DetailsBox->SetContent(SNew(STextBlock).Text(LOCTEXT("NoSel", "Select an asset to see its details.")).ColorAndOpacity(MCGUI::Muted));
		return;
	}
	const FMCGAssetRecord& R = *Selected;
	const FText* CatName = CategoryNames.Find(R.CategoryId);
	const bool bFav = FMCGUserLists::IsFavourite(R.AssetId);

	TSharedRef<SWrapBox> Chips = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	Chips->AddSlot()[MakeChip(MCGUI::TypeLabel(R), MCGUI::Accent)];
	if (CatName) Chips->AddSlot()[MakeChip(CatName->ToString(), MCGUI::CardHi)];
	if (!R.SourceKit.IsEmpty()) Chips->AddSlot()[MakeChip(R.SourceKit, MCGUI::CardHi)];

	TSharedRef<SWrapBox> Components = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
	TArray<FString> PieceIds;
	R.PieceIds.ParseIntoArray(PieceIds, TEXT(","));
	for (const FString& Id : PieceIds)
	{
		const FMCGRecordPtr P = FindById(Id);
		if (!P.IsValid()) continue;
		Components->AddSlot()
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ToolTipText(FText::FromString(P->DisplayName + TEXT("\n") + P->AssetId))
			.OnClicked_Lambda([this, P]() { Select(P); if (Tiles.IsValid() && Filtered.Contains(P)) Tiles->SetSelection(P, ESelectInfo::Direct); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(MCGUI::CardHi).Padding(0)
					[
						SNew(SMCGThumbnail).Path(P->ThumbnailPath).Size(72).Fallback(TEXT("..."))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().MaxHeight(30)
				[
					SNew(SBox).WidthOverride(72)
					[
						SNew(STextBlock).Text(FText::FromString(P->DisplayName.RightChop(P->DisplayName.Find(TEXT(" - ")) + 3))).Font(MCGUI::Font(7)).ColorAndOpacity(MCGUI::Muted).AutoWrapText(true)
					]
				]
			]
		];
	}

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
		[
			MakeChip(R.AssetId, MCGUI::Accent)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8).HAlign(HAlign_Center)
		[
			SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(MCGUI::CardHi).Padding(0)
			[
				SNew(SMCGThumbnail).Path(R.ThumbnailPath).Size(256).Fallback(R.SourceKit).CloudPath(SMCGWebImage::InstalledThumb(R.SourceKit, R.AssetId))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
		[
			SNew(STextBlock).Text(FText::FromString(R.DisplayName)).Font(MCGUI::Font(15, "Bold")).ColorAndOpacity(MCGUI::Text).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 10)
		[
			Chips
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Id", "Asset ID"), R.AssetId)]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Dims", "Size (W × D × H)"), R.Size.IsZero() ? R.DimensionsCm : MCGUI::Metres(R.Size))]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("FloorsRow", "Floors"), R.Floors < 0 ? FString() : (R.Floors == 0 ? FString(TEXT("G (ground only)")) : FString::Printf(TEXT("G+%d (%d storeys)"), R.Floors, R.Floors + 1)))]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Type", "Type"), MCGUI::TypeLabel(R))]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Lods", "LODs"), R.IsAssembly() ? TEXT("Per piece") : (R.NumLODs > 0 ? FString::Printf(TEXT("LOD0 - LOD%d"), R.NumLODs - 1) : FString()))]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Collision", "Collision"), R.IsAssembly() ? TEXT("From pieces") : R.Collision)]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Quality", "Quality"), R.Quality)]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Kit", "Source Kit"), R.SourceKit)]
		+ SVerticalBox::Slot().AutoHeight()[MakeStatRow(LOCTEXT("Licence", "Licence"), R.Licence)];

	if (PieceIds.Num())
	{
		Box->AddSlot().AutoHeight().Padding(0, 14, 0, 6)
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("Comp", "Kit Components ({0})"), FText::AsNumber(PieceIds.Num()))).Font(MCGUI::Font(11, "Bold")).ColorAndOpacity(MCGUI::Text)
		];
		Box->AddSlot().AutoHeight()[Components];
	}

	// Buildings: wall paint for the copies selected in the level (place first, then pick a colour).
	if (R.AssetType.Contains(TEXT("CompleteBuilding")) || R.IsAssembly())
	{
		Box->AddSlot().AutoHeight().Padding(0, 14, 0, 4)
		[SNew(STextBlock).Text(LOCTEXT("PaintHdr", "Paint colour (buildings selected in the level)")).Font(MCGUI::Font(11, "Bold")).ColorAndOpacity(MCGUI::Text)];
		Box->AddSlot().AutoHeight()[SMCGLivery::MakeWallPaintRow()];
	}

	Box->AddSlot().AutoHeight().Padding(0, 16, 0, 6)
	[
		SNew(SButton).HAlign(HAlign_Center).ButtonColorAndOpacity(MCGUI::Place).ContentPadding(FMargin(10, 8))
		.OnClicked_Lambda([this]() { if (Selected.IsValid()) { FMCGPlacement::PlaceInLevel(*Selected); RebuildNav(); } return FReply::Handled(); })
		[
			SNew(STextBlock).Text(LOCTEXT("Place", "Place in Level")).Font(MCGUI::Font(12, "Bold")).ColorAndOpacity(MCGStyle::OnAccent)
		]
	];
	Box->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 4, 0)
		[
			SNew(SButton).HAlign(HAlign_Center)
			.Text(bFav ? LOCTEXT("Unfav", "★ Favourite") : LOCTEXT("Fav", "☆ Add to Favourites"))
			.OnClicked_Lambda([this]() { if (Selected.IsValid()) { FMCGUserLists::ToggleFavourite(Selected->AssetId); RebuildNav(); ApplyFilter(); RebuildDetails(); } return FReply::Handled(); })
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4, 0, 0, 0)
		[
			SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("Browse", "Show in Content Browser"))
			.OnClicked_Lambda([this]()
			{
				FAssetData Data;
				if (Selected.IsValid() && IAssetRegistry::Get() && IAssetRegistry::Get()->TryGetAssetByObjectPath(Selected->DefinitionPath, Data) == UE::AssetRegistry::EExists::Exists)
				{
					FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get().SyncBrowserToAssets(TArray<FAssetData>{ Data });
				}
				return FReply::Handled();
			})
		]
	];
	Box->AddSlot().AutoHeight().Padding(0, 6)
	[
		SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("Edit", "Edit Definition"))
		.OnClicked_Lambda([this]()
		{
			if (Selected.IsValid() && GEditor) GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Selected->DefinitionPath.TryLoad());
			return FReply::Handled();
		})
	];

	DetailsBox->SetContent(Box);
}

FText SMCGAssetBrowser::StatusText() const
{
	int32 NumIssues = 0, NoThumb = 0;
	if (UMCGAssetRegistrySubsystem* R = Registry()) NumIssues = R->GetRegistryIssues().Num();
	for (const FMCGRecordPtr& I : AllItems) if (I->ThumbnailPath.IsNull()) ++NoThumb;
	return FText::FromString(FString::Printf(TEXT("MCG  |  %d assets  |  %d shown  |  %d registry issues  |  %d without thumbnail%s  |  Standalone, offline"),
		AllItems.Num(), Filtered.Num(), NumIssues, NoThumb, NoThumb ? TEXT(" (run MCG.Thumbnails.Generate)") : TEXT("")));
}

#undef LOCTEXT_NAMESPACE
