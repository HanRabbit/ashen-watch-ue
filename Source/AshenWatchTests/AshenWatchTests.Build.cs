using UnrealBuildTool;

public class AshenWatchTests : ModuleRules
{
	public AshenWatchTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AshenSim", "AshenWatch", "InputCore", "SlateCore" });
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new[] { "UnrealEd", "MaterialEditor", "MeshDescription", "StaticMeshDescription" });
		}
	}
}
