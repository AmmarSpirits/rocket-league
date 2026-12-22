using UnrealBuildTool;

public class SlipstrikeTarget : TargetRules
{
	public SlipstrikeTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "SlipCore", "Slipstrike" });
	}
}
