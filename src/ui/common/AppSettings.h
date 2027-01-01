#pragma once

#include "core/service/AutoTagEngine.h"

#include <QFont>
#include <QSet>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <algorithm>

namespace plm::AppSettings {

inline QSettings store() {
    return QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
}

inline QFont makeBoldFont(QFont f) {
    f.setStyleName(QString());
    f.setBold(true);
    f.setWeight(QFont::Bold);
    return f;
}

inline QSet<int> readIntSet(const QString& key, const QSet<int>& defaultVal) {
    const QSettings s = store();
    if (!s.contains(key)) return defaultVal;
    const QString raw = s.value(key).toString().trimmed();
    QSet<int> result;
    const QStringList parts = raw.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        bool ok = false;
        const int v = part.trimmed().toInt(&ok);
        if (ok) result.insert(v);
    }
    return result;
}

inline void writeIntSet(const QString& key, const QSet<int>& values) {
    QList<int> sorted = values.values();
    std::sort(sorted.begin(), sorted.end());
    QStringList parts;
    parts.reserve(sorted.size());
    for (int v : sorted) {
        parts.append(QString::number(v));
    }
    store().setValue(key, parts.join(QLatin1Char(',')));
}

// ---------------------------------------------------------------------------
// General & Engineer Profile
// ---------------------------------------------------------------------------
inline QString defaultUserName() {
    QString user = qEnvironmentVariable("USER").trimmed();
    if (user.isEmpty()) user = qEnvironmentVariable("USERNAME").trimmed();
    return user.isEmpty() ? QStringLiteral("Engineer") : user;
}

inline QString userName() {
    const QString v = store().value(QStringLiteral("profile/user_name")).toString().trimmed();
    return v.isEmpty() ? defaultUserName() : v;
}
inline void setUserName(const QString& name) {
    store().setValue(QStringLiteral("profile/user_name"), name.trimmed());
}

inline QString userEmail() {
    return store().value(QStringLiteral("profile/user_email")).toString().trimmed();
}
inline void setUserEmail(const QString& email) {
    store().setValue(QStringLiteral("profile/user_email"), email.trimmed());
}

inline QString language() {
    return store().value(QStringLiteral("ui/language"), QStringLiteral("en_US")).toString();
}
inline void setLanguage(const QString& lang) {
    store().setValue(QStringLiteral("ui/language"), lang);
}

inline QString iconThemeMode() {
    return store().value(QStringLiteral("ui/icon_theme_mode"), QStringLiteral("system")).toString();
}
inline void setIconThemeMode(const QString& mode) {
    store().setValue(QStringLiteral("ui/icon_theme_mode"), mode);
}

inline bool hidePanelsOnWelcome() {
    return store().value(QStringLiteral("ui/hide_panels_on_welcome"), true).toBool();
}
inline void setHidePanelsOnWelcome(bool v) {
    store().setValue(QStringLiteral("ui/hide_panels_on_welcome"), v);
}

inline bool rememberPanelVisibility() {
    return store().value(QStringLiteral("ui/remember_panel_visibility"), true).toBool();
}
inline void setRememberPanelVisibility(bool v) {
    store().setValue(QStringLiteral("ui/remember_panel_visibility"), v);
}

inline bool showViewsInProjectExplorer() {
    return store().value(QStringLiteral("ui/show_views_in_project_explorer"), false).toBool();
}
inline void setShowViewsInProjectExplorer(bool v) {
    store().setValue(QStringLiteral("ui/show_views_in_project_explorer"), v);
}

inline bool viewsDockGroupByCategory() {
    return store().value(QStringLiteral("ui/views_dock_group_by_category"), false).toBool();
}
inline void setViewsDockGroupByCategory(bool v) {
    store().setValue(QStringLiteral("ui/views_dock_group_by_category"), v);
}

inline bool projectExplorerShowPrefix() {
    return store().value(QStringLiteral("ui/project_explorer_show_prefix"), false).toBool();
}
inline void setProjectExplorerShowPrefix(bool v) {
    store().setValue(QStringLiteral("ui/project_explorer_show_prefix"), v);
}

inline bool projectExplorerShowInheritance() {
    return store().value(QStringLiteral("ui/project_explorer_show_inheritance"), false).toBool();
}
inline void setProjectExplorerShowInheritance(bool v) {
    store().setValue(QStringLiteral("ui/project_explorer_show_inheritance"), v);
}

inline bool editorReadOnlyDefault() {
    return store().value(QStringLiteral("editor/read_only_default"), true).toBool();
}
inline void setEditorReadOnlyDefault(bool v) {
    store().setValue(QStringLiteral("editor/read_only_default"), v);
}

inline bool editorTabHideId() {
    return store().value(QStringLiteral("editor/tab_hide_id"), true).toBool();
}
inline void setEditorTabHideId(bool v) {
    store().setValue(QStringLiteral("editor/tab_hide_id"), v);
}

inline bool editorTabShowIcon() {
    return store().value(QStringLiteral("editor/tab_show_icon"), true).toBool();
}
inline void setEditorTabShowIcon(bool v) {
    store().setValue(QStringLiteral("editor/tab_show_icon"), v);
}

inline bool editorTabShowType() {
    return store().value(QStringLiteral("editor/tab_show_type"), false).toBool();
}
inline void setEditorTabShowType(bool v) {
    store().setValue(QStringLiteral("editor/tab_show_type"), v);
}

inline bool floatingFilters() {
    return store().value(QStringLiteral("ui/floating_filters"), true).toBool();
}
inline void setFloatingFilters(bool v) {
    store().setValue(QStringLiteral("ui/floating_filters"), v);
}

inline QString branchLineStyle() {
    const QString v = store().value(QStringLiteral("ui/branch_line_style"), QStringLiteral("dotted")).toString();
    if (v == QLatin1String("solid") || v == QLatin1String("modern") || v == QLatin1String("none")) return v;
    return QStringLiteral("dotted");
}
inline void setBranchLineStyle(const QString& v) {
    QString norm = QStringLiteral("dotted");
    if (v == QLatin1String("solid") || v == QLatin1String("modern") || v == QLatin1String("none")) norm = v;
    store().setValue(QStringLiteral("ui/branch_line_style"), norm);
}

inline QString hierarchyBandStyle() {
    const QString v = store().value(QStringLiteral("ui/hierarchy_band_style"), QStringLiteral("classic_gray")).toString();
    if (v == QLatin1String("classic_steel") || v == QLatin1String("none")) return v;
    return QStringLiteral("classic_gray");
}
inline void setHierarchyBandStyle(const QString& v) {
    QString norm = QStringLiteral("classic_gray");
    if (v == QLatin1String("classic_steel") || v == QLatin1String("none")) norm = v;
    store().setValue(QStringLiteral("ui/hierarchy_band_style"), norm);
}

inline bool hierarchyBandShading() {
    return store().value(QStringLiteral("ui/hierarchy_band_shading"), true).toBool();
}
inline void setHierarchyBandShading(bool v) {
    store().setValue(QStringLiteral("ui/hierarchy_band_shading"), v);
}

inline bool hierarchyBeveledHeaders() {
    return store().value(QStringLiteral("ui/hierarchy_beveled_headers"), true).toBool();
}
inline void setHierarchyBeveledHeaders(bool v) {
    store().setValue(QStringLiteral("ui/hierarchy_beveled_headers"), v);
}

inline bool hierarchySteppedHeight() {
    return store().value(QStringLiteral("ui/hierarchy_stepped_height"), true).toBool();
}
inline void setHierarchySteppedHeight(bool v) {
    store().setValue(QStringLiteral("ui/hierarchy_stepped_height"), v);
}

inline bool hierarchyUnbrokenGroupRows() {
    return store().value(QStringLiteral("ui/hierarchy_unbroken_group_rows"), true).toBool();
}
inline void setHierarchyUnbrokenGroupRows(bool v) {
    store().setValue(QStringLiteral("ui/hierarchy_unbroken_group_rows"), v);
}

inline bool hierarchyShowRollups() {
    return store().value(QStringLiteral("ui/hierarchy_show_rollups"), true).toBool();
}
inline void setHierarchyShowRollups(bool v) {
    store().setValue(QStringLiteral("ui/hierarchy_show_rollups"), v);
}

inline int tableRowHeight() {
    const int h = store().value(QStringLiteral("ui/table_row_height"), 22).toInt();
    return std::clamp(h, 20, 36);
}
inline void setTableRowHeight(int h) {
    store().setValue(QStringLiteral("ui/table_row_height"), std::clamp(h, 20, 36));
}

inline bool alternatingRowColors() {
    return store().value(QStringLiteral("ui/alternating_rows"), true).toBool();
}
inline void setAlternatingRowColors(bool v) {
    store().setValue(QStringLiteral("ui/alternating_rows"), v);
}

inline bool showTableRowGridlines() {
    return store().value(QStringLiteral("ui/table_row_gridlines"), true).toBool();
}
inline void setShowTableRowGridlines(bool v) {
    store().setValue(QStringLiteral("ui/table_row_gridlines"), v);
}

inline bool showTableColumnGridlines() {
    return store().value(QStringLiteral("ui/table_column_gridlines"), true).toBool();
}
inline void setShowTableColumnGridlines(bool v) {
    store().setValue(QStringLiteral("ui/table_column_gridlines"), v);
}

inline bool extendTableGridToViewport() {
    return store().value(QStringLiteral("ui/table_extend_grid_to_viewport"), true).toBool();
}
inline void setExtendTableGridToViewport(bool v) {
    store().setValue(QStringLiteral("ui/table_extend_grid_to_viewport"), v);
}

inline bool extendTableAltRowsToViewport() {
    return store().value(QStringLiteral("ui/table_extend_alt_rows"), true).toBool();
}
inline void setExtendTableAltRowsToViewport(bool v) {
    store().setValue(QStringLiteral("ui/table_extend_alt_rows"), v);
}

inline bool highlightOverdueItems() {
    return store().value(QStringLiteral("ui/highlight_overdue_items"), true).toBool();
}
inline void setHighlightOverdueItems(bool v) {
    store().setValue(QStringLiteral("ui/highlight_overdue_items"), v);
}

inline bool showTitleIcons() {
    return store().value(QStringLiteral("ui/show_title_icons"), true).toBool();
}
inline void setShowTitleIcons(bool enabled) {
    store().setValue(QStringLiteral("ui/show_title_icons"), enabled);
}

inline bool highlightAutoTagText() {
    return highlightOverdueItems();
}
inline void setHighlightAutoTagText(bool v) {
    setHighlightOverdueItems(v);
}

// ---------------------------------------------------------------------------
// Requirements
// ---------------------------------------------------------------------------
inline QString reqDisplayMode() {
    const QString v = store().value(QStringLiteral("req/display_mode"), QStringLiteral("statement")).toString();
    if (v == QLatin1String("title_statement") || v == QLatin1String("title_and_statement")) {
        return QStringLiteral("title_statement");
    }
    if (v == QLatin1String("title")) return QStringLiteral("title");
    return QStringLiteral("statement");
}
inline void setReqDisplayMode(const QString& v) {
    QString norm = QStringLiteral("statement");
    if (v == QLatin1String("title_statement") || v == QLatin1String("title_and_statement")) {
        norm = QStringLiteral("title_statement");
    } else if (v == QLatin1String("title")) {
        norm = QStringLiteral("title");
    }
    store().setValue(QStringLiteral("req/display_mode"), norm);
}

inline QString reqNumberingMode() {
    const QString v = store().value(QStringLiteral("req/numbering_mode"), QStringLiteral("headings")).toString();
    if (v == QLatin1String("all") || v == QLatin1String("none")) return v;
    return QStringLiteral("headings");
}
inline void setReqNumberingMode(const QString& v) {
    QString norm = QStringLiteral("headings");
    if (v == QLatin1String("all") || v == QLatin1String("none")) norm = v;
    store().setValue(QStringLiteral("req/numbering_mode"), norm);
}

inline bool reqShowThumbnails() {
    return store().value(QStringLiteral("req/show_thumbnails"), true).toBool();
}
inline void setReqShowThumbnails(bool v) {
    store().setValue(QStringLiteral("req/show_thumbnails"), v);
}

inline int reqThumbMaxHeight() {
    return std::clamp(store().value(QStringLiteral("req/thumb_max_height"), 120).toInt(), 60, 220);
}
inline void setReqThumbMaxHeight(int h) {
    store().setValue(QStringLiteral("req/thumb_max_height"), std::clamp(h, 60, 220));
}

inline bool reqShowAttachmentLine() {
    return store().value(QStringLiteral("req/show_attachment_line"), true).toBool();
}
inline void setReqShowAttachmentLine(bool v) {
    store().setValue(QStringLiteral("req/show_attachment_line"), v);
}

inline bool reqColorizeStatus() {
    return store().value(QStringLiteral("req/colorize_status"), true).toBool();
}
inline void setReqColorizeStatus(bool v) {
    store().setValue(QStringLiteral("req/colorize_status"), v);
}

inline bool reqOutlineCounts() {
    return store().value(QStringLiteral("req/outline_counts"), true).toBool();
}
inline void setReqOutlineCounts(bool v) {
    store().setValue(QStringLiteral("req/outline_counts"), v);
}

inline QString reqHierarchyColumn() {
    const QString v = store().value(QStringLiteral("req/hierarchy_column"), QStringLiteral("title")).toString();
    return (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title");
}
inline void setReqHierarchyColumn(const QString& v) {
    store().setValue(QStringLiteral("req/hierarchy_column"),
                     (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title"));
}
inline int reqHierarchyColumnIndex() {
    return (reqHierarchyColumn() == QLatin1String("title")) ? 1 : 0;
}

inline bool reqBoldHeadings() {
    return store().value(QStringLiteral("req/bold_headings"), true).toBool();
}
inline void setReqBoldHeadings(bool v) {
    store().setValue(QStringLiteral("req/bold_headings"), v);
}

inline bool reqMarkdownHeadings() {
    return store().value(QStringLiteral("req/markdown_headings"), true).toBool();
}
inline void setReqMarkdownHeadings(bool v) {
    store().setValue(QStringLiteral("req/markdown_headings"), v);
}

inline double reqHeadingDeltaPt(int level) {
    if (!reqMarkdownHeadings()) return 1.0;
    switch (level) {
    case 1:  return 4.0;
    case 2:  return 2.5;
    case 3:  return 1.25;
    default: return 0.5;
    }
}

inline bool reqFlatList() {
    return store().value(QStringLiteral("req/flat_list"), false).toBool();
}
inline void setReqFlatList(bool v) {
    store().setValue(QStringLiteral("req/flat_list"), v);
}

inline QSet<int> reqWrappedColumns() {
    return readIntSet(QStringLiteral("req/wrapped_columns"), {1});
}
inline void setReqWrappedColumns(const QSet<int>& cols) {
    writeIntSet(QStringLiteral("req/wrapped_columns"), cols);
}

// ---------------------------------------------------------------------------
// Plans & Tasks
// ---------------------------------------------------------------------------
inline QString tasksHierarchyColumn() {
    const QString v = store().value(QStringLiteral("tasks/hierarchy_column"), QStringLiteral("title")).toString();
    return (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title");
}
inline void setTasksHierarchyColumn(const QString& v) {
    store().setValue(QStringLiteral("tasks/hierarchy_column"),
                     (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title"));
}
inline int tasksHierarchyColumnIndex() {
    return (tasksHierarchyColumn() == QLatin1String("title")) ? 1 : 0;
}

inline bool tasksBoldParents() {
    return store().value(QStringLiteral("tasks/bold_parents"), true).toBool();
}
inline void setTasksBoldParents(bool v) {
    store().setValue(QStringLiteral("tasks/bold_parents"), v);
}
inline bool tasksColorizePriority() {
    return store().value(QStringLiteral("tasks/colorize_priority"), true).toBool();
}
inline void setTasksColorizePriority(bool v) {
    store().setValue(QStringLiteral("tasks/colorize_priority"), v);
}

inline bool tasksShowDependencies() {
    return store().value(QStringLiteral("tasks/show_dependencies"), true).toBool();
}
inline void setTasksShowDependencies(bool v) {
    store().setValue(QStringLiteral("tasks/show_dependencies"), v);
}

inline bool kanbanShowFooter() {
    return store().value(QStringLiteral("tasks/kanban_show_footer"), true).toBool();
}
inline void setKanbanShowFooter(bool v) {
    store().setValue(QStringLiteral("tasks/kanban_show_footer"), v);
}

inline int kanbanColumnWidth() {
    return std::clamp(store().value(QStringLiteral("tasks/kanban_col_width"), 235).toInt(), 190, 320);
}
inline void setKanbanColumnWidth(int w) {
    store().setValue(QStringLiteral("tasks/kanban_col_width"), std::clamp(w, 190, 320));
}

inline bool tasksFlatList() {
    return store().value(QStringLiteral("tasks/flat_list"), false).toBool();
}
inline void setTasksFlatList(bool v) {
    store().setValue(QStringLiteral("tasks/flat_list"), v);
}

inline QSet<int> tasksWrappedColumns() {
    return readIntSet(QStringLiteral("tasks/wrapped_columns"), {});
}
inline void setTasksWrappedColumns(const QSet<int>& cols) {
    writeIntSet(QStringLiteral("tasks/wrapped_columns"), cols);
}

// ---------------------------------------------------------------------------
// Schedule (Gantt & Milestones)
// ---------------------------------------------------------------------------
inline QString scheduleHierarchyColumn() {
    const QString v = store().value(QStringLiteral("schedule/hierarchy_column"), QStringLiteral("title")).toString();
    return (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title");
}
inline void setScheduleHierarchyColumn(const QString& v) {
    store().setValue(QStringLiteral("schedule/hierarchy_column"),
                     (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title"));
}

inline bool scheduleFlatList() {
    return store().value(QStringLiteral("schedule/flat_list"), false).toBool();
}
inline void setScheduleFlatList(bool v) {
    store().setValue(QStringLiteral("schedule/flat_list"), v);
}

inline QString milestonesHierarchyColumn() {
    const QString v = store().value(QStringLiteral("milestones/hierarchy_column"), QStringLiteral("title")).toString();
    return (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title");
}
inline void setMilestonesHierarchyColumn(const QString& v) {
    store().setValue(QStringLiteral("milestones/hierarchy_column"),
                     (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title"));
}

inline bool milestonesFlatList() {
    return store().value(QStringLiteral("milestones/flat_list"), false).toBool();
}
inline void setMilestonesFlatList(bool v) {
    store().setValue(QStringLiteral("milestones/flat_list"), v);
}

inline int ganttDayWidth() {
    return std::clamp(store().value(QStringLiteral("schedule/gantt_day_width"), 22).toInt(), 14, 40);
}
inline void setGanttDayWidth(int w) {
    store().setValue(QStringLiteral("schedule/gantt_day_width"), std::clamp(w, 14, 40));
}

inline bool ganttShowSprints() {
    return store().value(QStringLiteral("schedule/gantt_show_sprints"), true).toBool();
}
inline void setGanttShowSprints(bool v) {
    store().setValue(QStringLiteral("schedule/gantt_show_sprints"), v);
}

inline bool ganttShowTodayLine() {
    return store().value(QStringLiteral("schedule/gantt_show_today"), true).toBool();
}
inline void setGanttShowTodayLine(bool v) {
    store().setValue(QStringLiteral("schedule/gantt_show_today"), v);
}

inline bool ganttShowDependencies() {
    return store().value(QStringLiteral("schedule/gantt_show_deps"), true).toBool();
}
inline void setGanttShowDependencies(bool v) {
    store().setValue(QStringLiteral("schedule/gantt_show_deps"), v);
}

inline bool ganttShowLabels() {
    return store().value(QStringLiteral("schedule/gantt_show_labels"), true).toBool();
}
inline void setGanttShowLabels(bool v) {
    store().setValue(QStringLiteral("schedule/gantt_show_labels"), v);
}

inline QSet<int> scheduleCalWrappedColumns() {
    return readIntSet(QStringLiteral("schedule/cal_wrapped_columns"), {});
}
inline void setScheduleCalWrappedColumns(const QSet<int>& cols) {
    writeIntSet(QStringLiteral("schedule/cal_wrapped_columns"), cols);
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------
inline QString testsHierarchyColumn() {
    const QString v = store().value(QStringLiteral("tests/hierarchy_column"), QStringLiteral("title")).toString();
    return (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title");
}
inline void setTestsHierarchyColumn(const QString& v) {
    store().setValue(QStringLiteral("tests/hierarchy_column"),
                     (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title"));
}
inline int testsHierarchyColumnIndex() {
    return (testsHierarchyColumn() == QLatin1String("title")) ? 1 : 0;
}

inline bool testsBoldSuites() {
    return store().value(QStringLiteral("tests/bold_suites"), true).toBool();
}
inline void setTestsBoldSuites(bool v) {
    store().setValue(QStringLiteral("tests/bold_suites"), v);
}

inline bool testsColorizeResults() {
    return store().value(QStringLiteral("tests/colorize_results"), true).toBool();
}
inline void setTestsColorizeResults(bool v) {
    store().setValue(QStringLiteral("tests/colorize_results"), v);
}

inline bool testsShowStepCount() {
    return store().value(QStringLiteral("tests/show_step_count"), true).toBool();
}
inline void setTestsShowStepCount(bool v) {
    store().setValue(QStringLiteral("tests/show_step_count"), v);
}

inline bool testsFlatList() {
    return store().value(QStringLiteral("tests/flat_list"), false).toBool();
}
inline void setTestsFlatList(bool v) {
    store().setValue(QStringLiteral("tests/flat_list"), v);
}

inline QSet<int> testsWrappedColumns() {
    return readIntSet(QStringLiteral("tests/wrapped_columns"), {});
}
inline void setTestsWrappedColumns(const QSet<int>& cols) {
    writeIntSet(QStringLiteral("tests/wrapped_columns"), cols);
}

// ---------------------------------------------------------------------------
// FMEA
// ---------------------------------------------------------------------------
inline QString fmeaHierarchyColumn() {
    const QString v = store().value(QStringLiteral("fmea/hierarchy_column"), QStringLiteral("title")).toString();
    return (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title");
}
inline void setFmeaHierarchyColumn(const QString& v) {
    store().setValue(QStringLiteral("fmea/hierarchy_column"),
                     (v == QLatin1String("id")) ? QStringLiteral("id") : QStringLiteral("title"));
}
inline int fmeaHierarchyColumnIndex() {
    return (fmeaHierarchyColumn() == QLatin1String("title")) ? 1 : 0;
}

inline bool fmeaBoldHeaders() {
    return store().value(QStringLiteral("fmea/bold_headers"), true).toBool();
}
inline void setFmeaBoldHeaders(bool v) {
    store().setValue(QStringLiteral("fmea/bold_headers"), v);
}

inline bool fmeaColorizePriority() {
    return store().value(QStringLiteral("fmea/colorize_priority"), true).toBool();
}
inline void setFmeaColorizePriority(bool v) {
    store().setValue(QStringLiteral("fmea/colorize_priority"), v);
}

inline bool fmeaWarnHighAp() {
    return store().value(QStringLiteral("fmea/warn_high_ap"), true).toBool();
}
inline void setFmeaWarnHighAp(bool v) {
    store().setValue(QStringLiteral("fmea/warn_high_ap"), v);
}

inline bool fmeaFlatList() {
    return store().value(QStringLiteral("fmea/flat_list"), false).toBool();
}
inline void setFmeaFlatList(bool v) {
    store().setValue(QStringLiteral("fmea/flat_list"), v);
}

inline bool fmeaGroupByComponent() {
    return store().value(QStringLiteral("fmea/group_by_component"), true).toBool();
}
inline void setFmeaGroupByComponent(bool enabled) {
    store().setValue(QStringLiteral("fmea/group_by_component"), enabled);
}

inline QSet<int> fmeaWrappedColumns() {
    return readIntSet(QStringLiteral("fmea/wrapped_columns"), {});
}
inline void setFmeaWrappedColumns(const QSet<int>& cols) {
    writeIntSet(QStringLiteral("fmea/wrapped_columns"), cols);
}

// ---------------------------------------------------------------------------
// Traceability
// ---------------------------------------------------------------------------
inline bool traceShowDiagnosticBanner() {
    return store().value(QStringLiteral("trace/show_banner"), true).toBool();
}
inline void setTraceShowDiagnosticBanner(bool v) {
    store().setValue(QStringLiteral("trace/show_banner"), v);
}

inline bool traceColorizeHealth() {
    return store().value(QStringLiteral("trace/colorize_health"), true).toBool();
}
inline void setTraceColorizeHealth(bool v) {
    store().setValue(QStringLiteral("trace/colorize_health"), v);
}

inline bool traceWarningJumpsToTab() {
    return store().value(QStringLiteral("trace/warning_jumps_to_tab"), true).toBool();
}
inline void setTraceWarningJumpsToTab(bool v) {
    store().setValue(QStringLiteral("trace/warning_jumps_to_tab"), v);
}

// ---------------------------------------------------------------------------
// Tags & Auto-Tags
// ---------------------------------------------------------------------------
inline bool autoTagsEnabled() {
    return store().value(QStringLiteral("tags/auto_enabled"), true).toBool();
}
inline void setAutoTagsEnabled(bool v) {
    store().setValue(QStringLiteral("tags/auto_enabled"), v);
}

inline bool autoTagOverdue() {
    return store().value(QStringLiteral("tags/auto_overdue"), true).toBool();
}
inline void setAutoTagOverdue(bool v) {
    store().setValue(QStringLiteral("tags/auto_overdue"), v);
}

inline bool autoTagDueSoon() {
    return store().value(QStringLiteral("tags/auto_due_soon"), true).toBool();
}
inline void setAutoTagDueSoon(bool v) {
    store().setValue(QStringLiteral("tags/auto_due_soon"), v);
}

inline int autoTagDueSoonDays() {
    return std::clamp(store().value(QStringLiteral("tags/auto_due_soon_days"), 3).toInt(), 1, 60);
}
inline void setAutoTagDueSoonDays(int d) {
    store().setValue(QStringLiteral("tags/auto_due_soon_days"), std::clamp(d, 1, 60));
}

inline bool autoTagBlocked() {
    return store().value(QStringLiteral("tags/auto_blocked"), true).toBool();
}
inline void setAutoTagBlocked(bool v) {
    store().setValue(QStringLiteral("tags/auto_blocked"), v);
}

inline bool autoTagHighRisk() {
    return store().value(QStringLiteral("tags/auto_high_risk"), true).toBool();
}
inline void setAutoTagHighRisk(bool v) {
    store().setValue(QStringLiteral("tags/auto_high_risk"), v);
}

inline bool autoTagSuspectLink() {
    return store().value(QStringLiteral("tags/auto_suspect_link"), true).toBool();
}
inline void setAutoTagSuspectLink(bool v) {
    store().setValue(QStringLiteral("tags/auto_suspect_link"), v);
}

inline bool autoTagUntraced() {
    return store().value(QStringLiteral("tags/auto_untraced"), true).toBool();
}
inline void setAutoTagUntraced(bool v) {
    store().setValue(QStringLiteral("tags/auto_untraced"), v);
}

inline bool autoTagUnassigned() {
    return store().value(QStringLiteral("tags/auto_unassigned"), true).toBool();
}
inline void setAutoTagUnassigned(bool v) {
    store().setValue(QStringLiteral("tags/auto_unassigned"), v);
}

inline bool autoTagStale() {
    return store().value(QStringLiteral("tags/auto_stale"), true).toBool();
}
inline void setAutoTagStale(bool v) {
    store().setValue(QStringLiteral("tags/auto_stale"), v);
}

inline int autoTagStaleDays() {
    return std::clamp(store().value(QStringLiteral("tags/auto_stale_days"), 14).toInt(), 1, 365);
}
inline void setAutoTagStaleDays(int d) {
    store().setValue(QStringLiteral("tags/auto_stale_days"), std::clamp(d, 1, 365));
}

inline AutoTagConfig autoTagConfig() {
    AutoTagConfig cfg;
    cfg.enabled = autoTagsEnabled();
    cfg.overdue = autoTagOverdue();
    cfg.dueSoon = autoTagDueSoon();
    cfg.dueSoonDays = autoTagDueSoonDays();
    cfg.blocked = autoTagBlocked();
    cfg.highRisk = autoTagHighRisk();
    cfg.suspectLink = autoTagSuspectLink();
    cfg.untraced = autoTagUntraced();
    cfg.unassigned = autoTagUnassigned();
    cfg.stale = autoTagStale();
    cfg.staleDays = autoTagStaleDays();
    return cfg;
}

// ---------------------------------------------------------------------------
// Reset all configured preferences to defaults (preserving window/column state)
// ---------------------------------------------------------------------------
inline void resetToDefaults() {
    QSettings s = store();
    const char* keys[] = {
        "profile/user_name",
        "profile/user_email",
        "ui/language",
        "ui/icon_theme_mode",
        "ui/hide_panels_on_welcome",
        "ui/remember_panel_visibility",
        "ui/show_views_in_project_explorer",
        "ui/views_dock_group_by_category",
        "ui/project_explorer_show_prefix",
        "ui/project_explorer_show_inheritance",
        "editor/read_only_default",
        "editor/tab_hide_id",
        "editor/tab_show_icon",
        "editor/tab_show_type",
        "ui/floating_filters",
        "ui/branch_line_style",
        "ui/hierarchy_band_style",
        "ui/hierarchy_band_shading",
        "ui/hierarchy_beveled_headers",
        "ui/hierarchy_stepped_height",
        "ui/hierarchy_unbroken_group_rows",
        "ui/hierarchy_show_rollups",
        "ui/table_row_height",
        "ui/alternating_rows",
        "ui/table_row_gridlines",
        "ui/table_column_gridlines",
        "ui/table_extend_grid_to_viewport",
        "ui/table_extend_alt_rows",
        "ui/highlight_overdue_items",
        "ui/show_title_icons",
        "req/display_mode",
        "req/numbering_mode",
        "req/show_thumbnails",
        "req/thumb_max_height",
        "req/show_attachment_line",
        "req/colorize_status",
        "req/outline_counts",
        "req/hierarchy_column",
        "req/bold_headings",
        "req/markdown_headings",
        "req/flat_list",
        "req/wrapped_columns",
        "tasks/hierarchy_column",
        "tasks/bold_parents",
        "tasks/colorize_priority",
        "tasks/show_dependencies",
        "tasks/kanban_show_footer",
        "tasks/kanban_col_width",
        "tasks/flat_list",
        "tasks/wrapped_columns",
        "schedule/hierarchy_column",
        "schedule/flat_list",
        "milestones/hierarchy_column",
        "milestones/flat_list",
        "schedule/gantt_day_width",
        "schedule/gantt_show_sprints",
        "schedule/gantt_show_today",
        "schedule/gantt_show_deps",
        "schedule/gantt_show_labels",
        "schedule/cal_wrapped_columns",
        "tests/hierarchy_column",
        "tests/bold_suites",
        "tests/colorize_results",
        "tests/show_step_count",
        "tests/flat_list",
        "tests/wrapped_columns",
        "fmea/hierarchy_column",
        "fmea/bold_headers",
        "fmea/colorize_priority",
        "fmea/warn_high_ap",
        "fmea/flat_list",
        "fmea/group_by_component",
        "fmea/wrapped_columns",
        "trace/show_banner",
        "trace/colorize_health",
        "trace/warning_jumps_to_tab",
        "tags/auto_enabled",
        "tags/auto_overdue",
        "tags/auto_due_soon",
        "tags/auto_due_soon_days",
        "tags/auto_blocked",
        "tags/auto_high_risk",
        "tags/auto_suspect_link",
        "tags/auto_untraced",
        "tags/auto_unassigned",
        "tags/auto_stale",
        "tags/auto_stale_days"
    };
    for (const char* k : keys) {
        s.remove(QLatin1String(k));
    }
}

} // namespace plm::AppSettings
