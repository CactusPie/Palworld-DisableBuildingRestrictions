#pragma once

// The building restriction patches: AoB scans of the game code and the bytes swapped by every toggle.
// Safe to call from any thread. GetState never blocks, so the overlay can call it while rendering.
namespace Patches
{
    enum class State
    {
        // The game has not been scanned yet, or is being scanned
        Scanning,
        // The patterns were not found in the game
        Unavailable,
        Disabled,
        Enabled,
    };

    enum Index
    {
        SurfaceAngle,
        NoSnapping,
        OverlappingBases,
        OverlappingBuildings,
        WaterBuilding,
        MidAirBuilding,
        CloseToPalbox,
        Count,
    };

    const char* GetName(int index);

    // Name of the hotkey bound by Scripts/main.lua
    const char* GetHotkeyName(int index);

    // Scans the game for every patch, once. Blocks until the scan is done.
    void EnsureInitialized();

    State GetState(int index);

    // Returns the new state. Does nothing while the game is being scanned or if the patterns were not found.
    State Toggle(int index);
}
