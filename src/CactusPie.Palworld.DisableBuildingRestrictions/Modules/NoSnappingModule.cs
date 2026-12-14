using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class NoSnappingModule : PatchModuleBase
{
    // test bl,bl (install checker flag +2B1); je -> the strategy's own placement (vtable+2D8), which snaps,
    // otherwise the shared free placement (vtable+2E0).
    // je -> jo, which is never taken after a test, so every build object uses the free placement.
    // Walls placed without snapping usually also need "Mid Air Building" (support / connection checks).
    private static readonly BytePatch FreePlacement = BytePatch.At("74 ?? 4C 89 74 24 20 41 FF 92", 0, 0x74, 0x70);

    public override Key Hotkey => Key.F6;

    public override string Name => "No Snapping";

    public NoSnappingModule(Window mainWindow) : base(mainWindow, FreePlacement)
    {
    }
}
