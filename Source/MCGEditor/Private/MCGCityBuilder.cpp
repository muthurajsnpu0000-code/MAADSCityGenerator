#include "MCGCityBuilder.h"
#include "MCGOsm.h"
#include "MCGCityBlockout.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "Selection.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"

namespace
{
	/** A new empty level has no light, so library buildings render black. Add sun, sky and fog once. */
	void EnsureDaylight(UWorld* World)
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It) return;
		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 50000), FRotator(-42.f, 35.f, 0.f));
		Sun->SetActorLabel(TEXT("MCG_Sun"));
		UDirectionalLightComponent* L = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
		L->SetIntensity(7.5f);
		L->SetAtmosphereSunLight(true);
		L->SetMobility(EComponentMobility::Movable);
		AActor* Sky = World->SpawnActor<AActor>(FVector(0, 0, 0), FRotator::ZeroRotator);
		Sky->SetActorLabel(TEXT("MCG_SkyAtmosphere"));
		USkyAtmosphereComponent* Atmo = NewObject<USkyAtmosphereComponent>(Sky, TEXT("SkyAtmosphere"));
		Sky->SetRootComponent(Atmo); Atmo->RegisterComponent(); Sky->AddInstanceComponent(Atmo);
		ASkyLight* SkyL = World->SpawnActor<ASkyLight>(FVector(0, 0, 1000), FRotator::ZeroRotator);
		SkyL->SetActorLabel(TEXT("MCG_SkyLight"));
		SkyL->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		SkyL->GetLightComponent()->bRealTimeCapture = true;
		SkyL->GetLightComponent()->RecaptureSky();
		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 0), FRotator::ZeroRotator);
		Fog->SetActorLabel(TEXT("MCG_Fog"));
		Fog->GetComponent()->SetFogDensity(0.004f);
	}
}

const TArray<FMCGPlace>& MCGSuggestedPlaces()
{
	static const TArray<FMCGPlace> Places = {
		{ TEXT("Vijayanagar"), 12.97190, 77.53710 },
		{ TEXT("Jayanagar"), 12.92500, 77.59380 },
		{ TEXT("Koramangala"), 12.93520, 77.62450 },
		{ TEXT("Indiranagar"), 12.97190, 77.64120 },
		{ TEXT("Malleshwaram"), 13.00350, 77.57090 },
		{ TEXT("MG Road"), 12.97570, 77.60600 },
		{ TEXT("Whitefield"), 12.96980, 77.75000 },
		{ TEXT("Hebbal"), 13.03580, 77.59700 },
	};
	return Places;
}

FString FMCGCityBuilder::PopulateSelected()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) return TEXT("No level is open.");
	TArray<AMCGCityBlockout*> Targets;
	for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
	{
		if (AMCGCityBlockout* C = Cast<AMCGCityBlockout>(*It)) Targets.Add(C);
	}
	if (Targets.Num() == 0)
	{
		for (TActorIterator<AMCGCityBlockout> It(World); It; ++It) Targets.Add(*It);
	}
	if (Targets.Num() == 0) return TEXT("No MCG city blockout in this level.");
	const FScopedTransaction Tx(NSLOCTEXT("MCG", "Populate", "Fill MCG City With Buildings"));
	FString Out;
	for (AMCGCityBlockout* C : Targets) Out += C->PopulateBuildings() + TEXT("\n");
	return Out.TrimEnd();
}

FString FMCGCityBuilder::BuildFromFile(const FString& Path, double Lat, double Lon, bool& bOk, bool bFillBuildings)
{
	bOk = false;
	FMCGOsmData Data;
	FString Err;
	if (!FMCGOsmData::LoadFile(Path, Data, Err)) return Err;
	if (Lat == TNumericLimits<double>::Max()) { Lat = (Data.MinLat + Data.MaxLat) * 0.5; Lon = (Data.MinLon + Data.MaxLon) * 0.5; }
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) return TEXT("No level is open.");
	const FScopedTransaction Tx(NSLOCTEXT("MCG", "Blockout", "Build MCG City Blockout"));
	EnsureDaylight(World);
	AMCGCityBlockout* Actor = World->SpawnActor<AMCGCityBlockout>();
	Actor->SetActorLabel(FString::Printf(TEXT("MCG_City_%.4f_%.4f"), Lat, Lon));
	FString Summary = Actor->BuildFromOsm(Data, Lat, Lon, FPaths::GetCleanFilename(Path));
	if (bFillBuildings) Summary += TEXT(". ") + Actor->PopulateBuildings();
	GEditor->SelectNone(false, true);
	GEditor->SelectActor(Actor, true, true);
	GEditor->MoveViewportCamerasToActor(*Actor, false);
	bOk = true;
	return Summary;
}

void FMCGCityBuilder::FetchAndBuild(double Lat, double Lon, double RadiusM, bool bFillBuildings, TFunction<void(bool, const FString&)> OnDone)
{
	FMCGOsmFetch::FetchCircle(Lat, Lon, RadiusM, [Lat, Lon, bFillBuildings, OnDone](bool bOk, const FString& PathOrError)
	{
		if (!bOk) { OnDone(false, PathOrError); return; }
		bool bBuilt = false;
		const FString Msg = BuildFromFile(PathOrError, Lat, Lon, bBuilt, bFillBuildings);
		OnDone(bBuilt, Msg);
	});
}
