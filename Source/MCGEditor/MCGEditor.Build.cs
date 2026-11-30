using UnrealBuildTool;

public class MCGEditor : ModuleRules
{
	public MCGEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "AssetRegistry", "UnrealEd", "MCGCore", "MCGAssets", "MCGBlockout", "ProceduralMeshComponent",
			"Slate", "SlateCore", "InputCore", "ContentBrowser", "WorkspaceMenuStructure", "LevelEditor", "Projects", "DesktopPlatform", "ToolMenus", "AdvancedPreviewScene", "RenderCore", "AssetTools", "AppFramework", "Json", "MCGVehicles" });
	}
}
