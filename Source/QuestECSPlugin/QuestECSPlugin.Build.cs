using UnrealBuildTool;
using System.Collections.Generic;

public class QuestECSPlugin : ModuleRules
{
    public QuestECSPlugin(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "GameplayTags" });
        PrivateDependencyModuleNames.AddRange(new string[] {  });
    }
}