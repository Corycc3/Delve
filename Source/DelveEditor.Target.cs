using UnrealBuildTool;
using System.Collections.Generic;

public class DelveEditorTarget : TargetRules
{
	public DelveEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Delve");
	}
}
