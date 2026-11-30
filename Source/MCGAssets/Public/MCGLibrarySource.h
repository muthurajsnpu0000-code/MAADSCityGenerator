#pragma once

#include "CoreMinimal.h"

/** A running transfer that can be cancelled. Cancelling keeps the partial file so it can resume. */
class IMCGTransfer
{
public:
	virtual ~IMCGTransfer() = default;
	virtual void Cancel() = 0;
};

using FMCGTextCallback = TFunction<void(bool bOk, const FString& Text, const FString& Error)>;
using FMCGProgressCallback = TFunction<void(int64 BytesWrittenTotal)>;
using FMCGDoneCallback = TFunction<void(bool bOk, const FString& Error)>;

/**
 * Where the library lives. Paths are relative to the library root (e.g. "MANIFEST/catalog.json").
 * Callbacks always arrive on the game thread. Storage, hosting and accounts stay behind this interface.
 */
class MCGASSETS_API IMCGLibrarySource
{
public:
	virtual ~IMCGLibrarySource() = default;
	virtual FString Describe() const = 0;
	virtual void FetchText(const FString& RelPath, FMCGTextCallback OnDone) = 0;
	/** Appends to DestFile from byte ResumeFrom (0 = start fresh). */
	virtual TSharedPtr<IMCGTransfer> Download(const FString& RelPath, const FString& DestFile, int64 ResumeFrom, FMCGProgressCallback OnProgress, FMCGDoneCallback OnDone) = 0;

	/** "https://..." -> HTTPS source; anything else -> local or network folder. */
	static TSharedPtr<IMCGLibrarySource> Create(const FString& Location);
};

/** A library on a local disk, NAS or USB drive. bSynchronous runs inline (tests, command line). */
class MCGASSETS_API FMCGLocalFolderSource : public IMCGLibrarySource
{
public:
	explicit FMCGLocalFolderSource(const FString& InRoot, bool bInSynchronous = false) : Root(InRoot), bSynchronous(bInSynchronous) {}
	virtual FString Describe() const override { return Root; }
	virtual void FetchText(const FString& RelPath, FMCGTextCallback OnDone) override;
	virtual TSharedPtr<IMCGTransfer> Download(const FString& RelPath, const FString& DestFile, int64 ResumeFrom, FMCGProgressCallback OnProgress, FMCGDoneCallback OnDone) override;

private:
	FString Root;
	bool bSynchronous;
};

/** A library served over HTTPS (any static host with Range support). */
class MCGASSETS_API FMCGHttpSource : public IMCGLibrarySource
{
public:
	explicit FMCGHttpSource(const FString& InBaseUrl);
	virtual FString Describe() const override { return BaseUrl; }
	virtual void FetchText(const FString& RelPath, FMCGTextCallback OnDone) override;
	virtual TSharedPtr<IMCGTransfer> Download(const FString& RelPath, const FString& DestFile, int64 ResumeFrom, FMCGProgressCallback OnProgress, FMCGDoneCallback OnDone) override;

private:
	FString Url(const FString& RelPath) const;
	FString BaseUrl;
};
