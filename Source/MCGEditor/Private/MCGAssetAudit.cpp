#include "MCGAssetAudit.h"
#include "MCGAssetDefinition.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
	void Add(TArray<FMCGAuditFinding>& Out, const FString& Id, EMCGAuditSeverity S, const TCHAR* Check, const FString& Msg)
	{
		Out.Add({ Id, S, Check, Msg });
	}

	constexpr float PivotToleranceCm = 2.f;
}

const TCHAR* FMCGAssetAudit::SeverityName(EMCGAuditSeverity S)
{
	switch (S)
	{
	case EMCGAuditSeverity::Info: return TEXT("Info");
	case EMCGAuditSeverity::Warning: return TEXT("Warning");
	default: return TEXT("Error");
	}
}

void FMCGAssetAudit::AuditDefinition(const UMCGAssetDefinition& Def, TArray<FMCGAuditFinding>& Out)
{
	TArray<FText> Errors;
	FMCGAssetValidation::ValidateDefinition(Def, Errors);
	for (const FText& E : Errors)
	{
		Add(Out, Def.AssetId, EMCGAuditSeverity::Error, TEXT("Metadata"), E.ToString());
	}
	if (Def.Thumbnail.IsNull())
	{
		Add(Out, Def.AssetId, EMCGAuditSeverity::Info, TEXT("Thumbnail"), TEXT("No thumbnail assigned."));
	}
	if (Def.SourceFile.IsEmpty())
	{
		Add(Out, Def.AssetId, EMCGAuditSeverity::Info, TEXT("Source"), TEXT("Source file not recorded."));
	}
	if (Def.Mesh.IsNull())
	{
		return; // assemblies built from pieces have no single mesh
	}
	const UStaticMesh* Mesh = Def.Mesh.LoadSynchronous();
	if (!Mesh)
	{
		Add(Out, Def.AssetId, EMCGAuditSeverity::Error, TEXT("Mesh"), FString::Printf(TEXT("Mesh %s cannot be loaded."), *Def.Mesh.ToString()));
		return;
	}
	AuditMesh(Def.AssetId, Def, *Mesh, Out);
}

void FMCGAssetAudit::AuditMesh(const FString& Id, const UMCGAssetDefinition& Def, const UStaticMesh& Mesh, TArray<FMCGAuditFinding>& Out)
{
	// Naming
	if (!Mesh.GetName().StartsWith(TEXT("SM_")))
	{
		Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Naming"), FString::Printf(TEXT("Mesh '%s' should start with SM_."), *Mesh.GetName()));
	}

	// Scale and dimensions
	const FBox Box = Mesh.GetBoundingBox();
	const FVector Size = Box.GetSize();
	if (Size.GetMax() < 5.f)
	{
		Add(Out, Id, EMCGAuditSeverity::Error, TEXT("Scale"), FString::Printf(TEXT("Largest side is %.2f cm; mesh is probably in metres (export in cm)."), Size.GetMax()));
	}
	else if (Size.GetMax() > 100000.f)
	{
		Add(Out, Id, EMCGAuditSeverity::Error, TEXT("Scale"), FString::Printf(TEXT("Largest side is %.0f cm (> 1 km); check export scale."), Size.GetMax()));
	}
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const double Meta = Def.DimensionsCm[Axis];
		const double Real = FMath::Max(Size[Axis], 1.0);
		if (FMath::Abs(Meta - Real) > FMath::Max(2.0, Real * 0.05))
		{
			Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Dimensions"), FString::Printf(TEXT("Axis %c: metadata %.1f cm, mesh %.1f cm."), TEXT("XYZ")[Axis], Meta, Real));
		}
	}

	// Pivot
	switch (Def.Pivot)
	{
	case EMCGPivot::BottomLeftOuter:
		// Blender +Y becomes Unreal -Y, so the outer corner may sit at max Y instead of min Y.
		if (FMath::Abs(Box.Min.X) > PivotToleranceCm || FMath::Abs(Box.Min.Z) > PivotToleranceCm
			|| (FMath::Abs(Box.Min.Y) > PivotToleranceCm && FMath::Abs(Box.Max.Y) > PivotToleranceCm))
		{
			Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Pivot"), FString::Printf(TEXT("Expected bottom-left-outer pivot, bounds min is %s."), *Box.Min.ToCompactString()));
		}
		break;
	case EMCGPivot::BottomCenter:
		if (FMath::Abs(Box.Min.Z) > PivotToleranceCm || FVector2D(Box.GetCenter()).Size() > PivotToleranceCm)
		{
			Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Pivot"), FString::Printf(TEXT("Expected bottom-centre pivot, bounds are %s to %s."), *Box.Min.ToCompactString(), *Box.Max.ToCompactString()));
		}
		break;
	case EMCGPivot::Center:
		if (Box.GetCenter().Size() > PivotToleranceCm)
		{
			Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Pivot"), FString::Printf(TEXT("Expected centred pivot, bounds centre is %s."), *Box.GetCenter().ToCompactString()));
		}
		break;
	default:
		if (Box.Min.Z < -PivotToleranceCm && Box.Max.Z < 0.f)
		{
			Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Pivot"), TEXT("Mesh lies entirely below its pivot (Z)."));
		}
		break;
	}

	// Material slots
	const TArray<FStaticMaterial>& Mats = Mesh.GetStaticMaterials();
	if (Mats.Num() == 0)
	{
		Add(Out, Id, EMCGAuditSeverity::Error, TEXT("Materials"), TEXT("Mesh has no material slots."));
	}
	for (const FStaticMaterial& M : Mats)
	{
		if (M.MaterialSlotName.IsNone())
		{
			Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Materials"), TEXT("Unnamed material slot."));
		}
	}
	if (Def.MaterialSlots.Num() != Mats.Num())
	{
		Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Materials"), FString::Printf(TEXT("Metadata lists %d slots, mesh has %d."), Def.MaterialSlots.Num(), Mats.Num()));
	}

	// UVs
	if (Mesh.GetNumLODs() > 0)
	{
		const int32 UVs = Mesh.GetNumUVChannels(0);
		if (UVs < 1)
		{
			Add(Out, Id, EMCGAuditSeverity::Error, TEXT("UVs"), TEXT("LOD0 has no UV channel."));
		}
		else if (Mesh.GetLightMapCoordinateIndex() >= UVs)
		{
			Add(Out, Id, EMCGAuditSeverity::Info, TEXT("UVs"), FString::Printf(TEXT("Lightmap UV index %d missing (%d channels); fine for Lumen."), Mesh.GetLightMapCoordinateIndex(), UVs));
		}
	}

	// Collision
	const UBodySetup* Body = Mesh.GetBodySetup();
	const int32 Shapes = Body ? Body->AggGeom.GetElementCount() : 0;
	if (Def.Collision == EMCGCollision::SimpleUCX || Def.Collision == EMCGCollision::SimpleAuto)
	{
		if (Shapes == 0)
		{
			Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("Collision"), TEXT("Metadata expects simple collision but the mesh has none."));
		}
	}

	// LODs
	const int32 Lods = Mesh.GetNumLODs();
	if (Lods != Def.NumLODs)
	{
		Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("LODs"), FString::Printf(TEXT("Metadata says %d LODs, mesh has %d."), Def.NumLODs, Lods));
	}
	if ((Def.Quality == EMCGQuality::Production || Def.Quality == EMCGQuality::Hero) && Lods < 3)
	{
		Add(Out, Id, EMCGAuditSeverity::Warning, TEXT("LODs"), FString::Printf(TEXT("Production assets need LOD0-LOD2; mesh has %d."), Lods));
	}
}

FString FMCGAssetAudit::ToCsv(const TArray<FMCGAuditFinding>& Findings)
{
	FString Csv = TEXT("AssetId,Severity,Check,Message\n");
	for (const FMCGAuditFinding& F : Findings)
	{
		Csv += FString::Printf(TEXT("%s,%s,%s,\"%s\"\n"), *F.AssetId, SeverityName(F.Severity), *F.Check, *F.Message.Replace(TEXT("\""), TEXT("'")));
	}
	return Csv;
}
