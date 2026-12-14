param(
	[string]$OutputDir = "C:\Qt",
	[string]$QtVersion = "6.5.3",
	[string]$Arch = "win64_msvc2019_64",
	[switch]$Force
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "_common.ps1")

$OutputDir = Clean-UserPathInput $OutputDir
$qtPrefix = Join-Path $OutputDir "$QtVersion\msvc2019_64"

if (-not $Force -and (Test-QtPrefix $qtPrefix)) {
	Write-Host "Qt $QtVersion ($Arch) is already installed at '$qtPrefix'. Skipping download (use -Force to reinstall)." -ForegroundColor Green
	exit 0
}

$py = Find-PythonCommand
if (-not $py) {
	throw "Python 3 was not found in PATH. Install Python 3 first (e.g. 'winget install Python.Python.3.12' or from https://www.python.org/downloads/) and retry."
}

$pyExe = $py.Exe
$pyPrefix = @($py.PrefixArgs)
Write-Host "Using $($py.Display)" -ForegroundColor DarkGray

Write-Host "Installing / updating aqtinstall..." -ForegroundColor Cyan
& $pyExe @pyPrefix -m pip install --upgrade aqtinstall
if ($LASTEXITCODE -ne 0) {
	throw "Failed to install aqtinstall via pip (exit code $LASTEXITCODE)."
}

Write-Host "Downloading Qt $QtVersion ($Arch) to $OutputDir ..." -ForegroundColor Cyan
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
& $pyExe @pyPrefix -m aqt install-qt windows desktop $QtVersion $Arch -O $OutputDir
if ($LASTEXITCODE -ne 0) {
	throw "aqt install-qt failed with exit code $LASTEXITCODE."
}

if (-not (Test-QtPrefix $qtPrefix)) {
	throw "Qt installation completed, but Qt6Config.cmake was not found under '$qtPrefix'."
}

Write-Host ""
Write-Host "Done! Qt prefix path:" -ForegroundColor Green
Write-Host "  $qtPrefix" -ForegroundColor Yellow
