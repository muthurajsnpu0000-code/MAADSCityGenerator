#include "MCGPackInstaller.h"
#include "MCGSha256.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// ---------------- Install database ----------------

FString FMCGInstallDatabase::DefaultPath()
{
	return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("MCG"), TEXT("InstalledPacks.json"));
}

bool FMCGInstallDatabase::Load(const FString& Path, FString* OutError)
{
	Packs.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) return true; // no record yet = nothing installed
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		if (OutError) *OutError = TEXT("InstalledPacks.json is damaged.");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Root->TryGetArrayField(TEXT("packs"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			FMCGInstalledPack P;
			P.Id = O->GetStringField(TEXT("id"));
			FMCGVersion::Parse(O->GetStringField(TEXT("version")), P.Version);
			O->TryGetStringField(TEXT("payload"), P.PayloadKey);
			O->TryGetStringField(TEXT("folder"), P.Folder);
			O->TryGetStringField(TEXT("installed_at"), P.InstalledAt);
			O->TryGetStringArrayField(TEXT("assets"), P.AssetIds);
			const TSharedPtr<FJsonObject>* Files = nullptr;
			if (O->TryGetObjectField(TEXT("files"), Files))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : (*Files)->Values) P.FileHashes.Add(KV.Key, KV.Value->AsString());
			}
			Packs.Add(MoveTemp(P));
		}
	}
	return true;
}

bool FMCGInstallDatabase::Save(const FString& Path) const
{
	TArray<TSharedPtr<FJsonValue>> Arr;
	for (const FMCGInstalledPack& P : Packs)
	{
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), P.Id);
		O->SetStringField(TEXT("version"), P.Version.ToString());
		O->SetStringField(TEXT("payload"), P.PayloadKey);
		O->SetStringField(TEXT("folder"), P.Folder);
		O->SetStringField(TEXT("installed_at"), P.InstalledAt);
		TArray<TSharedPtr<FJsonValue>> Ids;
		for (const FString& A : P.AssetIds) Ids.Add(MakeShared<FJsonValueString>(A));
		O->SetArrayField(TEXT("assets"), Ids);
		TSharedPtr<FJsonObject> Files = MakeShared<FJsonObject>();
		for (const TPair<FString, FString>& KV : P.FileHashes) Files->SetStringField(KV.Key, KV.Value);
		O->SetObjectField(TEXT("files"), Files);
		Arr.Add(MakeShared<FJsonValueObject>(O));
	}
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("schema"), TEXT("maads.installed/1"));
	Root->SetArrayField(TEXT("packs"), Arr);
	FString Text;
	FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Text));

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const FString Tmp = Path + TEXT(".tmp");
	return FFileHelper::SaveStringToFile(Text, *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& IFileManager::Get().Move(*Path, *Tmp, true);
}

FMCGInstalledPack* FMCGInstallDatabase::Find(const FString& PackId)
{
	return Packs.FindByPredicate([&PackId](const FMCGInstalledPack& P) { return P.Id == PackId; });
}

const FMCGInstalledPack* FMCGInstallDatabase::Find(const FString& PackId) const
{
	return Packs.FindByPredicate([&PackId](const FMCGInstalledPack& P) { return P.Id == PackId; });
}

const FMCGInstalledPack* FMCGInstallDatabase::FindAssetOwner(const FString& AssetId, const FString& ExceptPack) const
{
	return Packs.FindByPredicate([&](const FMCGInstalledPack& P) { return P.Id != ExceptPack && P.AssetIds.Contains(AssetId); });
}

// ---------------- Installer ----------------

FString FMCGPackInstaller::DefaultInstallRoot()
{
	return FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("MAADS"));
}

FMCGInstallReport FMCGPackInstaller::Install(const FMCGPackManifest& M, const FString& PayloadKey, const FString& StagingDir,
	const FString& InstallRoot, FMCGInstallDatabase& Db, const FMCGInstallOptions& Opt)
{
	FMCGInstallReport R;
	IFileManager& FM = IFileManager::Get();
	const FMCGPackPayload* Payload = M.FindPayload(PayloadKey);
	if (!Payload) { R.Errors.Add(FString::Printf(TEXT("Pack %s has no '%s' payload."), *M.Id, *PayloadKey)); return R; }
	if (!M.bRedistributable) { R.Errors.Add(TEXT("The pack licence does not allow installation from the library.")); return R; }
	if (Opt.PluginVersion < M.MinMcg)
	{
		R.Errors.Add(FString::Printf(TEXT("%s %s needs MCG %s or newer (you have %s)."), *M.Id, *M.Version.ToString(), *M.MinMcg.ToString(), *Opt.PluginVersion.ToString()));
		return R;
	}

	const FMCGInstalledPack* Existing = Db.Find(M.Id);
	if (Existing && M.Version < Existing->Version && !Opt.bAllowDowngrade)
	{
		R.Errors.Add(FString::Printf(TEXT("%s %s is older than the installed %s."), *M.Id, *M.Version.ToString(), *Existing->Version.ToString()));
		return R;
	}
	for (const FString& Asset : M.AssetIds)
	{
		if (const FMCGInstalledPack* Owner = Db.FindAssetOwner(Asset, M.Id))
		{
			R.Errors.Add(FString::Printf(TEXT("Asset %s is already provided by installed pack %s."), *Asset, *Owner->Id));
		}
	}
	if (R.Errors.Num()) return R;

	const FString Target = FPaths::Combine(InstallRoot, Payload->FolderName());

	// 1. Every file must be present and verified, either staged or already installed unchanged.
	TArray<const FMCGPackFile*> ToWrite, Descriptors;
	for (const FMCGPackFile& F : Payload->Files)
	{
		const FString Staged = FPaths::Combine(StagingDir, F.Path);
		const FString Dest = FPaths::Combine(Target, F.Path);
		if (FM.FileSize(*Staged) == F.Size && FMCGSha256::HashFile(Staged) == F.Sha256)
		{
			(F.Path.EndsWith(TEXT(".uplugin")) ? Descriptors : ToWrite).Add(&F);
		}
		else if (FM.FileSize(*Dest) == F.Size && FMCGSha256::HashFile(Dest) == F.Sha256)
		{
			++R.FilesUnchanged;
		}
		else
		{
			R.Errors.Add(FString::Printf(TEXT("%s is missing or does not match its checksum; download it again."), *F.Path));
		}
	}
	if (R.Errors.Num()) return R;

	// 2. Copy, never overwriting a file the user modified. Descriptor goes last.
	TMap<FString, FString> NewHashes;
	for (const FMCGPackFile& F : Payload->Files) NewHashes.Add(F.Path, F.Sha256);
	ToWrite.Append(Descriptors);
	for (const FMCGPackFile* F : ToWrite)
	{
		const FString Staged = FPaths::Combine(StagingDir, F->Path);
		FString Dest = FPaths::Combine(Target, F->Path);
		if (FM.FileExists(*Dest))
		{
			const FString* Recorded = Existing ? Existing->FileHashes.Find(F->Path) : nullptr;
			const FString Current = FMCGSha256::HashFile(Dest);
			if (!Recorded || *Recorded != Current)
			{
				Dest += TEXT(".mcgnew");
				R.Conflicts.Add(F->Path);
				NewHashes.Add(F->Path, Recorded ? *Recorded : Current); // keep tracking the user's file as-is
			}
		}
		FM.MakeDirectory(*FPaths::GetPath(Dest), true);
		if (FM.Copy(*Dest, *Staged, true) != COPY_OK)
		{
			R.Errors.Add(FString::Printf(TEXT("Cannot write %s (disk full or file in use?)."), *Dest));
			return R; // record untouched: pack is not marked installed
		}
		++R.FilesWritten;
	}

	// 3. Files the previous version had and this one dropped are reported, never deleted.
	if (Existing)
	{
		for (const TPair<FString, FString>& KV : Existing->FileHashes)
		{
			if (!NewHashes.Contains(KV.Key)) R.Orphans.Add(KV.Key);
		}
	}

	// 4. Record.
	FMCGInstalledPack Rec;
	Rec.Id = M.Id;
	Rec.Version = M.Version;
	Rec.PayloadKey = PayloadKey;
	Rec.Folder = Payload->FolderName();
	Rec.InstalledAt = FDateTime::UtcNow().ToIso8601();
	Rec.AssetIds = M.AssetIds;
	Rec.FileHashes = MoveTemp(NewHashes);
	if (FMCGInstalledPack* Slot = Db.Find(M.Id)) *Slot = MoveTemp(Rec);
	else Db.Packs.Add(MoveTemp(Rec));

	if (Opt.bDeleteStagingOnSuccess) FM.DeleteDirectory(*StagingDir, false, true);
	R.bOk = true;
	return R;
}
