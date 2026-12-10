using UnrealBuildTool;

public class ForestCampInteraction : ModuleRules
{
    public ForestCampInteraction(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "OSC", "UMG", "Slate", "SlateCore" });
        PrivateDependencyModuleNames.AddRange(new string[] { "Json", "HTTP" });
        if (Target.bBuildEditor)
        {
            // Only the opt-in Hill terrain paint repair command uses these editor APIs.
            PrivateDependencyModuleNames.AddRange(new string[] { "Landscape", "UnrealEd", "AssetRegistry", "RHI", "RenderCore", "Foliage" });
        }
    }
}
