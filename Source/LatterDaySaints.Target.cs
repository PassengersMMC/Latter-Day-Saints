using UnrealBuildTool;

public class LatterDaySaintsTarget : TargetRules
{
	public LatterDaySaintsTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("LatterDaySaints");
	}
}
