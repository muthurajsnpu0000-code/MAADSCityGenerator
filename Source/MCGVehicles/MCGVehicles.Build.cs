using UnrealBuildTool;

/** MAADS cinematic car rig: body + 4 wheels on a spline, ground-following suspension, paint and number plates. */
public class MCGVehicles : ModuleRules
{
	public MCGVehicles(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "RenderCore", "Projects" });
	}
}
