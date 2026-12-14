using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class BuildingCloseToPalboxModule : PatchModuleBase
{
    // test al,al (inside a limit volume); je -> skip FailedInLimitVolume (0x04). je -> jmp.
    private static readonly BytePatch LimitVolume = BytePatch.At("74 ?? B2 04 48 8B ?? A8 02 00 00 0F B6", 0, 0x74, 0xEB);

    public override Key Hotkey => Key.F11;

    public override string Name => "Building Close To Palbox";

    public BuildingCloseToPalboxModule(Window mainWindow) : base(mainWindow, LimitVolume)
    {
    }
}
