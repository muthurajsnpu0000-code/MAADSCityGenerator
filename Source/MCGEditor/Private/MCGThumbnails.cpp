#include "MCGThumbnails.h"
#include "MCGAssetDefinition.h"
#include "MCGAssetRegistrySubsystem.h"
#include "ObjectTools.h"
#include "Misc/ObjectThumbnail.h"
#include "Misc/ScopedSlowTask.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/Blueprint.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "AdvancedPreviewScene.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "RenderingThread.h"
#include "Misc/ScopeExit.h"
#include "UObject/UObjectGlobals.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "FileHelpers.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogMCGThumbs, Log, All);

namespace
{
	UMCGAssetRegistrySubsystem* Registry()
	{
		return GEngine ? GEngine->GetEngineSubsystem<UMCGAssetRegistrySubsystem>() : nullptr;
	}

	const UMCGAssetDefinition* LoadDef(const FString& AssetId)
	{
		FMCGAssetRecord Rec;
		UMCGAssetRegistrySubsystem* R = Registry();
		return R && R->FindRecord(AssetId, Rec) ? Cast<UMCGAssetDefinition>(Rec.DefinitionPath.TryLoad()) : nullptr;
	}

	struct FPieceMesh
	{
		UStaticMesh* Mesh = nullptr;
		FTransform Transform;
		TArray<UMaterialInterface*> Materials; // per-slot overrides (nullptr = mesh default)

		/** Key for instancing: same mesh + same overrides share one instanced component. */
		FString Key() const
		{
			FString K = Mesh->GetPathName();
			for (UMaterialInterface* M : Materials) K += TEXT("|") + (M ? M->GetName() : FString());
			return K;
		}
		void Apply(UStaticMeshComponent* C) const
		{
			for (int32 i = 0; i < Materials.Num(); ++i) if (Materials[i]) C->SetMaterial(i, Materials[i]);
		}
	};

	/** Every piece a definition is made of: itself, or its pieces resolved by Asset ID (with material overrides). */
	void CollectMeshes(const UMCGAssetDefinition& Def, TArray<FPieceMesh>& Out)
	{
		if (UStaticMesh* M = Def.Mesh.LoadSynchronous())
		{
			Out.Add({ M, FTransform::Identity, {} });
		}
		for (const FMCGBuildingPiece& P : Def.Pieces)
		{
			if (const UMCGAssetDefinition* PD = LoadDef(P.PieceAssetId))
			{
				if (UStaticMesh* M = PD->Mesh.LoadSynchronous())
				{
					FPieceMesh& PM = Out.Add_GetRef({ M, P.Transform, {} });
					for (const TSoftObjectPtr<UMaterialInterface>& Mat : P.MaterialOverrides) PM.Materials.Add(Mat.LoadSynchronous());
				}
			}
			else
			{
				UE_LOG(LogMCGThumbs, Warning, TEXT("%s: piece %s not found"), *Def.AssetId, *P.PieceAssetId);
			}
		}
	}
}

// ---------------- Beauty renderer ----------------

namespace
{
	/**
	 * Renders a definition in a small lit studio (sky, floor, sun from the editor's preview scene) with a
	 * 3/4 camera from the front-left, like a product shot. Returns BGRA pixels, or false if nothing rendered.
	 */
	/**
	 * One lit studio reused for every render (building a new preview scene per asset exhausted a 4 GB GPU).
	 * Only the asset's components are swapped between shots.
	 */
	struct FBeautyStudio
	{
		TUniquePtr<FAdvancedPreviewScene> Scene;
		TObjectPtr<UTextureRenderTarget2D> RT = nullptr;
		TObjectPtr<USceneCaptureComponent2D> Cap = nullptr;
		TArray<UStaticMeshComponent*> Live;
		int32 Size = 0;

		void Init(int32 InSize)
		{
			Size = InSize;
			Scene = MakeUnique<FAdvancedPreviewScene>(FPreviewScene::ConstructionValues().SetCreatePhysicsScene(false).ShouldSimulatePhysics(false));
			Scene->SetFloorVisibility(true, true);
			Scene->SetEnvironmentVisibility(true, true);
			RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
			RT->AddToRoot();
			RT->RenderTargetFormat = RTF_RGBA8_SRGB;
			RT->ClearColor = FLinearColor(0.02f, 0.025f, 0.035f, 1.f);
			RT->InitAutoFormat(Size, Size);
			RT->UpdateResourceImmediate(true);
			Cap = NewObject<USceneCaptureComponent2D>(GetTransientPackage());
			Cap->AddToRoot();
			Cap->TextureTarget = RT;
			Cap->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
			Cap->bCaptureEveryFrame = false;
			Cap->bCaptureOnMovement = false;
			Cap->FOVAngle = 32.f;
			Cap->PostProcessSettings.bOverride_AutoExposureMethod = true;
			Cap->PostProcessSettings.AutoExposureMethod = AEM_Manual;
			Cap->PostProcessSettings.bOverride_AutoExposureBias = true;
			{
				// MCG_THUMB_EV lets the studio exposure be tuned without rebuilding.
				const FString Ev = FPlatformMisc::GetEnvironmentVariable(TEXT("MCG_THUMB_EV"));
				Cap->PostProcessSettings.AutoExposureBias = Ev.IsEmpty() ? 10.5f : FCString::Atof(*Ev);
			}
			// Lumen needs many frames to converge; a one-shot capture left buildings black. Use direct light + sky only.
			Cap->PostProcessSettings.bOverride_DynamicGlobalIlluminationMethod = true;
			Cap->PostProcessSettings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
			Cap->PostProcessSettings.bOverride_ReflectionMethod = true;
			Cap->PostProcessSettings.ReflectionMethod = EReflectionMethod::ScreenSpace;
			Cap->PostProcessSettings.bOverride_MotionBlurAmount = true;
			Cap->PostProcessSettings.MotionBlurAmount = 0.f;
			Cap->bAlwaysPersistRenderingState = true;
			Cap->PostProcessBlendWeight = 1.f;
			Scene->AddComponent(Cap, FTransform::Identity);
		}

		void ClearAsset()
		{
			for (UStaticMeshComponent* C : Live)
			{
				Scene->RemoveComponent(C);
				C->RemoveFromRoot();
				C->DestroyComponent();
			}
			Live.Reset();
		}

		void Shutdown()
		{
			if (!Scene) return;
			ClearAsset();
			Scene->RemoveComponent(Cap);
			Cap->RemoveFromRoot();
			RT->RemoveFromRoot();
			FlushRenderingCommands();
			Scene.Reset();
		}
	};
	TUniquePtr<FBeautyStudio> GStudio;

	bool RenderBeauty(const UMCGAssetDefinition& Def, int32 Size, TArray<FColor>& OutPixels)
	{
		TArray<FPieceMesh> Meshes;
		CollectMeshes(Def, Meshes);
		if (Meshes.Num() == 0) return false;

		const bool bTemporary = !GStudio.IsValid();
		if (bTemporary || GStudio->Size != Size)
		{
			if (GStudio) GStudio->Shutdown();
			GStudio = MakeUnique<FBeautyStudio>();
			GStudio->Init(Size);
		}
		FBeautyStudio& Studio = *GStudio;
		FAdvancedPreviewScene& Scene = *Studio.Scene;
		UTextureRenderTarget2D* RT = Studio.RT;
		USceneCaptureComponent2D* Cap = Studio.Cap;
		Studio.ClearAsset();

		FBox Bounds(ForceInit);
		for (const FPieceMesh& M : Meshes)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetTransientPackage());
			C->AddToRoot();
			C->SetStaticMesh(M.Mesh);
			M.Apply(C);
			C->SetCastShadow(true);
			Scene.AddComponent(C, M.Transform);
			Studio.Live.Add(C);
			Bounds += M.Mesh->GetBoundingBox().TransformBy(M.Transform);
		}
		ON_SCOPE_EXIT
		{
			Studio.ClearAsset();
			if (bTemporary) { Studio.Shutdown(); GStudio.Reset(); }
		};
		if (!Bounds.IsValid) return false;

		// 3/4 view from the front-left (kit fronts face +Y), slightly above, framed on the bounding sphere.
		const FVector Centre = Bounds.GetCenter();
		const float Radius = FMath::Max(Bounds.GetExtent().Size(), 50.f);
		const float Fov = 32.f;
		const FVector ViewDir = FVector(-0.62f, 1.0f, 0.42f).GetSafeNormal();
		const float Dist = Radius / FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)) * 1.02f;
		const FVector CamPos = Centre + ViewDir * Dist;
		const FRotator CamRot = (Centre - CamPos).Rotation();
		Cap->SetWorldLocationAndRotation(CamPos, CamRot);

		Scene.GetWorld()->SendAllEndOfFrameUpdates();
		// Warm-up shots let shadow maps and temporal AA settle; only the last one is kept.
		for (int32 Shot = 0; Shot < 4; ++Shot)
		{
			Cap->CaptureScene();
			FlushRenderingCommands();
		}

		FTextureRenderTargetResource* Res = RT->GameThread_GetRenderTargetResource();
		if (!Res || !Res->ReadPixels(OutPixels) || OutPixels.Num() != Size * Size) return false;
		for (FColor& C : OutPixels) C.A = 255;
		return true;
	}
}

// ---------------- Thumbnails ----------------

UObject* FMCGThumbnails::MakePreviewObject(const UMCGAssetDefinition& Def)
{
	TArray<FPieceMesh> Meshes;
	CollectMeshes(Def, Meshes);
	if (Meshes.Num() == 0) return nullptr;
	if (Meshes.Num() == 1 && Def.Pieces.Num() == 0) return Meshes[0].Mesh;

	UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("MCGPreview")), BPTYPE_Normal);
	USimpleConstructionScript* SCS = BP->SimpleConstructionScript;
	USCS_Node* Root = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("Root"));
	SCS->AddNode(Root);
	int32 Index = 0;
	for (const FPieceMesh& M : Meshes)
	{
		USCS_Node* Node = SCS->CreateNode(UStaticMeshComponent::StaticClass(), *FString::Printf(TEXT("Piece%d"), Index++));
		UStaticMeshComponent* T = CastChecked<UStaticMeshComponent>(Node->ComponentTemplate);
		T->SetStaticMesh(M.Mesh);
		T->SetRelativeTransform(M.Transform);
		M.Apply(T);
		Root->AddChildNode(Node);
	}
	FKismetEditorUtilities::CompileBlueprint(BP);
	return BP;
}

UTexture2D* FMCGThumbnails::GenerateFor(UMCGAssetDefinition& Def, int32 Size)
{
	// Product shot first (lit studio, sky, floor); fall back to the engine's thumbnail renderer.
	TArray<uint8> Pixels;
	TArray<FColor> Beauty;
	if (RenderBeauty(Def, Size, Beauty))
	{
		Pixels.SetNumUninitialized(Beauty.Num() * 4);
		FMemory::Memcpy(Pixels.GetData(), Beauty.GetData(), Pixels.Num());
	}
	else
	{
		UObject* Preview = MakePreviewObject(Def);
		if (!Preview) return nullptr;
		FObjectThumbnail Thumb;
		ThumbnailTools::RenderThumbnail(Preview, Size, Size, ThumbnailTools::EThumbnailTextureFlushMode::AlwaysFlush, nullptr, &Thumb);
		Pixels = Thumb.GetUncompressedImageData();
		if (Thumb.GetImageWidth() != Size || Pixels.Num() != Size * Size * 4)
		{
			UE_LOG(LogMCGThumbs, Warning, TEXT("%s: nothing rendered (is the editor running with a renderer?)"), *Def.AssetId);
			return nullptr;
		}
	}

	// Store next to the definitions: <plugin>/Thumbnails/T_<AssetId>
	const FString Root = FPackageName::GetLongPackagePath(Def.GetOutermost()->GetName());
	FString Mount = Root.Left(Root.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromStart, 1));
	if (Mount.IsEmpty()) Mount = Root;
	const FString Name = TEXT("T_") + Def.AssetId.Replace(TEXT("-"), TEXT("_"));
	const FString PackageName = Mount + TEXT("/Thumbnails/") + Name;

	UPackage* Pkg = CreatePackage(*PackageName);
	Pkg->FullyLoad();
	UTexture2D* Tex = FindObject<UTexture2D>(Pkg, *Name);
	const bool bNew = Tex == nullptr;
	if (bNew) Tex = NewObject<UTexture2D>(Pkg, *Name, RF_Public | RF_Standalone);
	Tex->Modify();
	Tex->Source.Init(Size, Size, 1, 1, TSF_BGRA8, Pixels.GetData());
	Tex->SRGB = true;
	Tex->CompressionSettings = TC_Default;
	Tex->MipGenSettings = TMGS_NoMipmaps;
	Tex->LODGroup = TEXTUREGROUP_UI;
	Tex->NeverStream = true;
	Tex->PostEditChange();
	if (bNew) FAssetRegistryModule::AssetCreated(Tex);
	Pkg->MarkPackageDirty();

	Def.Modify();
	Def.Thumbnail = Tex;
	Def.MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Pkg, Def.GetOutermost() }, false);
	return Tex;
}

int32 FMCGThumbnails::GenerateAll(bool bOnlyMissing, const FString& IdFilter)
{
	UMCGAssetRegistrySubsystem* R = Registry();
	if (!R) return 0;
	R->Refresh();
	const TArray<FMCGAssetRecord> Records = R->GetAllRecords();
	FScopedSlowTask Task(Records.Num(), NSLOCTEXT("MCG", "Thumbs", "Rendering MCG thumbnails"));
	Task.MakeDialog(true);
	int32 Written = 0, Done = 0;
	GStudio = MakeUnique<FBeautyStudio>();  // one studio for the whole batch
	GStudio->Init(512);
	for (const FMCGAssetRecord& Rec : Records)
	{
		Task.EnterProgressFrame(1, FText::FromString(Rec.AssetId));
		if (Task.ShouldCancel()) break;
		if (!IdFilter.IsEmpty()) { if (!Rec.AssetId.Contains(IdFilter)) continue; }
		else if (bOnlyMissing && !Rec.ThumbnailPath.IsNull()) continue;
		if (UMCGAssetDefinition* Def = Cast<UMCGAssetDefinition>(Rec.DefinitionPath.TryLoad()))
		{
			if (GenerateFor(*Def)) ++Written;
		}
		if (++Done % 25 == 0)
		{
			// Let the GPU and memory breathe on modest hardware.
			FlushRenderingCommands();
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		}
	}
	GStudio->Shutdown();
	GStudio.Reset();
	R->Refresh();
	UE_LOG(LogMCGThumbs, Display, TEXT("MCG thumbnails written: %d of %d"), Written, Records.Num());
	return Written;
}

// ---------------- Placement ----------------

AActor* FMCGPlacement::PlaceInLevel(const FMCGAssetRecord& Record)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	const UMCGAssetDefinition* Def = Cast<UMCGAssetDefinition>(Record.DefinitionPath.TryLoad());
	if (!World || !Def) return nullptr;

	TArray<FPieceMesh> Meshes;
	CollectMeshes(*Def, Meshes);
	if (Meshes.Num() == 0) return nullptr;

	// In front of the camera, dropped onto whatever is below the view ray.
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	if (FLevelEditorViewportClient* VC = GCurrentLevelEditingViewportClient)
	{
		const FVector Start = VC->GetViewLocation();
		const FVector Dir = VC->GetViewRotation().Vector();
		FHitResult Hit;
		FVector Aim = World->LineTraceSingleByChannel(Hit, Start, Start + Dir * 50000.f, ECC_Visibility) ? Hit.Location : Start + Dir * 1500.f;
		const bool bHitFloor = Hit.bBlockingHit && Hit.ImpactNormal.Z > 0.7f;
		Location = Aim;
		if (!bHitFloor)
		{
			// Looking at a wall or the sky: walk back toward the camera until there is open floor below.
			const FVector Flat = FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal();
			for (float Back = 300.f; Back < 6000.f; Back += 200.f)
			{
				const FVector P = Aim - Flat * Back;
				FHitResult Down;
				if (World->LineTraceSingleByChannel(Down, FVector(P.X, P.Y, Start.Z + 200.f), FVector(P.X, P.Y, P.Z - 20000.f), ECC_Visibility)
					&& Down.ImpactNormal.Z > 0.7f && Down.Location.Z < Start.Z)
				{
					Location = Down.Location;
					break;
				}
			}
		}
		// Kit fronts face local +Y: turn that toward the camera, square to the grid.
		Rotation.Yaw = FMath::GridSnap(VC->GetViewRotation().Yaw + 90.f, 90.f);
	}

	const FScopedTransaction Transaction(FText::Format(NSLOCTEXT("MCG", "Place", "Place {0}"), FText::FromString(Record.DisplayName)));
	AActor* Actor = nullptr;
	if (Meshes.Num() == 1 && Def->Pieces.Num() == 0)
	{
		AStaticMeshActor* SMA = World->SpawnActor<AStaticMeshActor>(Location, Rotation);
		SMA->GetStaticMeshComponent()->SetStaticMesh(Meshes[0].Mesh);
		Actor = SMA;
	}
	else
	{
		Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Rotation, Location));
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(Root);
		Actor->AddInstanceComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorTransform(FTransform(Rotation, Location));
		// One instanced component per distinct kit piece: shared meshes, one draw call per piece type.
		TMap<FString, UInstancedStaticMeshComponent*> ByMesh;
		for (const FPieceMesh& M : Meshes)
		{
			UInstancedStaticMeshComponent*& C = ByMesh.FindOrAdd(M.Key());
			if (!C)
			{
				C = NewObject<UInstancedStaticMeshComponent>(Actor, MakeUniqueObjectName(Actor, UInstancedStaticMeshComponent::StaticClass(), M.Mesh->GetFName()));
				C->SetupAttachment(Root);
				C->SetStaticMesh(M.Mesh);
				M.Apply(C);
				Actor->AddInstanceComponent(C);
				C->RegisterComponent();
			}
			C->AddInstance(M.Transform, false);
		}
	}
	if (!Actor) return nullptr;
	Actor->SetActorLabel(Record.DisplayName);
	Actor->Tags.AddUnique(FName(*(TEXT("MCG:") + Record.AssetId))); // stable link back to the library entry
	Actor->Tags.AddUnique(TEXT("MCG:Manual"));                        // regeneration must never replace this
	GEditor->SelectNone(false, true);
	GEditor->SelectActor(Actor, true, true);
	FMCGUserLists::AddRecent(Record.AssetId);
	return Actor;
}

// ---------------- User lists ----------------

static const TCHAR* UserSection = TEXT("MCG.AssetLibrary");

TArray<FString> FMCGUserLists::Get(const TCHAR* Key)
{
	TArray<FString> Out;
	if (GConfig) GConfig->GetArray(UserSection, Key, Out, GEditorPerProjectIni);
	return Out;
}

void FMCGUserLists::Set(const TCHAR* Key, const TArray<FString>& Ids)
{
	if (!GConfig) return;
	GConfig->SetArray(UserSection, Key, Ids, GEditorPerProjectIni);
	GConfig->Flush(false, GEditorPerProjectIni);
}

bool FMCGUserLists::IsFavourite(const FString& Id)
{
	return Get(Favourites).Contains(Id);
}

void FMCGUserLists::ToggleFavourite(const FString& Id)
{
	TArray<FString> F = Get(Favourites);
	if (F.Remove(Id) == 0) F.Add(Id);
	Set(Favourites, F);
}

void FMCGUserLists::AddRecent(const FString& Id)
{
	TArray<FString> R = Get(Recent);
	R.Remove(Id);
	R.Insert(Id, 0);
	if (R.Num() > 20) R.SetNum(20);
	Set(Recent, R);
}
