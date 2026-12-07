param(
	[string]$OutputDir = "Z:\Qt",
	[string]$QtVersion = "6.5.3",
	[string]$Arch = "win64_msvc2019_64"
)

$ErrorActionPreference = "Stop"

Write-Host "Installing aqtinstall (if needed)..." -ForegroundColor Cyan
python -m pip install --upgrade aqtinstall

Write-Host "Downloading Qt $QtVersion ($Arch) to $OutputDir ..." -ForegroundColor Cyan
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
python -m aqt install-qt windows desktop $QtVersion $Arch -O $OutputDir

$qtPrefix = Join-Path $OutputDir "$QtVersion\msvc2019_64"
Write-Host ""
Write-Host "Done! Qt prefix path:" -ForegroundColor Green
Write-Host "  $qtPrefix" -ForegroundColor Yellow
