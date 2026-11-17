using UnrealBuildTool;

public class MSARoomBench : ModuleRules
{
    public MSARoomBench(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "RHI" });
    }
}
