using UnrealBuildTool;

public class LatterDaySaints : ModuleRules
{
	public LatterDaySaints(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Many files keep helpers in anonymous namespaces with common names; unity builds would merge them into one
		// translation unit and clash. Each file compiles on its own.
		bUseUnity = false;
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"Landscape",
			"AIModule",
			"NavigationSystem",
		});

		// Weapons/LDSGripPose reads ProjectDir()/Data/grip_poses.txt at runtime; stage it into packaged builds.
		RuntimeDependencies.Add("$(ProjectDir)/Data/grip_poses.txt");

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"NetCore",
			"ApplicationCore",
			"Slate",
			"SlateCore",
		});
	}
}
