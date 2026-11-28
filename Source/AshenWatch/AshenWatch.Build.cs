using UnrealBuildTool;

public class AshenWatch : ModuleRules
{
	public AshenWatch(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "RHI", "RenderCore", "AnimationCore" });
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UMG", "AshenSim", "SlateCore", "Slate", "Json" });
	}
}
