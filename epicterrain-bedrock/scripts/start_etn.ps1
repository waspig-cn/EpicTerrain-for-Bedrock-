# EpicTerrain local server launcher (build + persistent inject)
# Usage: .\start_etn.ps1 -Server <BDS dir> [-Clang <clang.exe>] [-MinHook <minhook dir>]
# Then connect a Bedrock client to 127.0.0.1:19132 (offline mode).
param(
    [Parameter(Mandatory=$true)][string]$Server,
    [string]$Clang = "clang",
    [string]$MinHook = "$PSScriptRoot\..\third_party\minhook"
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$core = "$root\src\core"
$inj  = "$root\src\inject"
$out  = "$root\build"
$env:TMP = "$out\tmp"; $env:TEMP = "$out\tmp"
New-Item -ItemType Directory -Force -Path "$out\tmp" | Out-Null

Write-Host "[1/3] Building etn_gen.dll + injector.exe ..." -ForegroundColor Cyan
& "$PSScriptRoot\build.ps1" -Clang $Clang -MinHook $MinHook

Write-Host "[2/3] Configuring server ..." -ForegroundColor Cyan
$props = "$Server\server.properties"
(Get-Content $props -Raw) -replace 'transport=.*', 'transport=nethernet' `
  -replace 'client-side-chunk-generation-enabled=.*', 'client-side-chunk-generation-enabled=false' `
  -replace 'view-distance=.*', 'view-distance=32' `
  -replace 'texturepack-required=.*', 'texturepack-required=false' `
  | Set-Content $props -NoNewline
Copy-Item "$out\etn_gen.dll" $Server -Force

Write-Host "[3/3] Starting BDS + persistent inject ..." -ForegroundColor Cyan
Write-Host "      Connect: 127.0.0.1:19132 (offline). Close window / Ctrl+C to stop." -ForegroundColor Green
$env:ETN_WAIT = 'persist'
& "$out\injector.exe" "$Server\bedrock_server.exe" $Server "$Server\etn_gen.dll"