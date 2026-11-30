#pragma once

#include "CoreMinimal.h"
#include "MCGLibraryTypes.h"

class IMCGLibrarySource;
class IMCGTransfer;

enum class EMCGJobState : uint8 { Idle, Running, Completed, Failed, Cancelled };

struct MCGASSETS_API FMCGDownloadProgress
{
	int64 BytesDone = 0;
	int64 BytesTotal = 0;
	int32 FileIndex = 0;
	int32 FileCount = 0;
	FString CurrentFile;
	float Fraction() const { return BytesTotal > 0 ? float(double(BytesDone) / double(BytesTotal)) : 1.f; }
};

/**
 * Downloads one payload of one pack version into a staging folder.
 * Each file goes to "<file>.part", is resumed if a part exists, then checked by size and SHA-256
 * before being renamed. Files already staged or already installed with the same hash are not downloaded again.
 * Nothing here touches the project: the installer does that, only after every file is verified.
 */
class MCGASSETS_API FMCGPackDownload : public TSharedFromThis<FMCGPackDownload>
{
public:
	static TSharedRef<FMCGPackDownload> Create(TSharedRef<IMCGLibrarySource> Source, const FMCGPackManifest& Manifest,
		const FString& PayloadKey, const FString& StagingDir, const FString& InstalledDir = FString());

	/** Library-relative folder holding a payload's files: PACKS/<id>/<version>/<payload>. */
	static FString PayloadRoot(const FMCGPackManifest& Manifest, const FString& PayloadKey);

	void Start();
	/** Stops after the current chunk; partial files are kept so Retry resumes them. */
	void Cancel();
	/** Starts again after Failed or Cancelled, reusing everything already verified. */
	void Retry();

	EMCGJobState GetState() const { return State; }
	const FMCGDownloadProgress& GetProgress() const { return Progress; }
	const FString& GetError() const { return Error; }
	const FString& GetStagingDir() const { return StagingDir; }

	TFunction<void(const FMCGDownloadProgress&)> OnProgress;
	TFunction<void(EMCGJobState, const FString& Error)> OnFinished;

	/** Max attempts per file when the downloaded hash is wrong. */
	int32 MaxAttemptsPerFile = 2;

private:
	FMCGPackDownload() = default;
	void NextFile();
	void FinishFile(bool bOk, const FString& Err);
	void Finish(EMCGJobState NewState, const FString& Err);
	bool IsFileReady(const FMCGPackFile& F) const;

	TSharedPtr<IMCGLibrarySource> Source;
	FMCGPackManifest Manifest;
	FMCGPackPayload Payload;
	FString StagingDir, InstalledDir, Root;
	FMCGDownloadProgress Progress;
	EMCGJobState State = EMCGJobState::Idle;
	FString Error;
	int32 Index = 0;
	int32 Attempt = 0;
	int64 DoneBeforeCurrent = 0;
	bool bCancelRequested = false;
	TSharedPtr<IMCGTransfer> Current;
};
