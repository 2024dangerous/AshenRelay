using UnrealBuildTool;

public class AshenMCPBridge : ModuleRules
{
    public AshenMCPBridge(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "Json", "BlueprintGraph", "UnrealEd", "KismetCompiler",
            "AnimGraph", "AnimGraphRuntime", "AIModule", "AIGraph", "BehaviorTreeEditor",
            "UMG", "UMGEditor", "Niagara", "NiagaraCore", "RenderCore", "RHI",
            "GameplayAbilities", "GameplayTasks", "GameplayTags", "GameplayTagsEditor",
            "StateTreeModule", "StateTreeEditorModule", "PropertyBindingUtils"
        });
    }
}
