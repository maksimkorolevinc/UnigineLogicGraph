param(
	[Parameter(Mandatory = $true)]
	[string]$ProjectDir,
	[ValidateSet("Release", "Debug", "RelWithDebInfo")]
	[string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$srcDir = Join-Path $repoRoot "build\bin\plugins\Custom\LogicGraph\$Config"
if (-not (Test-Path $srcDir)) {
	$srcDir = Join-Path $repoRoot "build\bin\plugins\Custom\LogicGraph"
}

$dlls = Get-ChildItem $srcDir -Filter "*_editorplugin_*.dll" -ErrorAction SilentlyContinue
if (-not $dlls) {
	throw "Built plugin DLL not found in '$srcDir'. Run .\scripts\build.ps1 first."
}

$destDir = Join-Path $ProjectDir "bin\plugins\Custom\LogicGraph"
New-Item -ItemType Directory -Path $destDir -Force | Out-Null

foreach ($dll in $dlls) {
	Copy-Item $dll.FullName -Destination $destDir -Force
	Write-Host "Copied $($dll.Name) -> $destDir" -ForegroundColor Green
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
	if ($needsBuild -and (Get-Command dotnet -ErrorAction SilentlyContinue)) {
		& dotnet build $indexerProj -c Release --nologo | Out-Null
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
