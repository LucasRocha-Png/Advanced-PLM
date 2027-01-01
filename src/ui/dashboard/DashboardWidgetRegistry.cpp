#include "ui/dashboard/DashboardWidgetRegistry.h"
#include "ui/common/IconProvider.h"
#include "ui/dashboard/widgets/AgileWorkWidgets.h"
#include "ui/dashboard/widgets/ContentMediaWidgets.h"
#include "ui/dashboard/widgets/ExecutiveLifecycleWidgets.h"
#include "ui/dashboard/widgets/RequirementsQualityWidgets.h"
#include "ui/dashboard/widgets/RiskTraceSystemWidgets.h"

#include <QCoreApplication>
#include <QLabel>
#include <QVBoxLayout>

namespace plm {

namespace {

class UnknownPlaceholderWidget : public DashboardWidgetBase {
public:
    UnknownPlaceholderWidget(const QString& id, const QString& typeId, QWidget* parent)
        : DashboardWidgetBase(id, typeId, parent) {
        auto* lay = new QVBoxLayout(this);
        auto* lbl = new QLabel(tr("Unknown widget type: %1").arg(typeId), this);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setForegroundRole(QPalette::PlaceholderText);
        lay->addWidget(lbl);
    }
    void refreshData(const DashboardDataSnapshot&) override {}
};

} // namespace

QList<WidgetCategory> DashboardWidgetRegistry::allCategories() {
    return {
        WidgetCategory::ContentMedia,
        WidgetCategory::ExecutiveLifecycle,
        WidgetCategory::AgileWork,
        WidgetCategory::Requirements,
        WidgetCategory::QualityVerification,
        WidgetCategory::RiskTraceability,
        WidgetCategory::ActivitySystem
    };
}

QString DashboardWidgetRegistry::categoryDisplayName(WidgetCategory cat) {
    switch (cat) {
    case WidgetCategory::ContentMedia:        return QCoreApplication::translate("plm::DashboardWidgetRegistry", "Content, Text & Media");
    case WidgetCategory::ExecutiveLifecycle:  return QCoreApplication::translate("plm::DashboardWidgetRegistry", "Executive & Lifecycle");
    case WidgetCategory::AgileWork:           return QCoreApplication::translate("plm::DashboardWidgetRegistry", "Agile & Work Items");
    case WidgetCategory::Requirements:        return QCoreApplication::translate("plm::DashboardWidgetRegistry", "Requirements");
    case WidgetCategory::QualityVerification: return QCoreApplication::translate("plm::DashboardWidgetRegistry", "Quality & V&V");
    case WidgetCategory::RiskTraceability:    return QCoreApplication::translate("plm::DashboardWidgetRegistry", "Risk & Traceability");
    case WidgetCategory::ActivitySystem:      return QCoreApplication::translate("plm::DashboardWidgetRegistry", "Activity, Git & Search");
    }
    return {};
}

const QList<WidgetDescriptor>& DashboardWidgetRegistry::allDescriptors() {
    static const QList<WidgetDescriptor> kDescriptors = []() {
        auto tr = [](const char* s) { return QCoreApplication::translate("plm::DashboardWidgetRegistry", s); };
        QList<WidgetDescriptor> list;

        // Category 1: Content, Text & Media (8)
        list.append({QStringLiteral("project_banner"), WidgetCategory::ContentMedia,
                     tr("Project Banner & Identity"),
                     tr("Hero header with cover photo, project title, subtitle, lifecycle template, active phase, and baseline."),
                     [] { return IconProvider::projectHome(); }, 110, QStringLiteral("SteelBlue"), {},
                     &createProjectBannerWidget});
        list.append({QStringLiteral("markdown_text"), WidgetCategory::ContentMedia,
                     tr("Rich Text / Markdown Note"),
                     tr("Freeform Markdown block with inline editing and live [[ARTIFACT-ID]] links."),
                     [] { return IconProvider::editPage(); }, 185, {}, {},
                     &createMarkdownTextWidget});
        list.append({QStringLiteral("image_card"), WidgetCategory::ContentMedia,
                     tr("Photo / Diagram Card"),
                     tr("Single prototype photo, schematic, or CAD render with caption, lightbox zoom, and optional artifact link."),
                     [] { return IconProvider::attachment(); }, 210, {}, {},
                     &createImageCardWidget});
        list.append({QStringLiteral("photo_gallery"), WidgetCategory::ContentMedia,
                     tr("Photo Gallery / Media Strip"),
                     tr("Multi-photo strip or responsive grid backed by home_assets/ with lightbox caption editor."),
                     [] { return IconProvider::attachment(); }, 185, {}, {},
                     &createPhotoGalleryWidget});
        list.append({QStringLiteral("attachments_library"), WidgetCategory::ContentMedia,
                     tr("Attachments & Files"),
                     tr("Attach PDFs, datasheets, CAD files, or aggregate attachments from project artifacts."),
                     [] { return IconProvider::attachment(); }, 185, {}, {},
                     &createAttachmentsWidget});
        list.append({QStringLiteral("quick_links"), WidgetCategory::ContentMedia,
                     tr("Quick Links & Bookmarks"),
                     tr("Curated shortcuts to artifacts, PLM modules, Wiki pages, or external URLs."),
                     [] { return IconProvider::link(); }, 165, {}, {},
                     &createQuickLinksWidget});
        list.append({QStringLiteral("wiki_embed"), WidgetCategory::ContentMedia,
                     tr("Embedded Wiki Page"),
                     tr("Renders any project Wiki Markdown page inline with live [[ID]] navigation."),
                     [] { return IconProvider::wiki(); }, 220, {}, {},
                     &createWikiEmbedWidget});
        list.append({QStringLiteral("project_owners"), WidgetCategory::ContentMedia,
                     tr("Team & Owners Directory"),
                     tr("Aggregates active artifact owners and workload counts across Work Items, Requirements, and FMEA."),
                     [] { return IconProvider::project(); }, 185, {}, {},
                     &createProjectOwnersWidget});

        // Category 2: Executive KPIs & Lifecycle (8)
        list.append({QStringLiteral("kpi_scorecard"), WidgetCategory::ExecutiveLifecycle,
                     tr("KPI Scorecard Strip"),
                     tr("Configurable row of clickable KPI cards (Work, Requirements, Verification, FMEA, Traceability, Sprint, Gate)."),
                     [] { return IconProvider::dashboard(); }, 104, {}, {},
                     &createKpiScorecardWidget});
        list.append({QStringLiteral("metric_tile"), WidgetCategory::ExecutiveLifecycle,
                     tr("Single Metric Tile"),
                     tr("Focused big-number KPI tile with progress bar for a single selected engineering metric."),
                     [] { return IconProvider::gantt(); }, 120, QStringLiteral("SteelBlue"), {},
                     &createMetricTileWidget});
        list.append({QStringLiteral("lifecycle_phases"), WidgetCategory::ExecutiveLifecycle,
                     tr("Lifecycle Phase Strip"),
                     tr("Interactive ribbon showing all lifecycle phases, active phase star, and quick jump to Lifecycle."),
                     [] { return IconProvider::lifecycle(); }, 68, {}, {},
                     &createLifecyclePhasesWidget});
        list.append({QStringLiteral("gate_readiness"), WidgetCategory::ExecutiveLifecycle,
                     tr("Phase Gate Readiness"),
                     tr("Live pass/fail evaluation of automated phase-gate readiness rules."),
                     [] { return IconProvider::lifecycle(); }, 200, QStringLiteral("MintGreen"), {},
                     &createGateReadinessWidget});
        list.append({QStringLiteral("engineering_health"), WidgetCategory::ExecutiveLifecycle,
                     tr("Engineering Health Bars"),
                     tr("Native progress bars summarizing Work, Requirements, Verification, FMEA mitigation, and Gate health."),
                     [] { return IconProvider::tests(); }, 185, QStringLiteral("MintGreen"), {},
                     &createEngineeringHealthWidget});
        list.append({QStringLiteral("milestones_tracker"), WidgetCategory::ExecutiveLifecycle,
                     tr("Milestones & Gates Tracker"),
                     tr("Upcoming milestones and review gates with target dates, overdue alerts, and completion bars."),
                     [] { return IconProvider::calendar(); }, 200, {}, {},
                     &createMilestonesTrackerWidget});
        list.append({QStringLiteral("subproject_rollup"), WidgetCategory::ExecutiveLifecycle,
                     tr("Subproject Roll-up"),
                     tr("Consolidated metrics across child subprojects with double-click drill-down."),
                     [] { return IconProvider::subproject(); }, 200, {}, {},
                     &createSubprojectRollupWidget});
        list.append({QStringLiteral("baselines_list"), WidgetCategory::ExecutiveLifecycle,
                     tr("Baselines & Snapshots"),
                     tr("Lists captured project baselines with phase, date, and artifact snapshot count."),
                     [] { return IconProvider::clone(); }, 170, {}, {},
                     &createBaselinesListWidget});

        // Category 3: Agile & Work Items (8)
        list.append({QStringLiteral("work_items_query"), WidgetCategory::AgileWork,
                     tr("Work Items Query"),
                     tr("Configurable work item table with saved scope, type, owner, sprint, and text filters."),
                     [] { return IconProvider::tasks(); }, 240, QStringLiteral("SteelBlue"), {},
                     &createWorkItemsQueryWidget});
        list.append({QStringLiteral("my_work"), WidgetCategory::AgileWork,
                     tr("My Work (Assigned to Me)"),
                     tr("Open Work Items, Requirements, and FMEA actions owned by the current local user profile."),
                     [] { return IconProvider::tasks(); }, 200, QStringLiteral("Amber"), {},
                     &createMyWorkWidget});
        list.append({QStringLiteral("sprint_summary"), WidgetCategory::AgileWork,
                     tr("Active Sprint Summary"),
                     tr("Iteration dates, story points, hours, and completion bar for the active or chosen sprint."),
                     [] { return IconProvider::sprint(); }, 110, QStringLiteral("SteelBlue"), {},
                     &createSprintSummaryWidget});
        list.append({QStringLiteral("sprint_burndown_chart"), WidgetCategory::AgileWork,
                     tr("Sprint Burndown Chart"),
                     tr("Native vector line/area chart comparing ideal vs. actual remaining work over sprint days."),
                     [] { return IconProvider::gantt(); }, 250, QStringLiteral("SteelBlue"), {},
                     &createSprintBurndownChartWidget});
        list.append({QStringLiteral("velocity_chart"), WidgetCategory::AgileWork,
                     tr("Team Velocity Chart"),
                     tr("Native bar chart of completed story points per sprint with average velocity reference line."),
                     [] { return IconProvider::gantt(); }, 250, QStringLiteral("Teal"), {},
                     &createVelocityChartWidget});
        list.append({QStringLiteral("work_distribution_chart"), WidgetCategory::AgileWork,
                     tr("Work Distribution Chart"),
                     tr("Bar or donut chart grouping Work Items by Status, Priority, Type, Discipline, Subsystem, or Owner."),
                     [] { return IconProvider::dashboard(); }, 225, {}, {},
                     &createWorkDistributionChartWidget});
        list.append({QStringLiteral("wsjf_backlog"), WidgetCategory::AgileWork,
                     tr("WSJF Priority Backlog"),
                     tr("Open work items ranked by Weighted Shortest Job First (Cost of Delay / Job Size)."),
                     [] { return IconProvider::tasks(); }, 200, {}, {},
                     &createWsjfBacklogWidget});
        list.append({QStringLiteral("ecr_defect_watch"), WidgetCategory::AgileWork,
                     tr("Change Requests & Defects"),
                     tr("Focused watch list for open Engineering Change Requests (ECR/ECO) and Defects."),
                     [] { return IconProvider::workItemType(QStringLiteral("Defect")); }, 200, QStringLiteral("Crimson"), {},
                     &createEcrDefectWatchWidget});

        // Category 4: Requirements (3)
        list.append({QStringLiteral("requirements_query"), WidgetCategory::Requirements,
                     tr("Requirements Query"),
                     tr("Configurable requirements list filterable by specification, uncovered status, safety level, or suspect links."),
                     [] { return IconProvider::requirements(); }, 220, QStringLiteral("SteelBlue"), {},
                     &createRequirementsQueryWidget});
        list.append({QStringLiteral("requirements_coverage_chart"), WidgetCategory::Requirements,
                     tr("Requirements Coverage Chart"),
                     tr("Visual breakdown of test-covered vs. uncovered requirements and approval status."),
                     [] { return IconProvider::gantt(); }, 220, QStringLiteral("SteelBlue"), {},
                     &createRequirementsCoverageChartWidget});
        list.append({QStringLiteral("req_specs_overview"), WidgetCategory::Requirements,
                     tr("Requirement Specs Overview"),
                     tr("Per-specification summary (StRS, SyRS, HRS, SRS, ICD) with test coverage progress bars."),
                     [] { return IconProvider::reqModule(); }, 195, {}, {},
                     &createReqSpecsOverviewWidget});

        // Category 5: Quality & V&V (3)
        list.append({QStringLiteral("test_execution_chart"), WidgetCategory::QualityVerification,
                     tr("Test Execution Status Chart"),
                     tr("Interactive donut chart showing Pass, Fail, Blocked, Conditional, and Not Run execution breakdown."),
                     [] { return IconProvider::tests(); }, 230, QStringLiteral("MintGreen"), {},
                     &createTestExecutionChartWidget});
        list.append({QStringLiteral("test_plans_tracker"), WidgetCategory::QualityVerification,
                     tr("Test Plans & Builds Readiness"),
                     tr("Lists Test Plans, HW/FW builds, failure counts, and pass-rate progress bars."),
                     [] { return IconProvider::testPlan(); }, 195, {}, {},
                     &createTestPlansTrackerWidget});
        list.append({QStringLiteral("failed_tests_watch"), WidgetCategory::QualityVerification,
                     tr("Failed & Blocked Tests"),
                     tr("Actionable triage table of recent Fail and Blocked test executions."),
                     [] { return IconProvider::testResult(QStringLiteral("Fail")); }, 195, QStringLiteral("Crimson"), {},
                     &createFailedTestsWatchWidget});

        // Category 6: Risk & Traceability (4)
        list.append({QStringLiteral("fmea_risk_matrix"), WidgetCategory::RiskTraceability,
                     tr("FMEA Risk Matrix (10×10)"),
                     tr("Interactive Severity × Occurrence heatmap; click any populated cell to inspect its top failure mode."),
                     [] { return IconProvider::fmea(); }, 280, QStringLiteral("Crimson"), {},
                     &createFmeaRiskMatrixWidget});
        list.append({QStringLiteral("fmea_high_risk"), WidgetCategory::RiskTraceability,
                     tr("High-Priority FMEA Watch"),
                     tr("Table of High/Medium Action Priority failure modes sorted by RPN with S/O/D and mitigation status."),
                     [] { return IconProvider::fmeaFailure(QStringLiteral("High")); }, 205, QStringLiteral("Crimson"), {},
                     &createFmeaHighRiskWidget});
        list.append({QStringLiteral("traceability_attention"), WidgetCategory::RiskTraceability,
                     tr("Traceability Attention & Suspects"),
                     tr("Surfaces suspect and broken traceability links with one-click Suspect Review and Graph jump."),
                     [] { return IconProvider::suspectLink(); }, 195, QStringLiteral("Plum"), {},
                     &createTraceabilityAttentionWidget});
        list.append({QStringLiteral("traceability_summary"), WidgetCategory::RiskTraceability,
                     tr("V-Model Traceability Coverage"),
                     tr("Progress funnel from Requirements to Tests, Executions, Work Items, and verified links."),
                     [] { return IconProvider::traceability(); }, 190, QStringLiteral("Plum"), {},
                     &createTraceabilitySummaryWidget});

        // Category 7: Activity, Problems, Git & Search (4)
        list.append({QStringLiteral("activity_feed"), WidgetCategory::ActivitySystem,
                     tr("Recent Activity Feed"),
                     tr("Chronological event stream of recently created or modified project artifacts."),
                     [] { return IconProvider::reload(); }, 200, {}, {},
                     &createActivityFeedWidget});
        list.append({QStringLiteral("problems_summary"), WidgetCategory::ActivitySystem,
                     tr("Problems & Warnings Watch"),
                     tr("Aggregates YAML warnings, blocked work items, unmitigated High-AP FMEA, overdue milestones, and suspects."),
                     [] { return IconProvider::fmea(); }, 195, QStringLiteral("Amber"), {},
                     &createProblemsSummaryWidget});
        list.append({QStringLiteral("git_status_widget"), WidgetCategory::ActivitySystem,
                     tr("Git Repository Status"),
                     tr("Shows active Git branch, staged/modified/untracked file counts, and quick jump to Git Diff."),
                     [] { return IconProvider::properties(); }, 155, {}, {},
                     &createGitStatusWidget});
        list.append({QStringLiteral("quick_search_widget"), WidgetCategory::ActivitySystem,
                     tr("Artifact Quick Search"),
                     tr("Embedded instant FTS5 search bar across all project artifacts."),
                     [] { return IconProvider::search(); }, 175, {}, {},
                     &createQuickSearchWidget});

        return list;
    }();
    return kDescriptors;
}

const WidgetDescriptor* DashboardWidgetRegistry::find(const QString& typeId) {
    for (const auto& d : allDescriptors()) {
        if (d.typeId == typeId) return &d;
    }
    return nullptr;
}

DashboardWidgetBase* DashboardWidgetRegistry::createWidget(const QString& typeId,
                                                           const QString& instanceId,
                                                           const QVariantMap& config,
                                                           QWidget* parent) {
    DashboardWidgetBase* w = nullptr;
    if (const auto* desc = find(typeId)) {
        w = desc->factory(instanceId, parent);
        QVariantMap merged = desc->defaultConfig;
        for (auto it = config.constBegin(); it != config.constEnd(); ++it) {
            merged.insert(it.key(), it.value());
        }
        w->applyConfig(merged);
    } else {
        w = new UnknownPlaceholderWidget(instanceId, typeId, parent);
        w->applyConfig(config);
    }
    return w;
}

} // namespace plm
