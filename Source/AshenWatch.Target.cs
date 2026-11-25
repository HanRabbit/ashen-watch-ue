using UnrealBuildTool;

public class AshenWatchTarget : TargetRules
{
	public AshenWatchTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new[] { "AshenSim", "AshenWatch", "AshenWatchTests" });
	}
}
