# Disable Building Restrictions – UE4SS mod

The same patches and hotkeys as the standalone trainer, loaded by [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) inside the game.

| Key | Toggle |
| --- | --- |
| F5 | Any Surface Angle |
| F6 | No Snapping |
| F7 | Overlapping Bases |
| F8 | Overlapping Buildings |
| F9 | Water Building |
| F10 | Mid Air Building |
| F11 | Building Close To Palbox |

Every toggle starts disabled. Hotkey toggles, and any pattern that could not be found, are logged to the UE4SS console and `UE4SS.log`.

## Overlay

Press **Insert** in game to show or hide an overlay with a checkbox for every toggle and its current state
(ENABLED, DISABLED, or NOT FOUND if the game was updated and the pattern no longer matches). The overlay and
the hotkeys share the same state.

While the overlay is open it has its own mouse cursor, and the game does not receive mouse input (the camera
stops, clicks do not build). The keyboard still goes to the game. The overlay works with DirectX 12 (the
default) and DirectX 11 (`-dx11`).

## Install

1. Install UE4SS for Palworld.
2. Copy the `DisableBuildingRestrictions` folder into UE4SS's `Mods` folder (for example
   `Pal\Binaries\Win64\ue4ss\Mods\`). It contains an `enabled.txt`, so it needs no `mods.txt` entry.

## Why it is not a pure Lua mod

The restrictions are checked in native C++ code, not in UFunctions, so UE4SS Lua can neither hook nor patch
them, and it cannot draw an overlay. `Scripts/main.lua` handles the hotkeys and logging, and
`Scripts/DisableBuildingRestrictions.dll` does the AoB scans, the byte patches and the overlay. The DLL is
loaded with `package.loadlib` and does not depend on the UE4SS version, because it uses neither the UE4SS C++
API nor the Lua C API (see the comment at the top of `native/Exports.cpp`).

| File | Contents |
| --- | --- |
| `native/Patches.cpp` | The patterns and byte patches, shared by the hotkeys and the overlay |
| `native/Exports.cpp` | The functions called by `main.lua` |
| `native/Overlay.cpp` | DXGI / D3D12 hooks (MinHook), the ImGui overlay and its input handling |

## Build

Requires CMake 3.24+ and the MSVC x64 build tools. The first build downloads
[Dear ImGui](https://github.com/ocornut/imgui) v1.93.1 and [MinHook](https://github.com/TsudaKageyu/minhook)
v1.3.4 (pinned by SHA-256).

```powershell
.\build.ps1
```

The mod is written to `dist\DisableBuildingRestrictions`, and the same folder is zipped to `dist\DisableBuildingRestrictions-UE4SS.zip`.
