# Build etn_gen.dll (worldgen hook) + injector.exe
# Requires: llvm-mingw (clang) and MinHook sources.
# Usage: .\build.ps1 -Clang <path\to\clang.exe> -MinHook <path\to\minhook>
param(
    [string]$Clang = "clang",
    [string]$MinHook = "$PSScriptRoot\..\third_party\minhook"
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$core = "$root\src\core"
$inj  = "$root\src\inject"
$out  = "$root\build"
New-Item -ItemType Directory -Force -Path $out | Out-Null
$env:TMP = "$out\tmp"; $env:TEMP = "$out\tmp"
New-Item -ItemType Directory -Force -Path "$out\tmp" | Out-Null

$coreSrc = @('df.c','namednoise.c','md5.c','biome.c','surface.c','wg_load.c','vendor\noise.c','vendor\cJSON.c') | ForEach-Object { "$core\$_" }
$mhSrc   = @('src\hook.c','src\buffer.c','src\trampoline.c','src\hde\hde64.c') | ForEach-Object { "$MinHook\$_" }

Write-Host "[1/2] etn_gen.dll" -ForegroundColor Cyan
& $Clang -O2 -shared -o "$out\etn_gen.dll" "$inj\etn_gen.c" @coreSrc @mhSrc `
    -I"$core" -I"$MinHook\include" -I"$MinHook\src"
if ($LASTEXITCODE -ne 0) { throw "etn_gen.dll build failed" }

Write-Host "[2/2] injector.exe" -ForegroundColor Cyan
& $Clang -O2 -o "$out\injector.exe" "$inj\injector.c"
if ($LASTEXITCODE -ne 0) { throw "injector.exe build failed" }

Write-Host "Built: $out\etn_gen.dll , $out\injector.exe" -ForegroundColor Green