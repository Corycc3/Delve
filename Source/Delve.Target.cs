using UnrealBuildTool;
using System.Collections.Generic;

public class DelveTarget : TargetRules
{
	public DelveTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Delve");
	}
}
