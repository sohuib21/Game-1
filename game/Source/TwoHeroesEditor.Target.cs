using UnrealBuildTool;
public class TwoHeroesEditorTarget : TargetRules
{
	public TwoHeroesEditorTarget(TargetInfo Target) : base(Target) { Type = TargetType.Editor; DefaultBuildSettings = BuildSettingsVersion.Latest; IncludeOrderVersion = EngineIncludeOrderVersion.Latest; ExtraModuleNames.Add("TwoHeroes"); }
}
