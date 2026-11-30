#include "SMCGLivery.h"
#include "MCGStyle.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "GameFramework/Actor.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "UObject/Package.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Colors/SColorPicker.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SSearchBox.h"
#include "AssetThumbnail.h"
#include "Engine/Texture.h"
#include "Widgets/Images/SImage.h"
#include "Styling/SlateBrush.h"
#include "AssetRegistry/AssetRegistryModule.h"

#define LOCTEXT_NAMESPACE "MCGLivery"

namespace MCGLiv
{
	using namespace MCGStyle::Dash;
	FSlateFontInfo H(float Px) { return MCGStyle::Heading(MCGStyle::Px(Px)); }
	FSlateFontInfo B(float Px, bool bStrong = false) { return MCGStyle::Body(MCGStyle::Px(Px), bStrong); }

	struct FPreset { const TCHAR* Name; FColor C; };
	// Colours seen on Bengaluru houses, shops, autos and buses.
	const FPreset Presets[] = {
		{ TEXT("Lime wash"),     FColor(0xF2, 0xEE, 0xE0) }, { TEXT("Cream"),       FColor(0xF1, 0xE2, 0xB8) },
		{ TEXT("Peach"),         FColor(0xF2, 0xB8, 0x8F) }, { TEXT("Temple ochre"), FColor(0xD9, 0x9A, 0x2B) },
		{ TEXT("Mint"),          FColor(0x9F, 0xD8, 0xB8) }, { TEXT("Sky blue"),    FColor(0x8C, 0xC6, 0xE8) },
		{ TEXT("Lilac"),         FColor(0xC3, 0xA6, 0xD9) }, { TEXT("Pink"),        FColor(0xEE, 0x9C, 0xB8) },
		{ TEXT("Brick red"),     FColor(0xA8, 0x45, 0x32) }, { TEXT("Grey"),        FColor(0x9A, 0x9C, 0x9C) },
		{ TEXT("Auto green"),    FColor(0x2E, 0x8B, 0x3E) }, { TEXT("Auto yellow"), FColor(0xF2, 0xC2, 0x1B) },
		{ TEXT("BMTC blue"),     FColor(0x1E, 0x4F, 0x9C) }, { TEXT("Vajra red"),   FColor(0xC0, 0x22, 0x2B) },
		{ TEXT("Car white"),     FColor(0xEC, 0xEE, 0xF0) }, { TEXT("Car silver"),  FColor(0xB4, 0xB8, 0xBC) },
		{ TEXT("Car black"),     FColor(0x18, 0x1A, 0x1C) }, { TEXT("Maroon"),      FColor(0x6B, 0x1E, 0x2A) },
	};

	/** The vector parameter that carries a material's colour: Tint (MCG packs), else the first colour-like name. */
	FName ColourParam(UMaterialInterface* M)
	{
		TArray<FMaterialParameterInfo> Infos; TArray<FGuid> Ids;
		M->GetAllVectorParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& I : Infos) if (I.Name == TEXT("Tint")) return I.Name;
		for (const TCHAR* Key : { TEXT("Paint"), TEXT("Colour"), TEXT("Color"), TEXT("Base"), TEXT("Tint"), TEXT("Albedo") })
			for (const FMaterialParameterInfo& I : Infos) if (I.Name.ToString().Contains(Key)) return I.Name;
		return NAME_None;
	}

	/** Material the slot had before any livery change (our instances live in /Game/MCG_Livery and point to it). */
	UMaterialInterface* BaseOf(UMaterialInterface* M)
	{
		if (UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(M))
			if (MI->GetPathName().StartsWith(TEXT("/Game/MCG_Livery/")) && MI->Parent) return MI->Parent;
		return M;
	}
}
using namespace MCGLiv;

SMCGLivery::~SMCGLivery()
{
	if (SelHandle.IsValid() && GEditor) GEditor->GetSelectedActors()->SelectionChangedEvent.Remove(SelHandle);
}

void SMCGLivery::Construct(const FArguments&)
{
	auto Btn = [](const FText& Label, const FText& Tip, bool bPrimary, TFunction<void()> Do)
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(Tip)
			.OnClicked_Lambda([Do]() { Do(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(10)).Padding(FMargin(18, 9))
				.BorderBackgroundColor(bPrimary ? Accent : ToolFill)
				[SNew(STextBlock).Text(Label).Font(B(15, true)).ColorAndOpacity(bPrimary ? OnAccent : DWhite)]
			];
	};

	ChildSlot
	[
		SNew(SBox).Padding(FMargin(60, 34, 60, 28))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Title", "Materials & Livery")).Font(H(40)).ColorAndOpacity(DWhite)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 18)
			[
				SNew(STextBlock).Font(B(16)).ColorAndOpacity(Desc).AutoWrapText(true)
				.Text(LOCTEXT("Sub", "Select houses, shops or vehicles in the level. Pick a colour for a paint, or click a paint and then a material on the right to swap the texture. Only the selected actors change. Ctrl+Z undoes."))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(B(15, true)).ColorAndOpacity(Tagline).Text_Lambda([this]() { return Summary; })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)
				[Btn(LOCTEXT("Random", "Random Bengaluru colours"), LOCTEXT("RandomTip", "Give every paint on the selection a different local colour"), true, [this]() { RandomiseAll(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)
				[Btn(LOCTEXT("ResetAll", "Reset all"), LOCTEXT("ResetAllTip", "Back to the original materials"), false, [this]() { for (int32 i = 0; i < Slots.Num(); ++i) ResetSlot(i); Rebuild(); })]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				// Left: the paints on the selection (click a row to make it the target for the library).
				+ SHorizontalBox::Slot().FillWidth(0.58f).Padding(0, 0, 14, 0)
				[
					SNew(SBorder).BorderImage(MCGStyle::Round(16)).BorderBackgroundColor(PanelFill).Padding(14)
					[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(List, SVerticalBox)]]
				]
				// Right: material library (all MCG pack materials, Poly Haven pack included).
				+ SHorizontalBox::Slot().FillWidth(0.42f)
				[
					SNew(SBorder).BorderImage(MCGStyle::Round(16)).BorderBackgroundColor(PanelFill).Padding(14)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
						[SNew(STextBlock).Text(LOCTEXT("Lib", "Material library")).Font(H(20)).ColorAndOpacity(DWhite)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
						[
							SNew(SSearchBox).HintText(LOCTEXT("LibHint", "Search: brick, plaster, asphalt, wood..."))
							.OnTextChanged_Lambda([this](const FText& T) { LibFilter = T.ToString(); RefreshLibrary(); })
						]
						+ SVerticalBox::Slot().FillHeight(1.f)
						[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(LibGrid, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8))]]
					]
				]
			]
		]
	];

	ThumbPool = MakeShared<FAssetThumbnailPool>(256);
	FARFilter F; F.ClassPaths.Add(UMaterialInstanceConstant::StaticClass()->GetClassPathName()); F.bRecursivePaths = true;
	TArray<FAssetData> All;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().GetAssets(F, All);
	for (const FAssetData& A : All)
	{
		const FString P = A.PackagePath.ToString();
		const FString N = A.AssetName.ToString();
		// Skip leftovers from imported models (lambert12, "material") - they mean nothing to a user.
		if (N.StartsWith(TEXT("lambert"), ESearchCase::IgnoreCase) || N.Equals(TEXT("material"), ESearchCase::IgnoreCase) || N.Equals(TEXT("MI_material"), ESearchCase::IgnoreCase)) continue;
		if (P.StartsWith(TEXT("/MCGPack_")) && P.Contains(TEXT("/Materials"))) LibAll.Add(A);
	}
	// Poly Haven surfaces first, then the kit materials; alphabetical inside each.
	LibAll.Sort([](const FAssetData& A, const FAssetData& B)
	{
		const bool PA = A.AssetName.ToString().StartsWith(TEXT("MI_PH_")), PB = B.AssetName.ToString().StartsWith(TEXT("MI_PH_"));
		return PA != PB ? PA : A.AssetName.LexicalLess(B.AssetName);
	});

	if (GEditor) SelHandle = GEditor->GetSelectedActors()->SelectionChangedEvent.AddSP(this, &SMCGLivery::OnSelectionChanged);
	Rebuild();
	RefreshLibrary();
}

void SMCGLivery::RefreshLibrary()
{
	if (!LibGrid.IsValid()) return;
	LibGrid->ClearChildren();
	Brushes.Reset();
	int32 Shown = 0;
	for (const FAssetData& A : LibAll)
	{
		const FString Name = A.AssetName.ToString(), Path = A.PackagePath.ToString();
		if (!LibFilter.IsEmpty() && !Name.Contains(LibFilter) && !Path.Contains(LibFilter)) continue;
		if (++Shown > 150) break;   // keep the grid light; search narrows it
		// Preview = the material's own base-colour texture (or its tint): packs are built headless, so there are no rendered thumbnails.
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->ImageSize = FVector2D(96, 96);
		Brush->TintColor = FLinearColor::White;
		if (UMaterialInterface* M = Cast<UMaterialInterface>(A.GetAsset()))
		{
			UTexture* Tex = nullptr; FLinearColor Tint = FLinearColor::White;
			M->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColorTex")), Tex);
			const bool bTint = M->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
			if (Tex) { Brush->SetResourceObject(Tex); if (bTint) Brush->TintColor = Tint; }
			else { Brush->SetResourceObject(nullptr); Brush->DrawAs = ESlateBrushDrawType::Box; Brush->TintColor = bTint ? Tint : FLinearColor(0.4f, 0.4f, 0.4f); }
		}
		Brushes.Add(Brush);
		FString Label = Name; Label.RemoveFromStart(TEXT("MI_PH_")); Label.RemoveFromStart(TEXT("MI_")); Label.ReplaceInline(TEXT("_"), TEXT(" "));
		const FSoftObjectPath SP = A.GetSoftObjectPath();
		LibGrid->AddSlot()
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(FText::FromString(A.GetObjectPathString()))
			.OnClicked_Lambda([this, SP]() { ApplyMaterial(Cast<UMaterialInterface>(SP.TryLoad())); return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(104)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(96).HeightOverride(96)[SNew(SImage).Image(Brush.Get())]]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Text(FText::FromString(Label)).Font(B(12)).ColorAndOpacity(Desc).AutoWrapText(true)]
				]
			]
		];
	}
	if (LibAll.Num() == 0)
		LibGrid->AddSlot()[SNew(STextBlock).Text(LOCTEXT("NoLib", "No material packs installed yet. Install maads.polyhaven from the Assets page.")).Font(B(14)).ColorAndOpacity(DMuted).AutoWrapText(true)];
}

void SMCGLivery::ApplyMaterial(UMaterialInterface* M)
{
	if (!M || !Slots.IsValidIndex(ActiveSlot)) return;
	const FScopedTransaction Tx(LOCTEXT("SetMat", "MCG livery material"));
	for (const FSlotUse& U : Slots[ActiveSlot].Uses)
		if (UMeshComponent* Comp = U.Comp.Get()) { Comp->Modify(); Comp->SetMaterial(U.Index, M); }
}

void SMCGLivery::OnSelectionChanged(UObject*) { Rebuild(); }

void SMCGLivery::Rebuild()
{
	Slots.Reset();
	ActiveSlot = 0;
	int32 Actors = 0;
	if (GEditor)
	{
		for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
		{
			AActor* A = Cast<AActor>(*It);
			if (!A) continue;
			++Actors;
			TArray<UMeshComponent*> Comps; A->GetComponents(Comps);
			for (UMeshComponent* C : Comps)
			{
				for (int32 i = 0; i < C->GetNumMaterials(); ++i)
				{
					UMaterialInterface* Cur = C->GetMaterial(i);
					if (!Cur) continue;
					UMaterialInterface* Base = BaseOf(Cur);
					const FName P = ColourParam(Cur);
					// Materials without a colour control (other packs, Fab assets) still get a row: their texture can be swapped from the library.
					int32 Found = Slots.IndexOfByPredicate([Base](const FPaintSlot& S) { return S.Base.Get() == Base; });
					if (Found == INDEX_NONE)
					{
						FPaintSlot S; S.Base = Base; S.Param = P;
						FLinearColor V; if (Cur->GetVectorParameterValue(FHashedMaterialParameterInfo(P), V)) S.Color = V;
						Found = Slots.Add(S);
					}
					Slots[Found].Uses.Add({ C, i });
				}
			}
		}
	}
	Summary = Actors == 0
		? LOCTEXT("None", "Nothing selected - click a building or vehicle in the viewport.")
		: FText::Format(LOCTEXT("Count", "{0} actor(s) selected - {1} paint(s) you can change"), Actors, Slots.Num());

	if (!List.IsValid()) return;
	List->ClearChildren();
	for (int32 i = 0; i < Slots.Num(); ++i)
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[MakeRow(i)];
}

TSharedRef<SWidget> SMCGLivery::MakeRow(int32 SlotIdx)
{
	const FPaintSlot& S = Slots[SlotIdx];
	FString Name = S.Base.IsValid() ? S.Base->GetName() : TEXT("?");
	Name.RemoveFromStart(TEXT("MI_")); Name.ReplaceInline(TEXT("_"), TEXT(" "));

	TSharedRef<SWrapBox> Swatches = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
	for (const FPreset& P : Presets)
	{
		const FLinearColor C = FLinearColor::FromSRGBColor(P.C);
		Swatches->AddSlot()
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(FText::FromString(P.Name))
			.OnClicked_Lambda([this, SlotIdx, C]() { Apply(SlotIdx, C); return FReply::Handled(); })
			[SNew(SBox).WidthOverride(30).HeightOverride(30)[SNew(SBorder).BorderImage(MCGStyle::Round(7)).BorderBackgroundColor(C)]]
		];
	}
	Swatches->AddSlot()
	[
		SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(LOCTEXT("CustomTip", "Any colour"))
		.OnClicked_Lambda([this, SlotIdx]() { PickCustom(SlotIdx); return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(MCGStyle::Round(7)).BorderBackgroundColor(ToolFill).Padding(FMargin(12, 6))
			[SNew(STextBlock).Text(LOCTEXT("Custom", "Custom...")).Font(B(13, true)).ColorAndOpacity(DWhite)]
		]
	];
	Swatches->AddSlot()
	[
		SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(LOCTEXT("ResetTip", "Original material"))
		.OnClicked_Lambda([this, SlotIdx]() { ResetSlot(SlotIdx); Rebuild(); return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(MCGStyle::Round(7)).BorderBackgroundColor(ToolFill).Padding(FMargin(12, 6))
			[SNew(STextBlock).Text(LOCTEXT("Reset", "Reset")).Font(B(13, true)).ColorAndOpacity(DMuted)]
		]
	];

	// Clicking the row makes it the target for the material library (highlighted in cyan).
	return SNew(SBorder).BorderImage(MCGStyle::Round(12)).Padding(FMargin(14, 12))
	.BorderBackgroundColor_Lambda([this, SlotIdx]() { return ActiveSlot == SlotIdx ? TabFill : ItemFill; })
	.OnMouseButtonDown_Lambda([this, SlotIdx](const FGeometry&, const FPointerEvent&) { ActiveSlot = SlotIdx; return FReply::Handled(); })
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 14, 0)
		[
			SNew(SBox).WidthOverride(52).HeightOverride(52)
			[SNew(SBorder).BorderImage(MCGStyle::Round(10)).BorderBackgroundColor_Lambda([this, SlotIdx]() { return Slots.IsValidIndex(SlotIdx) ? Slots[SlotIdx].Color : FLinearColor::Black; })]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 20, 0)
		[
			SNew(SBox).WidthOverride(230)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Name)).Font(B(16, true)).ColorAndOpacity(DWhite)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[SNew(STextBlock).Text(FText::Format(LOCTEXT("Uses", "used {0} time(s) on the selection"), S.Uses.Num())).Font(B(13)).ColorAndOpacity(DMuted)]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Swatches]
	];
}

void SMCGLivery::Apply(int32 SlotIdx, const FLinearColor& C)
{
	if (!Slots.IsValidIndex(SlotIdx)) return;
	FPaintSlot& S = Slots[SlotIdx];
	UMaterialInterface* Base = S.Base.Get();
	if (!Base) return;
	if (S.Param.IsNone())   // no colour control: wrap it in our master's tint is not possible, so tell the user
	{
		Summary = LOCTEXT("NoTint", "That paint has no colour control - pick a material from the library on the right instead.");
		return;
	}

	// One instance per (material, colour), shared by every actor painted that colour.
	const FColor Srgb = C.ToFColorSRGB();
	const FString Name = FString::Printf(TEXT("MI_%s_%02X%02X%02X"), *Base->GetName(), Srgb.R, Srgb.G, Srgb.B);
	const FString Folder = TEXT("/Game/MCG_Livery");
	UMaterialInstanceConstant* MI = LoadObject<UMaterialInstanceConstant>(nullptr, *(Folder / Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!MI)
	{
		UMaterialInstanceConstantFactoryNew* F = NewObject<UMaterialInstanceConstantFactoryNew>();
		F->InitialParent = Base;
		MI = Cast<UMaterialInstanceConstant>(FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get()
			.CreateAsset(Name, Folder, UMaterialInstanceConstant::StaticClass(), F));
		if (!MI) return;
		MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(S.Param), C);
		MI->PostEditChange();
		MI->MarkPackageDirty();
	}

	const FScopedTransaction Tx(LOCTEXT("Paint", "MCG livery colour"));
	for (const FSlotUse& U : S.Uses)
		if (UMeshComponent* Comp = U.Comp.Get()) { Comp->Modify(); Comp->SetMaterial(U.Index, MI); }
	S.Color = C;
}

void SMCGLivery::ResetSlot(int32 SlotIdx)
{
	if (!Slots.IsValidIndex(SlotIdx)) return;
	const FScopedTransaction Tx(LOCTEXT("ResetPaint", "MCG livery reset"));
	for (const FSlotUse& U : Slots[SlotIdx].Uses)
		if (UMeshComponent* Comp = U.Comp.Get()) { Comp->Modify(); Comp->SetMaterial(U.Index, nullptr); }   // back to the mesh's own material
}

void SMCGLivery::RandomiseAll()
{
	const int32 N = UE_ARRAY_COUNT(Presets);
	for (int32 i = 0; i < Slots.Num(); ++i) Apply(i, FLinearColor::FromSRGBColor(Presets[FMath::RandRange(0, N - 1)].C));
}

void SMCGLivery::PickCustom(int32 SlotIdx)
{
	if (!Slots.IsValidIndex(SlotIdx)) return;
	FColorPickerArgs Args;
	Args.bIsModal = true;
	Args.bUseAlpha = false;
	Args.InitialColor = Slots[SlotIdx].Color;
	Args.OnColorCommitted = FOnLinearColorValueChanged::CreateLambda([this, SlotIdx](FLinearColor C) { Apply(SlotIdx, C); });
	OpenColorPicker(Args);
}

namespace MCGLiv
{
	UMaterialInstanceConstant* LiveryInstance(UMaterialInterface* Base, FName Param, const FLinearColor& C)
	{
		const FColor Srgb = C.ToFColorSRGB();
		const FString Name = FString::Printf(TEXT("MI_%s_%02X%02X%02X"), *Base->GetName(), Srgb.R, Srgb.G, Srgb.B);
		const FString Folder = TEXT("/Game/MCG_Livery");
		UMaterialInstanceConstant* MI = LoadObject<UMaterialInstanceConstant>(nullptr, *(Folder / Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (MI) return MI;
		UMaterialInstanceConstantFactoryNew* F = NewObject<UMaterialInstanceConstantFactoryNew>();
		F->InitialParent = Base;
		MI = Cast<UMaterialInstanceConstant>(FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get()
			.CreateAsset(Name, Folder, UMaterialInstanceConstant::StaticClass(), F));
		if (MI) { MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Param), C); MI->PostEditChange(); MI->MarkPackageDirty(); }
		return MI;
	}
	bool IsWallPaint(const UMaterialInterface* M)
	{
		const FString N = M->GetName();
		return N.Contains(TEXT("Paint")) || N.Contains(TEXT("Plaster")) || N.Contains(TEXT("Limewash")) || N.Contains(TEXT("Wall"));
	}
}

int32 SMCGLivery::PaintSelectedWalls(const FLinearColor& C)
{
	if (!GEditor) return 0;
	const FScopedTransaction Tx(LOCTEXT("PaintWalls", "MCG wall paint"));
	int32 Changed = 0;
	for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
	{
		AActor* A = Cast<AActor>(*It); if (!A) continue;
		TArray<UMeshComponent*> Comps; A->GetComponents(Comps);
		for (UMeshComponent* Comp : Comps)
			for (int32 i = 0; i < Comp->GetNumMaterials(); ++i)
			{
				UMaterialInterface* Cur = Comp->GetMaterial(i); if (!Cur) continue;
				UMaterialInterface* Base = BaseOf(Cur);
				if (!IsWallPaint(Base)) continue;
				const FName P = ColourParam(Base); if (P.IsNone()) continue;
				if (UMaterialInstanceConstant* MI = LiveryInstance(Base, P, C)) { Comp->Modify(); Comp->SetMaterial(i, MI); ++Changed; }
			}
	}
	return Changed;
}

TSharedRef<SWidget> SMCGLivery::MakeWallPaintRow()
{
	TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	for (const FPreset& P : Presets)
	{
		const FLinearColor C = FLinearColor::FromSRGBColor(P.C);
		Row->AddSlot()
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
			.ToolTipText(FText::Format(LOCTEXT("PaintTip", "{0} - repaints the walls of the buildings selected in the level"), FText::FromString(P.Name)))
			.OnClicked_Lambda([C]() { PaintSelectedWalls(C); return FReply::Handled(); })
			[SNew(SBox).WidthOverride(24).HeightOverride(24)[SNew(SBorder).BorderImage(MCGStyle::Round(6)).BorderBackgroundColor(C)]]
		];
	}
	return Row;
}

#undef LOCTEXT_NAMESPACE
