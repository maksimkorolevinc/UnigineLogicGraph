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

Write-Host ""
Write-Host "Now launch UNIGINE Editor for '$ProjectDir'." -ForegroundColor Cyan
Write-Host "The 'Logic Graph' tab will appear automatically (or via menu Windows -> Logic Graph)." -ForegroundColor Cyan
