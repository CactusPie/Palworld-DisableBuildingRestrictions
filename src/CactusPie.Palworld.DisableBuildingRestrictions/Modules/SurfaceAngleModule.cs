using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class SurfaceAngleModule : PatchModuleBase
{
    // Placement preview: comisd surfaceUp,cos(maxAngle); jae -> valid, else FailedNotInstallBySurface (0x2C).
    // jae -> jmp accepts surfaces of any angle, e.g. the steep ground under the water on a shoreline.
    private static readonly BytePatch AnyAngle = BytePatch.At("66 0F 2F F1 73 ?? 0F B6 4E 40 B2 2C", 4, 0x73, 0xEB);

    // Install validation: the same surface angle check. jae -> jmp.
    private static readonly BytePatch AnyAngleValidation = BytePatch.At("66 0F 2F F1 73 ?? B2 2C", 4, 0x73, 0xEB);

    public override Key Hotkey => Key.F5;

    public override string Name => "Any Surface Angle";

    public SurfaceAngleModule(Window mainWindow) : base(mainWindow, AnyAngle, AnyAngleValidation)
    {
    }
}
