#pragma once

#include "CoreMinimal.h"

/** Minimal OpenStreetMap XML reader: nodes and ways with tags (relations are ignored for now). */
struct MCGBLOCKOUT_API FMCGOsmWay
{
	int64 Id = 0;
	TArray<int64> NodeIds;
	TMap<FString, FString> Tags;

	bool IsClosed() const { return NodeIds.Num() > 3 && NodeIds[0] == NodeIds.Last(); }
	const FString* Tag(const TCHAR* Key) const { return Tags.Find(Key); }
};

struct MCGBLOCKOUT_API FMCGOsmData
{
	TMap<int64, FVector2D> Nodes; // id -> (lon, lat)
	TArray<FMCGOsmWay> Ways;
	/** Tags on standalone points: street lamps, traffic signals, shops, amenities. */
	TMap<int64, TMap<FString, FString>> NodeTags;
	double MinLat = 90, MaxLat = -90, MinLon = 180, MaxLon = -180;

	static bool ParseXml(const FString& Xml, FMCGOsmData& Out, FString& OutError);
	static bool LoadFile(const FString& Path, FMCGOsmData& Out, FString& OutError);
};

/** Flat local projection around an origin; accurate to well under 1% across a few kilometres. X = east, Y = south (Unreal), in cm. */
struct MCGBLOCKOUT_API FMCGGeoOrigin
{
	double Lat = 0, Lon = 0;

	FVector2D ToLocal(double InLat, double InLon) const
	{
		const double CmPerDegLat = 11057400.0;
		const double CmPerDegLon = 11131949.0 * FMath::Cos(FMath::DegreesToRadians(Lat));
		return FVector2D((InLon - Lon) * CmPerDegLon, -(InLat - Lat) * CmPerDegLat);
	}
};

/** Downloads OSM data for a circle (Overpass API) into a local cache file, so later runs work offline. */
struct MCGBLOCKOUT_API FMCGOsmFetch
{
	static FString CachePath(double Lat, double Lon, double RadiusM);
	/** Calls back on the game thread with the cache path on success. Uses the cache without downloading if it exists. */
	static void FetchCircle(double Lat, double Lon, double RadiusM, TFunction<void(bool bOk, const FString& PathOrError)> OnDone);

private:
	static void FetchQuery(const FString& Query, const FString& Path, int32 ServerIndex, TFunction<void(bool, const FString&)> OnDone);
};
