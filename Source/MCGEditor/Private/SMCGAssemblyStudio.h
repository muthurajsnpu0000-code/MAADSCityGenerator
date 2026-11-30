#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "MCGAssembly.h"

class SMCGPreviewViewport;
class SVerticalBox;
class SWrapBox;

/** Modular Assembly (design 08): component library | live building preview | floor setup, variants, presets, Build / Update. */
class SMCGAssemblyStudio : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGAssemblyStudio) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	void Changed(bool bReframe = false);       // rebuild preview + panels
	void RebuildLibrary();
	void RebuildFloors();
	void RebuildPresets();
	void PickPiece(const FString& Piece);
	FText StatsText() const;

	FMCGAsmBuilding B;
	int32 SelFloor = 1, SelBay = 0;
	FString Category = TEXT("Walls");
	FString PresetName = TEXT("My Building");
	int32 Copies = 1;
	TWeakObjectPtr<AActor> LastBuilt;
	FText Status;

	TSharedPtr<SMCGPreviewViewport> Preview;
	TSharedPtr<SVerticalBox> CatBox, FloorBox, PresetBox;
	TSharedPtr<SWrapBox> PieceGrid;
};
