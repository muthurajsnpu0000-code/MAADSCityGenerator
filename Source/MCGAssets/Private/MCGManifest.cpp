#include "MCGManifest.h"
#include "MCGSha256.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Internationalization/Regex.h"
#include "Misc/Paths.h"

bool FMCGVersion::Parse(const FString& Text, FMCGVersion& Out)
{
	TArray<FString> Parts;
	Text.TrimStartAndEnd().ParseIntoArray(Parts, TEXT("."), false);
	if (Parts.Num() != 3) return false;
	int32 V[3];
	for (int32 i = 0; i < 3; ++i)
	{
		if (Parts[i].IsEmpty() || !Parts[i].IsNumeric() || Parts[i].Contains(TEXT("-")) || Parts[i].Contains(TEXT("+"))) return false;
		V[i] = FCString::Atoi(*Parts[i]);
	}
	Out.Major = V[0]; Out.Minor = V[1]; Out.Patch = V[2];
	return true;
}

namespace
{
	TSharedPtr<FJsonObject> ReadJson(const FString& Json, TArray<FString>& Errors)
	{
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
		{
			Errors.Add(TEXT("Not valid JSON."));
			return nullptr;
		}
		return Root;
	}

	FString Str(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		FString V;
		O->TryGetStringField(Key, V);
		return V;
	}

	TArray<FString> StrArray(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<FString> Out;
		O->TryGetStringArrayField(Key, Out);
		return Out;
	}

	bool Ver(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FMCGVersion& Out, bool bRequired, const FString& Ctx, TArray<FString>& Errors)
	{
		const FString V = Str(O, Key);
		if (V.IsEmpty() && !bRequired) return true;
		if (!FMCGVersion::Parse(V, Out))
		{
			Errors.Add(FString::Printf(TEXT("%s: '%s' is not a MAJOR.MINOR.PATCH version (%s)."), *Ctx, *V, Key));
			return false;
		}
		return true;
	}

	bool ParseStatus(const FString& S, EMCGPackStatus& Out)
	{
		if (S == TEXT("draft")) { Out = EMCGPackStatus::Draft; return true; }
		if (S == TEXT("published")) { Out = EMCGPackStatus::Published; return true; }
		if (S == TEXT("deprecated")) { Out = EMCGPackStatus::Deprecated; return true; }
		if (S == TEXT("withdrawn")) { Out = EMCGPackStatus::Withdrawn; return true; }
		return false;
	}
}

bool FMCGManifest::IsValidPackId(const FString& Id)
{
	static const FRegexPattern P(TEXT("^[a-z0-9]+(-[a-z0-9]+)*(\\.[a-z0-9]+(-[a-z0-9]+)*){2,}$"));
	FRegexMatcher M(P, Id);
	return M.FindNext();
}

bool FMCGManifest::IsValidMount(const FString& Mount)
{
	static const FRegexPattern P(TEXT("^/MCGPack_[A-Za-z0-9_]+$"));
	FRegexMatcher M(P, Mount);
	return M.FindNext();
}

bool FMCGManifest::IsSafePayloadPath(const FString& Path, FString& OutReason)
{
	static const TSet<FString> Allowed = { TEXT("uasset"), TEXT("umap"), TEXT("uexp"), TEXT("ubulk"), TEXT("uptnl"), TEXT("uplugin"),
		TEXT("json"), TEXT("png"), TEXT("txt"), TEXT("md"), TEXT("blend"), TEXT("fbx") };
	static const TSet<FString> Forbidden = { TEXT("binaries"), TEXT("source"), TEXT("intermediate"), TEXT("scripts"), TEXT("python") };

	if (Path.IsEmpty() || Path.Len() > 200) { OutReason = TEXT("empty or longer than 200 characters"); return false; }
	if (Path.Contains(TEXT("\\")) || Path.Contains(TEXT(":")) || Path.StartsWith(TEXT("/"))) { OutReason = TEXT("must be relative with forward slashes"); return false; }
	TArray<FString> Segs;
	Path.ParseIntoArray(Segs, TEXT("/"), false);
	for (const FString& S : Segs)
	{
		if (S.IsEmpty() || S == TEXT(".") || S == TEXT("..")) { OutReason = TEXT("empty, '.' or '..' segment"); return false; }
		if (Forbidden.Contains(S.ToLower())) { OutReason = FString::Printf(TEXT("'%s' folders are not allowed in packs (no code)"), *S); return false; }
	}
	FString Ext = FPaths::GetExtension(Path).ToLower();
	if (!Allowed.Contains(Ext)) { OutReason = FString::Printf(TEXT("file type '.%s' is not allowed"), *Ext); return false; }
	return true;
}

bool FMCGManifest::ParseCatalog(const FString& Json, FMCGCatalog& Out, TArray<FString>& Errors, bool bIncludeDrafts)
{
	Out = FMCGCatalog();
	TSharedPtr<FJsonObject> Root = ReadJson(Json, Errors);
	if (!Root) return false;
	if (Str(Root, TEXT("schema")) != CatalogSchema)
	{
		Errors.Add(FString::Printf(TEXT("Unsupported catalogue schema '%s' (expected %s)."), *Str(Root, TEXT("schema")), CatalogSchema));
		return false;
	}
	Out.Generated = Str(Root, TEXT("generated"));

	TSet<FString> ListedPacks;
	const TArray<TSharedPtr<FJsonValue>>* Packs = nullptr;
	if (Root->TryGetArrayField(TEXT("packs"), Packs))
	{
		for (const TSharedPtr<FJsonValue>& V : *Packs)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			FMCGCatalogPack P;
			P.Id = Str(O, TEXT("id"));
			const FString Ctx = TEXT("pack ") + P.Id;
			if (!IsValidPackId(P.Id)) { Errors.Add(FString::Printf(TEXT("Invalid pack id '%s'."), *P.Id)); continue; }
			if (ListedPacks.Contains(P.Id)) { Errors.Add(Ctx + TEXT(": listed twice.")); continue; }
			if (!ParseStatus(Str(O, TEXT("status")), P.Status)) { Errors.Add(Ctx + TEXT(": unknown status.")); continue; }
			if (P.Status == EMCGPackStatus::Draft && !bIncludeDrafts) continue; // unfinished packs never reach users
			if (!Ver(O, TEXT("version"), P.Version, true, Ctx, Errors) || !Ver(O, TEXT("min_mcg"), P.MinMcg, false, Ctx, Errors)) continue;
			P.Name = Str(O, TEXT("name"));
			P.City = Str(O, TEXT("city"));
			P.Categories = StrArray(O, TEXT("categories"));
			P.Licence = Str(O, TEXT("licence"));
			P.ManifestPath = Str(O, TEXT("manifest"));
			double Size = 0; O->TryGetNumberField(TEXT("size_bytes"), Size); P.SizeBytes = int64(Size);
			FString Why;
			if (P.ManifestPath.IsEmpty() || P.ManifestPath.Contains(TEXT("..")) || P.ManifestPath.Contains(TEXT(":")) || P.ManifestPath.StartsWith(TEXT("/")))
			{
				Errors.Add(Ctx + TEXT(": manifest path must be relative.")); continue;
			}
			ListedPacks.Add(P.Id);
			Out.Packs.Add(MoveTemp(P));
		}
	}

	TSet<FString> SeenAssets;
	const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
	if (Root->TryGetArrayField(TEXT("assets"), Assets))
	{
		for (const TSharedPtr<FJsonValue>& V : *Assets)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			FMCGCatalogAsset A;
			A.Id = Str(O, TEXT("id"));
			A.PackId = Str(O, TEXT("pack"));
			if (!ListedPacks.Contains(A.PackId)) continue; // belongs to a draft or invalid pack
			if (A.Id.IsEmpty() || SeenAssets.Contains(A.Id)) { Errors.Add(FString::Printf(TEXT("Asset id '%s' is empty or duplicated."), *A.Id)); continue; }
			A.Name = Str(O, TEXT("name"));
			A.Type = Str(O, TEXT("type"));
			A.Category = Str(O, TEXT("category"));
			A.City = Str(O, TEXT("city"));
			A.Tags = StrArray(O, TEXT("tags"));
			A.ThumbnailPath = Str(O, TEXT("thumbnail"));
			O->TryGetBoolField(TEXT("deprecated"), A.bDeprecated);
			const TArray<TSharedPtr<FJsonValue>>* Dims = nullptr;
			if (O->TryGetArrayField(TEXT("dimensions_cm"), Dims) && Dims->Num() == 3)
			{
				A.DimensionsCm = FVector((*Dims)[0]->AsNumber(), (*Dims)[1]->AsNumber(), (*Dims)[2]->AsNumber());
			}
			Ver(O, TEXT("version"), A.Version, false, TEXT("asset ") + A.Id, Errors);
			SeenAssets.Add(A.Id);
			Out.Assets.Add(MoveTemp(A));
		}
	}
	return true;
}

bool FMCGManifest::ParsePack(const FString& Json, FMCGPackManifest& Out, TArray<FString>& Errors)
{
	Out = FMCGPackManifest();
	const int32 Start = Errors.Num();
	TSharedPtr<FJsonObject> Root = ReadJson(Json, Errors);
	if (!Root) return false;
	if (Str(Root, TEXT("schema")) != PackSchema)
	{
		Errors.Add(FString::Printf(TEXT("Unsupported pack schema '%s' (expected %s)."), *Str(Root, TEXT("schema")), PackSchema));
		return false;
	}
	Out.Id = Str(Root, TEXT("id"));
	if (!IsValidPackId(Out.Id)) Errors.Add(FString::Printf(TEXT("Invalid pack id '%s'."), *Out.Id));
	Ver(Root, TEXT("version"), Out.Version, true, Out.Id, Errors);
	Ver(Root, TEXT("min_mcg"), Out.MinMcg, false, Out.Id, Errors);
	Out.AssetIds = StrArray(Root, TEXT("assets"));
	Out.Changelog = Str(Root, TEXT("changelog"));

	const TSharedPtr<FJsonObject>* Lic = nullptr;
	if (Root->TryGetObjectField(TEXT("licence"), Lic))
	{
		Out.LicenceId = Str(*Lic, TEXT("id"));
		(*Lic)->TryGetBoolField(TEXT("redistributable"), Out.bRedistributable);
	}
	if (!Out.bRedistributable) Errors.Add(Out.Id + TEXT(": licence does not allow redistribution."));

	const TArray<TSharedPtr<FJsonValue>>* Deps = nullptr;
	if (Root->TryGetArrayField(TEXT("depends"), Deps))
	{
		for (const TSharedPtr<FJsonValue>& V : *Deps)
		{
			if (const TSharedPtr<FJsonObject> O = V->AsObject())
			{
				Out.Depends.Add({ Str(O, TEXT("id")), Str(O, TEXT("version")) });
			}
		}
	}

	const TSharedPtr<FJsonObject>* Payloads = nullptr;
	if (!Root->TryGetObjectField(TEXT("payloads"), Payloads) || (*Payloads)->Values.Num() == 0)
	{
		Errors.Add(Out.Id + TEXT(": no payloads."));
	}
	else
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : (*Payloads)->Values)
		{
			const TSharedPtr<FJsonObject> PO = KV.Value->AsObject();
			if (!PO) continue;
			FMCGPackPayload P;
			P.Key = KV.Key;
			P.Mount = Str(PO, TEXT("mount"));
			if (P.Key.StartsWith(TEXT("ue")) && !IsValidMount(P.Mount))
			{
				Errors.Add(FString::Printf(TEXT("%s/%s: mount '%s' must look like /MCGPack_Name."), *Out.Id, *P.Key, *P.Mount));
			}
			TSet<FString> Seen;
			bool bHasDescriptor = false;
			const TArray<TSharedPtr<FJsonValue>>* Files = nullptr;
			if (PO->TryGetArrayField(TEXT("files"), Files))
			{
				for (const TSharedPtr<FJsonValue>& FV : *Files)
				{
					const TSharedPtr<FJsonObject> FO = FV->AsObject();
					if (!FO) continue;
					FMCGPackFile F;
					F.Path = Str(FO, TEXT("path"));
					F.Sha256 = Str(FO, TEXT("sha256")).ToLower();
					double Size = -1; FO->TryGetNumberField(TEXT("size"), Size); F.Size = int64(Size);
					FString Why;
					if (!IsSafePayloadPath(F.Path, Why)) { Errors.Add(FString::Printf(TEXT("%s/%s: unsafe file '%s': %s."), *Out.Id, *P.Key, *F.Path, *Why)); continue; }
					if (!FMCGSha256::IsValidHex(F.Sha256)) { Errors.Add(FString::Printf(TEXT("%s/%s: '%s' has no valid sha256."), *Out.Id, *P.Key, *F.Path)); continue; }
					if (F.Size < 0) { Errors.Add(FString::Printf(TEXT("%s/%s: '%s' has no size."), *Out.Id, *P.Key, *F.Path)); continue; }
					if (Seen.Contains(F.Path.ToLower())) { Errors.Add(FString::Printf(TEXT("%s/%s: '%s' listed twice."), *Out.Id, *P.Key, *F.Path)); continue; }
					Seen.Add(F.Path.ToLower());
					bHasDescriptor |= F.Path.EndsWith(TEXT(".uplugin")) && !F.Path.Contains(TEXT("/"));
					P.Files.Add(MoveTemp(F));
				}
			}
			if (P.Key.StartsWith(TEXT("ue")) && !bHasDescriptor)
			{
				Errors.Add(FString::Printf(TEXT("%s/%s: Unreal payload needs a top-level .uplugin."), *Out.Id, *P.Key));
			}
			Out.Payloads.Add(MoveTemp(P));
		}
	}
	return Errors.Num() == Start;
}
