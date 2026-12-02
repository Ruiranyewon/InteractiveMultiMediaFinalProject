using UnrealBuildTool;
public class ForestCampInteraction : ModuleRules { public ForestCampInteraction(ReadOnlyTargetRules Target) : base(Target) { PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs; PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "OSC", "UMG", "Slate", "SlateCore" }); } }
