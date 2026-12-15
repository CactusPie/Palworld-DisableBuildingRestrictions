-- Which building restrictions the server disables: true = disabled (no restriction), false = normal game rules.
-- Changes are picked up within 10 seconds, without restarting the server.
--
-- The server checks every placement it receives. Players also need the client version of the mod, with the
-- same toggles enabled, because their own game checks the placement preview before sending it.
return {
    AnySurfaceAngle = true,
    -- Where a piece snaps is decided by the building player's game, so this likely does nothing on a server
    NoSnapping = true,
    OverlappingBases = true,
    OverlappingBuildings = true,
    WaterBuilding = true,
    -- Also keeps unsupported buildings from collapsing after they are placed
    MidAirBuilding = true,
    BuildingCloseToPalbox = true,
}
