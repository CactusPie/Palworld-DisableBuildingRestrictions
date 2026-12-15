// Functions called by Scripts/main.lua.
//
// UE4SS links Lua statically and does not export the Lua C API, so these functions do not touch the
// lua_State at all. They rely on the fact that a lua_CFunction returning N hands the top N values of its stack
// back to the caller. Lua calls every export as f(UNAVAILABLE, false, true), so:
//   return 1 -> true            (the patch is enabled)
//   return 2 -> false, true     (the first result is false: the patch is disabled)
//   return 3 -> UNAVAILABLE...  (the patterns were not found in the game)

#include "Overlay.h"
#include "Patches.h"

namespace
{
    constexpr int ReturnTrue = 1;
    constexpr int ReturnFalse = 2;
    constexpr int ReturnUnavailable = 3;

    int ToLua(Patches::State state)
    {
        switch (state)
        {
        case Patches::State::Enabled:
            return ReturnTrue;
        case Patches::State::Disabled:
            return ReturnFalse;
        default:
            return ReturnUnavailable;
        }
    }

    int LuaGetState(int index)
    {
        Patches::EnsureInitialized();
        return ToLua(Patches::GetState(index));
    }

    int LuaToggle(int index)
    {
        Patches::EnsureInitialized();
        return ToLua(Patches::Toggle(index));
    }
}

// Dedicated server: a toggle needs only one of its patterns. Must be called before any other export.
extern "C" __declspec(dllexport) int dbr_use_server_rules(void*)
{
    Patches::UseServerRules();
    return ReturnTrue;
}

// Installs the overlay hooks. true if they are installed, false if they failed.
extern "C" __declspec(dllexport) int dbr_overlay_start(void*)
{
    return Overlay::Start() ? ReturnTrue : ReturnFalse;
}

// Each module exports dbr_state_<id> and dbr_toggle_<id>. The parameter is the lua_State, which is never used.
#define DBR_MODULE_EXPORTS(index, id)                                                                                   \
    extern "C" __declspec(dllexport) int dbr_state_##id(void*)                                                          \
    {                                                                                                                  \
        return LuaGetState(index);                                                                                      \
    }                                                                                                                  \
    extern "C" __declspec(dllexport) int dbr_toggle_##id(void*)                                                         \
    {                                                                                                                  \
        return LuaToggle(index);                                                                                        \
    }

DBR_MODULE_EXPORTS(Patches::SurfaceAngle, surface_angle)
DBR_MODULE_EXPORTS(Patches::NoSnapping, no_snapping)
DBR_MODULE_EXPORTS(Patches::OverlappingBases, overlapping_bases)
DBR_MODULE_EXPORTS(Patches::OverlappingBuildings, overlapping_buildings)
DBR_MODULE_EXPORTS(Patches::WaterBuilding, water_building)
DBR_MODULE_EXPORTS(Patches::MidAirBuilding, mid_air_building)
DBR_MODULE_EXPORTS(Patches::CloseToPalbox, close_to_palbox)
