#include "SMCGPreviewViewport.h"
#include "AdvancedPreviewScene.h"
#include "EditorViewportClient.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/TextRenderComponent.h"
#include "MCGCineCar.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Font.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "MCGAssetDefinition.h"
#include "MCGAssetRegistrySubsystem.h"

namespace
{
	const UMCGAssetDefinition* LoadDefById(const FString& Id)
	{
		UMCGAssetRegistrySubsystem* R = GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr;
		FMCGAssetRecord Rec;
		return R && R->FindRecord(Id, Rec) ? Cast<UMCGAssetDefinition>(Rec.DefinitionPath.TryLoad()) : nullptr;
	}

	class FMCGPreviewClient : public FEditorViewportClient
	{
	public:
		FMCGPreviewClient(FPreviewScene* InScene, const TWeakPtr<SEditorViewport>& InViewport)
			: FEditorViewportClient(nullptr, InScene, InViewport)
		{
			SetRealtime(true);
			bSetListenerPosition = false;
			EngineShowFlags.SetGrid(false);
			ViewportType = LVT_Perspective;
			SetViewMode(VMI_Lit);
			// Orbit around the building with left drag, like an asset viewer.
			bUsingOrbitCamera = true;
		}
	};
}

void SMCGPreviewViewport::Construct(const FArguments&)
{
	FPreviewScene::ConstructionValues CVS;
	CVS.bShouldSimulatePhysics = false;
	Scene = MakeShared<FAdvancedPreviewScene>(CVS);
	Scene->SetFloorVisibility(true);
	SEditorViewport::Construct(SEditorViewport::FArguments());
}

void SMCGPreviewViewport::AddPlates(const FText& Number, float Scale, FVector Front, FVector Rear)
{
	if (!Scene.IsValid() || Comps.Num() == 0 || !Comps[0] || !Comps[0]->GetStaticMesh()) return;
	UStaticMeshComponent* BodyC = Comps[0];
	const FBox B = BodyC->GetStaticMesh()->GetBoundingBox();
	const FTransform W = BodyC->GetComponentTransform();
	auto Surface = [&](float Z, bool bFront) -> FVector
	{
		FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(MCGPreviewPlate), true);
		const FVector S = W.TransformPosition(FVector(bFront ? B.Max.X + 30 : B.Min.X - 30, 0, Z)), E = W.TransformPosition(FVector(bFront ? B.Min.X * 0.3f : B.Max.X * 0.3f, 0, Z));
		if (BodyC->LineTraceComponent(Hit, S, E, Q)) return W.InverseTransformPosition(Hit.ImpactPoint);
		return FVector(bFront ? B.Max.X : B.Min.X, 0, Z);
	};
	(void)Surface;
	if (Front.IsNearlyZero()) Front = AMCGCineCar::FindPlateSpot(BodyC, true);
	if (Rear.IsNearlyZero()) Rear = AMCGCineCar::FindPlateSpot(BodyC, false);
	UStaticMesh* PlaneM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* UVT = LoadObject<UMaterialInterface>(nullptr, TEXT("/MAADSCityGenerator/Materials/M_MCG_UVTex.M_MCG_UVTex"));
	UMaterialInstanceDynamic* PlateM = UVT ? UMaterialInstanceDynamic::Create(UVT, GetTransientPackage()) : nullptr;
	if (PlateM)
	{
		if (UTexture2D* BG = AMCGCineCar::PlateBackground()) PlateM->SetTextureParameterValue(TEXT("BaseColorTex"), BG);
		PlateM->SetScalarParameterValue(TEXT("Roughness"), 0.4f);
	}
	for (int32 i = 0; i < 2; ++i)
	{
		const bool bFront = i == 0; const FVector P = bFront ? Front : Rear;
		const FTransform BoardLocal(AMCGCineCar::PlateRotation(bFront), P + FVector(bFront ? 0.3f : -0.3f, 0, 0), FVector(0.52f, 0.115f, 1.f));
		UStaticMeshComponent* Board = NewObject<UStaticMeshComponent>(GetTransientPackage());
		Board->SetStaticMesh(PlaneM); if (PlateM) Board->SetMaterial(0, PlateM);
		Scene->AddComponent(Board, BoardLocal * W); Comps.Add(Board);
		// Number: bold dark text on the plate, shifted right of the blue IND strip.
		UTextRenderComponent* T = NewObject<UTextRenderComponent>(GetTransientPackage());
		T->SetText(Number);
		if (UFont* Fnt = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/RobotoDistanceField.RobotoDistanceField"))) T->SetFont(Fnt);
		T->SetHorizontalAlignment(EHTA_Center); T->SetVerticalAlignment(EVRTA_TextCenter); T->SetWorldSize(6.6f * Scale); T->SetXScale(1.1f);
		T->SetTextRenderColor(FColor(12, 12, 14));
		const FVector TP = P + FVector(bFront ? 0.6f : -0.6f, bFront ? 1.6f : -1.6f, 0);
		Scene->AddComponent(T, FTransform(FRotator(0, bFront ? 0 : 180, 0), W.TransformPosition(TP))); Texts.Add(T);
	}
	if (Client.IsValid()) Client->Invalidate();
}

void SMCGPreviewViewport::Orbit(float YawDeg, float PitchDeg)
{
	if (!Client.IsValid() || !Bounds.IsValid) return;
	const FRotator Rot(PitchDeg, YawDeg, 0);
	const FVector Centre = Bounds.GetCenter();
	Client->SetViewLocation(Centre - Rot.Vector() * Bounds.GetExtent().Size() * 2.4f);
	Client->SetViewRotation(Rot); Client->SetLookAtLocation(Centre); Client->Invalidate();
}

void SMCGPreviewViewport::SetGarage(bool bOn)
{
	if (!Scene.IsValid()) return;
	for (UStaticMeshComponent* C : Garage) if (C) Scene->RemoveComponent(C);
	Garage.Reset();
	Scene->SetFloorVisibility(!bOn);
	Scene->SetEnvironmentVisibility(!bOn);
	if (!bOn) { if (Client.IsValid()) Client->Invalidate(); return; }
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/MAADSCityGenerator/Materials/M_MCG_Flat.M_MCG_Flat"));
	UMaterialInterface* Emis = LoadObject<UMaterialInterface>(nullptr, TEXT("/MAADSCityGenerator/Materials/M_MCG_Emissive.M_MCG_Emissive"));
	if (!Cube || !Flat) return;
	auto Mat = [&](FLinearColor C, float Rough, float Metal, bool bGlow = false)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(bGlow && Emis ? Emis : Flat, GetTransientPackage());
		M->SetVectorParameterValue(TEXT("Tint"), C); M->SetScalarParameterValue(TEXT("Roughness"), Rough); M->SetScalarParameterValue(TEXT("Metallic"), Metal);
		if (bGlow) M->SetScalarParameterValue(TEXT("EmissiveStrength"), 8.f);
		return M;
	};
	auto Box = [&](FVector Centre, FVector SizeCm, UMaterialInstanceDynamic* M)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetTransientPackage());
		C->SetStaticMesh(Cube); C->SetMaterial(0, M); C->SetCastShadow(true);
		Scene->AddComponent(C, FTransform(FQuat::Identity, Centre, SizeCm / 100.f));
		Garage.Add(C);
	};
	// Room: 14 x 11 m, 4.2 m high, open towards the default camera side.
	UMaterialInstanceDynamic* Floor = Mat(FLinearColor(0.035f, 0.038f, 0.04f), 0.18f, 0.f);       // polished epoxy
	UMaterialInstanceDynamic* Wall = Mat(FLinearColor(0.16f, 0.165f, 0.17f), 0.85f, 0.f);         // raw concrete
	UMaterialInstanceDynamic* Line = Mat(FLinearColor(0.75f, 0.6f, 0.05f), 0.6f, 0.f);            // yellow bay lines
	UMaterialInstanceDynamic* Panel = Mat(FLinearColor(0.03f, 0.03f, 0.035f), 0.5f, 0.6f);        // tool wall pegboard
	UMaterialInstanceDynamic* Steel = Mat(FLinearColor(0.55f, 0.56f, 0.58f), 0.35f, 1.f);         // cabinets
	UMaterialInstanceDynamic* Light = Mat(FLinearColor(1.f, 0.97f, 0.92f), 0.5f, 0.f, true);       // LED strips
	Box(FVector(0, 0, -5), FVector(2200, 1900, 10), Floor);
	Box(FVector(-1100, 0, 260), FVector(20, 1900, 540), Wall);           // back wall
	Box(FVector(0, 950, 260), FVector(2200, 20, 540), Wall);             // side walls
	Box(FVector(0, -950, 260), FVector(2200, 20, 540), Wall);
	// no ceiling: the Top view looks straight down into the bay
	for (float Y : { -260.f, 260.f }) Box(FVector(0, Y, 0.6f), FVector(620, 9, 1), Line);   // parking bay lines
	Box(FVector(-310, 0, 0.6f), FVector(9, 529, 1), Line);
	Box(FVector(-1088, -150, 170), FVector(4, 620, 180), Panel);         // tool wall + cabinets
	for (int32 i = 0; i < 5; ++i) Box(FVector(-1060, -420 + i * 125, 50), FVector(55, 115, 100), Steel);
	for (float Y : { -300.f, 0.f, 300.f }) Box(FVector(0, Y, 470), FVector(900, 22, 4), Light);   // hanging LED strips
	if (Client.IsValid()) Client->Invalidate();
}

void SMCGPreviewViewport::SetStudio(bool bDark)
{
	// Dark studio look (design 03): hide the outdoor HDRI backdrop, keep its lighting.
	if (Scene.IsValid()) Scene->SetEnvironmentVisibility(!bDark);
	if (Client.IsValid()) Client->Invalidate();
}

SMCGPreviewViewport::~SMCGPreviewViewport()
{
	Clear();
	if (Client.IsValid()) Client->Viewport = nullptr;
}

TSharedRef<FEditorViewportClient> SMCGPreviewViewport::MakeEditorViewportClient()
{
	Client = MakeShared<FMCGPreviewClient>(Scene.Get(), SharedThis(this));
	return Client.ToSharedRef();
}

void SMCGPreviewViewport::Clear()
{
	for (UStaticMeshComponent* C : Comps) if (C && Scene.IsValid()) Scene->RemoveComponent(C);
	Comps.Reset();
	for (UTextRenderComponent* T : Texts) if (T && Scene.IsValid()) Scene->RemoveComponent(T);
	Texts.Reset();
	Bounds = FBox(ForceInit);
}

void SMCGPreviewViewport::ShowRecord(const FMCGAssetRecord& Record)
{
	Clear();
	const UMCGAssetDefinition* Def = Cast<UMCGAssetDefinition>(Record.DefinitionPath.TryLoad());
	if (!Def || !Scene.IsValid()) return;
	auto Add = [this](UStaticMesh* M, const FTransform& T, const TArray<TSoftObjectPtr<UMaterialInterface>>* Mats)
	{
		if (!M) return;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetTransientPackage());
		C->SetStaticMesh(M);
		if (Mats) for (int32 i = 0; i < Mats->Num(); ++i) if (UMaterialInterface* MI = (*Mats)[i].LoadSynchronous()) C->SetMaterial(i, MI);
		Scene->AddComponent(C, T);
		Comps.Add(C);
		Bounds += M->GetBoundingBox().TransformBy(T);
	};
	if (UStaticMesh* M = Def->Mesh.LoadSynchronous()) Add(M, FTransform::Identity, nullptr);
	for (const FMCGBuildingPiece& P : Def->Pieces)
		if (const UMCGAssetDefinition* PD = LoadDefById(P.PieceAssetId))
			Add(PD->Mesh.LoadSynchronous(), P.Transform, &P.MaterialOverrides);
	SetView(TEXT("ISO"));
}

void SMCGPreviewViewport::ShowMeshes(const TArray<TPair<UStaticMesh*, FTransform>>& Meshes, const TArray<TArray<UMaterialInterface*>>& Mats, bool bReframe)
{
	Clear();
	if (!Scene.IsValid()) return;
	for (int32 i = 0; i < Meshes.Num(); ++i)
	{
		UStaticMesh* M = Meshes[i].Key; if (!M) continue;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetTransientPackage());
		C->SetStaticMesh(M);
		if (Mats.IsValidIndex(i)) for (int32 s = 0; s < Mats[i].Num(); ++s) if (Mats[i][s]) C->SetMaterial(s, Mats[i][s]);
		Scene->AddComponent(C, Meshes[i].Value);
		Comps.Add(C);
		Bounds += M->GetBoundingBox().TransformBy(Meshes[i].Value);
	}
	if (bReframe) SetView(TEXT("ISO"));
	else if (Client.IsValid()) Client->Invalidate();
}

void SMCGPreviewViewport::SetView(const FString& Name)
{
	if (!Client.IsValid() || !Bounds.IsValid) return;
	static const TMap<FString, FRotator> Views = {
		{ TEXT("Front"), FRotator(-5, 90, 0) }, { TEXT("Back"), FRotator(-5, -90, 0) }, { TEXT("Left"), FRotator(-5, 0, 0) },
		{ TEXT("Right"), FRotator(-5, 180, 0) }, { TEXT("Top"), FRotator(-89, 90, 0) }, { TEXT("Bottom"), FRotator(60, 90, 0) },
		{ TEXT("ISO"), FRotator(-22, 125, 0) } };
	const FRotator* R = Views.Find(Name);
	const FRotator Rot = R ? *R : FRotator(-22, 125, 0);
	const FVector Centre = Bounds.GetCenter();
	const float Dist = Bounds.GetExtent().Size() * 2.6f;
	Client->SetViewLocation(Centre - Rot.Vector() * Dist);
	Client->SetViewRotation(Rot);
	Client->SetLookAtLocation(Centre);
	Client->Invalidate();
}
