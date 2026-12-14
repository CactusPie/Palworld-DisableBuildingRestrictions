#pragma once

// In-game ImGui overlay with a checkbox for every patch, drawn by hooking the game's DXGI swap chain
// (DirectX 12 and DirectX 11). Insert shows and hides it.
namespace Overlay
{
    // Installs the hooks. Only the first call does anything; every call returns whether the hooks are installed.
    bool Start();
}
