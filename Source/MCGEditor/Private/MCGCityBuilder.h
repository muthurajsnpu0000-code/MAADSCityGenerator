#pragma once

#include "CoreMinimal.h"

/** Builds real-world blockouts in the open level (used by the Create City wizard and console commands). */
struct FMCGCityBuilder
{
	/** Loads an OSM file and spawns a city blockout. Lat = Max uses the data's centre. Returns a summary or an error. */
	static FString BuildFromFile(const FString& Path, double Lat, double Lon, bool& bOk, bool bFillBuildings = true);

	/** Downloads (or reuses the cached) area and builds it. Calls back on the game thread with a summary. */
	static void FetchAndBuild(double Lat, double Lon, double RadiusM, bool bFillBuildings, TFunction<void(bool bOk, const FString& Message)> OnDone);

	/** Fills every selected city blockout (or all in the level if none selected) with library buildings. */
	static FString PopulateSelected();
};

/** A named place shown in the wizard. */
struct FMCGPlace
{
	FString Name;
	double Lat, Lon;
};

const TArray<FMCGPlace>& MCGSuggestedPlaces();
