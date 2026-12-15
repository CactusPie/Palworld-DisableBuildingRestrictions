-- Disable Building Restrictions for UE4SS, dedicated server version.
--
-- A server has no window, so there are no hotkeys and no overlay: the toggles are read from config.lua,
-- and re-read every few seconds so they can be changed while the server runs. The AoB scanning and byte
-- patching are done by DisableBuildingRestrictions.dll next to this script.

local MOD_NAME = "DisableBuildingRestrictions"
local DLL_FILE = MOD_NAME .. ".dll"
local CONFIG_RELOAD_MS = 10000

-- The DLL does not use the Lua C API. Its functions are called as f(UNAVAILABLE, false, true) and pick one
-- of those arguments as their first result: true (enabled), false (disabled) or UNAVAILABLE (pattern not found).
local UNAVAILABLE = "unavailable"

local Modules = {
    { Id = "surface_angle",         Name = "Any Surface Angle",        ConfigKey = "AnySurfaceAngle"       },
    { Id = "no_snapping",           Name = "No Snapping",              ConfigKey = "NoSnapping"            },
    { Id = "overlapping_bases",     Name = "Overlapping Bases",        ConfigKey = "OverlappingBases"      },
    { Id = "overlapping_buildings", Name = "Overlapping Buildings",    ConfigKey = "OverlappingBuildings"  },
    { Id = "water_building",        Name = "Water Building",           ConfigKey = "WaterBuilding"         },
    { Id = "mid_air_building",      Name = "Mid Air Building",         ConfigKey = "MidAirBuilding"        },
    { Id = "close_to_palbox",       Name = "Building Close To Palbox", ConfigKey = "BuildingCloseToPalbox" },
}

local function Log(message)
    print(string.format("[%s] %s\n", MOD_NAME, message))
end

-- The directory of this script, from the chunk name UE4SS loaded it with ("@<path>/main.lua")
local function GetScriptDirectory()
    local source = debug.getinfo(1, "S").source
    if source:sub(1, 1) == "@" then
        return source:sub(2):match("^(.*)[/\\]")
    end
end

local scriptDirectory = GetScriptDirectory()
if not scriptDirectory then
    Log("Could not find the directory of main.lua")
    return
end

local dllPath = scriptDirectory .. "/" .. DLL_FILE
local function Load(name)
    local func, err = package.loadlib(dllPath, name)
    if not func then
        error(string.format("Failed to load %s from %s: %s", name, dllPath, tostring(err)))
    end
    return func
end

local loaded, loadError = pcall(function()
    Load("dbr_use_server_rules")(UNAVAILABLE, false, true)
    for _, module in ipairs(Modules) do
        module.GetState = Load("dbr_state_" .. module.Id)
        module.Toggle = Load("dbr_toggle_" .. module.Id)
    end
end)

if not loaded then
    Log(tostring(loadError))
    return
end

-- The first call scans the server for every toggle, which takes a moment
for _, module in ipairs(Modules) do
    module.State = module.GetState(UNAVAILABLE, false, true)
end

-- The DLL writes which patterns it found to scan.log. The server is a different build than the game, so this
-- shows what can be patched on this server version.
local report = io.open(scriptDirectory .. "/scan.log", "r")
if report then
    for line in report:lines() do
        Log("  " .. line)
    end
    report:close()
end

local lastConfigError = nil

local function ReadConfig()
    local ok, config = pcall(dofile, scriptDirectory .. "/config.lua")

    if not ok or type(config) ~= "table" then
        local message = "config.lua could not be read, keeping the current toggles: " .. tostring(config)
        if message ~= lastConfigError then
            Log(message)
            lastConfigError = message
        end
        return nil
    end

    lastConfigError = nil
    return config
end

local function ApplyConfig(config, isStartup)
    for _, module in ipairs(Modules) do
        local wanted = config[module.ConfigKey] == true

        if module.State == UNAVAILABLE then
            if isStartup then
                Log(string.format("%s: not available on this server, see the scan above", module.Name))
            end
        elseif module.State ~= wanted then
            module.State = module.Toggle(UNAVAILABLE, false, true)
            Log(string.format("%s: %s", module.Name, module.State and "ENABLED" or "DISABLED"))
        elseif isStartup then
            Log(string.format("%s: %s", module.Name, module.State and "ENABLED" or "DISABLED"))
        end
    end
end

ApplyConfig(ReadConfig() or {}, true)

LoopAsync(CONFIG_RELOAD_MS, function()
    local config = ReadConfig()
    if config then
        ApplyConfig(config, false)
    end
    -- false keeps the loop running
    return false
end)
