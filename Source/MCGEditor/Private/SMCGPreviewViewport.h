#pragma once

#include "CoreMinimal.h"
#include "SEditorViewport.h"
#include "MCGAssetTypes.h"

class FAdvancedPreviewScene;
class FEditorViewportClient;
class UStaticMeshComponent;

/** Live 3D preview of one MCG asset: a single mesh, or a whole building assembled from its kit pieces. Orbit with the mouse. */
class SMCGPreviewViewport : public SEditorViewport
{
public:
	SLATE_BEGIN_ARGS(SMCGPreviewViewport) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SMCGPreviewViewport() override;

	void ShowRecord(const FMCGAssetRecord& Record);
	/** Show an arbitrary set of meshes (used by the Modular Assembly builder). Keeps the camera unless bReframe. */
	void ShowMeshes(const TArray<TPair<class UStaticMesh*, FTransform>>& Meshes, const TArray<TArray<UMaterialInterface*>>& Mats, bool bReframe);
	/** White 50 x 12 cm number plates with text on the first mesh (the car body), placed flush on its bumpers by tracing.
	 *  Front/Rear positions in body space are used when given (not zero). Scale = the car's ModelScale. */
	void AddPlates(const FText& Number, float Scale, FVector Front = FVector::ZeroVector, FVector Rear = FVector::ZeroVector);
	/** Camera on a circle around the subject at this yaw (turntable). */
	void Orbit(float YawDeg, float PitchDeg = -14.f);
	/** A garage around the car: polished dark floor with bay lines, concrete walls, a tool wall, ceiling light strips. */
	void SetGarage(bool bOn);
	/** true = dark studio backdrop (no HDRI background), false = outdoor HDRI. */
	void SetStudio(bool bDark);
	/** Front, Back, Left, Right, Top, Bottom, ISO */
	void SetView(const FString& Name);

protected:
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;

private:
	void Clear();
	void Frame();
	TSharedPtr<FAdvancedPreviewScene> Scene;
	TSharedPtr<FEditorViewportClient> Client;
	TArray<TObjectPtr<UStaticMeshComponent>> Comps;
	TArray<TObjectPtr<class UTextRenderComponent>> Texts;
	TArray<TObjectPtr<UStaticMeshComponent>> Garage;   // kept across ShowMeshes calls
	FBox Bounds = FBox(ForceInit);
};
