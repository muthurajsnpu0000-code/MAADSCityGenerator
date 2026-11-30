#include "MCGCityBlockout.h"
#include "MCGOsm.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Algo/Reverse.h"
#include "MCGStreetGrid.h"

DEFINE_LOG_CATEGORY_STATIC(LogMCGBlockout, Log, All);

// ---------------- Geometry helpers ----------------

namespace MCGGeom
{
	double SignedArea(const TArray<FVector2D>& P)
	{
		double A = 0;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++) A += (P[j].X * P[i].Y - P[i].X * P[j].Y);
		return A * 0.5;
	}

	bool PointInPolygon(const FVector2D& Q, const TArray<FVector2D>& P)
	{
		bool bIn = false;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
		{
			if (((P[i].Y > Q.Y) != (P[j].Y > Q.Y)) && (Q.X < (P[j].X - P[i].X) * (Q.Y - P[i].Y) / (P[j].Y - P[i].Y) + P[i].X)) bIn = !bIn;
		}
		return bIn;
	}

	/** Ear clipping for simple polygons (counter-clockwise). Falls back to a fan if it gets stuck. */
	void Triangulate(const TArray<FVector2D>& P, TArray<int32>& Out)
	{
		TArray<int32> Idx;
		for (int32 i = 0; i < P.Num(); ++i) Idx.Add(i);
		int32 Guard = 0;
		while (Idx.Num() > 3 && Guard++ < 10000)
		{
			bool bClipped = false;
			for (int32 i = 0; i < Idx.Num(); ++i)
			{
				const int32 A = Idx[(i + Idx.Num() - 1) % Idx.Num()], B = Idx[i], C = Idx[(i + 1) % Idx.Num()];
				const double Cross = (P[B] - P[A]) ^ (P[C] - P[B]);
				if (Cross <= 0) continue; // reflex
				bool bInside = false;
				for (int32 k : Idx)
				{
					if (k == A || k == B || k == C) continue;
					const double d1 = (P[B] - P[A]) ^ (P[k] - P[A]), d2 = (P[C] - P[B]) ^ (P[k] - P[B]), d3 = (P[A] - P[C]) ^ (P[k] - P[C]);
					if (d1 > 0 && d2 > 0 && d3 > 0) { bInside = true; break; }
				}
				if (bInside) continue;
				Out.Append({ A, B, C });
				Idx.RemoveAt(i);
				bClipped = true;
				break;
			}
			if (!bClipped) break;
		}
		if (Idx.Num() == 3) Out.Append({ Idx[0], Idx[1], Idx[2] });
		else for (int32 i = 1; i + 1 < Idx.Num(); ++i) Out.Append({ Idx[0], Idx[i], Idx[i + 1] });
	}

	/** Simple mesh buffer. Every triangle is emitted on both sides, so winding never makes faces disappear. */
	struct FBuf
	{
		TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> C;

		void Tri(const FVector& A, const FVector& B, const FVector& Cc, const FLinearColor& Col)
		{
			FVector Nrm = FVector::CrossProduct(B - A, Cc - A).GetSafeNormal();
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const int32 Base = V.Num();
				V.Append({ A, Side ? Cc : B, Side ? B : Cc });
				const FVector Nn = Side ? -Nrm : Nrm;
				N.Append({ Nn, Nn, Nn });
				UV.Append({ FVector2D(A.X, A.Y) / 400.0, FVector2D(B.X, B.Y) / 400.0, FVector2D(Cc.X, Cc.Y) / 400.0 });
				C.Append({ Col, Col, Col });
				T.Append({ Base, Base + 1, Base + 2 });
			}
		}
		void Quad(const FVector& A, const FVector& B, const FVector& Cc, const FVector& D, const FLinearColor& Col) { Tri(A, B, Cc, Col); Tri(A, Cc, D, Col); }
	};
}

// ---------------- Data ----------------

FVector2D FMCGBlockoutBuilding::Centroid() const
{
	FVector2D S = FVector2D::ZeroVector;
	for (const FVector2D& P : Footprint) S += P;
	return Footprint.Num() ? S / Footprint.Num() : S;
}

float FMCGBlockoutBuilding::AreaCm2() const
{
	return FMath::Abs(MCGGeom::SignedArea(Footprint));
}

FLinearColor AMCGCityBlockout::ZoneColor(FName Zone)
{
	if (Zone == TEXT("Commercial")) return FLinearColor(0.35f, 0.55f, 0.95f);
	if (Zone == TEXT("Corporate")) return FLinearColor(0.55f, 0.5f, 0.85f);
	if (Zone == TEXT("Industrial")) return FLinearColor(0.75f, 0.5f, 0.35f);
	if (Zone == TEXT("Public")) return FLinearColor(0.85f, 0.35f, 0.4f);
	if (Zone == TEXT("Religious")) return FLinearColor(0.95f, 0.75f, 0.2f);
	return FLinearColor(0.88f, 0.8f, 0.62f); // Residential
}

AMCGCityBlockout::AMCGCityBlockout()
{
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

namespace
{
	FName ZoneFromTags(const FString& Building, const FString& Amenity)
	{
		static const TSet<FString> Commercial = { TEXT("commercial"), TEXT("retail"), TEXT("shop"), TEXT("supermarket"), TEXT("hotel"), TEXT("kiosk") };
		static const TSet<FString> Corporate = { TEXT("office"), TEXT("government") };
		static const TSet<FString> Industrial = { TEXT("industrial"), TEXT("warehouse"), TEXT("factory"), TEXT("shed"), TEXT("garage"), TEXT("garages") };
		static const TSet<FString> Public = { TEXT("school"), TEXT("hospital"), TEXT("university"), TEXT("college"), TEXT("public"), TEXT("civic"), TEXT("train_station"), TEXT("transportation") };
		static const TSet<FString> Religious = { TEXT("temple"), TEXT("church"), TEXT("mosque"), TEXT("religious"), TEXT("place_of_worship") };
		if (Commercial.Contains(Building)) return TEXT("Commercial");
		if (Corporate.Contains(Building)) return TEXT("Corporate");
		if (Industrial.Contains(Building)) return TEXT("Industrial");
		if (Public.Contains(Building) || Public.Contains(Amenity)) return TEXT("Public");
		if (Religious.Contains(Building) || Religious.Contains(Amenity)) return TEXT("Religious");
		return NAME_None;
	}

	/**
	 * Real cross-section of a road from its OSM tags (Indian urban defaults where tags are missing):
	 * lanes x lane width, a raised median on wide two-way main roads, footpaths by road class.
	 * Returns false for ways that are not drawn (footways, paths, steps, tracks).
	 */
	bool RoadProfile(const FMCGOsmWay& W, const FString& K, FMCGBlockoutRoad& R)
	{
		const bool bLink = K.EndsWith(TEXT("_link"));
		const FString Base = bLink ? K.LeftChop(5) : K;
		int32 DefLanes = 2; float LaneW = 300.f, Foot = 150.f;
		// Clear hierarchy: main roads ~24 m (6 lanes + median), sub roads ~15 m (4 lanes + median), link roads 7 m, streets 5.5 m.
		if (Base == TEXT("motorway") || Base == TEXT("trunk")) { DefLanes = 6; LaneW = 350.f; Foot = 350.f; }
		else if (Base == TEXT("primary")) { DefLanes = 6; LaneW = 350.f; Foot = 350.f; }
		else if (Base == TEXT("secondary")) { DefLanes = 4; LaneW = 325.f; Foot = 250.f; }
		else if (Base == TEXT("tertiary")) { DefLanes = 2; LaneW = 350.f; Foot = 200.f; }
		else if (Base == TEXT("residential") || Base == TEXT("unclassified")) { DefLanes = 2; LaneW = 275.f; Foot = 120.f; }
		else if (Base == TEXT("living_street")) { DefLanes = 1; LaneW = 400.f; Foot = 0.f; }
		else if (Base == TEXT("service")) { DefLanes = 1; LaneW = 400.f; Foot = 0.f; }
		else return false;
		if (bLink) { DefLanes = 1; Foot = 0.f; }

		const FString* Ow = W.Tag(TEXT("oneway"));
		R.bOneWay = Ow && (*Ow == TEXT("yes") || *Ow == TEXT("-1") || *Ow == TEXT("1"));
		R.Lanes = DefLanes;
		if (R.bOneWay && DefLanes >= 4) R.Lanes = DefLanes / 2; // a dual carriageway mapped as two one-way ways
		if (const FString* L = W.Tag(TEXT("lanes")))
		{
			const int32 Tagged = FMath::Clamp(FCString::Atoi(**L), 1, 8);
			// Bengaluru main roads are often under-tagged; never narrower than the class default.
			const bool bMainClass = Base == TEXT("primary") || Base == TEXT("trunk") || Base == TEXT("secondary") || Base == TEXT("motorway");
			R.Lanes = bMainClass ? FMath::Max(Tagged, R.Lanes) : Tagged;
		} // a dual carriageway mapped as two one-way ways
		float Carriage = R.Lanes * LaneW;
		if (const FString* Wd = W.Tag(TEXT("width"))) { const float M = FCString::Atof(**Wd); if (M > 2.f && M < 60.f) Carriage = M * 100.f; }

		const bool bMain = Base == TEXT("trunk") || Base == TEXT("primary") || Base == TEXT("secondary") || Base == TEXT("motorway");
		R.MedianCm = (!R.bOneWay && !bLink && bMain && R.Lanes >= 4) ? (R.Lanes >= 6 ? 200.f : 150.f) : 0.f;
		R.WidthCm = Carriage + R.MedianCm;

		R.FootpathCm = Foot;
		if (const FString* S = W.Tag(TEXT("sidewalk"))) { if (*S == TEXT("no") || *S == TEXT("none") || *S == TEXT("separate")) R.FootpathCm = 0.f; }
		return true;
	}
}

FString AMCGCityBlockout::BuildFromOsm(const FMCGOsmData& Data, double InLat, double InLon, const FString& SourceLabel)
{
	Modify();
	OriginLat = InLat;
	OriginLon = InLon;
	Source = SourceLabel;
	FMCGGeoOrigin O{ InLat, InLon };

	auto ToPoints = [&](const FMCGOsmWay& W, TArray<FVector2D>& Out)
	{
		Out.Reset();
		for (int64 Id : W.NodeIds)
		{
			if (const FVector2D* LL = Data.Nodes.Find(Id)) Out.Add(O.ToLocal(LL->Y, LL->X));
		}
		return Out.Num() >= 2;
	};

	// Landuse zones first, to classify buildings without their own type.
	TArray<TPair<FName, TArray<FVector2D>>> Zones;
	for (const FMCGOsmWay& W : Data.Ways)
	{
		const FString* L = W.Tag(TEXT("landuse"));
		if (!L || !W.IsClosed()) continue;
		FName Z = *L == TEXT("residential") ? FName(TEXT("Residential")) : (*L == TEXT("commercial") || *L == TEXT("retail")) ? FName(TEXT("Commercial"))
			: *L == TEXT("industrial") ? FName(TEXT("Industrial")) : NAME_None;
		if (Z.IsNone()) continue;
		TArray<FVector2D> P;
		if (ToPoints(W, P)) Zones.Emplace(Z, MoveTemp(P));
	}

	// Keep locked (hand-edited / replaced) buildings exactly as they are.
	TMap<FString, FMCGBlockoutBuilding> Locked;
	for (const FMCGBlockoutBuilding& B : Buildings) if (B.bLocked) Locked.Add(B.StableId, B);
	Buildings.Reset();
	Roads.Reset();

	for (const FMCGOsmWay& W : Data.Ways)
	{
		if (const FString* BTag = W.Tag(TEXT("building")))
		{
			if (!W.IsClosed()) continue;
			FMCGBlockoutBuilding B;
			B.StableId = FString::Printf(TEXT("OSM-W%lld"), W.Id);
			if (const FMCGBlockoutBuilding* L = Locked.Find(B.StableId)) { Buildings.Add(*L); Locked.Remove(B.StableId); continue; }
			ToPoints(W, B.Footprint);
			B.Footprint.Pop(); // closing node repeats the first
			if (B.Footprint.Num() < 3 || B.AreaCm2() < 4.f * 10000.f) continue; // ignore slivers under 4 m2
			if (MCGGeom::SignedArea(B.Footprint) < 0) Algo::Reverse(B.Footprint);
			B.OsmType = *BTag;

			const FString Amenity = W.Tag(TEXT("amenity")) ? *W.Tag(TEXT("amenity")) : FString();
			B.Zone = ZoneFromTags(*BTag, Amenity);
			if (B.Zone.IsNone())
			{
				const FVector2D C = B.Centroid();
				for (const TPair<FName, TArray<FVector2D>>& Z : Zones) if (MCGGeom::PointInPolygon(C, Z.Value)) { B.Zone = Z.Key; break; }
			}
			if (B.Zone.IsNone()) B.Zone = TEXT("Residential");

			// Height: explicit height, else levels, else a typical value for the type.
			if (const FString* H = W.Tag(TEXT("height"))) B.HeightCm = FCString::Atof(**H) * 100.f;
			if (const FString* Lv = W.Tag(TEXT("building:levels"))) B.Levels = FMath::Max(1, FCString::Atoi(**Lv));
			else B.Levels = (*BTag == TEXT("apartments")) ? 4 : (B.Zone == TEXT("Commercial") ? 3 : (B.Zone == TEXT("Corporate") ? 6 : 2));
			if (B.HeightCm <= 100.f || !W.Tag(TEXT("height"))) B.HeightCm = B.Levels * 320.f;
			Buildings.Add(MoveTemp(B));
		}
		else if (const FString* HTag = W.Tag(TEXT("highway")))
		{
			FMCGBlockoutRoad R;
			if (!RoadProfile(W, *HTag, R)) continue;
			R.StableId = FString::Printf(TEXT("OSM-W%lld"), W.Id);
			R.Kind = FName(**HTag);
			R.Points.Reset();
			for (int64 Id : W.NodeIds)
			{
				if (const FVector2D* LL = Data.Nodes.Find(Id)) { R.Points.Add(O.ToLocal(LL->Y, LL->X)); R.NodeIds.Add(Id); }
			}
			if (R.Points.Num() >= 2) Roads.Add(MoveTemp(R));
		}
	}
	for (TPair<FString, FMCGBlockoutBuilding>& L : Locked) Buildings.Add(L.Value); // locked entries no longer in the data stay too

	const FString Streets = LayoutStreets(&Data);
	RebuildMeshes();
	const FString Summary = FString::Printf(TEXT("%d buildings, %d roads from %s; %s"), Buildings.Num(), Roads.Num(), *SourceLabel, *Streets);
	UE_LOG(LogMCGBlockout, Display, TEXT("MCG blockout: %s"), *Summary);
	return Summary;
}

void AMCGCityBlockout::RebuildMeshes()
{
	for (UProceduralMeshComponent* C : Chunks) if (C) C->DestroyComponent();
	Chunks.Reset();

	TMap<FIntPoint, MCGGeom::FBuf> Bufs;
	auto Cell = [this](const FVector2D& P) { return FIntPoint(FMath::FloorToInt(P.X / ChunkSizeCm), FMath::FloorToInt(P.Y / ChunkSizeCm)); };

	FBox2D Bounds(ForceInit);
	for (const FMCGBlockoutBuilding& B : Buildings)
	{
		if (!B.ReplacedWithAssetId.IsEmpty()) continue; // replaced by a real building: no greybox mass
		MCGGeom::FBuf& Buf = Bufs.FindOrAdd(Cell(B.Centroid()));
		const FLinearColor Col = ZoneColor(B.Zone);
		const TArray<FVector2D>& P = B.Footprint;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			const FVector2D& A = P[i];
			const FVector2D& C = P[(i + 1) % P.Num()];
			Bounds += A;
			Buf.Quad(FVector(A, 0), FVector(C, 0), FVector(C, B.HeightCm), FVector(A, B.HeightCm), Col * 0.85f);
		}
		TArray<int32> Tris;
		MCGGeom::Triangulate(P, Tris);
		for (int32 t = 0; t + 2 < Tris.Num(); t += 3)
		{
			Buf.Tri(FVector(P[Tris[t]], B.HeightCm), FVector(P[Tris[t + 1]], B.HeightCm), FVector(P[Tris[t + 2]], B.HeightCm), Col);
		}
	}

	// Roads as real cross-sections: asphalt, lane markings, kerbs, footpaths, raised median, plus street lights and signals.
	MCGStreets::FSegGrid Grid;
	Grid.Build(Roads);
	const FLinearColor Asphalt(0.045f, 0.045f, 0.05f), Marking(0.85f, 0.85f, 0.82f), Paver(0.42f, 0.34f, 0.30f),
		KerbW(0.80f, 0.80f, 0.78f), KerbB(0.04f, 0.04f, 0.04f), KerbY(0.85f, 0.65f, 0.05f), Concrete(0.45f, 0.45f, 0.43f), Green(0.10f, 0.22f, 0.08f),
		Pole(0.30f, 0.31f, 0.33f), Lamp(1.0f, 0.95f, 0.80f);
	const float ZRoad = 3.f, ZFoot = 15.f, ZMedian = 22.f, Piece = 200.f;

	auto Strip = [](MCGGeom::FBuf& Buf, const FVector2D& A, const FVector2D& C, const FVector2D& Side, float From, float To, float Z, const FLinearColor& Col)
	{
		Buf.Quad(FVector(A + Side * From, Z), FVector(C + Side * From, Z), FVector(C + Side * To, Z), FVector(A + Side * To, Z), Col);
	};
	auto Wall = [](MCGGeom::FBuf& Buf, const FVector2D& A, const FVector2D& C, float Z0, float Z1, const FLinearColor& Col)
	{
		Buf.Quad(FVector(A, Z0), FVector(C, Z0), FVector(C, Z1), FVector(A, Z1), Col);
	};

	for (int32 r = 0; r < Roads.Num(); ++r)
	{
		const FMCGBlockoutRoad& R = Roads[r];
		const float Half = R.WidthCm * 0.5f;
		const FString RK = R.Kind.ToString();
		const bool bStreet = RK == TEXT("residential") || RK == TEXT("unclassified") || RK == TEXT("living_street") || RK == TEXT("service");
		const FLinearColor Surface = bStreet ? FLinearColor(0.11f, 0.105f, 0.10f) : (R.IsMainRoad() && R.MedianCm > 0.f ? FLinearColor(0.03f, 0.03f, 0.035f) : Asphalt);
		const float LaneW = (R.WidthCm - R.MedianCm) / FMath::Max(R.Lanes, 1);
		for (int32 i = 0; i + 1 < R.Points.Num(); ++i)
		{
			const FVector2D A0 = R.Points[i], C0 = R.Points[i + 1];
			const float Len = FVector2D::Distance(A0, C0);
			if (Len < 1.f) continue;
			const FVector2D Dir = (C0 - A0) / Len, Side(-Dir.Y, Dir.X);
			Bounds += A0; Bounds += C0;

			// Carriageway, slightly longer than the segment so joints have no gaps.
			{
				MCGGeom::FBuf& Buf = Bufs.FindOrAdd(Cell((A0 + C0) * 0.5f));
				const FVector2D Ext = Dir * FMath::Min(Half, 400.f);
				Strip(Buf, A0 - Ext, C0 + Ext, Side, -Half, Half, ZRoad, Surface);
			}

			// Everything else is laid in 2 m pieces so junctions can be kept clear of kerbs, paths and paint.
			const int32 N = FMath::Max(1, FMath::CeilToInt(Len / Piece));
			for (int32 k = 0; k < N; ++k)
			{
				const FVector2D A = A0 + Dir * (Len * k / N), C = A0 + Dir * (Len * (k + 1) / N), M = (A + C) * 0.5f;
				MCGGeom::FBuf& Buf = Bufs.FindOrAdd(Cell(M));
				FVector2D Tmp;
				const bool bInJunction = Grid.Intrusion(M, Tmp, r, true) > -100.f; // inside or right next to another carriageway
				if (bInJunction) continue;
				const bool bDash = (k % 3) == 0; // 2 m paint, 4 m gap

				// Lane markings.
				if (bStreet) {} // streets: plain worn surface, no paint
				else if (R.MedianCm <= 0.f)
				{
					for (int32 l = 1; l < R.Lanes; ++l)
					{
						const float Off = -Half + LaneW * l;
						const bool bCentre = !R.bOneWay && l * 2 == R.Lanes;
						if (bCentre || bDash) Strip(Buf, A, C, Side, Off - 6.f, Off + 6.f, ZRoad + 1.f, Marking);
					}
				}
				else
				{
					const int32 PerSide = FMath::Max(1, R.Lanes / 2);
					for (int32 l = 1; l < PerSide; ++l)
					{
						if (!bDash) continue;
						const float Off = R.MedianCm * 0.5f + LaneW * l;
						Strip(Buf, A, C, Side, Off - 6.f, Off + 6.f, ZRoad + 1.f, Marking);
						Strip(Buf, A, C, Side, -Off - 6.f, -Off + 6.f, ZRoad + 1.f, Marking);
					}
					// Raised median with painted kerbs and planting.
					const float Hm = R.MedianCm * 0.5f;
					const FLinearColor Paint = (k % 2) ? KerbY : KerbB;
					Strip(Buf, A, C, Side, -Hm, -Hm + 20.f, ZMedian, Paint);
					Strip(Buf, A, C, Side, Hm - 20.f, Hm, ZMedian, Paint);
					Strip(Buf, A, C, Side, -Hm + 20.f, Hm - 20.f, ZMedian - 2.f, Green);
					Wall(Buf, A + Side * -Hm, C + Side * -Hm, ZRoad, ZMedian, Paint);
					Wall(Buf, A + Side * Hm, C + Side * Hm, ZRoad, ZMedian, Paint);
				}
				// Edge lines on main roads.
				if (R.IsMainRoad())
				{
					Strip(Buf, A, C, Side, -Half + 30.f, -Half + 42.f, ZRoad + 1.f, Marking);
					Strip(Buf, A, C, Side, Half - 42.f, Half - 30.f, ZRoad + 1.f, Marking);
				}

				// Kerbs (black/white blocks) and footpaths both sides, kept off other roads.
				if (R.FootpathCm > 0.f)
				{
					for (float Sgn : { -1.f, 1.f })
					{
						const FVector2D Kerb = M + Side * Sgn * (Half + R.FootpathCm * 0.5f);
						if (Grid.Intrusion(Kerb, Tmp, r, true) > -50.f) continue;
						const FLinearColor KCol = (k % 2) ? KerbW : KerbB;
						const float In = Sgn * Half, KOut = Sgn * (Half + 18.f), Out = Sgn * (Half + R.FootpathCm);
						Strip(Buf, A, C, Side, FMath::Min(In, KOut), FMath::Max(In, KOut), ZFoot + 3.f, KCol);
						Wall(Buf, A + Side * In, C + Side * In, ZRoad, ZFoot + 3.f, KCol);
						Strip(Buf, A, C, Side, FMath::Min(KOut, Out), FMath::Max(KOut, Out), ZFoot, Paver);
						Wall(Buf, A + Side * Out, C + Side * Out, 0.f, ZFoot, Paver);
					}
				}
			}
		}
	}

	// Street lights and signals (simple shapes until the street-prop kit replaces them).
	auto Box = [](MCGGeom::FBuf& Buf, const FVector& Ctr, const FVector& Ext, const FRotator& Rot, const FLinearColor& Col)
	{
		FVector P[8];
		for (int32 i = 0; i < 8; ++i) P[i] = Ctr + Rot.RotateVector(FVector((i & 1) ? Ext.X : -Ext.X, (i & 2) ? Ext.Y : -Ext.Y, (i & 4) ? Ext.Z : -Ext.Z));
		Buf.Quad(P[0], P[1], P[3], P[2], Col); Buf.Quad(P[4], P[5], P[7], P[6], Col);
		Buf.Quad(P[0], P[1], P[5], P[4], Col); Buf.Quad(P[2], P[3], P[7], P[6], Col);
		Buf.Quad(P[0], P[2], P[6], P[4], Col); Buf.Quad(P[1], P[3], P[7], P[5], Col);
	};
	for (const FMCGStreetProp& S : StreetProps)
	{
		MCGGeom::FBuf& Buf = Bufs.FindOrAdd(Cell(S.Location));
		const FRotator Rot(0.f, S.Yaw, 0.f);
		const FVector Base(S.Location, ZFoot);
		if (S.Kind == TEXT("Signal"))
		{
			Box(Buf, Base + FVector(0, 0, 225), FVector(8, 8, 225), Rot, Pole);
			const FVector Head = Base + FVector(0, 0, 400) + Rot.RotateVector(FVector(12, 0, 0));
			Box(Buf, Head, FVector(10, 16, 45), Rot, KerbB);
			Box(Buf, Head + Rot.RotateVector(FVector(11, 0, 28)), FVector(2, 9, 9), Rot, FLinearColor(0.9f, 0.05f, 0.02f));
			Box(Buf, Head + Rot.RotateVector(FVector(11, 0, 0)), FVector(2, 9, 9), Rot, FLinearColor(0.95f, 0.6f, 0.0f));
			Box(Buf, Head + Rot.RotateVector(FVector(11, 0, -28)), FVector(2, 9, 9), Rot, FLinearColor(0.05f, 0.8f, 0.2f));
			continue;
		}
		const bool bDual = S.Kind == TEXT("StreetLightDual");
		const FVector Foot = bDual ? FVector(S.Location, ZMedian) : Base;
		Box(Buf, Foot + FVector(0, 0, 450), FVector(9, 9, 450), Rot, Pole);
		for (float Sgn : bDual ? TArray<float>{ 1.f, -1.f } : TArray<float>{ 1.f })
		{
			const FVector Arm = Foot + FVector(0, 0, 880) + Rot.RotateVector(FVector(90.f * Sgn, 0, 0));
			Box(Buf, Arm, FVector(90, 4, 4), Rot, Pole);
			Box(Buf, Foot + FVector(0, 0, 872) + Rot.RotateVector(FVector(170.f * Sgn, 0, 0)), FVector(30, 12, 6), Rot, Lamp);
		}
	}
	if (Bounds.bIsValid)
	{
		const FVector2D Min = Bounds.Min - FVector2D(5000), Max = Bounds.Max + FVector2D(5000);
		MCGGeom::FBuf& Ground = Bufs.FindOrAdd(FIntPoint(INT32_MAX, INT32_MAX));
		Ground.Quad(FVector(Min.X, Min.Y, -2), FVector(Max.X, Min.Y, -2), FVector(Max.X, Max.Y, -2), FVector(Min.X, Max.Y, -2), FLinearColor(0.3f, 0.36f, 0.26f));
	}

	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"));
	for (TPair<FIntPoint, MCGGeom::FBuf>& KV : Bufs)
	{
		UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(this);
		PMC->SetupAttachment(Root);
		PMC->RegisterComponent();
		AddInstanceComponent(PMC);
		PMC->CreateMeshSection_LinearColor(0, KV.Value.V, KV.Value.T, KV.Value.N, KV.Value.UV, KV.Value.C, TArray<FProcMeshTangent>(), true);
		if (Mat) PMC->SetMaterial(0, Mat);
		Chunks.Add(PMC);
	}
}
