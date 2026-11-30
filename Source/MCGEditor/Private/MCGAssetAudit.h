#pragma once

#include "CoreMinimal.h"

class UMCGAssetDefinition;
class UStaticMesh;

enum class EMCGAuditSeverity : uint8 { Info, Warning, Error };

struct FMCGAuditFinding
{
	FString AssetId;
	EMCGAuditSeverity Severity = EMCGAuditSeverity::Warning;
	FString Check;
	FString Message;
};

/**
 * Integration audit: compares a definition's metadata against its real mesh
 * (scale, pivot, dimensions, naming, material slots, UVs, collision, LODs).
 * Editor-only; loads the mesh it audits.
 */
struct FMCGAssetAudit
{
	static void AuditDefinition(const UMCGAssetDefinition& Def, TArray<FMCGAuditFinding>& Out);
	static void AuditMesh(const FString& AssetId, const UMCGAssetDefinition& Def, const UStaticMesh& Mesh, TArray<FMCGAuditFinding>& Out);
	static FString ToCsv(const TArray<FMCGAuditFinding>& Findings);
	static const TCHAR* SeverityName(EMCGAuditSeverity S);
};
