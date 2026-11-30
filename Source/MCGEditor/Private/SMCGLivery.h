#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "AssetRegistry/AssetData.h"

class UMaterialInterface;
class UMeshComponent;
class SVerticalBox;

/** Materials & Livery: recolour the selected houses, shops and vehicles.
 *  Each colourable material slot on the selection gets a swatch row: Bengaluru paint presets, a custom colour picker and reset.
 *  A change creates (or reuses) a material instance in /Game/MCG_Livery with the new colour and assigns it only to the selected
 *  actors, so the pack's own materials and every other copy of the asset stay untouched. Undo works (Ctrl+Z). */
class SMCGLivery : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGLivery) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SMCGLivery() override;

	/** Repaint the wall paint (Paint / Plaster / Limewash materials) of the selected actors - used by the Asset Library details panel. */
	static int32 PaintSelectedWalls(const FLinearColor& C);
	/** Swatch row of the Bengaluru paint presets; clicking one calls PaintSelectedWalls. */
	static TSharedRef<SWidget> MakeWallPaintRow();

private:
	struct FSlotUse { TWeakObjectPtr<UMeshComponent> Comp; int32 Index = 0; };
	struct FPaintSlot
	{
		TWeakObjectPtr<UMaterialInterface> Base;   // the material before any livery change (parent of our instances)
		FName Param;                               // vector parameter that carries the colour (Tint on MCG packs)
		FLinearColor Color = FLinearColor::White;
		TArray<FSlotUse> Uses;
	};

	void Rebuild();
	void OnSelectionChanged(UObject*);
	void Apply(int32 SlotIdx, const FLinearColor& C);
	void ResetSlot(int32 SlotIdx);
	void RandomiseAll();
	void PickCustom(int32 SlotIdx);
	TSharedRef<SWidget> MakeRow(int32 SlotIdx);

	// Material library: every material instance in installed MCG packs (Poly Haven pack included), searchable.
	void RefreshLibrary();
	void ApplyMaterial(UMaterialInterface* M);
	TArray<FAssetData> LibAll;
	FString LibFilter;
	int32 ActiveSlot = 0;
	TSharedPtr<class SWrapBox> LibGrid;
	TSharedPtr<class FAssetThumbnailPool> ThumbPool;
	TArray<TSharedPtr<struct FSlateBrush>> Brushes;   // tile previews (texture or tint), kept alive while shown

	TArray<FPaintSlot> Slots;
	TSharedPtr<SVerticalBox> List;
	FText Summary;
	FDelegateHandle SelHandle;
};
