using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class SurfaceAngleModule : PatchModuleBase
{
    // comisd surfaceUp,cos(maxAngle); jae -> valid, else FailedNotInstallBySurface (0x2D).
    // jae -> jmp accepts surfaces of any angle, e.g. the steep ground under the water on a shoreline.
    // The check exists in the placement preview and in the shared surface check, both are patched.
    private static readonly BytePatch AnyAngle = BytePatch.At("66 0F 2F F1 73 ?? 0F B6 4E 40 B2 2D", 4, 0x73, 0xEB);

    // comiss surfaceUp,cos(maxSlope); jae -> valid, else FailedTooSteepSlopeAngle (0x2E). jae -> jmp.
    private static readonly BytePatch AnySlope = BytePatch.At("0F 2F F0 73 ?? B2 2E 0F B6 4F 40 E8", 3, 0x73, 0xEB);

    public override Key Hotkey => Key.F5;

    public override string Name => "Any Surface Angle";

    public SurfaceAngleModule(Window mainWindow) : base(mainWindow, AnyAngle, AnySlope)
    {
    }
}
