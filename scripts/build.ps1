param(
	[ValidateSet("Release", "Debug", "RelWithDebInfo")]
	[string]$Config = "Release",
	[string]$QtDir = "",
	[string]$UnigineSdkDir = "",
	[string]$PortableMsvcDir = "Z:\msvc",
	[switch]$FloatPrecision
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repoRoot "build"

. (Join-Path $PSScriptRoot "_common.ps1")

function Import-CmdBatchEnvironment {
	param([string]$BatchFile)
	$tempCmd = Join-Path ([IO.Path]::GetTempPath()) ("vcvars_" + [Guid]::NewGuid().ToString("N") + ".cmd")
	try {
		@(
			"@echo off"
			"call `"$BatchFile`" >nul 2>&1"
			"if errorlevel 1 exit /b %errorlevel%"
			"set"
		) | Set-Content -Path $tempCmd -Encoding ASCII

		$envLines = & cmd.exe /d /c $tempCmd
		if ($LASTEXITCODE -ne 0) {
			throw "Environment batch '$BatchFile' failed with exit code $LASTEXITCODE."
		}
		foreach ($line in $envLines) {
			$eqIdx = $line.IndexOf('=')
			if ($eqIdx -gt 0) {
				$name = $line.Substring(0, $eqIdx)
				$value = $line.Substring($eqIdx + 1)
				[Environment]::SetEnvironmentVariable($name, $value, 'Process')
			}
		}
	} finally {
		Remove-Item $tempCmd -Force -ErrorAction SilentlyContinue
	}
}

$QtDir = Resolve-QtPrefix -RepoRoot $repoRoot -ExplicitDir $QtDir
$UnigineSdkDir = Resolve-UnigineSdk -ExplicitDir $UnigineSdkDir
$PortableMsvcDir = Clean-UserPathInput $PortableMsvcDir

Add-CommonToolPaths
Ensure-QtNodesSubmodule -RepoRoot $repoRoot | Out-Null

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
	throw "CMake not found in PATH. Install CMake (e.g. 'winget install Kitware.CMake') or VS C++ CMake tools, or run install.bat."
}
if (-not (Test-QtPrefix $QtDir)) {
	throw "Valid Qt 6.5.x MSVC prefix not found at '$QtDir' (missing lib\cmake\Qt6\Qt6Config.cmake). Run .\scripts\setup_qt.ps1 or .\install.bat, or pass -QtDir <path>\6.5.3\msvc2019_64."
}
if (-not (Test-UnigineSdk $UnigineSdkDir)) {
	throw "UNIGINE SDK Editor headers not found under '$UnigineSdkDir' (missing include\editor\UniginePlugin.h). Pass -UnigineSdkDir."
}

$doubleFlag = if ($FloatPrecision) { "OFF" } else { "ON" }

# Configure MSVC toolchain if cl.exe is not already in PATH
$vsInstallPath = Find-VisualStudioInstall
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
	$vcvars64 = if ($vsInstallPath) { Join-Path $vsInstallPath "VC\Auxiliary\Build\vcvars64.bat" } else { "" }
	if ($vcvars64 -and (Test-Path $vcvars64)) {
		Import-CmdBatchEnvironment -BatchFile $vcvars64
	} elseif ($PortableMsvcDir -and (Test-SafePath (Join-PathSafe $PortableMsvcDir "VC\Tools\MSVC"))) {
		$msvcRoot = (Get-ChildItem (Join-Path $PortableMsvcDir "VC\Tools\MSVC") -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
		$sdkRoot = Join-Path $PortableMsvcDir "Windows Kits\10"
		$sdkVer = (Get-ChildItem (Join-Path $sdkRoot "Include") -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name

		$env:PATH = "$msvcRoot\bin\Hostx64\x64;$sdkRoot\bin\$sdkVer\x64;$QtDir\bin;$env:PATH"
		$env:INCLUDE = "$msvcRoot\include;$sdkRoot\Include\$sdkVer\ucrt;$sdkRoot\Include\$sdkVer\shared;$sdkRoot\Include\$sdkVer\um;$sdkRoot\Include\$sdkVer\winrt;$sdkRoot\Include\$sdkVer\cppwinrt"
		$env:LIB = "$msvcRoot\lib\x64;$sdkRoot\Lib\$sdkVer\ucrt\x64;$sdkRoot\Lib\$sdkVer\um\x64"
	}
}

$useNinja = ($null -ne (Get-Command cl.exe -ErrorAction SilentlyContinue)) -and ($null -ne (Get-Command ninja -ErrorAction SilentlyContinue))

# Clear stale CMake cache if switching between Ninja and Visual Studio generators
$cacheFile = Join-Path $buildDir "CMakeCache.txt"
if (Test-Path $cacheFile) {
	$genLine = Get-Content $cacheFile -ErrorAction SilentlyContinue | Where-Object { $_ -like "CMAKE_GENERATOR:INTERNAL=*" } | Select-Object -First 1
	if ($genLine) {
		$cachedGen = $genLine.Substring("CMAKE_GENERATOR:INTERNAL=".Length).Trim()
		$cachedIsNinja = ($cachedGen -eq "Ninja")
		if ($cachedIsNinja -ne $useNinja) {
			Write-Host "CMake generator changed ($cachedGen -> $(if ($useNinja) { 'Ninja' } else { 'Visual Studio' })); resetting build cache..." -ForegroundColor Yellow
			Remove-Item $cacheFile -Force -ErrorAction SilentlyContinue
			Remove-Item (Join-Path $buildDir "CMakeFiles") -Recurse -Force -ErrorAction SilentlyContinue
		}
	}
}

Write-Host "Using Qt:          $QtDir" -ForegroundColor DarkGray
Write-Host "Using UNIGINE SDK: $UnigineSdkDir" -ForegroundColor DarkGray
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

$builtDlls = @(Get-ChildItem $outDir -Filter "*_editorplugin_*.dll" -ErrorAction SilentlyContinue)
if ($FloatPrecision) {
	$builtDlls = @($builtDlls | Where-Object { $_.Name -notlike "*_double_*" })
} else {
	$builtDlls = @($builtDlls | Where-Object { $_.Name -like "*_double_*" })
}

Write-Host ""
Write-Host "Build succeeded! Plugin binaries:" -ForegroundColor Green
foreach ($dll in $builtDlls) {
	Write-Host "  $($dll.FullName)" -ForegroundColor Yellow
}
