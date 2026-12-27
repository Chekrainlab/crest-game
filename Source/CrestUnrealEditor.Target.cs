using UnrealBuildTool;
public class CrestUnrealEditorTarget : TargetRules
{
	public CrestUnrealEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("CrestUnreal");
	}
}
