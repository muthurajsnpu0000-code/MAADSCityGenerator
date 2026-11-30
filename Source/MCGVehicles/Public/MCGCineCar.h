#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MCGCineCar.generated.h"

class USplineComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;

/**
 * MAADS Cinematic Car: a body mesh and four wheel meshes, driven along a spline.
 * Keyframe "Distance" in Sequencer (or turn on Auto Drive). Each wheel traces the ground, so the body pitches,
 * rolls and rides bumps; wheels spin from distance travelled and the front pair steers from the spline's curve.
 * Paint colour and number-plate text are editable and keyable.
 */
UCLASS(Blueprintable, ClassGroup = (MCG), meta = (DisplayName = "MCG Cinematic Car"))
class MCGVEHICLES_API AMCGCineCar : public AActor
{
	GENERATED_BODY()

public:
	AMCGCineCar();

	// ---------------- Parts
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<USceneComponent> BodyPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> WheelFL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> WheelFR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> WheelRL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> WheelRR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UTextRenderComponent> PlateFront;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UTextRenderComponent> PlateRear;
	/** White 500 x 120 mm plates (Indian standard) behind the text, with a thin black border. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> PlateBoardFront;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> PlateBoardRear;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> BodyMesh;
	/** One wheel mesh per corner (pivot at the hub). Empty corners reuse WheelMeshFL. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> WheelMeshFL;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> WheelMeshFR;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> WheelMeshRL;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> WheelMeshRR;

	// ---------------- Doors (optional: only cars whose doors are separate parts)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> DoorFL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> DoorFR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> DoorRL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MCG Car") TObjectPtr<UStaticMeshComponent> DoorRR;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> DoorMeshFL;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> DoorMeshFR;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> DoorMeshRL;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TObjectPtr<UStaticMesh> DoorMeshRR;
	/** Hinge points (front edge of each door) in car space. */
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HingeFL = FVector(80, 85, 70);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HingeFR = FVector(80, -85, 70);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HingeRL = FVector(-20, 85, 70);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HingeRR = FVector(-20, -85, 70);
	/** Door opening in degrees (0 = shut). Keyframe in Sequencer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Doors", meta = (ClampMin = 0, ClampMax = 75)) float DoorOpenFL = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Doors", meta = (ClampMin = 0, ClampMax = 75)) float DoorOpenFR = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Doors", meta = (ClampMin = 0, ClampMax = 75)) float DoorOpenRL = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Doors", meta = (ClampMin = 0, ClampMax = 75)) float DoorOpenRR = 0.f;

	/** Hub positions relative to the car origin (ground, centred between axles, +X forward). Filled by the importer. */
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HubFL = FVector(130, 75, 33);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HubFR = FVector(130, -75, 33);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HubRL = FVector(-130, 75, 33);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector HubRR = FVector(-130, -75, 33);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") float WheelRadius = 33.f;
	/** Uniform size correction (1 = as imported). The importer sets it from the car's real length; hubs, wheels and plates follow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup", meta = (ClampMin = 0.5, ClampMax = 2)) float ModelScale = 1.f;
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector PlateFrontPos = FVector(235, 0, 45);
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") FVector PlateRearPos = FVector(-232, 0, 60);
	/** Body material slot that takes the paint colour (-1 = first slot whose name contains Paint/Body). */
	UPROPERTY(EditAnywhere, Category = "MCG Car|Setup") int32 PaintSlot = -1;
	/** Materials that take the paint colour (set by the importer from the largest painted body areas). Matched by name, body and doors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Setup") TArray<FString> PaintMaterials;

	// ---------------- Drive
	/** Actor with a Spline component (e.g. a BP spline road). Empty = the car stays where it is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Drive") TObjectPtr<AActor> SplineActor;
	/** Distance along the spline in cm. Keyframe this in Sequencer to drive the car. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Drive") float Distance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Drive") float LateralOffset = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Drive") bool bAutoDrive = false;
	/** km/h when Auto Drive is on (also plays in the editor viewport). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Drive", meta = (ClampMin = 0)) float SpeedKmh = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Drive") bool bLoop = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Drive") bool bReverse = false;

	// ---------------- Suspension
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Suspension") bool bFollowGround = true;
	/** How far each wheel may travel up/down (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Suspension") float SuspensionTravel = 8.f;
	/** Extra body lean in corners (degrees per 1/100 cm curvature), 0 = off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Suspension") float BodyRollAmount = 2.f;
	/** Manual offsets for animation polish. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Suspension") FRotator BodyOffset = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Suspension") float SteerOverride = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Suspension") float MaxSteer = 35.f;

	// ---------------- Look
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Look") FLinearColor PaintColour = FLinearColor(0.75f, 0.75f, 0.78f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Look") bool bApplyPaint = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Look", meta = (ClampMin = 0, ClampMax = 1)) float PaintRoughness = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "MCG Car|Look", meta = (ClampMin = 0, ClampMax = 1)) float PaintMetallic = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Look") FText PlateNumber = FText::FromString(TEXT("KA 01 AB 1234"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MCG Car|Look") bool bShowPlates = true;

	UFUNCTION(BlueprintCallable, Category = "MCG Car") void UpdateRig(float DeltaSeconds = 0.f);
	UFUNCTION(BlueprintCallable, Category = "MCG Car") void ApplyLook();
	UFUNCTION(BlueprintCallable, Category = "MCG Car") void UpdateDoors();
	/** Finds the plate pocket on a car body: scans the bumper at many heights, picks the most recessed 12 cm band,
	 *  returns its centre (body space) just in front of the outermost surface in that band. */
	static FVector FindPlateSpot(class UStaticMeshComponent* BodyComp, bool bFront);
	/** Rotation that turns the engine Plane (faces +Z) into an upright plate facing out of the front / rear. */
	static FRotator PlateRotation(bool bFront)
	{
		// Stand the plane up facing out, then turn it 90 degrees about its own normal so the image reads left-to-right.
		const FQuat Up = FQuat(FRotator(bFront ? -90.f : 90.f, 0, 0));
		return (Up * FQuat(FRotator(0, bFront ? -90.f : 90.f, 0))).Rotator();
	}
	static class UTexture2D* PlateBackground();
	/** A 1024 x 256 Indian plate image (white, black border, blue IND strip, bold number) for this text. */
	static class UTextureRenderTarget2D* MakePlateTexture(UObject* Outer, const FString& Number);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& E) override;
#endif

private:
	USplineComponent* GetSpline() const;
	float TraceGround(const FVector& WorldXY, float RefZ) const;
	float SpinAngle = 0.f;
	float LastDistance = 0.f;
	FVector LastLocation = FVector::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PaintMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PlateMID;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> PlateTex;
	FString PlateTexText;
};
