cmake_minimum_required(VERSION 3.22)
project(advanced-plm VERSION 1.0.0 LANGUAGES CXX)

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
    src/core/model/DashboardConfig.h
    src/core/model/DashboardLayoutTree.h
    src/core/model/DashboardLayoutTree.cpp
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
    src/core/service/DashboardTemplates.h
    src/core/service/DashboardTemplates.cpp
    src/core/service/LifecycleService.h
    src/core/service/LifecycleService.cpp
    src/core/service/SprintMetricsService.h
    src/core/service/SprintMetricsService.cpp
    src/core/service/WorkspaceService.h
    src/core/service/WorkspaceService.cpp
    src/core/service/AutoTagEngine.h
    src/core/service/AutoTagEngine.cpp
    src/core/service/WikiService.h
    src/core/service/WikiService.cpp
    src/core/service/GitService.h
    src/core/service/GitService.cpp
    src/core/export/ExportService.h
    src/core/export/ExportService.cpp
)

target_include_directories(plm_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(plm_core PUBLIC
    PLM_APP_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(plm_core PUBLIC
    Qt6::Core
    Qt6::Gui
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
        src/ui/common/ArtifactContextMenuEngine.h
        src/ui/common/ArtifactContextMenuEngine.cpp
        src/ui/common/ArtifactHoverHelper.h
        src/ui/common/ArtifactHoverHelper.cpp
        src/ui/common/ConnectedTreeWidget.h
        src/ui/common/HistoryDiffWidget.h
        src/ui/common/HistoryDiffWidget.cpp
        src/ui/common/IconProvider.h
        src/ui/common/PopupWindowHeader.h
        src/ui/common/PopupWindowHeader.cpp
        src/ui/common/SprintBurndownWidget.h
        src/ui/common/SprintBurndownWidget.cpp
        src/ui/common/TableStyleHelper.h
        src/ui/common/TagEditorWidget.h
        src/ui/common/TagEditorWidget.cpp
        src/ui/common/TagPillDelegate.h
        src/ui/common/TagPillDelegate.cpp
        src/ui/common/TagRenderer.h
        src/ui/common/TagRenderer.cpp
        src/ui/common/TraceabilityGraphWidget.h
        src/ui/common/TraceabilityGraphWidget.cpp
        src/ui/common/WrappedColumnsHelper.h
        src/ui/common/WrappedColumnsHelper.cpp
        src/ui/dialogs/SettingsDialog.h
        src/ui/dialogs/SettingsDialog.cpp
        src/ui/dialogs/ProjectPropertiesDialog.h
        src/ui/dialogs/ProjectPropertiesDialog.cpp
        src/ui/docks/ProjectExplorerDock.h
        src/ui/docks/ProjectExplorerDock.cpp
        src/ui/docks/ViewsDock.h
        src/ui/docks/ViewsDock.cpp
        src/ui/docks/OutlineDock.h
        src/ui/docks/OutlineDock.cpp
        src/ui/docks/ArtifactEditorDock.h
        src/ui/docks/ArtifactEditorDock.cpp
        src/ui/docks/TestRunnerDock.h
        src/ui/docks/TestRunnerDock.cpp
        src/ui/docks/ArtifactInspectorDock.h
        src/ui/docks/ArtifactInspectorDock.cpp
        src/ui/docks/WorkbenchDockTitleBar.h
        src/ui/docks/WorkbenchDockTitleBar.cpp
        src/ui/docks/WorkbenchBottomDock.h
        src/ui/docks/WorkbenchBottomDock.cpp
        src/ui/editors/ArtifactEditorWidget.h
        src/ui/editors/ArtifactEditorWidget.cpp
        src/ui/editors/OptionalDateEdit.h
        src/ui/editors/OptionalDateEdit.cpp
        src/ui/dashboard/DashboardContext.h
        src/ui/dashboard/DashboardWidgetBase.h
        src/ui/dashboard/DashboardWidgetRegistry.h
        src/ui/dashboard/DashboardWidgetRegistry.cpp
        src/ui/dashboard/DashboardChartWidgets.h
        src/ui/dashboard/DashboardChartWidgets.cpp
        src/ui/dashboard/PhotoLightboxDialog.h
        src/ui/dashboard/PhotoLightboxDialog.cpp
        src/ui/dashboard/DashboardWidgetFrame.h
        src/ui/dashboard/DashboardWidgetFrame.cpp
        src/ui/dashboard/DashboardSplitCanvas.h
        src/ui/dashboard/DashboardSplitCanvas.cpp
        src/ui/dashboard/WidgetCatalogDrawer.h
        src/ui/dashboard/WidgetCatalogDrawer.cpp
        src/ui/dashboard/widgets/DashboardWidgetHelpers.h
        src/ui/dashboard/widgets/ContentMediaWidgets.h
        src/ui/dashboard/widgets/ContentMediaWidgets.cpp
        src/ui/dashboard/widgets/ExecutiveLifecycleWidgets.h
        src/ui/dashboard/widgets/ExecutiveLifecycleWidgets.cpp
        src/ui/dashboard/widgets/AgileWorkWidgets.h
        src/ui/dashboard/widgets/AgileWorkWidgets.cpp
        src/ui/dashboard/widgets/RequirementsQualityWidgets.h
        src/ui/dashboard/widgets/RequirementsQualityWidgets.cpp
        src/ui/dashboard/widgets/RiskTraceSystemWidgets.h
        src/ui/dashboard/widgets/RiskTraceSystemWidgets.cpp
        src/ui/views/ProjectHomeView.h
        src/ui/views/ProjectHomeView.cpp
        src/ui/views/LifecycleView.h
        src/ui/views/LifecycleView.cpp
        src/ui/views/TasksView.h
        src/ui/views/TasksView.cpp
        src/ui/views/KanbanBoardWidget.h
        src/ui/views/KanbanBoardWidget.cpp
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
add_plm_test(test_core_batch_a tests/test_core_batch_a.cpp)
add_plm_test(test_dashboard_config tests/test_dashboard_config.cpp)

add_executable(test_core_batch_b tests/test_core_batch_b.cpp)
target_link_libraries(test_core_batch_b PRIVATE plm_core Qt6::Gui Qt6::Test)
if (NOT MSVC)
    target_compile_options(test_core_batch_b PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME test_core_batch_b COMMAND test_core_batch_b)
set_tests_properties(test_core_batch_b PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

if (BUILD_PLM_GUI)
    add_executable(test_gui_workflows tests/test_gui_workflows.cpp resources/icons.qrc)
    target_link_libraries(test_gui_workflows PRIVATE plm_ui Qt6::Test)
    add_test(NAME test_gui_workflows COMMAND test_gui_workflows)
    set_tests_properties(test_gui_workflows PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test_tags tests/test_tags.cpp)
    target_link_libraries(test_tags PRIVATE plm_core plm_ui Qt6::Test Qt6::Widgets)
    add_test(NAME test_tags COMMAND test_tags)
    set_tests_properties(test_tags PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test_context_menu_engine tests/test_context_menu_engine.cpp resources/icons.qrc)
    target_link_libraries(test_context_menu_engine PRIVATE plm_core plm_ui Qt6::Test Qt6::Widgets)
    if (NOT MSVC)
        target_compile_options(test_context_menu_engine PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME test_context_menu_engine COMMAND test_context_menu_engine)
    set_tests_properties(test_context_menu_engine PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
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
