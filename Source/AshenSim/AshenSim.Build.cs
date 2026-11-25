using UnrealBuildTool;

// Pure-C++ simulation module: no UObject, no gameplay framework. Mirrors src/sim of the Three.js build.
public class AshenSim : ModuleRules
{
	public AshenSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core" });
	}
}
