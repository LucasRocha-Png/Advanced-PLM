#include "core/service/DashboardTemplates.h"
#include "core/model/DashboardLayoutTree.h"

#include <QCoreApplication>

namespace plm {

namespace {

DashboardWidgetInstance makeW(const QString& id,
                              const QString& typeId,
                              int column,
                              int order,
                              const QString& title = {},
                              int heightPx = 0,
                              const QString& accent = {},
                              const QVariantMap& cfg = {}) {
    DashboardWidgetInstance w;
    w.instanceId = id;
    w.typeId = typeId;
    w.column = column;
    w.order = order;
    w.title = title;
    w.heightPx = heightPx;
    w.accentTone = accent;
    w.config = cfg;
    return w;
}

DashboardTab buildOverviewTab(const ProjectConfig* projCfg) {
    DashboardTab tab;
    tab.tabId = QStringLiteral("overview");
    tab.title = QCoreApplication::translate("plm::Core", "Overview");
    tab.iconName = QStringLiteral("overview");
    tab.columnLayout = TabColumnLayout::TwoLeftWide;

    const QString projName = (projCfg && !projCfg->name.isEmpty())
        ? projCfg->name
        : QCoreApplication::translate("plm::Core", "Project Overview");
    const QString welcomeMd = QCoreApplication::translate(
        "plm::Core",
        "### %1\n\n"
        "Document mission goals, architecture decisions, and live links to any artifact using `[[ARTIFACT-ID]]`.\n\n"
        "- Click **Edit** or the **gear icon** on any widget to customize text, photos, or query filters.\n"
        "- Drag any widget header to reorder vertically or move it across columns (or into the top full-width banner).\n"
        "- Use the **Layout** selector above to switch between 1, 2, or 3 columns at any time.")
        .arg(projName);

    QVariantMap bannerCfg;
    bannerCfg.insert(QStringLiteral("show_metadata"), true);

    QVariantMap kpiCfg;
    kpiCfg.insert(QStringLiteral("metrics"),
                  QStringList{QStringLiteral("work"),
                              QStringLiteral("requirements"),
                              QStringLiteral("verification"),
                              QStringLiteral("fmea"),
                              QStringLiteral("traceability")});

    QVariantMap mdCfg;
    mdCfg.insert(QStringLiteral("markdown"), welcomeMd);

    QVariantMap workCfg;
    workCfg.insert(QStringLiteral("scope"), QStringLiteral("open"));
    workCfg.insert(QStringLiteral("max_rows"), 25);

    QVariantMap galleryCfg;
    galleryCfg.insert(QStringLiteral("layout"), QStringLiteral("strip"));
    galleryCfg.insert(QStringLiteral("photos"), QVariantList{});

    QVariantMap fmeaCfg;
    fmeaCfg.insert(QStringLiteral("ap_filter"), QStringLiteral("High"));
    fmeaCfg.insert(QStringLiteral("max_rows"), 15);

    tab.widgets = {
        // Full-width top banner zone (column = -1)
        makeW(QStringLiteral("ov-banner"),  QStringLiteral("project_banner"),        kDashboardTopZoneColumn, 0, QString(), 0, QStringLiteral("SteelBlue"), bannerCfg),
        makeW(QStringLiteral("ov-phases"),  QStringLiteral("lifecycle_phases"),      kDashboardTopZoneColumn, 1),
        makeW(QStringLiteral("ov-kpis"),    QStringLiteral("kpi_scorecard"),         kDashboardTopZoneColumn, 2, QString(), 0, QString(), kpiCfg),

        // Column 0 (Left 62%)
        makeW(QStringLiteral("ov-notes"),   QStringLiteral("markdown_text"),         0, 0, QCoreApplication::translate("plm::Core", "Project Brief & Notes"), 185, QString(), mdCfg),
        makeW(QStringLiteral("ov-work"),    QStringLiteral("work_items_query"),      0, 1, QCoreApplication::translate("plm::Core", "Active Sprint & Open Work"), 270, QStringLiteral("SteelBlue"), workCfg),
        makeW(QStringLiteral("ov-ms"),      QStringLiteral("milestones_tracker"),    0, 2, QCoreApplication::translate("plm::Core", "Milestones & Gates"), 210),
        makeW(QStringLiteral("ov-subs"),    QStringLiteral("subproject_rollup"),     0, 3, QCoreApplication::translate("plm::Core", "Subproject Roll-up"), 200),
        makeW(QStringLiteral("ov-gate"),    QStringLiteral("gate_readiness"),        0, 4, QCoreApplication::translate("plm::Core", "Phase Gate Readiness"), 200),

        // Column 1 (Right 38%)
        makeW(QStringLiteral("ov-photos"),  QStringLiteral("photo_gallery"),         1, 0, QCoreApplication::translate("plm::Core", "Project Photos & Media"), 190, QString(), galleryCfg),
        makeW(QStringLiteral("ov-health"),  QStringLiteral("engineering_health"),    1, 1, QCoreApplication::translate("plm::Core", "Engineering Health & Distribution"), 205, QStringLiteral("MintGreen")),
        makeW(QStringLiteral("ov-fmea"),    QStringLiteral("fmea_high_risk"),        1, 2, QCoreApplication::translate("plm::Core", "High-Priority Failure Modes (FMEA)"), 220, QStringLiteral("Crimson"), fmeaCfg),
        makeW(QStringLiteral("ov-trace"),   QStringLiteral("traceability_attention"),1, 3, QCoreApplication::translate("plm::Core", "Traceability Attention"), 205, QStringLiteral("Plum"))
    };

    DashboardLayoutTree::normalizeTab(tab);
    return tab;
}

DashboardTab buildExecutionTab() {
    DashboardTab tab;
    tab.tabId = QStringLiteral("execution");
    tab.title = QCoreApplication::translate("plm::Core", "Execution & Sprints");
    tab.iconName = QStringLiteral("sprint");
    tab.columnLayout = TabColumnLayout::TwoEqual;

    QVariantMap distCfg;
    distCfg.insert(QStringLiteral("group_by"), QStringLiteral("status"));
    distCfg.insert(QStringLiteral("chart_type"), QStringLiteral("bar"));

    tab.widgets = {
        makeW(QStringLiteral("ex-sprint"),   QStringLiteral("sprint_summary"),          kDashboardTopZoneColumn, 0, QString(), 0, QStringLiteral("SteelBlue")),
        makeW(QStringLiteral("ex-burndown"), QStringLiteral("sprint_burndown_chart"),   0, 0, QString(), 250, QStringLiteral("SteelBlue")),
        makeW(QStringLiteral("ex-dist"),     QStringLiteral("work_distribution_chart"), 0, 1, QString(), 230, QString(), distCfg),
        makeW(QStringLiteral("ex-mywork"),   QStringLiteral("my_work"),                 0, 2, QString(), 220, QStringLiteral("Amber")),
        makeW(QStringLiteral("ex-velocity"), QStringLiteral("velocity_chart"),          1, 0, QString(), 250, QStringLiteral("Teal")),
        makeW(QStringLiteral("ex-wsjf"),     QStringLiteral("wsjf_backlog"),            1, 1, QString(), 230),
        makeW(QStringLiteral("ex-ecr"),      QStringLiteral("ecr_defect_watch"),        1, 2, QString(), 220, QStringLiteral("Crimson"))
    };

    DashboardLayoutTree::normalizeTab(tab);
    return tab;
}

DashboardTab buildQualityTab() {
    DashboardTab tab;
    tab.tabId = QStringLiteral("quality");
    tab.title = QCoreApplication::translate("plm::Core", "Quality & V&V");
    tab.iconName = QStringLiteral("tests");
    tab.columnLayout = TabColumnLayout::TwoEqual;

    QVariantMap reqUncovCfg;
    reqUncovCfg.insert(QStringLiteral("special_filter"), QStringLiteral("uncovered"));
    reqUncovCfg.insert(QStringLiteral("max_rows"), 25);

    tab.widgets = {
        makeW(QStringLiteral("qv-testchart"), QStringLiteral("test_execution_chart"),        0, 0, QString(), 250, QStringLiteral("MintGreen")),
        makeW(QStringLiteral("qv-specs"),     QStringLiteral("req_specs_overview"),          0, 1, QString(), 225),
        makeW(QStringLiteral("qv-uncov"),     QStringLiteral("requirements_query"),          0, 2, QCoreApplication::translate("plm::Core", "Uncovered Requirements"), 235, QStringLiteral("Amber"), reqUncovCfg),
        makeW(QStringLiteral("qv-reqchart"),  QStringLiteral("requirements_coverage_chart"), 1, 0, QString(), 250, QStringLiteral("SteelBlue")),
        makeW(QStringLiteral("qv-plans"),     QStringLiteral("test_plans_tracker"),          1, 1, QString(), 225),
        makeW(QStringLiteral("qv-failed"),    QStringLiteral("failed_tests_watch"),          1, 2, QString(), 235, QStringLiteral("Crimson"))
    };

    DashboardLayoutTree::normalizeTab(tab);
    return tab;
}

DashboardTab buildRiskTraceTab() {
    DashboardTab tab;
    tab.tabId = QStringLiteral("risk_trace");
    tab.title = QCoreApplication::translate("plm::Core", "Risk & Traceability");
    tab.iconName = QStringLiteral("fmea");
    tab.columnLayout = TabColumnLayout::TwoEqual;

    tab.widgets = {
        makeW(QStringLiteral("rt-matrix"),   QStringLiteral("fmea_risk_matrix"),       0, 0, QString(), 290, QStringLiteral("Crimson")),
        makeW(QStringLiteral("rt-vmodel"),   QStringLiteral("traceability_summary"),   0, 1, QString(), 210, QStringLiteral("Plum")),
        makeW(QStringLiteral("rt-suspects"), QStringLiteral("traceability_attention"), 0, 2, QString(), 220, QStringLiteral("Plum")),
        makeW(QStringLiteral("rt-fmea"),     QStringLiteral("fmea_high_risk"),         1, 0, QString(), 290, QStringLiteral("Crimson")),
        makeW(QStringLiteral("rt-problems"), QStringLiteral("problems_summary"),       1, 1, QString(), 210, QStringLiteral("Amber")),
        makeW(QStringLiteral("rt-activity"), QStringLiteral("activity_feed"),          1, 2, QString(), 210),
        makeW(QStringLiteral("rt-git"),      QStringLiteral("git_status_widget"),      1, 3, QString(), 155)
    };

    DashboardLayoutTree::normalizeTab(tab);
    return tab;
}

} // namespace

QList<DashboardTemplateInfo> DashboardTemplates::availableTemplates() {
    return {
        {QStringLiteral("elm_default"),
         QCoreApplication::translate("plm::Core", "Complete Program Home (4 Tabs)"),
         QCoreApplication::translate("plm::Core", "Pre-configured 4-tab home: Overview, Execution & Sprints, Quality & V&V, and Risk & Traceability.")},
        {QStringLiteral("executive_home"),
         QCoreApplication::translate("plm::Core", "Executive Overview (Single Tab)"),
         QCoreApplication::translate("plm::Core", "Single-tab unified Project Home with Banner, KPIs, Notes, Photos, Work Items, Health, and FMEA.")},
        {QStringLiteral("agile_sprint"),
         QCoreApplication::translate("plm::Core", "Agile & Sprint Execution"),
         QCoreApplication::translate("plm::Core", "Focused on Sprint Summary, Burndown, Velocity, My Work, WSJF Backlog, and ECR/Defects.")},
        {QStringLiteral("requirements_doors"),
         QCoreApplication::translate("plm::Core", "Requirements Engineering"),
         QCoreApplication::translate("plm::Core", "Requirement Specs, Coverage Chart, Uncovered Requirements, Suspect Links, and Quick Search.")},
        {QStringLiteral("verification_vv"),
         QCoreApplication::translate("plm::Core", "Verification & Quality"),
         QCoreApplication::translate("plm::Core", "Test Execution Donut, Requirements Coverage, Test Plans & Builds, and Failed Tests Watch.")},
        {QStringLiteral("safety_fmea"),
         QCoreApplication::translate("plm::Core", "Safety & FMEA Risk Analysis"),
         QCoreApplication::translate("plm::Core", "Interactive 10x10 FMEA Risk Matrix, High-AP Failure Modes, V-Model Traceability, and Gate Readiness.")},
        {QStringLiteral("blank"),
         QCoreApplication::translate("plm::Core", "Blank Canvas"),
         QCoreApplication::translate("plm::Core", "Starts with an empty 2-column layout so you can place widgets, notes, and photos freely.")}
    };
}

DashboardConfig DashboardTemplates::makeDefaultElmDashboard(const ProjectConfig* projCfg) {
    DashboardConfig cfg;
    cfg.schemaVersion = 2;
    cfg.inheritFromParent = false;
    cfg.tabs = {
        buildOverviewTab(projCfg),
        buildExecutionTab(),
        buildQualityTab(),
        buildRiskTraceTab()
    };
    cfg.activeTabId = cfg.tabs.first().tabId;
    return cfg;
}

DashboardConfig DashboardTemplates::createFromTemplate(const QString& templateId,
                                                       const ProjectConfig* projCfg) {
    if (templateId == QLatin1String("elm_default") || templateId.isEmpty()) {
        return makeDefaultElmDashboard(projCfg);
    }

    DashboardConfig cfg;
    cfg.schemaVersion = 2;
    cfg.inheritFromParent = false;

    if (templateId == QLatin1String("executive_home")) {
        cfg.tabs = {buildOverviewTab(projCfg)};
    } else if (templateId == QLatin1String("agile_sprint")) {
        cfg.tabs = {buildExecutionTab()};
    } else if (templateId == QLatin1String("verification_vv")) {
        cfg.tabs = {buildQualityTab()};
    } else if (templateId == QLatin1String("safety_fmea")) {
        cfg.tabs = {buildRiskTraceTab()};
    } else if (templateId == QLatin1String("requirements_doors")) {
        DashboardTab tab;
        tab.tabId = QStringLiteral("requirements");
        tab.title = QCoreApplication::translate("plm::Core", "Requirements");
        tab.iconName = QStringLiteral("requirements");
        tab.columnLayout = TabColumnLayout::TwoLeftWide;
        tab.widgets = {
            makeW(QStringLiteral("rq-search"),  QStringLiteral("quick_search_widget"),         kDashboardTopZoneColumn, 0, QString(), 135),
            makeW(QStringLiteral("rq-query"),   QStringLiteral("requirements_query"),          0, 0, QString(), 280),
            makeW(QStringLiteral("rq-specs"),   QStringLiteral("req_specs_overview"),          0, 1, QString(), 220),
            makeW(QStringLiteral("rq-chart"),   QStringLiteral("requirements_coverage_chart"), 1, 0, QString(), 250, QStringLiteral("SteelBlue")),
            makeW(QStringLiteral("rq-trace"),   QStringLiteral("traceability_attention"),      1, 1, QString(), 240, QStringLiteral("Plum"))
        };
        DashboardLayoutTree::normalizeTab(tab);
        cfg.tabs = {tab};
    } else {
        cfg.tabs = {makeBlankTab(QCoreApplication::translate("plm::Core", "Home"))};
    }

    cfg.activeTabId = cfg.tabs.first().tabId;
    return cfg;
}

DashboardTab DashboardTemplates::makeBlankTab(const QString& title) {
    DashboardTab tab;
    tab.tabId = DashboardLayoutTree::generateId(QStringLiteral("tab"));
    tab.title = title.trimmed().isEmpty()
        ? QCoreApplication::translate("plm::Core", "New Tab")
        : title.trimmed();
    tab.columnLayout = TabColumnLayout::TwoEqual;
    return tab;
}

} // namespace plm
