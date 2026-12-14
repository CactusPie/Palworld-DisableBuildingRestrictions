using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class OverlappingBuildingsModule : PatchModuleBase
{
    // Placement preview: cmp overlaps.Num(),0; je -> skip FailOverlap (0x1C). je -> jmp.
    private static readonly BytePatch Overlap = BytePatch.At("74 ?? B2 1C 0F B6 4F 40 E8", 0, 0x74, 0xEB);

    // Placement preview: test sweep bBlockingHit; je -> skip FailedIntersectOtherObject (0x1D). je -> jmp.
    private static readonly BytePatch IntersectOtherObject = BytePatch.At("74 ?? 48 8B 9B A8 02 00 00 B2 1D", 0, 0x74, 0xEB);

    // Install validation: test overlapping,al; jne -> FailOverlap. jne -> jo, never taken after a test.
    private static readonly BytePatch ValidationOverlap = BytePatch.At("84 C0 0F 85 ?? ?? ?? ?? 0F B6 0F 85 C9", 3, 0x85, 0x80);

    // Install validation: test al,al; je -> continue, else FailOverlap (0x1C). je -> jno, always taken after a test.
    private static readonly BytePatch ValidationOverlapResult = BytePatch.At("84 C0 0F 84 ?? ?? ?? ?? B0 1C", 3, 0x84, 0x81);

    public override Key Hotkey => Key.F8;

    public override string Name => "Overlapping Buildings";

    public OverlappingBuildingsModule(Window mainWindow)
        : base(mainWindow, Overlap, IntersectOtherObject, ValidationOverlap, ValidationOverlapResult)
    {
    }
}
