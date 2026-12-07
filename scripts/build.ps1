param(
	[ValidateSet("Release", "Debug", "RelWithDebInfo")]
	[string]$Config = "Release",
	[string]$QtDir = "Z:\Qt\6.5.3\msvc2019_64",
	[string]$UnigineSdkDir = "$env:LOCALAPPDATA\unigine\browser\sdks\community_windows_2.22_bin",
	[switch]$FloatPrecision
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repoRoot "build"

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
	throw "CMake not found in PATH. Install CMake (e.g. 'winget install Kitware.CMake') and reopen your terminal."
}
if (-not (Test-Path $QtDir)) {
	throw "Qt directory not found: '$QtDir'. Run .\scripts\setup_qt.ps1 first or pass -QtDir."
}
if (-not (Test-Path (Join-Path $UnigineSdkDir "include\editor\UniginePlugin.h"))) {
	throw "UNIGINE SDK Editor headers not found under '$UnigineSdkDir'. Pass -UnigineSdkDir."
}

$doubleFlag = if ($FloatPrecision) { "OFF" } else { "ON" }

Write-Host "Configuring CMake ($Config, UNIGINE_DOUBLE=$doubleFlag)..." -ForegroundColor Cyan
cmake -S $repoRoot -B $buildDir `
	-A x64 `
	-DCMAKE_PREFIX_PATH="$QtDir" `
	-DUNIGINE_SDK_DIR="$UnigineSdkDir" `
	-DUNIGINE_DOUBLE=$doubleFlag

Write-Host "Building CustomLogicGraph_editorplugin ($Config)..." -ForegroundColor Cyan
cmake --build $buildDir --config $Config --target CustomLogicGraph_editorplugin --parallel

$outDir = Join-Path $buildDir "bin\plugins\Custom\LogicGraph\$Config"
if (-not (Test-Path $outDir)) {
	$outDir = Join-Path $buildDir "bin\plugins\Custom\LogicGraph"
}

Write-Host ""
Write-Host "Build succeeded! Plugin binaries:" -ForegroundColor Green
Get-ChildItem $outDir -Filter "*.dll" | ForEach-Object { Write-Host "  $($_.FullName)" -ForegroundColor Yellow }
