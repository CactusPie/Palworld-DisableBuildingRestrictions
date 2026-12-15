-- Disable Building Restrictions for UE4SS.
--
-- UE4SS Lua cannot write to game code, so the AoB scanning and byte patching are done by
-- DisableBuildingRestrictions.dll next to this script. This script loads it and binds the hotkeys.

local MOD_NAME = "DisableBuildingRestrictions"
local DLL_FILE = MOD_NAME .. ".dll"

-- The DLL does not use the Lua C API. Its functions are called as f(UNAVAILABLE, false, true) and pick one
-- of those arguments as their first result: true (enabled), false (disabled) or UNAVAILABLE (pattern not found).
local UNAVAILABLE = "unavailable"

local Modules = {
    { Id = "surface_angle",         Name = "Any Surface Angle",        Key = Key.F5,  KeyName = "F5"  },
    { Id = "no_snapping",           Name = "No Snapping",              Key = Key.F6,  KeyName = "F6"  },
    { Id = "overlapping_bases",     Name = "Overlapping Bases",        Key = Key.F7,  KeyName = "F7"  },
    { Id = "overlapping_buildings", Name = "Overlapping Buildings",    Key = Key.F8,  KeyName = "F8"  },
    { Id = "water_building",        Name = "Water Building",           Key = Key.F9,  KeyName = "F9"  },
    { Id = "mid_air_building",      Name = "Mid Air Building",         Key = Key.F10, KeyName = "F10" },
    { Id = "close_to_palbox",       Name = "Building Close To Palbox", Key = Key.F11, KeyName = "F11" },
}

local function Log(message)
    print(string.format("[%s] %s\n", MOD_NAME, message))
end

local function FindDll()
    -- The directory of this script, from the chunk name UE4SS loaded it with ("@<path>/main.lua")
    local source = debug.getinfo(1, "S").source
    if source:sub(1, 1) == "@" then
        local directory = source:sub(2):match("^(.*)[/\\]")
        if directory then
            local path = directory .. "/" .. DLL_FILE
            local file = io.open(path, "rb")
            if file then
                file:close()
                return path
            end
        end
    end

    -- Recent UE4SS versions add the Scripts directory of every mod to package.cpath
    return package.searchpath(MOD_NAME, package.cpath)
end

local function Describe(module, state)
    if state == UNAVAILABLE then
        return string.format("%s: Failed to find the correct memory address", module.Name)
    end

    return string.format("%s: %s (%s to toggle)", module.Name, state and "ENABLED" or "DISABLED", module.KeyName)
end

local dllPath = FindDll()
if not dllPath then
    Log("Could not find " .. DLL_FILE .. ", it must be in the same directory as main.lua")
    return
end

local anyUnavailable = false

for _, module in ipairs(Modules) do
    local getState, stateError = package.loadlib(dllPath, "dbr_state_" .. module.Id)
    local toggle, toggleError = package.loadlib(dllPath, "dbr_toggle_" .. module.Id)

    if not getState or not toggle then
        Log(string.format("%s: Failed to load %s: %s", module.Name, dllPath, tostring(stateError or toggleError)))
    else
        -- The first call scans the game for every module, which takes a moment
        local state = getState(UNAVAILABLE, false, true)
        Log(Describe(module, state))
        anyUnavailable = anyUnavailable or state == UNAVAILABLE

        if state ~= UNAVAILABLE then
            RegisterKeyBind(module.Key, function()
                Log(Describe(module, toggle(UNAVAILABLE, false, true)))
            end)
        end
    end
end

-- After a game update a pattern may no longer match. The DLL writes what it found to scan.log next to it.
if anyUnavailable then
    local report = io.open(dllPath:gsub("[^/\\]+$", "scan.log"), "r")
    if report then
        for line in report:lines() do
            Log("  " .. line)
        end
        report:close()
    end
end

-- In-game overlay with a checkbox for every toggle, shown and hidden with Insert
local startOverlay = package.loadlib(dllPath, "dbr_overlay_start")
if startOverlay and startOverlay(UNAVAILABLE, false, true) == true then
    Log("Overlay ready, press Insert in game to show it")
else
    Log("Failed to start the overlay, the hotkeys still work")
end
