#include "MCGAssembly.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Editor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Paths.h"
#include "ScopedTransaction.h"
#include "LevelEditorViewport.h"

#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Selection.h"
#include "HAL/IConsoleManager.h"

/** MCG.Asm.ReplaceNear <radius_cm>: around the selected (hero) actor, hide blockout box buildings and put a sized
 *  Bengaluru-style modular building from the kit in each footprint. Originals are only hidden (tag MCG_HiddenBlockout). */
static void MCGReplaceNear(const TArray<FString>& Args)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	AActor* Hero = GEditor ? GEditor->GetSelectedActors()->GetTop<AActor>() : nullptr;
	if (!World || !Hero) { UE_LOG(LogTemp, Error, TEXT("[MCGREP] select the hero actor first")); return; }
	const float Radius = Args.Num() ? FCString::Atof(*Args[0]) : 15000.f;
	FVector HO, HE; Hero->GetActorBounds(false, HO, HE);
	if (Args.Contains(TEXT("-reset")))   // undo a previous run: remove kit buildings, show the blockout again
	{
		TArray<AActor*> Kill;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetFolderPath() == FName(TEXT("MCG_Replaced"))) Kill.Add(*It);
			else if (It->Tags.Contains(TEXT("MCG_HiddenBlockout")))
			{ It->Modify(); It->SetIsTemporarilyHiddenInEditor(false); It->SetActorHiddenInGame(false); It->SetActorEnableCollision(true); It->Tags.Remove(TEXT("MCG_HiddenBlockout")); }
		}
		for (AActor* K : Kill) World->EditorDestroyActor(K, true);
	}
	const TArray<FString> Skip = { TEXT("road"), TEXT("metro"), TEXT("pier"), TEXT("tree"), TEXT("station"), TEXT("hero"), TEXT("flyover"), TEXT("ground"), TEXT("land"), TEXT("lane"), TEXT("path"), TEXT("palm"), TEXT("wall"), TEXT("track"), TEXT("deck") };
	const TArray<FLinearColor> Pastel = { FLinearColor(0.93f,0.85f,0.7f), FLinearColor(0.85f,0.9f,0.88f), FLinearColor(0.95f,0.8f,0.75f), FLinearColor(0.8f,0.86f,0.95f),
		FLinearColor(0.95f,0.93f,0.85f), FLinearColor(0.9f,0.78f,0.62f), FLinearColor(0.82f,0.88f,0.76f), FLinearColor(0.97f,0.97f,0.94f) };
	const TArray<FString> Variants = { TEXT("Bengaluru Classic"), TEXT("Standard"), TEXT("Bengaluru Classic"), TEXT("Premium") };
	const FScopedTransaction Tx(NSLOCTEXT("MCGAssembly", "Replace", "MCG replace blockout near hero"));
	FRandomStream R(1234); int32 N = 0, Seen = 0;
	TArray<AStaticMeshActor*> Todo;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		AStaticMeshActor* A = *It;
		if (A == Hero || A->IsHidden() || A->IsTemporarilyHiddenInEditor() || A->Tags.Contains(TEXT("MCG_HiddenBlockout"))) continue;
		if (FVector::Dist2D(A->GetActorLocation(), HO) > Radius) continue;
		const FString L = A->GetActorLabel().ToLower(); bool bSkip = false;
		for (const FString& S : Skip) if (L.Contains(S)) { bSkip = true; break; }
		UStaticMeshComponent* C = A->GetStaticMeshComponent(); UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
		if (bSkip || !M) continue;
		++Seen;
		const FVector Ext = M->GetBoundingBox().GetSize() * A->GetActorScale3D().GetAbs();
		if (Ext.Z < 450.f || Ext.Z > 7000.f || Ext.X < 500.f || Ext.Y < 500.f || Ext.X > 5000.f || Ext.Y > 5000.f) continue;
		Todo.Add(A);
	}
	for (AStaticMeshActor* A : Todo)
	{
		UStaticMesh* M = A->GetStaticMeshComponent()->GetStaticMesh();
		const FBox LB = M->GetBoundingBox(); const FVector S = A->GetActorScale3D().GetAbs();
		const FVector Ext = LB.GetSize() * S;
		FVector BO, BE; A->GetActorBounds(false, BO, BE);
		// Front faces the longer side's normal: width along local X.
		const bool bSwap = Ext.Y > Ext.X;
		const float W = bSwap ? Ext.Y : Ext.X, D = bSwap ? Ext.X : Ext.Y;
		FMCGAsmBuilding B = FMCGAsmBuilding::Preset(Variants[R.RandRange(0, Variants.Num() - 1)]);
		B.WidthBays = FMath::Clamp(FMath::RoundToInt(W / FMCGAssembler::Bay), 1, 10);
		B.DepthBays = FMath::Clamp(FMath::RoundToInt(D / FMCGAssembler::Bay), 1, 10);
		int32 Floors = FMath::Clamp(FMath::RoundToInt(Ext.Z / FMCGAssembler::FloorH), 1, 7);
		// Background skyline: some far plots become apartment towers (arg 2 = chance 0..1 beyond 8 m-from-hero radius 9000 cm).
		const float TallChance = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
		if (FVector::Dist2D(BO, HO) > 9000.f && R.FRand() < TallChance) Floors = R.RandRange(10, 16);
		while (B.Floors.Num() < Floors) B.AddFloor();
		while (B.Floors.Num() > Floors) B.Floors.Pop();
		const FString Opts[] = { TEXT("MC_Wall_Window_4m"), TEXT("MC_Wall_BalconyDoor_4m"), TEXT("MC_Wall_Window_4m") };
		for (int32 f = 0; f < B.Floors.Num(); ++f)
		{
			FMCGAsmFloor& F = B.Floors[f];
			F.Bays.SetNum(B.WidthBays);
			for (int32 b = 0; b < B.WidthBays; ++b) F.Bays[b] = (f == 0 && F.Use == TEXT("Shop")) ? TEXT("MC_Wall_Door_4m") : Opts[R.RandRange(0, 2)];
		}
		B.bPaint = true; B.Paint = Pastel[R.RandRange(0, Pastel.Num() - 1)];
		B.Name = FString::Printf(TEXT("BLR_%d"), N);
		TArray<FMCGAssembler::FPart> Parts; FMCGAssembler::Build(B, Parts);
		if (!Parts.Num()) continue;
		FBox PB(ForceInit); for (const FMCGAssembler::FPart& P : Parts) if (P.Mesh) PB += P.Mesh->GetBoundingBox().TransformBy(P.Xf);
		const FRotator Rot = A->GetActorRotation() + FRotator(0, bSwap ? 90.f : 0.f, 0);
		const FVector LocalC(PB.GetCenter().X, PB.GetCenter().Y, PB.Min.Z);
		const FVector Loc = FVector(BO.X, BO.Y, BO.Z - BE.Z) - Rot.RotateVector(LocalC);
		FActorSpawnParameters SP; SP.Name = MakeUniqueObjectName(World->GetCurrentLevel(), AActor::StaticClass(), FName(TEXT("MCG_BLR_Building")));
		AActor* NA = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Rot, Loc), SP);
		if (!NA) continue;
		NA->SetActorLabel(SP.Name.ToString()); NA->SetFolderPath(FName(TEXT("MCG_Replaced")));
		USceneComponent* Root = NewObject<USceneComponent>(NA, TEXT("Root")); NA->SetRootComponent(Root); NA->AddInstanceComponent(Root); Root->RegisterComponent();
		NA->SetActorTransform(FTransform(Rot, Loc));
		TMap<FString, UInstancedStaticMeshComponent*> ISMs;
		for (const FMCGAssembler::FPart& P : Parts)
		{
			if (!P.Mesh) continue;
			const FString Key = P.Piece + FString::Printf(TEXT("_%d"), GetTypeHash(P.Mats.Num() ? P.Mats[0] : nullptr));
			UInstancedStaticMeshComponent*& I = ISMs.FindOrAdd(Key);
			if (!I)
			{
				I = NewObject<UInstancedStaticMeshComponent>(NA, MakeUniqueObjectName(NA, UInstancedStaticMeshComponent::StaticClass(), FName(*P.Piece)));
				I->SetStaticMesh(P.Mesh); I->SetupAttachment(Root); NA->AddInstanceComponent(I); I->RegisterComponent();
				for (int32 m = 0; m < P.Mats.Num(); ++m) if (P.Mats[m]) I->SetMaterial(m, P.Mats[m]);
			}
			I->AddInstance(P.Xf, false);
		}
		NA->Tags.Add(TEXT("MCG_Assembly"));
		A->Modify(); A->SetIsTemporarilyHiddenInEditor(true); A->SetActorHiddenInGame(true); A->SetActorEnableCollision(false); A->Tags.AddUnique(TEXT("MCG_HiddenBlockout"));
		++N;
	}
	UE_LOG(LogTemp, Warning, TEXT("[MCGREP] candidates %d, replaced %d buildings within %.0f cm of %s"), Seen, N, Radius, *Hero->GetActorLabel());
}
static FAutoConsoleCommand GMCGReplaceNear(TEXT("MCG.Asm.ReplaceNear"), TEXT("MCG.Asm.ReplaceNear <radius_cm>  Replace blockout buildings around the selected hero with kit buildings."), FConsoleCommandWithArgsDelegate::CreateStatic(&MCGReplaceNear));

const float FMCGAssembler::FloorH = 320.f;
const float FMCGAssembler::Bay = 400.f;

// ------------------------------------------------------------------ building data
FMCGAsmBuilding FMCGAsmBuilding::Preset(const FString& Variant)
{
	FMCGAsmBuilding B; B.Name = Variant;
	FMCGAsmFloor G; G.Use = TEXT("Shop"); G.Bays = { TEXT("MC_Wall_Door_4m"), TEXT("MC_Wall_Door_4m") };
	FMCGAsmFloor R1; R1.Bays = { TEXT("MC_Wall_BalconyDoor_4m"), TEXT("MC_Wall_Window_4m") };
	FMCGAsmFloor R2; R2.Bays = { TEXT("MC_Wall_Window_4m"), TEXT("MC_Wall_BalconyDoor_4m") };
	if (Variant == TEXT("Premium"))
	{
		B.WidthBays = 3; G.Bays.Add(TEXT("MC_Wall_Door_4m")); G.Awning = TEXT("MC_Awning_Retractable"); G.Sign = TEXT("MC_Sign_Board_bakery");
		R1.Bays = { TEXT("MC_Wall_BalconyDoor_4m"), TEXT("MC_Wall_Window_4m"), TEXT("MC_Wall_BalconyDoor_4m") }; R1.Balcony = TEXT("MC_Balcony_GlassRailing");
		R2 = R1; B.Floors = { G, R1, R2, R1 };
	}
	else if (Variant == TEXT("Bengaluru Classic"))
	{
		G.Awning = TEXT("MC_Awning_FabricSolid"); R1.Balcony = TEXT("MC_Balcony_GrillCage"); R2.Balcony = TEXT("MC_Balcony_RCC");
		B.Floors = { G, R1, R2 }; B.Tank = TEXT("WT_WaterTank_1000L_Black");
	}
	else { B.Floors = { G, R1, R2 }; }
	return B;
}

void FMCGAsmBuilding::AddFloor()
{
	FMCGAsmFloor F = Floors.Num() ? Floors.Last() : FMCGAsmFloor();
	if (F.Use == TEXT("Shop")) { F.Use = TEXT("Residence"); for (FString& S : F.Bays) S = TEXT("MC_Wall_Window_4m"); }
	Floors.Add(F);
}

void FMCGAsmBuilding::MirrorFronts() { for (FMCGAsmFloor& F : Floors) Algo::Reverse(F.Bays); }

int32 FMCGAsmBuilding::PieceCount() const { TArray<FMCGAssembler::FPart> P; FMCGAssembler::Build(*this, P); return P.Num(); }

FString FMCGAsmBuilding::PresetDir() { return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MCG/Presets")); }

FString FMCGAsmBuilding::ToJson() const
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("name"), Name); O->SetNumberField(TEXT("width_bays"), WidthBays); O->SetNumberField(TEXT("depth_bays"), DepthBays);
	O->SetBoolField(TEXT("service_room"), bServiceRoom); O->SetStringField(TEXT("tank"), Tank);
	O->SetBoolField(TEXT("paint_on"), bPaint); O->SetStringField(TEXT("paint"), Paint.ToFColorSRGB().ToHex());
	TArray<TSharedPtr<FJsonValue>> Fl;
	for (const FMCGAsmFloor& F : Floors)
	{
		TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
		J->SetStringField(TEXT("use"), F.Use); J->SetStringField(TEXT("balcony"), F.Balcony); J->SetStringField(TEXT("awning"), F.Awning); J->SetStringField(TEXT("sign"), F.Sign);
		TArray<TSharedPtr<FJsonValue>> Bays; for (const FString& S : F.Bays) Bays.Add(MakeShared<FJsonValueString>(S));
		J->SetArrayField(TEXT("bays"), Bays); Fl.Add(MakeShared<FJsonValueObject>(J));
	}
	O->SetArrayField(TEXT("floors"), Fl);
	FString Out; TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out); FJsonSerializer::Serialize(O, W); return Out;
}

bool FMCGAsmBuilding::FromJson(const FString& Json, FMCGAsmBuilding& B)
{
	TSharedPtr<FJsonObject> O; if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), O) || !O) return false;
	B = FMCGAsmBuilding(); B.Floors.Reset();
	B.Name = O->GetStringField(TEXT("name")); B.WidthBays = O->GetIntegerField(TEXT("width_bays")); B.DepthBays = O->GetIntegerField(TEXT("depth_bays"));
	O->TryGetBoolField(TEXT("service_room"), B.bServiceRoom); O->TryGetStringField(TEXT("tank"), B.Tank); O->TryGetBoolField(TEXT("paint_on"), B.bPaint);
	FString Hex; if (O->TryGetStringField(TEXT("paint"), Hex)) B.Paint = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	for (const TSharedPtr<FJsonValue>& V : O->GetArrayField(TEXT("floors")))
	{
		const TSharedPtr<FJsonObject> J = V->AsObject(); FMCGAsmFloor F;
		F.Use = J->GetStringField(TEXT("use")); J->TryGetStringField(TEXT("balcony"), F.Balcony); J->TryGetStringField(TEXT("awning"), F.Awning); J->TryGetStringField(TEXT("sign"), F.Sign);
		for (const TSharedPtr<FJsonValue>& S : J->GetArrayField(TEXT("bays"))) F.Bays.Add(S->AsString());
		B.Floors.Add(F);
	}
	return B.Floors.Num() > 0;
}

// ------------------------------------------------------------------ assembler
UStaticMesh* FMCGAssembler::PieceMesh(const FString& Piece)
{
	static TMap<FString, TWeakObjectPtr<UStaticMesh>> Cache;
	if (TWeakObjectPtr<UStaticMesh>* C = Cache.Find(Piece)) if (C->IsValid()) return C->Get();
	const FString Path = FString::Printf(TEXT("/MCGPack_BlrModular/Meshes/SM_%s.SM_%s"), *Piece, *Piece);
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Cache.Add(Piece, M);
	return M;
}

namespace
{
	/** Place Mesh, rotated by Yaw, so its rotated bounds' min corner lands at Min, centred on the free axes when Size is given. */
	bool Place(const FString& Piece, float Yaw, const FVector& Min, TArray<FMCGAssembler::FPart>& Out, int32 Floor, int32 BayIdx,
		const FVector& Scale = FVector::OneVector, const FVector& Fit = FVector::ZeroVector)
	{
		UStaticMesh* M = FMCGAssembler::PieceMesh(Piece); if (!M) return false;
		const FTransform Rot(FRotator(0, Yaw, 0), FVector::ZeroVector, Scale);
		const FBox Bx = M->GetBoundingBox().TransformBy(Rot);
		FVector Offset = Min - Bx.Min;
		for (int32 a = 0; a < 3; ++a) if (Fit[a] > 0) Offset[a] += (Fit[a] - Bx.GetSize()[a]) * 0.5f;   // centre inside the slot
		FMCGAssembler::FPart P; P.Mesh = M; P.Xf = FTransform(FRotator(0, Yaw, 0), Offset, Scale); P.Piece = Piece; P.Floor = Floor; P.Bay = BayIdx;
		Out.Add(P);
		return true;
	}
}

void FMCGAssembler::Build(const FMCGAsmBuilding& B, TArray<FPart>& Out)
{
	Out.Reset();
	const float W = B.WidthBays * Bay, D = B.DepthBays * Bay;
	auto SideWall = [&](int32 f, int32 i) { return (i % 2 == 1) ? TEXT("MC_Wall_Window_4m") : TEXT("MC_Wall_Plain_4m"); };
	for (int32 f = 0; f < B.Floors.Num(); ++f)
	{
		const FMCGAsmFloor& F = B.Floors[f]; const float Z = f * FloorH;
		// Slab under every floor: 4 x 6.6 m tiles squeezed to the 4 m grid.
		UStaticMesh* Slab = PieceMesh(TEXT("MC_FloorSlab_4x6"));
		const float SlabY = Slab ? Slab->GetBoundingBox().GetSize().Y : 660.f;
		for (int32 x = 0; x < B.WidthBays; ++x) for (int32 y = 0; y < B.DepthBays; ++y)
			Place(TEXT("MC_FloorSlab_4x6"), 0, FVector(x * Bay, y * Bay, Z - 15), Out, f, -1, FVector(1, Bay / SlabY, 1), FVector(Bay, Bay, 0));
		// Front (y = 0, outside faces -Y).
		for (int32 i = 0; i < B.WidthBays; ++i)
		{
			const FString Piece = F.Bays.IsValidIndex(i) ? F.Bays[i] : FString(TEXT("MC_Wall_Plain_4m"));
			Place(Piece, 0, FVector(i * Bay, -10, Z), Out, f, i, FVector::OneVector, FVector(Bay, 0, 0));
			if (Piece.Contains(TEXT("BalconyDoor")) && !F.Balcony.IsEmpty())
				Place(F.Balcony, 0, FVector(i * Bay, -110, Z), Out, f, i, FVector::OneVector, FVector(Bay, 0, 0));
			if (F.Use == TEXT("Shop") && Piece.Contains(TEXT("Wall_Door")))
			{
				if (!F.Awning.IsEmpty()) Place(F.Awning, 0, FVector(i * Bay, -150, Z + 235), Out, f, i, FVector::OneVector, FVector(Bay, 0, 0));
				if (!F.Sign.IsEmpty()) Place(F.Sign, 0, FVector(i * Bay, -40, Z + 238 + 70), Out, f, i, FVector::OneVector, FVector(Bay, 0, 0));
			}
		}
		// Back and sides.
		for (int32 i = 0; i < B.WidthBays; ++i) Place(SideWall(f, i), 180, FVector(i * Bay, D - 25, Z), Out, f, -1, FVector::OneVector, FVector(Bay, 0, 0));
		for (int32 i = 0; i < B.DepthBays; ++i)
		{
			Place(SideWall(f, i + 1), 90, FVector(-10, i * Bay, Z), Out, f, -1, FVector::OneVector, FVector(0, Bay, 0));
			Place(SideWall(f, i), -90, FVector(W - 25, i * Bay, Z), Out, f, -1, FVector::OneVector, FVector(0, Bay, 0));
		}
	}
	// Roof: slab, parapets, service room, tank.
	const float RZ = B.Floors.Num() * FloorH;
	for (int32 x = 0; x < B.WidthBays; ++x) for (int32 y = 0; y < B.DepthBays; ++y)
	{
		UStaticMesh* Slab = PieceMesh(TEXT("MC_FloorSlab_4x6")); const float SlabY = Slab ? Slab->GetBoundingBox().GetSize().Y : 660.f;
		Place(TEXT("MC_FloorSlab_4x6"), 0, FVector(x * Bay, y * Bay, RZ - 15), Out, -2, -1, FVector(1, Bay / SlabY, 1), FVector(Bay, Bay, 0));
	}
	for (int32 i = 0; i < B.WidthBays; ++i)
	{
		Place(TEXT("MC_Parapet_4m"), 0, FVector(i * Bay, -10, RZ), Out, -2, -1, FVector::OneVector, FVector(Bay, 0, 0));
		Place(TEXT("MC_Parapet_4m"), 180, FVector(i * Bay, D - 45, RZ), Out, -2, -1, FVector::OneVector, FVector(Bay, 0, 0));
	}
	for (int32 i = 0; i < B.DepthBays; ++i)
	{
		Place(TEXT("MC_Parapet_4m"), 90, FVector(-10, i * Bay, RZ), Out, -2, -1, FVector::OneVector, FVector(0, Bay, 0));
		Place(TEXT("MC_Parapet_4m"), -90, FVector(W - 45, i * Bay, RZ), Out, -2, -1, FVector::OneVector, FVector(0, Bay, 0));
	}
	if (B.bServiceRoom) Place(TEXT("MC_Roof_ServiceRoom"), 0, FVector(W - 380, D - 400, RZ), Out, -2, -1);
	if (!B.Tank.IsEmpty())
	{
		// Bengaluru habit: the tank sits on the stair/service room roof, well inside the parapet.
		UStaticMesh* SR = B.bServiceRoom ? PieceMesh(TEXT("MC_Roof_ServiceRoom")) : nullptr;
		const float SRH = SR ? SR->GetBoundingBox().GetSize().Z : 0.f;
		const FVector TP = SR ? FVector(W - 380 + 60, D - 400 + 60, RZ + SRH) : FVector(W * 0.5f - 60, D * 0.5f - 60, RZ);
		Place(B.Tank, 0, TP, Out, -2, -1);
	}
}

AActor* FMCGAssembler::SpawnInLevel(const FMCGAsmBuilding& B, int32 Copies)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) return nullptr;
	TArray<FPart> Parts; Build(B, Parts);
	FVector Origin = FVector::ZeroVector;
	if (GCurrentLevelEditingViewportClient) Origin = GCurrentLevelEditingViewportClient->GetViewLocation() + GCurrentLevelEditingViewportClient->GetViewRotation().Vector() * 3000.f;
	Origin.Z = 0;
	const FScopedTransaction Tx(NSLOCTEXT("MCGAssembly", "Spawn", "MCG build modular building"));
	FActorSpawnParameters SP; SP.Name = MakeUniqueObjectName(World->GetCurrentLevel(), AActor::StaticClass(), FName(*(TEXT("MCG_") + B.Name.Replace(TEXT(" "), TEXT("_")))));
	AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Origin), SP);
	if (!A) return nullptr;
	A->SetActorLabel(SP.Name.ToString());
	USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("Root")); A->SetRootComponent(Root); A->AddInstanceComponent(Root); Root->RegisterComponent();
	TMap<FString, UInstancedStaticMeshComponent*> ISMs;
	for (int32 c = 0; c < FMath::Max(1, Copies); ++c)
	{
		const FVector Off(c * (B.WidthBays * Bay + 50.f), 0, 0);
		for (const FPart& P : Parts)
		{
			UInstancedStaticMeshComponent*& I = ISMs.FindOrAdd(P.Piece);
			if (!I)
			{
				I = NewObject<UInstancedStaticMeshComponent>(A, FName(*P.Piece));
				I->SetStaticMesh(P.Mesh); I->SetupAttachment(Root); A->AddInstanceComponent(I); I->RegisterComponent();
			}
			FTransform T = P.Xf; T.AddToTranslation(Off);
			I->AddInstance(T);
		}
	}
	A->Tags.Add(TEXT("MCG_Assembly"));
	GEditor->SelectNone(true, true); GEditor->SelectActor(A, true, true);
	return A;
}
