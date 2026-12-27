using UnrealBuildTool;
public class CrestUnreal : ModuleRules
{
	public CrestUnreal(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "RHI", "RenderCore", "AudioMixer" });
		FPSemantics = FPSemanticsMode.Precise; // иначе в собранной игре «быстрая» арифметика ломает физику
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
	}
}
