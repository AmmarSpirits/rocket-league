using UnrealBuildTool;

public class SlipstrikeEditorTarget : TargetRules
{
	public SlipstrikeEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "SlipCore", "Slipstrike" });
	}
}
