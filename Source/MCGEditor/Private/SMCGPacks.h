#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "MCGLibraryTypes.h"

/** Cloud library page: reads the online catalogue when opened, shows every pack with its asset thumbnails,
 *  search, and a one-click Download button with live progress. Assets are fetched only when asked for. */
class SMCGPacks : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGPacks) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	struct FRow
	{
		FMCGCatalogPack Pack;
		TArray<FMCGCatalogAsset> Assets;
		FString Installed;          // installed version, "" if not
		bool bBusy = false;
		float Fraction = 0.f;
		FString Status;
	};
	void Refresh();
	void Rebuild();
	bool Matches(const FRow& R) const;
	TSharedRef<SWidget> MakeRow(int32 Index);

	TArray<TSharedPtr<FRow>> Rows;
	TSharedPtr<class SVerticalBox> List;
	FText Header;
	FString Search;
	bool bShowDrafts = false;
};
