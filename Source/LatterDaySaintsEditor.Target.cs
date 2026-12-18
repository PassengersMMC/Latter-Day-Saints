using UnrealBuildTool;

public class LatterDaySaintsEditorTarget : TargetRules
{
	public LatterDaySaintsEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("LatterDaySaints");
	}
}
