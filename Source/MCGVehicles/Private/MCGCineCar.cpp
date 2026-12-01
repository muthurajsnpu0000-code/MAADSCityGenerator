#include "MCGCineCar.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Modules/ModuleManager.h"
#include "Engine/Font.h"
#include "Engine/Canvas.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "CanvasItem.h"
#include "ImageUtils.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "UObject/ConstructorHelpers.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, MCGVehicles)

AMCGCineCar::AMCGCineCar()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root")); RootComponent = Root;
	BodyPivot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyPivot")); BodyPivot->SetupAttachment(Root);
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body")); Body->SetupAttachment(BodyPivot);
	auto Wheel = [this](const TCHAR* N) { UStaticMeshComponent* W = CreateDefaultSubobject<UStaticMeshComponent>(N); W->SetupAttachment(Root); W->SetCollisionEnabled(ECollisionEnabled::NoCollision); return W; };
	WheelFL = Wheel(TEXT("WheelFL")); WheelFR = Wheel(TEXT("WheelFR")); WheelRL = Wheel(TEXT("WheelRL")); WheelRR = Wheel(TEXT("WheelRR"));
	auto Plate = [this](const TCHAR* N)
	{
		UTextRenderComponent* T = CreateDefaultSubobject<UTextRenderComponent>(N); T->SetupAttachment(Body);
		T->SetHorizontalAlignment(EHTA_Center); T->SetVerticalAlignment(EVRTA_TextCenter); T->SetWorldSize(6.2f);
		T->SetTextRenderColor(FColor(10, 10, 12));
		// Crisp at any distance: the engine's distance-field Roboto (bold look via slightly wider X scale).
		static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Engine/EngineFonts/RobotoDistanceField.RobotoDistanceField"));
		if (Font.Succeeded()) T->SetFont(Font.Object);
		T->SetXScale(1.15f); T->SetYScale(1.0f);
		T->SetCastShadow(false);
		return T;
	};
	PlateFront = Plate(TEXT("PlateFront")); PlateRear = Plate(TEXT("PlateRear"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto Board = [this](const TCHAR* N)
	{
		UStaticMeshComponent* B = CreateDefaultSubobject<UStaticMeshComponent>(N); B->SetupAttachment(Body);
		if (Cube.Succeeded()) B->SetStaticMesh(Cube.Object);
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision); B->SetCastShadow(false);
		return B;
	};
	PlateBoardFront = Board(TEXT("PlateBoardFront")); PlateBoardRear = Board(TEXT("PlateBoardRear"));
	auto Door = [this](const TCHAR* N) { UStaticMeshComponent* D = CreateDefaultSubobject<UStaticMeshComponent>(N); D->SetupAttachment(Body); D->SetCollisionEnabled(ECollisionEnabled::NoCollision); return D; };
	DoorFL = Door(TEXT("DoorFL")); DoorFR = Door(TEXT("DoorFR")); DoorRL = Door(TEXT("DoorRL")); DoorRR = Door(TEXT("DoorRR"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

USplineComponent* AMCGCineCar::GetSpline() const
{
	return SplineActor ? SplineActor->FindComponentByClass<USplineComponent>() : nullptr;
}

float AMCGCineCar::TraceGround(const FVector& P, float RefZ) const
{
	UWorld* W = GetWorld(); if (!W) return RefZ;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MCGCarGround), true, this);
	FHitResult Hit;
	if (W->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, RefZ + 150.f), FVector(P.X, P.Y, RefZ - 300.f), ECC_Visibility, Q)) return Hit.ImpactPoint.Z;
	return RefZ;
}

void AMCGCineCar::ApplyLook()
{
	// Never make MIDs on the class default / archetype: instances copied from it would point at the default object's
	// private MID and the level could not be saved ("Illegal reference to private object").
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)) return;
	if (PaintMID && (PaintMID->GetOuter() != this || Cast<UMaterialInstanceDynamic>(PaintMID->Parent))) PaintMID = nullptr;
	if (PlateMID && (PlateMID->GetOuter() != this || Cast<UMaterialInstanceDynamic>(PlateMID->Parent))) PlateMID = nullptr;
	// Plate = background image (border, IND strip) + the number as crisp bold text on top, right of the IND strip.
	PlateFront->SetText(PlateNumber); PlateRear->SetText(PlateNumber);
	PlateFront->SetVisibility(bShowPlates); PlateRear->SetVisibility(bShowPlates);
	// Plate spots: given by the importer, else found in the plate pocket of this car's own bumpers (not stored, recomputed).
	FVector PF = PlateFrontPos, PR = PlateRearPos;
	if (Body->GetStaticMesh())
	{
		if (PF.Equals(FVector(235, 0, 45))) PF = FindPlateSpot(Body, true);
		if (PR.Equals(FVector(-232, 0, 60))) PR = FindPlateSpot(Body, false);
	}
	// Board: the engine Plane (100 x 100, faces +Z) turned to face out, 52 x 11.5 cm with the plate image on it.
	UStaticMesh* PlaneM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneM) { PlateBoardFront->SetStaticMesh(PlaneM); PlateBoardRear->SetStaticMesh(PlaneM); }
	const FVector BoardScale(0.52f, 0.115f, 1.f);   // after the 90-degree turn, local X is the plate width
	PlateBoardFront->SetRelativeLocationAndRotation(PF + FVector(0.3f, 0, 0), PlateRotation(true)); PlateBoardFront->SetRelativeScale3D(BoardScale);
	PlateBoardRear->SetRelativeLocationAndRotation(PR - FVector(0.3f, 0, 0), PlateRotation(false)); PlateBoardRear->SetRelativeScale3D(BoardScale);
	PlateBoardFront->SetVisibility(bShowPlates); PlateBoardRear->SetVisibility(bShowPlates);
	// Number text: just in front of the board, shifted right of the IND strip (viewer's right).
	PlateFront->SetWorldSize(6.6f); PlateRear->SetWorldSize(6.6f); PlateFront->SetXScale(1.1f); PlateRear->SetXScale(1.1f);
	PlateFront->SetRelativeLocationAndRotation(PF + FVector(0.6f, 1.6f, 0), FRotator(0, 0, 0));
	PlateRear->SetRelativeLocationAndRotation(PR + FVector(-0.6f, -1.6f, 0), FRotator(0, 180, 0));
	if (!PlateMID)
		if (UMaterialInterface* UVT = LoadObject<UMaterialInterface>(nullptr, TEXT("/MAADSCityGenerator/Materials/M_MCG_UVTex.M_MCG_UVTex")))
			PlateMID = UMaterialInstanceDynamic::Create(UVT, this);
	if (PlateMID)
	{
		if (UTexture2D* BG = PlateBackground()) PlateMID->SetTextureParameterValue(TEXT("BaseColorTex"), BG);
		PlateMID->SetScalarParameterValue(TEXT("Roughness"), 0.4f);
		PlateBoardFront->SetMaterial(0, PlateMID); PlateBoardRear->SetMaterial(0, PlateMID);
	}
	if (!bApplyPaint || !Body->GetStaticMesh()) return;
	// Imported car materials rarely expose a colour parameter, so paint uses the MCG flat master (Tint / Roughness / Metallic).
	if (!PaintMID)
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/MAADSCityGenerator/Materials/M_MCG_Flat.M_MCG_Flat")))
			PaintMID = UMaterialInstanceDynamic::Create(Base, this);
	if (!PaintMID) return;
	// Which slots are paint: the importer's list (largest painted areas), else the old name guess. Same rule for body and doors.
	auto Key = [](FString S) { S = S.ToLower(); FString O; for (TCHAR C : S) if (FChar::IsAlnum(C)) O.AppendChar(C); O.RemoveFromStart(TEXT("mi")); return O; };
	TArray<FString> Want; for (const FString& P : PaintMaterials) Want.Add(Key(P).Left(40));
	auto IsPaint = [&](const UMaterialInterface* M)
	{
		if (!M) return false;
		const FString K = Key(M->GetName());
		if (Want.Num()) { for (const FString& W : Want) if (!W.IsEmpty() && (K.Contains(W) || W.Contains(K))) return true; return false; }
		return K.Contains(TEXT("paint")) || K.Contains(TEXT("body"));
	};
	for (UStaticMeshComponent* C : { Body.Get(), DoorFL.Get(), DoorFR.Get(), DoorRL.Get(), DoorRR.Get() })
		if (C && C->GetStaticMesh())
			for (int32 i = 0; i < C->GetNumMaterials(); ++i)
				if (IsPaint(C->GetStaticMesh()->GetMaterial(i))) C->SetMaterial(i, PaintMID);
	PaintMID->SetVectorParameterValue(TEXT("Tint"), PaintColour);
	PaintMID->SetScalarParameterValue(TEXT("Roughness"), PaintRoughness);
	PaintMID->SetScalarParameterValue(TEXT("Metallic"), PaintMetallic);
}

void AMCGCineCar::UpdateRig(float Dt)
{
	UpdateDoors();
	USplineComponent* S = GetSpline();
	FTransform Base = GetActorTransform();
	float Curv = 0.f;
	if (S)
	{
		const float Len = S->GetSplineLength();
		float D = Distance;
		if (bLoop && Len > 0) D = FMath::Fmod(FMath::Fmod(D, Len) + Len, Len); else D = FMath::Clamp(D, 0.f, Len);
		const FVector P = S->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		FVector Dir = S->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::World); if (bReverse) Dir = -Dir;
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
		Base = FTransform(FRotator(0, Dir.Rotation().Yaw, 0), P + Right * LateralOffset);
		// Curvature from the heading change over the wheelbase (drives steering and body roll).
		const float WB = FMath::Max(50.f, HubFL.X - HubRL.X);
		const FVector Ahead = S->GetDirectionAtDistanceAlongSpline(FMath::Min(D + WB, Len), ESplineCoordinateSpace::World);
		Curv = FMath::FindDeltaAngleDegrees(Dir.Rotation().Yaw, (bReverse ? -Ahead : Ahead).Rotation().Yaw);
		SetActorTransform(Base);
	}

	// Ground under each wheel (world), clamped to the suspension travel around the average.
	const float K = FMath::Max(0.1f, ModelScale);
	Body->SetRelativeScale3D(FVector(K));
	const FVector Hubs[4] = { HubFL * K, HubFR * K, HubRL * K, HubRR * K };
	float Gz[4];
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector W = Base.TransformPosition(FVector(Hubs[i].X, Hubs[i].Y, 0));
		Gz[i] = bFollowGround ? TraceGround(W, Base.GetLocation().Z) : Base.GetLocation().Z;
	}
	const float Avg = (Gz[0] + Gz[1] + Gz[2] + Gz[3]) * 0.25f;
	for (float& G : Gz) G = FMath::Clamp(G, Avg - SuspensionTravel * 4.f, Avg + SuspensionTravel * 4.f);
	const float WB = FMath::Max(50.f, (HubFL.X - HubRL.X) * K), Track = FMath::Max(50.f, (HubFL.Y - HubFR.Y) * K);
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(((Gz[2] + Gz[3]) - (Gz[0] + Gz[1])) * 0.5f, WB));
	// Two-wheeler (bike): left and right hubs coincide. Only one wheel per axle shows, and the bike leans INTO corners.
	const bool bTwoWheeler = FMath::Abs(HubFL.Y - HubFR.Y) < 1.f && FMath::Abs(HubRL.Y - HubRR.Y) < 1.f;
	WheelFR->SetVisibility(!bTwoWheeler); WheelRR->SetVisibility(!bTwoWheeler);
	const float Roll = bTwoWheeler ? FMath::Clamp(-Curv * 2.5f, -35.f, 35.f)
		: FMath::RadiansToDegrees(FMath::Atan2(((Gz[0] + Gz[2]) - (Gz[1] + Gz[3])) * 0.5f, Track)) + Curv * BodyRollAmount * 0.1f;
	const float LocalAvg = Avg - Base.GetLocation().Z;
	BodyPivot->SetRelativeLocationAndRotation(FVector(0, 0, LocalAvg), FRotator(Pitch, 0, Roll) + BodyOffset);

	// Wheels: spin from distance, steer from curvature, sit on their own ground point.
	// Stateless spin: the angle comes straight from how far the car is along its path, so it survives Blueprint re-runs,
	// Sequencer scrubbing (forwards and backwards), Simulate and PIE. With no spline, the actor's own position along its
	// forward axis counts as distance (dragging or keyframing the car's transform turns the wheels too).
	float Odometer = Distance;
	if (!S) Odometer += FVector::DotProduct(GetActorLocation(), GetActorForwardVector());
	SpinAngle = FMath::Fmod(-FMath::RadiansToDegrees(Odometer / FMath::Max(1.f, WheelRadius * K)) * (bReverse ? -1.f : 1.f), 360.f);
	const float Steer = FMath::Clamp(SteerOverride != 0.f ? SteerOverride : Curv * 1.4f, -MaxSteer, MaxSteer);
	UStaticMeshComponent* Ws[4] = { WheelFL, WheelFR, WheelRL, WheelRR };
	for (int32 i = 0; i < 4; ++i)
	{
		const float Z = (Gz[i] - Base.GetLocation().Z) + Hubs[i].Z;
		Ws[i]->SetRelativeLocationAndRotation(FVector(Hubs[i].X, Hubs[i].Y, Z), FRotator(SpinAngle, i < 2 ? Steer : 0.f, 0));
		Ws[i]->SetRelativeScale3D(FVector(K));
	}
}

FVector AMCGCineCar::FindPlateSpot(UStaticMeshComponent* BodyC, bool bFront)
{
	if (!BodyC || !BodyC->GetStaticMesh()) return FVector::ZeroVector;
	const FBox B = BodyC->GetStaticMesh()->GetBoundingBox();
	const FTransform W = BodyC->GetComponentTransform();
	const float H = B.Max.Z, Sx = bFront ? B.Max.X + 40 : B.Min.X - 40, Ex = 0.f;
	// Depth of the surface (how far in from the car's end) every 1.5 cm from 18% to 55% of the height.
	TArray<float> Z, D;
	for (float z = H * 0.18f; z <= H * 0.55f; z += 1.5f)
	{
		FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(MCGPlateScan), true);
		if (BodyC->LineTraceComponent(Hit, W.TransformPosition(FVector(Sx, 0, z)), W.TransformPosition(FVector(Ex, 0, z)), Q))
		{
			const FVector L = W.InverseTransformPosition(Hit.ImpactPoint);
			Z.Add(z); D.Add(bFront ? B.Max.X - L.X : L.X - B.Min.X);
		}
	}
	if (Z.Num() < 9) return FVector(bFront ? B.Max.X : B.Min.X, 0, H * 0.36f);
	// Best 12 cm band (9 samples): deepest on average and flat (small spread) - that is the plate pocket.
	int32 Best = 0; float BestScore = -1e9f;
	for (int32 i = 0; i + 8 < Z.Num(); ++i)
	{
		float Mean = 0, Mn = 1e9f, Mx = -1e9f;
		for (int32 j = i; j <= i + 8; ++j) { Mean += D[j]; Mn = FMath::Min(Mn, D[j]); Mx = FMath::Max(Mx, D[j]); }
		Mean /= 9.f;
		// Rear: the plate pocket = recessed and flat. Front: the smooth bumper face = flat, NOT recessed (recesses there are grilles).
		const float Spread = Mx - Mn;
		const float Score = bFront ? -Spread * 3.f - FMath::Abs(Mean - D[0]) * 0.2f - FMath::Abs((Z[i] + Z[i + 8]) * 0.5f - H * 0.30f) * 0.15f
		                           : Mean - Spread * 1.5f;
		if (Score > BestScore) { BestScore = Score; Best = i; }
	}
	float Outer = 1e9f; for (int32 j = Best; j <= Best + 8; ++j) Outer = FMath::Min(Outer, D[j]);   // outermost point in the band
	const float Zc = (Z[Best] + Z[Best + 8]) * 0.5f - (bFront ? 0.f : 3.f);   // rear plates sit low in their pocket
	const float X = bFront ? B.Max.X - Outer + 0.4f : B.Min.X + Outer - 0.4f;
	return FVector(X, 0, Zc);
}

UTexture2D* AMCGCineCar::PlateBackground()
{
	// White plate with black border and blue IND strip, shipped as Resources/Plates/plate_blank.png; loaded once.
	static TWeakObjectPtr<UTexture2D> Cached;
	if (Cached.IsValid()) return Cached.Get();
	FString File;
	if (TSharedPtr<IPlugin> P = IPluginManager::Get().FindPlugin(TEXT("MAADSCityGenerator"))) File = FPaths::Combine(P->GetBaseDir(), TEXT("Resources/Plates/plate_blank.png"));
	UTexture2D* T = File.IsEmpty() ? nullptr : FImageUtils::ImportFileAsTexture2D(File);
	if (T) { T->AddToRoot(); Cached = T; }
	return T;
}

UTextureRenderTarget2D* AMCGCineCar::MakePlateTexture(UObject* Outer, const FString& Number)
{
	UWorld* World = Outer ? Outer->GetWorld() : nullptr;
	UTextureRenderTarget2D* RT = UKismetRenderingLibrary::CreateRenderTarget2D(Outer, 1024, 256, RTF_RGBA8, FLinearColor::White);
	if (!RT || !World) return RT;
	UCanvas* Canvas = nullptr; FVector2D Size; FDrawToRenderTargetContext Ctx;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(World, RT, Canvas, Size, Ctx);
	if (Canvas)
	{
		UTexture2D* WhiteTex = UTexture2D::CreateTransient(1, 1);
		auto Box = [&](float X, float Y, float W, float H, FLinearColor C)
		{
			FCanvasTileItem T(FVector2D(X, Y), FVector2D(W, H), C); T.BlendMode = SE_BLEND_Opaque; Canvas->DrawItem(T);
		};
		Box(0, 0, 1024, 256, FLinearColor(0.02f, 0.02f, 0.02f));                 // black rim
		Box(10, 10, 1004, 236, FLinearColor(0.93f, 0.93f, 0.91f));               // white plate
		Box(22, 22, 980, 212, FLinearColor(0.02f, 0.02f, 0.02f));                // inner border line
		Box(27, 27, 970, 202, FLinearColor(0.93f, 0.93f, 0.91f));
		Box(27, 27, 70, 202, FLinearColor(0.05f, 0.18f, 0.55f));                 // blue IND strip
		UFont* Font = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
		if (!Font) Font = GEngine ? GEngine->GetLargeFont() : nullptr;
		if (Font)
		{
			FCanvasTextItem Ind(FVector2D(42, 170), FText::FromString(TEXT("IND")), Font, FLinearColor::White);
			Ind.Scale = FVector2D(0.9f, 0.9f); Canvas->DrawItem(Ind);
			// Number, centred, bold look by drawing twice with a 2 px offset.
			FCanvasTextItem N(FVector2D(560, 128), FText::FromString(Number), Font, FLinearColor(0.02f, 0.02f, 0.02f));
			N.Scale = FVector2D(3.6f, 4.2f); N.bCentreX = true; N.bCentreY = true;
			Canvas->DrawItem(N); N.Position.X += 2.f; Canvas->DrawItem(N);
		}
		(void)WhiteTex;
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(World, Ctx);
	return RT;
}

void AMCGCineCar::UpdateDoors()
{
	// Doors are children of Body (already scaled by ModelScale), so hinges are in unscaled car space.
	const FVector H[4] = { HingeFL, HingeFR, HingeRL, HingeRR };
	const float Open[4] = { DoorOpenFL, DoorOpenFR, DoorOpenRL, DoorOpenRR };
	UStaticMeshComponent* DC[4] = { DoorFL, DoorFR, DoorRL, DoorRR };
	for (int32 i = 0; i < 4; ++i)
	{
		const bool bLeft = (i % 2) == 0;
		// Door runs rearward (-X) from its hinge; left side is -Y in Unreal, so left doors open with +yaw, right with -yaw.
		DC[i]->SetRelativeLocationAndRotation(H[i], FRotator(0, bLeft ? Open[i] : -Open[i], 0));
	}
}

void AMCGCineCar::OnConstruction(const FTransform& T)
{
	Super::OnConstruction(T);
	if (BodyMesh) Body->SetStaticMesh(BodyMesh);
	UStaticMesh* WM[4] = { WheelMeshFL, WheelMeshFR, WheelMeshRL, WheelMeshRR };
	UStaticMeshComponent* WC[4] = { WheelFL, WheelFR, WheelRL, WheelRR };
	for (int32 i = 0; i < 4; ++i) if (UStaticMesh* M = WM[i] ? WM[i] : WheelMeshFL.Get()) WC[i]->SetStaticMesh(M);
	UStaticMesh* DM[4] = { DoorMeshFL, DoorMeshFR, DoorMeshRL, DoorMeshRR };
	UStaticMeshComponent* DC[4] = { DoorFL, DoorFR, DoorRL, DoorRR };
	for (int32 i = 0; i < 4; ++i) { DC[i]->SetStaticMesh(DM[i]); DC[i]->SetVisibility(DM[i] != nullptr); }
	LastDistance = Distance;
	ApplyLook();
	UpdateRig(0.f);
}

void AMCGCineCar::Tick(float Dt)
{
	Super::Tick(Dt);
	if (bAutoDrive) Distance += SpeedKmh * 27.7778f * Dt * (bReverse ? -1.f : 1.f);   // km/h -> cm/s
	UpdateRig(Dt);
}

#if WITH_EDITOR
void AMCGCineCar::PostEditChangeProperty(FPropertyChangedEvent& E)
{
	Super::PostEditChangeProperty(E);
	ApplyLook(); UpdateRig(0.f);
}
#endif
