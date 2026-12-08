# UnigineLogicGraph — Visual Logic Node Editor Plugin for UNIGINE 2.22 Editor

Плагин для **UNIGINE Editor** (C++ / Qt 6.5.3 Widgets + [`QtNodes`](https://github.com/paceholder/nodeeditor)), добавляющий отдельную док-вкладку **Logic Graph** с клетчатым полотном, логическими и математическими нодами, связыванием через типизированные пины, сериализацией графа в JSON и базовой интеграцией со сценой UNIGINE.

## Возможности

- **Отдельная док-вкладка `Logic Graph`** в интерфейсе UNIGINE Editor (`UnigineEditor::WindowManager`) + переключатель в меню **Windows → Logic Graph**.
- **Клетчатое полотно в тёмной теме редактора** на базе `QtNodes` (`QGraphicsView` / `DataFlowGraphicsScene`):
  - ПКМ по полотну — контекстное меню с поиском и категориями для добавления нод.
  - Перетаскивание нод, соединение типизированных пинов кривыми Безье с цветовой кодировкой типов.
  - Масштабирование колесом мыши, панорамирование, `Del` для удаления, `Ctrl+Z` / `Ctrl+Y` (Undo/Redo), группировка нод.
- **Панель палитры нод слева (`Palette`)** с поиском и категориями — можно **перетаскивать ноды (drag & drop)** на полотно или добавлять двойным кликом.
- **Конвертация C# ↔ Logic Graph (двусторонняя):**
  - **C# → Graph (`C# -> Graph...` или Drag & Drop `.cs` файла на сетку):** разбирает C#-скрипт на поля (`C# Variable`), события/методы (`Event / Method`), ветвления (`Branch (If)`), циклы (`Loop (For / While)`), вызовы и присваивания (`C# Statement / Call`) и `Return`, соединяя их белыми `Exec`-пинами и связями к переменным.
  - **Graph → C# (`Graph -> C#...`):** экспортирует собранный визуальный граф обратно в готовый `.cs` компонент UNIGINE (`Component`).
  - Также при дропе `.cs` можно выбрать режим **Add as Single C# Script Node** (компактная нода с динамическими пинами для `[ShowInEditor]` / `public` полей).
- **Drag & Drop графов (`.ugraph` / `.json`)** — перетащи сохранённый файл прямо на полотно, чтобы открыть его.
- **Сохранение и загрузка графов** в формате `.ugraph` / `.json` + готовые примеры в папке `examples/` (копируются в `data/logic_graphs/` при деплое).
- **Кнопка `Demo Graph`** — мгновенно создаёт тестовый граф (`Float + Float -> Add -> Display Float`) для проверки.
- **Встроенные категории нод:**
  - **Inputs:** `Float Constant`, `Int Constant`, `Bool Constant`, `String Constant`, `Vec3 Constant`
  - **Math:** `Add`, `Subtract`, `Multiply`, `Divide` (с проверкой деления на 0), `Clamp`, `Make Vec3`, `Break Vec3`
  - **Logic:** `Compare Float` (`==`, `!=`, `<`, `<=`, `>`, `>=`), `Logic AND`, `Logic OR`, `Logic NOT`, `Branch (Select Float)`
  - **Debug:** `Display Float`, `Display Bool`, `Display Vec3`
  - **UNIGINE:** `Log to UNIGINE Console`, `Get Selected Node` (имя и мировая позиция выделенной ноды в редакторе), `Set Selected Node Position`

## Структура репозитория

```text
UnigineLogicGraph/
├── CMakeLists.txt
├── scripts/
│   ├── setup_qt.ps1      # Установка Qt 6.5.3 (msvc2019_64) без аккаунта через aqtinstall
│   ├── build.ps1         # Сборка Editor-плагина (.dll)
│   └── deploy.ps1        # Копирование плагина в <Project>/bin/plugins/Custom/LogicGraph/
├── src/
│   ├── LogicGraphPlugin.{h,cpp,json}  # Точка входа UnigineEditor::Plugin
│   ├── LogicGraphWindow.{h,cpp}       # Док-вкладка с тулбаром и полотном QtNodes
│   ├── GraphStyles.{h,cpp}            # Тёмная тема полотна, сетки, нод и связей
│   ├── NodeRegistry.{h,cpp}           # Регистрация всех нод по категориям
│   ├── data/LogicNodeData.h           # Типы данных пинов (Float, Int, Bool, String, Vec3)
│   └── nodes/                         # Реализация нод (Constant, Math, Logic, UNIGINE)
└── third_party/
    └── nodeeditor/                    # Submodule: paceholder/nodeeditor (QtNodes v3)
```

## Требования для сборки (Windows x64)

1. **UNIGINE 2.22 SDK** (уже установлен в `%LOCALAPPDATA%\unigine\browser\sdks\community_windows_2.22_bin`).
2. **MSVC C++ (Visual Studio 2022 Community или Build Tools for Visual Studio 2022)** с компонентом *"Desktop development with C++"*.
3. **CMake >= 3.21**:
   ```powershell
   winget install Kitware.CMake
   ```
4. **Qt 6.5.3 (`win64_msvc2019_64`)** — версия **должна строго совпадать** с `Qt6*.dll` в UNIGINE Editor (`6.5.3.0`). Быстрая установка скриптом:
   ```powershell
   .\scripts\setup_qt.ps1 -OutputDir Z:\Qt
   ```

## Сборка и установка в проект UNIGINE

1. Клонирование с сабмодулем (если на другой машине):
   ```powershell
   git clone --recursive <repo-url>
   ```
2. Сборка плагина (`Release`, double precision — соответствует проектам UNIGINE с `Editor_double_x64.exe`):
   ```powershell
   .\scripts\build.ps1 -Config Release -QtDir Z:\Qt\6.5.3\msvc2019_64
   ```
   Для float-проекта (`Editor_x64.exe`) добавьте флаг `-FloatPrecision`.
3. Установка собранной DLL в проект UNIGINE (например, `PD_Shader`):
   ```powershell
   .\scripts\deploy.ps1 -ProjectDir Z:\UnigineProjects\PD_Shader
   ```
   Скрипт положит `CustomLogicGraph_editorplugin_double_x64.dll` в `Z:\UnigineProjects\PD_Shader\bin\plugins\Custom\LogicGraph\`.
4. Откройте проект в **UNIGINE Editor** — вкладка **Logic Graph** откроется автоматически (и доступна через **Windows → Logic Graph**).

## Проверка загрузки плагина

В файле `<ProjectDir>\bin\editor_log.txt` в секции `---- UnigineEditor Plugins ----` должно появиться сообщение о загрузке плагина и строка:
```text
[LogicGraph] Editor plugin initialized.
```
