# UnigineLogicGraph — Visual Blueprint Editor Plugin for UNIGINE 2.22

Плагин визуального программирования для **UNIGINE 2.22 Editor** (C++17 / Qt 6.5.3 + [`QtNodes`](https://github.com/paceholder/nodeeditor)), добавляющий в редактор полноценный редактор логических графов (**Logic Graph**) в стиле Unreal Engine Blueprints и компилирующий графы (`.ugraph`) напрямую в нативные C#-компоненты UNIGINE (`Component`).

---

## Быстрая установка (мастер настройки — рекомендуется)

Подходит для **Проводника Windows**, **PowerShell**, **CMD** и **Git Bash** — запоминать флаги и пути вручную не нужно.

1. Клонируйте репозиторий вместе с сабмодулем `QtNodes` (если забыли `--recursive`, мастер сам подтянет сабмодуль):
   ```bash
   git clone --recursive https://github.com/maksimkorolevinc/UnigineLogicGraph.git
   cd UnigineLogicGraph
   ```
2. Запустите **`install.bat`** двойным кликом в Проводнике **или** из любого терминала:
   - В **PowerShell / CMD**:
     ```powershell
     .\install.bat
     ```
   - В **Git Bash**:
     ```bash
     ./install.bat
     ```

**Что мастер сделает сам:**
- Проверит и подтянет сабмодуль `third_party/nodeeditor`, проверит **MSVC C++**, **CMake** и **UNIGINE 2.22 SDK** (при нехватке предложит автоустановку через `winget` или попросит указать папку).
- Найдёт **Qt 6.5.3 (`msvc2019_64`)** — или сам скачает нужную версию через `scripts/setup_qt.ps1`.
- Покажет проекты UNIGINE из SDK Browser (или примет путь перетаскиванием папки) и **автоматически определит точность проекта** (`Double` или `Float` по `.csproj` / `launch_editor.bat`).
- Соберёт плагин, при запуске с `-RunTests` прогонит юнит-тесты, проверит, не открыт ли сейчас UNIGINE Editor, и скопирует плагин, каталог нод и демо-графы в ваш проект.

> [!TIP]
> Полезные флаги мастера (работают из любого терминала):
> - `.\install.bat -CheckOnly` — только проверить зависимости без сборки;
> - `.\install.bat -RunTests` — собрать плагин и прогнать юнит-тесты;
> - `.\install.bat -NonInteractive -ProjectDir C:\Path\To\YourProject` — тихая сборка и деплой без вопросов.

---

## Быстрый старт в UNIGINE Editor

1. Откройте ваш проект в **UNIGINE 2.22 Editor** — вкладка **Logic Graph** появится автоматически (или через меню **Windows → Logic Graph**).
2. Откройте один из готовых примеров в панели **Project** (`data/logic_graphs/*.ugraph`, например `sample_blueprint_mover.ugraph`) либо нажмите **`New Blueprint Asset...`**, чтобы создать новый `.ugraph` и класс компонента.
3. Вытаскивайте пины нод на пустое место или жмите **ПКМ** на канвасе, чтобы добавлять ноды через контекстный поиск; создавайте переменные, функции и диспетчеры событий в левой панели **My Blueprint**.
4. Нажмите **`Compile` (`F7` / `Ctrl+B`)**, чтобы сгенерировать нативный C#-класс и дождаться компиляции в редакторе.
5. Выберите ноду на сцене и нажмите **`Attach to Selected`** — готовый C#-компонент прикрепится к объекту.
6. *(По желанию)* Запустите **`Tools → Index Project C#`**, чтобы в каталоге нод появились ваши проектные C#-скрипты, или включите переключатель **`Debug`** рядом с `Compile`, поставьте брейкпоинт (**`F9`**) и запустите сцену для живой трассировки выполнения.

---

## Возможности (Blueprint v2 + Phase 4)

### Интеграция с UNIGINE 2.22 Editor
- **Док-вкладка `Logic Graph`** в окне редактора (`UnigineEditor::WindowManager` + меню **Windows → Logic Graph**), оформленная в каноничной тёмной палитре UNIGINE Editor.
- **Работа с ассетами**: создание новых ассетов **`New Blueprint Asset...`**, браузер **`Project`** (показывает `.ugraph` блюпринты и `.cs` скрипты проекта), **`Open Asset`** для быстрого открытия выделенного в Asset Browser блюпринта, а также Drag & Drop `.ugraph` и `.cs` файлов из Asset Browser или Проводника Windows.
- **Деплой на сцену в один клик**: кнопка **`Attach to Selected`** прикрепляет скомпилированный C#-компонент к выделенным нодам сцены (при необходимости автоматически запускает компиляцию и ждёт готовности свойства UNIGINE).
- **Миграция legacy v1**: старые `.ugraph` графы первой версии автоматически конвертируются в формат **Blueprint v2** при открытии.

### Система блюпринтов и кодогенерация в C#
- **`EventGraph` и пользовательские функции (`Functions`)**: создание чистых (`Pure`) и обычных функций, настройка входных/выходных параметров и модификаторов доступа (`private` / `public` / `protected`), ноды вызова и `Return`, отдельные вкладки для каждого графа.
- **Переменные (`Variables`)**: типизированные переменные с флагом `[ShowInEditor]`, группами/категориями, подсказками (`Tooltip`) и редакторами значений по умолчанию (включая выпадающие списки для `enum`).
- **События и диспетчеры (`Event Dispatchers` & `Custom Events`)**: создание, вызов (`Call`), подписка (`Bind` с callback-веткой) и отписка (`Unbind`), публичные кастомные события, `Send Event to Node`, `Get Component by Name` и биндинг к C#-событиям `Action`.
- **Flow Control и таймеры (`Time`)**:
  - `Branch`, `For Loop`, `While Loop`, `Do Once`, `Flip Flop`, `Gate`.
  - Динамический **`Sequence`** (2–32 выходных пина, настраивается в инспекторе).
  - **`Switch on Int` / `Switch on String` / `Switch on Enum`** с динамическими `case`-ветками и корректным переподключением проводов при удалении кейсов.
  - Латентные ноды и таймеры: **`Delay`**, **`Retriggerable Delay`**, **`Set Timer`**, **`Clear Timer`**, **`Is Timer Active`** с автоматическим синтезом методов жизненного цикла `Update()` и `Shutdown()` для тика таймеров и отписки от событий.
- **Каталог UNIGINE 2.22 API и индексация C# проекта**:
  - Поставляемый каталог `catalogs/unigine_2.22_api.json` (98 типов и 3241 нода API UNIGINE 2.22 с XML-документацией и значениями перечислений).
  - **`Tools → Index Project C#`** (`UnigineApiIndexer`): живая индексация ваших проектных C#-классов, `enum` и `Action`-событий в `data/logic_graphs/catalogs/project_api.json`.

### Удобство работы с графом
- Контекстный поиск действий при перетягивании пина на пустое место или по ПКМ (фильтрация по совместимости типов пина).
- Кривые Безье с цветовой кодировкой типов, двойной клик по проводу для вставки **Reroute**-точки.
- **Comment Box (`C`)** с изменением размера, цветовой палитрой и перемещением вложенных нод.
- **Auto Layout**, панель диагностики компиляции **`Log`** с переходом к проблемной ноде по клику.
- **Единый документный `Undo / Redo`** (`Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z`) на все изменения графа, комментариев, переменных, функций, диспетчеров и параметров инспектора (с возвратом к нужной вкладке и честным снятием маркера `*` при откате до сохранённого состояния).
- **Полноценный системный буфер обмена** (`Ctrl+C` / `Ctrl+X` / `Ctrl+V` / `Ctrl+D` / `Del`): копирует и переносит ноды (с сохранением свойств и значений пинов), внутренние провода и Comment Box'ы между вкладками графа и между разными `.ugraph` файлами.
- **Коллекции `List<T>` и приведение типов**: типизированные массивы/списки (`array<T>`, toggle **`[]`** на переменных, параметрах функций и диспетчеров), ноды `Make Array`, **`For Each Loop`** (с `Break`), `Length`, `Get`, `Set`, `Add`, `Remove At`, `Remove Item`, `Contains`, `Find`, `Clear`, а также **`Is Valid`** (exec и pure) и динамический **`Cast To`** (подклассы `Node` и компоненты `Component`).
- **Продуктивность в больших графах**: глобальный поиск по всем вкладкам, пинам и комментариям (**`Find in Blueprint` (`Ctrl+F`)**), **`Find References`** (ПКМ по переменным, функциям, эвентам или нодам `Get/Set`/`Call`), сворачивание выделения в чистую/обычную функцию (**`Collapse to Function`**) и инструменты выравнивания (**`Align`** / **`Distribute`**).
- **Визуальная отладка (Live Debugging & Execution Tracing)**: переключатель **`Debug`** рядом с `Compile`, живое свечение выполняющихся нод и проводов в Play Mode, брейкпоинты (**`F9`**), пошаговое выполнение (**`Continue` (`F5`)** / **`Step` (`F10`)**), фильтр запущенных инстансов сцены, вывод значений переменных на паузе (**Watch**) и автоматическое включение фонового тика `Engine.BackgroundUpdate` при подключении отладчика.

---

## Горячие клавиши

| Сочетание / действие | Назначение |
| :--- | :--- |
| `F7` / `Ctrl+B` | Скомпилировать Blueprint в C# |
| `Ctrl+S` / `Ctrl+Shift+S` | Сохранить / Сохранить как |
| `Ctrl+F` | Открыть поиск по блюпринту (`Find in Blueprint`) |
| `Ctrl+Z` | Отменить (`Undo`) |
| `Ctrl+Y` / `Ctrl+Shift+Z` | Повторить (`Redo`) |
| `F9` | Поставить / снять Breakpoint на выделенных нодах |
| `F5` / `F10` | `Continue` / `Step` (когда граф на паузе) |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+V` | Копировать / Вырезать / Вставить |
| `Ctrl+D` | Дублировать выделенные ноды и комментарии |
| `Del` / `Backspace` | Удалить выделенные ноды, провода и комментарии |
| `F` | Сфокусироваться на выделении или вписать весь граф |
| `C` | Создать Comment Box вокруг выделения |
| Двойной клик по проводу | Вставить Reroute-узел |

---

## Требования для сборки (Windows x64)

1. **UNIGINE 2.22 SDK** (путь по умолчанию: `%LOCALAPPDATA%\unigine\browser\sdks\community_windows_2.22_bin`, либо передаётся через `-UnigineSdkDir`).
2. **MSVC C++ (Visual Studio 2022 / Build Tools for Visual Studio 2022)** с компонентом *"Desktop development with C++"* (в комплекте уже идут **CMake** и **Ninja**).
3. **CMake >= 3.21** *(если не установлен вместе с VS)*:
   ```powershell
   winget install Kitware.CMake
   ```
4. **Qt 6.5.3 (`win64_msvc2019_64`)** — версия должна строго совпадать с `Qt6*.dll` внутри UNIGINE Editor (мастер `install.bat` или `scripts/setup_qt.ps1` скачают её сами; для автоустановки понадобится **Python 3**):
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\setup_qt.ps1 -OutputDir C:\Qt
   ```
5. **.NET 8 SDK** *(опционально)* — только для пересборки `tools/UnigineApiIndexer` (для живой индексации C#-скриптов проекта; базовый каталог UNIGINE 2.22 работает и без него).

---

## Ручная сборка, тесты и установка (CLI)

> [!IMPORTANT]
> Скрипты в папке `scripts/*.ps1` написаны для **PowerShell**. Не запускайте `./scripts/*.ps1` напрямую в **Git Bash** — `bash` не понимает синтаксис PowerShell и сразу упадёт с `syntax error near unexpected token 'newline'`. Используйте либо `install.bat`, либо явный вызов `powershell.exe -NoProfile -ExecutionPolicy Bypass -File ...` (работает везде и обходит стандартный запрет Windows на выполнение локальных `.ps1`).

### Double vs Float (важно!)
- Если ваш проект открывается через **`Editor_double_x64.exe`** (в `.csproj` есть `UNIGINE_DOUBLE`, это стандарт UNIGINE 2.22) — собирайте **без `-FloatPrecision`**, должна получиться `CustomLogicGraph_editorplugin_double_x64.dll`.
- Если проект использует **`Editor_x64.exe`** (float precision) — передавайте **`-FloatPrecision`**, должна получиться `CustomLogicGraph_editorplugin_x64.dll`.
- Если пересобирали с другой точностью, `scripts/deploy.ps1 -Precision Auto` сам проверит `.csproj` / `launch_editor.bat` проекта и скопирует только нужную DLL (или подскажет, какую точность пересобрать).

### Вариант A — команды для PowerShell
```powershell
# 1. Сборка (уберите -FloatPrecision, если у вас Double-проект)
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Config Release -QtDir C:\Qt\6.5.3\msvc2019_64

# 2. (Опционально) Сборка и запуск юнит-тестов
cmake --build build --target LogicGraphCoreTests --parallel
$env:PATH = "C:\Qt\6.5.3\msvc2019_64\bin;$env:PATH"
.\build\bin\tests\LogicGraphCoreTests.exe --catalog .\catalogs\unigine_2.22_api.json

# 3. Закройте UNIGINE Editor и установите плагин в проект
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\deploy.ps1 -ProjectDir C:\Path\To\YourUnigineProject
```

### Вариант B — те же команды прямо из Git Bash
```bash
# 1. Сборка (добавьте -FloatPrecision только если проект Float / Editor_x64.exe)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ./scripts/build.ps1 -Config Release -QtDir C:/Qt/6.5.3/msvc2019_64

# 2. (Опционально) Юнит-тесты
cmake --build build --target LogicGraphCoreTests --parallel
PATH="/c/Qt/6.5.3/msvc2019_64/bin:$PATH" ./build/bin/tests/LogicGraphCoreTests.exe --catalog ./catalogs/unigine_2.22_api.json

# 3. Закройте UNIGINE Editor и установите плагин в проект
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ./scripts/deploy.ps1 -ProjectDir C:/Path/To/YourUnigineProject
```

---

## Частые проблемы (Troubleshooting)

| Симптом | Причина и решение |
| :--- | :--- |
| `./scripts/build.ps1: line 1: syntax error near unexpected token 'newline'` / `param(` | Скрипт `.ps1` запущен внутри **Git Bash** вместо PowerShell. Запустите `./install.bat` или `powershell.exe -NoProfile -ExecutionPolicy Bypass -File ./scripts/build.ps1 ...`. |
| `running scripts is disabled on this system` | Политика безопасности Windows PowerShell по умолчанию блокирует `.ps1`. Используйте `install.bat` или добавляйте `-ExecutionPolicy Bypass`. |
| Ошибка CMake про `third_party/nodeeditor` | Репозиторий клонирован без `--recursive`. Выполните `git submodule update --init --recursive` или просто запустите `install.bat`. |
| Плагин не появляется в меню **Windows → Logic Graph** | Несовпадение точности (`Double` vs `Float`) или версии Qt (нужна строго **Qt 6.5.3 `msvc2019_64`**). Запустите `.\install.bat`, он автоматически определит точность проекта и проверит Qt. |
| Ошибка копирования `.dll` при деплое | **UNIGINE Editor** ещё открыт и держит файл плагина. Закройте редактор и повторите `deploy.ps1` / `install.bat`. |

---

## Структура репозитория

```text
UnigineLogicGraph/
├── install.bat                           # Точка входа для новичков (Explorer / CMD / PowerShell / Git Bash)
├── CMakeLists.txt
├── LICENSE
├── catalogs/
│   └── unigine_2.22_api.json             # Каталог типов и нод UNIGINE 2.22 API
├── examples/
│   ├── SampleMover.cs
│   ├── flow_component_demo.ugraph
│   ├── math_branch_demo.ugraph
│   └── sample_blueprint_mover.ugraph
├── scripts/
│   ├── _common.ps1                       # Общие хелперы поиска Qt, UNIGINE SDK, MSVC и точности проекта
│   ├── install.ps1                       # Интерактивный мастер настройки, сборки, тестов и установки
│   ├── setup_qt.ps1                      # Установка Qt 6.5.3 (msvc2019_64) через aqtinstall
│   ├── build.ps1                         # Сборка Editor-плагина (.dll)
│   └── deploy.ps1                        # Деплой плагина, каталога, примеров и индексатора в проект UNIGINE
├── src/
│   ├── LogicGraphPlugin.{h,cpp,json}     # Точка входа UnigineEditor::Plugin
│   ├── LogicGraphWindow.{h,cpp}          # Окно плагина: тулбар, вкладки графов, шорткаты, I/O, буфер обмена
│   ├── LogicGraphView.{h,cpp}            # QGraphicsView: Drag & Drop, контекстное меню, ввод
│   ├── NodePaletteWidget.{h,cpp}         # Левая панель: Nodes / Project (.ugraph и .cs)
│   ├── GraphStyles.{h,cpp}               # Тёмная тема редактора в стиле UNIGINE 2.22
│   ├── core/
│   │   ├── TypeSystem.{h,cpp}            # Реестр типов, правила совместимости, enum-значения
│   │   ├── NodeCatalog.{h,cpp}           # Открытый каталог нод и контекстный поиск
│   │   ├── CoreNodes.{h,cpp}             # Базовые ноды (Flow, Time, Math, String, Events, Vars)
│   │   ├── BlueprintGraph.{h,cpp}        # Blueprint v2 IR, сериализация .ugraph и миграция v1
│   │   ├── BlueprintClipboard.{h,cpp}    # Сериализация и перелинковка выделения для буфера обмена
│   │   ├── BlueprintSearch.{h,cpp}       # Поиск по графам/пинам/комментариям и Find References
│   │   └── GraphRefactor.{h,cpp}         # Рефакторинг выделения (Collapse to Function)
│   ├── codegen/
│   │   ├── ICodegenBackend.h             # Интерфейс бэкенда и настройки компиляции (Debug/Release)
│   │   └── CSharpComponentBackend.{h,cpp}# Компилятор Blueprint -> UNIGINE C# Component
│   └── editor/
│       ├── BlueprintGraphModel.{h,cpp}   # Модель QtNodes поверх BlueprintDocument + единый QUndoStack
│       ├── BlueprintDebugServer.{h,cpp}  # Локальный TCP-сервер живой отладки и брейкпоинтов
│       ├── BlueprintGraphicsScene.{h,cpp}# Сцена графа, меню действий, синхронизация комментариев
│       ├── BlueprintPainters.{h,cpp}     # Отрисовка нод, пинов, проводов, брейкпоинтов и trace-свечения
│       ├── BlueprintSearchPanel.{h,cpp}  # Панель поиска Find in Blueprint и Find References
│       ├── CommentBoxGraphicsItem.{h,cpp}# Интерактивные Comment Box'ы
│       ├── CompileOutputPanel.{h,cpp}    # Панель логов и кликабельных диагностик компиляции
│       ├── DetailsPanel.{h,cpp}          # Инспектор: Class Settings, ноды, пины, переменные, функции, события
│       ├── MyBlueprintPanel.{h,cpp}      # Секции Functions / Events / Variables с Drag & Drop
│       └── UnigineBridge.{h,cpp}         # Мост с AssetManager, Property и выделением сцены UNIGINE
├── tests/
│   └── CoreAndCompilerTests.cpp          # Юнит-тесты ядра, компилятора, миграции v1 и буфера обмена
├── tools/
│   └── UnigineApiIndexer/                # .NET 8 утилита для генерации API-каталогов из сборок UNIGINE и проекта
└── third_party/
    └── nodeeditor/                       # Submodule: paceholder/nodeeditor (QtNodes v3)
```

---

## Лицензия

[MIT](LICENSE). Использует [`paceholder/nodeeditor`](https://github.com/paceholder/nodeeditor) (`QtNodes`, BSD-3-Clause).
