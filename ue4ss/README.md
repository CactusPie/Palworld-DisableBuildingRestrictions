# Disable Building Restrictions – UE4SS mod

The same patches and hotkeys as the standalone trainer, loaded by [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) inside the game.
There is a game (client) version with hotkeys and an overlay, and a [dedicated server version](#dedicated-server).

| Key | Toggle |
| --- | --- |
| F5 | Any Surface Angle |
| F6 | No Snapping |
| F7 | Overlapping Bases |
| F8 | Overlapping Buildings |
| F9 | Water Building |
| F10 | Mid Air Building |
| F11 | Building Close To Palbox |

Every toggle starts disabled. Hotkey toggles are logged to the UE4SS console and `UE4SS.log`. If a pattern is
not found (e.g. after a game update), the log also lists which patterns were and were not found.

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

## Multiplayer

Every restriction is checked twice: by the building player's game for the placement preview, and by the host
or server when it receives the placement. Both sides need the mod with the same toggles enabled:

- Co-op hosted from the game: the host and the joining players all use the game version.
- Dedicated server: the server uses the server version, and the players use the game version.

Mid Air Building also keeps unsupported buildings from collapsing, which the host or server decides, so it
must be enabled there even when only other players build.

## Dedicated server

The server version (`dist\Server\DisableBuildingRestrictions`) has no hotkeys or overlay. Install it like the
game version, into the UE4SS `Mods` folder of a Windows dedicated server
(`PalServer\Pal\Binaries\Win64\ue4ss\Mods\`), and choose the toggles in `Scripts\config.lua`. All of them are
enabled by default. The config is re-read every 10 seconds, so changes apply without a restart.

The server is a different build than the game, so its code may not match every pattern. On startup the mod
logs which patterns it found to `UE4SS.log`. On the server, a toggle is used if at least one of its patterns
is found, because the server may not contain the client's placement preview code (the game version requires
all of them, so a game update cannot leave a toggle half working). Toggles with no pattern found are reported
as not available.

The server version has not been tested on a real server yet, so check that log after the first start.

## Why it is not a pure Lua mod

The restrictions are checked in native C++ code, not in UFunctions, so UE4SS Lua can neither hook nor patch
them, and it cannot draw an overlay. `Scripts/main.lua` handles the hotkeys, config and logging, and
`Scripts/DisableBuildingRestrictions.dll` does the AoB scans, the byte patches and the overlay. Both versions
use the same DLL. It is loaded with `package.loadlib` and does not depend on the UE4SS version, because it uses
neither the UE4SS C++ API nor the Lua C API (see the comment at the top of `native/Exports.cpp`). DirectX is
only loaded when the overlay starts, so the DLL also loads on a server without a graphics stack.

| File | Contents |
| --- | --- |
| `native/Patches.cpp` | The patterns and byte patches, shared by the hotkeys, the overlay and the server config |
| `native/Exports.cpp` | The functions called by `main.lua` |
| `native/Overlay.cpp` | DXGI / D3D12 hooks (MinHook), the ImGui overlay and its input handling |
| `Mod/` | Game version: `main.lua` with hotkeys and the overlay |
| `ServerMod/` | Server version: `main.lua` and `config.lua` |

## Build

Requires CMake 3.24+ and the MSVC x64 build tools. The first build downloads
[Dear ImGui](https://github.com/ocornut/imgui) v1.93.1 and [MinHook](https://github.com/TsudaKageyu/minhook)
v1.3.4 (pinned by SHA-256).

```powershell
.\build.ps1
```

| Output | Contents |
| --- | --- |
| `dist\DisableBuildingRestrictions` and `dist\DisableBuildingRestrictions-UE4SS.zip` | Game version |
| `dist\Server\DisableBuildingRestrictions` and `dist\DisableBuildingRestrictions-UE4SS-Server.zip` | Dedicated server version |
