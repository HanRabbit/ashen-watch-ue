using UnrealBuildTool;

public class AshLanternBoot : ModuleRules
{
    public AshLanternBoot(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.Add("Core");
        PrivateDependencyModuleNames.AddRange(new[] { "CoreUObject", "Engine", "PreLoadScreen", "Slate", "SlateCore", "RHI" });
        // A loose font is readable by Slate before gameplay UFont objects exist; stage it in the game filesystem.
        RuntimeDependencies.Add("$(ProjectDir)/Content/Slate/AshBoot/LanternRegister.otf", StagedFileType.UFS);
    }
}
