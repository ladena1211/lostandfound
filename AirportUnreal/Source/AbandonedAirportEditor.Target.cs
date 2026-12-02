using UnrealBuildTool;

public class AbandonedAirportEditorTarget : TargetRules
{
    public AbandonedAirportEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V6;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
        ExtraModuleNames.Add("AbandonedAirport");
    }
}
