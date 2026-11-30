#include "MCGPackDownload.h"
#include "MCGLibrarySource.h"
#include "MCGSha256.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

TSharedRef<FMCGPackDownload> FMCGPackDownload::Create(TSharedRef<IMCGLibrarySource> InSource, const FMCGPackManifest& InManifest,
	const FString& PayloadKey, const FString& InStagingDir, const FString& InInstalledDir)
{
	TSharedRef<FMCGPackDownload> J = MakeShareable(new FMCGPackDownload());
	J->Source = InSource;
	J->Manifest = InManifest;
	if (const FMCGPackPayload* P = InManifest.FindPayload(PayloadKey)) J->Payload = *P;
	J->Payload.Key = PayloadKey;
	J->StagingDir = InStagingDir;
	J->InstalledDir = InInstalledDir;
	J->Root = PayloadRoot(InManifest, PayloadKey);
	J->Progress.BytesTotal = J->Payload.TotalBytes();
	J->Progress.FileCount = J->Payload.Files.Num();
	return J;
}

FString FMCGPackDownload::PayloadRoot(const FMCGPackManifest& M, const FString& PayloadKey)
{
	return FString::Printf(TEXT("PACKS/%s/%s/%s"), *M.Id, *M.Version.ToString(), *PayloadKey);
}

bool FMCGPackDownload::IsFileReady(const FMCGPackFile& F) const
{
	IFileManager& FM = IFileManager::Get();
	const FString Staged = FPaths::Combine(StagingDir, F.Path);
	if (FM.FileSize(*Staged) == F.Size && FMCGSha256::HashFile(Staged) == F.Sha256) return true;
	if (!InstalledDir.IsEmpty())
	{
		const FString Installed = FPaths::Combine(InstalledDir, F.Path);
		if (FM.FileSize(*Installed) == F.Size && FMCGSha256::HashFile(Installed) == F.Sha256) return true; // unchanged file: no download
	}
	return false;
}

void FMCGPackDownload::Start()
{
	if (State == EMCGJobState::Running) return;
	if (Payload.Files.Num() == 0)
	{
		Finish(EMCGJobState::Failed, FString::Printf(TEXT("Pack %s has no '%s' payload."), *Manifest.Id, *Payload.Key));
		return;
	}
	State = EMCGJobState::Running;
	Error.Reset();
	bCancelRequested = false;
	Index = 0;
	Attempt = 0;
	DoneBeforeCurrent = 0;
	Progress.BytesDone = 0;
	NextFile();
}

void FMCGPackDownload::Retry()
{
	if (State == EMCGJobState::Failed || State == EMCGJobState::Cancelled || State == EMCGJobState::Idle) Start();
}

void FMCGPackDownload::Cancel()
{
	if (State != EMCGJobState::Running) return;
	bCancelRequested = true;
	if (Current) Current->Cancel();
}

void FMCGPackDownload::NextFile()
{
	IFileManager& FM = IFileManager::Get();
	while (Index < Payload.Files.Num())
	{
		if (bCancelRequested) { Finish(EMCGJobState::Cancelled, TEXT("Cancelled")); return; }
		const FMCGPackFile& F = Payload.Files[Index];
		Progress.FileIndex = Index;
		Progress.CurrentFile = F.Path;

		if (IsFileReady(F))
		{
			DoneBeforeCurrent += F.Size;
			Progress.BytesDone = DoneBeforeCurrent;
			if (OnProgress) OnProgress(Progress);
			++Index;
			Attempt = 0;
			continue;
		}

		const FString Staged = FPaths::Combine(StagingDir, F.Path);
		const FString Part = Staged + TEXT(".part");
		FM.Delete(*Staged, false, true, true);
		int64 Have = FM.FileSize(*Part);
		if (Have > F.Size) { FM.Delete(*Part); Have = 0; }
		if (Have < 0) Have = 0;
		if (Have == F.Size && F.Size > 0)
		{
			FinishFile(true, FString()); // complete part from an earlier run: just verify
			return;
		}

		TWeakPtr<FMCGPackDownload> Weak = AsShared();
		Current = Source->Download(Root + TEXT("/") + F.Path, Part, Have,
			[Weak](int64 Written)
			{
				if (TSharedPtr<FMCGPackDownload> Self = Weak.Pin())
				{
					Self->Progress.BytesDone = Self->DoneBeforeCurrent + Written;
					if (Self->OnProgress) Self->OnProgress(Self->Progress);
				}
			},
			[Weak](bool bOk, const FString& Err)
			{
				if (TSharedPtr<FMCGPackDownload> Self = Weak.Pin()) Self->FinishFile(bOk, Err);
			});
		return; // continues in FinishFile
	}
	Finish(EMCGJobState::Completed, FString());
}

void FMCGPackDownload::FinishFile(bool bOk, const FString& Err)
{
	Current.Reset();
	if (State != EMCGJobState::Running) return;
	if (bCancelRequested) { Finish(EMCGJobState::Cancelled, TEXT("Cancelled")); return; }

	const FMCGPackFile& F = Payload.Files[Index];
	const FString Staged = FPaths::Combine(StagingDir, F.Path);
	const FString Part = Staged + TEXT(".part");
	IFileManager& FM = IFileManager::Get();

	if (!bOk)
	{
		Finish(EMCGJobState::Failed, FString::Printf(TEXT("%s: %s"), *F.Path, *Err)); // part kept for resume
		return;
	}
	if (FM.FileSize(*Part) != F.Size || FMCGSha256::HashFile(Part) != F.Sha256)
	{
		FM.Delete(*Part);
		if (++Attempt < MaxAttemptsPerFile)
		{
			Progress.BytesDone = DoneBeforeCurrent;
			NextFile(); // same index, fresh download
			return;
		}
		Finish(EMCGJobState::Failed, FString::Printf(TEXT("%s failed its checksum %d times; the library copy may be damaged."), *F.Path, Attempt));
		return;
	}
	if (!FM.Move(*Staged, *Part, true))
	{
		Finish(EMCGJobState::Failed, FString::Printf(TEXT("Cannot finalise %s"), *Staged));
		return;
	}
	DoneBeforeCurrent += F.Size;
	Progress.BytesDone = DoneBeforeCurrent;
	if (OnProgress) OnProgress(Progress);
	++Index;
	Attempt = 0;
	NextFile();
}

void FMCGPackDownload::Finish(EMCGJobState NewState, const FString& Err)
{
	State = NewState;
	Error = Err;
	if (OnFinished) OnFinished(State, Error);
}
