# Builds DisableBuildingRestrictions.dll and assembles both versions of the UE4SS mod:
#   dist/DisableBuildingRestrictions          game (client) version: hotkeys and overlay
#   dist/Server/DisableBuildingRestrictions   dedicated server version: toggles from config.lua
# plus a zip of each. Requires CMake and the MSVC x64 build tools.
param(
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"

$root = $PSScriptRoot
$buildDir = Join-Path $root "build"
$distDir = Join-Path $root "dist"
$modName = "DisableBuildingRestrictions"
$dll = Join-Path $buildDir "$Configuration\$modName.dll"

cmake -S (Join-Path $root "native") -B $buildDir -A x64
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

cmake --build $buildDir --config $Configuration
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

function New-ModPackage([string]$source, [string]$destination, [string]$zip) {
    if (Test-Path $destination) { Remove-Item $destination -Recurse -Force }
    New-Item -ItemType Directory -Force (Split-Path $destination) | Out-Null
    Copy-Item $source $destination -Recurse
    Copy-Item $dll (Join-Path $destination "Scripts")

    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path $destination -DestinationPath $zip

    Write-Host "Mod folder: $destination"
    Write-Host "Archive:    $zip"
}

New-ModPackage (Join-Path $root "Mod\$modName") (Join-Path $distDir $modName) (Join-Path $distDir "$modName-UE4SS.zip")
New-ModPackage (Join-Path $root "ServerMod\$modName") (Join-Path $distDir "Server\$modName") (Join-Path $distDir "$modName-UE4SS-Server.zip")
