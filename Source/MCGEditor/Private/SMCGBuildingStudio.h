#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STileView.h"
#include "MCGAssetTypes.h"

class SMCGPreviewViewport;
class SBox;
class SVerticalBox;
typedef TSharedPtr<FMCGAssetRecord> FMCGStudioItem;

/** Building Set Studio (design 02): filters | building grid | live 3D preview | details with paint, Add to Project, Download. */
class SMCGBuildingStudio : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGBuildingStudio) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SMCGBuildingStudio() override;

private:
	void Reload();
	void RebuildFilters();
	void ApplyFilter();
	void Select(FMCGStudioItem Item);
	void RebuildDetails();
	TSharedRef<ITableRow> MakeTile(FMCGStudioItem Item, const TSharedRef<STableViewBase>& Owner);
	int32 Floors(const FMCGAssetRecord& R) const;

	TArray<FMCGStudioItem> All, Filtered;
	TMap<FName, FText> CatNames;
	TSet<FName> CatOn;            // empty = all categories
	bool bBuildings = true;       // Buildings / Components tab
	int32 FloorBand = 0;          // 0 any, 1 G-G+1, 2 G+2-4, 3 G+5-9, 4 G+10+
	FString Search;
	FMCGStudioItem Selected;

	TSharedPtr<STileView<FMCGStudioItem>> Tiles;
	TSharedPtr<SVerticalBox> FilterBox;
	TSharedPtr<SBox> DetailsBox;
	TSharedPtr<SMCGPreviewViewport> Preview;
	FDelegateHandle ChangedHandle;
};
