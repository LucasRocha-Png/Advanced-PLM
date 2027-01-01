#include "ui/docks/OutlineDock.h"
#include "core/model/ArtifactSchema.h"
#include "core/model/Requirement.h"
#include "core/service/LifecycleService.h"
#include "core/service/WikiService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/TagRenderer.h"
#include "ui/dashboard/DashboardWidgetRegistry.h"
#include "ui/docks/WorkbenchDockTitleBar.h"

#include <QDate>
#include <QDir>
#include <QHeaderView>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QSet>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {
constexpr int kRoleKind       = Qt::UserRole + 1;
constexpr int kRoleId         = Qt::UserRole + 2;
constexpr int kRoleSpecId     = Qt::UserRole + 3;
constexpr int kRoleLineNumber = Qt::UserRole + 4;

constexpr int kGanttWorkItemCap = 150;
constexpr int kTraceSectionCap  = 60;

bool isClosedWorkItemStatus(const QString& status) {
    return status.compare(QLatin1String("Closed"), Qt::CaseInsensitive) == 0 ||
           status.compare(QLatin1String("Resolved"), Qt::CaseInsensitive) == 0 ||
           status.compare(QLatin1String("Done"), Qt::CaseInsensitive) == 0;
}

bool isEpicOrFeatureType(const QString& workItemType) {
    const QString norm = normalizeWorkItemType(workItemType);
    return norm == QLatin1String("Epic") || norm == QLatin1String("Feature");
}

QList<Baseline> collectScopedBaselines(const WorkspaceService* ws,
                                       const QString& projectPath,
                                       bool includeSubs) {
    QList<Baseline> result;
    if (!ws || !ws->isOpen()) return result;
    const QStringList paths = ws->collectProjectAndSubprojectPaths(projectPath, includeSubs);
    for (const QString& pp : paths) {
        const auto loaded = ws->repo().loadBaselines(pp);
        for (Baseline bl : loaded) {
            bl.projectPath = pp;
            result.append(bl);
        }
    }
    std::sort(result.begin(), result.end(), [](const Baseline& a, const Baseline& b) {
        if (a.createdAt != b.createdAt) return a.createdAt > b.createdAt;
        return a.id > b.id;
    });
    return result;
}

QTreeWidgetItem* findItemRecursive(QTreeWidgetItem* node,
                                   const QString& targetKind,
                                   const QString& targetId) {
    if (!node) return nullptr;
    if (node->data(0, kRoleKind).toString() == targetKind &&
        node->data(0, kRoleId).toString() == targetId) {
        return node;
    }
    for (int i = 0; i < node->childCount(); ++i) {
        if (auto* found = findItemRecursive(node->child(i), targetKind, targetId)) {
            return found;
        }
    }
    return nullptr;
}

QTreeWidgetItem* findInTree(QTreeWidget* tree,
                            const QString& targetKind,
                            const QString& targetId) {
    if (!tree) return nullptr;
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (auto* found = findItemRecursive(tree->topLevelItem(i), targetKind, targetId)) {
            return found;
        }
    }
    return nullptr;
}

QTreeWidgetItem* findByKindAndSpecAndId(QTreeWidget* tree,
                                        const QString& targetKind,
                                        const QString& targetSpecId,
                                        const QString& targetId) {
    if (!tree) return nullptr;
    auto search = [&](const auto& self, QTreeWidgetItem* node) -> QTreeWidgetItem* {
        if (!node) return nullptr;
        if (node->data(0, kRoleKind).toString() == targetKind &&
            node->data(0, kRoleSpecId).toString() == targetSpecId &&
            node->data(0, kRoleId).toString() == targetId) {
            return node;
        }
        for (int i = 0; i < node->childCount(); ++i) {
            if (auto* found = self(self, node->child(i))) {
                return found;
            }
        }
        return nullptr;
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (auto* found = search(search, tree->topLevelItem(i))) {
            return found;
        }
    }
    return nullptr;
}

QTreeWidgetItem* findByKindAndLine(QTreeWidget* tree,
                                   const QString& targetKind,
                                   int lineNum) {
    if (!tree) return nullptr;
    auto search = [&](const auto& self, QTreeWidgetItem* node) -> QTreeWidgetItem* {
        if (!node) return nullptr;
        if (node->data(0, kRoleKind).toString() == targetKind &&
            node->data(0, kRoleLineNumber).toInt() == lineNum) {
            return node;
        }
        for (int i = 0; i < node->childCount(); ++i) {
            if (auto* found = self(self, node->child(i))) {
                return found;
            }
        }
        return nullptr;
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (auto* found = search(search, tree->topLevelItem(i))) {
            return found;
        }
    }
    return nullptr;
}

} // namespace

OutlineDock::OutlineDock(WorkspaceService* workspace, QWidget* parent)
    : QDockWidget(tr("Outline"), parent),
      m_ws(workspace) {
    setObjectName(QStringLiteral("OutlineDock"));
    installWorkbenchDockTitleBar(this, Qt::LeftDockWidgetArea);

    auto* container = new QWidget(this);
    auto* lay = new QVBoxLayout(container);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // Compact native top filter & expand/collapse command bar
    auto barParts = createModuleCommandBar(container, QStringLiteral("OutlineToolbarFrame"), true);
    barParts.rowLayout->setContentsMargins(6, 3, 6, 3);
    barParts.rowLayout->setSpacing(4);

    m_filterEdit = new QLineEdit(barParts.rowWidget);
    m_filterEdit->setObjectName(QStringLiteral("OutlineFilterEdit"));
    m_filterEdit->addAction(IconProvider::search(), QLineEdit::LeadingPosition);
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->setPlaceholderText(tr("Filter outline..."));
    styleToolbarInput(m_filterEdit);
    barParts.rowLayout->addWidget(m_filterEdit, 1);

    auto* btnExpandAll = new QToolButton(barParts.rowWidget);
    btnExpandAll->setObjectName(QStringLiteral("OutlineExpandAllBtn"));
    btnExpandAll->setText(QStringLiteral("+"));
    btnExpandAll->setAutoRaise(true);
    btnExpandAll->setFixedSize(22, 24);
    btnExpandAll->setToolTip(tr("Expand All"));
    barParts.rowLayout->addWidget(btnExpandAll);

    auto* btnCollapseAll = new QToolButton(barParts.rowWidget);
    btnCollapseAll->setObjectName(QStringLiteral("OutlineCollapseAllBtn"));
    btnCollapseAll->setText(QStringLiteral("-"));
    btnCollapseAll->setAutoRaise(true);
    btnCollapseAll->setFixedSize(22, 24);
    btnCollapseAll->setToolTip(tr("Collapse All"));
    barParts.rowLayout->addWidget(btnCollapseAll);

    finalizeModuleCommandBar(barParts);
    lay->addWidget(barParts.container);

    auto* tree = new ConnectedTreeWidget(container);
    m_tree = tree;
    m_tree->setObjectName(QStringLiteral("OutlineTree"));
    m_tree->setHeaderLabels({tr("Outline")});
    m_tree->setHeaderHidden(true);
    m_tree->setIndentation(16);
    m_tree->setIconSize(QSize(16, 16));
    m_tree->setUniformRowHeights(true);
    m_tree->setTextElideMode(Qt::ElideRight);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->header()->setStretchLastSection(true);
    lay->addWidget(m_tree, 1);
    setWidget(container);

    connect(m_filterEdit, &QLineEdit::textChanged, this, [this]() {
        applyFilter();
    });
    connect(btnExpandAll, &QToolButton::clicked, this, [this]() {
        if (m_module == ModuleKind::Requirements) {
            m_collapsedSpecIds.clear();
        }
        if (m_tree) m_tree->expandAll();
    });
    connect(btnCollapseAll, &QToolButton::clicked, this, [this]() {
        if (m_tree) m_tree->collapseAll();
    });

    connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
        if (!item) return;
        if (item->data(0, kRoleKind).toString() == QLatin1String("spec")) {
            m_collapsedSpecIds.remove(item->data(0, kRoleId).toString());
        }
    });
    connect(m_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) {
        if (!item) return;
        if (item->data(0, kRoleKind).toString() == QLatin1String("spec")) {
            m_collapsedSpecIds.insert(item->data(0, kRoleId).toString());
        }
    });

    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString kind = item->data(0, kRoleKind).toString();
        const QString id = item->data(0, kRoleId).toString();
        const QString specId = item->data(0, kRoleSpecId).toString();
        const int lineNo = item->data(0, kRoleLineNumber).toInt();

        if (kind == QLatin1String("all_specs")) {
            m_selectedSpecId.clear();
            m_selectedHeadingId.clear();
            m_selectedKind = kind;
            m_selectedId.clear();
            highlightSelection();
            emit requirementSpecSelected(QString());
        } else if (kind == QLatin1String("spec")) {
            m_selectedSpecId = id;
            m_selectedHeadingId.clear();
            m_selectedKind = kind;
            m_selectedId = id;
            item->setExpanded(true);
            highlightSelection();
            emit requirementSpecSelected(id);
        } else if (kind == QLatin1String("heading")) {
            m_selectedSpecId = specId;
            m_selectedHeadingId = id;
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit requirementHeadingSelected(specId, id);
        } else if (kind == QLatin1String("wiki_heading")) {
            m_selectedKind = kind;
            m_selectedId = id;
            emit wikiHeadingSelected(lineNo, id);
        } else if (kind == QLatin1String("wiki_page") && !id.isEmpty()) {
            m_selectedKind = kind;
            m_selectedId = id;
            emit wikiPageSelected(id);
        } else if (kind == QLatin1String("test_all")) {
            m_selectedTestPlanId.clear();
            m_selectedTestSuiteId.clear();
            m_selectedKind = kind;
            m_selectedId.clear();
            highlightSelection();
            emit testAllSelected();
        } else if (kind == QLatin1String("test_plan") && !id.isEmpty()) {
            m_selectedTestPlanId = id;
            m_selectedTestSuiteId.clear();
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit testPlanSelected(id);
        } else if (kind == QLatin1String("test_suite") && !id.isEmpty()) {
            m_selectedTestSuiteId = id;
            m_selectedTestPlanId.clear();
            m_selectedKind = kind;
            m_selectedId = id;
            item->setExpanded(true);
            highlightSelection();
            emit testSuiteSelected(id);
        } else if (kind == QLatin1String("tasks_all")) {
            m_selectedKind = kind;
            m_selectedId.clear();
            highlightSelection();
            emit tasksClearFilterRequested();
        } else if (kind == QLatin1String("tasks_sprint") && !id.isEmpty()) {
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit tasksSprintFilterRequested(id);
        } else if (kind == QLatin1String("tasks_epic") && !id.isEmpty()) {
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit tasksEpicFilterRequested(id);
        } else if (kind == QLatin1String("gantt_today")) {
            m_selectedKind = kind;
            m_selectedId.clear();
            emit ganttTodayRequested();
        } else if (kind == QLatin1String("gantt_item") && !id.isEmpty()) {
            m_selectedKind = kind;
            m_selectedId = id;
            emit ganttItemSelected(id);
        } else if (kind == QLatin1String("cal_today")) {
            m_selectedKind = kind;
            m_selectedId.clear();
            emit calendarTodayRequested();
        } else if (kind == QLatin1String("cal_date") && !id.isEmpty()) {
            const QDate date = QDate::fromString(id, Qt::ISODate);
            if (date.isValid()) {
                m_selectedKind = kind;
                m_selectedId = id;
                emit calendarDateSelected(date);
            }
        } else if (kind == QLatin1String("milestone") && !id.isEmpty()) {
            m_selectedMilestoneId = id;
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit milestoneSelected(id);
        } else if (kind == QLatin1String("sprint") && !id.isEmpty()) {
            m_selectedSprintId = id;
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit sprintSelected(id);
        } else if (kind == QLatin1String("phase") && !id.isEmpty()) {
            m_selectedPhaseId = id;
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit phaseActivated(id);
        } else if (kind == QLatin1String("baseline") && !id.isEmpty()) {
            m_selectedBaselineId = id;
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit baselineSelected(id);
        } else if (kind == QLatin1String("fmea_all")) {
            m_selectedFmeaAnalysisId.clear();
            m_selectedFmeaComponent.clear();
            m_selectedKind = kind;
            m_selectedId.clear();
            highlightSelection();
            emit fmeaAllSelected();
        } else if (kind == QLatin1String("fmea_analysis") && !id.isEmpty()) {
            m_selectedFmeaAnalysisId = id;
            m_selectedFmeaComponent.clear();
            m_selectedKind = kind;
            m_selectedId = id;
            item->setExpanded(true);
            highlightSelection();
            emit fmeaAnalysisSelected(id);
        } else if (kind == QLatin1String("fmea_component") && !id.isEmpty()) {
            m_selectedFmeaAnalysisId = specId;
            m_selectedFmeaComponent = id;
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit fmeaComponentSelected(specId, id);
        } else if (kind == QLatin1String("fmea_item") && !id.isEmpty()) {
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit fmeaItemSelected(id);
        } else if (kind == QLatin1String("fmea_mitigations")) {
            m_selectedKind = kind;
            m_selectedId.clear();
            highlightSelection();
            emit fmeaMitigationsSelected();
        } else if (kind == QLatin1String("fmea_mitigation") && !id.isEmpty()) {
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit fmeaItemSelected(id);
        } else if (kind == QLatin1String("trace_reset")) {
            m_selectedTraceFocusId.clear();
            m_selectedKind = kind;
            m_selectedId.clear();
            highlightSelection();
            emit traceabilityResetRequested();
        } else if (kind == QLatin1String("trace_node") && !id.isEmpty()) {
            m_selectedTraceFocusId = id;
            m_selectedKind = kind;
            m_selectedId = id;
            highlightSelection();
            emit traceabilityFocusRequested(id);
        } else if (kind == QLatin1String("home_tab") || kind == QLatin1String("home_widget")) {
            m_dashboardActiveTabIndex = lineNo;
            m_selectedKind = QStringLiteral("home_tab");
            m_selectedId = QString::number(lineNo);
            highlightSelection();
            emit dashboardTabSelected(lineNo);
        } else if (kind == QLatin1String("artifact") && !id.isEmpty()) {
            emit artifactActivated(id);
        }
    });

    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString kind = item->data(0, kRoleKind).toString();
        const QString id = item->data(0, kRoleId).toString();
        const QString specId = item->data(0, kRoleSpecId).toString();

        if (kind == QLatin1String("heading") && !id.isEmpty()) {
            emit requestOpenRequirementHeading(id);
        } else if (kind == QLatin1String("test_plan") && !id.isEmpty()) {
            emit requestEditTestPlan(id);
        } else if (kind == QLatin1String("tasks_epic") && !id.isEmpty()) {
            emit requestOpenArtifactEditor(id);
        } else if (kind == QLatin1String("gantt_item") && !id.isEmpty()) {
            if (specId == QLatin1String("work_item")) {
                emit requestOpenArtifactEditor(id);
            } else if (specId == QLatin1String("milestone")) {
                emit requestEditMilestone(id);
            } else if (specId == QLatin1String("sprint")) {
                emit requestEditSprint(id);
            }
        } else if (kind == QLatin1String("milestone") && !id.isEmpty()) {
            emit requestEditMilestone(id);
        } else if (kind == QLatin1String("sprint") && !id.isEmpty()) {
            emit requestEditSprint(id);
        } else if (kind == QLatin1String("baseline") && !id.isEmpty()) {
            emit requestCompareBaselineVsCurrent(id);
        } else if ((kind == QLatin1String("fmea_item") || kind == QLatin1String("fmea_mitigation")) && !id.isEmpty()) {
            emit requestOpenArtifactEditor(id);
        } else if (kind == QLatin1String("trace_node") && !id.isEmpty()) {
            emit requestOpenArtifactEditor(id);
        }
    });

    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &OutlineDock::showContextMenu);
}

void OutlineDock::setContext(const QString& projectPath, ModuleKind module, bool includeSubprojects) {
    const bool moduleChanged = (m_module != module);
    m_projectPath = projectPath;
    m_module = module;
    m_includeSubs = includeSubprojects;
    if (moduleChanged) {
        m_selectedKind.clear();
        m_selectedId.clear();
        if (m_filterEdit && !m_filterEdit->text().isEmpty()) {
            const QSignalBlocker blocker(m_filterEdit);
            m_filterEdit->clear();
        }
    }
    refresh();
}

void OutlineDock::setWikiPageOutline(const QString& pageTitle, const QString& markdown) {
    m_wikiPageTitle = pageTitle;
    m_wikiMarkdown = markdown;
    if (m_module == ModuleKind::Wiki) {
        refresh();
    }
}

void OutlineDock::selectRequirementSpec(const QString& specId) {
    m_selectedSpecId = specId;
    m_selectedHeadingId.clear();
    if (m_module == ModuleKind::Requirements) {
        m_selectedKind = specId.isEmpty() ? QStringLiteral("all_specs") : QStringLiteral("spec");
        m_selectedId = specId;
        highlightSelection();
    }
}

void OutlineDock::selectRequirementHeading(const QString& reqId) {
    m_selectedHeadingId = reqId;
    if (m_module == ModuleKind::Requirements) {
        if (!reqId.isEmpty()) {
            m_selectedKind = QStringLiteral("heading");
            m_selectedId = reqId;
        }
        highlightSelection();
    }
}

void OutlineDock::selectTestPlan(const QString& planId) {
    m_selectedTestPlanId = planId;
    m_selectedTestSuiteId.clear();
    if (m_module == ModuleKind::Tests) {
        m_selectedKind = planId.isEmpty() ? QStringLiteral("test_all") : QStringLiteral("test_plan");
        m_selectedId = planId;
        highlightSelection();
    }
}

void OutlineDock::selectTestSuite(const QString& suiteId) {
    m_selectedTestSuiteId = suiteId;
    m_selectedTestPlanId.clear();
    if (m_module == ModuleKind::Tests) {
        m_selectedKind = suiteId.isEmpty() ? QStringLiteral("test_all") : QStringLiteral("test_suite");
        m_selectedId = suiteId;
        highlightSelection();
    }
}

void OutlineDock::selectPhase(const QString& phaseId) {
    m_selectedPhaseId = phaseId;
    if (m_module == ModuleKind::Lifecycle || m_module == ModuleKind::Baselines) {
        m_selectedKind = QStringLiteral("phase");
        m_selectedId = phaseId;
        highlightSelection();
    }
}

void OutlineDock::selectBaseline(const QString& baselineId) {
    m_selectedBaselineId = baselineId;
    if (m_module == ModuleKind::Baselines || m_module == ModuleKind::Lifecycle) {
        m_selectedKind = QStringLiteral("baseline");
        m_selectedId = baselineId;
        highlightSelection();
    }
}

void OutlineDock::selectSprint(const QString& sprintId) {
    m_selectedSprintId = sprintId;
    if (m_module == ModuleKind::Sprints) {
        m_selectedKind = QStringLiteral("sprint");
        m_selectedId = sprintId;
        highlightSelection();
    }
}

void OutlineDock::selectMilestone(const QString& milestoneId) {
    m_selectedMilestoneId = milestoneId;
    if (m_module == ModuleKind::Milestones) {
        m_selectedKind = QStringLiteral("milestone");
        m_selectedId = milestoneId;
        highlightSelection();
    }
}

void OutlineDock::selectFmeaAnalysis(const QString& analysisId) {
    m_selectedFmeaAnalysisId = analysisId;
    m_selectedFmeaComponent.clear();
    if (m_module == ModuleKind::Fmea) {
        m_selectedKind = analysisId.isEmpty() ? QStringLiteral("fmea_all") : QStringLiteral("fmea_analysis");
        m_selectedId = analysisId;
        highlightSelection();
    }
}

void OutlineDock::selectTraceabilityFocus(const QString& artifactId) {
    m_selectedTraceFocusId = artifactId;
    if (m_module == ModuleKind::Traceability) {
        m_selectedKind = artifactId.isEmpty() ? QStringLiteral("trace_reset") : QStringLiteral("trace_node");
        m_selectedId = artifactId;
        highlightSelection();
    }
}

void OutlineDock::setDashboardOutline(const DashboardConfig& config, int activeTabIndex) {
    m_dashboardConfig = config;
    m_dashboardActiveTabIndex = activeTabIndex;
    if (m_module == ModuleKind::ProjectHome) {
        refresh();
    }
}

void OutlineDock::selectDashboardTab(int tabIndex) {
    m_dashboardActiveTabIndex = tabIndex;
    if (m_module == ModuleKind::ProjectHome) {
        m_selectedKind = QStringLiteral("home_tab");
        m_selectedId = QString::number(tabIndex);
        highlightSelection();
    }
}

void OutlineDock::refresh() {
    if (!m_tree) return;
    const QSignalBlocker blocker(m_tree);
    m_tree->clear();

    if (!m_ws || !m_ws->isOpen()) {
        m_tree->setHeaderLabels({tr("Outline")});
        populateHint(tr("Open a project to view its outline."));
        return;
    }

    switch (m_module) {
    case ModuleKind::ProjectHome:
        m_tree->setHeaderLabels({tr("Outline — Project Home")});
        populateProjectHomeOutline();
        break;
    case ModuleKind::Requirements:
        m_tree->setHeaderLabels({tr("Outline — Requirements")});
        populateRequirementsOutline();
        break;
    case ModuleKind::Wiki:
        m_tree->setHeaderLabels({m_wikiPageTitle.isEmpty()
            ? tr("Outline — Wiki")
            : tr("Outline — %1").arg(m_wikiPageTitle)});
        populateWikiOutline();
        break;
    case ModuleKind::Tests:
        m_tree->setHeaderLabels({tr("Outline — Tests")});
        populateTestsOutline();
        break;
    case ModuleKind::Tasks:
        m_tree->setHeaderLabels({tr("Outline — Tasks")});
        populateTasksOutline();
        break;
    case ModuleKind::Kanban:
        m_tree->setHeaderLabels({tr("Outline — Kanban")});
        populateKanbanOutline();
        break;
    case ModuleKind::Gantt:
        m_tree->setHeaderLabels({tr("Outline — Gantt")});
        populateGanttOutline();
        break;
    case ModuleKind::Calendar:
        m_tree->setHeaderLabels({tr("Outline — Calendar")});
        populateCalendarOutline();
        break;
    case ModuleKind::Milestones:
        m_tree->setHeaderLabels({tr("Outline — Milestones")});
        populateMilestonesOutline();
        break;
    case ModuleKind::Sprints:
        m_tree->setHeaderLabels({tr("Outline — Sprints")});
        populateSprintsOutline();
        break;
    case ModuleKind::Lifecycle:
        m_tree->setHeaderLabels({tr("Outline — Lifecycle & Gates")});
        populateLifecycleOutline();
        break;
    case ModuleKind::Baselines:
        m_tree->setHeaderLabels({tr("Outline — Baselines")});
        populateBaselinesOutline();
        break;
    case ModuleKind::Fmea:
        m_tree->setHeaderLabels({tr("Outline — FMEA")});
        populateFmeaOutline();
        break;
    case ModuleKind::Traceability:
        m_tree->setHeaderLabels({tr("Outline — Traceability")});
        populateTraceabilityOutline();
        break;
    }

    applyFilter();
}

void OutlineDock::applyFilter() {
    if (!m_tree) return;
    const QString query = m_filterEdit ? m_filterEdit->text().trimmed() : QString();

    auto setSubtreeVisible = [](const auto& self, QTreeWidgetItem* node, bool visible) -> void {
        if (!node) return;
        node->setHidden(!visible);
        for (int i = 0; i < node->childCount(); ++i) {
            self(self, node->child(i), visible);
        }
    };

    if (query.isEmpty()) {
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            setSubtreeVisible(setSubtreeVisible, m_tree->topLevelItem(i), true);
        }
        return;
    }

    auto matchesSelf = [&](QTreeWidgetItem* node) -> bool {
        if (!node) return false;
        if (node->text(0).contains(query, Qt::CaseInsensitive)) return true;
        const QString id = node->data(0, kRoleId).toString();
        return !id.isEmpty() && id.contains(query, Qt::CaseInsensitive);
    };

    auto filterNode = [&](const auto& self, QTreeWidgetItem* node) -> bool {
        if (!node) return false;
        if (matchesSelf(node)) {
            setSubtreeVisible(setSubtreeVisible, node, true);
            if (node->childCount() > 0) {
                node->setExpanded(true);
            }
            return true;
        }
        bool anyChildMatched = false;
        for (int i = 0; i < node->childCount(); ++i) {
            if (self(self, node->child(i))) {
                anyChildMatched = true;
            }
        }
        node->setHidden(!anyChildMatched);
        if (anyChildMatched) {
            node->setExpanded(true);
        }
        return anyChildMatched;
    };

    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        filterNode(filterNode, m_tree->topLevelItem(i));
    }
}

void OutlineDock::populateRequirementsOutline() {
    const auto specs = m_ws->collectRequirementSpecs(m_projectPath, m_includeSubs);
    const auto reqs = m_ws->collectRequirements(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());
    const QString numberingMode = AppSettings::reqNumberingMode();

    auto* allRoot = new QTreeWidgetItem(m_tree);
    allRoot->setText(0, tr("All Requirement Suites (%1)").arg(reqs.size()));
    allRoot->setIcon(0, IconProvider::artifactSuite());
    allRoot->setFont(0, boldFont);
    allRoot->setData(0, kRoleKind, QStringLiteral("all_specs"));
    allRoot->setData(0, kRoleId, QString());
    allRoot->setData(0, kRoleSpecId, QString());

    QMap<QString, Requirement> allReqMap;
    for (const auto& r : reqs) {
        allReqMap.insert(r.id, r);
    }

    auto populateHeadings = [&](QTreeWidgetItem* parentNode,
                                const QString& specId,
                                const QList<Requirement>& headingList) {
        QMap<QString, Requirement> headingMap;
        for (const auto& h : headingList) {
            headingMap.insert(h.id, h);
        }

        QMap<QString, QStringList> childrenOf;
        QStringList roots;
        for (const auto& h : headingList) {
            QString anc = h.parentReqId;
            QSet<QString> guard{h.id};
            QString parentHeadingId;
            while (!anc.isEmpty() && !guard.contains(anc)) {
                guard.insert(anc);
                if (headingMap.contains(anc)) {
                    parentHeadingId = anc;
                    break;
                }
                if (allReqMap.contains(anc)) {
                    anc = allReqMap.value(anc).parentReqId;
                } else {
                    break;
                }
            }
            if (!parentHeadingId.isEmpty()) {
                childrenOf[parentHeadingId].append(h.id);
            } else {
                roots.append(h.id);
            }
        }

        auto addRec = [&](const auto& self,
                          const QStringList& ids,
                          const QString& prefix,
                          QTreeWidgetItem* targetParent) -> void {
            int idx = 0;
            for (const QString& id : ids) {
                const Requirement& h = headingMap.value(id);
                ++idx;
                QString secNum;
                if (numberingMode != QLatin1String("none")) {
                    secNum = prefix.isEmpty()
                        ? QString::number(idx)
                        : QStringLiteral("%1.%2").arg(prefix).arg(idx);
                }
                const QString title = h.title.trimmed().isEmpty() ? h.id : h.title.trimmed();
                const QString label = secNum.isEmpty()
                    ? title
                    : QStringLiteral("%1  %2").arg(secNum, title);

                auto* node = new QTreeWidgetItem(targetParent);
                node->setText(0, label);
                node->setIcon(0, IconProvider::reqHeading());
                node->setData(0, kRoleKind, QStringLiteral("heading"));
                node->setData(0, kRoleId, h.id);
                node->setData(0, kRoleSpecId, specId);
                node->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, h.id));

                if (childrenOf.contains(h.id)) {
                    self(self, childrenOf.value(h.id), secNum, node);
                    node->setExpanded(true);
                }
            }
        };
        addRec(addRec, roots, QString(), parentNode);
    };

    QSet<QString> knownSpecIds;
    for (const auto& s : specs) {
        knownSpecIds.insert(s.id);
    }

    for (const auto& s : specs) {
        int reqCount = 0;
        QList<Requirement> specHeadings;
        for (const auto& r : reqs) {
            if (r.specId != s.id) continue;
            ++reqCount;
            if (r.itemKind == QLatin1String("Heading")) {
                specHeadings.append(r);
            }
        }

        const QString docType = s.docType.trimmed().isEmpty() ? QStringLiteral("Spec") : s.docType.trimmed();
        const QString title = s.title.trimmed().isEmpty() ? s.id : s.title.trimmed();
        auto* sNode = new QTreeWidgetItem(allRoot);
        sNode->setText(0, QStringLiteral("[%1] %2 (%3)").arg(docType, title).arg(reqCount));
        sNode->setIcon(0, IconProvider::reqModule());
        sNode->setFont(0, boldFont);
        sNode->setData(0, kRoleKind, QStringLiteral("spec"));
        sNode->setData(0, kRoleId, s.id);
        sNode->setData(0, kRoleSpecId, s.id);
        sNode->setToolTip(0, QStringLiteral("%1 — %2\n%3 (%4)")
            .arg(s.id, title, requirementSpecDocTypeDisplayName(s.docType), m_ws->projectDisplayLabel(s.projectPath)));

        populateHeadings(sNode, s.id, specHeadings);
        sNode->setExpanded(!m_collapsedSpecIds.contains(s.id));
    }

    QList<Requirement> unassignedHeadings;
    for (const auto& r : reqs) {
        if (r.itemKind == QLatin1String("Heading") && !knownSpecIds.contains(r.specId)) {
            unassignedHeadings.append(r);
        }
    }
    if (!unassignedHeadings.isEmpty()) {
        auto* uNode = new QTreeWidgetItem(allRoot);
        uNode->setText(0, tr("Unassigned Section Headings (%1)").arg(unassignedHeadings.size()));
        uNode->setIcon(0, IconProvider::reqModule());
        uNode->setFont(0, boldFont);
        uNode->setData(0, kRoleKind, QStringLiteral("all_specs"));
        uNode->setData(0, kRoleId, QString());
        uNode->setData(0, kRoleSpecId, QString());
        populateHeadings(uNode, QString(), unassignedHeadings);
        uNode->setExpanded(true);
    }

    allRoot->setExpanded(true);
    highlightSelection();
}

void OutlineDock::populateWikiOutline() {
    const auto headings = WikiService::extractHeadings(m_wikiMarkdown);
    auto pages = m_ws->repo().loadWikiPages(m_projectPath);
    std::sort(pages.begin(), pages.end(), [](const WikiPage& a, const WikiPage& b) {
        const bool aIdx = a.relativePath.compare(QLatin1String("index.md"), Qt::CaseInsensitive) == 0;
        const bool bIdx = b.relativePath.compare(QLatin1String("index.md"), Qt::CaseInsensitive) == 0;
        if (aIdx != bIdx) return aIdx;
        return a.relativePath.compare(b.relativePath, Qt::CaseInsensitive) < 0;
    });
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    // 1. Document Outline (N)
    auto* docRoot = new QTreeWidgetItem(m_tree);
    docRoot->setText(0, tr("Document Outline (%1)").arg(headings.size()));
    docRoot->setIcon(0, IconProvider::reqHeading());
    docRoot->setFont(0, boldFont);
    docRoot->setData(0, kRoleKind, QStringLiteral("group"));

    if (headings.isEmpty()) {
        auto* emptyIt = new QTreeWidgetItem(docRoot);
        emptyIt->setText(0, tr("No headings in current page"));
        emptyIt->setFlags(Qt::NoItemFlags);
        emptyIt->setData(0, kRoleKind, QStringLiteral("hint"));
    } else {
        struct StackEntry {
            int level = 1;
            QTreeWidgetItem* item = nullptr;
        };
        QList<StackEntry> stack;
        for (const auto& h : headings) {
            while (!stack.isEmpty() && stack.last().level >= h.level) {
                stack.removeLast();
            }
            auto* item = stack.isEmpty()
                ? new QTreeWidgetItem(docRoot)
                : new QTreeWidgetItem(stack.last().item);
            item->setText(0, h.title);
            item->setIcon(0, IconProvider::reqHeading());
            item->setData(0, kRoleKind, QStringLiteral("wiki_heading"));
            item->setData(0, kRoleId, h.anchor);
            item->setData(0, kRoleLineNumber, h.lineNumber);
            item->setToolTip(0, tr("H%1 — Line %2").arg(h.level).arg(h.lineNumber));
            if (h.level == 1) {
                item->setFont(0, boldFont);
            }
            stack.append({h.level, item});
        }
    }

    // 2. Project Pages (N)
    auto* pagesRoot = new QTreeWidgetItem(m_tree);
    pagesRoot->setText(0, tr("Project Pages (%1)").arg(pages.size()));
    pagesRoot->setIcon(0, IconProvider::wiki());
    pagesRoot->setFont(0, boldFont);
    pagesRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& pg : pages) {
        auto* it = new QTreeWidgetItem(pagesRoot);
        const QString title = pg.title.trimmed().isEmpty() ? pg.relativePath : pg.title.trimmed();
        it->setText(0, title);
        it->setIcon(0, IconProvider::wikiPage());
        it->setData(0, kRoleKind, QStringLiteral("wiki_page"));
        it->setData(0, kRoleId, pg.relativePath);
        it->setToolTip(0, QStringLiteral("%1\n%2").arg(title, pg.relativePath));
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateTestsOutline() {
    const auto cases = m_ws->collectTestCases(m_projectPath, m_includeSubs);
    const auto suites = m_ws->collectTestSuites(m_projectPath, m_includeSubs);
    const auto plans = m_ws->collectTestPlans(m_projectPath, m_includeSubs);
    const auto execs = m_ws->collectTestExecutions(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* allItem = new QTreeWidgetItem(m_tree);
    allItem->setText(0, tr("All Test Suites (%1)").arg(cases.size()));
    allItem->setIcon(0, IconProvider::artifactSuite());
    allItem->setFont(0, boldFont);
    allItem->setData(0, kRoleKind, QStringLiteral("test_all"));
    allItem->setData(0, kRoleId, QString());
    allItem->setToolTip(0, tr("Show all %1 test cases in current scope").arg(cases.size()));

    QMap<QString, QMap<QString, QPair<QString, QString>>> latestByPlanAndCase;
    for (const auto& ex : execs) {
        if (ex.testPlanId.isEmpty() || ex.testCaseId.isEmpty()) continue;
        auto& entry = latestByPlanAndCase[ex.testPlanId][ex.testCaseId];
        if (ex.executedAt >= entry.second) {
            entry.first = ex.overallStatus;
            entry.second = ex.executedAt;
        }
    }

    auto* plansRoot = new QTreeWidgetItem(m_tree);
    plansRoot->setText(0, tr("Test Plans (%1)").arg(plans.size()));
    plansRoot->setIcon(0, IconProvider::testPlan());
    plansRoot->setFont(0, boldFont);
    plansRoot->setData(0, kRoleKind, QStringLiteral("test_plans_group"));
    plansRoot->setData(0, kRoleId, QString());

    for (const auto& p : plans) {
        const QString title = p.title.trimmed().isEmpty() ? p.id : p.title.trimmed();
        const int total = p.testCaseIds.size();
        int passed = 0;
        const auto planLatest = latestByPlanAndCase.value(p.id);
        for (const QString& tcId : p.testCaseIds) {
            if (planLatest.value(tcId).first == QLatin1String("Pass")) {
                ++passed;
            }
        }
        const QString label = total > 0
            ? QStringLiteral("%1 (%2/%3)").arg(title).arg(passed).arg(total)
            : title;

        auto* it = new QTreeWidgetItem(plansRoot);
        it->setText(0, label);
        it->setIcon(0, IconProvider::testPlan());
        it->setData(0, kRoleKind, QStringLiteral("test_plan"));
        it->setData(0, kRoleId, p.id);

        const int passPct = total > 0 ? qRound(100.0 * passed / total) : 0;
        QStringList tipLines;
        tipLines << QStringLiteral("%1 — %2").arg(p.id, title);
        if (!p.milestoneId.trimmed().isEmpty()) {
            tipLines << tr("Milestone: %1").arg(p.milestoneId.trimmed());
        }
        tipLines << tr("Builds: %1  ·  Assigned Cases: %2").arg(p.buildIds.size()).arg(total);
        if (total > 0) {
            tipLines << tr("Pass Rate: %1% (%2/%3)").arg(passPct).arg(passed).arg(total);
        } else {
            tipLines << tr("Pass Rate: —");
        }
        if (!p.scope.trimmed().isEmpty()) {
            tipLines << tr("Scope: %1").arg(p.scope.trimmed());
        }
        tipLines << tr("Click to filter · Double-click to edit · Right-click for actions");
        it->setToolTip(0, tipLines.join(QLatin1Char('\n')));
    }

    auto* suitesRoot = new QTreeWidgetItem(m_tree);
    suitesRoot->setText(0, tr("Test Suites (%1)").arg(suites.size()));
    suitesRoot->setIcon(0, IconProvider::testSuite());
    suitesRoot->setFont(0, boldFont);
    suitesRoot->setData(0, kRoleKind, QStringLiteral("test_suites_group"));
    suitesRoot->setData(0, kRoleId, QString());

    QMap<QString, int> directCaseCount;
    for (const auto& tc : cases) {
        if (!tc.suiteId.isEmpty()) {
            directCaseCount[tc.suiteId] += 1;
        }
    }
    QMap<QString, QStringList> childSuites;
    QSet<QString> suiteIds;
    for (const auto& s : suites) suiteIds.insert(s.id);
    for (const auto& s : suites) {
        if (!s.parentSuiteId.isEmpty() && suiteIds.contains(s.parentSuiteId) && s.parentSuiteId != s.id) {
            childSuites[s.parentSuiteId].append(s.id);
        }
    }
    auto countSuiteCases = [&](const auto& self, const QString& sid, QSet<QString>& guard) -> int {
        if (guard.contains(sid)) return 0;
        guard.insert(sid);
        int total = directCaseCount.value(sid, 0);
        for (const QString& childId : childSuites.value(sid)) {
            total += self(self, childId, guard);
        }
        return total;
    };

    QMap<QString, QTreeWidgetItem*> suiteItems;
    for (const auto& s : suites) {
        const QString title = s.title.trimmed().isEmpty() ? s.id : s.title.trimmed();
        QSet<QString> guard;
        const int count = countSuiteCases(countSuiteCases, s.id, guard);
        auto* it = new QTreeWidgetItem();
        it->setText(0, QStringLiteral("%1 (%2)").arg(title).arg(count));
        it->setIcon(0, IconProvider::testSuite());
        it->setData(0, kRoleKind, QStringLiteral("test_suite"));
        it->setData(0, kRoleId, s.id);
        it->setToolTip(0, QStringLiteral("%1 — %2\n%3")
            .arg(s.id, title, tr("Test Cases: %1").arg(count)));
        suiteItems.insert(s.id, it);
    }
    for (const auto& s : suites) {
        auto* it = suiteItems.value(s.id);
        if (!s.parentSuiteId.isEmpty() && suiteItems.contains(s.parentSuiteId) && s.parentSuiteId != s.id) {
            suiteItems.value(s.parentSuiteId)->addChild(it);
        } else {
            suitesRoot->addChild(it);
        }
    }

    plansRoot->setExpanded(true);
    suitesRoot->setExpanded(true);
    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateTasksOutline() {
    const auto items = m_ws->collectWorkItems(m_projectPath, m_includeSubs);
    const auto sprints = m_ws->collectSprints(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* allRoot = new QTreeWidgetItem(m_tree);
    allRoot->setText(0, tr("All Work Items (%1)").arg(items.size()));
    allRoot->setIcon(0, IconProvider::tasks());
    allRoot->setFont(0, boldFont);
    allRoot->setData(0, kRoleKind, QStringLiteral("tasks_all"));
    allRoot->setData(0, kRoleId, QString());
    allRoot->setToolTip(0, tr("Show all %1 work items (clear outline filter)").arg(items.size()));

    QMap<QString, QStringList> childrenByParent;
    QList<WorkItem> epicsAndFeatures;
    for (const auto& w : items) {
        if (!w.parentId.isEmpty()) {
            childrenByParent[w.parentId].append(w.id);
        }
        if (isEpicOrFeatureType(w.workItemType)) {
            epicsAndFeatures.append(w);
        }
    }
    auto countDescendants = [&](const auto& self, const QString& id, QSet<QString>& guard) -> int {
        if (guard.contains(id)) return 0;
        guard.insert(id);
        int total = 0;
        for (const QString& ch : childrenByParent.value(id)) {
            if (!guard.contains(ch)) {
                total += 1 + self(self, ch, guard);
            }
        }
        return total;
    };

    auto* epicsRoot = new QTreeWidgetItem(m_tree);
    epicsRoot->setText(0, tr("Epics & Features (%1)").arg(epicsAndFeatures.size()));
    epicsRoot->setIcon(0, IconProvider::workItemType(QStringLiteral("Epic")));
    epicsRoot->setFont(0, boldFont);
    epicsRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& e : epicsAndFeatures) {
        QSet<QString> guard;
        const int childCount = countDescendants(countDescendants, e.id, guard);
        const QString title = e.summary.trimmed().isEmpty() ? e.id : e.summary.trimmed();
        auto* it = new QTreeWidgetItem(epicsRoot);
        it->setText(0, QStringLiteral("%1 (%2)").arg(title).arg(childCount));
        it->setIcon(0, IconProvider::workItemType(e.workItemType));
        it->setData(0, kRoleKind, QStringLiteral("tasks_epic"));
        it->setData(0, kRoleId, e.id);
        it->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, e.id));
    }

    auto* sprintsRoot = new QTreeWidgetItem(m_tree);
    sprintsRoot->setText(0, tr("Sprints (%1)").arg(sprints.size()));
    sprintsRoot->setIcon(0, IconProvider::sprint());
    sprintsRoot->setFont(0, boldFont);
    sprintsRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& sp : sprints) {
        int count = 0;
        const QString spNameLow = sp.name.trimmed().toLower();
        const QString spIdLow = sp.id.trimmed().toLower();
        for (const auto& w : items) {
            const QString wsLow = w.sprint.trimmed().toLower();
            if (!wsLow.isEmpty() && (wsLow == spNameLow || wsLow == spIdLow)) {
                ++count;
            }
        }
        const QString filterKey = sp.name.trimmed().isEmpty() ? sp.id : sp.name.trimmed();
        auto* it = new QTreeWidgetItem(sprintsRoot);
        it->setText(0, QStringLiteral("%1 [%2] (%3)").arg(filterKey, sp.status).arg(count));
        it->setIcon(0, IconProvider::sprint());
        it->setData(0, kRoleKind, QStringLiteral("tasks_sprint"));
        it->setData(0, kRoleId, filterKey);
        it->setData(0, kRoleSpecId, sp.id);
        it->setToolTip(0, tr("%1 (%2 → %3)\nItems: %4\nClick to filter in-place")
            .arg(filterKey, sp.startDate, sp.endDate).arg(count));
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateKanbanOutline() {
    const auto items = m_ws->collectWorkItems(m_projectPath, m_includeSubs);
    const auto sprints = m_ws->collectSprints(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* allRoot = new QTreeWidgetItem(m_tree);
    allRoot->setText(0, tr("All Board Items (%1)").arg(items.size()));
    allRoot->setIcon(0, IconProvider::kanban());
    allRoot->setFont(0, boldFont);
    allRoot->setData(0, kRoleKind, QStringLiteral("tasks_all"));
    allRoot->setData(0, kRoleId, QString());
    allRoot->setToolTip(0, tr("Show all %1 board items (clear outline filter)").arg(items.size()));

    // Columns (N) with live card counts
    QStringList cols{
        QStringLiteral("New"),
        QStringLiteral("Ready"),
        QStringLiteral("InProgress"),
        QStringLiteral("InReview"),
        QStringLiteral("Blocked"),
        QStringLiteral("Closed")
    };
    QMap<QString, int> statusCounts;
    QMap<QString, QStringList> childrenByParent;
    QList<WorkItem> epicsAndFeatures;
    for (const auto& w : items) {
        const QString st = w.status.trimmed().isEmpty() ? QStringLiteral("New") : w.status.trimmed();
        statusCounts[st] += 1;
        if (!cols.contains(st)) {
            cols.append(st);
        }
        if (!w.parentId.isEmpty()) {
            childrenByParent[w.parentId].append(w.id);
        }
        if (isEpicOrFeatureType(w.workItemType)) {
            epicsAndFeatures.append(w);
        }
    }

    auto* colsRoot = new QTreeWidgetItem(m_tree);
    colsRoot->setText(0, tr("Columns (%1)").arg(cols.size()));
    colsRoot->setIcon(0, IconProvider::columns());
    colsRoot->setFont(0, boldFont);
    colsRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const QString& col : cols) {
        const int count = statusCounts.value(col, 0);
        auto* it = new QTreeWidgetItem(colsRoot);
        it->setText(0, QStringLiteral("%1 (%2)").arg(col).arg(count));
        it->setIcon(0, IconProvider::kanban());
        it->setData(0, kRoleKind, QStringLiteral("kanban_column"));
        it->setData(0, kRoleId, col);
        it->setToolTip(0, tr("Column %1: %2 item(s)").arg(col).arg(count));
    }

    auto* sprintsRoot = new QTreeWidgetItem(m_tree);
    sprintsRoot->setText(0, tr("Sprints (%1)").arg(sprints.size()));
    sprintsRoot->setIcon(0, IconProvider::sprint());
    sprintsRoot->setFont(0, boldFont);
    sprintsRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const auto& sp : sprints) {
        int count = 0;
        const QString spNameLow = sp.name.trimmed().toLower();
        const QString spIdLow = sp.id.trimmed().toLower();
        for (const auto& w : items) {
            const QString wsLow = w.sprint.trimmed().toLower();
            if (!wsLow.isEmpty() && (wsLow == spNameLow || wsLow == spIdLow)) {
                ++count;
            }
        }
        const QString filterKey = sp.name.trimmed().isEmpty() ? sp.id : sp.name.trimmed();
        auto* it = new QTreeWidgetItem(sprintsRoot);
        it->setText(0, QStringLiteral("%1 [%2] (%3)").arg(filterKey, sp.status).arg(count));
        it->setIcon(0, IconProvider::sprint());
        it->setData(0, kRoleKind, QStringLiteral("tasks_sprint"));
        it->setData(0, kRoleId, filterKey);
        it->setData(0, kRoleSpecId, sp.id);
        it->setToolTip(0, tr("%1 (%2 → %3)\nItems: %4\nClick to filter Kanban in-place")
            .arg(filterKey, sp.startDate, sp.endDate).arg(count));
    }

    auto countDescendants = [&](const auto& self, const QString& id, QSet<QString>& guard) -> int {
        if (guard.contains(id)) return 0;
        guard.insert(id);
        int total = 0;
        for (const QString& ch : childrenByParent.value(id)) {
            if (!guard.contains(ch)) {
                total += 1 + self(self, ch, guard);
            }
        }
        return total;
    };

    auto* epicsRoot = new QTreeWidgetItem(m_tree);
    epicsRoot->setText(0, tr("Epics & Features (%1)").arg(epicsAndFeatures.size()));
    epicsRoot->setIcon(0, IconProvider::workItemType(QStringLiteral("Epic")));
    epicsRoot->setFont(0, boldFont);
    epicsRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const auto& e : epicsAndFeatures) {
        QSet<QString> guard;
        const int childCount = countDescendants(countDescendants, e.id, guard);
        const QString title = e.summary.trimmed().isEmpty() ? e.id : e.summary.trimmed();
        auto* it = new QTreeWidgetItem(epicsRoot);
        it->setText(0, QStringLiteral("%1 (%2)").arg(title).arg(childCount));
        it->setIcon(0, IconProvider::workItemType(e.workItemType));
        it->setData(0, kRoleKind, QStringLiteral("tasks_epic"));
        it->setData(0, kRoleId, e.id);
        it->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, e.id));
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateGanttOutline() {
    const auto milestones = m_ws->collectMilestones(m_projectPath, m_includeSubs);
    const auto sprints = m_ws->collectSprints(m_projectPath, m_includeSubs);
    const auto items = m_ws->collectWorkItems(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());
    const bool highlightAutoTags = AppSettings::highlightAutoTagText();
    const QPalette treePal = m_tree->palette();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    auto* todayItem = new QTreeWidgetItem(m_tree);
    todayItem->setText(0, tr("Jump to Today"));
    todayItem->setIcon(0, IconProvider::calendar());
    todayItem->setFont(0, boldFont);
    todayItem->setData(0, kRoleKind, QStringLiteral("gantt_today"));
    todayItem->setData(0, kRoleId, QString());
    todayItem->setToolTip(0, tr("Scroll Gantt timeline to today (%1)").arg(QDate::currentDate().toString(Qt::ISODate)));

    auto* msRoot = new QTreeWidgetItem(m_tree);
    msRoot->setText(0, tr("Milestones (%1)").arg(milestones.size()));
    msRoot->setIcon(0, IconProvider::milestones());
    msRoot->setFont(0, boldFont);
    msRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const auto& m : milestones) {
        const QString suffix = !m.targetDate.isEmpty() ? m.targetDate : m.gateCode;
        const QString label = suffix.isEmpty()
            ? m.title
            : QStringLiteral("%1 (%2)").arg(m.title, suffix);
        auto* it = new QTreeWidgetItem(msRoot);
        it->setText(0, label);
        it->setIcon(0, IconProvider::milestones());
        it->setData(0, kRoleKind, QStringLiteral("gantt_item"));
        it->setData(0, kRoleId, m.id);
        it->setData(0, kRoleSpecId, QStringLiteral("milestone"));
        it->setToolTip(0, QStringLiteral("%1 — %2 [%3]").arg(m.id, m.title, m.status));
        if (highlightAutoTags) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(
                    AutoTagEngine::evaluateMilestone(m, tagCfg), treePal)) {
                it->setForeground(0, QBrush(*tagColor));
            }
        }
    }

    auto* spRoot = new QTreeWidgetItem(m_tree);
    spRoot->setText(0, tr("Sprints (%1)").arg(sprints.size()));
    spRoot->setIcon(0, IconProvider::sprint());
    spRoot->setFont(0, boldFont);
    spRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const auto& sp : sprints) {
        const QString dates = (!sp.startDate.isEmpty() && !sp.endDate.isEmpty())
            ? QStringLiteral("%1 → %2").arg(sp.startDate, sp.endDate)
            : (!sp.startDate.isEmpty() ? sp.startDate : sp.endDate);
        const QString label = dates.isEmpty()
            ? sp.name
            : QStringLiteral("%1 (%2)").arg(sp.name, dates);
        auto* it = new QTreeWidgetItem(spRoot);
        it->setText(0, label);
        it->setIcon(0, IconProvider::sprint());
        it->setData(0, kRoleKind, QStringLiteral("gantt_item"));
        it->setData(0, kRoleId, sp.id);
        it->setData(0, kRoleSpecId, QStringLiteral("sprint"));
        it->setToolTip(0, tr("%1 [%2]\n%3").arg(sp.name, sp.status, dates));
    }

    QList<WorkItem> scheduled;
    for (const auto& w : items) {
        if (w.parentId.isEmpty() || isEpicOrFeatureType(w.workItemType) ||
            !w.startDate.isEmpty() || !w.dueDate.isEmpty()) {
            scheduled.append(w);
        }
    }
    const int totalScheduled = scheduled.size();
    const int shownCount = std::min(totalScheduled, kGanttWorkItemCap);

    auto* workRoot = new QTreeWidgetItem(m_tree);
    workRoot->setText(0, tr("Scheduled Epics & Tasks (%1)").arg(totalScheduled));
    workRoot->setIcon(0, IconProvider::gantt());
    workRoot->setFont(0, boldFont);
    workRoot->setData(0, kRoleKind, QStringLiteral("group"));
    if (totalScheduled > kGanttWorkItemCap) {
        workRoot->setToolTip(0, tr("Showing first %1 of %2 scheduled items. Use the outline filter to narrow down.")
            .arg(kGanttWorkItemCap).arg(totalScheduled));
    }
    for (int i = 0; i < shownCount; ++i) {
        const WorkItem& w = scheduled[i];
        const QString title = w.summary.trimmed().isEmpty() ? w.id : w.summary.trimmed();
        auto* it = new QTreeWidgetItem(workRoot);
        it->setText(0, QStringLiteral("%1 — %2").arg(w.id, title));
        it->setIcon(0, IconProvider::workItemType(w.workItemType));
        it->setData(0, kRoleKind, QStringLiteral("gantt_item"));
        it->setData(0, kRoleId, w.id);
        it->setData(0, kRoleSpecId, QStringLiteral("work_item"));
        it->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id));
        if (highlightAutoTags) {
            const auto wiAutoTags = AutoTagEngine::evaluateWorkItem(
                w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id));
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(wiAutoTags, treePal)) {
                it->setForeground(0, QBrush(*tagColor));
            }
        }
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateCalendarOutline() {
    const auto milestones = m_ws->collectMilestones(m_projectPath, m_includeSubs);
    const auto sprints = m_ws->collectSprints(m_projectPath, m_includeSubs);
    const auto items = m_ws->collectWorkItems(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* todayItem = new QTreeWidgetItem(m_tree);
    todayItem->setText(0, tr("Go to Today"));
    todayItem->setIcon(0, IconProvider::calendar());
    todayItem->setFont(0, boldFont);
    todayItem->setData(0, kRoleKind, QStringLiteral("cal_today"));
    todayItem->setData(0, kRoleId, QDate::currentDate().toString(Qt::ISODate));
    todayItem->setToolTip(0, tr("Navigate calendar to today (%1)").arg(QDate::currentDate().toString(Qt::ISODate)));

    QMap<QString, int> monthCounts;
    auto recordDate = [&](const QString& iso) {
        const QDate d = QDate::fromString(iso.left(10), Qt::ISODate);
        if (d.isValid()) {
            monthCounts[d.toString(QStringLiteral("yyyy-MM"))] += 1;
        }
    };

    auto* msRoot = new QTreeWidgetItem(m_tree);
    msRoot->setText(0, tr("Milestones (%1)").arg(milestones.size()));
    msRoot->setIcon(0, IconProvider::milestones());
    msRoot->setFont(0, boldFont);
    msRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const auto& m : milestones) {
        const QString iso = m.targetDate.left(10);
        recordDate(iso);
        auto* it = new QTreeWidgetItem(msRoot);
        it->setText(0, iso.isEmpty() ? m.title : QStringLiteral("%1 (%2)").arg(m.title, iso));
        it->setIcon(0, IconProvider::milestones());
        it->setData(0, kRoleKind, QStringLiteral("cal_date"));
        it->setData(0, kRoleId, iso);
        it->setToolTip(0, QStringLiteral("%1 — %2 [%3]").arg(m.id, m.title, m.status));
    }

    auto* spRoot = new QTreeWidgetItem(m_tree);
    spRoot->setText(0, tr("Sprints (%1)").arg(sprints.size()));
    spRoot->setIcon(0, IconProvider::sprint());
    spRoot->setFont(0, boldFont);
    spRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const auto& sp : sprints) {
        recordDate(sp.startDate);
        recordDate(sp.endDate);
        const QString navDate = !sp.startDate.isEmpty() ? sp.startDate.left(10) : sp.endDate.left(10);
        auto* it = new QTreeWidgetItem(spRoot);
        it->setText(0, navDate.isEmpty()
            ? QStringLiteral("%1 [%2]").arg(sp.name, sp.status)
            : QStringLiteral("%1 (%2)").arg(sp.name, navDate));
        it->setIcon(0, IconProvider::sprint());
        it->setData(0, kRoleKind, QStringLiteral("cal_date"));
        it->setData(0, kRoleId, navDate);
        it->setToolTip(0, tr("%1 (%2 → %3)").arg(sp.name, sp.startDate, sp.endDate));
    }

    for (const auto& w : items) {
        recordDate(w.dueDate);
        if (!w.startDate.isEmpty() && w.startDate != w.dueDate) {
            recordDate(w.startDate);
        }
    }

    auto* monthsRoot = new QTreeWidgetItem(m_tree);
    monthsRoot->setText(0, tr("Months with Events (%1)").arg(monthCounts.size()));
    monthsRoot->setIcon(0, IconProvider::calendar());
    monthsRoot->setFont(0, boldFont);
    monthsRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (auto it = monthCounts.cbegin(); it != monthCounts.cend(); ++it) {
        auto* mNode = new QTreeWidgetItem(monthsRoot);
        mNode->setText(0, QStringLiteral("%1 (%2)").arg(it.key()).arg(it.value()));
        mNode->setIcon(0, IconProvider::calendar());
        mNode->setData(0, kRoleKind, QStringLiteral("cal_date"));
        mNode->setData(0, kRoleId, it.key() + QStringLiteral("-01"));
        mNode->setToolTip(0, tr("Jump to %1 (%2 scheduled events)").arg(it.key()).arg(it.value()));
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateMilestonesOutline() {
    auto milestones = m_ws->collectMilestones(m_projectPath, m_includeSubs);
    std::sort(milestones.begin(), milestones.end(), [](const Milestone& a, const Milestone& b) {
        if (a.targetDate.isEmpty() != b.targetDate.isEmpty()) {
            return !a.targetDate.isEmpty();
        }
        if (a.targetDate != b.targetDate) {
            return a.targetDate < b.targetDate;
        }
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());
    const bool highlightAutoTags = AppSettings::highlightAutoTagText();
    const QPalette treePal = m_tree->palette();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();

    auto* msRoot = new QTreeWidgetItem(m_tree);
    msRoot->setText(0, tr("Milestones (%1)").arg(milestones.size()));
    msRoot->setIcon(0, IconProvider::milestones());
    msRoot->setFont(0, boldFont);
    msRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& m : milestones) {
        const auto prog = m_ws->index().milestoneProgress(m.id);
        const int pct = prog.percent();
        QStringList meta;
        if (!m.targetDate.isEmpty()) meta << m.targetDate;
        if (!m.status.isEmpty()) meta << m.status;
        meta << QStringLiteral("%1%").arg(pct);

        auto* it = new QTreeWidgetItem(msRoot);
        it->setText(0, QStringLiteral("%1 (%2)").arg(m.title, meta.join(QStringLiteral(" · "))));
        it->setIcon(0, IconProvider::milestones());
        it->setData(0, kRoleKind, QStringLiteral("milestone"));
        it->setData(0, kRoleId, m.id);
        it->setToolTip(0, tr("%1 — %2\nTarget: %3  ·  Status: %4\nProgress: %5% (%6/%7)")
            .arg(m.id, m.title, m.targetDate.isEmpty() ? QStringLiteral("—") : m.targetDate,
                 m.status)
            .arg(pct).arg(prog.completedItems).arg(prog.totalItems));
        if (highlightAutoTags) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(
                    AutoTagEngine::evaluateMilestone(m, tagCfg), treePal)) {
                it->setForeground(0, QBrush(*tagColor));
            }
        }
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateSprintsOutline() {
    const auto sprints = m_ws->collectSprints(m_projectPath, m_includeSubs);
    const auto items = m_ws->collectWorkItems(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* spRoot = new QTreeWidgetItem(m_tree);
    spRoot->setText(0, tr("Sprints (%1)").arg(sprints.size()));
    spRoot->setIcon(0, IconProvider::sprint());
    spRoot->setFont(0, boldFont);
    spRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& sp : sprints) {
        int total = 0;
        int done = 0;
        const QString spNameLow = sp.name.trimmed().toLower();
        const QString spIdLow = sp.id.trimmed().toLower();
        for (const auto& w : items) {
            const QString wsLow = w.sprint.trimmed().toLower();
            if (!wsLow.isEmpty() && (wsLow == spNameLow || wsLow == spIdLow)) {
                ++total;
                if (isClosedWorkItemStatus(w.status)) {
                    ++done;
                }
            }
        }
        const QString dates = (!sp.startDate.isEmpty() && !sp.endDate.isEmpty())
            ? QStringLiteral("%1 → %2").arg(sp.startDate, sp.endDate)
            : (!sp.startDate.isEmpty() ? sp.startDate : sp.endDate);
        const QString label = dates.isEmpty()
            ? QStringLiteral("%1 [%2] · %3/%4").arg(sp.name, sp.status).arg(done).arg(total)
            : QStringLiteral("%1 [%2] · %3 · %4/%5").arg(sp.name, sp.status, dates).arg(done).arg(total);

        auto* it = new QTreeWidgetItem(spRoot);
        it->setText(0, label);
        it->setIcon(0, IconProvider::sprint());
        it->setData(0, kRoleKind, QStringLiteral("sprint"));
        it->setData(0, kRoleId, sp.id);
        it->setToolTip(0, tr("%1 — %2 [%3]\nDates: %4\nCompleted: %5/%6\nClick to select · Double-click to edit")
            .arg(sp.id, sp.name, sp.status, dates.isEmpty() ? QStringLiteral("—") : dates)
            .arg(done).arg(total));
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateLifecycleOutline() {
    auto phases = m_ws->repo().loadLifecyclePhases(m_projectPath);
    std::sort(phases.begin(), phases.end(), [](const LifecyclePhase& a, const LifecyclePhase& b) {
        return a.order < b.order;
    });
    const auto lcCfg = m_ws->repo().loadLifecycleConfig(m_projectPath);
    const QString activePhaseId = lcCfg ? lcCfg->currentPhaseId : QString();
    const auto baselines = collectScopedBaselines(m_ws, m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* phasesRoot = new QTreeWidgetItem(m_tree);
    phasesRoot->setText(0, tr("Lifecycle Phases (%1)").arg(phases.size()));
    phasesRoot->setIcon(0, IconProvider::lifecycle());
    phasesRoot->setFont(0, boldFont);
    phasesRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& p : phases) {
        const auto readiness = LifecycleService::evaluateReadiness(p, m_ws->index(), m_projectPath);
        int metCount = 0;
        for (const auto& r : readiness) {
            if (r.met) ++metCount;
        }
        const QString baseLabel = p.code.isEmpty()
            ? p.name
            : QStringLiteral("%1 · %2").arg(p.code, p.name);
        const QString gatePart = p.gateReview.gateCode.isEmpty()
            ? QString()
            : QStringLiteral(" (%1)").arg(p.gateReview.gateCode);
        const QString activeStar = (!activePhaseId.isEmpty() && p.id == activePhaseId)
            ? QStringLiteral(" ★")
            : QString();
        const QString readyPart = readiness.isEmpty()
            ? QString()
            : QStringLiteral(" [%1/%2]").arg(metCount).arg(readiness.size());

        auto* it = new QTreeWidgetItem(phasesRoot);
        it->setText(0, baseLabel + gatePart + activeStar + readyPart);
        it->setIcon(0, IconProvider::lifecycle());
        it->setData(0, kRoleKind, QStringLiteral("phase"));
        it->setData(0, kRoleId, p.id);
        it->setToolTip(0, tr("%1%2\nGate: %3 (%4)\nReadiness: %5/%6")
            .arg(baseLabel, activeStar,
                 p.gateReview.gateCode.isEmpty() ? QStringLiteral("—") : p.gateReview.gateCode,
                 p.gateReview.status)
            .arg(metCount).arg(readiness.size()));
    }

    auto* blRoot = new QTreeWidgetItem(m_tree);
    blRoot->setText(0, tr("Baselines (%1)").arg(baselines.size()));
    blRoot->setIcon(0, IconProvider::baselines());
    blRoot->setFont(0, boldFont);
    blRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& bl : baselines) {
        const QString title = bl.name.trimmed().isEmpty() ? bl.id : bl.name.trimmed();
        const QString dateStr = bl.createdAt.left(10);
        const QString label = dateStr.isEmpty()
            ? QStringLiteral("%1 (%2)").arg(title).arg(bl.entries.size())
            : QStringLiteral("%1 (%2 · %3)").arg(title).arg(bl.entries.size()).arg(dateStr);
        auto* it = new QTreeWidgetItem(blRoot);
        it->setText(0, label);
        it->setIcon(0, IconProvider::baselines());
        it->setData(0, kRoleKind, QStringLiteral("baseline"));
        it->setData(0, kRoleId, bl.id);
        it->setToolTip(0, tr("%1 — %2\nArtifacts: %3  ·  Created: %4")
            .arg(bl.id, title).arg(bl.entries.size()).arg(bl.createdAt));
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateBaselinesOutline() {
    const auto baselines = collectScopedBaselines(m_ws, m_projectPath, m_includeSubs);
    auto phases = m_ws->repo().loadLifecyclePhases(m_projectPath);
    std::sort(phases.begin(), phases.end(), [](const LifecyclePhase& a, const LifecyclePhase& b) {
        return a.order < b.order;
    });
    const auto lcCfg = m_ws->repo().loadLifecycleConfig(m_projectPath);
    const QString activePhaseId = lcCfg ? lcCfg->currentPhaseId : QString();
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* blRoot = new QTreeWidgetItem(m_tree);
    blRoot->setText(0, tr("Baselines (%1)").arg(baselines.size()));
    blRoot->setIcon(0, IconProvider::baselines());
    blRoot->setFont(0, boldFont);
    blRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& bl : baselines) {
        const QString title = bl.name.trimmed().isEmpty() ? bl.id : bl.name.trimmed();
        const QString dateStr = bl.createdAt.left(10);
        const QString label = dateStr.isEmpty()
            ? QStringLiteral("%1 (%2)").arg(title).arg(bl.entries.size())
            : QStringLiteral("%1 (%2 · %3)").arg(title).arg(bl.entries.size()).arg(dateStr);
        auto* it = new QTreeWidgetItem(blRoot);
        it->setText(0, label);
        it->setIcon(0, IconProvider::baselines());
        it->setData(0, kRoleKind, QStringLiteral("baseline"));
        it->setData(0, kRoleId, bl.id);
        it->setToolTip(0, tr("%1 — %2\nArtifacts: %3  ·  Created: %4\nClick to inspect · Double-click to compare vs current live")
            .arg(bl.id, title).arg(bl.entries.size()).arg(bl.createdAt));
    }

    auto* phasesRoot = new QTreeWidgetItem(m_tree);
    phasesRoot->setText(0, tr("Lifecycle Phases (%1)").arg(phases.size()));
    phasesRoot->setIcon(0, IconProvider::lifecycle());
    phasesRoot->setFont(0, boldFont);
    phasesRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& p : phases) {
        const QString baseLabel = p.code.isEmpty()
            ? p.name
            : QStringLiteral("%1 · %2").arg(p.code, p.name);
        const QString gatePart = p.gateReview.gateCode.isEmpty()
            ? QString()
            : QStringLiteral(" (%1)").arg(p.gateReview.gateCode);
        const QString activeStar = (!activePhaseId.isEmpty() && p.id == activePhaseId)
            ? QStringLiteral(" ★")
            : QString();
        auto* it = new QTreeWidgetItem(phasesRoot);
        it->setText(0, baseLabel + gatePart + activeStar);
        it->setIcon(0, IconProvider::lifecycle());
        it->setData(0, kRoleKind, QStringLiteral("phase"));
        it->setData(0, kRoleId, p.id);
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateFmeaOutline() {
    const auto analyses = m_ws->collectFmeaAnalyses(m_projectPath, m_includeSubs);
    const auto items = m_ws->collectFmeaItems(m_projectPath, m_includeSubs);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* allRoot = new QTreeWidgetItem(m_tree);
    allRoot->setText(0, tr("All FMEA Suites (%1)").arg(analyses.size()));
    allRoot->setIcon(0, IconProvider::artifactSuite());
    allRoot->setFont(0, boldFont);
    allRoot->setData(0, kRoleKind, QStringLiteral("fmea_all"));
    allRoot->setData(0, kRoleId, QString());
    allRoot->setToolTip(0, tr("Show all %1 FMEA suites and %2 failure modes").arg(analyses.size()).arg(items.size()));

    QMap<QString, QList<FmeaItem>> itemsByAnalysis;
    QList<FmeaItem> highApItems;
    for (const auto& f : items) {
        itemsByAnalysis[f.analysisId].append(f);
        if (f.effectiveActionPriority() == QLatin1String("High")) {
            highApItems.append(f);
        }
    }

    auto* wsRoot = new QTreeWidgetItem(m_tree);
    wsRoot->setText(0, tr("FMEA Suites (%1)").arg(analyses.size()));
    wsRoot->setIcon(0, IconProvider::artifactSuite());
    wsRoot->setFont(0, boldFont);
    wsRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& a : analyses) {
        const auto aItems = itemsByAnalysis.value(a.id);
        int highCount = 0;
        QMap<QString, int> compCounts;
        for (const auto& f : aItems) {
            if (f.effectiveActionPriority() == QLatin1String("High")) {
                ++highCount;
            }
            const QString comp = f.itemComponent.trimmed().isEmpty()
                ? tr("Unspecified Component")
                : f.itemComponent.trimmed();
            compCounts[comp] += 1;
        }
        const QString typeTag = a.fmeaType.trimmed().isEmpty() ? QStringLiteral("FMEA") : a.fmeaType.trimmed();
        const QString title = a.title.trimmed().isEmpty() ? a.id : a.title.trimmed();
        const QString stats = highCount > 0
            ? tr("%1 · %2 High AP").arg(aItems.size()).arg(highCount)
            : QString::number(aItems.size());

        auto* aNode = new QTreeWidgetItem(wsRoot);
        aNode->setText(0, QStringLiteral("[%1] %2 (%3)").arg(typeTag, title, stats));
        aNode->setIcon(0, IconProvider::artifactSuite());
        aNode->setData(0, kRoleKind, QStringLiteral("fmea_analysis"));
        aNode->setData(0, kRoleId, a.id);
        aNode->setData(0, kRoleSpecId, a.id);
        aNode->setToolTip(0, tr("%1 — %2 (%3)\nFailure Modes: %4  ·  High AP: %5")
            .arg(a.id, title, a.status).arg(aItems.size()).arg(highCount));

        for (auto it = compCounts.cbegin(); it != compCounts.cend(); ++it) {
            auto* cNode = new QTreeWidgetItem(aNode);
            cNode->setText(0, QStringLiteral("%1 (%2)").arg(it.key()).arg(it.value()));
            cNode->setIcon(0, IconProvider::fmeaComponent());
            cNode->setData(0, kRoleKind, QStringLiteral("fmea_component"));
            cNode->setData(0, kRoleId, it.key());
            cNode->setData(0, kRoleSpecId, a.id);
            cNode->setToolTip(0, tr("Component: %1\nFMEA Suite: %2\nFailure Modes: %3")
                .arg(it.key(), title).arg(it.value()));
        }
    }

    auto* highRoot = new QTreeWidgetItem(m_tree);
    highRoot->setText(0, tr("High Action Priority (%1)").arg(highApItems.size()));
    highRoot->setIcon(0, IconProvider::fmeaFailure(QStringLiteral("High")));
    highRoot->setFont(0, boldFont);
    highRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (const auto& f : highApItems) {
        const QString fmText = f.failureMode.trimmed().isEmpty() ? f.itemComponent : f.failureMode.trimmed();
        auto* fNode = new QTreeWidgetItem(highRoot);
        fNode->setText(0, QStringLiteral("%1 — %2").arg(f.id, fmText));
        fNode->setIcon(0, IconProvider::fmeaFailure(QStringLiteral("High")));
        fNode->setData(0, kRoleKind, QStringLiteral("fmea_item"));
        fNode->setData(0, kRoleId, f.id);
        fNode->setData(0, kRoleSpecId, f.analysisId);
        fNode->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, f.id));
    }

    const auto mitigations = m_ws->collectFmeaMitigations(m_projectPath, m_includeSubs);
    auto* mitRoot = new QTreeWidgetItem(m_tree);
    mitRoot->setText(0, tr("Mitigations (%1)").arg(mitigations.size()));
    mitRoot->setIcon(0, IconProvider::fmeaMitigation());
    mitRoot->setFont(0, boldFont);
    mitRoot->setData(0, kRoleKind, QStringLiteral("fmea_mitigations"));
    mitRoot->setData(0, kRoleId, QString());
    mitRoot->setToolTip(0, tr("Show FMEA Mitigations Register (%1)").arg(mitigations.size()));

    for (const auto& m : mitigations) {
        const QString mTitle = m.title.trimmed().isEmpty() ? m.id : m.title.trimmed();
        auto* mNode = new QTreeWidgetItem(mitRoot);
        mNode->setText(0, QStringLiteral("%1 — %2 [%3]").arg(m.id, mTitle, m.status));
        mNode->setIcon(0, IconProvider::fmeaMitigation());
        mNode->setData(0, kRoleKind, QStringLiteral("fmea_mitigation"));
        mNode->setData(0, kRoleId, m.id);
        mNode->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, m.id));
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateTraceabilityOutline() {
    const auto artifacts = m_ws->allArtifacts(m_projectPath);
    const auto links = m_ws->allLinks(m_projectPath);
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* resetRoot = new QTreeWidgetItem(m_tree);
    resetRoot->setText(0, tr("Entire Graph (Reset Focus)"));
    resetRoot->setIcon(0, IconProvider::traceability());
    resetRoot->setFont(0, boldFont);
    resetRoot->setData(0, kRoleKind, QStringLiteral("trace_reset"));
    resetRoot->setData(0, kRoleId, QString());
    resetRoot->setToolTip(0, tr("Reset graph focus and show full traceability network"));

    auto isGraphType = [](ArtifactType t) {
        return t == ArtifactType::Requirement ||
               t == ArtifactType::WorkItem ||
               t == ArtifactType::TestCase ||
               t == ArtifactType::FmeaItem ||
               t == ArtifactType::FmeaMitigation ||
               t == ArtifactType::WikiPage;
    };

    QMap<QString, IndexedArtifactSummary> byId;
    QList<IndexedArtifactSummary> reqArts;
    QList<IndexedArtifactSummary> workArts;
    QList<IndexedArtifactSummary> testArts;
    QList<IndexedArtifactSummary> fmeaArts;
    QList<IndexedArtifactSummary> wikiArts;

    for (const auto& art : artifacts) {
        byId.insert(art.id, art);
        switch (art.type) {
        case ArtifactType::Requirement:    reqArts.append(art); break;
        case ArtifactType::WorkItem:       workArts.append(art); break;
        case ArtifactType::TestCase:       testArts.append(art); break;
        case ArtifactType::FmeaItem:
        case ArtifactType::FmeaMitigation: fmeaArts.append(art); break;
        case ArtifactType::WikiPage:       wikiArts.append(art); break;
        default: break;
        }
    }

    QSet<QString> connectedIds;
    QSet<QString> suspectIds;
    for (const auto& l : links) {
        if (!l.sourceId.isEmpty()) connectedIds.insert(l.sourceId);
        if (!l.targetId.isEmpty()) connectedIds.insert(l.targetId);
        if (l.suspect) {
            if (!l.sourceId.isEmpty()) suspectIds.insert(l.sourceId);
            if (!l.targetId.isEmpty()) suspectIds.insert(l.targetId);
        }
    }

    auto addTraceNode = [&](QTreeWidgetItem* parent,
                            const IndexedArtifactSummary& art,
                            const QIcon& iconOverride = QIcon()) {
        const QString dispId = formatArtifactDisplayId(art.id, art.type,
                                                       m_ws->projectDisplayLabel(art.projectPath),
                                                       art.projectPath);
        const QString title = art.title.trimmed().isEmpty() ? dispId : art.title.trimmed();
        auto* it = new QTreeWidgetItem(parent);
        it->setText(0, QStringLiteral("%1 — %2").arg(dispId, title));
        it->setIcon(0, iconOverride.isNull()
            ? IconProvider::artifactType(art.type, art.subType)
            : iconOverride);
        it->setData(0, kRoleKind, QStringLiteral("trace_node"));
        it->setData(0, kRoleId, art.id);
        it->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, art.id));
    };

    // 1. Suspect Links (N)
    QStringList sortedSuspect(suspectIds.begin(), suspectIds.end());
    std::sort(sortedSuspect.begin(), sortedSuspect.end());
    auto* suspectRoot = new QTreeWidgetItem(m_tree);
    suspectRoot->setText(0, tr("Suspect Links (%1)").arg(sortedSuspect.size()));
    suspectRoot->setIcon(0, IconProvider::suspectLink());
    suspectRoot->setFont(0, boldFont);
    suspectRoot->setData(0, kRoleKind, QStringLiteral("group"));
    for (const QString& sid : sortedSuspect) {
        if (byId.contains(sid)) {
            addTraceNode(suspectRoot, byId.value(sid), IconProvider::suspectLink());
        } else {
            auto* it = new QTreeWidgetItem(suspectRoot);
            it->setText(0, sid);
            it->setIcon(0, IconProvider::suspectLink());
            it->setData(0, kRoleKind, QStringLiteral("trace_node"));
            it->setData(0, kRoleId, sid);
        }
    }

    // 2. Untraced / Orphans (N)
    QList<IndexedArtifactSummary> orphans;
    for (const auto& art : artifacts) {
        if (isGraphType(art.type) && !connectedIds.contains(art.id)) {
            orphans.append(art);
        }
    }
    std::sort(orphans.begin(), orphans.end(), [](const IndexedArtifactSummary& a, const IndexedArtifactSummary& b) {
        return a.id < b.id;
    });
    auto* orphansRoot = new QTreeWidgetItem(m_tree);
    orphansRoot->setText(0, tr("Untraced / Orphans (%1)").arg(orphans.size()));
    orphansRoot->setIcon(0, IconProvider::link());
    orphansRoot->setFont(0, boldFont);
    orphansRoot->setData(0, kRoleKind, QStringLiteral("group"));
    if (orphans.size() > kTraceSectionCap) {
        orphansRoot->setToolTip(0, tr("Showing first %1 of %2 untraced artifacts.")
            .arg(kTraceSectionCap).arg(orphans.size()));
    }
    const int orphanLimit = std::min(static_cast<int>(orphans.size()), kTraceSectionCap);
    for (int i = 0; i < orphanLimit; ++i) {
        addTraceNode(orphansRoot, orphans[i]);
    }

    // 3. Grouped Artifact Type Sections
    auto addTypeSection = [&](const QString& label, const QIcon& icon, QList<IndexedArtifactSummary>& list) {
        std::sort(list.begin(), list.end(), [](const IndexedArtifactSummary& a, const IndexedArtifactSummary& b) {
            return a.id < b.id;
        });
        auto* secRoot = new QTreeWidgetItem(m_tree);
        secRoot->setText(0, QStringLiteral("%1 (%2)").arg(label).arg(list.size()));
        secRoot->setIcon(0, icon);
        secRoot->setFont(0, boldFont);
        secRoot->setData(0, kRoleKind, QStringLiteral("group"));
        if (list.size() > kTraceSectionCap) {
            secRoot->setToolTip(0, tr("Showing first %1 of %2 items sorted by ID.")
                .arg(kTraceSectionCap).arg(list.size()));
        }
        const int lim = std::min(static_cast<int>(list.size()), kTraceSectionCap);
        for (int i = 0; i < lim; ++i) {
            addTraceNode(secRoot, list[i]);
        }
    };

    addTypeSection(tr("Requirements"), IconProvider::requirements(), reqArts);
    addTypeSection(tr("Work Items"), IconProvider::tasks(), workArts);
    addTypeSection(tr("Test Cases"), IconProvider::tests(), testArts);
    addTypeSection(tr("FMEA"), IconProvider::fmea(), fmeaArts);
    addTypeSection(tr("Wiki"), IconProvider::wiki(), wikiArts);

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateProjectHomeOutline() {
    DashboardConfig cfg = m_dashboardConfig;
    if (cfg.tabs.isEmpty() && m_ws && m_ws->isOpen()) {
        cfg = m_ws->resolveDashboardConfig(m_projectPath);
    }
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());

    auto* tabsRoot = new QTreeWidgetItem(m_tree);
    tabsRoot->setText(0, tr("Dashboard Tabs (%1)").arg(cfg.tabs.size()));
    tabsRoot->setIcon(0, IconProvider::dashboard());
    tabsRoot->setFont(0, boldFont);
    tabsRoot->setData(0, kRoleKind, QStringLiteral("group"));

    for (int i = 0; i < cfg.tabs.size(); ++i) {
        const DashboardTab& tab = cfg.tabs[i];
        const QString tabTitle = tab.title.trimmed().isEmpty()
            ? tr("Tab %1").arg(i + 1)
            : tab.title.trimmed();

        auto* tabNode = new QTreeWidgetItem(tabsRoot);
        tabNode->setText(0, QStringLiteral("%1 (%2)").arg(tabTitle).arg(tab.widgets.size()));
        tabNode->setIcon(0, IconProvider::dashboard());
        tabNode->setData(0, kRoleKind, QStringLiteral("home_tab"));
        tabNode->setData(0, kRoleId, tab.tabId);
        tabNode->setData(0, kRoleLineNumber, i);
        tabNode->setToolTip(0, tr("Switch to dashboard tab \"%1\" (%2 widgets)").arg(tabTitle).arg(tab.widgets.size()));

        for (const auto& w : tab.widgets) {
            const auto* desc = DashboardWidgetRegistry::find(w.typeId);
            QString wTitle = w.title.trimmed();
            if (wTitle.isEmpty()) {
                wTitle = (desc && !desc->displayName.isEmpty()) ? desc->displayName : w.typeId;
            }
            const QIcon wIcon = (desc && desc->iconFn) ? desc->iconFn() : IconProvider::properties();

            auto* wNode = new QTreeWidgetItem(tabNode);
            wNode->setText(0, wTitle);
            wNode->setIcon(0, wIcon);
            wNode->setData(0, kRoleKind, QStringLiteral("home_widget"));
            wNode->setData(0, kRoleId, w.instanceId);
            wNode->setData(0, kRoleLineNumber, i);
            wNode->setToolTip(0, tr("%1 (on tab \"%2\")").arg(wTitle, tabTitle));
        }
    }

    m_tree->expandAll();
    highlightSelection();
}

void OutlineDock::populateHint(const QString& message) {
    auto* hint = new QTreeWidgetItem(m_tree);
    hint->setText(0, message);
    hint->setFlags(Qt::NoItemFlags);
    hint->setData(0, kRoleKind, QStringLiteral("hint"));
}

void OutlineDock::showContextMenu(const QPoint& pos) {
    if (!m_ws || !m_ws->isOpen()) return;

    auto* item = m_tree->itemAt(pos);
    const QString kind = item ? item->data(0, kRoleKind).toString() : QString();
    const QString id = item ? item->data(0, kRoleId).toString() : QString();
    const QString specId = item ? item->data(0, kRoleSpecId).toString() : QString();

    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = m_tree;
    req.globalPos = m_tree->viewport()->mapToGlobal(pos);
    req.source = ArtifactMenuSource::OutlineDock;
    req.onMutated = [this](const QString&) { refresh(); };

    auto addExtra = [](QList<ExtraMenuAction>& list,
                       const QIcon& icon,
                       const QString& text,
                       std::function<void()> fn,
                       bool separatorBefore = false) {
        ExtraMenuAction act;
        act.icon = icon;
        act.text = text;
        act.triggered = std::move(fn);
        act.separatorBefore = separatorBefore;
        list.append(std::move(act));
    };

    auto appendReqTreeExpandActions = [&](QList<ExtraMenuAction>& list) {
        addExtra(list, QIcon(), tr("Expand All"), [this]() {
            m_collapsedSpecIds.clear();
            m_tree->expandAll();
        }, true);
        addExtra(list, QIcon(), tr("Collapse Requirement Suites"), [this]() {
            if (auto* rootItem = m_tree->topLevelItem(0)) {
                rootItem->setExpanded(true);
                for (int i = 0; i < rootItem->childCount(); ++i) {
                    auto* ch = rootItem->child(i);
                    ch->setExpanded(false);
                    if (ch->data(0, kRoleKind).toString() == QLatin1String("spec")) {
                        m_collapsedSpecIds.insert(ch->data(0, kRoleId).toString());
                    }
                }
            }
        });
    };

    switch (m_module) {
    case ModuleKind::Tests:
        if (kind == QLatin1String("test_plan") && !id.isEmpty()) {
            req.artifactId = id;
            addExtra(req.primaryActions, IconProvider::testRun(), tr("Run Test Plan"), [this, id]() {
                emit requestRunTestPlan(id);
            });
            addExtra(req.primaryActions, IconProvider::editPage(), tr("Edit Test Plan..."), [this, id]() {
                emit requestEditTestPlan(id);
            });
            addExtra(req.primaryActions, IconProvider::testBuild(), tr("Add Build..."), [this, id]() {
                emit requestAddBuildToPlan(id);
            });
            addExtra(req.secondaryActions, IconProvider::testPlan(), tr("New Test Plan..."), [this]() {
                emit requestNewTestPlan();
            });
            req.onDelete = [this, id](const QString&) { emit requestDeleteTestPlan(id); };
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        if (kind == QLatin1String("test_suite") && !id.isEmpty()) {
            req.artifactId = id;
            req.showOpen = false;
            addExtra(req.primaryActions, IconProvider::testRun(), tr("Run Test Suite"), [this, id]() {
                emit requestRunTestSuite(id);
            });
            addExtra(req.primaryActions, IconProvider::testCase(), tr("New Test Case..."), [this, id]() {
                emit requestNewTestCase(id);
            });
            addExtra(req.primaryActions, IconProvider::artifactSuite(), tr("New Child Test Suite..."), [this, id]() {
                emit requestNewTestSuite(id);
            });
            addExtra(req.primaryActions, IconProvider::rename(), tr("Rename Test Suite..."), [this, id]() {
                emit requestRenameTestSuite(id);
            }, true);
            addExtra(req.secondaryActions, IconProvider::artifactSuite(), tr("New Test Suite..."), [this]() {
                emit requestNewTestSuite(QString());
            });
            req.onDelete = [this, id](const QString&) { emit requestDeleteTestSuite(id); };
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Requirements:
        if (kind == QLatin1String("heading") && !id.isEmpty()) {
            req.artifactId = id;
            req.onOpen = [this, id](const QString&) { emit requestOpenRequirementHeading(id); };
            addExtra(req.primaryActions, IconProvider::reqHeading(), tr("New Child Section Heading..."),
                     [this, specId, id]() { emit requestNewHeading(specId, id); });
            addExtra(req.primaryActions, IconProvider::reqItem(), tr("New Child Requirement..."),
                     [this, specId, id]() { emit requestNewRequirement(specId, id); });
            addExtra(req.secondaryActions, IconProvider::artifactSuite(), tr("New Requirement Suite..."),
                     [this]() { emit requestNewSpec(); });
            addExtra(req.secondaryActions, IconProvider::exportDoc(), tr("Export Requirement Suite..."),
                     [this, specId]() { emit requestExportSpec(specId); });
            appendReqTreeExpandActions(req.secondaryActions);
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        if (kind == QLatin1String("spec") && !id.isEmpty()) {
            req.artifactId = id;
            req.showOpen = false;
            addExtra(req.primaryActions, IconProvider::reqItem(), tr("New Requirement..."),
                     [this, id]() { emit requestNewRequirement(id, QString()); });
            addExtra(req.primaryActions, IconProvider::reqHeading(), tr("New Section Heading..."),
                     [this, id]() { emit requestNewHeading(id, QString()); });
            addExtra(req.primaryActions, IconProvider::rename(), tr("Rename Requirement Suite..."),
                     [this, id]() { emit requestRenameSpec(id); }, true);
            addExtra(req.secondaryActions, IconProvider::artifactSuite(), tr("New Requirement Suite..."),
                     [this]() { emit requestNewSpec(); });
            addExtra(req.secondaryActions, IconProvider::exportDoc(), tr("Export Requirement Suite..."),
                     [this, id]() { emit requestExportSpec(id); });
            appendReqTreeExpandActions(req.secondaryActions);
            req.onDelete = [this, id](const QString&) { emit requestDeleteSpec(id); };
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Wiki:
        if (kind == QLatin1String("wiki_page") && !id.isEmpty()) {
            const QString cleanRel = QDir::cleanPath(id);
            const QString localId = QStringLiteral("WIKI:%1").arg(cleanRel);
            const QString scopedId = m_projectPath.isEmpty()
                ? localId
                : QStringLiteral("%1/%2").arg(m_projectPath, localId);
            req.artifactId = m_ws->index().findArtifact(scopedId) ? scopedId : localId;
            req.onOpen = [this, id](const QString&) { emit wikiPageSelected(id); };
            addExtra(req.primaryActions, IconProvider::editPage(), tr("Edit Page"), [this, id]() {
                emit requestEditWikiPage(id);
            });
            addExtra(req.primaryActions, IconProvider::add(), tr("New Page..."), [this]() {
                emit requestNewWikiPage();
            });
            req.onDelete = [this, id](const QString&) { emit requestDeleteWikiPage(id); };
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Tasks:
    case ModuleKind::Kanban:
        if (kind == QLatin1String("tasks_epic") && !id.isEmpty()) {
            req.artifactId = id;
            req.onOpen = [this, id](const QString&) { emit requestOpenArtifactEditor(id); };
            addExtra(req.primaryActions, IconProvider::add(), tr("Add Child Work Item..."), [this, id]() {
                emit requestNewChildWorkItem(id);
            });
            addExtra(req.secondaryActions, IconProvider::filter(), tr("Clear Filter"), [this]() {
                m_selectedKind = QStringLiteral("tasks_all");
                m_selectedId.clear();
                highlightSelection();
                emit tasksClearFilterRequested();
            });
            addExtra(req.secondaryActions, IconProvider::add(), tr("New Work Item..."), [this]() {
                emit requestNewWorkItem();
            });
            req.onDelete = [this, id](const QString&) { emit requestDeleteWorkItem(id); };
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        if (kind == QLatin1String("tasks_sprint") && !id.isEmpty()) {
            const QString spKey = specId.isEmpty() ? id : specId;
            QMenu spMenu(this);
            spMenu.addAction(IconProvider::sprint(), tr("New Sprint..."), this, &OutlineDock::requestNewSprint);
            spMenu.addSeparator();
            spMenu.addAction(IconProvider::editPage(), tr("Edit Sprint..."), this, [this, spKey]() {
                emit requestEditSprint(spKey);
            });
            spMenu.addAction(IconProvider::del(), tr("Delete Sprint"), this, [this, spKey]() {
                emit requestDeleteSprint(spKey);
            });
            spMenu.exec(m_tree->viewport()->mapToGlobal(pos));
            return;
        }
        break;

    case ModuleKind::Gantt:
        if (kind == QLatin1String("gantt_item") && !id.isEmpty() &&
            (specId == QLatin1String("work_item") || specId == QLatin1String("milestone") || specId == QLatin1String("sprint"))) {
            req.artifactId = id;
            if (specId == QLatin1String("work_item")) {
                req.onOpen = [this, id](const QString&) { emit requestOpenArtifactEditor(id); };
            } else if (specId == QLatin1String("milestone")) {
                req.onOpen = [this, id](const QString&) { emit requestEditMilestone(id); };
                addExtra(req.primaryActions, IconProvider::editPage(), tr("Edit Milestone..."), [this, id]() {
                    emit requestEditMilestone(id);
                });
                req.onDelete = [this, id](const QString&) { emit requestDeleteMilestone(id); };
            } else if (specId == QLatin1String("sprint")) {
                req.onOpen = [this, id](const QString&) { emit requestEditSprint(id); };
                addExtra(req.primaryActions, IconProvider::editPage(), tr("Edit Sprint..."), [this, id]() {
                    emit requestEditSprint(id);
                });
                req.onDelete = [this, id](const QString&) { emit requestDeleteSprint(id); };
            }
            addExtra(req.secondaryActions, IconProvider::calendar(), tr("Jump to Today"), [this]() {
                emit ganttTodayRequested();
            });
            addExtra(req.secondaryActions, IconProvider::milestones(), tr("New Milestone..."), [this]() {
                emit requestNewMilestone();
            }, true);
            addExtra(req.secondaryActions, IconProvider::sprint(), tr("New Sprint..."), [this]() {
                emit requestNewSprint();
            });
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Milestones:
        if (kind == QLatin1String("milestone") && !id.isEmpty()) {
            req.artifactId = id;
            req.onOpen = [this, id](const QString&) { emit requestEditMilestone(id); };
            addExtra(req.primaryActions, IconProvider::editPage(), tr("Edit Milestone..."), [this, id]() {
                emit requestEditMilestone(id);
            });
            addExtra(req.secondaryActions, IconProvider::milestones(), tr("New Milestone..."), [this]() {
                emit requestNewMilestone();
            });
            req.onDelete = [this, id](const QString&) { emit requestDeleteMilestone(id); };
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Lifecycle:
        if (kind == QLatin1String("baseline") && !id.isEmpty()) {
            req.artifactId = id;
            addExtra(req.primaryActions, IconProvider::reload(), tr("Compare Against Current Live"), [this, id]() {
                emit requestCompareBaselineVsCurrent(id);
            });
            addExtra(req.primaryActions, IconProvider::exportDoc(), tr("Export Release Package..."), [this, id]() {
                emit requestExportBaseline(id);
            });
            addExtra(req.secondaryActions, IconProvider::properties(), tr("Manage Phases..."), [this]() {
                emit requestManagePhases();
            });
            addExtra(req.secondaryActions, IconProvider::wikiPage(), tr("Generate Gate Minutes in Wiki"), [this]() {
                emit requestGenerateGateMinutes(QString());
            });
            addExtra(req.secondaryActions, IconProvider::baselines(), tr("Create Baseline..."), [this]() {
                emit requestCreateBaseline();
            }, true);
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Baselines:
        if (kind == QLatin1String("baseline") && !id.isEmpty()) {
            req.artifactId = id;
            addExtra(req.primaryActions, IconProvider::reload(), tr("Compare Against Current Live"), [this, id]() {
                emit requestCompareBaselineVsCurrent(id);
            });
            addExtra(req.primaryActions, IconProvider::exportDoc(), tr("Export Release Package..."), [this, id]() {
                emit requestExportBaseline(id);
            });
            addExtra(req.secondaryActions, IconProvider::baselines(), tr("Create Baseline..."), [this]() {
                emit requestCreateBaseline();
            });
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Fmea:
        if (kind == QLatin1String("fmea_analysis") && !id.isEmpty()) {
            req.artifactId = id;
            req.showOpen = false;
            addExtra(req.primaryActions, IconProvider::fmea(), tr("New Failure Mode..."),
                     [this, id]() { emit requestNewFmeaFailureMode(id); });
            addExtra(req.primaryActions, IconProvider::fmeaMitigation(), tr("New Mitigation Action..."),
                     [this]() { emit requestNewFmeaMitigation(); });
            addExtra(req.primaryActions, IconProvider::rename(), tr("Rename FMEA Suite..."),
                     [this, id]() { emit requestRenameFmeaSuite(id); }, true);
            addExtra(req.secondaryActions, IconProvider::artifactSuite(), tr("New FMEA Suite..."), [this]() {
                emit requestNewFmeaWorksheet();
            });
            addExtra(req.secondaryActions, IconProvider::artifactSuite(), tr("Show All FMEA Suites"), [this]() {
                m_selectedFmeaAnalysisId.clear();
                m_selectedFmeaComponent.clear();
                m_selectedKind = QStringLiteral("fmea_all");
                m_selectedId.clear();
                highlightSelection();
                emit fmeaAllSelected();
            });
            req.onDelete = [this, id](const QString&) { emit requestDeleteFmeaSuite(id); };
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        if ((kind == QLatin1String("fmea_item") || kind == QLatin1String("fmea_mitigation")) && !id.isEmpty()) {
            req.artifactId = id;
            req.onOpen = [this, id](const QString&) { emit requestOpenArtifactEditor(id); };
            const QString targetAnalysisId = specId;
            addExtra(req.primaryActions, IconProvider::fmea(), tr("New Failure Mode..."),
                     [this, targetAnalysisId]() { emit requestNewFmeaFailureMode(targetAnalysisId); });
            addExtra(req.primaryActions, IconProvider::fmeaMitigation(), tr("New Mitigation Action..."),
                     [this]() { emit requestNewFmeaMitigation(); });
            addExtra(req.secondaryActions, IconProvider::artifactSuite(), tr("Show All FMEA Suites"), [this]() {
                m_selectedFmeaAnalysisId.clear();
                m_selectedFmeaComponent.clear();
                m_selectedKind = QStringLiteral("fmea_all");
                m_selectedId.clear();
                highlightSelection();
                emit fmeaAllSelected();
            });
            addExtra(req.secondaryActions, IconProvider::artifactSuite(), tr("New FMEA Suite..."), [this]() {
                emit requestNewFmeaWorksheet();
            }, true);
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Traceability:
        if (kind == QLatin1String("trace_node") && !id.isEmpty()) {
            req.artifactId = id;
            req.onOpen = [this, id](const QString&) { emit requestOpenArtifactEditor(id); };
            addExtra(req.secondaryActions, IconProvider::traceability(), tr("Reset Graph Focus"), [this]() {
                m_selectedTraceFocusId.clear();
                m_selectedKind = QStringLiteral("trace_reset");
                m_selectedId.clear();
                highlightSelection();
                emit traceabilityResetRequested();
            });
            ArtifactContextMenuEngine::execMenu(req);
            return;
        }
        break;

    case ModuleKind::Calendar:
    case ModuleKind::Sprints:
    case ModuleKind::ProjectHome:
        break;
    }

    QMenu menu(this);

    switch (m_module) {
    case ModuleKind::Tests:
        if (kind == QLatin1String("test_plans_group")) {
            menu.addAction(IconProvider::testPlan(), tr("New Test Plan..."), this, &OutlineDock::requestNewTestPlan);
        } else {
            menu.addAction(IconProvider::testPlan(), tr("New Test Plan..."), this, &OutlineDock::requestNewTestPlan);
            menu.addAction(IconProvider::testSuite(), tr("New Test Suite..."), this, [this]() {
                emit requestNewTestSuite(QString());
            });
            menu.addAction(IconProvider::testCase(), tr("New Test Case..."), this, [this]() {
                emit requestNewTestCase(QString());
            });
        }
        break;

    case ModuleKind::Requirements:
        menu.addAction(IconProvider::artifactSuite(), tr("New Requirement Suite..."), this, &OutlineDock::requestNewSpec);
        menu.addAction(IconProvider::reqHeading(), tr("New Section Heading..."), this, [this]() {
            emit requestNewHeading(QString(), QString());
        });
        menu.addAction(IconProvider::reqItem(), tr("New Requirement..."), this, [this]() {
            emit requestNewRequirement(QString(), QString());
        });
        menu.addSeparator();
        menu.addAction(IconProvider::exportDoc(), tr("Export Requirement Suite..."), this, [this]() {
            emit requestExportSpec(QString());
        });
        menu.addSeparator();
        menu.addAction(tr("Expand All"), this, [this]() {
            m_collapsedSpecIds.clear();
            m_tree->expandAll();
        });
        menu.addAction(tr("Collapse Requirement Suites"), this, [this]() {
            if (auto* rootItem = m_tree->topLevelItem(0)) {
                rootItem->setExpanded(true);
                for (int i = 0; i < rootItem->childCount(); ++i) {
                    auto* ch = rootItem->child(i);
                    ch->setExpanded(false);
                    if (ch->data(0, kRoleKind).toString() == QLatin1String("spec")) {
                        m_collapsedSpecIds.insert(ch->data(0, kRoleId).toString());
                    }
                }
            }
        });
        break;

    case ModuleKind::Wiki:
        menu.addAction(IconProvider::add(), tr("New Page..."), this, &OutlineDock::requestNewWikiPage);
        break;

    case ModuleKind::Tasks:
    case ModuleKind::Kanban:
        menu.addAction(IconProvider::filter(), tr("Clear Filter"), this, [this]() {
            m_selectedKind = QStringLiteral("tasks_all");
            m_selectedId.clear();
            highlightSelection();
            emit tasksClearFilterRequested();
        });
        menu.addAction(IconProvider::add(), tr("New Work Item..."), this, &OutlineDock::requestNewWorkItem);
        break;

    case ModuleKind::Gantt:
        menu.addAction(IconProvider::calendar(), tr("Jump to Today"), this, &OutlineDock::ganttTodayRequested);
        menu.addSeparator();
        menu.addAction(IconProvider::milestones(), tr("New Milestone..."), this, &OutlineDock::requestNewMilestone);
        menu.addAction(IconProvider::sprint(), tr("New Sprint..."), this, &OutlineDock::requestNewSprint);
        break;

    case ModuleKind::Calendar:
        menu.addAction(IconProvider::calendar(), tr("Go to Today"), this, &OutlineDock::calendarTodayRequested);
        menu.addSeparator();
        menu.addAction(IconProvider::milestones(), tr("New Milestone..."), this, &OutlineDock::requestNewMilestone);
        menu.addAction(IconProvider::sprint(), tr("New Sprint..."), this, &OutlineDock::requestNewSprint);
        break;

    case ModuleKind::Milestones:
        menu.addAction(IconProvider::milestones(), tr("New Milestone..."), this, &OutlineDock::requestNewMilestone);
        break;

    case ModuleKind::Sprints:
        menu.addAction(IconProvider::sprint(), tr("New Sprint..."), this, &OutlineDock::requestNewSprint);
        if (kind == QLatin1String("sprint") && !id.isEmpty()) {
            menu.addSeparator();
            menu.addAction(IconProvider::editPage(), tr("Edit Sprint..."), this, [this, id]() {
                emit requestEditSprint(id);
            });
            menu.addAction(IconProvider::reload(), tr("Rollover Unfinished..."), this, [this, id]() {
                emit requestRolloverSprint(id);
            });
            menu.addAction(IconProvider::del(), tr("Delete Sprint"), this, [this, id]() {
                emit requestDeleteSprint(id);
            });
        }
        break;

    case ModuleKind::Lifecycle:
        menu.addAction(IconProvider::properties(), tr("Manage Phases..."), this, &OutlineDock::requestManagePhases);
        menu.addAction(IconProvider::wikiPage(), tr("Generate Gate Minutes in Wiki"), this, [this, kind, id]() {
            emit requestGenerateGateMinutes(kind == QLatin1String("phase") ? id : QString());
        });
        menu.addSeparator();
        menu.addAction(IconProvider::baselines(), tr("Create Baseline..."), this, &OutlineDock::requestCreateBaseline);
        break;

    case ModuleKind::Baselines:
        menu.addAction(IconProvider::baselines(), tr("Create Baseline..."), this, &OutlineDock::requestCreateBaseline);
        break;

    case ModuleKind::Fmea:
        menu.addAction(IconProvider::artifactSuite(), tr("Show All FMEA Suites"), this, [this]() {
            m_selectedFmeaAnalysisId.clear();
            m_selectedFmeaComponent.clear();
            m_selectedKind = QStringLiteral("fmea_all");
            m_selectedId.clear();
            highlightSelection();
            emit fmeaAllSelected();
        });
        menu.addSeparator();
        menu.addAction(IconProvider::artifactSuite(), tr("New FMEA Suite..."), this, &OutlineDock::requestNewFmeaWorksheet);
        {
            QString targetAnalysisId;
            if (kind == QLatin1String("fmea_component")) targetAnalysisId = specId;
            menu.addAction(IconProvider::fmea(), tr("New Failure Mode..."), this, [this, targetAnalysisId]() {
                emit requestNewFmeaFailureMode(targetAnalysisId);
            });
            menu.addAction(IconProvider::fmeaMitigation(), tr("New Mitigation Action..."), this,
                           &OutlineDock::requestNewFmeaMitigation);
        }
        break;

    case ModuleKind::Traceability:
        menu.addAction(IconProvider::traceability(), tr("Reset Graph Focus"), this, [this]() {
            m_selectedTraceFocusId.clear();
            m_selectedKind = QStringLiteral("trace_reset");
            m_selectedId.clear();
            highlightSelection();
            emit traceabilityResetRequested();
        });
        break;

    case ModuleKind::ProjectHome:
        menu.addAction(IconProvider::add(), tr("Add New Tab..."), this, &OutlineDock::requestNewDashboardTab);
        break;
    }

    if (!menu.isEmpty()) {
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    }
}

void OutlineDock::highlightSelection() {
    if (!m_tree || m_tree->topLevelItemCount() == 0) return;

    auto selectTarget = [&](QTreeWidgetItem* target, bool boldTarget = false) {
        if (!target) return;
        const QSignalBlocker blocker(m_tree);
        if (boldTarget) {
            target->setFont(0, AppSettings::makeBoldFont(m_tree->font()));
        }
        for (QTreeWidgetItem* p = target->parent(); p; p = p->parent()) {
            p->setExpanded(true);
        }
        m_tree->setCurrentItem(target);
        m_tree->scrollToItem(target, QAbstractItemView::EnsureVisible);
    };

    switch (m_module) {
    case ModuleKind::Tests: {
        const QFont normalFont = m_tree->font();
        auto resetItemFonts = [&](const auto& self, QTreeWidgetItem* node) -> void {
            if (!node) return;
            const QString k = node->data(0, kRoleKind).toString();
            if (k == QLatin1String("test_all") ||
                k == QLatin1String("test_plan") ||
                k == QLatin1String("test_suite")) {
                node->setFont(0, normalFont);
            }
            for (int i = 0; i < node->childCount(); ++i) {
                self(self, node->child(i));
            }
        };
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            resetItemFonts(resetItemFonts, m_tree->topLevelItem(i));
        }

        QTreeWidgetItem* target = nullptr;
        if (!m_selectedTestPlanId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("test_plan"), m_selectedTestPlanId);
        }
        if (!target && !m_selectedTestSuiteId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("test_suite"), m_selectedTestSuiteId);
        }
        if (!target) {
            target = findInTree(m_tree, QStringLiteral("test_all"), QString());
        }
        selectTarget(target, true);
        break;
    }

    case ModuleKind::Requirements: {
        QTreeWidgetItem* target = nullptr;
        if (!m_selectedHeadingId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("heading"), m_selectedHeadingId);
        }
        if (!target && !m_selectedSpecId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("spec"), m_selectedSpecId);
        }
        if (!target) {
            target = findInTree(m_tree, QStringLiteral("all_specs"), QString());
        }
        selectTarget(target);
        break;
    }

    case ModuleKind::ProjectHome: {
        const QFont normalFont = m_tree->font();
        auto resetTabs = [&](const auto& self, QTreeWidgetItem* node) -> void {
            if (!node) return;
            if (node->data(0, kRoleKind).toString() == QLatin1String("home_tab")) {
                node->setFont(0, normalFont);
            }
            for (int i = 0; i < node->childCount(); ++i) {
                self(self, node->child(i));
            }
        };
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            resetTabs(resetTabs, m_tree->topLevelItem(i));
        }
        QTreeWidgetItem* target = findByKindAndLine(m_tree, QStringLiteral("home_tab"), m_dashboardActiveTabIndex);
        selectTarget(target, true);
        break;
    }

    case ModuleKind::Lifecycle: {
        QTreeWidgetItem* target = nullptr;
        if (m_selectedKind == QLatin1String("baseline") && !m_selectedBaselineId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("baseline"), m_selectedBaselineId);
        }
        if (!target && !m_selectedPhaseId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("phase"), m_selectedPhaseId);
        }
        selectTarget(target);
        break;
    }

    case ModuleKind::Baselines: {
        QTreeWidgetItem* target = nullptr;
        if (m_selectedKind == QLatin1String("phase") && !m_selectedPhaseId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("phase"), m_selectedPhaseId);
        }
        if (!target && !m_selectedBaselineId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("baseline"), m_selectedBaselineId);
        }
        selectTarget(target);
        break;
    }

    case ModuleKind::Milestones: {
        if (!m_selectedMilestoneId.isEmpty()) {
            selectTarget(findInTree(m_tree, QStringLiteral("milestone"), m_selectedMilestoneId));
        }
        break;
    }

    case ModuleKind::Sprints: {
        if (!m_selectedSprintId.isEmpty()) {
            selectTarget(findInTree(m_tree, QStringLiteral("sprint"), m_selectedSprintId));
        }
        break;
    }

    case ModuleKind::Fmea: {
        QTreeWidgetItem* target = nullptr;
        if (m_selectedKind == QLatin1String("fmea_component") && !m_selectedFmeaComponent.isEmpty()) {
            target = findByKindAndSpecAndId(m_tree, QStringLiteral("fmea_component"),
                                            m_selectedFmeaAnalysisId, m_selectedFmeaComponent);
        } else if (m_selectedKind == QLatin1String("fmea_item") && !m_selectedId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("fmea_item"), m_selectedId);
        } else if (m_selectedKind == QLatin1String("fmea_mitigation") && !m_selectedId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("fmea_mitigation"), m_selectedId);
        } else if (m_selectedKind == QLatin1String("fmea_mitigations")) {
            target = findInTree(m_tree, QStringLiteral("fmea_mitigations"), QString());
        } else if (!m_selectedFmeaAnalysisId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("fmea_analysis"), m_selectedFmeaAnalysisId);
        }
        if (!target) {
            target = findInTree(m_tree, QStringLiteral("fmea_all"), QString());
        }
        selectTarget(target);
        break;
    }

    case ModuleKind::Traceability: {
        QTreeWidgetItem* target = nullptr;
        if (!m_selectedTraceFocusId.isEmpty()) {
            target = findInTree(m_tree, QStringLiteral("trace_node"), m_selectedTraceFocusId);
        }
        if (!target) {
            target = findInTree(m_tree, QStringLiteral("trace_reset"), QString());
        }
        selectTarget(target);
        break;
    }

    case ModuleKind::Tasks:
    case ModuleKind::Kanban: {
        QTreeWidgetItem* target = nullptr;
        if (!m_selectedKind.isEmpty()) {
            target = findInTree(m_tree, m_selectedKind, m_selectedId);
        }
        if (!target) {
            target = findInTree(m_tree, QStringLiteral("tasks_all"), QString());
        }
        selectTarget(target);
        break;
    }

    case ModuleKind::Gantt:
    case ModuleKind::Calendar:
    case ModuleKind::Wiki: {
        if (!m_selectedKind.isEmpty()) {
            selectTarget(findInTree(m_tree, m_selectedKind, m_selectedId));
        }
        break;
    }
    }
}

} // namespace plm
