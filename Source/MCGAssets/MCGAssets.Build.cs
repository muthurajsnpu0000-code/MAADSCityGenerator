using UnrealBuildTool;

/** Asset library client: catalogue, manifests, downloads, verification, installation. No UI, no editor dependency. */
public class MCGAssets : ModuleRules
{
	public MCGAssets(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
		PrivateDependencyModuleNames.AddRange(new string[] { "CoreUObject", "Json", "HTTP" });
	}
}
