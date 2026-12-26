using UnrealBuildTool;
public class TwoHeroesTarget : TargetRules
{
	public TwoHeroesTarget(TargetInfo Target) : base(Target) { Type = TargetType.Game; DefaultBuildSettings = BuildSettingsVersion.Latest; IncludeOrderVersion = EngineIncludeOrderVersion.Latest; ExtraModuleNames.Add("TwoHeroes"); }
}
