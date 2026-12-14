using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class OverlappingBasesModule : PatchModuleBase
{
    // comisd distance,radius; ja -> skip FailedTooNearOtherBaseCampArea (0x08).
    // ja -> jmp never reports another base camp as too close.
    private static readonly BytePatch TooNearOtherBaseCamp = BytePatch.At("77 ?? B2 08 41 0F B6 CE E8", 0, 0x77, 0xEB);

    public override Key Hotkey => Key.F7;

    public override string Name => "Overlapping Bases";

    public OverlappingBasesModule(Window mainWindow) : base(mainWindow, TooNearOtherBaseCamp)
    {
    }
}
