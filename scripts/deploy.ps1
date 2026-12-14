param(
	[Parameter(Mandatory = $true)]
	[string]$ProjectDir,
	[ValidateSet("Release", "Debug", "RelWithDebInfo")]
	[string]$Config = "Release",
	[ValidateSet("Auto", "Double", "Float", "All")]
	[string]$Precision = "Auto"
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot

. (Join-Path $PSScriptRoot "_common.ps1")

$ProjectDir = Clean-UserPathInput $ProjectDir
if (-not $ProjectDir -or -not (Test-Path $ProjectDir)) {
	throw "UNIGINE project directory not found: '$ProjectDir'."
}

$srcDir = Join-Path $repoRoot "build\bin\plugins\Custom\LogicGraph\$Config"
if (-not (Test-Path $srcDir)) {
	$srcDir = Join-Path $repoRoot "build\bin\plugins\Custom\LogicGraph"
}

$allDlls = @(Get-ChildItem $srcDir -Filter "*_editorplugin_*.dll" -ErrorAction SilentlyContinue)
if ($allDlls.Count -eq 0) {
	throw "Built plugin DLL not found in '$srcDir'. Run .\scripts\build.ps1 (or .\install.bat) first."
}

$doubleDlls = @($allDlls | Where-Object { $_.Name -like "*_double_*" })
$floatDlls = @($allDlls | Where-Object { $_.Name -notlike "*_double_*" })

$targetPrecision = $Precision
if ($Precision -eq "Auto") {
	$projInfo = Get-UnigineProjectPrecision -ProjectDir $ProjectDir
	if ($projInfo.Precision -in @("Double", "Float")) {
		$targetPrecision = $projInfo.Precision
		Write-Host "Detected project precision: $targetPrecision (from $($projInfo.Source))" -ForegroundColor DarkGray
	} else {
		$targetPrecision = "All"
	}
}

$dllsToCopy = @()
switch ($targetPrecision) {
	"Double" {
		if ($doubleDlls.Count -eq 0) {
			throw "Project '$ProjectDir' uses Double precision (Editor_double_x64), but only Float plugin DLL was found in '$srcDir'. Rebuild without -FloatPrecision: .\scripts\build.ps1 -Config $Config"
		}
		$dllsToCopy = $doubleDlls
	}
	"Float" {
		if ($floatDlls.Count -eq 0) {
			throw "Project '$ProjectDir' uses Float precision (Editor_x64), but only Double plugin DLL was found in '$srcDir'. Rebuild with -FloatPrecision: .\scripts\build.ps1 -Config $Config -FloatPrecision"
		}
		$dllsToCopy = $floatDlls
	}
	default {
		$dllsToCopy = $allDlls
	}
}

$runningEditors = @(Get-RunningUnigineEditors -ProjectDir $ProjectDir)
if ($runningEditors.Count -gt 0) {
	Write-Warning "UNIGINE Editor appears to be running for this project. If DLL copy fails, close UNIGINE Editor and re-run deploy."
}

$destDir = Join-Path $ProjectDir "bin\plugins\Custom\LogicGraph"
New-Item -ItemType Directory -Path $destDir -Force | Out-Null

foreach ($dll in $dllsToCopy) {
	try {
		Copy-Item $dll.FullName -Destination $destDir -Force -ErrorAction Stop
		Write-Host "Copied $($dll.Name) -> $destDir" -ForegroundColor Green
	} catch {
		throw "Failed to copy '$($dll.Name)' to '$destDir' (file may be locked by a running UNIGINE Editor). Close UNIGINE Editor and retry. Details: $($_.Exception.Message)"
	}
}

$catalogsSrc = Join-Path $repoRoot "catalogs"
if (Test-Path $catalogsSrc) {
	$catalogsDest = Join-Path $destDir "catalogs"
	New-Item -ItemType Directory -Path $catalogsDest -Force | Out-Null
	Get-ChildItem $catalogsSrc -Filter "*.json" | ForEach-Object {
		Copy-Item $_.FullName -Destination $catalogsDest -Force
		Write-Host "Copied catalog $($_.Name) -> $catalogsDest" -ForegroundColor Green
	}
}

$examplesSrc = Join-Path $repoRoot "examples"
if (Test-Path $examplesSrc) {
	$graphsDest = Join-Path $ProjectDir "data\logic_graphs"
	New-Item -ItemType Directory -Path $graphsDest -Force | Out-Null
	Get-ChildItem $examplesSrc -Filter "*.ugraph" | ForEach-Object {
		Copy-Item $_.FullName -Destination $graphsDest -Force
		Write-Host "Copied sample graph $($_.Name) -> $graphsDest" -ForegroundColor Green
	}
}

$indexerProj = Join-Path $repoRoot "tools\UnigineApiIndexer\UnigineApiIndexer.csproj"
if (Test-Path $indexerProj) {
	$indexerOutDir = Join-Path $repoRoot "tools\UnigineApiIndexer\bin\Release\net8.0"
	$indexerDll = Join-Path $indexerOutDir "UnigineApiIndexer.dll"
	$indexerProg = Join-Path $repoRoot "tools\UnigineApiIndexer\Program.cs"
	$needsBuild = (-not (Test-Path $indexerDll)) -or ((Get-Item $indexerProg).LastWriteTimeUtc -gt (Get-Item $indexerDll).LastWriteTimeUtc)
	if ($needsBuild) {
		if (Get-Command dotnet -ErrorAction SilentlyContinue) {
			& dotnet build $indexerProj -c Release --nologo | Out-Null
		} else {
			Write-Host "Note: .NET SDK not found; skipping optional UnigineApiIndexer build (built-in UNIGINE 2.22 catalog is already deployed)." -ForegroundColor DarkYellow
		}
	}
	if (Test-Path $indexerDll) {
		$toolDest = Join-Path $destDir "tools\UnigineApiIndexer"
		New-Item -ItemType Directory -Path $toolDest -Force | Out-Null
		foreach ($fname in @("UnigineApiIndexer.dll", "UnigineApiIndexer.runtimeconfig.json", "UnigineApiIndexer.deps.json")) {
			$srcFile = Join-Path $indexerOutDir $fname
			if (Test-Path $srcFile) {
				Copy-Item $srcFile -Destination $toolDest -Force
			}
		}
		Write-Host "Copied UnigineApiIndexer -> $toolDest" -ForegroundColor Green
	}
}

Write-Host ""
Write-Host "Now launch UNIGINE Editor for '$ProjectDir'." -ForegroundColor Cyan
Write-Host "The 'Logic Graph' tab will appear automatically (or via menu Windows -> Logic Graph)." -ForegroundColor Cyan
