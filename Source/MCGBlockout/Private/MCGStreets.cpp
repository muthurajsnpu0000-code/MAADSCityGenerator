// Street rules: keep buildings off road corridors, mark main-road frontage (shops), place street lights and signals.
#include "MCGCityBlockout.h"
#include "MCGOsm.h"
#include "MCGStreetGrid.h"

DEFINE_LOG_CATEGORY_STATIC(LogMCGStreets, Log, All);

bool FMCGBlockoutRoad::IsMainRoad() const
{
	const FString K = Kind.ToString();
	return K == TEXT("trunk") || K == TEXT("primary") || K == TEXT("secondary") || K == TEXT("tertiary") || K == TEXT("motorway");
}

FString AMCGCityBlockout::LayoutStreets(const FMCGOsmData* Data)
{
	using namespace MCGStreets;
	FSegGrid Grid;
	Grid.Build(Roads);

	// 1) Nothing stands on a road, kerb or footpath: nudge buildings back off the corridor, drop the ones sitting in it.
	int32 Moved = 0, Dropped = 0;
	for (int32 i = Buildings.Num() - 1; i >= 0; --i)
	{
		FMCGBlockoutBuilding& B = Buildings[i];
		if (B.bLocked || B.Footprint.Num() < 3) continue;
		FVector2D Away;
		if (Grid.Intrusion(B.Centroid(), Away) > 0.f) { Buildings.RemoveAtSwap(i); ++Dropped; continue; }

		FVector2D Total = FVector2D::ZeroVector;
		bool bClear = false;
		for (int32 Iter = 0; Iter < 4; ++Iter)
		{
			float Worst = 0.f; FVector2D Dir = FVector2D::ZeroVector;
			for (const FVector2D& P : Samples(B))
			{
				FVector2D A;
				const float In = Grid.Intrusion(P, A);
				if (In > Worst) { Worst = In; Dir = A; }
			}
			if (Worst <= 0.f) { bClear = true; break; }
			const FVector2D Step = Dir * (Worst + 30.f);
			for (FVector2D& P : B.Footprint) P += Step;
			Total += Step;
		}
		if (!bClear || Total.Size() > 800.f)
		{
			Buildings.RemoveAtSwap(i); ++Dropped; // a real building would not stand there; the road data wins
			continue;
		}
		if (!Total.IsNearlyZero()) ++Moved;
	}

	// 2) Shops: anything within 12 m of a main road kerb, or holding a mapped shop, gets a shop ground floor.
	FMCGGeoOrigin O{ OriginLat, OriginLon };
	TArray<FVector2D> ShopPoints;
	TArray<TPair<FVector2D, bool>> MapLamps; // location, is signal
	if (Data)
	{
		for (const TPair<int64, TMap<FString, FString>>& N : Data->NodeTags)
		{
			const FVector2D* LL = Data->Nodes.Find(N.Key);
			if (!LL) continue;
			const FVector2D P = O.ToLocal(LL->Y, LL->X);
			if (N.Value.Contains(TEXT("shop"))) ShopPoints.Add(P);
			if (const FString* Hw = N.Value.Find(TEXT("highway")))
			{
				if (*Hw == TEXT("street_lamp")) MapLamps.Emplace(P, false);
				else if (*Hw == TEXT("traffic_signals")) MapLamps.Emplace(P, true);
			}
		}
	}
	const float BCell = 5000.f;
	TMap<FIntPoint, TArray<int32>> BGrid;
	for (int32 i = 0; i < Buildings.Num(); ++i)
	{
		FBox2D Bx(Buildings[i].Footprint);
		for (int32 x = FMath::FloorToInt(Bx.Min.X / BCell); x <= FMath::FloorToInt(Bx.Max.X / BCell); ++x)
			for (int32 y = FMath::FloorToInt(Bx.Min.Y / BCell); y <= FMath::FloorToInt(Bx.Max.Y / BCell); ++y) BGrid.FindOrAdd(FIntPoint(x, y)).Add(i);
	}
	int32 Frontage = 0;
	for (FMCGBlockoutBuilding& B : Buildings)
	{
		B.bMainRoadFrontage = false;
		for (const FVector2D& P : B.Footprint) if (Grid.MainRoadKerbDistance(P) < 1200.f) { B.bMainRoadFrontage = true; break; }
		if (!B.bMainRoadFrontage)
		{
			for (const FVector2D& S : ShopPoints)
			{
				const TArray<FVector2D>& F = B.Footprint;
				bool bIn = false;
				for (int32 a = 0, b = F.Num() - 1; a < F.Num(); b = a++)
					if (((F[a].Y > S.Y) != (F[b].Y > S.Y)) && (S.X < (F[b].X - F[a].X) * (S.Y - F[a].Y) / (F[b].Y - F[a].Y) + F[a].X)) bIn = !bIn;
				if (bIn) { B.bMainRoadFrontage = true; break; }
			}
		}
		if (B.bMainRoadFrontage)
		{
			++Frontage;
			if (!B.bLocked && B.Zone == TEXT("Residential")) B.Zone = TEXT("Commercial"); // shops below, homes or offices above
		}
	}

	// 3) Street lights and signals.
	StreetProps.Reset();
	auto Blocked = [&](const FVector2D& P, int32 OwnRoad)
	{
		FVector2D A;
		return Grid.Intrusion(P, A, OwnRoad, true) > -50.f || InsideAnyFootprint(P, Buildings, BGrid, BCell);
	};
	for (const TPair<FVector2D, bool>& L : MapLamps)
	{
		FMCGStreetProp P; P.Kind = L.Value ? FName(TEXT("Signal")) : FName(TEXT("StreetLight")); P.Location = L.Key; P.bFromMap = true;
		// Point the arm at the nearest road.
		FVector2D A; Grid.Intrusion(L.Key, A);
		P.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-A.Y, -A.X));
		StreetProps.Add(P);
	}
	auto NearMapLamp = [&](const FVector2D& P)
	{
		for (const TPair<FVector2D, bool>& L : MapLamps) if (!L.Value && FVector2D::DistSquared(L.Key, P) < 1500.f * 1500.f) return true;
		return false;
	};

	for (int32 r = 0; r < Roads.Num(); ++r)
	{
		const FMCGBlockoutRoad& R = Roads[r];
		const FString K = R.Kind.ToString();
		if (K == TEXT("service") || K.EndsWith(TEXT("_link"))) continue;
		const bool bMedianLights = R.MedianCm > 0.f;
		const float Spacing = bMedianLights ? 3500.f : (R.IsMainRoad() ? 3000.f : 3500.f);
		const bool bBothSides = !bMedianLights && R.IsMainRoad() && R.WidthCm >= 900.f;
		float Carry = Spacing * 0.5f;
		int32 Count = 0;
		for (int32 s = 0; s + 1 < R.Points.Num(); ++s)
		{
			const FVector2D A = R.Points[s], C = R.Points[s + 1];
			const float Len = FVector2D::Distance(A, C);
			const FVector2D Dir = (C - A).GetSafeNormal(), Side(-Dir.Y, Dir.X);
			float d = Carry;
			for (; d < Len; d += Spacing, ++Count)
			{
				const FVector2D Mid = A + Dir * d;
				if (bMedianLights)
				{
					FMCGStreetProp P; P.Kind = TEXT("StreetLightDual"); P.Location = Mid;
					P.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Side.Y, Side.X));
					if (!Blocked(Mid, r) && !NearMapLamp(Mid)) StreetProps.Add(P);
					continue;
				}
				// Footpath light 60 cm behind the kerb; one side on smaller roads (left, as traffic keeps left), staggered both sides on main roads.
				const float Off = R.WidthCm * 0.5f + FMath::Min(60.f, FMath::Max(R.FootpathCm * 0.3f, 40.f));
				{
					const float Sign = (bBothSides && Count % 2 == 1) ? -1.f : 1.f; // main roads: staggered, alternating sides
					const FVector2D Pos = Mid + Side * (Off * Sign);
					if (Blocked(Pos, r) || NearMapLamp(Pos)) continue;
					FMCGStreetProp P; P.Kind = TEXT("StreetLight"); P.Location = Pos;
					const FVector2D In = -Side * Sign;
					P.Yaw = FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X));
					StreetProps.Add(P);
				}
			}
			Carry = d - Len;
		}
	}

	// Signals at junctions of two main roads (where the map has none nearby): one pole on the near-left corner of each approach.
	TMap<int64, TArray<TPair<int32, int32>>> NodeUse; // node -> (road, point index)
	for (int32 r = 0; r < Roads.Num(); ++r) for (int32 i = 0; i < Roads[r].NodeIds.Num(); ++i) NodeUse.FindOrAdd(Roads[r].NodeIds[i]).Emplace(r, i);
	int32 Junctions = 0;
	for (const TPair<int64, TArray<TPair<int32, int32>>>& N : NodeUse)
	{
		TSet<int32> MainRoads;
		for (const TPair<int32, int32>& U : N.Value) if (Roads[U.Key].IsMainRoad()) MainRoads.Add(U.Key);
		if (MainRoads.Num() < 2) continue;
		const FVector2D J = Roads[N.Value[0].Key].Points[N.Value[0].Value];
		bool bMapped = false;
		for (const TPair<FVector2D, bool>& L : MapLamps) if (L.Value && FVector2D::DistSquared(L.Key, J) < 3000.f * 3000.f) { bMapped = true; break; }
		if (bMapped) continue;
		++Junctions;
		for (const TPair<int32, int32>& U : N.Value)
		{
			const FMCGBlockoutRoad& R = Roads[U.Key];
			if (!R.IsMainRoad()) continue;
			for (int32 Step : { -1, 1 })
			{
				const int32 Other = U.Value + Step;
				if (!R.Points.IsValidIndex(Other)) continue;
				const FVector2D Out = (R.Points[Other] - J).GetSafeNormal(); // along the approach, away from the junction
				const FVector2D Left(Out.Y, -Out.X); // traffic arriving travels -Out; its left side
				const FVector2D Pos = J + Out * (R.WidthCm * 0.5f + 600.f) + Left * (R.WidthCm * 0.5f + 50.f);
				FMCGStreetProp P; P.Kind = TEXT("Signal"); P.Location = Pos;
				P.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)); // heads face the approaching traffic
				if (!InsideAnyFootprint(Pos, Buildings, BGrid, BCell)) StreetProps.Add(P);
			}
		}
	}

	const FString Summary = FString::Printf(TEXT("%d buildings moved off roads, %d removed from road space, %d on main-road frontage (shops), %d street props (%d junction signals)"),
		Moved, Dropped, Frontage, StreetProps.Num(), Junctions);
	UE_LOG(LogMCGStreets, Display, TEXT("MCG streets: %s"), *Summary);
	return Summary;
}
