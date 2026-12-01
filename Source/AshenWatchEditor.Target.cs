using UnrealBuildTool;

public class AshenWatchEditorTarget : TargetRules
{
	public AshenWatchEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new[] { "AshLanternBoot", "AshenSim", "AshenWatch", "AshenWatchTests" });
	}
}
