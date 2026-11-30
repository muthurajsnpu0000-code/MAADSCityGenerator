#include "MCGLibrarySource.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "GenericPlatform/GenericPlatformHttp.h"

namespace
{
	struct FFlagTransfer : public IMCGTransfer
	{
		std::atomic<bool> bCancelled{ false };
		virtual void Cancel() override { bCancelled = true; }
	};

	void OnGame(TFunction<void()> Fn, bool bInline)
	{
		if (bInline || IsInGameThread()) Fn();
		else AsyncTask(ENamedThreads::GameThread, MoveTemp(Fn));
	}

	/** Copies Src[From..] onto the end of Dest in 1 MiB chunks; returns error text or empty. */
	FString CopyRange(const FString& Src, const FString& Dest, int64 From, FFlagTransfer& Flag, const FMCGProgressCallback& OnProgress, bool bInline)
	{
		TUniquePtr<FArchive> In(IFileManager::Get().CreateFileReader(*Src));
		if (!In) return FString::Printf(TEXT("Cannot read %s"), *Src);
		const int64 Total = In->TotalSize();
		if (From > Total) From = 0;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Dest), true);
		TUniquePtr<FArchive> Out(IFileManager::Get().CreateFileWriter(*Dest, From > 0 ? FILEWRITE_Append : 0));
		if (!Out) return FString::Printf(TEXT("Cannot write %s"), *Dest);
		In->Seek(From);
		TArray<uint8> Chunk;
		Chunk.SetNumUninitialized(1024 * 1024);
		int64 Done = From;
		while (Done < Total)
		{
			if (Flag.bCancelled) return TEXT("Cancelled");
			const int64 N = FMath::Min<int64>(Total - Done, Chunk.Num());
			In->Serialize(Chunk.GetData(), N);
			Out->Serialize(Chunk.GetData(), N);
			if (In->IsError() || Out->IsError()) return TEXT("Read or write error");
			Done += N;
			if (OnProgress) OnGame([OnProgress, Done]() { OnProgress(Done); }, bInline);
		}
		return FString();
	}

	struct FHttpTransfer : public IMCGTransfer
	{
		FHttpRequestPtr Request;
		virtual void Cancel() override { if (Request) Request->CancelRequest(); }
	};
}

TSharedPtr<IMCGLibrarySource> IMCGLibrarySource::Create(const FString& Location)
{
	if (Location.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase)) return MakeShared<FMCGHttpSource>(Location);
	return MakeShared<FMCGLocalFolderSource>(Location);
}

// ---------------- Local folder ----------------

void FMCGLocalFolderSource::FetchText(const FString& RelPath, FMCGTextCallback OnDone)
{
	FString Text;
	const FString Path = FPaths::Combine(Root, RelPath);
	const bool bOk = FFileHelper::LoadFileToString(Text, *Path);
	OnDone(bOk, Text, bOk ? FString() : FString::Printf(TEXT("Cannot read %s"), *Path));
}

TSharedPtr<IMCGTransfer> FMCGLocalFolderSource::Download(const FString& RelPath, const FString& DestFile, int64 ResumeFrom, FMCGProgressCallback OnProgress, FMCGDoneCallback OnDone)
{
	TSharedPtr<FFlagTransfer> Flag = MakeShared<FFlagTransfer>();
	const FString Src = FPaths::Combine(Root, RelPath);
	if (bSynchronous)
	{
		const FString Err = CopyRange(Src, DestFile, ResumeFrom, *Flag, OnProgress, true);
		OnDone(Err.IsEmpty(), Err);
		return Flag;
	}
	Async(EAsyncExecution::ThreadPool, [Src, DestFile, ResumeFrom, Flag, OnProgress, OnDone]()
	{
		const FString Err = CopyRange(Src, DestFile, ResumeFrom, *Flag, OnProgress, false);
		AsyncTask(ENamedThreads::GameThread, [OnDone, Err]() { OnDone(Err.IsEmpty(), Err); });
	});
	return Flag;
}

// ---------------- HTTPS ----------------

FMCGHttpSource::FMCGHttpSource(const FString& InBaseUrl) : BaseUrl(InBaseUrl)
{
	BaseUrl.RemoveFromEnd(TEXT("/"));
}

FString FMCGHttpSource::Url(const FString& RelPath) const
{
	TArray<FString> Segs;
	RelPath.ParseIntoArray(Segs, TEXT("/"));
	for (FString& S : Segs) S = FGenericPlatformHttp::UrlEncode(S);
	return BaseUrl + TEXT("/") + FString::Join(Segs, TEXT("/"));
}

void FMCGHttpSource::FetchText(const FString& RelPath, FMCGTextCallback OnDone)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url(RelPath));
	Req->SetVerb(TEXT("GET"));
	Req->OnProcessRequestComplete().BindLambda([OnDone](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		const int32 Code = Resp ? Resp->GetResponseCode() : 0;
		if (bConnected && Code == 200) OnDone(true, Resp->GetContentAsString(), FString());
		else OnDone(false, FString(), bConnected ? FString::Printf(TEXT("HTTP %d"), Code) : TEXT("No connection"));
	});
	Req->ProcessRequest();
}

TSharedPtr<IMCGTransfer> FMCGHttpSource::Download(const FString& RelPath, const FString& DestFile, int64 ResumeFrom, FMCGProgressCallback OnProgress, FMCGDoneCallback OnDone)
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(DestFile), true);
	FArchive* Writer = IFileManager::Get().CreateFileWriter(*DestFile, ResumeFrom > 0 ? FILEWRITE_Append : 0);
	if (!Writer)
	{
		OnDone(false, FString::Printf(TEXT("Cannot write %s"), *DestFile));
		return nullptr;
	}
	TSharedRef<FArchive> Stream(Writer);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url(RelPath));
	Req->SetVerb(TEXT("GET"));
	if (ResumeFrom > 0) Req->SetHeader(TEXT("Range"), FString::Printf(TEXT("bytes=%lld-"), ResumeFrom));
	Req->SetResponseBodyReceiveStream(Stream);
	Req->OnRequestProgress64().BindLambda([OnProgress, ResumeFrom](FHttpRequestPtr, uint64, uint64 Received)
	{
		if (OnProgress) OnProgress(ResumeFrom + int64(Received));
	});
	Req->OnProcessRequestComplete().BindLambda([OnDone, DestFile, ResumeFrom, Stream](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		Stream->Close();
		const int32 Code = Resp ? Resp->GetResponseCode() : 0;
		if (bConnected && (Code == 206 || (Code == 200 && ResumeFrom == 0)))
		{
			OnDone(true, FString());
		}
		else if (bConnected && Code == 200 && ResumeFrom > 0)
		{
			// Server ignored Range: the part file now holds old + full data. Start over next attempt.
			IFileManager::Get().Delete(*DestFile);
			OnDone(false, TEXT("Server does not support resume; restarting the file."));
		}
		else
		{
			OnDone(false, bConnected ? FString::Printf(TEXT("HTTP %d"), Code) : TEXT("Connection lost"));
		}
	});
	Req->ProcessRequest();
	TSharedPtr<FHttpTransfer> T = MakeShared<FHttpTransfer>();
	T->Request = Req;
	return T;
}
