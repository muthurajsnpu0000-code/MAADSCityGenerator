#pragma once
// Spatial helpers shared by street layout and street mesh building.
#include "MCGCityBlockout.h"

namespace MCGStreets
{
	struct FSegRef { int32 Road; int32 Seg; };

	/** Uniform grid over road segments so "which roads are near this point" is cheap for big cities. */
	struct FSegGrid
	{
		const TArray<FMCGBlockoutRoad>* Roads = nullptr;
		float Cell = 5000.f;
		TMap<FIntPoint, TArray<FSegRef>> Cells;

		FIntPoint Key(const FVector2D& P) const { return FIntPoint(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell)); }

		void Build(const TArray<FMCGBlockoutRoad>& InRoads)
		{
			Roads = &InRoads;
			for (int32 r = 0; r < InRoads.Num(); ++r)
			{
				const FMCGBlockoutRoad& R = InRoads[r];
				const float Pad = R.CorridorHalfCm();
				for (int32 s = 0; s + 1 < R.Points.Num(); ++s)
				{
					FBox2D B(ForceInit);
					B += R.Points[s]; B += R.Points[s + 1];
					const FIntPoint A = Key(B.Min - FVector2D(Pad)), Z = Key(B.Max + FVector2D(Pad));
					for (int32 x = A.X; x <= Z.X; ++x) for (int32 y = A.Y; y <= Z.Y; ++y) Cells.FindOrAdd(FIntPoint(x, y)).Add({ r, s });
				}
			}
		}

		static FVector2D Closest(const FVector2D& P, const FVector2D& A, const FVector2D& B)
		{
			const FVector2D AB = B - A;
			const float T = FMath::Clamp(((P - A) | AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
			return A + AB * T;
		}

		/** Deepest intrusion of P into any road corridor (corridor half-width minus distance); <= 0 means clear. */
		float Intrusion(const FVector2D& P, FVector2D& OutAway, int32 IgnoreRoad = -1, bool bCarriagewayOnly = false) const
		{
			float Best = -FLT_MAX;
			if (const TArray<FSegRef>* L = Cells.Find(Key(P)))
			{
				for (const FSegRef& S : *L)
				{
					if (S.Road == IgnoreRoad) continue;
					const FMCGBlockoutRoad& R = (*Roads)[S.Road];
					const FVector2D Q = Closest(P, R.Points[S.Seg], R.Points[S.Seg + 1]);
					const float D = FVector2D::Distance(P, Q);
					const float Half = bCarriagewayOnly ? R.WidthCm * 0.5f : R.CorridorHalfCm();
					const float In = Half - D;
					if (In > Best)
					{
						Best = In;
						FVector2D Away = P - Q;
						if (Away.IsNearlyZero()) { const FVector2D Dir = (R.Points[S.Seg + 1] - R.Points[S.Seg]).GetSafeNormal(); Away = FVector2D(-Dir.Y, Dir.X); }
						OutAway = Away.GetSafeNormal();
					}
				}
			}
			return Best;
		}

		/** Nearest main road edge distance (from the kerb line), or FLT_MAX. */
		float MainRoadKerbDistance(const FVector2D& P) const
		{
			float Best = FLT_MAX;
			if (const TArray<FSegRef>* L = Cells.Find(Key(P)))
			{
				for (const FSegRef& S : *L)
				{
					const FMCGBlockoutRoad& R = (*Roads)[S.Road];
					if (!R.IsMainRoad()) continue;
					const float D = FVector2D::Distance(P, Closest(P, R.Points[S.Seg], R.Points[S.Seg + 1])) - R.WidthCm * 0.5f;
					Best = FMath::Min(Best, D);
				}
			}
			return Best;
		}
	};

	inline TArray<FVector2D> Samples(const FMCGBlockoutBuilding& B)
	{
		TArray<FVector2D> S = B.Footprint;
		for (int32 i = 0; i < B.Footprint.Num(); ++i)
		{
			const FVector2D A = B.Footprint[i], C = B.Footprint[(i + 1) % B.Footprint.Num()];
			const int32 N = FMath::Clamp(FMath::CeilToInt(FVector2D::Distance(A, C) / 300.f), 1, 20); // every 3 m along each wall
			for (int32 k = 1; k < N; ++k) S.Add(FMath::Lerp(A, C, float(k) / N));
		}
		S.Add(B.Centroid());
		return S;
	}

	inline bool InsideAnyFootprint(const FVector2D& P, const TArray<FMCGBlockoutBuilding>& Buildings, const TMap<FIntPoint, TArray<int32>>& Grid, float Cell)
	{
		const FIntPoint K(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell));
		if (const TArray<int32>* L = Grid.Find(K))
		{
			for (int32 i : *L)
			{
				const TArray<FVector2D>& F = Buildings[i].Footprint;
				bool bIn = false;
				for (int32 a = 0, b = F.Num() - 1; a < F.Num(); b = a++)
				{
					if (((F[a].Y > P.Y) != (F[b].Y > P.Y)) && (P.X < (F[b].X - F[a].X) * (P.Y - F[a].Y) / (F[b].Y - F[a].Y) + F[a].X)) bIn = !bIn;
				}
				if (bIn) return true;
			}
		}
		return false;
	}
}

