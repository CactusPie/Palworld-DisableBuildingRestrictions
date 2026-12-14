# Builds DisableBuildingRestrictions.dll and assembles the UE4SS mod in dist/DisableBuildingRestrictions,
# plus dist/DisableBuildingRestrictions-UE4SS.zip. Requires CMake and the MSVC x64 build tools.
param(
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"

$root = $PSScriptRoot
$buildDir = Join-Path $root "build"
$distDir = Join-Path $root "dist"
$modName = "DisableBuildingRestrictions"
$modDir = Join-Path $distDir $modName

cmake -S (Join-Path $root "native") -B $buildDir -A x64
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

cmake --build $buildDir --config $Configuration
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

if (Test-Path $modDir) { Remove-Item $modDir -Recurse -Force }
Copy-Item (Join-Path $root "Mod\$modName") $modDir -Recurse
Copy-Item (Join-Path $buildDir "$Configuration\$modName.dll") (Join-Path $modDir "Scripts")

$zip = Join-Path $distDir "$modName-UE4SS.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $modDir -DestinationPath $zip

Write-Host "Mod folder: $modDir"
Write-Host "Archive:    $zip"
