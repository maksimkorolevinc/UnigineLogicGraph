param(
	[ValidateSet("Release", "Debug", "RelWithDebInfo")]
	[string]$Config = "Release",
	[string]$QtDir = "",
	[string]$UnigineSdkDir = "",
	[string]$ProjectDir = "",
	[ValidateSet("Auto", "Double", "Float")]
	[string]$Precision = "Auto",
	[switch]$SkipDeploy,
	[switch]$RunTests,
	[switch]$CheckOnly,
	[switch]$NonInteractive
)

$ErrorActionPreference = "Stop"
try {
	$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
	[Console]::OutputEncoding = $utf8NoBom
	[Console]::InputEncoding = $utf8NoBom
} catch {
	# Ignore console encoding errors in non-interactive/redirected hosts
}

$repoRoot = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "_common.ps1")

function Write-Banner {
	Write-Host ""
	Write-Host "============================================================" -ForegroundColor Cyan
	Write-Host "  UnigineLogicGraph — Мастер настройки и установки плагина" -ForegroundColor Cyan
	Write-Host "============================================================" -ForegroundColor Cyan
	Write-Host ""
}

function Write-StepHeader {
	param([string]$Title)
	Write-Host ""
	Write-Host ">>> $Title" -ForegroundColor Cyan
}

function Write-Ok {
	param([string]$Text)
	Write-Host "  [OK] $Text" -ForegroundColor Green
}

function Write-WarnLine {
	param([string]$Text)
	Write-Host "  [!]  $Text" -ForegroundColor Yellow
}

function Write-ErrLine {
	param([string]$Text)
	Write-Host "  [X]  $Text" -ForegroundColor Red
}

function Read-YesNo {
	param(
		[string]$Prompt,
		[bool]$DefaultYes = $true
	)
	$hint = if ($DefaultYes) { "[Y/n]" } else { "[y/N]" }
	while ($true) {
		$ans = (Read-Host "$Prompt $hint").Trim()
		if ([string]::IsNullOrEmpty($ans)) {
			return $DefaultYes
		}
		switch -Regex ($ans.ToLowerInvariant()) {
			'^(y|yes|д|да)$' { return $true }
			'^(n|no|н|нет)$' { return $false }
			default { Write-Host "  Введите Y (да) или N (нет)." -ForegroundColor Yellow }
		}
	}
}

try {
	Write-Banner
	Refresh-ProcessPath
	Add-CommonToolPaths

	$QtDir = Clean-UserPathInput $QtDir
	$UnigineSdkDir = Clean-UserPathInput $UnigineSdkDir
	$ProjectDir = Clean-UserPathInput $ProjectDir

	$missingRequired = $false

	# -------------------------------------------------------------------------
	# Шаг 1/5 — Проверка окружения
	# -------------------------------------------------------------------------
	Write-StepHeader "Шаг 1/5 — Проверка окружения и зависимостей"

	# 1.1 Submodule third_party/nodeeditor
	$nodeEditorCmake = Join-Path $repoRoot "third_party\nodeeditor\CMakeLists.txt"
	if (Test-Path $nodeEditorCmake) {
		Write-Ok "Сабмодуль QtNodes (third_party/nodeeditor) найден."
	} elseif ($CheckOnly) {
		Write-ErrLine "Сабмодуль third_party/nodeeditor отсутствует. Запустите: git submodule update --init --recursive"
		$missingRequired = $true
	} else {
		Ensure-QtNodesSubmodule -RepoRoot $repoRoot | Out-Null
		Write-Ok "Сабмодуль QtNodes успешно подтянут."
	}

	# 1.2 MSVC C++ (Visual Studio / Build Tools / portable)
	$hasCl = $null -ne (Get-Command cl.exe -ErrorAction SilentlyContinue)
	$vsPath = Find-VisualStudioInstall
	$hasPortableMsvc = Test-SafePath (Join-PathSafe "Z:\msvc" "VC\Tools\MSVC")
	if ($hasCl -or $vsPath -or $hasPortableMsvc) {
		$msvcDesc = if ($vsPath) { $vsPath } elseif ($hasCl) { "cl.exe в PATH" } else { "Z:\msvc" }
		Write-Ok "MSVC C++ найден ($msvcDesc)."
	} else {
		Write-ErrLine "Не найден компилятор MSVC C++ (Visual Studio 2022 / Build Tools с C++)."
		if ($CheckOnly -or $NonInteractive) {
			$missingRequired = $true
		} else {
			$wingetCmd = Get-Command winget -ErrorAction SilentlyContinue
			if ($wingetCmd -and (Read-YesNo "Установить Visual Studio 2022 Build Tools (Desktop C++) через winget?" $true)) {
				Write-Host "  Запускаем установку Build Tools (это может занять несколько минут)..." -ForegroundColor Cyan
				& $wingetCmd.Source install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" --accept-package-agreements --accept-source-agreements
				Refresh-ProcessPath
				Add-CommonToolPaths
				$vsPath = Find-VisualStudioInstall
			}
			if (-not $vsPath -and -not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
				throw "Установите Visual Studio 2022 (или Build Tools) с рабочей нагрузкой 'Разработка классических приложений на C++' и перезапустите install.bat."
			}
			Write-Ok "MSVC C++ готов к работе."
		}
	}

	# 1.3 CMake
	$cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
	if ($cmakeCmd) {
		$cmakeVer = (& $cmakeCmd.Source --version 2>$null | Select-Object -First 1)
		Write-Ok "CMake найден: $cmakeVer"
	} else {
		Write-ErrLine "CMake не найден в PATH (нужен CMake >= 3.21)."
		if ($CheckOnly -or $NonInteractive) {
			$missingRequired = $true
		} else {
			$wingetCmd = Get-Command winget -ErrorAction SilentlyContinue
			if ($wingetCmd -and (Read-YesNo "Установить CMake автоматически через winget?" $true)) {
				& $wingetCmd.Source install Kitware.CMake --accept-package-agreements --accept-source-agreements
				Refresh-ProcessPath
				Add-CommonToolPaths
				$cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
			}
			if (-not $cmakeCmd) {
				throw "Установите CMake (winget install Kitware.CMake) и перезапустите терминал / install.bat."
			}
			Write-Ok "CMake успешно установлен."
		}
	}

	# 1.4 UNIGINE 2.22 SDK
	$resolvedSdk = ""
	if ($UnigineSdkDir) {
		if (Test-UnigineSdk $UnigineSdkDir) {
			$resolvedSdk = $UnigineSdkDir
			Write-Ok "UNIGINE SDK (указан вручную): $resolvedSdk"
		} else {
			Write-ErrLine "Указанный UNIGINE SDK невалиден (нет include\editor\UniginePlugin.h): $UnigineSdkDir"
			if ($CheckOnly -or $NonInteractive) {
				$missingRequired = $true
			}
		}
	} else {
		$sdkCandidates = @(Find-UnigineSdkCandidates)
		if ($sdkCandidates.Count -eq 1) {
			$resolvedSdk = $sdkCandidates[0]
			Write-Ok "UNIGINE SDK найден: $resolvedSdk"
		} elseif ($sdkCandidates.Count -gt 1) {
			if ($CheckOnly -or $NonInteractive) {
				$resolvedSdk = $sdkCandidates[0]
				Write-Ok "UNIGINE SDK найден (выбран первый): $resolvedSdk"
			} else {
				Write-Host "  Найдено несколько UNIGINE SDK:" -ForegroundColor Cyan
				for ($i = 0; $i -lt $sdkCandidates.Count; $i++) {
					Write-Host "    [$($i + 1)] $($sdkCandidates[$i])"
				}
				while (-not $resolvedSdk) {
					$pick = (Read-Host "  Выберите номер SDK [1-$($sdkCandidates.Count), Enter = 1]").Trim()
					if ([string]::IsNullOrEmpty($pick)) { $pick = "1" }
					$idx = 0
					if ([int]::TryParse($pick, [ref]$idx) -and $idx -ge 1 -and $idx -le $sdkCandidates.Count) {
						$resolvedSdk = $sdkCandidates[$idx - 1]
					} else {
						Write-WarnLine "Введите число от 1 до $($sdkCandidates.Count)."
					}
				}
				Write-Ok "Выбран UNIGINE SDK: $resolvedSdk"
			}
		} else {
			Write-ErrLine "UNIGINE 2.22 SDK не найден автоматически."
		}
	}

	if (-not $resolvedSdk) {
		if ($CheckOnly -or $NonInteractive) {
			$missingRequired = $true
		} else {
			Write-Host "  Обычно SDK лежит в: %LOCALAPPDATA%\unigine\browser\sdks\community_windows_2.22_bin" -ForegroundColor DarkGray
			while (-not $resolvedSdk) {
				$manualSdk = Clean-UserPathInput (Read-Host "  Перетащите папку UNIGINE 2.22 SDK сюда или введите путь")
				if (Test-UnigineSdk $manualSdk) {
					$resolvedSdk = $manualSdk
				} else {
					Write-WarnLine "В '$manualSdk' нет файла include\editor\UniginePlugin.h. Проверьте путь к корню SDK."
				}
			}
			Write-Ok "UNIGINE SDK: $resolvedSdk"
		}
	}

	# 1.5 Qt 6.5.3 (win64_msvc2019_64)
	$resolvedQt = ""
	if ($QtDir) {
		if (Test-QtPrefix $QtDir) {
			$resolvedQt = $QtDir
			Write-Ok "Qt 6.5.3 (указан вручную): $resolvedQt"
		} else {
			Write-ErrLine "Указанный Qt не подходит (нет lib\cmake\Qt6\Qt6Config.cmake): $QtDir"
			if ($CheckOnly -or $NonInteractive) {
				$missingRequired = $true
			}
		}
	} else {
		$qtCandidates = @(Find-QtPrefixCandidates -RepoRoot $repoRoot)
		if ($qtCandidates.Count -eq 1) {
			$resolvedQt = $qtCandidates[0]
			Write-Ok "Qt 6.5.3 найден: $resolvedQt"
		} elseif ($qtCandidates.Count -gt 1) {
			if ($CheckOnly -or $NonInteractive) {
				$resolvedQt = $qtCandidates[0]
				Write-Ok "Qt 6.5.3 найден (выбран первый): $resolvedQt"
			} else {
				Write-Host "  Найдено несколько установок Qt 6.5.3:" -ForegroundColor Cyan
				for ($i = 0; $i -lt $qtCandidates.Count; $i++) {
					Write-Host "    [$($i + 1)] $($qtCandidates[$i])"
				}
				while (-not $resolvedQt) {
					$pick = (Read-Host "  Выберите номер Qt [1-$($qtCandidates.Count), Enter = 1]").Trim()
					if ([string]::IsNullOrEmpty($pick)) { $pick = "1" }
					$idx = 0
					if ([int]::TryParse($pick, [ref]$idx) -and $idx -ge 1 -and $idx -le $qtCandidates.Count) {
						$resolvedQt = $qtCandidates[$idx - 1]
					} else {
						Write-WarnLine "Введите число от 1 до $($qtCandidates.Count)."
					}
				}
				Write-Ok "Выбран Qt: $resolvedQt"
			}
		} else {
			Write-ErrLine "Qt 6.5.3 (msvc2019_64) не найден."
		}
	}

	if (-not $resolvedQt) {
		if ($CheckOnly -or $NonInteractive) {
			$missingRequired = $true
		} else {
			while (-not $resolvedQt) {
				Write-Host ""
				Write-Host "  Qt 6.5.3 нужен той же версии, что в UNIGINE 2.22 Editor. Как поступим?" -ForegroundColor Cyan
				Write-Host "    [1] Скачать автоматически в C:\Qt\6.5.3\msvc2019_64 (через setup_qt.ps1)"
				Write-Host "    [2] Указать путь к уже установленному Qt 6.5.3 (msvc2019_64)"
				Write-Host "    [3] Выйти"
				$choice = (Read-Host "  Ваш выбор [1-3, Enter = 1]").Trim()
				if ([string]::IsNullOrEmpty($choice)) { $choice = "1" }

				if ($choice -eq "1") {
					$pyCmd = Find-PythonCommand
					if (-not $pyCmd) {
						Write-WarnLine "Для скачивания Qt через setup_qt.ps1 нужен Python 3."
						$wingetCmd = Get-Command winget -ErrorAction SilentlyContinue
						if ($wingetCmd -and (Read-YesNo "Установить Python 3.12 автоматически через winget?" $true)) {
							& $wingetCmd.Source install Python.Python.3.12 --accept-package-agreements --accept-source-agreements
							Refresh-ProcessPath
							Add-CommonToolPaths
							$pyCmd = Find-PythonCommand
						}
					}
					if (-not $pyCmd) {
						Write-ErrLine "Python 3 не найден. Установите Python 3 и выберите пункт [1] снова или выберите [2]."
						continue
					}
					$qtOutBase = Clean-UserPathInput (Read-Host "  Куда установить Qt? [Enter = C:\Qt]")
					if (-not $qtOutBase) { $qtOutBase = "C:\Qt" }
					& (Join-Path $PSScriptRoot "setup_qt.ps1") -OutputDir $qtOutBase
					if ($LASTEXITCODE -eq 0) {
						$cand = Join-Path $qtOutBase "6.5.3\msvc2019_64"
						if (Test-QtPrefix $cand) {
							$resolvedQt = $cand
						}
					}
				} elseif ($choice -eq "2") {
					$manualQt = Clean-UserPathInput (Read-Host "  Введите путь к Qt (например C:\Qt\6.5.3\msvc2019_64)")
					if (Test-QtPrefix $manualQt) {
						$resolvedQt = $manualQt
					} else {
						Write-WarnLine "В '$manualQt' не найден lib\cmake\Qt6\Qt6Config.cmake."
					}
				} elseif ($choice -eq "3") {
					throw "Установка отменена пользователем на этапе настройки Qt."
				} else {
					Write-WarnLine "Введите 1, 2 или 3."
				}
			}
			Write-Ok "Qt 6.5.3 готов: $resolvedQt"
		}
	}

	# 1.6 Optional tools status (.NET 8 SDK + Python)
	$dotnetCmd = Get-Command dotnet -ErrorAction SilentlyContinue
	if ($dotnetCmd) {
		$dotnetVer = (& $dotnetCmd.Source --version 2>$null | Select-Object -First 1)
		Write-Ok ".NET SDK найден ($dotnetVer) — индексатор C#-API проекта будет собран."
	} else {
		Write-WarnLine ".NET 8 SDK не найден (опционально: нужен только для 'Tools -> Index Project C#'; базовый каталог UNIGINE 2.22 заработает и так)."
	}

	if ($CheckOnly) {
		Write-Host ""
		if ($missingRequired) {
			Write-ErrLine "Проверка окружения выявила недостающие компоненты."
			exit 1
		}
		Write-Ok "Все обязательные компоненты найдены! Можно запускать install.bat без -CheckOnly."
		exit 0
	}

	if ($missingRequired) {
		throw "Не хватает обязательных зависимостей (см. ошибки выше)."
	}

	# -------------------------------------------------------------------------
	# Шаг 2/5 — Выбор проекта UNIGINE и точности (Double / Float)
	# -------------------------------------------------------------------------
	Write-StepHeader "Шаг 2/5 — Проект UNIGINE и точность координат (Double / Float)"

	$selectedProject = ""
	if ($SkipDeploy) {
		Write-Host "  Деплой пропущен (-SkipDeploy): плагин будет только собран." -ForegroundColor DarkGray
	} elseif ($ProjectDir) {
		if (-not (Test-Path $ProjectDir)) {
			throw "Указанная папка проекта UNIGINE не найдена: '$ProjectDir'"
		}
		$selectedProject = $ProjectDir
		Write-Ok "Целевой проект UNIGINE: $selectedProject"
	} elseif (-not $NonInteractive) {
		$discoveredProjects = @(Find-UnigineProjectsFromBrowser)
		if ($discoveredProjects.Count -gt 0) {
			Write-Host "  Найдены проекты UNIGINE из SDK Browser:" -ForegroundColor Cyan
			for ($i = 0; $i -lt $discoveredProjects.Count; $i++) {
				Write-Host "    [$($i + 1)] $($discoveredProjects[$i])"
			}
			Write-Host "    [P] Указать другую папку проекта (можно перетащить сюда)"
			Write-Host "    [Enter] Пропустить установку в проект — только собрать плагин"

			while ($true) {
				$ans = (Read-Host "  Выберите проект").Trim()
				if ([string]::IsNullOrEmpty($ans)) {
					break
				}
				if ($ans.ToLowerInvariant() -eq "p") {
					$manualProj = Clean-UserPathInput (Read-Host "  Путь к папке проекта UNIGINE")
					if ($manualProj -and (Test-SafePath (Join-Path $manualProj "bin")) -and (Test-SafePath (Join-Path $manualProj "data"))) {
						$selectedProject = $manualProj
						break
					}
					Write-WarnLine "Папка '$manualProj' не похожа на проект UNIGINE (ожидаются подпапки bin\ и data\)."
					continue
				}
				$idx = 0
				if ([int]::TryParse($ans, [ref]$idx) -and $idx -ge 1 -and $idx -le $discoveredProjects.Count) {
					$selectedProject = $discoveredProjects[$idx - 1]
					break
				}
				$cleanedAns = Clean-UserPathInput $ans
				if ($cleanedAns -and (Test-SafePath (Join-Path $cleanedAns "bin")) -and (Test-SafePath (Join-Path $cleanedAns "data"))) {
					$selectedProject = $cleanedAns
					break
				}
				Write-WarnLine "Введите номер из списка, корректный путь к проекту (с bin\ и data\) или нажмите Enter."
			}
		} else {
			Write-Host "  Укажите папку вашего проекта UNIGINE (можно перетащить папку из Проводника)," -ForegroundColor DarkGray
			Write-Host "  или просто нажмите Enter, чтобы только собрать DLL без установки в проект." -ForegroundColor DarkGray
			while ($true) {
				$manualProj = Clean-UserPathInput (Read-Host "  Путь к проекту UNIGINE [Enter = пропустить деплой]")
				if ([string]::IsNullOrEmpty($manualProj)) {
					break
				}
				if ((Test-SafePath (Join-Path $manualProj "bin")) -and (Test-SafePath (Join-Path $manualProj "data"))) {
					$selectedProject = $manualProj
					break
				}
				Write-WarnLine "В '$manualProj' не найдены подпапки bin\ и data\. Укажите корень проекта UNIGINE."
			}
		}

		if ($selectedProject) {
			Write-Ok "Выбран проект: $selectedProject"
		} else {
			Write-Host "  Деплой в проект пропущен (соберём только DLL)." -ForegroundColor DarkGray
		}
	}

	# Precision resolution (Double vs Float)
	$resolvedPrecision = $Precision
	if ($resolvedPrecision -eq "Auto") {
		if ($selectedProject) {
			$projInfo = Get-UnigineProjectPrecision -ProjectDir $selectedProject
			if ($projInfo.Precision -in @("Double", "Float")) {
				Write-Ok "Автоопределение точности проекта: $($projInfo.Precision) (по $($projInfo.Source))"
				if ($NonInteractive) {
					$resolvedPrecision = $projInfo.Precision
				} else {
					Write-Host "    [Enter] Оставить $($projInfo.Precision)"
					Write-Host "    [1] Double (Editor_double_x64.exe)"
					Write-Host "    [2] Float  (Editor_x64.exe)"
					$pPick = (Read-Host "  Точность сборки").Trim()
					if ([string]::IsNullOrEmpty($pPick)) {
						$resolvedPrecision = $projInfo.Precision
					} elseif ($pPick -eq "1") {
						$resolvedPrecision = "Double"
					} elseif ($pPick -eq "2") {
						$resolvedPrecision = "Float"
					} else {
						Write-WarnLine "Нераспознанный ввод; используем $($projInfo.Precision)."
						$resolvedPrecision = $projInfo.Precision
					}
				}
			} else {
				Write-WarnLine "Не удалось однозначно определить Double/Float для проекта ($($projInfo.Source))."
			}
		}

		if ($resolvedPrecision -eq "Auto") {
			if ($NonInteractive) {
				$resolvedPrecision = "Double"
				Write-Host "  Точность по умолчанию: Double (Editor_double_x64.exe)" -ForegroundColor DarkGray
			} else {
				Write-Host "  Выберите точность координат вашего проекта UNIGINE:" -ForegroundColor Cyan
				Write-Host "    [1] Double (Editor_double_x64.exe — стандарт для 2.22, по умолчанию)"
				Write-Host "    [2] Float  (Editor_x64.exe)"
				while ($resolvedPrecision -eq "Auto") {
					$pPick = (Read-Host "  Ваш выбор [1/2, Enter = 1]").Trim()
					if ([string]::IsNullOrEmpty($pPick) -or $pPick -eq "1") {
						$resolvedPrecision = "Double"
					} elseif ($pPick -eq "2") {
						$resolvedPrecision = "Float"
					} else {
						Write-WarnLine "Введите 1 или 2."
					}
				}
			}
		}
	}
	Write-Ok "Режим сборки: $Config / $resolvedPrecision"

	# -------------------------------------------------------------------------
	# Шаг 3/5 — Сборка плагина
	# -------------------------------------------------------------------------
	Write-StepHeader "Шаг 3/5 — Сборка плагина UnigineLogicGraph"

	Write-Host "  Конфигурация : $Config ($resolvedPrecision)" -ForegroundColor DarkGray
	Write-Host "  Qt 6.5.3     : $resolvedQt" -ForegroundColor DarkGray
	Write-Host "  UNIGINE SDK  : $resolvedSdk" -ForegroundColor DarkGray
	Write-Host "  Проект       : $(if ($selectedProject) { $selectedProject } else { '<не выбран, только сборка>' })" -ForegroundColor DarkGray

	if (-not $NonInteractive) {
		if (-not (Read-YesNo "Начать сборку с этими параметрами?" $true)) {
			throw "Сборка отменена пользователем."
		}
	}

	$buildParams = @{
		Config         = $Config
		QtDir          = $resolvedQt
		UnigineSdkDir  = $resolvedSdk
		FloatPrecision = ($resolvedPrecision -eq "Float")
	}
	& (Join-Path $PSScriptRoot "build.ps1") @buildParams
	if ($LASTEXITCODE -ne 0) {
		throw "Сборка плагина завершилась с ошибкой (код $LASTEXITCODE)."
	}

	# -------------------------------------------------------------------------
	# Шаг 4/5 — Тесты ядра и компилятора (по флагу -RunTests)
	# -------------------------------------------------------------------------
	if ($RunTests) {
		Write-StepHeader "Шаг 4/5 — Сборка и запуск юнит-тестов (LogicGraphCoreTests)"
		$buildDir = Join-Path $repoRoot "build"
		$prevPath = $env:PATH
		try {
			$qtBin = Join-Path $resolvedQt "bin"
			if (Test-Path $qtBin) {
				$env:PATH = "$qtBin;$env:PATH"
			}
			& cmake --build $buildDir --target LogicGraphCoreTests --config $Config --parallel
			if ($LASTEXITCODE -ne 0) {
				throw "Сборка LogicGraphCoreTests завершилась с ошибкой (код $LASTEXITCODE)."
			}

			$testExeCandidates = @(
				(Join-Path $buildDir "bin\tests\LogicGraphCoreTests.exe"),
				(Join-Path $buildDir "bin\tests\$Config\LogicGraphCoreTests.exe")
			)
			$testExe = $testExeCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
			if (-not $testExe) {
				throw "Не найден собранный исполняемый файл LogicGraphCoreTests.exe."
			}

			$catalogPath = Join-Path $repoRoot "catalogs\unigine_2.22_api.json"
			& $testExe --catalog $catalogPath
			if ($LASTEXITCODE -ne 0) {
				throw "LogicGraphCoreTests завершился с ошибкой (код $LASTEXITCODE)."
			}
			Write-Ok "Все юнит-тесты LogicGraphCoreTests пройдены."
		} finally {
			$env:PATH = $prevPath
		}
	} else {
		Write-StepHeader "Шаг 4/5 — Юнит-тесты пропущены (для запуска добавьте -RunTests)"
	}

	# -------------------------------------------------------------------------
	# Шаг 5/5 — Установка плагина в проект UNIGINE
	# -------------------------------------------------------------------------
	Write-StepHeader "Шаг 5/5 — Установка плагина в проект UNIGINE"

	$didDeploy = $false
	if ($selectedProject -and -not $SkipDeploy) {
		$runningEditors = @(Get-RunningUnigineEditors -ProjectDir $selectedProject)
		$skipBecauseRunning = $false
		while ($runningEditors.Count -gt 0 -and -not $NonInteractive) {
			Write-WarnLine "Обнаружен запущенный UNIGINE Editor (он блокирует перезапись .dll плагина)."
			$ans = (Read-Host "  Закройте UNIGINE Editor и нажмите Enter для продолжения (или введите 's', чтобы пропустить деплой)").Trim()
			if ($ans.ToLowerInvariant() -eq "s") {
				$skipBecauseRunning = $true
				break
			}
			$runningEditors = @(Get-RunningUnigineEditors -ProjectDir $selectedProject)
		}

		if ($skipBecauseRunning) {
			Write-WarnLine "Деплой отложен. После закрытия Editor выполните:"
			Write-Host "    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\deploy.ps1 -ProjectDir `"$selectedProject`" -Config $Config -Precision $resolvedPrecision" -ForegroundColor Yellow
		} else {
			& (Join-Path $PSScriptRoot "deploy.ps1") -ProjectDir $selectedProject -Config $Config -Precision $resolvedPrecision
			if ($LASTEXITCODE -ne 0) {
				throw "Установка плагина в проект завершилась с ошибкой (код $LASTEXITCODE)."
			}
			$didDeploy = $true
		}
	} else {
		Write-Host "  Установка в проект не выполнялась." -ForegroundColor DarkGray
	}

	Write-Host ""
	Write-Host "============================================================" -ForegroundColor Green
	Write-Host "  Готово! Что делать дальше:" -ForegroundColor Green
	Write-Host "============================================================" -ForegroundColor Green
	if ($didDeploy) {
		Write-Host "  1. Откройте ваш проект в UNIGINE Editor: $selectedProject"
		Write-Host "  2. Вкладка 'Logic Graph' появится автоматически (или меню Windows -> Logic Graph)."
		Write-Host "  3. Примеры графов уже лежат в data\logic_graphs\ — откройте любой или нажмите 'New Blueprint Asset...'."
		Write-Host "  4. Нажмите Compile (F7), затем Attach to Selected, чтобы повесить компонент на ноду сцены."
	} else {
		Write-Host "  Плагин успешно собран в build\bin\plugins\Custom\LogicGraph\"
		Write-Host "  Когда будете готовы установить его в проект UNIGINE, выполните:"
		Write-Host "    .\install.bat -ProjectDir `"C:\Path\To\YourProject`"" -ForegroundColor Yellow
	}
	Write-Host ""
	exit 0
} catch {
	Write-Host ""
	Write-Host "[ОШИБКА] $($_.Exception.Message)" -ForegroundColor Red
	Write-Host ""
	exit 1
} finally {
	if (-not $CheckOnly -and -not $NonInteractive -and -not [Console]::IsInputRedirected -and (Test-LaunchedFromExplorer)) {
		Read-Host "Нажмите Enter, чтобы закрыть окно"
	}
}
