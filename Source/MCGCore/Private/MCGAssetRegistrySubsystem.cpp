#include "MCGAssetRegistrySubsystem.h"
#include "MCGAssetDefinition.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"

DEFINE_LOG_CATEGORY_STATIC(LogMCGRegistry, Log, All);

void UMCGAssetRegistrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (IAssetRegistry* AR = IAssetRegistry::Get())
	{
		AddedHandle = AR->OnAssetAdded().AddUObject(this, &UMCGAssetRegistrySubsystem::MarkDirty);
		RemovedHandle = AR->OnAssetRemoved().AddUObject(this, &UMCGAssetRegistrySubsystem::MarkDirty);
		UpdatedHandle = AR->OnAssetUpdated().AddUObject(this, &UMCGAssetRegistrySubsystem::MarkDirty);
	}
}

void UMCGAssetRegistrySubsystem::Deinitialize()
{
	if (IAssetRegistry* AR = IAssetRegistry::Get())
	{
		AR->OnAssetAdded().Remove(AddedHandle);
		AR->OnAssetRemoved().Remove(RemovedHandle);
		AR->OnAssetUpdated().Remove(UpdatedHandle);
	}
	Super::Deinitialize();
}

void UMCGAssetRegistrySubsystem::EnsureIndexed()
{
	if (bDirty) Refresh();
}

void UMCGAssetRegistrySubsystem::Refresh()
{
	TArray<FAssetData> Assets;
	if (IAssetRegistry* AR = IAssetRegistry::Get())
	{
		FARFilter Filter;
		Filter.ClassPaths.Add(UMCGAssetDefinition::StaticClass()->GetClassPathName());
		Filter.bRecursiveClasses = true;
		AR->GetAssets(Filter, Assets);
	}
	RebuildFromAssetData(Assets);
}

void UMCGAssetRegistrySubsystem::RebuildFromAssetData(const TArray<FAssetData>& Assets)
{
	Records.Reset();
	Issues.Reset();

	for (const FAssetData& Data : Assets)
	{
		FMCGAssetRecord Rec;
		Data.GetTagValue(GET_MEMBER_NAME_CHECKED(UMCGAssetDefinition, AssetId), Rec.AssetId);
		Data.GetTagValue(GET_MEMBER_NAME_CHECKED(UMCGAssetDefinition, SourceKit), Rec.SourceKit);
		Data.GetTagValue(GET_MEMBER_NAME_CHECKED(UMCGAssetDefinition, AssetType), Rec.AssetType);
		Data.GetTagValue(UMCGAssetDefinition::TagDisplayName, Rec.DisplayName);
		Data.GetTagValue(UMCGAssetDefinition::TagCompatibility, Rec.CompatibilityTags);
		Data.GetTagValue(UMCGAssetDefinition::TagPieceIds, Rec.PieceIds);
		FString Thumb, MeshStr;
		Data.GetTagValue(UMCGAssetDefinition::TagThumbnail, Thumb);
		Data.GetTagValue(UMCGAssetDefinition::TagMesh, MeshStr);
		Data.GetTagValue(UMCGAssetDefinition::TagDimensions, Rec.DimensionsCm);
		FString SizeStr, Lods;
		Data.GetTagValue(UMCGAssetDefinition::TagSize, SizeStr);
		Rec.Size.InitFromString(SizeStr);
		Data.GetTagValue(UMCGAssetDefinition::TagLODs, Lods);
		Rec.NumLODs = FCString::Atoi(*Lods);
		FString FloorsStr;
		if (Data.GetTagValue(GET_MEMBER_NAME_CHECKED(UMCGAssetDefinition, Floors), FloorsStr) && Rec.AssetType.Contains(TEXT("CompleteBuilding")))
		{
			Rec.Floors = FCString::Atoi(*FloorsStr);
		}
		Data.GetTagValue(UMCGAssetDefinition::TagCollision, Rec.Collision);
		Data.GetTagValue(UMCGAssetDefinition::TagQuality, Rec.Quality);
		Data.GetTagValue(UMCGAssetDefinition::TagLicence, Rec.Licence);
		Rec.ThumbnailPath = FSoftObjectPath(Thumb);
		Rec.MeshPath = FSoftObjectPath(MeshStr);
		FString Cat;
		Data.GetTagValue(UMCGAssetDefinition::TagCategoryId, Cat);
		Rec.CategoryId = Cat.IsEmpty() ? NAME_None : FName(*Cat);
		Rec.DefinitionPath = Data.GetSoftObjectPath();

		if (!FMCGAssetValidation::IsValidAssetId(Rec.AssetId))
		{
			Issues.Add(FString::Printf(TEXT("%s: invalid or missing Asset ID '%s' (not registered)"), *Rec.DefinitionPath.ToString(), *Rec.AssetId));
			continue;
		}
		if (const FMCGAssetRecord* Existing = Records.Find(Rec.AssetId))
		{
			Issues.Add(FString::Printf(TEXT("Duplicate Asset ID %s in %s and %s (second ignored)"), *Rec.AssetId, *Existing->DefinitionPath.ToString(), *Rec.DefinitionPath.ToString()));
			continue;
		}
		if (Rec.CategoryId.IsNone())
		{
			Issues.Add(FString::Printf(TEXT("%s: no category"), *Rec.AssetId));
		}
		Records.Add(Rec.AssetId, Rec);
	}

	// Cross-asset check: building pieces must resolve to registered kit assets (shared, not duplicated).
	for (const TPair<FString, FMCGAssetRecord>& Pair : Records)
	{
		TArray<FString> Pieces;
		Pair.Value.PieceIds.ParseIntoArray(Pieces, TEXT(","));
		for (const FString& Id : Pieces)
		{
			if (!Records.Contains(Id))
			{
				Issues.Add(FString::Printf(TEXT("%s: piece %s is not registered"), *Pair.Key, *Id));
			}
		}
	}

	bDirty = false;
	UE_LOG(LogMCGRegistry, Log, TEXT("MCG registry indexed %d assets, %d issues"), Records.Num(), Issues.Num());
	OnRegistryChanged.Broadcast();
}

bool UMCGAssetRegistrySubsystem::FindRecord(const FString& AssetId, FMCGAssetRecord& OutRecord)
{
	EnsureIndexed();
	if (const FMCGAssetRecord* R = Records.Find(AssetId))
	{
		OutRecord = *R;
		return true;
	}
	return false;
}

TArray<FMCGAssetRecord> UMCGAssetRegistrySubsystem::GetAllRecords()
{
	EnsureIndexed();
	TArray<FMCGAssetRecord> Out;
	Records.GenerateValueArray(Out);
	Out.Sort([](const FMCGAssetRecord& A, const FMCGAssetRecord& B) { return A.AssetId < B.AssetId; });
	return Out;
}

TArray<FMCGAssetRecord> UMCGAssetRegistrySubsystem::Query(FName CategoryId, const FString& SourceKit, const FString& SearchText)
{
	TArray<FMCGAssetRecord> Out;
	for (const FMCGAssetRecord& R : GetAllRecords())
	{
		if (!CategoryId.IsNone() && R.CategoryId != CategoryId) continue;
		if (!SourceKit.IsEmpty() && !R.SourceKit.Equals(SourceKit, ESearchCase::IgnoreCase)) continue;
		if (!SearchText.IsEmpty()
			&& !R.AssetId.Contains(SearchText) && !R.DisplayName.Contains(SearchText)
			&& !R.SourceKit.Contains(SearchText) && !R.CompatibilityTags.Contains(SearchText))
		{
			continue;
		}
		Out.Add(R);
	}
	return Out;
}

TArray<FString> UMCGAssetRegistrySubsystem::GetRegistryIssues()
{
	EnsureIndexed();
	return Issues;
}

bool UMCGAssetRegistrySubsystem::LoadDefinitionAsync(const FString& AssetId, FMCGOnDefinitionLoaded OnLoaded)
{
	return LoadDefinitionAsyncNative(AssetId, false, [OnLoaded](UMCGAssetDefinition* Def) { OnLoaded.ExecuteIfBound(Def); }).IsValid();
}

TSharedPtr<FStreamableHandle> UMCGAssetRegistrySubsystem::LoadDefinitionAsyncNative(const FString& AssetId, bool bWithVisuals, TFunction<void(UMCGAssetDefinition*)> OnLoaded)
{
	FMCGAssetRecord Rec;
	if (!FindRecord(AssetId, Rec)) return nullptr;

	TWeakObjectPtr<UMCGAssetRegistrySubsystem> WeakThis(this);
	const FSoftObjectPath Path = Rec.DefinitionPath;
	return Streamable.RequestAsyncLoad(Path, FStreamableDelegate::CreateLambda([WeakThis, Path, bWithVisuals, OnLoaded]()
	{
		UMCGAssetDefinition* Def = Cast<UMCGAssetDefinition>(Path.ResolveObject());
		if (!Def || !bWithVisuals || !WeakThis.IsValid())
		{
			OnLoaded(Def);
			return;
		}
		TArray<FSoftObjectPath> Visuals;
		if (!Def->Mesh.IsNull()) Visuals.Add(Def->Mesh.ToSoftObjectPath());
		if (!Def->Thumbnail.IsNull()) Visuals.Add(Def->Thumbnail.ToSoftObjectPath());
		if (Visuals.Num() == 0)
		{
			OnLoaded(Def);
			return;
		}
		TWeakObjectPtr<UMCGAssetDefinition> WeakDef(Def);
		WeakThis->Streamable.RequestAsyncLoad(Visuals, FStreamableDelegate::CreateLambda([WeakDef, OnLoaded]() { OnLoaded(WeakDef.Get()); }));
	}));
}
