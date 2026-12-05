using UnrealBuildTool;

public class Delve : ModuleRules
{
	public Delve(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"AIModule",
			"ProceduralMeshComponent",
			"RenderCore"
		});
	}
}
