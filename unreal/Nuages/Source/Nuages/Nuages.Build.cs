using UnrealBuildTool;

public class Nuages : ModuleRules
{
	public Nuages(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "InputCore", "Projects", "RenderCore", "RHI", "Slate", "SlateCore" });
	}
}
