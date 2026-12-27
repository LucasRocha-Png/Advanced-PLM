cmake_minimum_required(VERSION 3.22)
project(AdvancedPLM VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Sql Test LinguistTools)
find_package(yaml-cpp REQUIRED)

# ---------------------------------------------------------------------------
# Core headless library (plm_core)
# ---------------------------------------------------------------------------
add_library(plm_core STATIC
    src/core/model/CommonTypes.h
    src/core/model/ArtifactSchema.h
    src/core/model/ArtifactSchema.cpp
    src/core/model/ProjectConfig.h
    src/core/model/LifecycleArtifacts.h
    src/core/model/WorkItem.h
    src/core/model/Requirement.h
    src/core/model/TestArtifacts.h
    src/core/model/FmeaArtifacts.h
    src/core/model/WikiPage.h
    src/core/storage/YamlSerializer.h
    src/core/storage/YamlSerializer.cpp
    src/core/storage/RepositoryManager.h
    src/core/storage/RepositoryManager.cpp
    src/core/index/SqliteIndex.h
    src/core/index/SqliteIndex.cpp
    src/core/service/InheritanceService.h
    src/core/service/InheritanceService.cpp
    src/core/service/LifecycleService.h
    src/core/service/LifecycleService.cpp
    src/core/service/WorkspaceService.h
    src/core/service/WorkspaceService.cpp
    src/core/service/AutoTagEngine.h
    src/core/service/AutoTagEngine.cpp
)

target_include_directories(plm_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(plm_core PUBLIC
    Qt6::Core
    Qt6::Sql
    yaml-cpp::yaml-cpp
)

if (MSVC)
    target_compile_options(plm_core PRIVATE /W4)
else()
    target_compile_options(plm_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Desktop UI library & executable (Qt 6 Widgets — native OS look-and-feel)
# ---------------------------------------------------------------------------
option(BUILD_PLM_GUI "Build the Qt 6 Widgets desktop application" ON)

if (BUILD_PLM_GUI)
    add_library(plm_ui STATIC
        src/ui/MainWindow.h
        src/ui/MainWindow.cpp
        src/ui/common/AppSettings.h
        src/ui/common/BeveledBadgeDelegate.h
        src/ui/common/BeveledBadgeDelegate.cpp
        src/ui/common/ConfigurableColumnsHelper.h
        src/ui/common/ConfigurableColumnsHelper.cpp
        src/ui/common/CustomFilterBar.h
        src/ui/common/CustomFilterBar.cpp
        src/ui/common/ArtifactHoverHelper.h
        src/ui/common/ArtifactHoverHelper.cpp
        src/ui/common/ConnectedTreeWidget.h
        src/ui/common/HistoryDiffWidget.h
        src/ui/common/HistoryDiffWidget.cpp
        src/ui/common/IconProvider.h
        src/ui/common/TableStyleHelper.h
        src/ui/common/TagEditorWidget.h
        src/ui/common/TagEditorWidget.cpp
        src/ui/common/TagPillDelegate.h
        src/ui/common/TagPillDelegate.cpp
        src/ui/common/TraceabilityGraphWidget.h
        src/ui/common/TraceabilityGraphWidget.cpp
        src/ui/dialogs/SettingsDialog.h
        src/ui/dialogs/SettingsDialog.cpp
        src/ui/docks/ProjectExplorerDock.h
        src/ui/docks/ProjectExplorerDock.cpp
        src/ui/docks/ArtifactInspectorDock.h
        src/ui/docks/ArtifactInspectorDock.cpp
        src/ui/editors/ArtifactEditorWidget.h
        src/ui/editors/ArtifactEditorWidget.cpp
        src/ui/views/DashboardView.h
        src/ui/views/DashboardView.cpp
        src/ui/views/LifecycleView.h
        src/ui/views/LifecycleView.cpp
        src/ui/views/TasksView.h
        src/ui/views/TasksView.cpp
        src/ui/views/ScheduleView.h
        src/ui/views/ScheduleView.cpp
        src/ui/views/RequirementsView.h
        src/ui/views/RequirementsView.cpp
        src/ui/views/TestsView.h
        src/ui/views/TestsView.cpp
        src/ui/views/FmeaView.h
        src/ui/views/FmeaView.cpp
        src/ui/views/TraceabilityView.h
        src/ui/views/TraceabilityView.cpp
        src/ui/views/WikiView.h
        src/ui/views/WikiView.cpp
    )

    target_link_libraries(plm_ui PUBLIC
        plm_core
        Qt6::Gui
        Qt6::Widgets
    )

    if (NOT MSVC)
        target_compile_options(plm_ui PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    set(CMAKE_AUTORCC ON)
    add_executable(advanced-plm src/main.cpp resources/icons.qrc)
    target_link_libraries(advanced-plm PRIVATE plm_ui)

    qt_add_translations(advanced-plm
        TS_FILES translations/advanced_plm_pt_BR.ts
        RESOURCE_PREFIX "/i18n"
    )
endif()

# ---------------------------------------------------------------------------
# Automated Unit & GUI Integration Tests (Qt6::Test via CTest)
# ---------------------------------------------------------------------------
enable_testing()

function(add_plm_test target_name source_file)
    add_executable(${target_name} ${source_file})
    target_link_libraries(${target_name} PRIVATE plm_core Qt6::Test)
    add_test(NAME ${target_name} COMMAND ${target_name})
endfunction()

add_plm_test(test_yaml_roundtrip tests/test_yaml_roundtrip.cpp)
add_plm_test(test_project_inheritance tests/test_project_inheritance.cpp)
add_plm_test(test_repository_and_index tests/test_repository_and_index.cpp)
add_plm_test(test_fmea_and_wsjf tests/test_fmea_and_wsjf.cpp)
add_plm_test(test_lifecycle_and_baselines tests/test_lifecycle_and_baselines.cpp)
add_plm_test(test_subproject_rollup tests/test_subproject_rollup.cpp)
add_plm_test(test_history_and_suspect_diff tests/test_history_and_suspect_diff.cpp)

if (BUILD_PLM_GUI)
    add_executable(test_gui_workflows tests/test_gui_workflows.cpp resources/icons.qrc)
    target_link_libraries(test_gui_workflows PRIVATE plm_ui Qt6::Test)
    add_test(NAME test_gui_workflows COMMAND test_gui_workflows)
    set_tests_properties(test_gui_workflows PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test_tags tests/test_tags.cpp)
    target_link_libraries(test_tags PRIVATE plm_core plm_ui Qt6::Test Qt6::Widgets)
    add_test(NAME test_tags COMMAND test_tags)
    set_tests_properties(test_tags PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# ---------------------------------------------------------------------------
# Reproducible Validation Workspace Generator Tool
# ---------------------------------------------------------------------------
add_executable(seed_validation_workspace tools/seed_validation_workspace.cpp)
target_link_libraries(seed_validation_workspace PRIVATE
    plm_core
    Qt6::Gui
)
if (NOT MSVC)
    target_compile_options(seed_validation_workspace PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(seed_fsae_workspace tools/seed_fsae_workspace.cpp)
target_link_libraries(seed_fsae_workspace PRIVATE
    plm_core
    Qt6::Gui
)
if (NOT MSVC)
    target_compile_options(seed_fsae_workspace PRIVATE -Wall -Wextra -Wpedantic)
endif()
