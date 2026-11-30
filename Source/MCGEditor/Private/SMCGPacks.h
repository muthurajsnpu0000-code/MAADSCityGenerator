#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "MCGLibraryTypes.h"

/** Packs page: every pack in the MAADS library with size, status and a Download / Install button with live progress. */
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
		FString Installed;          // installed version, "" if not
		bool bBusy = false;
		float Fraction = 0.f;
		FString Status;
	};
	void Refresh();
	void Rebuild();
	TSharedRef<SWidget> MakeRow(int32 Index);

	TArray<TSharedPtr<FRow>> Rows;
	TSharedPtr<class SVerticalBox> List;
	FText Header;
	bool bShowDrafts = true;
};
