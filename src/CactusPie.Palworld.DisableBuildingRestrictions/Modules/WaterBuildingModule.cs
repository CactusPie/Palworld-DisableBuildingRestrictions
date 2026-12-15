using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class WaterBuildingModule : PatchModuleBase
{
    // Placement preview: test dil,dil (hit actor is tagged "Background"); jne -> valid surface.
    // jne -> jno, which is always taken after a test, so "Fluid" and other surfaces are accepted too.
    // The check exists in two install strategies, both are patched.
    private static readonly BytePatch AnySurface = BytePatch.At(
        "0F 85 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84",
        1,
        0x85,
        0x81);

    // Install validation: test r14b,r14b (on background); jne -> valid. jne -> jno, always taken after a test.
    private static readonly BytePatch AnySurfaceValidation = BytePatch.At(
        "45 84 F6 0F 85 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B D8",
        4,
        0x85,
        0x81);

    // Install validation: test al,al; je -> skip, else compare the location with the water surface height.
    // je -> jmp skips the water check. The other install strategy does the same check right after
    // AnySurfaceValidation, which already skips it.
    private static readonly BytePatch NoWaterValidation = BytePatch.At(
        "84 C0 74 ?? 48 8B CF E8 ?? ?? ?? ?? 48 85 C0 74 ?? F3 0F 10 88 54 08 00 00",
        2,
        0x74,
        0xEB);

    public override Key Hotkey => Key.F9;

    public override string Name => "Water Building";

    public WaterBuildingModule(Window mainWindow)
        : base(mainWindow, AnySurface, AnySurfaceValidation, NoWaterValidation)
    {
    }
}
