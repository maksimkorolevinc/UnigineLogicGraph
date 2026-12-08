param(
	[ValidateSet("Release", "Debug", "RelWithDebInfo")]
	[string]$Config = "Release",
	[string]$QtDir = "Z:\Qt\6.5.3\msvc2019_64",
	[string]$UnigineSdkDir = "$env:LOCALAPPDATA\unigine\browser\sdks\community_windows_2.22_bin",
	[string]$PortableMsvcDir = "Z:\msvc",
	[switch]$FloatPrecision
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repoRoot "build"

# Add Python user Scripts (where pip-installed cmake/ninja live) to PATH if present
$pyUserScripts = Join-Path $env:APPDATA "Python\Python313\Scripts"
if (Test-Path $pyUserScripts) {
	$env:PATH = "$pyUserScripts;$env:PATH"
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
	throw "CMake not found in PATH. Install CMake (e.g. 'pip install cmake' or 'winget install Kitware.CMake')."
}
if (-not (Test-Path $QtDir)) {
	throw "Qt directory not found: '$QtDir'. Run .\scripts\setup_qt.ps1 first or pass -QtDir."
}
if (-not (Test-Path (Join-Path $UnigineSdkDir "include\editor\UniginePlugin.h"))) {
	throw "UNIGINE SDK Editor headers not found under '$UnigineSdkDir'. Pass -UnigineSdkDir."
}

$doubleFlag = if ($FloatPrecision) { "OFF" } else { "ON" }

# Prefer portable MSVC + Ninja if present and cl.exe isn't already configured
$useNinja = $false
if ((Test-Path (Join-Path $PortableMsvcDir "VC\Tools\MSVC")) -and (Get-Command ninja -ErrorAction SilentlyContinue)) {
	$msvcRoot = (Get-ChildItem (Join-Path $PortableMsvcDir "VC\Tools\MSVC") -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
	$sdkRoot = Join-Path $PortableMsvcDir "Windows Kits\10"
	$sdkVer = (Get-ChildItem (Join-Path $sdkRoot "Include") -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name

	$env:PATH = "$msvcRoot\bin\Hostx64\x64;$sdkRoot\bin\$sdkVer\x64;$QtDir\bin;$env:PATH"
	$env:INCLUDE = "$msvcRoot\include;$sdkRoot\Include\$sdkVer\ucrt;$sdkRoot\Include\$sdkVer\shared;$sdkRoot\Include\$sdkVer\um;$sdkRoot\Include\$sdkVer\winrt;$sdkRoot\Include\$sdkVer\cppwinrt"
	$env:LIB = "$msvcRoot\lib\x64;$sdkRoot\Lib\$sdkVer\ucrt\x64;$sdkRoot\Lib\$sdkVer\um\x64"
	$useNinja = $true
}

Write-Host "Configuring CMake ($Config, UNIGINE_DOUBLE=$doubleFlag)..." -ForegroundColor Cyan
if ($useNinja) {
	cmake -S $repoRoot -B $buildDir `
		-G Ninja `
		"-DCMAKE_BUILD_TYPE=$Config" `
		"-DCMAKE_CXX_COMPILER=cl.exe" `
		"-DCMAKE_PREFIX_PATH=$QtDir" `
		"-DUNIGINE_SDK_DIR=$UnigineSdkDir" `
		"-DUNIGINE_DOUBLE=$doubleFlag"
	if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

	Write-Host "Building CustomLogicGraph_editorplugin ($Config)..." -ForegroundColor Cyan
	cmake --build $buildDir --target CustomLogicGraph_editorplugin --parallel
	if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} else {
	cmake -S $repoRoot -B $buildDir `
		-A x64 `
		"-DCMAKE_PREFIX_PATH=$QtDir" `
		"-DUNIGINE_SDK_DIR=$UnigineSdkDir" `
		"-DUNIGINE_DOUBLE=$doubleFlag"
	if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

	Write-Host "Building CustomLogicGraph_editorplugin ($Config)..." -ForegroundColor Cyan
	cmake --build $buildDir --config $Config --target CustomLogicGraph_editorplugin --parallel
	if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$outDir = Join-Path $buildDir "bin\plugins\Custom\LogicGraph\$Config"
if (-not (Test-Path $outDir)) {
	$outDir = Join-Path $buildDir "bin\plugins\Custom\LogicGraph"
}

Write-Host ""
Write-Host "Build succeeded! Plugin binaries:" -ForegroundColor Green
Get-ChildItem $outDir -Filter "*.dll" | ForEach-Object { Write-Host "  $($_.FullName)" -ForegroundColor Yellow }
