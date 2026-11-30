#include "MCGOsm.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/** Reads one "<name a="1" b='2' ...>" tag starting at '<'. Returns false at end of text. */
	bool NextTag(const FString& S, int32& Pos, FString& Name, TMap<FString, FString>& Attrs, bool& bClosing)
	{
		Attrs.Reset();
		const int32 Lt = S.Find(TEXT("<"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Pos);
		if (Lt == INDEX_NONE) return false;
		const int32 Gt = S.Find(TEXT(">"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Lt);
		if (Gt == INDEX_NONE) return false;
		Pos = Gt + 1;
		const TCHAR* P = *S + Lt + 1;
		const TCHAR* End = *S + Gt;
		bClosing = *P == '/';
		if (bClosing) ++P;
		const TCHAR* NameStart = P;
		while (P < End && !FChar::IsWhitespace(*P) && *P != '/') ++P;
		Name = FString::ConstructFromPtrSize(NameStart, P - NameStart);
		while (P < End)
		{
			while (P < End && (FChar::IsWhitespace(*P) || *P == '/')) ++P;
			const TCHAR* KeyStart = P;
			while (P < End && *P != '=' && !FChar::IsWhitespace(*P)) ++P;
			if (P >= End || *P != '=') break;
			FString Key = FString::ConstructFromPtrSize(KeyStart, P - KeyStart);
			++P;
			if (P >= End || (*P != '"' && *P != '\'')) break;
			const TCHAR Quote = *P++;
			const TCHAR* ValStart = P;
			while (P < End && *P != Quote) ++P;
			FString Val = FString::ConstructFromPtrSize(ValStart, P - ValStart);
			Val.ReplaceInline(TEXT("&amp;"), TEXT("&"));
			Val.ReplaceInline(TEXT("&quot;"), TEXT("\""));
			Val.ReplaceInline(TEXT("&apos;"), TEXT("'"));
			Attrs.Add(MoveTemp(Key), MoveTemp(Val));
			++P;
		}
		return true;
	}
}

bool FMCGOsmData::ParseXml(const FString& Xml, FMCGOsmData& Out, FString& OutError)
{
	Out = FMCGOsmData();
	if (!Xml.Contains(TEXT("<osm")))
	{
		OutError = TEXT("Not an OpenStreetMap file (no <osm> element).");
		return false;
	}
	int32 Pos = 0;
	FString Name;
	TMap<FString, FString> A;
	bool bClosing = false;
	FMCGOsmWay* Way = nullptr;
	int64 CurNode = 0; // node whose <tag> children are being read
	while (NextTag(Xml, Pos, Name, A, bClosing))
	{
		if (bClosing)
		{
			if (Name == TEXT("way")) Way = nullptr;
			if (Name == TEXT("node")) CurNode = 0;
			continue;
		}
		if (Name == TEXT("node"))
		{
			const double Lat = FCString::Atod(*A.FindRef(TEXT("lat")));
			const double Lon = FCString::Atod(*A.FindRef(TEXT("lon")));
			CurNode = FCString::Atoi64(*A.FindRef(TEXT("id")));
			Out.Nodes.Add(CurNode, FVector2D(Lon, Lat));
			Out.MinLat = FMath::Min(Out.MinLat, Lat); Out.MaxLat = FMath::Max(Out.MaxLat, Lat);
			Out.MinLon = FMath::Min(Out.MinLon, Lon); Out.MaxLon = FMath::Max(Out.MaxLon, Lon);
		}
		else if (Name == TEXT("way"))
		{
			CurNode = 0;
			Way = &Out.Ways.AddDefaulted_GetRef();
			Way->Id = FCString::Atoi64(*A.FindRef(TEXT("id")));
		}
		else if (Name == TEXT("relation"))
		{
			CurNode = 0;
			Way = nullptr; // relations are not used yet; their nd/tag children must not attach to a way
		}
		else if (Way && Name == TEXT("nd"))
		{
			Way->NodeIds.Add(FCString::Atoi64(*A.FindRef(TEXT("ref"))));
		}
		else if (Way && Name == TEXT("tag"))
		{
			Way->Tags.Add(A.FindRef(TEXT("k")), A.FindRef(TEXT("v")));
		}
		else if (CurNode && Name == TEXT("tag"))
		{
			Out.NodeTags.FindOrAdd(CurNode).Add(A.FindRef(TEXT("k")), A.FindRef(TEXT("v")));
		}
	}
	if (Out.Nodes.Num() == 0)
	{
		OutError = TEXT("The OSM file contains no nodes.");
		return false;
	}
	return true;
}

bool FMCGOsmData::LoadFile(const FString& Path, FMCGOsmData& Out, FString& OutError)
{
	FString Xml;
	if (!FFileHelper::LoadFileToString(Xml, *Path))
	{
		OutError = FString::Printf(TEXT("Cannot read %s"), *Path);
		return false;
	}
	return ParseXml(Xml, Out, OutError);
}

FString FMCGOsmFetch::CachePath(double Lat, double Lon, double RadiusM)
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MCG/OSM"), FString::Printf(TEXT("osm2_%.5f_%.5f_r%.0f.osm"), Lat, Lon, RadiusM));
}

void FMCGOsmFetch::FetchCircle(double Lat, double Lon, double RadiusM, TFunction<void(bool, const FString&)> OnDone)
{
	const FString Path = CachePath(Lat, Lon, RadiusM);
	if (IFileManager::Get().FileSize(*Path) > 0)
	{
		OnDone(true, Path); // offline: reuse the cached download
		return;
	}
	const FString Around = FString::Printf(TEXT("(around:%.0f,%.6f,%.6f)"), RadiusM, Lat, Lon);
	const FString Query = FString::Printf(TEXT("[out:xml][timeout:90];(way[\"building\"]%s;way[\"highway\"]%s;way[\"landuse\"]%s;node[\"highway\"~\"street_lamp|traffic_signals|bus_stop\"]%s;node[\"shop\"]%s;node[\"amenity\"]%s;);(._;>;);out body;"), *Around, *Around, *Around, *Around, *Around, *Around);
	FetchQuery(Query, Path, 0, OnDone);
}

void FMCGOsmFetch::FetchQuery(const FString& Query, const FString& Path, int32 ServerIndex, TFunction<void(bool, const FString&)> OnDone)
{
	// Public Overpass servers are often busy; try each in turn before giving up.
	static const TCHAR* Servers[] = { TEXT("https://overpass-api.de/api/interpreter"), TEXT("https://overpass.kumi.systems/api/interpreter"), TEXT("https://maps.mail.ru/osm/tools/overpass/api/interpreter") };
	if (ServerIndex >= UE_ARRAY_COUNT(Servers))
	{
		OnDone(false, TEXT("All OpenStreetMap servers are busy. Try again in a few minutes, or use an .osm file (MCG.City.ImportOSM)."));
		return;
	}
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Servers[ServerIndex]);
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/x-www-form-urlencoded"));
	Req->SetHeader(TEXT("User-Agent"), TEXT("MAADSCityGenerator/0.2"));
	Req->SetContentAsString(TEXT("data=") + FGenericPlatformHttp::UrlEncode(Query));
	Req->SetTimeout(120.f);
	Req->OnProcessRequestComplete().BindLambda([Query, Path, ServerIndex, OnDone](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		const int32 Code = Resp ? Resp->GetResponseCode() : 0;
		if (!bConnected && ServerIndex == 0 && !Resp)
		{
			// Could be offline or one server down: try the next server anyway.
		}
		if (!bConnected || Code != 200)
		{
			FetchQuery(Query, Path, ServerIndex + 1, OnDone);
			return;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		FFileHelper::SaveStringToFile(Resp->GetContentAsString(), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		OnDone(true, Path);
	});
	Req->ProcessRequest();
}
