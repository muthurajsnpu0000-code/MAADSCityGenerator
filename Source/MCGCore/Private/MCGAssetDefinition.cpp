#include "MCGAssetDefinition.h"
#include "MCGAssetCategory.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Internationalization/Regex.h"
#include "Misc/DataValidation.h"
#include "UObject/AssetRegistryTagsContext.h"

#define LOCTEXT_NAMESPACE "MCGAssetDefinition"

const FName UMCGAssetDefinition::TagCategoryId(TEXT("MCGCategoryId"));
const FName UMCGAssetDefinition::TagDisplayName(TEXT("MCGDisplayName"));
const FName UMCGAssetDefinition::TagCompatibility(TEXT("MCGCompatibility"));
const FName UMCGAssetDefinition::TagPieceIds(TEXT("MCGPieceIds"));
const FName UMCGAssetDefinition::TagThumbnail(TEXT("MCGThumbnail"));
const FName UMCGAssetDefinition::TagMesh(TEXT("MCGMesh"));
const FName UMCGAssetDefinition::TagDimensions(TEXT("MCGDimensions"));
const FName UMCGAssetDefinition::TagSize(TEXT("MCGSize"));
const FName UMCGAssetDefinition::TagLODs(TEXT("MCGLODs"));
const FName UMCGAssetDefinition::TagCollision(TEXT("MCGCollision"));
const FName UMCGAssetDefinition::TagQuality(TEXT("MCGQuality"));
const FName UMCGAssetDefinition::TagLicence(TEXT("MCGLicence"));

static const FName MCGAssetPrimaryType(TEXT("MCGAsset"));
static const FName MCGCategoryPrimaryType(TEXT("MCGCategory"));

// ---------------- Validation helpers ----------------

bool FMCGAssetValidation::IsValidAssetId(const FString& AssetId)
{
	static const FRegexPattern Pattern(TEXT("^MCG(-[A-Z0-9]+)+-[0-9]{3,}$"));
	FRegexMatcher Matcher(Pattern, AssetId);
	return Matcher.FindNext();
}

bool FMCGAssetValidation::IsValidCategoryId(const FName CategoryId)
{
	if (CategoryId.IsNone()) return false;
	static const FRegexPattern Pattern(TEXT("^[A-Z0-9]+(-[A-Z0-9]+)*$"));
	FRegexMatcher Matcher(Pattern, CategoryId.ToString());
	return Matcher.FindNext();
}

bool FMCGAssetValidation::ValidateDefinition(const UMCGAssetDefinition& Def, TArray<FText>& OutErrors)
{
	const int32 Start = OutErrors.Num();

	if (!IsValidAssetId(Def.AssetId))
	{
		OutErrors.Add(FText::Format(LOCTEXT("BadId", "Asset ID '{0}' must look like MCG-BLD-RES-001 (MCG, upper-case segments, 3+ digit number)."), FText::FromString(Def.AssetId)));
	}
	if (Def.DisplayName.IsEmpty())
	{
		OutErrors.Add(LOCTEXT("NoName", "Display name is empty."));
	}
	if (Def.Category.IsNull())
	{
		OutErrors.Add(LOCTEXT("NoCategory", "Category is not set."));
	}
	if (Def.DimensionsCm.X <= 0.f || Def.DimensionsCm.Y <= 0.f || Def.DimensionsCm.Z <= 0.f)
	{
		OutErrors.Add(LOCTEXT("BadDims", "Dimensions must be positive in all axes (cm)."));
	}
	if (Def.Version < 1)
	{
		OutErrors.Add(LOCTEXT("BadVersion", "Version must be 1 or higher."));
	}
	if (Def.NumLODs < 1)
	{
		OutErrors.Add(LOCTEXT("BadLods", "NumLODs must be 1 or higher."));
	}
	if (Def.Licence.IsEmpty())
	{
		OutErrors.Add(LOCTEXT("NoLicence", "Licence is empty."));
	}

	const bool bCanAssemble = Def.AssetType == EMCGAssetType::CompleteBuilding || Def.AssetType == EMCGAssetType::StreetProp;
	if (bCanAssemble)
	{
		if (Def.Mesh.IsNull() && Def.Pieces.Num() == 0)
		{
			OutErrors.Add(LOCTEXT("EmptyBuilding", "A complete building or street prop needs a Mesh or at least one Piece."));
		}
	}
	else
	{
		if (Def.Mesh.IsNull())
		{
			OutErrors.Add(LOCTEXT("NoMesh", "Mesh is not set."));
		}
		if (Def.Pieces.Num() > 0)
		{
			OutErrors.Add(LOCTEXT("PiecesOnNonBuilding", "Only complete buildings and street props may list Pieces."));
		}
	}

	TSet<FName> SlotNames;
	for (const FMCGMaterialSlot& Slot : Def.MaterialSlots)
	{
		bool bDup = false;
		SlotNames.Add(Slot.SlotName, &bDup);
		if (Slot.SlotName.IsNone() || bDup)
		{
			OutErrors.Add(FText::Format(LOCTEXT("BadSlot", "Material slot '{0}' is empty or duplicated."), FText::FromName(Slot.SlotName)));
		}
	}

	for (const FMCGBuildingPiece& Piece : Def.Pieces)
	{
		if (!IsValidAssetId(Piece.PieceAssetId))
		{
			OutErrors.Add(FText::Format(LOCTEXT("BadPiece", "Piece ID '{0}' is not a valid Asset ID."), FText::FromString(Piece.PieceAssetId)));
		}
		else if (Piece.PieceAssetId == Def.AssetId)
		{
			OutErrors.Add(LOCTEXT("SelfPiece", "A building cannot contain itself as a piece."));
		}
	}

	return OutErrors.Num() == Start;
}

// ---------------- UMCGAssetDefinition ----------------

FPrimaryAssetId UMCGAssetDefinition::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(MCGAssetPrimaryType, GetFName());
}

void UMCGAssetDefinition::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);

	FName CategoryId;
	const UMCGAssetCategory* Cat = Category.Get();
#if WITH_EDITOR
	if (!Cat && !Category.IsNull())
	{
		Cat = Category.LoadSynchronous(); // editor save path only; categories are tiny
	}
#endif
	if (Cat)
	{
		CategoryId = Cat->CategoryId;
	}

	TArray<FString> Tags;
	for (const FName& T : CompatibilityTags) Tags.Add(T.ToString());
	TArray<FString> PieceIds;
	for (const FMCGBuildingPiece& P : Pieces) PieceIds.AddUnique(P.PieceAssetId);

	Context.AddTag(FAssetRegistryTag(TagCategoryId, CategoryId.ToString(), FAssetRegistryTag::TT_Alphabetical));
	Context.AddTag(FAssetRegistryTag(TagDisplayName, DisplayName.ToString(), FAssetRegistryTag::TT_Alphabetical));
	Context.AddTag(FAssetRegistryTag(TagCompatibility, FString::Join(Tags, TEXT(",")), FAssetRegistryTag::TT_Alphabetical));
	Context.AddTag(FAssetRegistryTag(TagPieceIds, FString::Join(PieceIds, TEXT(",")), FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(TagThumbnail, Thumbnail.ToSoftObjectPath().ToString(), FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(TagMesh, Mesh.ToSoftObjectPath().ToString(), FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(TagDimensions, FString::Printf(TEXT("%.0f x %.0f x %.0f cm"), DimensionsCm.X, DimensionsCm.Y, DimensionsCm.Z), FAssetRegistryTag::TT_Alphabetical));
	Context.AddTag(FAssetRegistryTag(TagSize, DimensionsCm.ToString(), FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(TagLODs, FString::FromInt(NumLODs), FAssetRegistryTag::TT_Numerical));
	Context.AddTag(FAssetRegistryTag(TagCollision, StaticEnum<EMCGCollision>()->GetDisplayNameTextByValue((int64)Collision).ToString(), FAssetRegistryTag::TT_Alphabetical));
	Context.AddTag(FAssetRegistryTag(TagQuality, StaticEnum<EMCGQuality>()->GetDisplayNameTextByValue((int64)Quality).ToString(), FAssetRegistryTag::TT_Alphabetical));
	Context.AddTag(FAssetRegistryTag(TagLicence, Licence, FAssetRegistryTag::TT_Hidden));
}

#if WITH_EDITOR
EDataValidationResult UMCGAssetDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TArray<FText> Errors;
	if (!FMCGAssetValidation::ValidateDefinition(*this, Errors))
	{
		for (const FText& E : Errors) Context.AddError(E);
		return EDataValidationResult::Invalid;
	}
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif

// ---------------- UMCGAssetCategory ----------------

FPrimaryAssetId UMCGAssetCategory::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(MCGCategoryPrimaryType, GetFName());
}

#if WITH_EDITOR
EDataValidationResult UMCGAssetCategory::IsDataValid(FDataValidationContext& Context) const
{
	if (!FMCGAssetValidation::IsValidCategoryId(CategoryId))
	{
		Context.AddError(FText::Format(LOCTEXT("BadCatId", "Category ID '{0}' must be upper-case letters/digits separated by dashes, e.g. BLD-RES."), FText::FromName(CategoryId)));
		return EDataValidationResult::Invalid;
	}
	if (Parent.Get() == this)
	{
		Context.AddError(LOCTEXT("SelfParent", "A category cannot be its own parent."));
		return EDataValidationResult::Invalid;
	}
	return EDataValidationResult::Valid;
}
#endif

#undef LOCTEXT_NAMESPACE
