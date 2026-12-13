cmake_minimum_required(VERSION 3.21)

project(UnigineLogicGraph VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)

option(UNIGINE_DOUBLE "Build for UNIGINE double-precision Editor (Editor_double_x64.exe)" ON)

set(UNIGINE_SDK_DIR "" CACHE PATH "Path to UNIGINE 2 SDK root directory (contains include/, lib/, bin/)")
if(NOT UNIGINE_SDK_DIR)
	if(DEFINED ENV{UNIGINE_SDK_DIR} AND EXISTS "$ENV{UNIGINE_SDK_DIR}/include/editor/UniginePlugin.h")
		set(UNIGINE_SDK_DIR "$ENV{UNIGINE_SDK_DIR}" CACHE PATH "Path to UNIGINE 2 SDK root directory" FORCE)
	elseif(DEFINED ENV{LOCALAPPDATA})
		file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/unigine/browser/sdks/community_windows_2.22_bin" _default_sdk)
		if(EXISTS "${_default_sdk}/include/editor/UniginePlugin.h")
			set(UNIGINE_SDK_DIR "${_default_sdk}" CACHE PATH "Path to UNIGINE 2 SDK root directory" FORCE)
		endif()
	endif()
endif()

if(NOT UNIGINE_SDK_DIR OR NOT EXISTS "${UNIGINE_SDK_DIR}/include/editor/UniginePlugin.h")
	message(FATAL_ERROR
		"UNIGINE_SDK_DIR is not set or invalid ('${UNIGINE_SDK_DIR}').\n"
		"Pass -DUNIGINE_SDK_DIR=\"<path-to-unigine-sdk>\" containing include/editor/UniginePlugin.h.")
endif()

set(UNIGINE_INCLUDE_DIR "${UNIGINE_SDK_DIR}/include")
set(UNIGINE_LIB_DIR "${UNIGINE_SDK_DIR}/lib")
set(UNIGINE_BIN_DIR "${UNIGINE_SDK_DIR}/bin")

set(_precision_suffix "")
if(UNIGINE_DOUBLE)
	set(_precision_suffix "_double")
endif()

find_library(UNIGINE_ENGINE_LIB_RELEASE
	NAMES "Unigine${_precision_suffix}_x64"
	PATHS "${UNIGINE_LIB_DIR}" "${UNIGINE_BIN_DIR}"
	NO_DEFAULT_PATH
	REQUIRED
)
find_library(UNIGINE_ENGINE_LIB_DEBUG
	NAMES "Unigine${_precision_suffix}_x64d"
	PATHS "${UNIGINE_LIB_DIR}" "${UNIGINE_BIN_DIR}"
	NO_DEFAULT_PATH
)

find_library(UNIGINE_EDITOR_LIB_RELEASE
	NAMES "EditorCore${_precision_suffix}_x64"
	PATHS "${UNIGINE_LIB_DIR}" "${UNIGINE_BIN_DIR}"
	NO_DEFAULT_PATH
	REQUIRED
)
find_library(UNIGINE_EDITOR_LIB_DEBUG
	NAMES "EditorCore${_precision_suffix}_x64d"
	PATHS "${UNIGINE_LIB_DIR}" "${UNIGINE_BIN_DIR}"
	NO_DEFAULT_PATH
)

add_library(Unigine::Engine UNKNOWN IMPORTED)
set_target_properties(Unigine::Engine PROPERTIES
	INTERFACE_INCLUDE_DIRECTORIES "${UNIGINE_INCLUDE_DIR}"
	IMPORTED_LOCATION "${UNIGINE_ENGINE_LIB_RELEASE}"
	IMPORTED_LOCATION_RELEASE "${UNIGINE_ENGINE_LIB_RELEASE}"
	IMPORTED_LOCATION_RELWITHDEBINFO "${UNIGINE_ENGINE_LIB_RELEASE}"
	IMPORTED_LOCATION_MINSIZEREL "${UNIGINE_ENGINE_LIB_RELEASE}"
)
if(UNIGINE_ENGINE_LIB_DEBUG)
	set_target_properties(Unigine::Engine PROPERTIES IMPORTED_LOCATION_DEBUG "${UNIGINE_ENGINE_LIB_DEBUG}")
endif()

add_library(Unigine::Editor UNKNOWN IMPORTED)
set_target_properties(Unigine::Editor PROPERTIES
	INTERFACE_INCLUDE_DIRECTORIES "${UNIGINE_INCLUDE_DIR}"
	IMPORTED_LOCATION "${UNIGINE_EDITOR_LIB_RELEASE}"
	IMPORTED_LOCATION_RELEASE "${UNIGINE_EDITOR_LIB_RELEASE}"
	IMPORTED_LOCATION_RELWITHDEBINFO "${UNIGINE_EDITOR_LIB_RELEASE}"
	IMPORTED_LOCATION_MINSIZEREL "${UNIGINE_EDITOR_LIB_RELEASE}"
)
if(UNIGINE_EDITOR_LIB_DEBUG)
	set_target_properties(Unigine::Editor PROPERTIES IMPORTED_LOCATION_DEBUG "${UNIGINE_EDITOR_LIB_DEBUG}")
endif()

# Qt 6.5.3 (must match UNIGINE Editor's bundled Qt6*.dll version)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets OpenGL Network)

# Build QtNodes statically into the plugin DLL so no extra QtNodes.dll is needed next to Editor_x64.exe
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(USE_QT6 ON CACHE BOOL "" FORCE)

add_subdirectory(third_party/nodeeditor)
set_target_properties(QtNodes PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(CORE_SOURCES
	src/core/TypeSystem.h
	src/core/TypeSystem.cpp
	src/core/NodeCatalog.h
	src/core/NodeCatalog.cpp
	src/core/CoreNodes.h
	src/core/CoreNodes.cpp
	src/core/BlueprintGraph.h
	src/core/BlueprintGraph.cpp
	src/core/BlueprintClipboard.h
	src/core/BlueprintClipboard.cpp
	src/core/BlueprintSearch.h
	src/core/BlueprintSearch.cpp
	src/core/GraphRefactor.h
	src/core/GraphRefactor.cpp
	src/codegen/ICodegenBackend.h
	src/codegen/CSharpComponentBackend.h
	src/codegen/CSharpComponentBackend.cpp
)

add_library(LogicGraphCore STATIC ${CORE_SOURCES})
set_target_properties(LogicGraphCore PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(LogicGraphCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(LogicGraphCore PUBLIC Qt6::Core)

add_executable(LogicGraphCoreTests tests/CoreAndCompilerTests.cpp)
set_target_properties(LogicGraphCoreTests PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tests"
)
target_link_libraries(LogicGraphCoreTests PRIVATE LogicGraphCore Qt6::Core)

set(PLUGIN_SOURCES
	src/LogicGraphPlugin.h
	src/LogicGraphPlugin.cpp
	src/LogicGraphPlugin.json
	src/LogicGraphView.h
	src/LogicGraphView.cpp
	src/LogicGraphWindow.h
	src/LogicGraphWindow.cpp
	src/GraphStyles.h
	src/GraphStyles.cpp
	src/NodePaletteWidget.h
	src/NodePaletteWidget.cpp
	src/editor/BlueprintGraphModel.h
	src/editor/BlueprintGraphModel.cpp
	src/editor/BlueprintDebugServer.h
	src/editor/BlueprintDebugServer.cpp
	src/editor/BlueprintGraphicsScene.h
	src/editor/BlueprintGraphicsScene.cpp
	src/editor/BlueprintPainters.h
	src/editor/BlueprintPainters.cpp
	src/editor/BlueprintSearchPanel.h
	src/editor/BlueprintSearchPanel.cpp
	src/editor/CommentBoxGraphicsItem.h
	src/editor/CommentBoxGraphicsItem.cpp
	src/editor/CompileOutputPanel.h
	src/editor/CompileOutputPanel.cpp
	src/editor/DetailsPanel.h
	src/editor/DetailsPanel.cpp
	src/editor/MyBlueprintPanel.h
	src/editor/MyBlueprintPanel.cpp
	src/editor/UnigineBridge.h
	src/editor/UnigineBridge.cpp
)

add_library(CustomLogicGraph_editorplugin SHARED ${PLUGIN_SOURCES})

# UNIGINE 2.22 Editor plugin naming template:
#   <CompanyName><PluginName>_editorplugin[_double]_x64[d].dll
set(_plugin_output_name "CustomLogicGraph_editorplugin${_precision_suffix}_x64")
set_target_properties(CustomLogicGraph_editorplugin PROPERTIES
	OUTPUT_NAME "${_plugin_output_name}"
	DEBUG_POSTFIX "d"
	PREFIX ""
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/plugins/Custom/LogicGraph"
	LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/plugins/Custom/LogicGraph"
	ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/plugins/Custom/LogicGraph"
)

target_include_directories(CustomLogicGraph_editorplugin PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(CustomLogicGraph_editorplugin PRIVATE
	$<$<BOOL:${UNIGINE_DOUBLE}>:UNIGINE_DOUBLE;USE_DOUBLE>
	NODE_EDITOR_STATIC
)

target_link_libraries(CustomLogicGraph_editorplugin PRIVATE
	LogicGraphCore
	Unigine::Editor
	Unigine::Engine
	Qt6::Core
	Qt6::Gui
	Qt6::Widgets
	Qt6::Network
	QtNodes::QtNodes
)

if(MSVC)
	target_compile_options(LogicGraphCore PRIVATE /W4 /utf-8 /EHsc)
	target_compile_options(LogicGraphCoreTests PRIVATE /W4 /utf-8 /EHsc)
	target_compile_options(CustomLogicGraph_editorplugin PRIVATE /W4 /utf-8 /EHsc)
	if(MSVC_VERSION GREATER_EQUAL 1950)
		set(_qt65_msvc_compat "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Qt65MsvcCompat.h")
		target_compile_options(QtNodes PRIVATE "/FI${_qt65_msvc_compat}")
		target_compile_options(LogicGraphCore PRIVATE "/FI${_qt65_msvc_compat}")
		target_compile_options(LogicGraphCoreTests PRIVATE "/FI${_qt65_msvc_compat}")
		target_compile_options(CustomLogicGraph_editorplugin PRIVATE "/FI${_qt65_msvc_compat}")
	endif()
	# Strip unreferenced imports (such as Qt6OpenGL which QtNodes includes as a header only)
	target_link_options(CustomLogicGraph_editorplugin PRIVATE
		$<$<CONFIG:Release>:/OPT:REF /OPT:ICF>
		$<$<CONFIG:RelWithDebInfo>:/OPT:REF /OPT:ICF>
	)
endif()

set(_precision_label "float")
if(UNIGINE_DOUBLE)
	set(_precision_label "double")
endif()

message(STATUS "UNIGINE SDK: ${UNIGINE_SDK_DIR}")
message(STATUS "Precision:   ${_precision_label}")
message(STATUS "Output DLL:  ${_plugin_output_name}.dll")
