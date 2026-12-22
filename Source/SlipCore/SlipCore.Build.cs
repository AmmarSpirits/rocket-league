using UnrealBuildTool;

// Engine-independent simulation: cars, ball, arena, rules and bots. Headers only, so the same
// code is unit tested outside Unreal (see Tests/Headless).
public class SlipCore : ModuleRules
{
	public SlipCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.Add("Core");
	}
}
