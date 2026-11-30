using UnrealBuildTool;

/** Real-world blockout: OpenStreetMap parsing, local projection, greybox city actor. */
public class MCGBlockout : ModuleRules
{
	public MCGBlockout(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "ProceduralMeshComponent" });
		PrivateDependencyModuleNames.AddRange(new string[] { "XmlParser", "HTTP", "MCGCore" });
	}
}
