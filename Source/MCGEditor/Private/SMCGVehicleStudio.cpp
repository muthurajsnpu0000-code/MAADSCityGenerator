#include "SMCGVehicleStudio.h"
#include "SMCGPreviewViewport.h"
#include "MCGCineCar.h"
#include "MCGStyle.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SplineComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/Selection.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Colors/SColorPicker.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MCGVehicleStudio"

namespace MCGVS
{
	using namespace MCGStyle::Dash;
	FSlateFontInfo HF(float Px) { return MCGStyle::Heading(MCGStyle::Px(Px)); }
	FSlateFontInfo BF(float Px, bool bStrong = false) { return MCGStyle::Body(MCGStyle::Px(Px), bStrong); }
	TSharedRef<SWidget> Panel(const FText& Title, TSharedRef<SWidget> C, FMargin Pad = FMargin(12))
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		if (!Title.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(STextBlock).Text(Title).Font(HF(17)).ColorAndOpacity(DWhite)];
		V->AddSlot().FillHeight(1.f)[C];
		return SNew(SBorder).BorderImage(MCGStyle::Round(12)).BorderBackgroundColor(PanelStroke).Padding(1)
			[SNew(SBorder).BorderImage(MCGStyle::Round(11)).BorderBackgroundColor(PanelFill).Padding(Pad)[V]];
	}
	TSharedRef<SWidget> Btn(const FText& L, TFunction<void()> Do, bool bPrimary = false, float Px = 13, TFunction<bool()> On = nullptr)
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).OnClicked_Lambda([Do]() { Do(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(8)).Padding(1).BorderBackgroundColor_Lambda([bPrimary, On]() { return bPrimary || (On && On()) ? Accent : ItemStroke; })
				[SNew(SBorder).BorderImage(MCGStyle::Round(7)).Padding(FMargin(10, 7)).HAlign(HAlign_Center)
					.BorderBackgroundColor_Lambda([bPrimary, On]() { return bPrimary ? Accent : (On && On()) ? TabFill : ItemFill; })
					[SNew(STextBlock).Text(L).Font(BF(Px, true)).ColorAndOpacity_Lambda([bPrimary, On]() { return FSlateColor(bPrimary ? OnAccent : (On && On()) ? TabText : DWhite); })]]
			];
	}
	TSharedRef<SWidget> Row(const FText& K, TAttribute<FText> V)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f)[SNew(STextBlock).Text(K).Font(BF(12)).ColorAndOpacity(DMuted)]
			+ SHorizontalBox::Slot().FillWidth(0.58f)[SNew(SBorder).BorderImage(MCGStyle::Round(5)).BorderBackgroundColor(ItemFill).Padding(FMargin(8, 3))[SNew(STextBlock).Text(V).Font(BF(12)).ColorAndOpacity(DWhite)]];
	}
	struct FSwatch { const TCHAR* Name; FColor C; };
	const FSwatch Paints[] = {
		{ TEXT("Pearl White"), FColor(0xEE, 0xEF, 0xF0) }, { TEXT("Silky Silver"), FColor(0xB9, 0xBD, 0xC1) }, { TEXT("Granite Grey"), FColor(0x5A, 0x5E, 0x63) },
		{ TEXT("Midnight Black"), FColor(0x12, 0x13, 0x15) }, { TEXT("Fire Red"), FColor(0xB3, 0x16, 0x1C) }, { TEXT("Maroon"), FColor(0x5E, 0x14, 0x1C) },
		{ TEXT("Nexa Blue"), FColor(0x1F, 0x3F, 0x8C) }, { TEXT("Sky Blue"), FColor(0x5C, 0x9C, 0xD6) }, { TEXT("Racing Green"), FColor(0x1E, 0x4D, 0x2B) },
		{ TEXT("Sunset Orange"), FColor(0xE0, 0x6A, 0x1B) }, { TEXT("Taxi Yellow"), FColor(0xF2, 0xC2, 0x1B) }, { TEXT("Bronze"), FColor(0x8A, 0x63, 0x3F) } };
	FString Nice(const FAssetData& A) { FString N = A.AssetName.ToString(); N.RemoveFromStart(TEXT("BP_MCG_")); return N; }
}
using namespace MCGVS;

// ------------------------------------------------------------------ layout
void SMCGVehicleStudio::Construct(const FArguments&)
{
	ChildSlot
	[
		SNew(SBox).Padding(8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(0.64f).Padding(0, 0, 0, 8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(250)[MakeScenePanel()]]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
				[
					Panel(FText::GetEmpty(),
						SNew(SOverlay)
						+ SOverlay::Slot()[SAssignNew(Preview, SMCGPreviewViewport)]
						+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(10)
						[SNew(STextBlock).Font(HF(20)).ColorAndOpacity(DWhite).Text_Lambda([this]() { return FText::FromString(Nice(Current)); })]
						+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(10)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)[Btn(LOCTEXT("VF", "Front"), [this]() { Preview->SetView(TEXT("Left")); bTurntable = false; }, false, 12)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)[Btn(LOCTEXT("VR", "Rear"), [this]() { Preview->SetView(TEXT("Right")); bTurntable = false; }, false, 12)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)[Btn(LOCTEXT("VL", "Left"), [this]() { Preview->SetView(TEXT("Back")); bTurntable = false; }, false, 12)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)[Btn(LOCTEXT("VRi", "Right"), [this]() { Preview->SetView(TEXT("Front")); bTurntable = false; }, false, 12)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)[Btn(LOCTEXT("VT", "Top"), [this]() { Preview->SetView(TEXT("Top")); bTurntable = false; }, false, 12)]
							+ SVerticalBox::Slot().AutoHeight()[Btn(LOCTEXT("VI", "3/4"), [this]() { Preview->SetView(TEXT("ISO")); bTurntable = false; }, false, 12)]
						]
						+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(10)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[Btn(LOCTEXT("Turn", "▶ Turntable"), [this]() { bTurntable = !bTurntable; }, false, 12, [this]() { return bTurntable; })]
							+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[Btn(LOCTEXT("Studio", "Garage"), [this]() { bStudio = !bStudio; Preview->SetGarage(bStudio); }, false, 12, [this]() { return bStudio; })]
							+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SBorder).BorderImage(MCGStyle::Round(8)).BorderBackgroundColor(ToolFill.CopyWithNewOpacity(0.9f)).Padding(FMargin(12, 7))
								[SNew(STextBlock).Text(LOCTEXT("Help", "Orbit: left drag · Pan: middle drag · Zoom: wheel")).Font(BF(12)).ColorAndOpacity(Desc)]]
						], FMargin(4))
				]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(300)[MakePropsPanel()]]
			]
			+ SVerticalBox::Slot().FillHeight(0.36f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.25f).Padding(0, 0, 8, 0)[MakeLibraryPanel()]
				+ SHorizontalBox::Slot().FillWidth(1.15f).Padding(0, 0, 8, 0)[MakeMaterialsPanel()]
				+ SHorizontalBox::Slot().FillWidth(0.9f).Padding(0, 0, 8, 0)[MakeDoorsPanel()]
				+ SHorizontalBox::Slot().FillWidth(0.9f).Padding(0, 0, 8, 0)[MakeDrivePanel()]
				+ SHorizontalBox::Slot().FillWidth(0.95f)[MakeExportPanel()]
			]
		]
	];
	Preview->SetGarage(true);
	Refresh();
}

void SMCGVehicleStudio::Tick(const FGeometry& G, const double Time, const float Dt)
{
	SCompoundWidget::Tick(G, Time, Dt);
	if (bTurntable && Preview.IsValid()) { TurnAngle = FMath::Fmod(TurnAngle + Dt * 25.f, 360.f); Preview->Orbit(TurnAngle); }
}

TSharedRef<SWidget> SMCGVehicleStudio::MakeScenePanel()
{
	auto Part = [this](const FText& L, bool* Flag, const FText& Sub)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(L).Font(BF(13, true)).ColorAndOpacity(DWhite)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Sub).Font(BF(11)).ColorAndOpacity(DMuted)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SCheckBox).IsChecked_Lambda([Flag]() { return *Flag ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this, Flag](ECheckBoxState S) { *Flag = S == ECheckBoxState::Checked; UpdatePreview(false); })];
	};
	return Panel(LOCTEXT("Scene", "Scene"),
		SNew(SScrollBox) + SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[SNew(STextBlock).Font(BF(14, true)).ColorAndOpacity(TabText).Text_Lambda([this]() { return FText::FromString(Nice(Current)); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Part(LOCTEXT("PBody", "Body"), &bShowBody, LOCTEXT("PBodyS", "Shell, glass, lights, plates"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Part(LOCTEXT("PWheels", "Wheels"), &bShowWheels, LOCTEXT("PWheelsS", "FL · FR · RL · RR (spin + steer)"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Part(LOCTEXT("PDoors", "Doors"), &bShowDoors, LOCTEXT("PDoorsS", "Hinged at the front edge"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[SNew(STextBlock).Text(LOCTEXT("Rig", "Rig")).Font(BF(13, true)).ColorAndOpacity(DWhite)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Font(BF(12)).ColorAndOpacity(Desc)
				.Text(LOCTEXT("RigTxt", "MCG Cinematic Car: follows a spline, wheels read the ground (suspension, pitch, roll), doors and paint are keyable in Sequencer."))]
		]);
}

TSharedRef<SWidget> SMCGVehicleStudio::MakePropsPanel()
{
	auto Info = [this](int32 What) -> FText
	{
		AMCGCineCar* C = Cdo(); if (!C || !C->BodyMesh) return FText::FromString(TEXT("-"));
		const FVector S = C->BodyMesh->GetBoundingBox().GetSize() * C->ModelScale;
		switch (What)
		{
		case 0: return FText::FromString(FString::Printf(TEXT("%.2f m"), S.X / 100));
		case 1: return FText::FromString(FString::Printf(TEXT("%.2f m"), S.Y / 100));
		case 2: return FText::FromString(FString::Printf(TEXT("%.2f m"), S.Z / 100));
		case 3: return FText::FromString(FString::Printf(TEXT("%.2f m"), (C->HubFL.X - C->HubRL.X) * C->ModelScale / 100));
		case 4: { int32 N = (C->DoorMeshFL != nullptr) + (C->DoorMeshFR != nullptr) + (C->DoorMeshRL != nullptr) + (C->DoorMeshRR != nullptr); return FText::AsNumber(N); }
		default: return FText::FromString(FString::Printf(TEXT("%.0f cm"), C->WheelRadius * 2 * C->ModelScale));
		}
	};
	return Panel(LOCTEXT("Props", "Properties"),
		SNew(SScrollBox) + SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Text(LOCTEXT("VInfo", "▾ Vehicle Info")).Font(BF(13, true)).ColorAndOpacity(DWhite)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Row(LOCTEXT("Name", "Name"), TAttribute<FText>::CreateLambda([this]() { return FText::FromString(Nice(Current)); }))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Row(LOCTEXT("Len", "Length"), TAttribute<FText>::CreateLambda([Info]() { return Info(0); }))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Row(LOCTEXT("Wid", "Width"), TAttribute<FText>::CreateLambda([Info]() { return Info(1); }))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Row(LOCTEXT("Hei", "Height"), TAttribute<FText>::CreateLambda([Info]() { return Info(2); }))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Row(LOCTEXT("WB", "Wheelbase"), TAttribute<FText>::CreateLambda([Info]() { return Info(3); }))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Row(LOCTEXT("Whl", "Wheel"), TAttribute<FText>::CreateLambda([Info]() { return Info(5); }))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Row(LOCTEXT("Drs", "Opening doors"), TAttribute<FText>::CreateLambda([Info]() { return Info(4); }))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[SNew(STextBlock).Text(LOCTEXT("Plate", "▾ Number Plate")).Font(BF(13, true)).ColorAndOpacity(DWhite)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SEditableTextBox).Text_Lambda([this]() { return FText::FromString(Plate); })
				.OnTextChanged_Lambda([this](const FText& T) { Plate = T.ToString().ToUpper(); UpdatePreview(false); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Text(LOCTEXT("PlateHelp", "Karnataka format, e.g. KA 05 MJ 2632")).Font(BF(11)).ColorAndOpacity(DMuted)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[SNew(STextBlock).Text(LOCTEXT("Tags", "▾ Tags")).Font(BF(13, true)).ColorAndOpacity(DWhite)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("TagsV", "Car · Bengaluru · Cinematic rig")).Font(BF(12)).ColorAndOpacity(Desc)]
		]);
}

TSharedRef<SWidget> SMCGVehicleStudio::MakeLibraryPanel()
{
	return Panel(LOCTEXT("Lib", "Asset Library"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(CarGrid, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6))]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Btn(LOCTEXT("Refresh", "Refresh"), [this]() { Refresh(); }, false, 12)]);
}

TSharedRef<SWidget> SMCGVehicleStudio::MakeMaterialsPanel()
{
	TSharedRef<SWrapBox> Sw = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
	for (const FSwatch& S : Paints)
	{
		const FLinearColor C = FLinearColor::FromSRGBColor(S.C);
		Sw->AddSlot()
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(FText::FromString(S.Name))
			.OnClicked_Lambda([this, C]() { Paint = C; UpdatePreview(false); return FReply::Handled(); })
			[SNew(SBox).WidthOverride(30).HeightOverride(30)[SNew(SBorder).BorderImage(MCGStyle::Round(15)).BorderBackgroundColor(C)]]
		];
	}
	auto Slider = [this](const FText& L, float* V)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.35f).VAlign(VAlign_Center)[SNew(STextBlock).Text(L).Font(BF(12)).ColorAndOpacity(Desc)]
			+ SHorizontalBox::Slot().FillWidth(0.65f).VAlign(VAlign_Center)[SNew(SSlider).Value_Lambda([V]() { return *V; }).OnValueChanged_Lambda([this, V](float X) { *V = X; UpdatePreview(false); })];
	};
	return Panel(LOCTEXT("Mat", "Materials & Livery"),
		SNew(SScrollBox) + SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Sw]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 6)[Btn(LOCTEXT("Custom", "Custom colour..."), [this]()
			{
				FColorPickerArgs A; A.bIsModal = true; A.bUseAlpha = false; A.InitialColor = Paint;
				A.OnColorCommitted = FOnLinearColorValueChanged::CreateLambda([this](FLinearColor C) { Paint = C; UpdatePreview(false); });
				OpenColorPicker(A);
			}, false, 12)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Slider(LOCTEXT("Rough", "Roughness"), &Rough)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Slider(LOCTEXT("Metal", "Metallic"), &Metal)]
		]);
}

TSharedRef<SWidget> SMCGVehicleStudio::MakeDoorsPanel()
{
	const TCHAR* Names[4] = { TEXT("Front Left"), TEXT("Front Right"), TEXT("Rear Left"), TEXT("Rear Right") };
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	for (int32 i = 0; i < 4; ++i)
	{
		V->AddSlot().AutoHeight().Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Names[i])).Font(BF(12)).ColorAndOpacity(Desc)]
			+ SHorizontalBox::Slot().FillWidth(0.55f).VAlign(VAlign_Center)[SNew(SSlider).MinValue(0).MaxValue(75).Value_Lambda([this, i]() { return Doors[i]; })
				.OnValueChanged_Lambda([this, i](float X) { Doors[i] = X; UpdatePreview(false); })]
		];
	}
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)[Btn(LOCTEXT("OpenAll", "Open all"), [this]() { for (float& D : Doors) D = 60; UpdatePreview(false); }, false, 12)]
		+ SHorizontalBox::Slot().FillWidth(1)[Btn(LOCTEXT("Close", "Close all"), [this]() { for (float& D : Doors) D = 0; UpdatePreview(false); }, false, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).AutoWrapText(true).Font(BF(11)).ColorAndOpacity(DMuted).Text(LOCTEXT("DoorHelp", "Keyframe Door Open FL/FR/RL/RR on the car in Sequencer."))];
	return Panel(LOCTEXT("Doors", "Doors"), V);
}

TSharedRef<SWidget> SMCGVehicleStudio::MakeDrivePanel()
{
	return Panel(LOCTEXT("Drive", "Drive & Animation"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).VAlign(VAlign_Center)[SNew(STextBlock).Text(LOCTEXT("Speed", "Speed km/h")).Font(BF(12)).ColorAndOpacity(Desc)]
			+ SHorizontalBox::Slot().FillWidth(0.5f)[SNew(SSpinBox<float>).MinValue(0).MaxValue(160).Value_Lambda([this]() { return SpeedKmh; }).OnValueChanged_Lambda([this](float V) { SpeedKmh = V; })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Btn(LOCTEXT("Spline", "Drive Selected on Spline"), [this]() { DriveOnSpline(); }, false, 12)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).AutoWrapText(true).Font(BF(11)).ColorAndOpacity(DMuted)
			.Text(LOCTEXT("DriveHelp", "Select cars + one spline actor in the level. For shots, keyframe Distance in Sequencer."))]);
}

TSharedRef<SWidget> SMCGVehicleStudio::MakeExportPanel()
{
	return Panel(LOCTEXT("Export", "Place & Export"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Btn(LOCTEXT("Place", "+  Place in Level"), [this]() { PlaceCar(); }, true, 14)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Btn(LOCTEXT("Apply", "Apply Paint, Plate & Doors to Selected"), [this]() { ApplyToSelected(); }, false, 12)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).AutoWrapText(true).Font(BF(12)).ColorAndOpacity(Desc).Text_Lambda([this]() { return Status; })]);
}

// ------------------------------------------------------------------ data
AMCGCineCar* SMCGVehicleStudio::Cdo() const
{
	const UBlueprint* BP = Cast<UBlueprint>(Current.GetAsset());
	return BP && BP->GeneratedClass ? Cast<AMCGCineCar>(BP->GeneratedClass->GetDefaultObject()) : nullptr;
}

void SMCGVehicleStudio::Refresh()
{
	Cars.Reset();
	IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetData> BPs; AR.GetAssetsByClass(UBlueprint::StaticClass()->GetClassPathName(), BPs, true);
	for (const FAssetData& A : BPs) { FString P; A.GetTagValue(FBlueprintTags::ParentClassPath, P); if (P.Contains(TEXT("MCGCineCar"))) Cars.Add(A); }
	Cars.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
	CarGrid->ClearChildren();
	for (const FAssetData& A : Cars)
	{
		CarGrid->AddSlot()
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).OnClicked_Lambda([this, A]() { Select(A); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(8)).Padding(FMargin(10, 7))
				.BorderBackgroundColor_Lambda([this, A]() { return Current == A ? TabFill : ItemFill; })
				[SNew(STextBlock).Text(FText::FromString(Nice(A))).Font(BF(12, true)).ColorAndOpacity_Lambda([this, A]() { return FSlateColor(Current == A ? TabText : DWhite); })]
			]
		];
	}
	if (Cars.Num()) Select(Cars[0]);
}

void SMCGVehicleStudio::Select(const FAssetData& A)
{
	Current = A;
	if (AMCGCineCar* C = Cdo()) { Paint = C->PaintColour; Rough = C->PaintRoughness; Metal = C->PaintMetallic; Plate = C->PlateNumber.ToString(); }
	for (float& D : Doors) D = 0;
	UpdatePreview(true);
}

void SMCGVehicleStudio::UpdatePreview(bool bReframe)
{
	AMCGCineCar* C = Cdo(); if (!C || !Preview.IsValid()) return;
	const float K = C->ModelScale;
	TArray<TPair<UStaticMesh*, FTransform>> M; TArray<TArray<UMaterialInterface*>> Mats;
	// Paint: same rule as the rig (the car's paint list, matched by material name) on body and doors.
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/MAADSCityGenerator/Materials/M_MCG_Flat.M_MCG_Flat"));
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
	MID->SetVectorParameterValue(TEXT("Tint"), Paint); MID->SetScalarParameterValue(TEXT("Roughness"), Rough); MID->SetScalarParameterValue(TEXT("Metallic"), Metal);
	auto Key = [](FString S) { S = S.ToLower(); FString O; for (TCHAR Ch : S) if (FChar::IsAlnum(Ch)) O.AppendChar(Ch); O.RemoveFromStart(TEXT("mi")); return O; };
	TArray<FString> Want; for (const FString& P : C->PaintMaterials) Want.Add(Key(P).Left(40));
	auto PaintMats = [&](UStaticMesh* SM)
	{
		TArray<UMaterialInterface*> Out; if (!SM) return Out;
		const TArray<FStaticMaterial>& L = SM->GetStaticMaterials(); Out.SetNum(L.Num());
		for (int32 i = 0; i < L.Num(); ++i)
		{
			const FString Kk = L[i].MaterialInterface ? Key(L[i].MaterialInterface->GetName()) : FString();
			bool bP = false;
			if (Want.Num()) { for (const FString& W : Want) if (!W.IsEmpty() && !Kk.IsEmpty() && (Kk.Contains(W) || W.Contains(Kk))) bP = true; }
			else bP = Kk.Contains(TEXT("paint")) || Kk.Contains(TEXT("body"));
			if (bP) Out[i] = MID;
		}
		return Out;
	};
	const FTransform BodyT(FQuat::Identity, FVector::ZeroVector, FVector(K));
	if (bShowBody && C->BodyMesh) { M.Add({ C->BodyMesh, BodyT }); Mats.Add(PaintMats(C->BodyMesh)); }
	if (bShowWheels)
	{
		UStaticMesh* WM[4] = { C->WheelMeshFL, C->WheelMeshFR, C->WheelMeshRL, C->WheelMeshRR };
		const FVector Hubs[4] = { C->HubFL, C->HubFR, C->HubRL, C->HubRR };
		for (int32 i = 0; i < 4; ++i) if (UStaticMesh* W = WM[i] ? WM[i] : C->WheelMeshFL.Get()) { M.Add({ W, FTransform(FQuat::Identity, Hubs[i] * K, FVector(K)) }); Mats.Add({}); }
	}
	if (bShowDoors)
	{
		UStaticMesh* DM[4] = { C->DoorMeshFL, C->DoorMeshFR, C->DoorMeshRL, C->DoorMeshRR };
		const FVector H[4] = { C->HingeFL, C->HingeFR, C->HingeRL, C->HingeRR };
		for (int32 i = 0; i < 4; ++i)
			if (DM[i])
			{
				const FTransform Local(FRotator(0, (i % 2 == 0) ? Doors[i] : -Doors[i], 0), H[i]);
				M.Add({ DM[i], Local * BodyT }); Mats.Add(PaintMats(DM[i]));
			}
	}
	Preview->ShowMeshes(M, Mats, bReframe);
	if (bShowBody && C->BodyMesh && C->bShowPlates)
		Preview->AddPlates(FText::FromString(Plate), K, C->PlateFrontPos.Equals(FVector(235, 0, 45)) ? FVector::ZeroVector : C->PlateFrontPos, C->PlateRearPos.Equals(FVector(-232, 0, 60)) ? FVector::ZeroVector : C->PlateRearPos);
}

AMCGCineCar* SMCGVehicleStudio::PlaceCar()
{
	const UBlueprint* BP = Cast<UBlueprint>(Current.GetAsset());
	UWorld* W = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!BP || !W) return nullptr;
	FVector At = FVector::ZeroVector;
	if (GCurrentLevelEditingViewportClient)
	{
		const FVector From = GCurrentLevelEditingViewportClient->GetViewLocation(), Dir = GCurrentLevelEditingViewportClient->GetViewRotation().Vector();
		FHitResult Hit; At = W->LineTraceSingleByChannel(Hit, From, From + Dir * 20000.f, ECC_Visibility) ? Hit.ImpactPoint : From + Dir * 1500.f;
	}
	const FScopedTransaction Tx(LOCTEXT("TxPlace", "MCG place car"));
	AMCGCineCar* C = W->SpawnActor<AMCGCineCar>(BP->GeneratedClass, FTransform(At));
	if (!C) return nullptr;
	C->PaintColour = Paint; C->PaintRoughness = Rough; C->PaintMetallic = Metal; C->PlateNumber = FText::FromString(Plate); C->bApplyPaint = true;
	C->DoorOpenFL = Doors[0]; C->DoorOpenFR = Doors[1]; C->DoorOpenRL = Doors[2]; C->DoorOpenRR = Doors[3];
	C->ApplyLook(); C->UpdateRig(0.f);
	GEditor->SelectNone(true, true); GEditor->SelectActor(C, true, true);
	Status = FText::Format(LOCTEXT("Placed", "Placed {0}."), FText::FromString(C->GetActorLabel()));
	return C;
}

void SMCGVehicleStudio::ApplyToSelected()
{
	int32 N = 0;
	const FScopedTransaction Tx(LOCTEXT("TxApply", "MCG car look"));
	for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
		if (AMCGCineCar* C = Cast<AMCGCineCar>(*It))
		{
			C->Modify(); C->PaintColour = Paint; C->PaintRoughness = Rough; C->PaintMetallic = Metal; C->PlateNumber = FText::FromString(Plate); C->bApplyPaint = true;
			C->DoorOpenFL = Doors[0]; C->DoorOpenFR = Doors[1]; C->DoorOpenRL = Doors[2]; C->DoorOpenRR = Doors[3];
			C->ApplyLook(); C->UpdateRig(0.f); ++N;
		}
	Status = N ? FText::Format(LOCTEXT("Applied", "Updated {0} car(s)."), N) : LOCTEXT("NoneSel", "Select MCG cars in the level first.");
}

void SMCGVehicleStudio::DriveOnSpline()
{
	AActor* SplineA = nullptr; TArray<AMCGCineCar*> Sel;
	for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
	{
		if (AMCGCineCar* C = Cast<AMCGCineCar>(*It)) Sel.Add(C);
		else if (AActor* A = Cast<AActor>(*It)) if (A->FindComponentByClass<USplineComponent>()) SplineA = A;
	}
	if (!SplineA || !Sel.Num()) { Status = LOCTEXT("NeedSel", "Select one spline actor and one or more MCG cars in the level."); return; }
	const FScopedTransaction Tx(LOCTEXT("TxDrive", "MCG drive on spline"));
	for (int32 i = 0; i < Sel.Num(); ++i) { AMCGCineCar* C = Sel[i]; C->Modify(); C->SplineActor = SplineA; C->bAutoDrive = true; C->SpeedKmh = SpeedKmh; C->Distance = i * 1200.f; C->UpdateRig(0.f); }
	Status = FText::Format(LOCTEXT("Driving", "{0} car(s) now follow {1}."), Sel.Num(), FText::FromString(SplineA->GetActorLabel()));
}

#undef LOCTEXT_NAMESPACE
