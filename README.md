# UnigineLogicGraph — Visual Logic Node Editor Plugin for UNIGINE 2.22 Editor

Плагин для **UNIGINE Editor** (C++17 / Qt 6.5.3 Widgets + [`QtNodes`](https://github.com/paceholder/nodeeditor)), добавляющий отдельную док-вкладку **Logic Graph** с клетчатым полотном, логическими и математическими нодами, связыванием через типизированные пины, палитрой нод с Drag & Drop и двусторонней конвертацией **C# ↔ Logic Graph**.

## Возможности

- **Отдельная док-вкладка `Logic Graph`** в интерфейсе UNIGINE Editor (`UnigineEditor::WindowManager`) + переключатель в меню **Windows → Logic Graph**.
- **Клетчатое полотно в тёмной теме редактора** на базе `QtNodes` (`QGraphicsView` / `DataFlowGraphicsScene`):
  - ПКМ по полотну — контекстное меню с поиском и категориями для добавления нод.
  - Перетаскивание нод, соединение типизированных пинов кривыми Безье с цветовой кодировкой типов.
  - Зум колесом мыши, панорамирование, `Del` для удаления, `Ctrl+Z` / `Ctrl+Y` (Undo/Redo), группировка нод.
- **Палитра нод слева (`Palette`)** с поиском и категориями — можно **перетаскивать ноды (Drag & Drop)** на полотно или добавлять двойным кликом.
- **Двусторонняя конвертация C# ↔ Logic Graph:**
  - **Drag & Drop `.cs` файлов на полотно** (работает как из **Asset Browser** внутри UNIGINE Editor через `application/unigine.assets.list.assets`, так и напрямую из **Проводника Windows**).
  - **C# → Graph** (`C# -> Graph...` или пункт меню при дропе): разбирает C#-скрипт на поля (`C# Variable`), события/методы (`Event / Method`), ветвления (`Branch (If)`), циклы (`Loop (For / While)`), вызовы/присваивания (`C# Statement / Call`) и `Return`, соединяя их `Exec`-пинами и ссылками на переменные.
  - **Single C# Script Node**: компактная нода, автоматически создающая типизированные входные пины для всех `[ShowInEditor]` и `public` полей скрипта (`float`, `double`, `int`, `bool`, `string`, `vec3`/`dvec3`).
  - **Graph → C#** (`Graph -> C#...`): экспортирует собранный визуальный граф обратно в готовый `.cs` компонент UNIGINE (`Component`).
- **Сериализация графов (`.ugraph` / `.json`)**: сохранение, загрузка через **Open...** и Drag & Drop `.ugraph` файлов прямо на полотно. В папке `examples/` лежат готовые примеры.

## Категории нод

| Категория | Ноды |
| :--- | :--- |
| **Inputs** | `Float Constant`, `Int Constant`, `Bool Constant`, `String Constant`, `Vec3 Constant` |
| **Math** | `Add`, `Subtract`, `Multiply`, `Divide`, `Clamp`, `Lerp (Float)`, `Remap Range`, `Math Function` (`Sin/Cos/Tan/Abs/Sqrt/Floor/Ceil/Round/Negate`), `Min / Max`, `Random Float` |
| **Vector** | `Make Vec3`, `Break Vec3`, `Vec3 Add`, `Vec3 Subtract`, `Vec3 Scale`, `Vec3 Length & Normalize`, `Vec3 Distance`, `Vec3 Lerp` |
| **Logic** | `Compare Float` (`==`, `!=`, `<`, `<=`, `>`, `>=`), `Logic AND`, `Logic OR`, `Logic NOT`, `Branch (Select Float)` |
| **String** | `Float to String`, `Vec3 to String`, `String Concat` |
| **Flow / C#** | `Event / Method`, `Branch (If)`, `Loop (For / While)`, `C# Statement / Call`, `Return`, `C# Variable` |
| **UNIGINE** | `C# Script`, `Log to UNIGINE Console`, `Get Selected Node`, `Find Node by Name`, `Set Selected Node Position`, `Set Selected Node Scale`, `Rotate Selected Node`, `Set Selected Node Enabled` |
| **Debug** | `Display Float`, `Display Bool`, `Display Vec3` |

## Структура репозитория

```text
UnigineLogicGraph/
├── CMakeLists.txt
├── LICENSE
├── examples/
│   ├── SampleMover.cs                # Тестовый UNIGINE C# Component для Drag & Drop / C# -> Graph
│   ├── flow_component_demo.ugraph    # Пример Blueprint-графа с Exec-пинами и ветвлением
│   └── math_branch_demo.ugraph       # Пример data-flow графа (математика + сравнение + Select)
├── scripts/
│   ├── setup_qt.ps1                  # Установка Qt 6.5.3 (msvc2019_64) через aqtinstall
│   ├── build.ps1                     # Сборка Editor-плагина (.dll)
│   └── deploy.ps1                    # Деплой плагина и примеров в проект UNIGINE
├── src/
│   ├── LogicGraphPlugin.{h,cpp,json} # Точка входа UnigineEditor::Plugin
│   ├── LogicGraphWindow.{h,cpp}      # Док-вкладка: тулбар, палитра, полотно, I/O
│   ├── LogicGraphView.{h,cpp}        # Кастомный QGraphicsView с Drag & Drop (.cs / .ugraph / Palette)
│   ├── NodePaletteWidget.{h,cpp}     # Левая панель палитры нод с поиском
│   ├── GraphStyles.{h,cpp}           # Тёмная тема полотна, сетки, нод и связей
│   ├── NodeRegistry.{h,cpp}          # Регистрация всех нод по категориям
│   ├── csharp/
│   │   └── CSharpToGraphConverter.{h,cpp}  # Конвертер C# -> Graph и генератор Graph -> C#
│   ├── data/
│   │   └── LogicNodeData.h           # Типы пинов (Exec, Float, Int, Bool, String, Vec3)
│   └── nodes/
│       ├── ConstantNodes.{h,cpp}     # Константы и инпуты
│       ├── MathNodes.{h,cpp}         # Математические и векторные ноды
│       ├── LogicNodes.{h,cpp}        # Сравнение и булева логика
│       ├── ScriptFlowNodes.{h,cpp}   # Blueprint-ноды (Event, Branch, Loop, Statement, Return, Variable)
│       ├── CSharpScriptNode.{h,cpp}  # Динамическая нода C#-скрипта с парсингом [ShowInEditor]
│       └── UnigineNodes.{h,cpp}      # Интеграция с консолью и выделением сцены UNIGINE
└── third_party/
    └── nodeeditor/                   # Submodule: paceholder/nodeeditor (QtNodes v3)
```

## Требования для сборки (Windows x64)

1. **UNIGINE 2.22 SDK** (путь по умолчанию: `%LOCALAPPDATA%\unigine\browser\sdks\community_windows_2.22_bin`, либо передать через `-UnigineSdkDir`).
2. **MSVC C++ (Visual Studio 2022 / Build Tools for Visual Studio 2022)** с компонентом *"Desktop development with C++"* (или портативный MSVC + Windows SDK + Ninja).
3. **CMake >= 3.21**:
   ```powershell
   winget install Kitware.CMake
   ```
4. **Qt 6.5.3 (`win64_msvc2019_64`)** — версия **должна строго совпадать** с `Qt6*.dll` внутри UNIGINE Editor (`6.5.3.0`). Быстрая установка без аккаунта Qt:
   ```powershell
   .\scripts\setup_qt.ps1 -OutputDir C:\Qt
   ```

## Клонирование, сборка и установка

1. Клонируйте репозиторий вместе с сабмодулем `QtNodes`:
   ```powershell
   git clone --recursive https://github.com/maksimkorolevinc/UnigineLogicGraph.git
   cd UnigineLogicGraph
   ```
2. Соберите плагин (`Release`, double precision — для `Editor_double_x64.exe`):
   ```powershell
   .\scripts\build.ps1 -Config Release -QtDir C:\Qt\6.5.3\msvc2019_64
   ```
   Для float-проекта (`Editor_x64.exe`) добавьте флаг `-FloatPrecision`.
3. Закройте UNIGINE Editor (если открыт) и скопируйте плагин + примеры в ваш проект UNIGINE:
   ```powershell
   .\scripts\deploy.ps1 -ProjectDir C:\Path\To\YourUnigineProject
   ```
   Скрипт установит `CustomLogicGraph_editorplugin_double_x64.dll` в `<Project>\bin\plugins\Custom\LogicGraph\` и скопирует примеры графов в `<Project>\data\logic_graphs\`.
4. Откройте проект в **UNIGINE Editor** — вкладка **Logic Graph** откроется автоматически (также доступна через **Windows → Logic Graph**).

## Как быстро проверить работу

1. Во вкладке **Logic Graph** нажмите **`Demo Graph`** — появится рабочий граф `Float + Float -> Add -> Display Float`.
2. Нажмите **`Open...`** — откроется папка `data/logic_graphs` с готовыми `.ugraph` примерами.
3. Перетащите любой `.cs` файл из **Asset Browser** или Проводника прямо на сетку (например, `examples/SampleMover.cs`) и выберите **`Convert C# to Logic Graph`** — скрипт автоматически развернётся в граф нод.
4. Нажмите **`Graph -> C#...`**, чтобы экспортировать граф обратно в `.cs` компонент.

## Проверка загрузки плагина

В файле `<Project>\bin\editor_log.txt` в секции `---- UnigineEditor Plugins ----` должно появиться:
```text
[LogicGraph] Editor plugin initialized.
UnigineEditor.PluginSystem: LogicGraph plugin is initialized ( .../CustomLogicGraph_editorplugin_double_x64.dll )
```

## Лицензия

[MIT](LICENSE). Использует [`paceholder/nodeeditor`](https://github.com/paceholder/nodeeditor) (`QtNodes`, BSD-3-Clause).
