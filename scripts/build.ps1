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

function Resolve-QtPrefix {
	param([string]$ExplicitDir)
	if ($ExplicitDir) {
		return $ExplicitDir
	}
	$candidates = @(
		$env:QT_DIR,
		"C:\Qt\6.5.3\msvc2019_64",
		"Z:\Qt\6.5.3\msvc2019_64"
	)
	foreach ($candidate in $candidates) {
		if ($candidate -and (Test-Path (Join-Path $candidate "lib\cmake\Qt6\Qt6Config.cmake"))) {
			return $candidate
		}
	}
	return "C:\Qt\6.5.3\msvc2019_64"
}

function Resolve-UnigineSdk {
	param([string]$ExplicitDir)
	if ($ExplicitDir) {
		return $ExplicitDir
	}

	$candidates = New-Object System.Collections.Generic.List[string]
	if ($env:UNIGINE_SDK_DIR) {
		$candidates.Add($env:UNIGINE_SDK_DIR)
	}

	if ($env:APPDATA) {
		$browserJsonPath = Join-Path $env:APPDATA "unigine\browser.json"
		try {
			if (Test-Path $browserJsonPath) {
				$browserCfg = Get-Content -Raw -Encoding UTF8 $browserJsonPath | ConvertFrom-Json
				if ($browserCfg.sdk -and $browserCfg.sdk.installed) {
					$defaultKey = $browserCfg.sdk.default
					if ($defaultKey -and $browserCfg.sdk.installed.PSObject.Properties[$defaultKey]) {
						$candidates.Add([string]$browserCfg.sdk.installed.$defaultKey)
					}
					foreach ($prop in $browserCfg.sdk.installed.PSObject.Properties) {
						$candidates.Add([string]$prop.Value)
					}
				}
			}
		} catch {
			Write-Warning "Failed to read '${browserJsonPath}': $($_.Exception.Message)"
		}
	}

	if ($env:LOCALAPPDATA) {
		$localSdksDir = Join-Path $env:LOCALAPPDATA "unigine\browser\sdks"
		$candidates.Add((Join-Path $localSdksDir "community_windows_2.22_bin"))
		if (Test-Path $localSdksDir) {
			Get-ChildItem $localSdksDir -Directory -Filter "community_windows_2.22*_bin" -ErrorAction SilentlyContinue |
				Sort-Object Name -Descending |
				ForEach-Object { $candidates.Add($_.FullName) }
		}
	}

	foreach ($candidate in $candidates) {
		if ($candidate -and (Test-Path (Join-Path $candidate "include\editor\UniginePlugin.h"))) {
			return $candidate
		}
	}

	return (Join-Path $env:LOCALAPPDATA "unigine\browser\sdks\community_windows_2.22_bin")
}

function Find-VisualStudioInstall {
	$vsWhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
	if (-not (Test-Path $vsWhere)) {
		return $null
	}
	$vsPath = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
	if ($LASTEXITCODE -eq 0 -and $vsPath) {
		return ($vsPath | Select-Object -First 1).Trim()
	}
	return $null
}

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

$QtDir = Resolve-QtPrefix -ExplicitDir $QtDir
$UnigineSdkDir = Resolve-UnigineSdk -ExplicitDir $UnigineSdkDir

# Add Python user Scripts (where pip-installed cmake/ninja live) to PATH if present
if ($env:APPDATA) {
	$pyUserScripts = Join-Path $env:APPDATA "Python\Python313\Scripts"
	if (Test-Path $pyUserScripts) {
		$env:PATH = "$pyUserScripts;$env:PATH"
	}
}

# Discover Visual Studio / Build Tools bundled CMake, Ninja, and vcvars64.bat
$vsInstallPath = Find-VisualStudioInstall
if ($vsInstallPath) {
	$vsCmakeBin = Join-Path $vsInstallPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
	$vsNinjaDir = Join-Path $vsInstallPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
	if ((-not (Get-Command cmake -ErrorAction SilentlyContinue)) -and (Test-Path (Join-Path $vsCmakeBin "cmake.exe"))) {
		$env:PATH = "$vsCmakeBin;$env:PATH"
	}
	if ((-not (Get-Command ninja -ErrorAction SilentlyContinue)) -and (Test-Path (Join-Path $vsNinjaDir "ninja.exe"))) {
		$env:PATH = "$vsNinjaDir;$env:PATH"
	}
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
	throw "CMake not found in PATH. Install CMake (e.g. 'pip install cmake' or 'winget install Kitware.CMake') or VS C++ CMake tools."
}
if (-not (Test-Path $QtDir)) {
	throw "Qt directory not found: '$QtDir'. Run .\scripts\setup_qt.ps1 first or pass -QtDir."
}
if (-not (Test-Path (Join-Path $UnigineSdkDir "include\editor\UniginePlugin.h"))) {
	throw "UNIGINE SDK Editor headers not found under '$UnigineSdkDir'. Pass -UnigineSdkDir."
}

$doubleFlag = if ($FloatPrecision) { "OFF" } else { "ON" }

# Configure MSVC toolchain if cl.exe is not already in PATH
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
	$vcvars64 = if ($vsInstallPath) { Join-Path $vsInstallPath "VC\Auxiliary\Build\vcvars64.bat" } else { "" }
	if ($vcvars64 -and (Test-Path $vcvars64)) {
		Import-CmdBatchEnvironment -BatchFile $vcvars64
	} elseif ($PortableMsvcDir -and (Test-Path (Join-Path $PortableMsvcDir "VC\Tools\MSVC"))) {
		$msvcRoot = (Get-ChildItem (Join-Path $PortableMsvcDir "VC\Tools\MSVC") -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
		$sdkRoot = Join-Path $PortableMsvcDir "Windows Kits\10"
		$sdkVer = (Get-ChildItem (Join-Path $sdkRoot "Include") -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name

		$env:PATH = "$msvcRoot\bin\Hostx64\x64;$sdkRoot\bin\$sdkVer\x64;$QtDir\bin;$env:PATH"
		$env:INCLUDE = "$msvcRoot\include;$sdkRoot\Include\$sdkVer\ucrt;$sdkRoot\Include\$sdkVer\shared;$sdkRoot\Include\$sdkVer\um;$sdkRoot\Include\$sdkVer\winrt;$sdkRoot\Include\$sdkVer\cppwinrt"
		$env:LIB = "$msvcRoot\lib\x64;$sdkRoot\Lib\$sdkVer\ucrt\x64;$sdkRoot\Lib\$sdkVer\um\x64"
	}
}

$useNinja = ($null -ne (Get-Command cl.exe -ErrorAction SilentlyContinue)) -and ($null -ne (Get-Command ninja -ErrorAction SilentlyContinue))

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

Write-Host ""
Write-Host "Build succeeded! Plugin binaries:" -ForegroundColor Green
Get-ChildItem $outDir -Filter "*.dll" | ForEach-Object { Write-Host "  $($_.FullName)" -ForegroundColor Yellow }
