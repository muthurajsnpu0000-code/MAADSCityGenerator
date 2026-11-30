#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STileView.h"
#include "MCGAssetTypes.h"

class UMCGAssetRegistrySubsystem;
class SBox;
class SScrollBox;
typedef TSharedPtr<FMCGAssetRecord> FMCGRecordPtr;

/** One entry of the left-hand navigation: what it shows and how to match records. */
struct FMCGNavItem
{
	FText Label;
	int32 Count = 0;
	int32 Indent = 0;
	bool bHeader = false;
	FString Group;   // collapsible section this row belongs to (empty = always shown)
	TFunction<bool(const FMCGAssetRecord&)> Match;
};


/**
 * MCG Asset Library: navigation tree with counts, a thumbnail grid, and a details panel with
 * stats, kit components and Place in Level. Thumbnails stream in per visible card; nothing else loads.
 */
class SMCGAssetBrowser : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGAssetBrowser) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SMCGAssetBrowser() override;

private:
	UMCGAssetRegistrySubsystem* Registry() const;
	void Reload();
	void RebuildNav();
	void ApplyFilter();
	void Select(FMCGRecordPtr Item);
	void RebuildDetails();
	FMCGRecordPtr FindById(const FString& Id) const;

	TSharedRef<ITableRow> MakeTile(FMCGRecordPtr Item, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<SWidget> MakeStatRow(const FText& Label, const FString& Value) const;
	TSharedRef<SWidget> MakeChip(const FString& Text, const FLinearColor& Color) const;
	FText StatusText() const;

	TArray<FMCGRecordPtr> AllItems;
	TArray<FMCGRecordPtr> Filtered;
	TArray<FMCGNavItem> Nav;
	TMap<FName, FText> CategoryNames;
	int32 ActiveNav = 0;
	TSet<FString> Open;   // expanded sidebar sections (all start collapsed)
	int32 ActiveTab = 0;   // 0 All, 1 Buildings, 2 Components, 3 Street Props
	int32 FloorBand = 0;   // 0 any, 1 G..G+1, 2 G+2..4, 3 G+5..9, 4 G+10+
	TSharedRef<SWidget> MakeTabs();
	TSharedRef<SWidget> MakeFloorFilter();
	FString SearchText;
	FMCGRecordPtr Selected;

	TSharedPtr<STileView<FMCGRecordPtr>> Tiles;
	TSharedPtr<SScrollBox> NavBox;
	TSharedPtr<SBox> DetailsBox;
	TSharedPtr<class STextBlock> GridTitle;
	FDelegateHandle ChangedHandle;
};
