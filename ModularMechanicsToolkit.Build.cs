using UnrealBuildTool;

public class ModularMechanicsToolkit : ModuleRules
{
    public ModularMechanicsToolkit(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "CoreUObject",
                "Engine",
                "InputCore",
                
                // --- Разрушаемость (Chaos) и Физика для C4 ---
                "GeometryCollectionEngine", 
                "ChaosSolverEngine",        
                "Chaos",                    
                "ChaosCore",                
                "PhysicsCore",              
                
                // --- VFX и SFX ---
                "Niagara",
                "AudioExtensions",

                // --- UI (Добавлено для системы меню и сохранений) ---
                "UMG"
            }
        );

        PrivateDependencyModuleNames.AddRange(
            new string[] 
            {
                "CoreUObject",
                "Engine",
                "Slate",
                "SlateCore" 
            }
        );
    }
}