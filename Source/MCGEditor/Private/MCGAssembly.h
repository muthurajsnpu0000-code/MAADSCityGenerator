#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInterface;
class AActor;

/** One floor of a modular building. Front bays are editable piece by piece; sides and back are generated. */
struct FMCGAsmFloor
{
	FString Use = TEXT("Residence");     // Shop, Residence, Office
	TArray<FString> Bays;                 // front wall pieces, one per 4 m bay (MC_Wall_*)
	FString Balcony = TEXT("MC_Balcony_MSRailing");   // in front of balcony-door bays ("" = none)
	FString Awning = TEXT("MC_Awning_MetalSheet");    // shops: over door bays
	FString Sign = TEXT("MC_Sign_Board_darshini");    // shops: one sign per door bay
};

/** A whole building: plot in 4 m bays, floors bottom-up, roof extras, paint. Saved as JSON presets. */
struct FMCGAsmBuilding
{
	FString Name = TEXT("G+2 Mixed Use");
	int32 WidthBays = 2, DepthBays = 3;
	TArray<FMCGAsmFloor> Floors;
	bool bServiceRoom = true;
	FString Tank = TEXT("WT_WaterTank_1000L_Black");
	FLinearColor Paint = FLinearColor::White;
	bool bPaint = false;

	static FMCGAsmBuilding Preset(const FString& Variant);   // Standard, Premium, Bengaluru Classic
	FString ToJson() const;
	static bool FromJson(const FString& Json, FMCGAsmBuilding& Out);
	static FString PresetDir();                              // <Project>/Saved/MCG/Presets
	void AddFloor();
	void MirrorFronts();
	int32 PieceCount() const;
};

/** Turns an FMCGAsmBuilding into placed meshes (pieces aligned by their real bounds, so pivots do not matter). */
struct FMCGAssembler
{
	struct FPart { UStaticMesh* Mesh = nullptr; FTransform Xf; TArray<UMaterialInterface*> Mats; FString Piece; int32 Floor = -1; int32 Bay = -1; };

	static UStaticMesh* PieceMesh(const FString& Piece);
	static void Build(const FMCGAsmBuilding& B, TArray<FPart>& Out);
	/** One actor with an instanced component per mesh, at the editor camera focus (or Origin). Copies places N buildings side by side. */
	static AActor* SpawnInLevel(const FMCGAsmBuilding& B, int32 Copies = 1);
	static const float FloorH;   // 320 cm (the kit's wall height)
	static const float Bay;      // 400 cm
};
