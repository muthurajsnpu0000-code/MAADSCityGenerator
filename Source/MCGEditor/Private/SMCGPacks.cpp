#include "SMCGPacks.h"
#include "MCGLibraryService.h"
#include "MCGStyle.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Images/SImage.h"
#include "MCGLibrarySource.h"
#include "ImageUtils.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "MCGPacks"

/** Thumbnail from the library (a PNG path relative to the library root). Cached under Saved/MCG/ThumbCache. */
class SMCGWebImage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGWebImage) : _Size(96.f) {}
	SLATE_ARGUMENT(FString, RelPath)
	SLATE_ARGUMENT(float, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& A)
	{
		Brush.ImageSize = FVector2D(A._Size);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		ChildSlot[SNew(SBox).WidthOverride(A._Size).HeightOverride(A._Size)
			[SNew(SBorder).BorderImage(MCGStyle::Round(8)).BorderBackgroundColor(MCGStyle::Dash::ToolFill).Padding(0)
				[SNew(SImage).Image_Lambda([this]() { return Tex.IsValid() ? &Brush : nullptr; })]]];
		if (A._RelPath.IsEmpty()) return;
		const FString Local = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MCG/ThumbCache"), A._RelPath);
		if (IFileManager::Get().FileSize(*Local) > 0) { Load(Local); return; }
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Local), true);
		TSharedPtr<IMCGLibrarySource> Src = IMCGLibrarySource::Create(FMCGLibraryService::LibraryLocation());
		if (!Src) return;
		TWeakPtr<SWidget> Weak = AsShared();
		const FString Part = Local + TEXT(".part");
		IFileManager::Get().Delete(*Part);
		Transfer = Src->Download(A._RelPath, Part, 0, [](int64) {}, [Weak, Part, Local, Src](bool bOk, const FString&)
		{
			if (!bOk) return;
			IFileManager::Get().Move(*Local, *Part);
			if (TSharedPtr<SWidget> W = Weak.Pin()) StaticCastSharedPtr<SMCGWebImage>(W)->Load(Local);
		});
	}
	virtual ~SMCGWebImage() override { if (Transfer.IsValid()) Transfer->Cancel(); }

private:
	void Load(const FString& File)
	{
		if (UTexture2D* T = FImageUtils::ImportFileAsTexture2D(File))
		{
			Tex.Reset(T);
			Brush.SetResourceObject(T);
		}
	}
	FSlateBrush Brush;
	TStrongObjectPtr<UTexture2D> Tex;
	TSharedPtr<IMCGTransfer> Transfer;
};

namespace MCGPk
{
	using namespace MCGStyle::Dash;
	FSlateFontInfo H(float Px) { return MCGStyle::Heading(MCGStyle::Px(Px)); }
	FSlateFontInfo B(float Px, bool bStrong = false) { return MCGStyle::Body(MCGStyle::Px(Px), bStrong); }
	FString Size(int64 Bytes) { return Bytes > (1 << 30) ? FString::Printf(TEXT("%.1f GB"), Bytes / 1073741824.0) : FString::Printf(TEXT("%.0f MB"), Bytes / 1048576.0); }
}
using namespace MCGPk;

static TSharedRef<SWidget> MakeThumbs(const TArray<FMCGCatalogAsset>& Assets, const FString& Search)
{
	TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8));
	int32 Shown = 0;
	for (const FMCGCatalogAsset& A : Assets)
	{
		if (!Search.IsEmpty() && !A.Name.Contains(Search) && !A.Category.Contains(Search)) continue;
		if (++Shown > 24) break;
		Box->AddSlot()
		[
			SNew(SBox).WidthOverride(110).ToolTipText(FText::FromString(A.Name + TEXT("\n") + A.Category))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SMCGWebImage).RelPath(A.ThumbnailPath).Size(110)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Text(FText::FromString(A.Name)).Font(B(11)).ColorAndOpacity(DMuted)]
			]
		];
	}
	return Box;
}

void SMCGPacks::Construct(const FArguments&)
{
	ChildSlot
	[
		SNew(SBox).Padding(FMargin(60, 34, 60, 28))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Title", "MAADS Cloud Library")).Font(H(40)).ColorAndOpacity(DWhite)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
			[
				SNew(SBox).MaxDesiredWidth(520)
				[SNew(SSearchBox).HintText(LOCTEXT("SearchHint", "Search packs and assets (road, median, flyover...)"))
					.OnTextChanged_Lambda([this](const FText& T) { Search = T.ToString(); Rebuild(); })]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 16)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(B(16)).ColorAndOpacity(Desc).AutoWrapText(true).Text_Lambda([this]() { return Header; })]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)
				[
					SNew(SCheckBox).IsChecked_Lambda([this]() { return bShowDrafts ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bShowDrafts = S == ECheckBoxState::Checked; Refresh(); })
					[SNew(STextBlock).Text(LOCTEXT("Drafts", "Show drafts")).Font(B(14)).ColorAndOpacity(Desc)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").OnClicked_Lambda([this]() { Refresh(); return FReply::Handled(); })
					[SNew(SBorder).BorderImage(MCGStyle::Round(10)).BorderBackgroundColor(ToolFill).Padding(FMargin(16, 8))[SNew(STextBlock).Text(LOCTEXT("Refresh", "Refresh")).Font(B(14, true)).ColorAndOpacity(DWhite)]]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(16)).BorderBackgroundColor(PanelFill).Padding(14)
				[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(List, SVerticalBox)]]
			]
		]
	];
	Refresh();
}

void SMCGPacks::Refresh()
{
	Header = FText::Format(LOCTEXT("Reading", "Reading library at {0}..."), FText::FromString(FMCGLibraryService::LibraryLocation()));
	TWeakPtr<SMCGPacks> Weak = StaticCastSharedRef<SMCGPacks>(AsShared());
	FMCGLibraryService::FetchCatalog(bShowDrafts, [Weak](bool bOk, const FMCGCatalog& Cat, const FString& Err)
	{
		TSharedPtr<SMCGPacks> Me = Weak.Pin(); if (!Me) return;
		Me->Rows.Reset();
		if (!bOk) { Me->Header = FText::FromString(Err); Me->Rebuild(); return; }
		int64 Total = 0;
		for (const FMCGCatalogPack& P : Cat.Packs)
		{
			TSharedPtr<FRow> R = MakeShared<FRow>(); R->Pack = P;
			for (const FMCGCatalogAsset& A : Cat.Assets) if (A.PackId == P.Id && !A.bDeprecated) R->Assets.Add(A);
			R->Installed = FMCGLibraryService::InstalledVersion(P.Id);
			if (R->Installed.IsEmpty()) R->Installed = FMCGLibraryService::LocalPackVersion(P.Name);
			Total += P.SizeBytes; Me->Rows.Add(R);
		}
		Me->Header = FText::Format(LOCTEXT("Count", "{0} packs in the library ({1}). Install only what you need; everything is checked file by file."),
			Me->Rows.Num(), FText::FromString(Size(Total)));
		Me->Rebuild();
	});
}

void SMCGPacks::Rebuild()
{
	if (!List.IsValid()) return;
	List->ClearChildren();
	for (int32 i = 0; i < Rows.Num(); ++i) if (Matches(*Rows[i])) List->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[MakeRow(i)];
}

bool SMCGPacks::Matches(const FRow& R) const
{
	if (Search.IsEmpty()) return true;
	if (R.Pack.Name.Contains(Search) || R.Pack.Id.Contains(Search)) return true;
	for (const FMCGCatalogAsset& A : R.Assets)
	{
		if (A.Name.Contains(Search) || A.Category.Contains(Search)) return true;
		for (const FString& T : A.Tags) if (T.Contains(Search)) return true;
	}
	return false;
}

TSharedRef<SWidget> SMCGPacks::MakeRow(int32 Index)
{
	TSharedPtr<FRow> R = Rows[Index];
	const bool bDraft = R->Pack.Status == EMCGPackStatus::Draft;
	TWeakPtr<FRow> WR = R;
	TWeakPtr<SMCGPacks> Weak = StaticCastSharedRef<SMCGPacks>(AsShared());

	auto ButtonText = [WR]()
	{
		TSharedPtr<FRow> Row = WR.Pin(); if (!Row) return FText();
		if (Row->bBusy) return LOCTEXT("Working", "Installing...");
		if (Row->Installed.IsEmpty()) return LOCTEXT("Install", "Download & Install");
		return Row->Installed == Row->Pack.Version.ToString() ? LOCTEXT("Installed", "Installed") : LOCTEXT("Update", "Update");
	};
	auto CanClick = [WR]()
	{
		TSharedPtr<FRow> Row = WR.Pin();
		return Row && !Row->bBusy && Row->Installed != Row->Pack.Version.ToString();
	};
	auto OnInstall = [WR, Weak]()
	{
		TSharedPtr<FRow> Row = WR.Pin(); if (!Row) return FReply::Handled();
		Row->bBusy = true; Row->Fraction = 0.f; Row->Status = TEXT("Starting...");
		FMCGLibraryService::Install(Row->Pack.Id, true, FString(),
			[WR](float F, const FString& S) { if (TSharedPtr<FRow> X = WR.Pin()) { X->Fraction = F; X->Status = S; } },
			[WR, Weak](bool bOk, const FString& Msg)
			{
				if (TSharedPtr<FRow> X = WR.Pin())
				{
					X->bBusy = false; X->Status = Msg;
					if (bOk) X->Installed = X->Pack.Version.ToString();
				}
			});
		return FReply::Handled();
	};

	return SNew(SBorder).BorderImage(MCGStyle::Round(12)).BorderBackgroundColor(ItemFill).Padding(FMargin(18, 14))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(R->Pack.Name)).Font(B(18, true)).ColorAndOpacity(DWhite)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0).VAlign(VAlign_Center)
					[
						SNew(SBorder).BorderImage(MCGStyle::Round(8)).Padding(FMargin(8, 2)).Visibility(bDraft ? EVisibility::Visible : EVisibility::Collapsed)
						.BorderBackgroundColor(MCGStyle::Highlight)[SNew(STextBlock).Text(LOCTEXT("Draft", "DRAFT")).Font(B(11, true)).ColorAndOpacity(OnAccent)]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[
					SNew(STextBlock).Font(B(13)).ColorAndOpacity(DMuted)
					.Text(FText::FromString(FString::Printf(TEXT("%s   ·   v%s   ·   %s   ·   %s"), *R->Pack.Id, *R->Pack.Version.ToString(), *Size(R->Pack.SizeBytes), *R->Pack.Licence)))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).IsEnabled_Lambda(CanClick).OnClicked_Lambda(OnInstall)
				[
					SNew(SBox).MinDesiredWidth(190).HeightOverride(42)
					[
						SNew(SBorder).BorderImage(MCGStyle::Round(10)).HAlign(HAlign_Center).VAlign(VAlign_Center)
						.BorderBackgroundColor_Lambda([CanClick]() { return CanClick() ? Accent : ToolFill; })
						[SNew(STextBlock).Text_Lambda(ButtonText).Font(B(15, true)).ColorAndOpacity_Lambda([CanClick]() { return FSlateColor(CanClick() ? OnAccent : DWhite); })]
					]
				]
			]
		]
		// Asset thumbnails (fetched from the library, cached locally).
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
		[
			MakeThumbs(R->Assets, Search)
		]
		// Progress (only while installing or right after).
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
		[
			SNew(SVerticalBox).Visibility_Lambda([WR]() { TSharedPtr<FRow> X = WR.Pin(); return X && (X->bBusy || !X->Status.IsEmpty()) ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(8)
				[SNew(SProgressBar).FillColorAndOpacity(Accent).Percent_Lambda([WR]() { TSharedPtr<FRow> X = WR.Pin(); return X ? TOptional<float>(X->Fraction) : TOptional<float>(); })]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[SNew(STextBlock).Font(B(12)).ColorAndOpacity(Desc).Text_Lambda([WR]() { TSharedPtr<FRow> X = WR.Pin(); return FText::FromString(X ? X->Status : FString()); })]
		]
	];
}

#undef LOCTEXT_NAMESPACE
