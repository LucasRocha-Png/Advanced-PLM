#include "ui/views/TasksView.h"
#include "ui/views/KanbanBoardWidget.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/SprintMetricsService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagPillDelegate.h"
#include "ui/common/TagRenderer.h"
#include "ui/common/WrappedColumnsHelper.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace plm {

TasksView::TasksView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Calm top bar (minimal controls + right-click context menus)
    auto* btnCreate = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(tr("New Work Item (Task / Defect / Story / Epic)..."), this, [this]() { promptNewWorkItem(); });
    btnCreate->setMenu(createMenu);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("tasks"),
        {
            {QStringLiteral("id"),              tr("ID"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("summary"),         tr("Summary"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("type"),            tr("Type"),            FilterFieldDef::Kind::Enum,
                safeWorkItemTypes()},
            {QStringLiteral("status"),          tr("Status"),          FilterFieldDef::Kind::Enum,
                {QStringLiteral("New"), QStringLiteral("Triaged"), QStringLiteral("Ready"),
                 QStringLiteral("InProgress"), QStringLiteral("InReview"), QStringLiteral("Blocked"),
                 QStringLiteral("Resolved"), QStringLiteral("Verified"), QStringLiteral("Closed"),
                 QStringLiteral("Deferred")}},
            {QStringLiteral("priority"),        tr("Priority"),        FilterFieldDef::Kind::Enum,
                {QStringLiteral("P1-Critical"), QStringLiteral("P2-High"),
                 QStringLiteral("P3-Medium"), QStringLiteral("P4-Low")}},
            {QStringLiteral("severity"),        tr("Severity"),        FilterFieldDef::Kind::Enum,
                {QStringLiteral("Blocker"), QStringLiteral("Critical"), QStringLiteral("Major"),
                 QStringLiteral("Minor"), QStringLiteral("Trivial")}},
            {QStringLiteral("discipline"),      tr("Discipline"),      FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("subsystem"),       tr("Subsystem"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("sprint"),          tr("Sprint"),          FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("owner"),           tr("Owner"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),         tr("Project"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("storyPoints"),     tr("Story Points"),    FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("percentComplete"), tr("% Complete"),      FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("tags"),            tr("Tags"),            FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"),      tr("Has Suspect Links"), FilterFieldDef::Kind::Bool, {}}
        },
        {
            {tr("Critical & High Priority"), true, true,
                {{QStringLiteral("priority"), QStringLiteral("in"), QStringLiteral("P1-Critical, P2-High")}}},
            {tr("Open Defects"), true, true,
                {{QStringLiteral("type"), QStringLiteral("eq"), QStringLiteral("Defect")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Closed")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Resolved")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Verified")}}},
            {tr("Blocked Items"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("Blocked")}}},
            {tr("In Progress"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("InProgress")}}}
        },
        this);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(tr("Search..."));

    m_filterFieldCombo = new QComboBox(this);

    m_includeSubsCheck = new QCheckBox(tr("Include Subprojects"), this);
    m_includeSubsCheck->setChecked(true);

    m_flatListCheck = new QCheckBox(tr("Flat List"), this);
    m_flatListCheck->setToolTip(tr("Flatten parent-child hierarchy for global column sorting"));
    m_flatListCheck->setChecked(AppSettings::tasksFlatList());

    m_btnCols = new QPushButton(tr("Columns ▾"), this);

    // 2 Standalone Work Views routed by MainWindow (Tasks Tree & Kanban Board)
    m_planPages = new QStackedWidget(this);
    m_planPages->setObjectName(QStringLiteral("TasksPagesStack"));
    auto* treeTab = new QWidget(m_planPages);
    auto* kbTab = new QWidget(m_planPages);

    setupTreeTab(treeTab);
    setupKanbanTab(kbTab);

    m_expandBar = createHierarchyExpandBar(m_tree, 3, QStringLiteral("TasksExpandLevelBar"), this);

    root->addWidget(buildStandardModuleToolbar(this, {
        btnCreate,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        nullptr,
        m_filterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        m_btnCols,
        nullptr,
        m_expandBar
    }));
    root->addWidget(m_filterBar);

    m_planPages->addWidget(treeTab); // 0: Work Breakdown (Tree)
    m_planPages->addWidget(kbTab);   // 1: Kanban Board
    root->addWidget(m_planPages, 1);

    updateToolbarState();

    connect(m_btnCols, &QPushButton::clicked, this, [this]() {
        if (m_planPages && m_planPages->currentIndex() == 1 && m_kanbanBoard && m_btnCols) {
            m_kanbanBoard->showColumnsAndWipMenu(m_btnCols->mapToGlobal(QPoint(0, m_btnCols->height())));
        } else if (m_colHelper && m_btnCols) {
            m_colHelper->showColumnsMenuUnder(m_btnCols);
        }
    });
    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &TasksView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setTasksFlatList(v);
        rebuildAllViews();
    });
    connect(m_filterEdit, &QLineEdit::textChanged, this, &TasksView::rebuildAllViews);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &TasksView::rebuildAllViews);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &TasksView::rebuildAllViews);
}

void TasksView::setupTreeTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                            kModuleContentMargin, kModuleContentMargin);
    lay->setSpacing(0);
    auto* connTree = new ConnectedTreeWidget(tab);
    m_tree = connTree;
    m_tree->setIndentation(16);
    m_tree->setColumnCount(11);
    m_tree->setHeaderLabels({
        tr("ID"), tr("Title / Summary"), tr("Type"), tr("Status"), tr("Priority"),
        tr("Sprint"), tr("Owner"), tr("Dependencies"), tr("Due Date"), tr("Project"),
        tr("Tags")
    });
    registerWrappableView(QStringLiteral("tasks"), m_tree, {3, 4, 10});
    m_tree->setItemDelegateForColumn(3, new BeveledBadgeDelegate(BadgeMode::Status, m_tree));
    m_tree->setItemDelegateForColumn(4, new BeveledBadgeDelegate(BadgeMode::Priority, m_tree));
    m_tree->setItemDelegateForColumn(10, new TagPillDelegate(m_tree));
    connTree->setHierarchySettingsKey(QStringLiteral("tasks/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    const bool initFlat = AppSettings::tasksFlatList();
    m_tree->setUniformRowHeights(initFlat && AppSettings::tasksWrappedColumns().isEmpty());
    applyWrappedColumns(m_tree, AppSettings::tasksWrappedColumns(), {3, 4, 10}, initFlat);
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSortIndicatorShown(true);
    m_tree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    configureInteractiveHeader(m_tree->header(), 40);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    lay->addWidget(m_tree);

    m_colHelper = new ConfigurableColumnsHelper(m_tree->header(), QStringLiteral("tasks_tree"), {9}, this);
    syncFilterFieldCombo();
    connect(m_colHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        syncFilterFieldCombo();
        rebuildAllViews();
    });

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        m_currentId = cur->text(0);
        emit artifactSelected(m_currentId);
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (item) emit requestOpenArtifactEditor(item->text(0));
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* it = m_tree->itemAt(pos);
        showItemContextMenu(it ? it->text(0) : QString(), m_tree->viewport()->mapToGlobal(pos));
    });
}

void TasksView::setupKanbanTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    m_kanbanBoard = new KanbanBoardWidget(m_ws, tab);
    lay->addWidget(m_kanbanBoard, 1);

    connect(m_kanbanBoard, &KanbanBoardWidget::artifactSelected, this, [this](const QString& id) {
        m_currentId = id;
        emit artifactSelected(id);
    });
    connect(m_kanbanBoard, &KanbanBoardWidget::requestOpenArtifactEditor,
            this, &TasksView::requestOpenArtifactEditor);
    connect(m_kanbanBoard, &KanbanBoardWidget::requestContextMenu,
            this, &TasksView::showItemContextMenu);
    connect(m_kanbanBoard, &KanbanBoardWidget::requestQuickCreate, this,
            [this](const QString& defaultStatus, KanbanBoardWidget::SwimlaneMode laneMode, const QString& laneKey) {
                QString defParent;
                QString defSprint;
                QString defOwner;
                QString defPriority;
                QString defType;
                switch (laneMode) {
                case KanbanBoardWidget::SwimlaneMode::ByParentEpic:
                    defParent = laneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::ByOwner:
                    defOwner = laneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::ByPriority:
                    defPriority = laneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::BySprint:
                    defSprint = laneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::ByType:
                    defType = laneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::None:
                    break;
                }
                promptNewWorkItem(defParent, defSprint, defaultStatus, defOwner, defPriority, defType);
            });
    connect(m_kanbanBoard, &KanbanBoardWidget::cardMoved, this,
            [this](const QString& workItemId, const QString& newStatus,
                   KanbanBoardWidget::SwimlaneMode laneMode, const QString& targetLaneKey) {
                if (!m_ws || !m_ws->isOpen()) return;
                auto w = m_ws->findWorkItemById(workItemId);
                if (!w) return;
                w->status = newStatus;
                switch (laneMode) {
                case KanbanBoardWidget::SwimlaneMode::None:
                    break;
                case KanbanBoardWidget::SwimlaneMode::ByOwner:
                    w->owner = targetLaneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::ByPriority:
                    if (!targetLaneKey.isEmpty()) w->priority = targetLaneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::BySprint:
                    w->sprint = targetLaneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::ByParentEpic:
                    if (targetLaneKey != w->id) w->parentId = targetLaneKey;
                    break;
                case KanbanBoardWidget::SwimlaneMode::ByType:
                    if (!targetLaneKey.isEmpty()) w->workItemType = targetLaneKey;
                    break;
                }
                m_ws->saveWorkItem(w->projectPath, *w);
                refresh();
            });
}

void TasksView::setProject(const QString& projectRelPath) {
    if (m_projectPath != projectRelPath) {
        m_outlineSprintFilter.clear();
        m_outlineEpicFilter.clear();
    }
    m_projectPath = projectRelPath;
    refresh();
}

void TasksView::setIncludeSubprojects(bool include) {
    if (!m_includeSubsCheck || m_includeSubsCheck->isChecked() == include) return;
    m_includeSubsCheck->setChecked(include);
}

void TasksView::setGlobalScopeManaged(bool managed) {
    if (m_includeSubsCheck) {
        m_includeSubsCheck->setVisible(!managed);
    }
}

int TasksView::currentPageIndex() const {
    return m_planPages ? m_planPages->currentIndex() : 0;
}

void TasksView::updateToolbarState() {
    const bool isTree = (currentPageIndex() == 0);
    const bool isFlat = m_flatListCheck && m_flatListCheck->isChecked();
    if (m_flatListCheck) {
        m_flatListCheck->setVisible(isTree);
        m_flatListCheck->setEnabled(isTree);
    }
    if (m_expandBar) {
        m_expandBar->setVisible(isTree && !isFlat);
        m_expandBar->setEnabled(isTree && !isFlat);
    }
    if (m_btnCols) {
        m_btnCols->setVisible(true);
        m_btnCols->setEnabled(true);
    }
}

void TasksView::setPage(int index) {
    if (!m_planPages || index < 0 || index >= m_planPages->count()) return;
    m_planPages->setCurrentIndex(index);
    updateToolbarState();
}

void TasksView::showTreePage() { setPage(0); }
void TasksView::showKanbanPage() { setPage(1); }

void TasksView::clearOutlineFilter() {
    m_outlineSprintFilter.clear();
    m_outlineEpicFilter.clear();
    rebuildAllViews();
}

void TasksView::filterBySprintFromOutline(const QString& sprintName) {
    m_outlineEpicFilter.clear();
    m_outlineSprintFilter = sprintName;
    rebuildAllViews();
}

void TasksView::filterByEpicFromOutline(const QString& epicId) {
    m_outlineSprintFilter.clear();
    m_outlineEpicFilter = epicId;
    rebuildAllViews();
}

void TasksView::promptNewWorkItemFromOutline() {
    promptNewWorkItem();
}

void TasksView::promptNewChildWorkItemFromOutline(const QString& parentId) {
    promptNewWorkItem(parentId);
}

void TasksView::deleteWorkItemFromOutline(const QString& itemId) {
    deleteWorkItemById(itemId);
}

void TasksView::selectArtifact(const QString& id) {
    m_currentId = id;
    showTreePage();
    auto trySelect = [&]() -> bool {
        const auto matches = m_tree->findItems(id, Qt::MatchExactly | Qt::MatchRecursive, 0);
        if (matches.isEmpty()) return false;
        QTreeWidgetItem* found = matches.first();
        for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
            p->setExpanded(true);
        }
        m_tree->setCurrentItem(found);
        m_tree->scrollToItem(found, QAbstractItemView::PositionAtCenter);
        m_tree->setFocus();
        return true;
    };
    if (!trySelect()) {
        bool changed = false;
        if (!m_outlineSprintFilter.isEmpty() || !m_outlineEpicFilter.isEmpty()) {
            m_outlineSprintFilter.clear();
            m_outlineEpicFilter.clear();
            changed = true;
        }
        if (m_filterEdit && !m_filterEdit->text().isEmpty()) {
            const QSignalBlocker b(m_filterEdit);
            m_filterEdit->clear();
            changed = true;
        }
        if (m_filterBar && m_filterBar->hasActiveFilters()) {
            const QSignalBlocker b(m_filterBar);
            m_filterBar->clearFilters();
            changed = true;
        }
        if (changed) {
            rebuildAllViews();
            trySelect();
        }
    }
}

void TasksView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void TasksView::refresh() {
    m_refreshPending = false;
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::tasksFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_items = m_ws->collectWorkItems(m_projectPath, incSubs);
    m_sprints = m_ws->collectSprints(m_projectPath, incSubs);
    m_milestones = m_ws->collectMilestones(m_projectPath, incSubs);

    if (m_filterBar) {
        QMap<QString, QStringList> suggestions;
        for (const auto& w : m_items) {
            suggestions[QStringLiteral("id")].append(w.id);
            suggestions[QStringLiteral("summary")].append(w.summary);
            suggestions[QStringLiteral("discipline")].append(w.discipline);
            suggestions[QStringLiteral("subsystem")].append(w.subsystem);
            suggestions[QStringLiteral("sprint")].append(w.sprint);
            suggestions[QStringLiteral("owner")].append(w.owner);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(w.projectPath));
            suggestions[QStringLiteral("storyPoints")].append(QString::number(w.storyPoints));
            suggestions[QStringLiteral("percentComplete")].append(QString::number(w.percentComplete));
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_filterBar->setAllFieldSuggestions(suggestions);
    }

    rebuildAllViews();
}

void TasksView::syncFilterFieldCombo() {
    if (!m_filterFieldCombo || !m_tree) return;
    QHeaderView* header = m_tree->header();
    if (!header || !header->model()) return;

    const int prevCol = (m_filterFieldCombo->count() > 0) ? m_filterFieldCombo->currentData().toInt() : -1;
    QSignalBlocker blocker(m_filterFieldCombo);
    m_filterFieldCombo->clear();
    m_filterFieldCombo->addItem(tr("All Visible Columns"), -1);
    for (int vis = 0; vis < header->count(); ++vis) {
        const int logicalIdx = header->logicalIndex(vis);
        if (logicalIdx < 0 || header->isSectionHidden(logicalIdx)) continue;
        const QString label = header->model()->headerData(logicalIdx, Qt::Horizontal).toString();
        m_filterFieldCombo->addItem(label.isEmpty() ? tr("Column %1").arg(logicalIdx + 1) : label, logicalIdx);
    }
    const int restoreIdx = m_filterFieldCombo->findData(prevCol);
    m_filterFieldCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
}

void TasksView::rebuildAllViews() {
    if (!m_ws || !m_ws->isOpen()) return;
    const QString q = m_filterEdit->text().trimmed().toLower();
    const int colIdx = m_filterFieldCombo ? m_filterFieldCombo->currentData().toInt() : -1;
    const bool showDeps = AppSettings::tasksShowDependencies();
    const bool flatList = AppSettings::tasksFlatList();
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    auto badgesForWorkItem = [&](const WorkItem& w) -> QList<TagBadge> {
        const auto autoTags = AutoTagEngine::evaluateWorkItem(
            w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id));
        return AutoTagEngine::mergeTags(w.tags, autoTags);
    };

    QSet<QString> suspectIds;
    for (const auto& sl : m_ws->index().allSuspectLinks()) {
        suspectIds.insert(sl.sourceId);
        suspectIds.insert(sl.targetId);
    }

    auto depsStringFor = [&](const QString& id) -> QString {
        if (!showDeps) return {};
        QStringList deps;
        for (const auto& o : m_ws->index().outgoingLinks(id)) {
            if (o.relation == QLatin1String("blocks")) deps.append(tr("Blocks %1").arg(o.targetId));
        }
        for (const auto& in : m_ws->index().incomingLinks(id)) {
            if (in.relation == QLatin1String("blocks")) deps.append(tr("Blocked by %1").arg(in.sourceId));
        }
        return deps.join(QStringLiteral(", "));
    };

    auto taskColumnText = [&](const WorkItem& w, int col) -> QString {
        switch (col) {
        case 0: return w.id;
        case 1: return w.summary;
        case 2: return workItemTypeDisplayName(w.workItemType);
        case 3: return w.status;
        case 4: return w.priority;
        case 5: return w.sprint;
        case 6: return w.owner;
        case 7: return depsStringFor(w.id);
        case 8: return w.dueDate;
        case 9: return m_ws->projectDisplayLabel(w.projectPath);
        case 10: return AutoTagEngine::toPlainText(badgesForWorkItem(w));
        default: return {};
        }
    };

    QMap<QString, WorkItem> allById;
    for (const auto& w : m_items) allById.insert(w.id, w);

    QSet<QString> allowedSprintKeys;
    if (!m_outlineSprintFilter.isEmpty()) {
        const QString key = m_outlineSprintFilter.trimmed().toLower();
        allowedSprintKeys.insert(key);
        for (const auto& sp : m_sprints) {
            if (sp.name.trimmed().toLower() == key || sp.id.trimmed().toLower() == key) {
                if (!sp.name.trimmed().isEmpty()) allowedSprintKeys.insert(sp.name.trimmed().toLower());
                if (!sp.id.trimmed().isEmpty()) allowedSprintKeys.insert(sp.id.trimmed().toLower());
            }
        }
    }

    auto isUnderEpic = [&](const WorkItem& item, const QString& epicId) -> bool {
        if (item.id == epicId || item.parentId == epicId) return true;
        QString cur = item.parentId;
        QSet<QString> visited;
        visited.insert(item.id);
        while (!cur.isEmpty() && allById.contains(cur) && !visited.contains(cur)) {
            if (cur == epicId) return true;
            visited.insert(cur);
            cur = allById.value(cur).parentId;
        }
        return false;
    };

    m_filteredItems.clear();
    QSet<QString> treeIncludedIds;
    for (const auto& w : m_items) {
        if (!m_outlineSprintFilter.isEmpty() &&
            !allowedSprintKeys.contains(w.sprint.trimmed().toLower())) {
            continue;
        }
        if (!m_outlineEpicFilter.isEmpty() && !isUnderEpic(w, m_outlineEpicFilter)) {
            continue;
        }
        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = taskColumnText(w, colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_tree->columnCount(); ++c) {
                    if (m_tree->isColumnHidden(c)) continue;
                    if (taskColumnText(w, c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (useCustomFilter) {
            const bool ok = m_filterBar->matches([&](const QString& key) -> QString {
                if (key == QLatin1String("id"))              return w.id;
                if (key == QLatin1String("summary"))         return w.summary;
                if (key == QLatin1String("type"))            return w.workItemType;
                if (key == QLatin1String("status"))          return w.status;
                if (key == QLatin1String("priority"))        return w.priority;
                if (key == QLatin1String("severity"))        return w.severity;
                if (key == QLatin1String("discipline"))      return w.discipline;
                if (key == QLatin1String("subsystem"))       return w.subsystem;
                if (key == QLatin1String("sprint"))          return w.sprint;
                if (key == QLatin1String("owner"))           return w.owner;
                if (key == QLatin1String("project"))         return m_ws->projectDisplayLabel(w.projectPath);
                if (key == QLatin1String("storyPoints"))     return QString::number(w.storyPoints);
                if (key == QLatin1String("percentComplete")) return QString::number(w.percentComplete);
                if (key == QLatin1String("tags"))            return AutoTagEngine::toFilterText(badgesForWorkItem(w));
                if (key == QLatin1String("hasSuspect"))      return suspectIds.contains(w.id) ? QStringLiteral("true") : QStringLiteral("false");
                return {};
            });
            if (!ok) continue;
        }
        m_filteredItems.append(w);
        treeIncludedIds.insert(w.id);
    }

    // Preserve parent work items in Tree mode if any child matches
    QList<WorkItem> treeFiltered;
    const bool hasTreeAncestryFilter =
        !q.isEmpty() || useCustomFilter || !m_outlineSprintFilter.isEmpty() || !m_outlineEpicFilter.isEmpty();
    if (!flatList && hasTreeAncestryFilter) {
        const QList<QString> matchedSnapshot = treeIncludedIds.values();
        for (const QString& id : matchedSnapshot) {
            if (!m_outlineEpicFilter.isEmpty() && id == m_outlineEpicFilter) continue;
            QString cur = allById.value(id).parentId;
            QSet<QString> guard;
            while (!cur.isEmpty() && allById.contains(cur) && !guard.contains(cur)) {
                guard.insert(cur);
                treeIncludedIds.insert(cur);
                if (!m_outlineEpicFilter.isEmpty() && cur == m_outlineEpicFilter) break;
                cur = allById.value(cur).parentId;
            }
        }
        for (const auto& w : m_items) {
            if (treeIncludedIds.contains(w.id)) {
                treeFiltered.append(w);
            }
        }
    } else {
        treeFiltered = m_filteredItems;
    }

    rebuildTreeView(treeFiltered);
    if (m_kanbanBoard) {
        m_kanbanBoard->setWorkItems(m_filteredItems, m_items, m_sprints, suspectIds);
    }
}

void TasksView::rebuildTreeView(const QList<WorkItem>& filtered) {
    const bool wasSorting = m_tree->isSortingEnabled();
    const bool showDeps = AppSettings::tasksShowDependencies();
    const bool flatList = AppSettings::tasksFlatList();
    const bool boldParents = AppSettings::tasksBoldParents();
    const bool highlightAutoTags = AppSettings::highlightAutoTagText();
    const bool showTitleIcons = AppSettings::showTitleIcons();
    const QPalette treePal = m_tree->palette();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    updateToolbarState();
    m_tree->setSortingEnabled(false);
    m_tree->setRootIsDecorated(!flatList);
    m_tree->setUniformRowHeights(flatList && AppSettings::tasksWrappedColumns().isEmpty());
    m_tree->clear();
    QMap<QString, QTreeWidgetItem*> nodeMap;

    for (const auto& w : filtered) {
        QStringList deps;
        if (showDeps) {
            for (const auto& o : m_ws->index().outgoingLinks(w.id)) {
                if (o.relation == QLatin1String("blocks")) deps.append(tr("Blocks %1").arg(o.targetId));
            }
            for (const auto& in : m_ws->index().incomingLinks(w.id)) {
                if (in.relation == QLatin1String("blocks")) deps.append(tr("Blocked by %1").arg(in.sourceId));
            }
        }

        auto* it = new SortableTreeWidgetItem();
        it->setText(0, w.id);
        it->setText(1, w.summary);
        it->setData(1, kSortKeyRole, w.summary.toLower());
        if (showTitleIcons) {
            it->setIcon(1, IconProvider::workItemType(w.workItemType));
        }
        it->setText(2, workItemTypeDisplayName(w.workItemType));
        it->setIcon(2, IconProvider::workItemType(w.workItemType));
        it->setText(3, w.status);
        it->setText(4, w.priority);
        it->setText(5, w.sprint);
        it->setText(6, w.owner);
        it->setText(7, deps.join(QStringLiteral(", ")));
        it->setText(8, w.dueDate);
        it->setText(9, m_ws->projectDisplayLabel(w.projectPath));
        const auto autoTags = AutoTagEngine::evaluateWorkItem(
            w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id));
        const QList<TagBadge> badges = AutoTagEngine::mergeTags(w.tags, autoTags);
        TagPillDelegate::setBadges(it, 10, badges);
        const QString hover = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id);
        it->setToolTip(0, hover);
        it->setToolTip(1, hover);
        if (highlightAutoTags) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(badges, treePal)) {
                const QBrush tagBrush(*tagColor);
                it->setForeground(0, tagBrush);
                it->setForeground(1, tagBrush);
                it->setForeground(8, tagBrush);
            }
        }
        nodeMap.insert(w.id, it);
    }

    for (const auto& w : filtered) {
        auto* it = nodeMap.value(w.id);
        if (!flatList && !w.parentId.isEmpty() && nodeMap.contains(w.parentId) && w.parentId != w.id) {
            nodeMap.value(w.parentId)->addChild(it);
        } else {
            m_tree->addTopLevelItem(it);
        }
    }

    if (!flatList) {
        const QPalette pal = m_tree->palette();
        const QFont baseFont = m_tree->font();
        const bool showRollups = AppSettings::hierarchyShowRollups();

        QHash<const QTreeWidgetItem*, QString> baseSummaryByItem;
        for (const auto& w : filtered) {
            if (auto* it = nodeMap.value(w.id)) {
                baseSummaryByItem.insert(it, w.summary);
            }
        }

        for (const auto& w : filtered) {
            auto* it = nodeMap.value(w.id);
            if (!it) continue;

            int depth = 0;
            QStringList crumbs;
            for (const QTreeWidgetItem* cur = it; cur; cur = cur->parent()) {
                crumbs.prepend(baseSummaryByItem.value(cur, cur->text(1)));
                if (cur->parent()) ++depth;
            }

            if (depth >= 1) {
                const QString pathStr = tr("Path: %1").arg(crumbs.join(QStringLiteral(" > ")));
                const QString existingTip = it->toolTip(1);
                if (existingTip.startsWith(QLatin1String("<div"))) {
                    it->setToolTip(1, QStringLiteral("<div style='margin-bottom:3px;'><small>%1</small></div>%2")
                                          .arg(pathStr.toHtmlEscaped(), existingTip));
                } else if (!existingTip.isEmpty()) {
                    it->setToolTip(1, QStringLiteral("%1\n%2").arg(pathStr, existingTip));
                } else {
                    it->setToolTip(1, pathStr);
                }
            }

            const bool isContainerType = (w.workItemType == QLatin1String("PortfolioEpic") ||
                                          w.workItemType == QLatin1String("Epic") ||
                                          w.workItemType == QLatin1String("Feature") ||
                                          w.workItemType == QLatin1String("Capability"));
            if (it->childCount() > 0 || isContainerType) {
                applyHierarchyRowStyle(it, m_tree->columnCount(), depth, pal, baseFont, boldParents);
            }

            if (it->childCount() > 0 && showRollups) {
                int totalDesc = 0;
                int doneDesc = 0;
                auto countDesc = [&](const auto& self, QTreeWidgetItem* parent) -> void {
                    for (int i = 0; i < parent->childCount(); ++i) {
                        QTreeWidgetItem* ch = parent->child(i);
                        ++totalDesc;
                        if (SprintMetricsService::isCompletedStatus(ch->text(3))) {
                            ++doneDesc;
                        }
                        self(self, ch);
                    }
                };
                countDesc(countDesc, it);
                it->setText(1, QStringLiteral("%1  [%2/%3]").arg(w.summary).arg(doneDesc).arg(totalDesc));
            }
        }
    } else if (boldParents) {
        const QFont bf = AppSettings::makeBoldFont(m_tree->font());
        for (const auto& w : filtered) {
            auto* it = nodeMap.value(w.id);
            if (!it) continue;
            if (w.workItemType == QLatin1String("Epic") ||
                w.workItemType == QLatin1String("PortfolioEpic") ||
                w.workItemType == QLatin1String("Feature") ||
                w.workItemType == QLatin1String("Capability")) {
                it->setFont(0, bf);
                it->setFont(1, bf);
            }
        }
    }
    m_tree->expandAll();
    m_tree->setSortingEnabled(wasSorting);
    if (m_colHelper && m_colHelper->hasSavedWidths()) {
        m_colHelper->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTreeColumns(m_tree, 1, 260);
        };
        if (m_colHelper) m_colHelper->runWithoutSaving(doFit);
        else doFit();
    }
    applyWrappedColumns(m_tree, AppSettings::tasksWrappedColumns(), {3, 4, 10}, flatList);
}

void TasksView::showItemContextMenu(const QString& id, const QPoint& globalPos) {
    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = this;
    req.artifactId = id;
    req.globalPos = globalPos;
    req.source = ArtifactMenuSource::TasksModule;
    req.onConfigureColumns = [this](const QPoint& pos) {
        if (m_planPages && m_planPages->currentIndex() == 1 && m_kanbanBoard) {
            m_kanbanBoard->showColumnsAndWipMenu(pos);
        } else if (m_colHelper) {
            m_colHelper->showColumnsMenu(pos);
        }
    };

    if (!id.isEmpty()) {
        ExtraMenuAction addChildAct;
        addChildAct.objectName = QStringLiteral("ctx.addChildWorkItem");
        addChildAct.text = tr("Add Child Work Item...");
        addChildAct.icon = IconProvider::add();
        addChildAct.triggered = [this, id]() { promptNewWorkItem(id); };
        req.primaryActions.append(addChildAct);

        req.onOpen = [this](const QString& artId) { emit requestOpenArtifactEditor(artId); };
        req.onDelete = [this](const QString& artId) { deleteWorkItemById(artId); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else {
        ExtraMenuAction newAct;
        newAct.objectName = QStringLiteral("ctx.newWorkItem");
        newAct.text = tr("New Work Item...");
        newAct.icon = IconProvider::add();
        newAct.triggered = [this]() { promptNewWorkItem(); };
        req.primaryActions.append(newAct);
    }

    ArtifactContextMenuEngine::execMenu(req);
}

void TasksView::assignItemToSprint(const QString& id, const QString& sprintName) {
    if (auto w = m_ws->findWorkItemById(id)) {
        w->sprint = sprintName;
        m_ws->saveWorkItem(w->projectPath, *w);
        refresh();
    }
}

void TasksView::changeItemStatus(const QString& id, const QString& status) {
    if (auto w = m_ws->findWorkItemById(id)) {
        w->status = status;
        m_ws->saveWorkItem(w->projectPath, *w);
        refresh();
    }
}

void TasksView::promptNewWorkItem(const QString& defaultParentId,
                                  const QString& defaultSprint,
                                  const QString& defaultStatus,
                                  const QString& defaultOwner,
                                  const QString& defaultPriority,
                                  const QString& defaultType) {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Work Item"));
    dlg.resize(560, 400);
    auto* form = new QFormLayout(&dlg);

    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* typeCombo = new QComboBox(&dlg);
    for (const QString& code : safeWorkItemTypes()) {
        typeCombo->addItem(IconProvider::workItemType(code), workItemTypeDisplayName(code), code);
    }
    const int defTypeIdx = !defaultType.isEmpty() ? typeCombo->findData(normalizeWorkItemType(defaultType)) : -1;
    typeCombo->setCurrentIndex(defTypeIdx >= 0 ? defTypeIdx : 3); // Task default

    auto* guidanceLbl = new QLabel(&dlg);
    guidanceLbl->setWordWrap(true);
    guidanceLbl->setForegroundRole(QPalette::PlaceholderText);
    QFont gf = guidanceLbl->font();
    gf.setPointSizeF(std::max(8.0, gf.pointSizeF() - 0.5));
    guidanceLbl->setFont(gf);

    auto* summaryEdit = new QLineEdit(&dlg);

    auto* parentCombo = new QComboBox(&dlg);
    parentCombo->setEditable(true);
    const auto allItems = m_ws->collectWorkItems(QString(), true);

    // Type-specific creation inputs
    auto* sponsorEdit = new QLineEdit(&dlg);
    sponsorEdit->setPlaceholderText(tr("Executive sponsor or program lead"));
    auto* businessCaseEdit = new QLineEdit(&dlg);
    businessCaseEdit->setPlaceholderText(tr("Core value hypothesis or strategic business driver"));

    auto* benefitEdit = new QLineEdit(&dlg);
    benefitEdit->setPlaceholderText(tr("Measurable benefit delivered by this feature"));
    auto* targetRelEdit = new QLineEdit(&dlg);
    targetRelEdit->setPlaceholderText(tr("e.g., Release v2.0 / Proto Batch 2"));

    auto* userRoleEdit = new QLineEdit(&dlg);
    userRoleEdit->setPlaceholderText(tr("e.g., Controls Engineer, Driver, QA Technician"));
    auto* pointsSpin = new QSpinBox(&dlg);
    pointsSpin->setRange(0, 100);

    auto* activityCombo = new QComboBox(&dlg);
    activityCombo->setEditable(true);
    activityCombo->addItems(workItemActivityTypes());
    auto* deliverableEdit = new QLineEdit(&dlg);
    deliverableEdit->setPlaceholderText(tr("e.g., CAD Rev B, Schematic PDF, Bench Report"));
    auto* estHoursSpin = new QDoubleSpinBox(&dlg);
    estHoursSpin->setRange(0, 2000);
    estHoursSpin->setSuffix(tr(" h"));

    auto* severityCombo = new QComboBox(&dlg);
    severityCombo->addItems(workItemSeverities());
    severityCombo->setCurrentText(QStringLiteral("Major"));
    auto* foundInEdit = new QLineEdit(&dlg);
    foundInEdit->setPlaceholderText(tr("Build version or HW revision where defect occurred"));
    auto* detPhaseCombo = new QComboBox(&dlg);
    detPhaseCombo->setEditable(true);
    detPhaseCombo->addItems(workItemDetectionPhases());

    auto* changeClassCombo = new QComboBox(&dlg);
    changeClassCombo->addItems(workItemChangeClasses());
    auto* changeUrgCombo = new QComboBox(&dlg);
    changeUrgCombo->addItems(workItemChangeUrgencies());
    changeUrgCombo->setCurrentText(QStringLiteral("Standard (Planned Release)"));
    auto* affectedBlEdit = new QLineEdit(&dlg);
    affectedBlEdit->setPlaceholderText(tr("e.g., BL-CDR-2026 / PCB Rev B / FW v1.2"));

    form->addRow(tr("Project *:"), projCombo);
    form->addRow(tr("Work Item Type *:"), typeCombo);
    form->addRow(QString(), guidanceLbl);
    form->addRow(tr("Summary *:"), summaryEdit);
    form->addRow(tr("Parent Item:"), parentCombo);
    form->addRow(tr("Executive Sponsor:"), sponsorEdit);
    form->addRow(tr("Business Case:"), businessCaseEdit);
    form->addRow(tr("Benefit Hypothesis:"), benefitEdit);
    form->addRow(tr("Target Release:"), targetRelEdit);
    form->addRow(tr("As a (Role / Persona):"), userRoleEdit);
    form->addRow(tr("Story Points:"), pointsSpin);
    form->addRow(tr("Activity Type:"), activityCombo);
    form->addRow(tr("Expected Deliverable:"), deliverableEdit);
    form->addRow(tr("Estimated Effort:"), estHoursSpin);
    form->addRow(tr("Impact Severity *:"), severityCombo);
    form->addRow(tr("Observed in Build/Rev:"), foundInEdit);
    form->addRow(tr("Detection Phase:"), detPhaseCombo);
    form->addRow(tr("Change Class *:"), changeClassCombo);
    form->addRow(tr("Change Urgency:"), changeUrgCombo);
    form->addRow(tr("Affected Baseline / Rev:"), affectedBlEdit);

    auto adaptDialogForType = [&]() {
        const QString t = normalizeWorkItemType(typeCombo->currentData().toString());
        const WorkItemTypeProfile prof = workItemProfile(t);
        const bool isEpic = (t == QLatin1String("Epic"));
        const bool isFeature = (t == QLatin1String("Feature"));
        const bool isStory = (t == QLatin1String("Story"));
        const bool isTask = (t == QLatin1String("Task"));
        const bool isDefect = (t == QLatin1String("Defect"));
        const bool isCr = (t == QLatin1String("ChangeRequest"));

        dlg.setWindowTitle(tr("New %1").arg(prof.displayName));
        guidanceLbl->setText(prof.guidance);
        if (auto* lbl = qobject_cast<QLabel*>(form->labelForField(summaryEdit))) lbl->setText(prof.summaryLabel);
        summaryEdit->setPlaceholderText(prof.summaryPlaceholder);
        if (auto* lbl = qobject_cast<QLabel*>(form->labelForField(parentCombo))) lbl->setText(prof.parentLabel);

        const QString curParent = parentCombo->currentData().isValid() && !parentCombo->currentData().toString().isEmpty()
            ? parentCombo->currentData().toString()
            : (parentCombo->currentText().isEmpty() ? defaultParentId : parentCombo->currentText().section(QStringLiteral(" — "), 0, 0).trimmed());
        parentCombo->clear();
        parentCombo->addItem(QString());
        // Preferred parent types first, then remaining items
        for (const auto& item : allItems) {
            if (prof.preferredParentTypes.contains(normalizeWorkItemType(item.workItemType))) {
                parentCombo->addItem(QStringLiteral("%1 — %2 [%3]").arg(item.id, item.summary, workItemTypeDisplayName(item.workItemType)), item.id);
            }
        }
        for (const auto& item : allItems) {
            if (!prof.preferredParentTypes.contains(normalizeWorkItemType(item.workItemType))) {
                parentCombo->addItem(QStringLiteral("%1 — %2 [%3]").arg(item.id, item.summary, workItemTypeDisplayName(item.workItemType)), item.id);
            }
        }
        const int idx = parentCombo->findData(curParent);
        if (idx >= 0) parentCombo->setCurrentIndex(idx);
        else parentCombo->setCurrentText(curParent);

        form->setRowVisible(sponsorEdit, isEpic);
        form->setRowVisible(businessCaseEdit, isEpic);
        form->setRowVisible(benefitEdit, isFeature);
        form->setRowVisible(targetRelEdit, isEpic || isFeature);
        form->setRowVisible(userRoleEdit, isStory);
        form->setRowVisible(pointsSpin, isStory || isFeature);
        form->setRowVisible(activityCombo, isTask);
        form->setRowVisible(deliverableEdit, isTask);
        form->setRowVisible(estHoursSpin, isTask);
        form->setRowVisible(severityCombo, isDefect);
        form->setRowVisible(foundInEdit, isDefect);
        form->setRowVisible(detPhaseCombo, isDefect);
        form->setRowVisible(changeClassCombo, isCr);
        form->setRowVisible(changeUrgCombo, isCr);
        form->setRowVisible(affectedBlEdit, isCr);
    };
    connect(typeCombo, &QComboBox::currentIndexChanged, &dlg, adaptDialogForType);
    adaptDialogForType();

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (summaryEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Summary is required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetProj = projCombo->currentData().toString();
    const QString type = typeCombo->currentData().toString();
    const WorkItemTypeProfile prof = workItemProfile(type);
    const auto* node = m_ws->findProjectNode(targetProj);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    WorkItem w;
    w.id = m_ws->repo().nextArtifactId(targetProj, prefix, prof.idCode, QStringLiteral("tasks"));
    w.workItemType = type;
    w.summary = summaryEdit->text().trimmed();
    w.parentId = parentCombo->currentData().isValid() && !parentCombo->currentData().toString().isEmpty()
        ? parentCombo->currentData().toString()
        : parentCombo->currentText().section(QStringLiteral(" — "), 0, 0).trimmed();
    w.startDate = QDate::currentDate().toString(Qt::ISODate);
    w.dueDate = QDate::currentDate().addDays(7).toString(Qt::ISODate);

    if (type == QLatin1String("Epic")) {
        w.status = QStringLiteral("Funnel");
        w.sponsor = sponsorEdit->text().trimmed();
        w.businessCase = businessCaseEdit->text().trimmed();
        w.targetRelease = targetRelEdit->text().trimmed();
    } else if (type == QLatin1String("Feature")) {
        w.benefitHypothesis = benefitEdit->text().trimmed();
        w.targetRelease = targetRelEdit->text().trimmed();
        w.storyPoints = pointsSpin->value();
    } else if (type == QLatin1String("Story")) {
        w.sprint = defaultSprint;
        w.userRole = userRoleEdit->text().trimmed();
        w.storyPoints = pointsSpin->value();
    } else if (type == QLatin1String("Task")) {
        w.sprint = defaultSprint;
        w.activityType = activityCombo->currentText().trimmed();
        w.deliverable = deliverableEdit->text().trimmed();
        w.estimatedHours = estHoursSpin->value();
        w.remainingHours = estHoursSpin->value();
    } else if (type == QLatin1String("Defect")) {
        w.sprint = defaultSprint;
        w.severity = severityCombo->currentText();
        w.foundIn = foundInEdit->text().trimmed();
        w.detectionPhase = detPhaseCombo->currentText().trimmed();
        w.reproducibility = QStringLiteral("Always (100%)");
    } else if (type == QLatin1String("ChangeRequest")) {
        w.status = QStringLiteral("Submitted");
        w.changeClass = changeClassCombo->currentText().trimmed();
        w.changeUrgency = changeUrgCombo->currentText().trimmed();
        w.affectedBaseline = affectedBlEdit->text().trimmed();
        w.ccbDecision = QStringLiteral("Pending Review");
    }

    if (!defaultStatus.isEmpty()) w.status = defaultStatus;
    if (!defaultOwner.isEmpty()) w.owner = defaultOwner;
    if (!defaultPriority.isEmpty()) w.priority = defaultPriority;
    if (!defaultSprint.isEmpty()) w.sprint = defaultSprint;

    const bool onKanban = (currentPageIndex() == 1);
    m_ws->saveWorkItem(targetProj, w);
    refresh();
    if (onKanban && m_kanbanBoard) {
        m_kanbanBoard->selectCard(w.id);
    } else {
        selectArtifact(w.id);
    }
    emit requestOpenNewArtifactEditor(w.id);
}

void TasksView::deleteWorkItemById(const QString& id) {
    if (!m_ws || id.isEmpty()) return;
    const auto w = m_ws->findWorkItemById(id);
    if (!w) return;
    if (QMessageBox::question(this, tr("Delete Work Item"), tr("Delete %1 (%2)?").arg(w->id, w->summary)) != QMessageBox::Yes) return;
    m_ws->deleteWorkItem(w->projectPath, w->id);
    refresh();
}

} // namespace plm
