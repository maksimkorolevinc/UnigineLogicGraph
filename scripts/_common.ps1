function Test-SafePath {
	param([string]$Path)
	if ([string]::IsNullOrWhiteSpace($Path)) {
		return $false
	}
	try {
		return ([System.IO.File]::Exists($Path) -or [System.IO.Directory]::Exists($Path))
	} catch {
		return $false
	}
}

function Join-PathSafe {
	param(
		[string]$Base,
		[string]$Child
	)
	if ([string]::IsNullOrWhiteSpace($Base)) {
		return $Child
	}
	return [System.IO.Path]::Combine($Base, $Child)
}

function Clean-UserPathInput {
	param([string]$Raw)
	if ([string]::IsNullOrWhiteSpace($Raw)) {
		return ""
	}
	$p = $Raw.Trim()
	if (($p.StartsWith('"') -and $p.EndsWith('"')) -or ($p.StartsWith("'") -and $p.EndsWith("'"))) {
		if ($p.Length -ge 2) {
			$p = $p.Substring(1, $p.Length - 2).Trim()
		}
	}
	# Convert Git Bash / MSYS2 style drive path (/c/Users/...) to Windows (C:\Users\...)
	if ($p -match '^/([a-zA-Z])/(.*)$') {
		$drive = $Matches[1].ToUpperInvariant()
		$rest = $Matches[2] -replace '/', '\'
		$p = "${drive}:\${rest}"
	} elseif ($p -match '^/([a-zA-Z])$') {
		$drive = $Matches[1].ToUpperInvariant()
		$p = "${drive}:\"
	}
	return $p
}

function Refresh-ProcessPath {
	$parts = New-Object System.Collections.Generic.List[string]
	foreach ($scope in @('Machine', 'User')) {
		try {
			$val = [Environment]::GetEnvironmentVariable('Path', $scope)
			if ($val) {
				foreach ($item in ($val -split ';')) {
					$t = $item.Trim()
					if ($t -and -not ($parts -contains $t)) {
						$parts.Add($t)
					}
				}
			}
		} catch {
			# Ignore inaccessible registry env scope
		}
	}
	if ($env:PATH) {
		foreach ($item in ($env:PATH -split ';')) {
			$t = $item.Trim()
			if ($t -and -not ($parts -contains $t)) {
				$parts.Add($t)
			}
		}
	}
	if ($parts.Count -gt 0) {
		$env:PATH = ($parts -join ';')
	}
}

function Find-VisualStudioInstall {
	$vsWhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
	if (-not (Test-SafePath $vsWhere)) {
		return $null
	}
	try {
		$vsPath = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
		if ($LASTEXITCODE -eq 0 -and $vsPath) {
			return ($vsPath | Select-Object -First 1).Trim()
		}
	} catch {
		return $null
	}
	return $null
}

function Add-CommonToolPaths {
	# Add pip user/local Python Scripts directories (newest Python versions first)
	$scriptRoots = New-Object System.Collections.Generic.List[string]
	foreach ($baseDir in @(
		$(if ($env:APPDATA) { Join-Path $env:APPDATA "Python" } else { $null }),
		$(if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA "Programs\Python" } else { $null })
	)) {
		if (Test-SafePath $baseDir) {
			try {
				Get-ChildItem -LiteralPath $baseDir -Directory -Filter "Python*" -ErrorAction SilentlyContinue |
					Sort-Object Name -Descending |
					ForEach-Object {
						$sp = Join-Path $_.FullName "Scripts"
						if (Test-SafePath $sp) {
							$scriptRoots.Add($sp)
						}
					}
			} catch {
				# Ignore inaccessible directory
			}
		}
	}
	foreach ($sp in $scriptRoots) {
		if (-not (($env:PATH -split ';') -contains $sp)) {
			$env:PATH = "$sp;$env:PATH"
		}
	}

	# Add Visual Studio / Build Tools bundled CMake and Ninja if missing from PATH
	$vsInstallPath = Find-VisualStudioInstall
	if ($vsInstallPath) {
		$vsCmakeBin = Join-Path $vsInstallPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
		$vsNinjaDir = Join-Path $vsInstallPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
		if ((-not (Get-Command cmake -ErrorAction SilentlyContinue)) -and (Test-SafePath (Join-Path $vsCmakeBin "cmake.exe"))) {
			$env:PATH = "$vsCmakeBin;$env:PATH"
		}
		if ((-not (Get-Command ninja -ErrorAction SilentlyContinue)) -and (Test-SafePath (Join-Path $vsNinjaDir "ninja.exe"))) {
			$env:PATH = "$vsNinjaDir;$env:PATH"
		}
	}
}

function Find-PythonCommand {
	$probes = @(
		@{ Exe = "python"; PrefixArgs = @() },
		@{ Exe = "py"; PrefixArgs = @("-3") },
		@{ Exe = "python3"; PrefixArgs = @() }
	)
	foreach ($probe in $probes) {
		$cmd = Get-Command $probe.Exe -ErrorAction SilentlyContinue
		if (-not $cmd) {
			continue
		}
		$prefix = @($probe.PrefixArgs)
		try {
			$verOut = & $cmd.Source @prefix -c "import sys; print('{}.{}.{}'.format(sys.version_info[0], sys.version_info[1], sys.version_info[2]))" 2>$null
			if ($LASTEXITCODE -eq 0 -and $verOut -match '^3\.') {
				$disp = if ($prefix.Count -gt 0) { "$($probe.Exe) $($prefix -join ' ') (Python $($verOut.Trim()))" } else { "$($probe.Exe) (Python $($verOut.Trim()))" }
				return [pscustomobject]@{
					Exe        = $cmd.Source
					PrefixArgs = $prefix
					Version    = $verOut.Trim()
					Display    = $disp
				}
			}
		} catch {
			# Ignore Windows Store stub or broken python alias
		}
	}
	return $null
}

function Test-QtPrefix {
	param([string]$Path)
	$clean = Clean-UserPathInput $Path
	if ([string]::IsNullOrWhiteSpace($clean)) {
		return $false
	}
	return (Test-SafePath (Join-PathSafe $clean "lib\cmake\Qt6\Qt6Config.cmake"))
}

function Find-QtPrefixCandidates {
	param(
		[string]$RepoRoot = "",
		[string]$ExplicitDir = ""
	)
	$rawCandidates = New-Object System.Collections.Generic.List[string]
	if ($ExplicitDir) { $rawCandidates.Add((Clean-UserPathInput $ExplicitDir)) }
	if ($env:QT_DIR) { $rawCandidates.Add((Clean-UserPathInput $env:QT_DIR)) }
	$rawCandidates.Add("C:\Qt\6.5.3\msvc2019_64")
	$rawCandidates.Add("D:\Qt\6.5.3\msvc2019_64")
	$rawCandidates.Add("Z:\Qt\6.5.3\msvc2019_64")
	if ($env:USERPROFILE) {
		$rawCandidates.Add((Join-Path $env:USERPROFILE "Qt\6.5.3\msvc2019_64"))
	}
	if ($RepoRoot) {
		$rawCandidates.Add((Join-Path $RepoRoot ".deps\Qt\6.5.3\msvc2019_64"))
	}

	$seen = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
	$valid = New-Object System.Collections.Generic.List[string]
	foreach ($cand in $rawCandidates) {
		if (-not $cand) { continue }
		$norm = $cand.TrimEnd('\', '/')
		if ($seen.Add($norm) -and (Test-QtPrefix $norm)) {
			$valid.Add($norm)
		}
	}
	return $valid
}

function Resolve-QtPrefix {
	param(
		[string]$RepoRoot = "",
		[string]$ExplicitDir = ""
	)
	$cleanExplicit = Clean-UserPathInput $ExplicitDir
	if ($cleanExplicit) {
		return $cleanExplicit
	}
	$found = @(Find-QtPrefixCandidates -RepoRoot $RepoRoot)
	if ($found.Count -gt 0) {
		return $found[0]
	}
	return "C:\Qt\6.5.3\msvc2019_64"
}

function Test-UnigineSdk {
	param([string]$Path)
	$clean = Clean-UserPathInput $Path
	if ([string]::IsNullOrWhiteSpace($clean)) {
		return $false
	}
	return (Test-SafePath (Join-PathSafe $clean "include\editor\UniginePlugin.h"))
}

function Find-UnigineSdkCandidates {
	param([string]$ExplicitDir = "")

	$rawCandidates = New-Object System.Collections.Generic.List[string]
	if ($ExplicitDir) { $rawCandidates.Add((Clean-UserPathInput $ExplicitDir)) }
	if ($env:UNIGINE_SDK_DIR) { $rawCandidates.Add((Clean-UserPathInput $env:UNIGINE_SDK_DIR)) }

	if ($env:APPDATA) {
		$browserJsonPath = Join-Path $env:APPDATA "unigine\browser.json"
		try {
			if (Test-SafePath $browserJsonPath) {
				$browserCfg = Get-Content -Raw -Encoding UTF8 $browserJsonPath -ErrorAction Stop | ConvertFrom-Json
				if ($browserCfg.sdk -and $browserCfg.sdk.installed) {
					$defaultKey = $browserCfg.sdk.default
					if ($defaultKey -and $browserCfg.sdk.installed.PSObject.Properties[$defaultKey]) {
						$rawCandidates.Add((Clean-UserPathInput ([string]$browserCfg.sdk.installed.$defaultKey)))
					}
					foreach ($prop in $browserCfg.sdk.installed.PSObject.Properties) {
						$rawCandidates.Add((Clean-UserPathInput ([string]$prop.Value)))
					}
				}
			}
		} catch {
			# Ignore unreadable/unusual browser.json
		}
	}

	if ($env:LOCALAPPDATA) {
		$localSdksDir = Join-Path $env:LOCALAPPDATA "unigine\browser\sdks"
		$rawCandidates.Add((Join-Path $localSdksDir "community_windows_2.22_bin"))
		if (Test-SafePath $localSdksDir) {
			try {
				Get-ChildItem -LiteralPath $localSdksDir -Directory -Filter "*2.22*" -ErrorAction SilentlyContinue |
					Sort-Object Name -Descending |
					ForEach-Object { $rawCandidates.Add($_.FullName) }
				Get-ChildItem -LiteralPath $localSdksDir -Directory -ErrorAction SilentlyContinue |
					Sort-Object Name -Descending |
					ForEach-Object { $rawCandidates.Add($_.FullName) }
			} catch {
				# Ignore inaccessible sdks directory
			}
		}
	}

	$seen = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
	$valid = New-Object System.Collections.Generic.List[string]
	foreach ($cand in $rawCandidates) {
		if (-not $cand) { continue }
		$norm = $cand.TrimEnd('\', '/')
		if ($seen.Add($norm) -and (Test-UnigineSdk $norm)) {
			$valid.Add($norm)
		}
	}
	return $valid
}

function Resolve-UnigineSdk {
	param([string]$ExplicitDir = "")
	$cleanExplicit = Clean-UserPathInput $ExplicitDir
	if ($cleanExplicit) {
		return $cleanExplicit
	}
	$found = @(Find-UnigineSdkCandidates)
	if ($found.Count -gt 0) {
		return $found[0]
	}
	if ($env:LOCALAPPDATA) {
		return (Join-Path $env:LOCALAPPDATA "unigine\browser\sdks\community_windows_2.22_bin")
	}
	return ""
}

function Find-UnigineProjectsFromBrowser {
	$results = New-Object System.Collections.Generic.List[string]
	if (-not $env:APPDATA) {
		return $results
	}
	$browserJsonPath = Join-Path $env:APPDATA "unigine\browser.json"
	$rawPaths = New-Object System.Collections.Generic.List[string]
	try {
		if (Test-SafePath $browserJsonPath) {
			$browserCfg = Get-Content -Raw -Encoding UTF8 $browserJsonPath -ErrorAction Stop | ConvertFrom-Json
			if ($browserCfg.projects) {
				if ($browserCfg.projects -is [System.Collections.IEnumerable] -and -not ($browserCfg.projects -is [string])) {
					foreach ($entry in $browserCfg.projects) {
						if ($entry -is [string]) {
							$rawPaths.Add($entry)
						} elseif ($entry.PSObject) {
							foreach ($propName in @("path", "root_path", "dir", "directory", "location")) {
								if ($entry.PSObject.Properties[$propName] -and $entry.$propName) {
									$rawPaths.Add([string]$entry.$propName)
								}
							}
						}
					}
				} elseif ($browserCfg.projects.PSObject) {
					foreach ($prop in $browserCfg.projects.PSObject.Properties) {
						$val = $prop.Value
						if ($val -is [string]) {
							$rawPaths.Add($val)
						} elseif ($val -and $val.PSObject) {
							foreach ($propName in @("path", "root_path", "dir", "directory", "location")) {
								if ($val.PSObject.Properties[$propName] -and $val.$propName) {
									$rawPaths.Add([string]$val.$propName)
								}
							}
						}
					}
				}
			}
		}
	} catch {
		return $results
	}

	$seen = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
	foreach ($rp in $rawPaths) {
		$clean = Clean-UserPathInput $rp
		if (-not $clean) { continue }
		$norm = $clean.TrimEnd('\', '/')
		if ($seen.Add($norm) -and (Test-SafePath (Join-Path $norm "bin")) -and (Test-SafePath (Join-Path $norm "data"))) {
			$results.Add($norm)
		}
	}
	return $results
}

function Get-UnigineProjectPrecision {
	param([string]$ProjectDir)
	$cleanDir = Clean-UserPathInput $ProjectDir
	if (-not $cleanDir -or -not (Test-SafePath $cleanDir)) {
		return [pscustomobject]@{ Precision = "Unknown"; Source = "project directory missing" }
	}

	# 1. C# project files (.csproj) are authoritative when present
	$csprojs = @(Get-ChildItem -LiteralPath $cleanDir -Filter "*.csproj" -File -ErrorAction SilentlyContinue)
	foreach ($csproj in $csprojs) {
		try {
			$text = Get-Content -Raw -Encoding UTF8 $csproj.FullName
			if ($text -match 'UNIGINE_DOUBLE' -or $text -match 'UnigineSharp_double_x64') {
				return [pscustomobject]@{ Precision = "Double"; Source = $csproj.Name }
			}
			if ($text -match 'UnigineSharp_x64') {
				return [pscustomobject]@{ Precision = "Float"; Source = $csproj.Name }
			}
		} catch {
			# Ignore unreadable csproj
		}
	}

	# 2. launch_editor.bat points directly to Editor_double_x64.exe or Editor_x64.exe
	$launchBat = Join-Path $cleanDir "launch_editor.bat"
	if (Test-SafePath $launchBat) {
		try {
			$batText = Get-Content -Raw -Encoding UTF8 $launchBat
			if ($batText -match 'Editor_double_x64') {
				return [pscustomobject]@{ Precision = "Double"; Source = "launch_editor.bat" }
			}
			if ($batText -match 'Editor_x64') {
				return [pscustomobject]@{ Precision = "Float"; Source = "launch_editor.bat" }
			}
		} catch {
			# Ignore unreadable batch file
		}
	}

	# 3. Fallback: inspect bin/ executables if only one precision binary exists
	$binDir = Join-Path $cleanDir "bin"
	$hasDouble = Test-SafePath (Join-Path $binDir "Editor_double_x64.exe")
	$hasFloat = Test-SafePath (Join-Path $binDir "Editor_x64.exe")
	if ($hasDouble -and -not $hasFloat) {
		return [pscustomobject]@{ Precision = "Double"; Source = "bin\Editor_double_x64.exe" }
	}
	if ($hasFloat -and -not $hasDouble) {
		return [pscustomobject]@{ Precision = "Float"; Source = "bin\Editor_x64.exe" }
	}

	return [pscustomobject]@{ Precision = "Unknown"; Source = "ambiguous (both or neither precision binaries detected)" }
}

function Get-RunningUnigineEditors {
	param([string]$ProjectDir = "")
	$names = @("Editor_double_x64", "Editor_x64", "Editor_double_x64d", "Editor_x64d")
	$procs = @(Get-Process -Name $names -ErrorAction SilentlyContinue)
	if (-not $ProjectDir -or $procs.Count -eq 0) {
		return $procs
	}

	$normProj = (Clean-UserPathInput $ProjectDir).TrimEnd('\', '/')
	$filtered = New-Object System.Collections.Generic.List[object]
	foreach ($p in $procs) {
		$exePath = $null
		try {
			$exePath = $p.Path
		} catch {
			$exePath = $null
		}
		if (-not $exePath) {
			$filtered.Add($p)
		} elseif ($exePath.StartsWith($normProj + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
			$filtered.Add($p)
		}
	}
	return $filtered
}

function Ensure-QtNodesSubmodule {
	param([string]$RepoRoot)
	$cmakeFile = Join-Path $RepoRoot "third_party\nodeeditor\CMakeLists.txt"
	if (Test-SafePath $cmakeFile) {
		return $true
	}

	$gitCmd = Get-Command git -ErrorAction SilentlyContinue
	if (-not $gitCmd) {
		throw "Submodule 'third_party/nodeeditor' is missing and 'git' was not found in PATH. Clone with: git clone --recursive ..."
	}

	Write-Host "Submodule third_party/nodeeditor is missing; running git submodule update --init --recursive..." -ForegroundColor Yellow
	& $gitCmd.Source -C $RepoRoot submodule update --init --recursive
	if ($LASTEXITCODE -ne 0 -or -not (Test-SafePath $cmakeFile)) {
		throw "Failed to initialize 'third_party/nodeeditor' submodule. Ensure internet access and run: git submodule update --init --recursive"
	}
	return $true
}

function Test-LaunchedFromExplorer {
	if ($env:MSYSTEM) {
		return $false
	}
	if (-not ($env:LG_CMDLINE -match '(?i)/c\s+')) {
		return $false
	}
	try {
		$me = Get-CimInstance Win32_Process -Filter "ProcessId = $PID" -ErrorAction Stop
		if ($me -and $me.ParentProcessId) {
			$cmdProc = Get-CimInstance Win32_Process -Filter "ProcessId = $($me.ParentProcessId)" -ErrorAction Stop
			if ($cmdProc -and $cmdProc.ParentProcessId) {
				$grandParent = Get-CimInstance Win32_Process -Filter "ProcessId = $($cmdProc.ParentProcessId)" -ErrorAction Stop
				if ($grandParent -and $grandParent.Name -ieq "explorer.exe") {
					return $true
				}
			}
		}
	} catch {
		return $false
	}
	return $false
}
