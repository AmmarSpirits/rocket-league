using UnrealBuildTool;

public class Slipstrike : ModuleRules
{
	public Slipstrike(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UMG", "Slate", "SlateCore", "Niagara", "SlipCore"
		});
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "AudioMixer", "RHI" });
	}
}
