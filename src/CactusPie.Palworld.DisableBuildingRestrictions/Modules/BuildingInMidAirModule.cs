using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class BuildingInMidAirModule : PatchModuleBase
{
    // Placement preview: test bBlockingHit,1; je -> FailedNotInstallOnBackground.
    // je -> jo, which is never taken after a test.
    // The check exists in two install strategies, both are patched.
    private static readonly BytePatch NoGroundRequired = BytePatch.At(
        "0F 84 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84",
        1,
        0x84,
        0x80);

    // Install validation: switch on the floating state; every floating case -> FailedServerValidationFloating (0x3B).
    // The two "je floating" become jo (never taken) and the "je valid" becomes jno (always taken).
    private static readonly BytePatch NoFloatingValidation = new(
        "84 C0 74 ?? 83 E9 01 74 ?? 83 E9 01 74 ?? 83 F9 01 0F 84",
        new ByteEdit(7, 0x74, 0x70),
        new ByteEdit(12, 0x74, 0x70),
        new ByteEdit(18, 0x84, 0x81));

    // Placement preview: test supported,al; jne -> skip FailLackSupportedLevel (0x1B). jne -> jmp.
    private static readonly BytePatch NoSupportRequired = BytePatch.At("84 C0 75 ?? 48 8B 9E A8 02 00 00 B2 1B", 2, 0x75, 0xEB);

    // Placement preview (walls etc.): test connected,al; jne -> skip FailNotConnectToOther (0x1C). jne -> jmp.
    private static readonly BytePatch NoConnectionRequired = BytePatch.At("84 C0 75 ?? B2 1C 48 8B CB", 2, 0x75, 0xEB);

    // Connectivity update: SupportedLevel = Calc(); test eax,eax; jg -> keep, else ConnectivityCollapse dispose.
    // jg -> jmp, so unsupported buildings no longer fall down after being placed.
    private static readonly BytePatch NoCollapse = BytePatch.At("89 43 28 85 C0 7F ?? 48 63 DE", 5, 0x7F, 0xEB);

    public override Key Hotkey => Key.F10;

    public override string Name => "Mid Air Building";

    public BuildingInMidAirModule(Window mainWindow)
        : base(mainWindow, NoGroundRequired, NoFloatingValidation, NoSupportRequired, NoConnectionRequired, NoCollapse)
    {
    }
}
