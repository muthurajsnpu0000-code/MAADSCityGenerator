#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "AssetRegistry/AssetData.h"

class SMCGPreviewViewport;
class SVerticalBox;
class SWrapBox;
class AMCGCineCar;

/**
 * Vehicle Studio (design: KSRTC Vehicle Studio board).
 * Top: Scene (parts with show/hide) | dark studio viewport with view buttons | Properties (vehicle info, transform, tags).
 * Bottom: Vehicle Library | Components | Materials & Livery | Doors | Drive | Place & Export.
 */
class SMCGVehicleStudio : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGVehicleStudio) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& G, const double Time, const float Dt) override;

private:
	void Refresh();
	void Select(const FAssetData& A);
	void UpdatePreview(bool bReframe);
	AMCGCineCar* Cdo() const;
	void ApplyToSelected();
	AMCGCineCar* PlaceCar();
	void DriveOnSpline();
	TSharedRef<SWidget> MakeScenePanel();
	TSharedRef<SWidget> MakePropsPanel();
	TSharedRef<SWidget> MakeLibraryPanel();
	TSharedRef<SWidget> MakeMaterialsPanel();
	TSharedRef<SWidget> MakeDoorsPanel();
	TSharedRef<SWidget> MakeDrivePanel();
	TSharedRef<SWidget> MakeExportPanel();

	TArray<FAssetData> Cars;
	FAssetData Current;
	FLinearColor Paint = FLinearColor(0.75f, 0.75f, 0.78f);
	float Rough = 0.25f, Metal = 0.6f;
	FString Plate = TEXT("KA 01 AB 1234");
	float SpeedKmh = 30.f;
	float Doors[4] = { 0, 0, 0, 0 };
	bool bShowBody = true, bShowWheels = true, bShowDoors = true, bStudio = true, bTurntable = false;
	float TurnAngle = 0.f;
	FText Status;

	TSharedPtr<SMCGPreviewViewport> Preview;
	TSharedPtr<SWrapBox> CarGrid;
};
