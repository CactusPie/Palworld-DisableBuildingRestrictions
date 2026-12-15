using System.Windows;
using System.Windows.Input;
using CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules;

public sealed class OverlappingBuildingsModule : PatchModuleBase
{
    // Placement preview: cmp overlaps.Num(),0; je -> skip FailOverlap (0x1E). je -> jmp.
    private static readonly BytePatch Overlap = BytePatch.At("74 ?? B2 1E 0F B6 4F 40 E8", 0, 0x74, 0xEB);

    // Placement preview: test sweep bBlockingHit; je -> skip FailedIntersectOtherObject (0x1F). je -> jmp.
    private static readonly BytePatch IntersectOtherObject = BytePatch.At("74 ?? 48 8B 9B A8 02 00 00 B2 1F", 0, 0x74, 0xEB);

    // Install validation: test overlapping,al; je -> skip, else result = FailOverlap (0x1E). je -> jmp.
    private static readonly BytePatch ValidationOverlap = BytePatch.At("84 C0 74 ?? 40 B6 1E EB", 2, 0x74, 0xEB);

    // Install validation: test overlapping,al; mov ecx,FailOverlap (0x1E); cmovne result,ecx.
    // cmovne -> cmovo, which never moves after a test.
    private static readonly BytePatch ValidationOverlapResult = BytePatch.At(
        "84 C0 40 0F B6 F6 B9 1E 00 00 00 0F 45 F1",
        12,
        0x45,
        0x40);

    public override Key Hotkey => Key.F8;

    public override string Name => "Overlapping Buildings";

    public OverlappingBuildingsModule(Window mainWindow)
        : base(mainWindow, Overlap, IntersectOtherObject, ValidationOverlap, ValidationOverlapResult)
    {
    }
}
