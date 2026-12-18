using UnrealBuildTool;

public class Gridfall : ModuleRules
{
	public Gridfall(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Small module: compile files separately so helper names in .cpp files never clash.
		bUseUnity = false;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"NavigationSystem",
			"NetCore",
			"UMG",
			"Slate",
			"SlateCore",
			"DeveloperSettings",
			"RenderCore",
			"Niagara",
			"ProceduralMeshComponent"
		});
	}
}
