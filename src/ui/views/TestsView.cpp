#include "ui/views/TestsView.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/IconProvider.h"
#include "ui/common/LayoutPersistence.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagPillDelegate.h"
#include "ui/common/TagRenderer.h"
#include "ui/common/WrappedColumnsHelper.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDate>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace plm {

namespace {
constexpr int kRoleNodeId  = Qt::UserRole + 1;
constexpr int kRoleIsSuite = Qt::UserRole + 2;

QString projectPrefixFor(WorkspaceService* ws, const QString& relPath) {
    if (ws) {
        if (const auto* node = ws->findProjectNode(relPath)) {
            if (!node->effectiveConfig.prefix.isEmpty()) return node->effectiveConfig.prefix;
        }
    }
    return QStringLiteral("PRJ");
}
} // namespace

TestsView::TestsView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 1. Standardized Top Module Toolbar (cohesive with RequirementsView, TasksView, FmeaView)
    auto* btnCreate = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(IconProvider::testCase(), tr("New Test Case..."), this, [this]() { promptNewTestCase(); });
    createMenu->addAction(IconProvider::testSuite(), tr("New Test Suite..."), this, [this]() { promptNewSuite(); });
    createMenu->addAction(IconProvider::testSuite(), tr("New Child Test Suite..."), this, [this]() { promptNewSuite(m_selectedSuiteId); });
    createMenu->addSeparator();
    createMenu->addAction(IconProvider::testPlan(), tr("New Test Plan..."), this, &TestsView::promptNewPlan);
    m_actNewBuild = createMenu->addAction(IconProvider::testBuild(), tr("New Build..."), this, [this]() { promptQuickAddBuild(); });
    m_actNewBuild->setEnabled(false);
    btnCreate->setMenu(createMenu);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("tests"),
        {
            {QStringLiteral("id"),           tr("ID"),                FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("title"),        tr("Title"),             FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("verifiedReqs"), tr("Verified Reqs"),     FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("result"),       tr("Result"),            FilterFieldDef::Kind::Enum,
                {QStringLiteral("Pass"), QStringLiteral("Fail"), QStringLiteral("Blocked"),
                 QStringLiteral("ConditionalPass"), QStringLiteral("NotRun")}},
            {QStringLiteral("priority"),     tr("Priority"),          FilterFieldDef::Kind::Enum,
                {QStringLiteral("High"), QStringLiteral("Medium"), QStringLiteral("Low"),
                 QStringLiteral("Critical")}},
            {QStringLiteral("executionType"), tr("Execution Method"), FilterFieldDef::Kind::Enum,
                testExecutionTypes()},
            {QStringLiteral("testLevel"),     tr("Test Level"),       FilterFieldDef::Kind::Enum,
                testLevels()},
            {QStringLiteral("discipline"),   tr("Discipline"),        FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("owner"),        tr("Owner"),             FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),      tr("Project"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("tags"),         tr("Tags"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"),   tr("Has Suspect Links"), FilterFieldDef::Kind::Bool, {}}
        },
        {
            {tr("Failed & Blocked"), true, true,
                {{QStringLiteral("result"), QStringLiteral("in"), QStringLiteral("Fail, Blocked")}}},
            {tr("Not Run"), true, true,
                {{QStringLiteral("result"), QStringLiteral("eq"), QStringLiteral("NotRun")}}},
            {tr("Passed"), true, true,
                {{QStringLiteral("result"), QStringLiteral("eq"), QStringLiteral("Pass")}}},
            {tr("Safety & HIL"), true, false,
                {{QStringLiteral("executionType"), QStringLiteral("in"), QStringLiteral("HIL/Bench, SIL, MIL")},
                 {QStringLiteral("discipline"), QStringLiteral("eq"), QStringLiteral("Safety")}}}
        },
        this);

    m_planFilterCombo = new QComboBox(this);
    m_planFilterCombo->setObjectName(QStringLiteral("TestsPlanFilterCombo"));
    m_planFilterCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_planFilterCombo->setMinimumContentsLength(14);
    m_planFilterCombo->setMaximumWidth(185);
    m_planFilterCombo->addItem(tr("All Test Plans"), QString());

    m_globalFilterEdit = new QLineEdit(this);
    m_globalFilterEdit->setPlaceholderText(tr("Search..."));

    m_filterFieldCombo = new QComboBox(this);

    m_includeSubsCheck = new QCheckBox(tr("Include Subprojects"), this);
    m_includeSubsCheck->setChecked(true);

    m_flatListCheck = new QCheckBox(tr("Flat List"), this);
    m_flatListCheck->setChecked(AppSettings::testsFlatList());
    m_flatListCheck->setVisible(false);

    m_btnCols = new QPushButton(tr("Columns ▾"), this);

    // 2. Smart Unified Control & Metrics Strip (native Qt 6)
    auto execBar = createModuleCommandBar(this, QStringLiteral("TestsExecutionBar"), true);

    m_btnRunSelected = new QPushButton(IconProvider::testRun(), tr("Run Test"), execBar.rowWidget);
    m_btnRunSelected->setObjectName(QStringLiteral("TestsRunSelectedBtn"));
    m_btnRunSelected->setEnabled(false);
    m_btnRunSelected->setToolTip(tr("Open the selected test case or test suite in a dockable Test Runner panel"));
    styleToolbarButton(m_btnRunSelected);

    auto* lblBuild = makeToolbarLabel(tr("Build:"), execBar.rowWidget);

    m_execBuildCombo = new QComboBox(execBar.rowWidget);
    m_execBuildCombo->setObjectName(QStringLiteral("TestsExecBuildCombo"));
    m_execBuildCombo->setMinimumWidth(140);
    m_execBuildCombo->setMaximumWidth(210);
    styleToolbarInput(m_execBuildCombo);

    m_btnAddBuild = new QPushButton(IconProvider::add(), QString(), execBar.rowWidget);
    m_btnAddBuild->setObjectName(QStringLiteral("TestsAddBuildBtn"));
    m_btnAddBuild->setToolTip(tr("Add Build to Selected Test Plan"));
    m_btnAddBuild->setEnabled(false);
    styleToolbarButton(m_btnAddBuild, true);

    m_btnEditPlan = new QPushButton(IconProvider::testPlan(), tr("Edit Plan..."), execBar.rowWidget);
    m_btnEditPlan->setObjectName(QStringLiteral("TestsEditPlanBtn"));
    m_btnEditPlan->setEnabled(false);
    styleToolbarButton(m_btnEditPlan);

    m_statusProgressBar = new QProgressBar(execBar.rowWidget);
    m_statusProgressBar->setObjectName(QStringLiteral("TestsCoverageProgressBar"));
    m_statusProgressBar->setFixedHeight(18);
    m_statusProgressBar->setFixedWidth(145);
    m_statusProgressBar->setTextVisible(true);
    m_statusProgressBar->setRange(0, 1);
    m_statusProgressBar->setValue(0);
    m_statusProgressBar->setFormat(tr("%p% Covered"));

    m_statusSummaryLabel = new QLabel(tr("Reqs: 0/0 covered · Pass: 0 · Fail: 0 · Blocked: 0"), execBar.rowWidget);
    m_statusSummaryLabel->setObjectName(QStringLiteral("TestsCoverageSummaryLabel"));
    m_statusSummaryLabel->setForegroundRole(QPalette::WindowText);
    m_statusSummaryLabel->setMinimumWidth(0);
    m_statusSummaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    m_btnToggleHistory = new QPushButton(IconProvider::inspector(), tr("History (0)"), execBar.rowWidget);
    m_btnToggleHistory->setObjectName(QStringLiteral("TestsHistoryToggleBtn"));
    m_btnToggleHistory->setCheckable(true);
    m_btnToggleHistory->setChecked(false);
    m_btnToggleHistory->setToolTip(tr("Show or hide the Execution History drawer"));
    styleToolbarButton(m_btnToggleHistory);

    execBar.rowLayout->addWidget(m_btnRunSelected);
    execBar.rowLayout->addWidget(makeToolbarSeparator(execBar.rowWidget));
    execBar.rowLayout->addWidget(lblBuild);
    execBar.rowLayout->addWidget(m_execBuildCombo);
    execBar.rowLayout->addWidget(m_btnAddBuild);
    execBar.rowLayout->addWidget(m_btnEditPlan);
    execBar.rowLayout->addWidget(makeToolbarSeparator(execBar.rowWidget));
    execBar.rowLayout->addWidget(m_statusProgressBar);
    execBar.rowLayout->addWidget(m_statusSummaryLabel, 1);
    execBar.rowLayout->addWidget(makeToolbarSeparator(execBar.rowWidget));
    execBar.rowLayout->addWidget(m_btnToggleHistory);
    finalizeModuleCommandBar(execBar);
    root->addWidget(execBar.container);

    auto* contentLay = new QVBoxLayout();
    contentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                   kModuleContentMargin, kModuleContentMargin);
    contentLay->setSpacing(6);
    contentLay->addWidget(m_filterBar);

    // 3. Main Vertical Splitter: Unified Library/Execution Table + Collapsible History Drawer (ZERO inner tabs!)
    m_mainSplitter = new QSplitter(Qt::Vertical, this);
    m_mainSplitter->setObjectName(QStringLiteral("TestsMainSplitter"));
    m_mainSplitter->setChildrenCollapsible(false);

    // Top: Unified Test Library & Execution Table (13 columns, 9 visible by default; Suites live in OutlineDock)
    auto* connTree = new ConnectedTreeWidget(m_mainSplitter);
    m_casesTree = connTree;
    m_casesTree->setObjectName(QStringLiteral("TestsSpecTree"));
    m_casesTree->setIndentation(16);
    m_casesTree->setRootIsDecorated(false);

    m_expandBar = createHierarchyExpandBar(connTree, 3, QStringLiteral("TestsExpandLevelBar"), this);
    m_expandBar->setVisible(false);
    m_expandBar->setEnabled(false);
    root->insertWidget(0, buildStandardModuleToolbar(this, {
        btnCreate,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        m_planFilterCombo,
        m_globalFilterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        nullptr,
        m_btnCols,
        nullptr,
        nullptr
    }));
    m_casesTree->setHeaderLabels({
        tr("ID"),            // 0
        tr("Title"),         // 1
        tr("Verified Reqs"), // 2
        tr("Last Result"),   // 3
        tr("Last Run"),      // 4
        tr("Priority"),      // 5
        tr("Status"),        // 6
        tr("Test Suite"),    // 7 (hidden by default)
        tr("Test Plans"),    // 8 (hidden by default)
        tr("Project"),       // 9 (hidden by default)
        tr("Level"),            // 10 (hidden by default)
        tr("Execution Method"), // 11
        tr("Tags")              // 12
    });
    registerWrappableView(QStringLiteral("tests"), m_casesTree, {3, 5, 6, 12});
    m_casesTree->setItemDelegateForColumn(3, new BeveledBadgeDelegate(BadgeMode::Status, m_casesTree));
    m_casesTree->setItemDelegateForColumn(5, new BeveledBadgeDelegate(BadgeMode::Priority, m_casesTree));
    m_casesTree->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, m_casesTree));
    m_casesTree->setItemDelegateForColumn(12, new TagPillDelegate(m_casesTree));
    connTree->setHierarchySettingsKey(QStringLiteral("tests/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    m_casesTree->setUniformRowHeights(AppSettings::testsWrappedColumns().isEmpty());
    applyWrappedColumns(m_casesTree, AppSettings::testsWrappedColumns(), {3, 5, 6, 12}, true);
    m_casesTree->setSortingEnabled(true);
    m_casesTree->setTextElideMode(Qt::ElideRight);
    configureInteractiveHeader(m_casesTree->header(), 48);
    m_casesTree->header()->setSortIndicatorShown(true);
    m_casesTree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    m_casesTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_casesCols = new ConfigurableColumnsHelper(
        m_casesTree->header(), QStringLiteral("tests_unified_tree_v8"), {7, 8, 9, 10}, m_casesTree);

    m_mainSplitter->addWidget(m_casesTree);

    // Bottom: Collapsible Contextual Execution History Drawer (hidden by default)
    m_historyPane = new QWidget(m_mainSplitter);
    m_historyPane->setObjectName(QStringLiteral("TestsHistoryPane"));
    auto* hLay = new QVBoxLayout(m_historyPane);
    hLay->setContentsMargins(0, 4, 0, 0);
    hLay->setSpacing(4);

    auto* hHeaderRow = new QHBoxLayout();
    hHeaderRow->setContentsMargins(0, 0, 0, 0);
    hHeaderRow->setSpacing(6);

    m_historyTitleLabel = new QLabel(tr("Execution History — All Cases (0)"), m_historyPane);
    m_historyTitleLabel->setFont(AppSettings::makeBoldFont(m_historyTitleLabel->font()));
    m_historyTitleLabel->setMinimumWidth(0);
    m_historyTitleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    m_historyAllCasesCheck = new QCheckBox(tr("All Cases"), m_historyPane);
    m_historyAllCasesCheck->setObjectName(QStringLiteral("TestsHistoryAllCasesCheck"));
    m_historyAllCasesCheck->setChecked(false);

    m_btnViewExecDetails = new QPushButton(tr("Details..."), m_historyPane);
    m_btnViewExecDetails->setObjectName(QStringLiteral("TestsViewExecDetailsBtn"));
    m_btnViewExecDetails->setEnabled(false);

    auto* btnHideHistory = new QPushButton(tr("Hide"), m_historyPane);
    btnHideHistory->setObjectName(QStringLiteral("TestsHideHistoryBtn"));

    hHeaderRow->addWidget(m_historyTitleLabel, 1);
    hHeaderRow->addWidget(m_historyAllCasesCheck);
    hHeaderRow->addWidget(m_btnViewExecDetails);
    hHeaderRow->addWidget(btnHideHistory);
    hLay->addLayout(hHeaderRow);

    m_historyTable = new QTableWidget(0, 10, m_historyPane);
    m_historyTable->setObjectName(QStringLiteral("TestsHistoryTable"));
    m_historyTable->setHorizontalHeaderLabels({
        tr("Execution ID"), tr("Test Case"), tr("Plan"), tr("Build"),
        tr("Unit / Serial"), tr("Tester"), tr("Result"), tr("Date"),
        tr("Evidence"), tr("Final Comment")
    });
    m_historyTable->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, m_historyTable));
    styleCompactTable(m_historyTable);
    m_historyTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_historyTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_historyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    configureInteractiveHeader(m_historyTable->horizontalHeader(), 40);
    m_historyTable->setContextMenuPolicy(Qt::CustomContextMenu);
    m_historyCols = new ConfigurableColumnsHelper(
        m_historyTable->horizontalHeader(), QStringLiteral("tests_history_table_v7"), {}, m_historyTable);
    hLay->addWidget(m_historyTable, 1);

    m_historyPane->setVisible(false);
    m_mainSplitter->addWidget(m_historyPane);
    m_mainSplitter->setStretchFactor(0, 3);
    m_mainSplitter->setStretchFactor(1, 1);
    bindPersistentSplitter(m_mainSplitter, QStringLiteral("tests_main"));
    contentLay->addWidget(m_mainSplitter, 1);
    root->addLayout(contentLay, 1);

    syncFilterFieldCombo();
    updateToolbarState();

    // Column helpers sync
    if (m_casesCols) {
        connect(m_casesCols, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
            syncFilterFieldCombo();
            rebuildCasesTree();
        });
    }
    if (m_historyCols) {
        connect(m_historyCols, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
            rebuildHistoryTable();
        });
    }

    // Toolbar connections
    connect(m_btnCols, &QPushButton::clicked, this, [this]() {
        if (m_casesCols) {
            m_casesCols->showColumnsMenuUnder(m_btnCols);
        }
    });
    connect(m_planFilterCombo, &QComboBox::currentIndexChanged, this, [this]() {
        m_activeSuiteFilterId.clear();
        rebuildExecBuildCombo();
        updateToolbarState();
        rebuildAllViews();
        emit planSelectionChanged(activePlanFilterId());
    });
    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &TestsView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setTestsFlatList(v);
        rebuildCasesTree();
    });
    connect(m_globalFilterEdit, &QLineEdit::textChanged, this, &TestsView::rebuildAllViews);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &TestsView::rebuildAllViews);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &TestsView::rebuildAllViews);

    // Control & Metrics Strip connections
    connect(m_execBuildCombo, &QComboBox::currentIndexChanged, this, [this]() {
        rebuildCasesTree();
        rebuildHistoryTable();
    });
    connect(m_btnAddBuild, &QPushButton::clicked, this, [this]() {
        promptQuickAddBuild();
    });
    connect(m_btnEditPlan, &QPushButton::clicked, this, [this]() {
        const QString pid = activePlanFilterId();
        if (!pid.isEmpty()) openPlanDialog(pid);
    });
    connect(m_btnRunSelected, &QPushButton::clicked, this, [this]() {
        if (!m_selectedCaseId.isEmpty()) {
            emit requestOpenTestRunner(m_selectedCaseId,
                                       activePlanFilterId(),
                                       activeBuildId(),
                                       currentExecutionQueueCaseIds());
        } else if (!m_selectedSuiteId.isEmpty()) {
            runSuiteFromOutline(m_selectedSuiteId);
        }
    });

    connect(m_btnToggleHistory, &QPushButton::toggled, this, [this](bool checked) {
        if (m_historyPane) {
            m_historyPane->setVisible(checked);
            if (checked && m_mainSplitter) {
                const auto sizes = m_mainSplitter->sizes();
                if (sizes.size() == 2 && sizes[1] < 60) {
                    m_mainSplitter->setSizes({440, 210});
                }
            }
        }
    });
    connect(btnHideHistory, &QPushButton::clicked, this, [this]() {
        if (m_btnToggleHistory) m_btnToggleHistory->setChecked(false);
    });

    // Unified Test Cases Tree wiring
    // Single-click ONLY selects the test case, enables ▶ Run Test, updates History (N) & contextual history — NEVER auto-enters runner!
    connect(m_casesTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) {
            m_selectedCaseId.clear();
            updateToolbarState();
            rebuildHistoryTable();
            return;
        }
        const QString prevSuiteId = m_selectedSuiteId;
        const QString id = cur->data(0, kRoleNodeId).toString();
        const bool isSuite = cur->data(0, kRoleIsSuite).toBool();
        if (isSuite) {
            m_selectedSuiteId = id;
            m_selectedCaseId.clear();
            updateToolbarState();
            rebuildHistoryTable();
            if (m_selectedSuiteId != prevSuiteId) {
                emit suiteSelectionChanged(m_selectedSuiteId);
            }
            if (!id.isEmpty()) emit artifactSelected(id);
        } else {
            m_selectedCaseId = id;
            if (const auto tc = m_ws ? m_ws->findTestCaseById(id) : std::nullopt) {
                m_selectedSuiteId = tc->suiteId;
            }
            updateToolbarState();
            rebuildHistoryTable();
            if (m_selectedSuiteId != prevSuiteId) {
                emit suiteSelectionChanged(m_selectedSuiteId);
            }
            if (!id.isEmpty()) emit artifactSelected(id);
        }
    });

    // Double-click opens Artifact Editor (consistent with Requirements, Tasks, FMEA)
    connect(m_casesTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item || item->data(0, kRoleIsSuite).toBool()) return;
        const QString id = item->data(0, kRoleNodeId).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });

    connect(m_casesTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = m_casesTree->itemAt(pos);
        auto makeAct = [](const QString& objName, const QString& text, const QIcon& icon,
                          std::function<void()> fn, bool enabled = true, bool sepAfter = false) {
            ExtraMenuAction ea;
            ea.objectName = objName;
            ea.text = text;
            ea.icon = icon;
            ea.triggered = std::move(fn);
            ea.enabled = enabled;
            ea.separatorAfter = sepAfter;
            return ea;
        };

        ArtifactMenuRequest req;
        req.ws = m_ws;
        req.parent = this;
        req.globalPos = m_casesTree->viewport()->mapToGlobal(pos);
        req.source = ArtifactMenuSource::TestsModule;
        if (m_casesCols) {
            req.onConfigureColumns = [this](const QPoint& gpos) { m_casesCols->showColumnsMenu(gpos); };
        }

        const QString nodeId = item ? item->data(0, kRoleNodeId).toString() : QString();
        const bool isSuite = item && item->data(0, kRoleIsSuite).toBool();

        if (item && !isSuite && !nodeId.isEmpty()) {
            req.artifactId = nodeId;
            req.onOpen = [this](const QString& artId) { emit requestOpenArtifactEditor(artId); };
            req.onRunTestCase = [this](const QString& artId) {
                emit requestOpenTestRunner(artId, activePlanFilterId(), activeBuildId(), currentExecutionQueueCaseIds());
            };
            req.onDelete = [this](const QString& artId) { deleteSuiteOrCase(artId, false); };
            req.onMutated = [this](const QString&) { refresh(); };

            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.showExecutionHistory"),
                tr("Show Execution History"),
                IconProvider::inspector(),
                [this, item]() {
                    m_casesTree->setCurrentItem(item);
                    if (m_btnToggleHistory) m_btnToggleHistory->setChecked(true);
                }));
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.reportDefect"),
                tr("Report Defect..."),
                IconProvider::workItemType(QStringLiteral("Defect")),
                [this, nodeId]() { reportDefectFromFailure(nodeId); }));
        } else if (isSuite && !nodeId.isEmpty()) {
            const QString suiteId = nodeId;
            const QStringList suiteCases = caseIdsInSuite(suiteId);
            req.artifactId = suiteId;
            req.showOpen = false;
            req.onDelete = [this](const QString& artId) { deleteSuiteOrCase(artId, true); };
            req.onMutated = [this](const QString&) { refresh(); };

            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.runSuite"),
                suiteCases.isEmpty() ? tr("Run Test Suite") : tr("Run Test Suite (%1)").arg(suiteCases.size()),
                IconProvider::testRun(),
                [this, suiteId]() { runSuiteFromOutline(suiteId); },
                !suiteCases.isEmpty(),
                true));
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.newTestCase"),
                tr("New Test Case..."),
                IconProvider::testCase(),
                [this, suiteId]() { promptNewTestCase(suiteId); }));
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.newChildSuite"),
                tr("New Child Test Suite..."),
                IconProvider::testSuite(),
                [this, suiteId]() { promptNewSuite(suiteId); }));
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.renameSuite"),
                tr("Rename Test Suite..."),
                IconProvider::editPage(),
                [this, suiteId]() { promptRenameSuite(suiteId); }));
        } else {
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.newTestCase"),
                tr("New Test Case..."),
                IconProvider::testCase(),
                [this]() { promptNewTestCase(m_activeSuiteFilterId); }));
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.newTestSuite"),
                tr("New Test Suite..."),
                IconProvider::testSuite(),
                [this]() { promptNewSuite(QString()); }));
        }

        ArtifactContextMenuEngine::execMenu(req);
    });

    // Contextual Execution History Drawer connections
    connect(m_historyAllCasesCheck, &QCheckBox::toggled, this, [this](bool) {
        rebuildHistoryTable();
    });
    auto updateHistorySelection = [this]() {
        const int row = m_historyTable->currentRow();
        const bool hasRow = (row >= 0 && m_historyTable->item(row, 0) != nullptr);
        m_btnViewExecDetails->setEnabled(hasRow);
        if (hasRow) {
            const QString execId = m_historyTable->item(row, 0)->text();
            if (!execId.isEmpty()) emit artifactSelected(execId);
        }
    };
    connect(m_historyTable, &QTableWidget::currentCellChanged, this,
            [updateHistorySelection](int, int, int, int) { updateHistorySelection(); });
    connect(m_historyTable, &QTableWidget::itemSelectionChanged, this, updateHistorySelection);
    auto openEvidencePicker = [this](QTableWidgetItem* it) {
        if (!it) return;
        const QStringList paths = it->data(Qt::UserRole).toStringList();
        const QStringList labels = it->data(Qt::UserRole + 1).toStringList();
        if (paths.isEmpty()) return;
        if (paths.size() == 1) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(paths.first()));
            return;
        }
        QMenu menu(this);
        for (int i = 0; i < paths.size(); ++i) {
            const QString lbl = (i < labels.size() && !labels[i].isEmpty())
                ? labels[i]
                : QFileInfo(paths[i]).fileName();
            const QString p = paths[i];
            menu.addAction(IconProvider::attachment(), lbl, this, [p]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(p));
            });
        }
        menu.addSeparator();
        menu.addAction(tr("Open All (%1)").arg(paths.size()), this, [paths]() {
            for (const QString& p : paths) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(p));
            }
        });
        menu.exec(QCursor::pos());
    };

    connect(m_historyTable, &QTableWidget::cellClicked, this, [this, openEvidencePicker](int row, int col) {
        if (row < 0 || !m_historyTable->item(row, 0)) return;
        const QString execId = m_historyTable->item(row, 0)->text();
        if (execId.isEmpty()) return;
        emit artifactSelected(execId);
        if (col == 0) {
            openExecutionDetailsDialog(execId);
        } else if (col == 8) {
            openEvidencePicker(m_historyTable->item(row, 8));
        }
    });
    connect(m_btnViewExecDetails, &QPushButton::clicked, this, [this]() {
        const int row = m_historyTable->currentRow();
        if (row < 0 || !m_historyTable->item(row, 0)) return;
        openExecutionDetailsDialog(m_historyTable->item(row, 0)->text());
    });
    connect(m_historyTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int col) {
        if (row < 0 || col == 0 || col == 8 || !m_historyTable->item(row, 0)) return;
        openExecutionDetailsDialog(m_historyTable->item(row, 0)->text());
    });
    connect(m_historyTable, &QTableWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int row = m_historyTable->rowAt(pos.y());
        ArtifactMenuRequest req;
        req.ws = m_ws;
        req.parent = this;
        req.globalPos = m_historyTable->viewport()->mapToGlobal(pos);
        req.source = ArtifactMenuSource::TestsModule;
        req.showDelete = false;
        if (m_historyCols) {
            req.onConfigureColumns = [this](const QPoint& gpos) { m_historyCols->showColumnsMenu(gpos); };
        }

        if (row >= 0 && m_historyTable->item(row, 0) && m_historyTable->item(row, 1)) {
            const QString execId = m_historyTable->item(row, 0)->text();
            const QString tcId = m_historyTable->item(row, 1)->data(Qt::UserRole).toString();
            req.artifactId = !tcId.isEmpty() ? tcId : execId;
            if (!tcId.isEmpty()) {
                req.onOpen = [this](const QString& artId) { emit requestOpenArtifactEditor(artId); };
                req.onRunTestCase = [this](const QString& artId) {
                    emit requestOpenTestRunner(artId, activePlanFilterId(), activeBuildId(), currentExecutionQueueCaseIds());
                };
            } else {
                req.onOpen = [this, execId](const QString&) { openExecutionDetailsDialog(execId); };
            }
            req.onMutated = [this](const QString&) { refresh(); };

            ExtraMenuAction detailsAct;
            detailsAct.objectName = QStringLiteral("ctx.viewExecutionDetails");
            detailsAct.text = tr("View Execution Details...");
            detailsAct.icon = IconProvider::inspector();
            detailsAct.triggered = [this, execId]() { openExecutionDetailsDialog(execId); };
            req.primaryActions.append(detailsAct);

            ExtraMenuAction defectAct;
            defectAct.objectName = QStringLiteral("ctx.reportDefect");
            defectAct.text = tr("Report Defect...");
            defectAct.icon = IconProvider::workItemType(QStringLiteral("Defect"));
            defectAct.enabled = !tcId.isEmpty();
            defectAct.triggered = [this, tcId]() { reportDefectFromFailure(tcId); };
            req.primaryActions.append(defectAct);
        }

        ArtifactContextMenuEngine::execMenu(req);
    });
}

// ---------------------------------------------------------------------------
// OutlineDock Bridge Slots
// ---------------------------------------------------------------------------
void TestsView::selectAllFromOutline() {
    m_activeSuiteFilterId.clear();
    if (m_planFilterCombo && m_planFilterCombo->currentIndex() != 0) {
        const QSignalBlocker b(m_planFilterCombo);
        m_planFilterCombo->setCurrentIndex(0);
    }
    rebuildExecBuildCombo();
    updateToolbarState();
    rebuildAllViews();
}

void TestsView::selectPlanFromOutline(const QString& planId) {
    m_activeSuiteFilterId.clear();
    if (m_planFilterCombo) {
        const int idx = planId.isEmpty() ? 0 : m_planFilterCombo->findData(planId);
        if (idx >= 0) {
            const QSignalBlocker b(m_planFilterCombo);
            m_planFilterCombo->setCurrentIndex(idx);
        }
    }
    rebuildExecBuildCombo();
    updateToolbarState();
    rebuildAllViews();
}

void TestsView::selectSuiteFromOutline(const QString& suiteId) {
    m_activeSuiteFilterId = suiteId;
    if (!suiteId.isEmpty()) {
        m_selectedSuiteId = suiteId;
    }
    if (m_planFilterCombo && m_planFilterCombo->currentIndex() != 0) {
        const QSignalBlocker b(m_planFilterCombo);
        m_planFilterCombo->setCurrentIndex(0);
    }
    rebuildExecBuildCombo();
    updateToolbarState();
    rebuildAllViews();
    if (!suiteId.isEmpty()) {
        emit artifactSelected(suiteId);
    }
}

void TestsView::promptNewPlanFromOutline() {
    promptNewPlan();
}

void TestsView::editPlanFromOutline(const QString& planId) {
    openPlanDialog(planId);
}

void TestsView::addBuildFromOutline(const QString& planId) {
    promptQuickAddBuild(planId);
}

void TestsView::deletePlanFromOutline(const QString& planId) {
    deletePlan(planId);
}

void TestsView::promptNewSuiteFromOutline(const QString& parentSuiteId) {
    promptNewSuite(parentSuiteId);
}

void TestsView::promptRenameSuiteFromOutline(const QString& suiteId) {
    promptRenameSuite(suiteId);
}

void TestsView::deleteSuiteFromOutline(const QString& suiteId) {
    deleteSuiteOrCase(suiteId, true);
}

void TestsView::promptNewTestCaseFromOutline(const QString& suiteId) {
    promptNewTestCase(suiteId);
}

void TestsView::runSuiteFromOutline(const QString& suiteId) {
    if (suiteId.isEmpty()) return;
    const QStringList suiteCases = caseIdsInSuite(suiteId);
    if (suiteCases.isEmpty()) return;
    emit requestOpenTestRunner(suiteCases.first(), activePlanFilterId(), activeBuildId(), suiteCases);
}

void TestsView::runPlanFromOutline(const QString& planId) {
    if (planId.isEmpty()) return;
    selectPlanFromOutline(planId);
    QStringList planCases;
    for (const auto& p : m_plans) {
        if (p.id == planId) {
            planCases = p.testCaseIds;
            break;
        }
    }
    if (planCases.isEmpty()) return;
    emit requestOpenTestRunner(planCases.first(), planId, activeBuildId(), planCases);
}

// ---------------------------------------------------------------------------
// Toolbar, Filter Combo & Smart Metrics State
// ---------------------------------------------------------------------------
void TestsView::updateToolbarState() {
    const bool hasPlan = !activePlanFilterId().isEmpty();
    if (m_actNewBuild)    m_actNewBuild->setEnabled(hasPlan);
    if (m_btnAddBuild)    m_btnAddBuild->setEnabled(hasPlan);
    if (m_btnEditPlan)    m_btnEditPlan->setEnabled(hasPlan);
    if (m_btnCols)        m_btnCols->setEnabled(true);
    if (m_expandBar) {
        m_expandBar->setVisible(false);
        m_expandBar->setEnabled(false);
    }
    if (m_btnRunSelected) {
        if (!m_selectedCaseId.isEmpty()) {
            m_btnRunSelected->setText(tr("Run Test"));
            m_btnRunSelected->setEnabled(true);
        } else if (!m_selectedSuiteId.isEmpty()) {
            const int cnt = caseIdsInSuite(m_selectedSuiteId).size();
            m_btnRunSelected->setText(cnt > 0 ? tr("Run Suite (%1)").arg(cnt) : tr("Run Suite"));
            m_btnRunSelected->setEnabled(cnt > 0);
        } else {
            m_btnRunSelected->setText(tr("Run Test"));
            m_btnRunSelected->setEnabled(false);
        }
    }
}

void TestsView::updateStatusMetrics() {
    if (!m_statusProgressBar || !m_statusSummaryLabel) return;
    const bool hasPlan = !activePlanFilterId().isEmpty();
    if (!hasPlan) {
        m_statusProgressBar->setFormat(tr("%p% Covered"));
        m_statusProgressBar->setRange(0, qMax(1, m_totalReqs));
        m_statusProgressBar->setValue(m_totalReqs > 0 ? m_coveredReqs : 0);
        m_statusSummaryLabel->setText(
            tr("Reqs: %1/%2 covered · Pass: %3 · Fail: %4 · Blocked: %5")
                .arg(m_coveredReqs)
                .arg(m_totalReqs)
                .arg(m_visibleCasesPassed)
                .arg(m_visibleCasesFailed)
                .arg(m_visibleCasesBlocked));
    } else {
        const int notRun = qMax(0, m_visibleCasesTotal - m_visibleCasesPassed - m_visibleCasesFailed - m_visibleCasesBlocked);
        m_statusProgressBar->setFormat(tr("%p% Passed"));
        m_statusProgressBar->setRange(0, qMax(1, m_visibleCasesTotal));
        m_statusProgressBar->setValue(m_visibleCasesPassed);
        m_statusSummaryLabel->setText(
            tr("Pass: %1 · Fail: %2 · Blocked: %3 · Not Run: %4")
                .arg(m_visibleCasesPassed)
                .arg(m_visibleCasesFailed)
                .arg(m_visibleCasesBlocked)
                .arg(notRun));
    }
}

void TestsView::syncFilterFieldCombo() {
    if (!m_filterFieldCombo) return;
    QHeaderView* header = m_casesTree ? m_casesTree->header() : nullptr;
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

// ---------------------------------------------------------------------------
// Data Loading, Refresh & Shared Helpers
// ---------------------------------------------------------------------------
void TestsView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    m_activeSuiteFilterId.clear();
    refresh();
}

void TestsView::setIncludeSubprojects(bool include) {
    if (!m_includeSubsCheck || m_includeSubsCheck->isChecked() == include) return;
    m_includeSubsCheck->setChecked(include);
}

void TestsView::setGlobalScopeManaged(bool managed) {
    if (m_includeSubsCheck) {
        m_includeSubsCheck->setVisible(!managed);
    }
}

void TestsView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void TestsView::selectArtifact(const QString& id) {
    if (id.isEmpty()) return;

    // 1. TestPlan -> select via Outline bridge & notify OutlineDock
    for (const auto& p : m_plans) {
        if (p.id == id) {
            selectPlanFromOutline(id);
            emit planSelectionChanged(id);
            return;
        }
    }

    // 1b. TestSuite -> filter by suite & sync OutlineDock (Suites live in OutlineDock)
    for (const auto& s : m_suites) {
        if (s.id == id) {
            selectSuiteFromOutline(id);
            emit suiteSelectionChanged(id);
            return;
        }
    }

    // 1c. TestBuild -> select the first TestPlan containing this build and pick the build in combo
    if (m_ws && m_ws->findTestBuildById(id).has_value()) {
        for (const auto& p : m_plans) {
            if (p.buildIds.contains(id)) {
                selectPlanFromOutline(p.id);
                emit planSelectionChanged(p.id);
                if (m_execBuildCombo) {
                    const int bIdx = m_execBuildCombo->findData(id);
                    if (bIdx >= 0) m_execBuildCombo->setCurrentIndex(bIdx);
                }
                return;
            }
        }
        return;
    }

    // 2. TestExecution -> open History drawer, select its test case in m_casesTree, highlight execution row
    for (const auto& ex : m_execs) {
        if (ex.id == id) {
            m_activeSuiteFilterId.clear();
            if (!ex.testPlanId.isEmpty() && activePlanFilterId() != ex.testPlanId) {
                const int idx = m_planFilterCombo->findData(ex.testPlanId);
                if (idx >= 0) m_planFilterCombo->setCurrentIndex(idx);
            } else if (ex.testPlanId.isEmpty() && !activePlanFilterId().isEmpty()) {
                m_planFilterCombo->setCurrentIndex(0);
            }
            if (m_btnToggleHistory) {
                m_btnToggleHistory->setChecked(true);
            }
            if (!ex.testCaseId.isEmpty()) {
                m_selectedCaseId = ex.testCaseId;
                updateToolbarState();
                auto findCaseItem = [&](const auto& self, QTreeWidgetItem* p) -> QTreeWidgetItem* {
                    if (p->data(0, kRoleNodeId).toString() == ex.testCaseId && !p->data(0, kRoleIsSuite).toBool()) return p;
                    for (int i = 0; i < p->childCount(); ++i) {
                        if (auto* r = self(self, p->child(i))) return r;
                    }
                    return nullptr;
                };
                for (int i = 0; i < m_casesTree->topLevelItemCount(); ++i) {
                    if (auto* found = findCaseItem(findCaseItem, m_casesTree->topLevelItem(i))) {
                        const QSignalBlocker b(m_casesTree);
                        for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
                            p->setExpanded(true);
                        }
                        m_casesTree->setCurrentItem(found);
                        m_casesTree->scrollToItem(found, QAbstractItemView::PositionAtCenter);
                        break;
                    }
                }
                rebuildHistoryTable();
            }
            auto selectExecRow = [&]() -> bool {
                for (int r = 0; r < m_historyTable->rowCount(); ++r) {
                    if (m_historyTable->item(r, 0) && m_historyTable->item(r, 0)->text() == id) {
                        m_historyTable->setCurrentCell(r, 0);
                        m_historyTable->scrollToItem(m_historyTable->item(r, 0), QAbstractItemView::PositionAtCenter);
                        return true;
                    }
                }
                return false;
            };
            if (!selectExecRow() && m_historyAllCasesCheck && !m_historyAllCasesCheck->isChecked()) {
                m_historyAllCasesCheck->setChecked(true);
                selectExecRow();
            }
            return;
        }
    }

    // 3. TestCase / TestSuite -> clear filters if needed, select in m_casesTree
    auto findInTree = [&](const auto& self, QTreeWidgetItem* p) -> QTreeWidgetItem* {
        if (p->data(0, kRoleNodeId).toString() == id) return p;
        for (int i = 0; i < p->childCount(); ++i) {
            if (auto* r = self(self, p->child(i))) return r;
        }
        return nullptr;
    };
    auto trySelect = [&]() -> bool {
        for (int i = 0; i < m_casesTree->topLevelItemCount(); ++i) {
            if (auto* found = findInTree(findInTree, m_casesTree->topLevelItem(i))) {
                for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
                    p->setExpanded(true);
                }
                m_casesTree->setCurrentItem(found);
                m_casesTree->scrollToItem(found, QAbstractItemView::PositionAtCenter);
                m_casesTree->setFocus();
                return true;
            }
        }
        return false;
    };
    if (!trySelect()) {
        bool changed = false;
        if (!m_activeSuiteFilterId.isEmpty()) {
            m_activeSuiteFilterId.clear();
            changed = true;
        }
        if (m_planFilterCombo && m_planFilterCombo->currentIndex() != 0) {
            const QSignalBlocker b(m_planFilterCombo);
            m_planFilterCombo->setCurrentIndex(0);
            changed = true;
        }
        if (m_globalFilterEdit && !m_globalFilterEdit->text().isEmpty()) {
            const QSignalBlocker b(m_globalFilterEdit);
            m_globalFilterEdit->clear();
            changed = true;
        }
        if (m_filterBar && m_filterBar->hasActiveFilters()) {
            const QSignalBlocker b(m_filterBar);
            m_filterBar->clearFilters();
            changed = true;
        }
        if (changed) {
            rebuildExecBuildCombo();
            updateToolbarState();
            rebuildAllViews();
            emit planSelectionChanged(activePlanFilterId());
            trySelect();
        }
    }
}

void TestsView::refresh() {
    m_refreshPending = false;
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::testsFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_suites = m_ws->collectTestSuites(m_projectPath, incSubs);
    m_cases  = m_ws->collectTestCases(m_projectPath, incSubs);
    m_plans  = m_ws->collectTestPlans(m_projectPath, incSubs);
    m_execs  = m_ws->collectTestExecutions(m_projectPath, incSubs);

    if (!m_activeSuiteFilterId.isEmpty()) {
        const bool exists = std::any_of(m_suites.cbegin(), m_suites.cend(), [&](const TestSuite& s) {
            return s.id == m_activeSuiteFilterId;
        });
        if (!exists) m_activeSuiteFilterId.clear();
    }

    rebuildPlanFilterCombo();
    rebuildExecBuildCombo();
    updateToolbarState();

    if (m_filterBar) {
        const auto verifiedByCase = collectVerifiedReqsByCase();
        QMap<QString, QStringList> suggestions;
        for (const auto& tc : m_cases) {
            suggestions[QStringLiteral("id")].append(tc.id);
            suggestions[QStringLiteral("title")].append(tc.title);
            suggestions[QStringLiteral("discipline")].append(tc.discipline);
            suggestions[QStringLiteral("owner")].append(tc.owner);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(tc.projectPath));
            const QStringList vReqs = verifiedByCase.value(tc.id);
            for (const QString& reqId : vReqs) {
                suggestions[QStringLiteral("verifiedReqs")].append(reqId);
            }
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_filterBar->setAllFieldSuggestions(suggestions);
    }
    rebuildAllViews();
}

void TestsView::rebuildPlanFilterCombo() {
    const QString prevPlan = activePlanFilterId();
    QSignalBlocker blocker(m_planFilterCombo);
    m_planFilterCombo->clear();
    m_planFilterCombo->addItem(tr("All Test Plans"), QString());
    int restoreIdx = 0;
    for (int i = 0; i < m_plans.size(); ++i) {
        m_planFilterCombo->addItem(
            QStringLiteral("%1 — %2").arg(m_plans[i].id, m_plans[i].title),
            m_plans[i].id);
        if (m_plans[i].id == prevPlan) restoreIdx = i + 1;
    }
    m_planFilterCombo->setCurrentIndex(restoreIdx);
}

void TestsView::rebuildExecBuildCombo() {
    if (!m_execBuildCombo) return;
    const QString prevBuild = m_execBuildCombo->currentData().toString();
    const QString planId = activePlanFilterId();
    QSignalBlocker blocker(m_execBuildCombo);
    m_execBuildCombo->clear();

    bool hasPlan = false;
    if (!planId.isEmpty()) {
        for (const auto& p : m_plans) {
            if (p.id == planId) {
                hasPlan = true;
                for (const QString& bid : p.buildIds) {
                    if (const auto bOpt = m_ws ? m_ws->findTestBuildById(bid) : std::nullopt) {
                        const QString label = bOpt->name.isEmpty()
                            ? bOpt->id
                            : QStringLiteral("%1 (%2)").arg(bOpt->name, bOpt->id);
                        m_execBuildCombo->addItem(label, bOpt->id);
                    } else {
                        m_execBuildCombo->addItem(bid, bid);
                    }
                }
                break;
            }
        }
    }
    if (m_execBuildCombo->count() == 0) {
        m_execBuildCombo->addItem(tr("Default"), QStringLiteral("DEFAULT"));
    }
    const int restoreIdx = m_execBuildCombo->findData(prevBuild);
    if (restoreIdx >= 0) m_execBuildCombo->setCurrentIndex(restoreIdx);
    if (m_btnAddBuild) m_btnAddBuild->setEnabled(hasPlan);
    if (m_btnEditPlan) m_btnEditPlan->setEnabled(hasPlan);
    if (m_actNewBuild) m_actNewBuild->setEnabled(hasPlan);
}

void TestsView::rebuildAllViews() {
    rebuildCoverageMetrics();
    rebuildCasesTree();
    rebuildHistoryTable();
}

QString TestsView::activePlanFilterId() const {
    return m_planFilterCombo ? m_planFilterCombo->currentData().toString() : QString();
}

QString TestsView::activeBuildId() const {
    return m_execBuildCombo ? m_execBuildCombo->currentData().toString() : QString();
}

QStringList TestsView::currentExecutionQueueCaseIds() const {
    QStringList ids;
    if (m_casesTree) {
        auto walk = [&](const auto& self, QTreeWidgetItem* item) -> void {
            if (!item) return;
            if (!item->data(0, kRoleIsSuite).toBool()) {
                const QString id = item->data(0, kRoleNodeId).toString();
                if (!id.isEmpty()) ids.append(id);
            }
            for (int i = 0; i < item->childCount(); ++i) {
                self(self, item->child(i));
            }
        };
        for (int i = 0; i < m_casesTree->topLevelItemCount(); ++i) {
            walk(walk, m_casesTree->topLevelItem(i));
        }
    }
    return ids;
}

QStringList TestsView::caseIdsInSuite(const QString& suiteId) const {
    if (suiteId.isEmpty()) return {};
    QMap<QString, QStringList> childrenOf;
    for (const auto& s : m_suites) {
        if (!s.parentSuiteId.isEmpty() && s.parentSuiteId != s.id) {
            childrenOf[s.parentSuiteId].append(s.id);
        }
    }
    QSet<QString> targetSuites;
    QStringList queue{suiteId};
    while (!queue.isEmpty()) {
        const QString cur = queue.takeFirst();
        if (targetSuites.contains(cur)) continue;
        targetSuites.insert(cur);
        for (const QString& ch : childrenOf.value(cur)) {
            if (!targetSuites.contains(ch)) queue.append(ch);
        }
    }
    const QString planId = activePlanFilterId();
    const QSet<QString> planAllowed = allowedCaseIdsForPlan(planId);
    QStringList result;
    for (const auto& tc : m_cases) {
        if (!targetSuites.contains(tc.suiteId)) continue;
        if (!planId.isEmpty() && !planAllowed.contains(tc.id)) continue;
        result.append(tc.id);
    }
    return result;
}

QSet<QString> TestsView::allowedCaseIdsForPlan(const QString& planId) const {
    QSet<QString> allowed;
    if (planId.isEmpty()) return allowed;
    for (const auto& p : m_plans) {
        if (p.id == planId) {
            allowed = QSet<QString>(p.testCaseIds.begin(), p.testCaseIds.end());
            break;
        }
    }
    return allowed;
}

QSet<QString> TestsView::allowedSuiteIdsForFilter() const {
    QSet<QString> allowed;
    if (m_activeSuiteFilterId.isEmpty()) return allowed;

    QMap<QString, QStringList> childrenOf;
    for (const auto& s : m_suites) {
        if (!s.parentSuiteId.isEmpty() && s.parentSuiteId != s.id) {
            childrenOf[s.parentSuiteId].append(s.id);
        }
    }
    QStringList queue{m_activeSuiteFilterId};
    while (!queue.isEmpty()) {
        const QString cur = queue.takeFirst();
        if (allowed.contains(cur)) continue;
        allowed.insert(cur);
        for (const QString& ch : childrenOf.value(cur)) {
            if (!allowed.contains(ch)) queue.append(ch);
        }
    }
    return allowed;
}

QPair<QString, QString> TestsView::latestExecutionForCase(const QString& tcId,
                                                          const QString& planId,
                                                          const QString& buildId) const {
    QString latestStatus = QStringLiteral("NotRun");
    QString latestTs;
    for (const auto& ex : m_execs) {
        if (ex.testCaseId != tcId) continue;
        if (!planId.isEmpty() && ex.testPlanId != planId) continue;
        if (!buildId.isEmpty() && buildId != QLatin1String("DEFAULT") && ex.buildId != buildId) continue;
        if (ex.executedAt >= latestTs) {
            latestTs = ex.executedAt;
            latestStatus = ex.overallStatus;
        }
    }
    return {latestStatus, latestTs};
}

QString TestsView::latestResultForCase(const QString& tcId, const QString& planId, const QString& buildId) const {
    return latestExecutionForCase(tcId, planId, buildId).first;
}

QMap<QString, QStringList> TestsView::collectVerifiedReqsByCase() const {
    QMap<QString, QSet<QString>> reqSets;
    if (m_ws && m_ws->isOpen()) {
        for (const auto& lk : m_ws->allLinks()) {
            if (lk.relation == QLatin1String("verifies") &&
                lk.sourceType == ArtifactType::TestCase &&
                lk.targetType == ArtifactType::Requirement) {
                reqSets[lk.sourceId].insert(lk.targetId);
            } else if (lk.relation == QLatin1String("verified_by") &&
                       lk.sourceType == ArtifactType::Requirement &&
                       lk.targetType == ArtifactType::TestCase) {
                reqSets[lk.targetId].insert(lk.sourceId);
            }
        }
    }
    QMap<QString, QStringList> out;
    for (auto it = reqSets.cbegin(); it != reqSets.cend(); ++it) {
        QStringList ids(it.value().cbegin(), it.value().cend());
        ids.sort();
        out.insert(it.key(), ids);
    }
    return out;
}

bool TestsView::matchesCustomFilter(const TestCase& tc,
                                    const QString& resultStatus,
                                    const QString& verifiedReqsText,
                                    const QSet<QString>& suspectIds,
                                    const AutoTagConfig& tagCfg,
                                    const LinkTagSummary& linkSummary) const {
    if (!m_filterBar || !m_filterBar->hasActiveFilters()) return true;
    const QString projLabel = m_ws ? m_ws->projectDisplayLabel(tc.projectPath) : tc.projectPath;
    const auto autoTags = AutoTagEngine::evaluateTestCase(
        tc, tagCfg, linkSummary.linkedIds.contains(tc.id), linkSummary.suspectIds.contains(tc.id));
    const QString tagsText = AutoTagEngine::toFilterText(AutoTagEngine::mergeTags(tc.tags, autoTags));
    return m_filterBar->matches([&](const QString& key) -> QString {
        if (key == QLatin1String("id"))           return tc.id;
        if (key == QLatin1String("title"))        return tc.title;
        if (key == QLatin1String("verifiedReqs")) return verifiedReqsText;
        if (key == QLatin1String("result"))       return resultStatus;
        if (key == QLatin1String("priority"))      return tc.importance;
        if (key == QLatin1String("executionType")) return tc.executionType;
        if (key == QLatin1String("testLevel"))     return tc.testLevel;
        if (key == QLatin1String("testType"))      return tc.executionType;
        if (key == QLatin1String("discipline"))    return tc.discipline;
        if (key == QLatin1String("owner"))        return tc.owner;
        if (key == QLatin1String("project"))      return projLabel;
        if (key == QLatin1String("tags"))         return tagsText;
        if (key == QLatin1String("hasSuspect"))   return suspectIds.contains(tc.id) ? QStringLiteral("true") : QStringLiteral("false");
        return {};
    });
}

// ---------------------------------------------------------------------------
// Coverage Metrics
// ---------------------------------------------------------------------------
void TestsView::rebuildCoverageMetrics() {
    m_totalReqs = 0;
    m_coveredReqs = 0;

    if (!m_ws || !m_ws->isOpen()) {
        updateStatusMetrics();
        return;
    }

    const bool incSubs = m_includeSubsCheck ? m_includeSubsCheck->isChecked() : true;
    const auto reqs = m_ws->collectRequirements(m_projectPath, incSubs);

    for (const auto& r : reqs) {
        if (r.itemKind == QLatin1String("Heading")) continue;
        ++m_totalReqs;
        if (m_ws->index().hasTestCoverage(r.id)) {
            ++m_coveredReqs;
        }
    }

    updateStatusMetrics();
}

// ---------------------------------------------------------------------------
// Unified Test Library & Execution Table (13 columns; Suites live in OutlineDock)
// ---------------------------------------------------------------------------
void TestsView::rebuildCasesTree() {
    const bool wasSorting = m_casesTree->isSortingEnabled();
    m_casesTree->setSortingEnabled(false);
    {
        const QSignalBlocker b(m_casesTree);
        m_casesTree->clear();
    }

    m_visibleCasesTotal = 0;
    m_visibleCasesPassed = 0;
    m_visibleCasesFailed = 0;
    m_visibleCasesBlocked = 0;

    if (!m_ws || !m_ws->isOpen()) {
        m_casesTree->setSortingEnabled(wasSorting);
        updateStatusMetrics();
        return;
    }

    const QString planId = activePlanFilterId();
    const QString buildId = activeBuildId();
    const QSet<QString> planAllowed = allowedCaseIdsForPlan(planId);
    const QSet<QString> suiteAllowed = allowedSuiteIdsForFilter();
    const bool hasSuiteFilter = !m_activeSuiteFilterId.isEmpty();

    const QString q = m_globalFilterEdit->text().trimmed().toLower();
    const int colIdx = m_filterFieldCombo ? m_filterFieldCombo->currentData().toInt() : -1;
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    const auto verifiedReqsByCase = collectVerifiedReqsByCase();

    auto badgesForCase = [&](const TestCase& tc) -> QList<TagBadge> {
        const auto autoTags = AutoTagEngine::evaluateTestCase(
            tc, tagCfg, linkSummary.linkedIds.contains(tc.id), linkSummary.suspectIds.contains(tc.id));
        return AutoTagEngine::mergeTags(tc.tags, autoTags);
    };
    m_casesTree->setRootIsDecorated(false);
    m_casesTree->setUniformRowHeights(AppSettings::testsWrappedColumns().isEmpty());

    QSet<QString> suspectIds;
    if (useCustomFilter) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    QMap<QString, QStringList> plansByCase;
    for (const auto& p : m_plans) {
        for (const QString& tcId : p.testCaseIds) {
            plansByCase[tcId].append(p.id);
        }
    }

    QMap<QString, TestSuite> suiteById;
    for (const auto& s : m_suites) suiteById.insert(s.id, s);

    auto suiteLabelFor = [&](const QString& suiteId) -> QString {
        if (suiteId.isEmpty()) return QStringLiteral("—");
        const auto it = suiteById.constFind(suiteId);
        if (it == suiteById.constEnd()) return suiteId;
        const QString t = it.value().title.trimmed();
        return t.isEmpty() ? it.value().id : t;
    };

    QList<TestCase> matchedCases;
    for (const auto& tc : m_cases) {
        if (!planId.isEmpty() && !planAllowed.contains(tc.id)) continue;
        if (hasSuiteFilter && !suiteAllowed.contains(tc.suiteId)) continue;

        const auto [lastRes, lastTs] = latestExecutionForCase(tc.id, planId, buildId);
        const QString lastRunDate = lastTs.isEmpty() ? QStringLiteral("—") : lastTs.left(10);
        const QString verifiedStr = verifiedReqsByCase.value(tc.id).join(QStringLiteral(", "));
        const QString suiteStr = suiteLabelFor(tc.suiteId);
        const QString projLabel = m_ws->projectDisplayLabel(tc.projectPath);
        const QString statusSteps = AppSettings::testsShowStepCount()
            ? QStringLiteral("%1 (%2)").arg(tc.status).arg(tc.steps.size())
            : tc.status;
        const QString plansStr = plansByCase.value(tc.id).join(QStringLiteral(", "));
        const QString typeStr = tc.executionType.trimmed().isEmpty() ? tr("Test Case") : tc.executionType;

        if (!q.isEmpty()) {
            auto colText = [&](int col) -> QString {
                switch (col) {
                case 0:  return tc.id;
                case 1:  return tc.title;
                case 2:  return verifiedStr;
                case 3:  return lastRes;
                case 4:  return lastRunDate;
                case 5:  return tc.importance;
                case 6:  return statusSteps;
                case 7:  return suiteStr;
                case 8:  return plansStr;
                case 9:  return projLabel;
                case 10: return tc.testLevel;
                case 11: return typeStr;
                case 12: return AutoTagEngine::toPlainText(badgesForCase(tc));
                default: return {};
                }
            };
            bool match = false;
            if (colIdx >= 0) {
                match = colText(colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_casesTree->columnCount(); ++c) {
                    if (m_casesTree->isColumnHidden(c)) continue;
                    if (colText(c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (!matchesCustomFilter(tc, lastRes, verifiedStr, suspectIds, tagCfg, linkSummary)) continue;

        ++m_visibleCasesTotal;
        if (lastRes == QLatin1String("Pass")) ++m_visibleCasesPassed;
        else if (lastRes == QLatin1String("Fail")) ++m_visibleCasesFailed;
        else if (lastRes == QLatin1String("Blocked")) ++m_visibleCasesBlocked;

        matchedCases.append(tc);
    }

    const bool showTitleIcons = AppSettings::showTitleIcons();
    QTreeWidgetItem* activeCaseItem = nullptr;
    for (const auto& tc : matchedCases) {
        const auto [lastRes, lastTs] = latestExecutionForCase(tc.id, planId, buildId);
        const QString lastRunDate = lastTs.isEmpty() ? QStringLiteral("—") : lastTs.left(10);
        const QString verifiedStr = verifiedReqsByCase.value(tc.id).join(QStringLiteral(", "));
        const QString suiteStr = suiteLabelFor(tc.suiteId);
        const QString projLabel = m_ws->projectDisplayLabel(tc.projectPath);
        const QString statusSteps = AppSettings::testsShowStepCount()
            ? QStringLiteral("%1 (%2)").arg(tc.status).arg(tc.steps.size())
            : tc.status;
        const QString plansStr = plansByCase.value(tc.id).join(QStringLiteral(", "));
        const QString typeStr = tc.executionType.trimmed().isEmpty() ? tr("Test Case") : tc.executionType;

        auto* item = new SortableTreeWidgetItem();
        item->setText(0, tc.id);
        item->setText(1, tc.title);
        if (showTitleIcons) {
            item->setIcon(1, IconProvider::testCase());
        }
        item->setText(2, verifiedStr.isEmpty() ? QStringLiteral("—") : verifiedStr);
        item->setText(3, lastRes);
        item->setIcon(3, IconProvider::testResult(lastRes));
        item->setText(4, lastRunDate);
        item->setData(4, kSortKeyRole, lastTs);
        item->setText(5, tc.importance);
        item->setText(6, statusSteps);
        item->setText(7, suiteStr);
        item->setText(8, plansStr.isEmpty() ? QStringLiteral("—") : plansStr);
        item->setText(9, projLabel);
        item->setText(10, tc.testLevel);
        item->setText(11, typeStr);
        item->setIcon(11, IconProvider::testCase());
        const QList<TagBadge> badges = badgesForCase(tc);
        TagPillDelegate::setBadges(item, 12, badges);
        if (AppSettings::highlightAutoTagText()) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(badges, m_casesTree->palette())) {
                const QBrush tagBrush(*tagColor);
                item->setForeground(0, tagBrush);
                item->setForeground(1, tagBrush);
            }
        }

        const QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, tc.id);
        item->setToolTip(0, tip);
        item->setToolTip(1, tip);
        if (!verifiedStr.isEmpty()) item->setToolTip(2, verifiedStr);
        item->setData(0, kRoleNodeId, tc.id);
        item->setData(0, kRoleIsSuite, false);

        m_casesTree->addTopLevelItem(item);

        if (!m_selectedCaseId.isEmpty() && tc.id == m_selectedCaseId) {
            activeCaseItem = item;
        }
    }

    m_casesTree->setSortingEnabled(wasSorting);
    if (m_casesCols && m_casesCols->hasSavedWidths()) {
        m_casesCols->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTreeColumns(m_casesTree, 1, 240);
        };
        if (m_casesCols) m_casesCols->runWithoutSaving(doFit);
        else doFit();
    }
    applyWrappedColumns(m_casesTree, AppSettings::testsWrappedColumns(), {3, 5, 6, 12}, true);

    if (activeCaseItem) {
        const QSignalBlocker b(m_casesTree);
        m_casesTree->setCurrentItem(activeCaseItem);
    } else {
        m_selectedCaseId.clear();
    }
    updateToolbarState();
    updateStatusMetrics();
}

// ---------------------------------------------------------------------------
// Suite & Test Case CRUD
// ---------------------------------------------------------------------------
void TestsView::promptNewSuite(const QString& parentSuiteId) {
    if (!m_ws || !m_ws->isOpen()) return;
    bool ok = false;
    const QString title = QInputDialog::getText(
        this,
        parentSuiteId.isEmpty() ? tr("New Test Suite") : tr("New Child Test Suite"),
        tr("Suite title:"),
        QLineEdit::Normal, {}, &ok);
    if (!ok || title.trimmed().isEmpty()) return;

    TestSuite s;
    const QString prefix = projectPrefixFor(m_ws, m_projectPath);
    s.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("TSUITE"), QStringLiteral("tests/suites"));
    s.parentSuiteId = parentSuiteId;
    s.title = title.trimmed();
    m_ws->saveTestSuite(m_projectPath, s);
    refresh();
    emit testStructureChanged();
}

void TestsView::promptRenameSuite(const QString& suiteId) {
    if (!m_ws || suiteId.isEmpty()) return;
    for (auto s : m_suites) {
        if (s.id != suiteId) continue;
        bool ok = false;
        const QString title = QInputDialog::getText(
            this, tr("Rename Test Suite"), tr("Suite title:"), QLineEdit::Normal, s.title, &ok);
        if (!ok || title.trimmed().isEmpty()) return;
        s.title = title.trimmed();
        m_ws->saveTestSuite(s.projectPath, s);
        refresh();
        emit testStructureChanged();
        return;
    }
}

void TestsView::promptNewTestCase(const QString& suiteIdOverride) {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Test Case"));
    dlg.resize(520, 320);
    auto* form = new QFormLayout(&dlg);

    auto* suiteCombo = new QComboBox(&dlg);
    suiteCombo->addItem(tr("(Root / No Suite)"), QString());
    for (const auto& s : m_ws->collectTestSuites(QString(), true)) {
        suiteCombo->addItem(QStringLiteral("%1 — %2").arg(s.id, s.title), s.id);
    }
    const QString defSuite = suiteIdOverride.isEmpty() ? m_selectedSuiteId : suiteIdOverride;
    const int sIdx = suiteCombo->findData(defSuite);
    if (sIdx >= 0) suiteCombo->setCurrentIndex(sIdx);

    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(tr("e.g., Verify Contactor Opening Time Under Overtemperature"));

    auto* levelCombo = new QComboBox(&dlg);
    for (const QString& code : testLevels()) {
        levelCombo->addItem(testLevelDisplayName(code), code);
    }
    const int sysLvlIdx = levelCombo->findData(QStringLiteral("System"));
    if (sysLvlIdx >= 0) levelCombo->setCurrentIndex(sysLvlIdx);

    auto* levelHintLbl = new QLabel(testLevelShortDescription(levelCombo->currentData().toString()), &dlg);
    levelHintLbl->setWordWrap(true);
    levelHintLbl->setForegroundRole(QPalette::PlaceholderText);
    connect(levelCombo, &QComboBox::currentIndexChanged, &dlg, [levelCombo, levelHintLbl]() {
        levelHintLbl->setText(testLevelShortDescription(levelCombo->currentData().toString()));
    });

    auto* execCombo = new QComboBox(&dlg);
    for (const QString& code : testExecutionTypes()) {
        execCombo->addItem(testExecutionTypeDisplayName(code), code);
    }

    auto* hintLbl = new QLabel(&dlg);
    hintLbl->setWordWrap(true);
    hintLbl->setForegroundRole(QPalette::PlaceholderText);

    auto* execDetailEdit = new QLineEdit(&dlg);
    QString activeDetailKey;

    form->addRow(tr("Test Suite:"), suiteCombo);
    form->addRow(tr("Title *:"), titleEdit);
    form->addRow(tr("Verification Level *:"), levelCombo);
    form->addRow(QString(), levelHintLbl);
    form->addRow(tr("Execution Method *:"), execCombo);
    form->addRow(QString(), hintLbl);
    form->addRow(tr("Execution Detail:"), execDetailEdit);

    auto adaptExec = [&]() {
        const QString et = execCombo->currentData().toString();
        hintLbl->setText(testExecutionTypeShortDescription(et));
        const auto defs = testCaseExecutionFields(et);
        if (!defs.isEmpty()) {
            activeDetailKey = defs.first().key;
            if (auto* l = qobject_cast<QLabel*>(form->labelForField(execDetailEdit))) {
                l->setText(defs.first().label);
            }
            execDetailEdit->setPlaceholderText(defs.first().placeholder);
            form->setRowVisible(execDetailEdit, true);
        } else {
            activeDetailKey.clear();
            form->setRowVisible(execDetailEdit, false);
        }
    };
    connect(execCombo, &QComboBox::currentIndexChanged, &dlg, adaptExec);
    adaptExec();

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Test Case title is required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    TestCase tc;
    const QString prefix = projectPrefixFor(m_ws, m_projectPath);
    tc.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("TC"), QStringLiteral("tests/cases"));
    tc.suiteId = suiteCombo->currentData().toString();
    tc.title = titleEdit->text().trimmed();
    tc.testLevel = levelCombo->currentData().toString();
    tc.executionType = execCombo->currentData().toString();
    if (!activeDetailKey.isEmpty() && !execDetailEdit->text().trimmed().isEmpty()) {
        tc.typeFields.insert(activeDetailKey, execDetailEdit->text().trimmed());
    }
    tc.steps.append({1, tr("Apply test stimulus"), {}, tr("System responds within specification")});
    m_ws->saveTestCase(m_projectPath, tc);

    // If a specific Test Plan is active, automatically include the new case in it
    const QString activePlan = activePlanFilterId();
    if (!activePlan.isEmpty()) {
        if (auto tp = m_ws->findTestPlanById(activePlan)) {
            if (!tp->testCaseIds.contains(tc.id)) {
                tp->testCaseIds.append(tc.id);
                m_ws->saveTestPlan(tp->projectPath, *tp);
            }
        }
    }

    refresh();
    emit testStructureChanged();
    emit requestOpenNewArtifactEditor(tc.id);
}

void TestsView::deleteSuiteOrCase(const QString& id, bool isSuite) {
    if (!m_ws || id.isEmpty()) return;
    if (!isSuite) {
        const auto tc = m_ws->findTestCaseById(id);
        if (!tc) return;
        if (QMessageBox::question(this, tr("Delete Test Case"),
                                  tr("Delete Test Case %1?").arg(tc->id)) != QMessageBox::Yes) return;
        m_ws->deleteTestCase(tc->projectPath, tc->id);
        if (m_selectedCaseId == id) {
            m_selectedCaseId.clear();
            updateToolbarState();
        }
        refresh();
        emit testStructureChanged();
    } else {
        for (const auto& s : m_suites) {
            if (s.id != id) continue;
            if (QMessageBox::question(this, tr("Delete Test Suite"),
                                      tr("Delete Test Suite %1?").arg(s.id)) != QMessageBox::Yes) return;
            m_ws->deleteTestSuite(s.projectPath, s.id);
            if (m_selectedSuiteId == id) m_selectedSuiteId.clear();
            if (m_activeSuiteFilterId == id) m_activeSuiteFilterId.clear();
            refresh();
            emit testStructureChanged();
            return;
        }
    }
}

void TestsView::toggleCaseInPlan(const QString& tcId, const QString& planId, bool assign) {
    if (!m_ws || tcId.isEmpty() || planId.isEmpty()) return;
    auto tp = m_ws->findTestPlanById(planId);
    if (!tp) return;
    if (assign) {
        if (!tp->testCaseIds.contains(tcId)) tp->testCaseIds.append(tcId);
    } else {
        tp->testCaseIds.removeAll(tcId);
    }
    m_ws->saveTestPlan(tp->projectPath, *tp);
    refresh();
    emit testStructureChanged();
}

// ---------------------------------------------------------------------------
// Test Plans & Builds CRUD
// ---------------------------------------------------------------------------
void TestsView::reportDefectFromFailure(const QString& explicitCaseId) {
    if (!m_ws || explicitCaseId.isEmpty()) return;
    const auto tcOpt = m_ws->findTestCaseById(explicitCaseId);
    if (!tcOpt) return;

    WorkItem defect;
    const QString prefix = projectPrefixFor(m_ws, tcOpt->projectPath);
    defect.id = m_ws->repo().nextArtifactId(tcOpt->projectPath, prefix, QStringLiteral("DEF"), QStringLiteral("tasks"));
    defect.workItemType = QStringLiteral("Defect");
    defect.summary = tr("Test Failure: %1 — %2").arg(tcOpt->id, tcOpt->title);
    defect.priority = QStringLiteral("P2-High");
    defect.severity = QStringLiteral("Critical");
    defect.foundIn = m_execBuildCombo ? m_execBuildCombo->currentText() : QString();
    defect.description = tr("Test Case: %1\nTitle: %2").arg(tcOpt->id, tcOpt->title);
    m_ws->saveWorkItem(tcOpt->projectPath, defect);
    m_ws->addLink(defect.id, tcOpt->id, QStringLiteral("relates_to"));
    emit requestOpenNewArtifactEditor(defect.id);
}

void TestsView::promptQuickAddBuild(const QString& planIdOverride) {
    const QString planId = planIdOverride.isEmpty() ? activePlanFilterId() : planIdOverride;
    if (!m_ws || planId.isEmpty()) return;
    auto tpOpt = m_ws->findTestPlanById(planId);
    if (!tpOpt) return;

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Add / Attach Test Build"));
    dlg.resize(460, 290);
    auto* form = new QFormLayout(&dlg);

    auto* modeCombo = new QComboBox(&dlg);
    modeCombo->addItem(tr("Create New Test Build"), QStringLiteral("new"));
    const QList<TestBuild> allBuilds = m_ws->collectTestBuilds(QString(), true);
    QList<TestBuild> attachable;
    for (const auto& b : allBuilds) {
        if (!tpOpt->buildIds.contains(b.id)) attachable.append(b);
    }
    if (!attachable.isEmpty()) {
        modeCombo->addItem(tr("Attach Existing Test Build"), QStringLiteral("existing"));
    }

    auto* existingCombo = new QComboBox(&dlg);
    for (const auto& b : attachable) {
        existingCombo->addItem(QStringLiteral("%1 — %2 (HW: %3, FW: %4)")
                                   .arg(b.id, b.name,
                                        b.hardwareRev.isEmpty() ? QStringLiteral("—") : b.hardwareRev,
                                        b.firmwareRev.isEmpty() ? QStringLiteral("—") : b.firmwareRev),
                               b.id);
    }

    auto* nameEd = new QLineEdit(&dlg);
    nameEd->setPlaceholderText(tr("e.g., Proto Rev B / FW v1.2"));
    auto* statusCombo = new QComboBox(&dlg);
    statusCombo->addItems(testBuildStatuses());
    statusCombo->setCurrentText(QStringLiteral("Active"));
    auto* hwEd = new QLineEdit(&dlg);
    auto* fwEd = new QLineEdit(&dlg);
    auto* dateEd = new QLineEdit(QDate::currentDate().toString(Qt::ISODate), &dlg);

    form->addRow(tr("Mode:"), modeCombo);
    form->addRow(tr("Existing Build:"), existingCombo);
    form->addRow(tr("Build Name *:"), nameEd);
    form->addRow(tr("Status:"), statusCombo);
    form->addRow(tr("Hardware Rev:"), hwEd);
    form->addRow(tr("Firmware / SW:"), fwEd);
    form->addRow(tr("Release Date:"), dateEd);

    auto syncMode = [&]() {
        const bool isNew = (modeCombo->currentData().toString() == QLatin1String("new"));
        form->setRowVisible(existingCombo, !isNew);
        form->setRowVisible(nameEd, isNew);
        form->setRowVisible(statusCombo, isNew);
        form->setRowVisible(hwEd, isNew);
        form->setRowVisible(fwEd, isNew);
        form->setRowVisible(dateEd, isNew);
    };
    connect(modeCombo, &QComboBox::currentIndexChanged, &dlg, syncMode);
    syncMode();

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (modeCombo->currentData().toString() == QLatin1String("new") && nameEd->text().trimmed().isEmpty()) {
            nameEd->setFocus();
            return;
        }
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    QString targetBuildId;
    if (modeCombo->currentData().toString() == QLatin1String("new")) {
        const QString targetProj = tpOpt->projectPath.isEmpty() ? m_projectPath : tpOpt->projectPath;
        const QString prefix = projectPrefixFor(m_ws, targetProj);
        TestBuild b;
        b.id = m_ws->nextArtifactId(targetProj, prefix, QStringLiteral("BLD"), QStringLiteral("tests/builds"));
        b.name = nameEd->text().trimmed();
        b.status = statusCombo->currentText();
        b.hardwareRev = hwEd->text().trimmed();
        b.firmwareRev = fwEd->text().trimmed();
        b.releaseDate = dateEd->text().trimmed();
        if (!m_ws->saveTestBuild(targetProj, b)) return;
        targetBuildId = b.id;
    } else {
        targetBuildId = existingCombo->currentData().toString();
    }

    if (!targetBuildId.isEmpty() && !tpOpt->buildIds.contains(targetBuildId)) {
        tpOpt->buildIds.append(targetBuildId);
        m_ws->saveTestPlan(tpOpt->projectPath, *tpOpt);
    }
    refresh();
    emit testStructureChanged();
    if (activePlanFilterId() == planId && m_execBuildCombo && !targetBuildId.isEmpty()) {
        const int idx = m_execBuildCombo->findData(targetBuildId);
        if (idx >= 0) m_execBuildCombo->setCurrentIndex(idx);
    }
}

void TestsView::promptNewPlan() {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Test Plan"));
    dlg.resize(460, 260);
    auto* form = new QFormLayout(&dlg);

    auto* titleEd = new QLineEdit(&dlg);
    auto* msEd    = new QLineEdit(&dlg);
    auto* buildEd = new QLineEdit(tr("Initial Build"), &dlg);
    auto* scopeEd = new QTextEdit(&dlg);
    scopeEd->setMaximumHeight(70);

    form->addRow(tr("Title *:"), titleEd);
    form->addRow(tr("Milestone:"), msEd);
    form->addRow(tr("Initial Build:"), buildEd);
    form->addRow(tr("Scope:"), scopeEd);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEd->text().trimmed().isEmpty()) {
            titleEd->setFocus();
            return;
        }
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    TestPlan tp;
    const QString prefix = projectPrefixFor(m_ws, m_projectPath);
    tp.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("TPLAN"), QStringLiteral("tests/plans"));
    tp.title = titleEd->text().trimmed();
    tp.milestoneId = msEd->text().trimmed();
    tp.scope = scopeEd->toPlainText();

    const QString initialBuildName = buildEd->text().trimmed();
    if (!initialBuildName.isEmpty()) {
        TestBuild initBuild;
        initBuild.id = m_ws->nextArtifactId(m_projectPath, prefix, QStringLiteral("BLD"), QStringLiteral("tests/builds"));
        initBuild.name = initialBuildName;
        initBuild.status = QStringLiteral("Active");
        initBuild.hardwareRev = QStringLiteral("Rev A");
        initBuild.firmwareRev = QStringLiteral("0.1.0");
        initBuild.releaseDate = QDate::currentDate().toString(Qt::ISODate);
        if (m_ws->saveTestBuild(m_projectPath, initBuild)) {
            tp.buildIds.append(initBuild.id);
        }
    }

    m_ws->saveTestPlan(m_projectPath, tp);
    m_activeSuiteFilterId.clear();
    refresh();
    const int idx = m_planFilterCombo->findData(tp.id);
    if (idx >= 0) m_planFilterCombo->setCurrentIndex(idx);
    emit testStructureChanged();
}

void TestsView::openPlanDialog(const QString& planId) {
    if (!m_ws || planId.isEmpty()) return;
    auto tpOpt = m_ws->findTestPlanById(planId);
    if (!tpOpt) return;
    TestPlan plan = *tpOpt;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("%1 — %2").arg(plan.id, plan.title));
    dlg.resize(860, 560);
    auto* root = new QVBoxLayout(&dlg);
    root->setSpacing(8);

    // Single-page horizontal splitter (zero nested tabs)
    auto* split = new QSplitter(Qt::Horizontal, &dlg);
    split->setChildrenCollapsible(false);

    // Left pane: Plan Details + First-Class Test Builds
    auto* leftPane = new QWidget(split);
    auto* leftLay = new QVBoxLayout(leftPane);
    leftLay->setContentsMargins(0, 0, 4, 0);
    leftLay->setSpacing(8);

    auto* detBox = new QGroupBox(tr("Plan Details"), leftPane);
    auto* form = new QFormLayout(detBox);
    auto* titleEd = new QLineEdit(plan.title, detBox);
    auto* msEd    = new QLineEdit(plan.milestoneId, detBox);
    auto* scopeEd = new QTextEdit(detBox); scopeEd->setPlainText(plan.scope); scopeEd->setMaximumHeight(64);
    auto* entryEd = new QTextEdit(detBox); entryEd->setPlainText(plan.entryCriteria); entryEd->setMaximumHeight(52);
    auto* exitEd  = new QTextEdit(detBox); exitEd->setPlainText(plan.exitCriteria); exitEd->setMaximumHeight(52);
    form->addRow(tr("Title *:"), titleEd);
    form->addRow(tr("Milestone:"), msEd);
    form->addRow(tr("Scope:"), scopeEd);
    form->addRow(tr("Entry Criteria:"), entryEd);
    form->addRow(tr("Exit Criteria:"), exitEd);
    leftLay->addWidget(detBox);

    auto* buildsBox = new QGroupBox(tr("Attached Test Builds"), leftPane);
    auto* bLay = new QVBoxLayout(buildsBox);
    auto* bBar = new QHBoxLayout();
    auto* btnNewB = new QPushButton(IconProvider::add(), tr("New Build..."), buildsBox);
    auto* btnAttachB = new QPushButton(IconProvider::link(), tr("Attach Existing..."), buildsBox);
    auto* btnOpenB = new QPushButton(IconProvider::editPage(), tr("Open Build"), buildsBox);
    auto* btnRemB = new QPushButton(IconProvider::del(), tr("Detach"), buildsBox);
    bBar->addWidget(btnNewB);
    bBar->addWidget(btnAttachB);
    bBar->addWidget(btnOpenB);
    bBar->addWidget(btnRemB);
    bBar->addStretch();
    bLay->addLayout(bBar);

    auto* bTable = new QTableWidget(0, 5, buildsBox);
    bTable->setHorizontalHeaderLabels({tr("Build ID"), tr("Name"), tr("Hardware Rev"), tr("Firmware / SW"), tr("Date")});
    styleCompactTable(bTable);
    bTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    bTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    bTable->setSelectionMode(QAbstractItemView::SingleSelection);
    configureInteractiveHeader(bTable->horizontalHeader(), 40);
    bTable->setColumnWidth(0, 96);
    bTable->setColumnWidth(1, 130);
    bTable->setColumnWidth(2, 82);
    bTable->setColumnWidth(3, 82);
    bTable->setColumnWidth(4, 86);

    auto appendBuildRow = [&](const QString& bid) {
        const int r = bTable->rowCount();
        bTable->insertRow(r);
        if (const auto bOpt = m_ws->findTestBuildById(bid)) {
            bTable->setItem(r, 0, new QTableWidgetItem(IconProvider::testBuild(), bOpt->id));
            bTable->setItem(r, 1, new QTableWidgetItem(bOpt->name));
            bTable->setItem(r, 2, new QTableWidgetItem(bOpt->hardwareRev));
            bTable->setItem(r, 3, new QTableWidgetItem(bOpt->firmwareRev));
            bTable->setItem(r, 4, new QTableWidgetItem(bOpt->releaseDate));
        } else {
            bTable->setItem(r, 0, new QTableWidgetItem(bid));
            bTable->setItem(r, 1, new QTableWidgetItem(tr("(Missing build artifact)")));
            bTable->setItem(r, 2, new QTableWidgetItem());
            bTable->setItem(r, 3, new QTableWidgetItem());
            bTable->setItem(r, 4, new QTableWidgetItem());
        }
    };
    for (const QString& bid : plan.buildIds) {
        appendBuildRow(bid);
    }
    bLay->addWidget(bTable, 1);
    leftLay->addWidget(buildsBox, 1);

    auto attachedBuildIds = [bTable]() -> QStringList {
        QStringList ids;
        for (int r = 0; r < bTable->rowCount(); ++r) {
            const QString bid = bTable->item(r, 0) ? bTable->item(r, 0)->text().trimmed() : QString();
            if (!bid.isEmpty() && !ids.contains(bid)) ids.append(bid);
        }
        return ids;
    };

    connect(btnNewB, &QPushButton::clicked, &dlg, [&]() {
        QDialog nbDlg(&dlg);
        nbDlg.setWindowTitle(tr("New Test Build"));
        auto* nbForm = new QFormLayout(&nbDlg);
        auto* nbName = new QLineEdit(&nbDlg);
        auto* nbHw = new QLineEdit(&nbDlg);
        auto* nbFw = new QLineEdit(&nbDlg);
        auto* nbDate = new QLineEdit(QDate::currentDate().toString(Qt::ISODate), &nbDlg);
        nbForm->addRow(tr("Name *:"), nbName);
        nbForm->addRow(tr("Hardware Rev:"), nbHw);
        nbForm->addRow(tr("Firmware / SW:"), nbFw);
        nbForm->addRow(tr("Release Date:"), nbDate);
        auto* nbBb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &nbDlg);
        nbForm->addRow(nbBb);
        connect(nbBb, &QDialogButtonBox::accepted, &nbDlg, [&]() {
            if (!nbName->text().trimmed().isEmpty()) nbDlg.accept();
        });
        connect(nbBb, &QDialogButtonBox::rejected, &nbDlg, &QDialog::reject);
        if (nbDlg.exec() != QDialog::Accepted) return;

        const QString targetProj = plan.projectPath.isEmpty() ? m_projectPath : plan.projectPath;
        const QString prefix = projectPrefixFor(m_ws, targetProj);
        TestBuild b;
        b.id = m_ws->nextArtifactId(targetProj, prefix, QStringLiteral("BLD"), QStringLiteral("tests/builds"));
        b.name = nbName->text().trimmed();
        b.status = QStringLiteral("Active");
        b.hardwareRev = nbHw->text().trimmed();
        b.firmwareRev = nbFw->text().trimmed();
        b.releaseDate = nbDate->text().trimmed();
        if (m_ws->saveTestBuild(targetProj, b)) {
            appendBuildRow(b.id);
        }
    });

    connect(btnAttachB, &QPushButton::clicked, &dlg, [&]() {
        const QStringList existing = attachedBuildIds();
        QStringList labels;
        QStringList ids;
        for (const auto& b : m_ws->collectTestBuilds(QString(), true)) {
            if (existing.contains(b.id)) continue;
            labels.append(QStringLiteral("%1 — %2").arg(b.id, b.name));
            ids.append(b.id);
        }
        if (ids.isEmpty()) {
            QMessageBox::information(&dlg, tr("Attach Existing Build"),
                                     tr("All workspace Test Builds are already attached to this Test Plan."));
            return;
        }
        bool ok = false;
        const QString chosen = QInputDialog::getItem(&dlg, tr("Attach Existing Test Build"),
                                                     tr("Select Test Build:"), labels, 0, false, &ok);
        if (!ok) return;
        const int idx = labels.indexOf(chosen);
        if (idx >= 0) appendBuildRow(ids.at(idx));
    });

    QString buildToOpenAfterDialog;
    auto openSelectedBuild = [&]() {
        const int r = bTable->currentRow();
        if (r < 0 || !bTable->item(r, 0)) return;
        const QString bid = bTable->item(r, 0)->text().trimmed();
        if (!bid.isEmpty() && m_ws->findTestBuildById(bid).has_value()) {
            buildToOpenAfterDialog = bid;
            dlg.accept();
        }
    };
    connect(btnOpenB, &QPushButton::clicked, &dlg, openSelectedBuild);
    connect(bTable, &QTableWidget::cellDoubleClicked, &dlg, [&](int, int) { openSelectedBuild(); });
    connect(btnRemB, &QPushButton::clicked, &dlg, [bTable]() {
        const int r = bTable->currentRow();
        if (r >= 0) bTable->removeRow(r);
    });

    split->addWidget(leftPane);

    // Right pane: Assigned Test Cases (cascading checkable suite/case tree)
    auto* casesBox = new QGroupBox(tr("Assigned Test Cases"), split);
    auto* cLay = new QVBoxLayout(casesBox);
    auto* cBar = new QHBoxLayout();
    auto* caseFilterEd = new QLineEdit(casesBox);
    caseFilterEd->setPlaceholderText(tr("Filter test cases..."));
    caseFilterEd->setClearButtonEnabled(true);
    auto* btnSelAll = new QPushButton(tr("Select All"), casesBox);
    auto* btnSelNone = new QPushButton(tr("Clear"), casesBox);
    cBar->addWidget(caseFilterEd, 1);
    cBar->addWidget(btnSelAll);
    cBar->addWidget(btnSelNone);
    cLay->addLayout(cBar);

    auto* caseTree = new QTreeWidget(casesBox);
    caseTree->setHeaderLabels({tr("Suite / Test Case"), tr("Project")});
    configureInteractiveHeader(caseTree->header(), 40);
    caseTree->setColumnWidth(0, 260);
    caseTree->setColumnWidth(1, 100);
    const QSet<QString> assigned(plan.testCaseIds.begin(), plan.testCaseIds.end());
    QMap<QString, QTreeWidgetItem*> suiteNodes;
    for (const auto& s : m_suites) {
        auto* item = new QTreeWidgetItem();
        item->setText(0, QStringLiteral("%1 — %2").arg(s.id, s.title));
        item->setText(1, m_ws->projectDisplayLabel(s.projectPath));
        item->setData(0, kRoleNodeId, s.id);
        item->setData(0, kRoleIsSuite, true);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, Qt::Unchecked);
        suiteNodes.insert(s.id, item);
    }
    for (const auto& s : m_suites) {
        if (!s.parentSuiteId.isEmpty() && suiteNodes.contains(s.parentSuiteId) && s.parentSuiteId != s.id) {
            suiteNodes[s.parentSuiteId]->addChild(suiteNodes[s.id]);
        } else {
            caseTree->addTopLevelItem(suiteNodes[s.id]);
        }
    }
    for (const auto& tc : m_cases) {
        auto* item = new QTreeWidgetItem();
        item->setText(0, QStringLiteral("%1 — %2").arg(tc.id, tc.title));
        item->setText(1, m_ws->projectDisplayLabel(tc.projectPath));
        item->setData(0, kRoleNodeId, tc.id);
        item->setData(0, kRoleIsSuite, false);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, assigned.contains(tc.id) ? Qt::Checked : Qt::Unchecked);
        if (!tc.suiteId.isEmpty() && suiteNodes.contains(tc.suiteId)) {
            suiteNodes[tc.suiteId]->addChild(item);
        } else {
            caseTree->addTopLevelItem(item);
        }
    }
    caseTree->expandAll();
    cLay->addWidget(caseTree, 1);

    connect(caseTree, &QTreeWidget::itemChanged, &dlg, [](QTreeWidgetItem* item, int col) {
        if (!item || col != 0 || !item->data(0, kRoleIsSuite).toBool()) return;
        const Qt::CheckState st = item->checkState(0);
        const QSignalBlocker b(item->treeWidget());
        auto propagate = [&](const auto& self, QTreeWidgetItem* p) -> void {
            for (int i = 0; i < p->childCount(); ++i) {
                p->child(i)->setCheckState(0, st);
                self(self, p->child(i));
            }
        };
        propagate(propagate, item);
    });
    auto setAllChecked = [caseTree](Qt::CheckState st) {
        const QSignalBlocker b(caseTree);
        auto walk = [&](const auto& self, QTreeWidgetItem* p) -> void {
            if (!p->isHidden()) p->setCheckState(0, st);
            for (int i = 0; i < p->childCount(); ++i) self(self, p->child(i));
        };
        for (int i = 0; i < caseTree->topLevelItemCount(); ++i) walk(walk, caseTree->topLevelItem(i));
    };
    connect(btnSelAll, &QPushButton::clicked, &dlg, [&]() { setAllChecked(Qt::Checked); });
    connect(btnSelNone, &QPushButton::clicked, &dlg, [&]() { setAllChecked(Qt::Unchecked); });
    connect(caseFilterEd, &QLineEdit::textChanged, &dlg, [caseTree](const QString& text) {
        const QString q = text.trimmed().toLower();
        auto applyVis = [&](const auto& self, QTreeWidgetItem* p) -> bool {
            const bool isSuite = p->data(0, kRoleIsSuite).toBool();
            if (!isSuite) {
                const bool vis = q.isEmpty() || p->text(0).toLower().contains(q) || p->text(1).toLower().contains(q);
                p->setHidden(!vis);
                return vis;
            }
            bool anyChild = false;
            for (int i = 0; i < p->childCount(); ++i) {
                if (self(self, p->child(i))) anyChild = true;
            }
            const bool selfVis = q.isEmpty() || anyChild || p->text(0).toLower().contains(q);
            p->setHidden(!selfVis);
            return selfVis;
        };
        for (int i = 0; i < caseTree->topLevelItemCount(); ++i) applyVis(applyVis, caseTree->topLevelItem(i));
    });

    split->addWidget(casesBox);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);
    split->setSizes({430, 390});
    root->addWidget(split, 1);

    // Bottom bar: Delete Plan on left | Save / Cancel on right
    auto* bottomBar = new QHBoxLayout();
    auto* btnDelete = new QPushButton(IconProvider::del(), tr("Delete Plan"), &dlg);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    bottomBar->addWidget(btnDelete);
    bottomBar->addStretch(1);
    bottomBar->addWidget(bb);
    root->addLayout(bottomBar);

    bool deleted = false;
    connect(btnDelete, &QPushButton::clicked, &dlg, [&]() {
        if (QMessageBox::question(&dlg, tr("Delete Test Plan"),
                                  tr("Delete Test Plan %1?").arg(plan.id)) != QMessageBox::Yes) return;
        m_ws->deleteTestPlan(plan.projectPath, plan.id);
        deleted = true;
        dlg.reject();
    });
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEd->text().trimmed().isEmpty()) {
            titleEd->setFocus();
            return;
        }
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    const int res = dlg.exec();
    if (deleted) {
        refresh();
        emit planSelectionChanged(activePlanFilterId());
        emit testStructureChanged();
        return;
    }
    if (res != QDialog::Accepted) return;

    plan.title = titleEd->text().trimmed();
    plan.milestoneId = msEd->text().trimmed();
    plan.scope = scopeEd->toPlainText();
    plan.entryCriteria = entryEd->toPlainText();
    plan.exitCriteria = exitEd->toPlainText();

    QStringList checkedCases;
    auto collect = [&](const auto& self, QTreeWidgetItem* p) -> void {
        if (!p->data(0, kRoleIsSuite).toBool() && p->checkState(0) == Qt::Checked) {
            checkedCases.append(p->data(0, kRoleNodeId).toString());
        }
        for (int i = 0; i < p->childCount(); ++i) self(self, p->child(i));
    };
    for (int i = 0; i < caseTree->topLevelItemCount(); ++i) collect(collect, caseTree->topLevelItem(i));
    plan.testCaseIds = checkedCases;

    plan.buildIds = attachedBuildIds();

    m_ws->saveTestPlan(plan.projectPath, plan);
    refresh();
    emit testStructureChanged();
    if (!buildToOpenAfterDialog.isEmpty()) {
        emit requestOpenArtifactEditor(buildToOpenAfterDialog);
    }
}

void TestsView::deletePlan(const QString& planId) {
    if (!m_ws || planId.isEmpty()) return;
    const auto tp = m_ws->findTestPlanById(planId);
    if (!tp) return;
    if (QMessageBox::question(this, tr("Delete Test Plan"),
                              tr("Delete Test Plan %1?").arg(tp->id)) != QMessageBox::Yes) return;
    m_ws->deleteTestPlan(tp->projectPath, tp->id);
    refresh();
    emit planSelectionChanged(activePlanFilterId());
    emit testStructureChanged();
}

// ---------------------------------------------------------------------------
// Contextual Execution History Drawer
// ---------------------------------------------------------------------------
void TestsView::rebuildHistoryTable() {
    if (!m_historyTable) return;
    const QString planId = activePlanFilterId();
    const bool showAll = (m_historyAllCasesCheck && m_historyAllCasesCheck->isChecked()) || m_selectedCaseId.isEmpty();
    const QSet<QString> suiteAllowed = allowedSuiteIdsForFilter();
    const bool hasSuiteFilter = !m_activeSuiteFilterId.isEmpty();
    const QString q = m_globalFilterEdit ? m_globalFilterEdit->text().trimmed().toLower() : QString();
    const bool useCustomFilter = showAll && m_filterBar && m_filterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = (useCustomFilter && m_ws) ? m_ws->collectLinkTagSummary() : LinkTagSummary{};
    const auto verifiedReqsByCase = useCustomFilter ? collectVerifiedReqsByCase() : QMap<QString, QStringList>{};

    QSet<QString> suspectIds;
    if (useCustomFilter && m_ws && m_ws->isOpen()) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    QMap<QString, TestCase> caseMap;
    for (const auto& c : m_cases) caseMap.insert(c.id, c);

    // Sort newest-first by full timestamp
    QList<TestExecution> sortedExecs = m_execs;
    std::sort(sortedExecs.begin(), sortedExecs.end(), [](const TestExecution& a, const TestExecution& b) {
        if (a.executedAt != b.executedAt) return a.executedAt > b.executedAt;
        return a.id > b.id;
    });

    m_historyTable->setSortingEnabled(false);
    m_historyTable->setRowCount(0);
    const bool showTitleIcons = AppSettings::showTitleIcons();

    for (const auto& ex : sortedExecs) {
        if (!planId.isEmpty() && ex.testPlanId != planId) continue;
        if (!showAll && ex.testCaseId != m_selectedCaseId) continue;

        const TestCase tc = caseMap.value(ex.testCaseId);
        if (showAll && hasSuiteFilter && !suiteAllowed.contains(tc.suiteId)) continue;

        const QString tcLabel = tc.id.isEmpty()
            ? ex.testCaseId
            : QStringLiteral("%1 — %2").arg(ex.testCaseId, tc.title);
        const QString dateStr = ex.executedAt.left(10);

        if (showAll && !q.isEmpty()) {
            auto histColText = [&](int col) -> QString {
                switch (col) {
                case 0: return ex.id;
                case 1: return tcLabel;
                case 2: return ex.testPlanId;
                case 3: return ex.buildId;
                case 4: return ex.uutId;
                case 5: return ex.executedBy;
                case 6: return ex.overallStatus;
                case 7: return dateStr;
                default: return {};
                }
            };
            bool match = false;
            for (int c = 0; c < m_historyTable->columnCount(); ++c) {
                if (m_historyTable->isColumnHidden(c)) continue;
                if (histColText(c).toLower().contains(q)) {
                    match = true;
                    break;
                }
            }
            if (!match) continue;
        }
        if (useCustomFilter) {
            TestCase proxy = tc;
            if (proxy.id.isEmpty()) proxy.id = ex.testCaseId;
            if (proxy.owner.isEmpty()) proxy.owner = ex.executedBy;
            if (proxy.projectPath.isEmpty()) proxy.projectPath = ex.projectPath;
            const QString verifiedStr = verifiedReqsByCase.value(proxy.id).join(QStringLiteral(", "));
            if (!matchesCustomFilter(proxy, ex.overallStatus, verifiedStr, suspectIds, tagCfg, linkSummary)) continue;
        }

        const int row = m_historyTable->rowCount();
        m_historyTable->insertRow(row);
        auto* idIt = new SortableTableWidgetItem(ex.id);
        QFont linkFont = m_historyTable->font();
        linkFont.setUnderline(true);
        idIt->setFont(linkFont);
        idIt->setForeground(m_historyTable->palette().brush(QPalette::Link));
        idIt->setToolTip(tr("Click to open full execution report for %1").arg(ex.id));
        m_historyTable->setItem(row, 0, idIt);
        auto* tcIt = new SortableTableWidgetItem(tcLabel);
        if (showTitleIcons) {
            tcIt->setIcon(IconProvider::testCase());
        }
        tcIt->setData(Qt::UserRole, ex.testCaseId);
        m_historyTable->setItem(row, 1, tcIt);
        m_historyTable->setItem(row, 2, new SortableTableWidgetItem(ex.testPlanId));
        m_historyTable->setItem(row, 3, new SortableTableWidgetItem(ex.buildId));
        m_historyTable->setItem(row, 4, new SortableTableWidgetItem(ex.uutId));
        m_historyTable->setItem(row, 5, new SortableTableWidgetItem(ex.executedBy));
        m_historyTable->setItem(row, 6, new SortableTableWidgetItem(ex.overallStatus));
        auto* dateIt = new SortableTableWidgetItem(dateStr);
        dateIt->setData(kSortKeyRole, ex.executedAt);
        m_historyTable->setItem(row, 7, dateIt);

        QStringList evPaths;
        QStringList evLabels;
        QSet<QString> seenAbs;
        auto addEv = [&](const AttachmentRef& att, const QString& prefix) {
            const QString abs = m_ws ? m_ws->repo().resolveAttachmentAbsPath(ex.projectPath, att) : att.path;
            const QString key = abs.isEmpty() ? (att.path.isEmpty() ? att.name : att.path) : abs;
            if (key.isEmpty() || seenAbs.contains(key)) return;
            seenAbs.insert(key);
            evPaths.append(abs.isEmpty() ? key : abs);
            const QString nm = att.name.isEmpty() ? QFileInfo(key).fileName() : att.name;
            evLabels.append(prefix.isEmpty() ? nm : QStringLiteral("%1: %2").arg(prefix, nm));
        };
        for (const auto& sr : ex.stepResults) {
            for (const auto& att : sr.attachments) addEv(att, tr("Step %1").arg(sr.stepNumber));
        }
        for (const auto& att : ex.attachments) addEv(att, tr("Overall"));

        auto* evIt = new SortableTableWidgetItem(
            evPaths.isEmpty()
                ? QStringLiteral("—")
                : (evPaths.size() == 1 ? QFileInfo(evPaths.first()).fileName()
                                       : tr("%1 files ▾").arg(evPaths.size())));
        if (!evPaths.isEmpty()) {
            evIt->setIcon(IconProvider::attachment());
            evIt->setFont(linkFont);
            evIt->setForeground(m_historyTable->palette().brush(QPalette::Link));
            evIt->setData(Qt::UserRole, evPaths);
            evIt->setData(Qt::UserRole + 1, evLabels);
            evIt->setToolTip(evPaths.size() == 1
                ? tr("%1\nClick to open evidence file").arg(evLabels.first())
                : tr("%1\nClick to choose evidence file to open").arg(evLabels.join(QLatin1Char('\n'))));
        }
        m_historyTable->setItem(row, 8, evIt);

        const QString commentFlat = ex.summaryNotes.simplified();
        auto* commentIt = new SortableTableWidgetItem(commentFlat.isEmpty() ? QStringLiteral("—") : commentFlat);
        if (!ex.summaryNotes.trimmed().isEmpty()) commentIt->setToolTip(ex.summaryNotes.trimmed());
        m_historyTable->setItem(row, 9, commentIt);
    }

    const int count = m_historyTable->rowCount();
    if (m_btnToggleHistory) {
        m_btnToggleHistory->setText(tr("History (%1)").arg(count));
    }
    if (m_historyTitleLabel) {
        if (showAll) {
            m_historyTitleLabel->setText(tr("Execution History — All Cases (%1)").arg(count));
        } else {
            m_historyTitleLabel->setText(tr("Execution History — %1 (%2)").arg(m_selectedCaseId).arg(count));
        }
    }

    m_historyTable->setSortingEnabled(true);
    m_historyTable->sortItems(7, Qt::DescendingOrder);
    if (m_historyCols && m_historyCols->hasSavedWidths()) {
        m_historyCols->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTableColumns(m_historyTable, 1, 200);
        };
        if (m_historyCols) m_historyCols->runWithoutSaving(doFit);
        else doFit();
    }
    if (m_btnViewExecDetails) {
        m_btnViewExecDetails->setEnabled(m_historyTable->currentRow() >= 0);
    }
}

void TestsView::openExecutionDetailsDialog(const QString& executionId) {
    const TestExecution* found = nullptr;
    for (const auto& ex : m_execs) {
        if (ex.id == executionId) { found = &ex; break; }
    }
    if (!found) return;
    const TestExecution& ex = *found;

    const auto tcOpt = m_ws ? m_ws->findTestCaseById(ex.testCaseId) : std::nullopt;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("%1 — %2").arg(ex.id, ex.overallStatus));
    dlg.resize(680, 440);
    auto* lay = new QVBoxLayout(&dlg);

    auto* metaGrid = new QHBoxLayout();
    auto* fL = new QFormLayout();
    auto* fR = new QFormLayout();
    fL->addRow(tr("Test Case:"), new QLabel(tcOpt ? QStringLiteral("%1 — %2").arg(tcOpt->id, tcOpt->title) : ex.testCaseId, &dlg));
    fL->addRow(tr("Result:"), new QLabel(ex.overallStatus, &dlg));
    fL->addRow(tr("Plan / Build:"), new QLabel(QStringLiteral("%1 / %2").arg(
        ex.testPlanId.isEmpty() ? QStringLiteral("—") : ex.testPlanId,
        ex.buildId.isEmpty() ? QStringLiteral("—") : ex.buildId), &dlg));
    fR->addRow(tr("Unit / Serial:"), new QLabel(ex.uutId.isEmpty() ? QStringLiteral("—") : ex.uutId, &dlg));
    fR->addRow(tr("Tester:"), new QLabel(ex.executedBy.isEmpty() ? QStringLiteral("—") : ex.executedBy, &dlg));
    fR->addRow(tr("Date:"), new QLabel(ex.executedAt.left(19), &dlg));
    metaGrid->addLayout(fL, 1);
    metaGrid->addLayout(fR, 1);
    lay->addLayout(metaGrid);

    auto* stTable = new QTableWidget(ex.stepResults.size(), 7, &dlg);
    stTable->setHorizontalHeaderLabels({
        tr("#"), tr("Action"), tr("Actual Result"), tr("Measured"), tr("Comment"), tr("Evidence"), tr("Verdict")
    });
    stTable->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, stTable));
    styleCompactTable(stTable);
    stTable->verticalHeader()->setVisible(false);
    stTable->setWordWrap(true);
    stTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    configureInteractiveHeader(stTable->horizontalHeader(), 32);
    stTable->setColumnWidth(0, 36);
    stTable->setColumnWidth(1, 180);
    stTable->setColumnWidth(2, 150);
    stTable->setColumnWidth(3, 85);
    stTable->setColumnWidth(4, 140);
    stTable->setColumnWidth(5, 110);
    stTable->setColumnWidth(6, 95);
    for (int i = 0; i < ex.stepResults.size(); ++i) {
        const auto& sr = ex.stepResults[i];
        QString actionText;
        if (tcOpt && i < tcOpt->steps.size()) actionText = tcOpt->steps[i].action;
        QStringList evNames;
        QStringList evPaths;
        for (const auto& att : sr.attachments) {
            const QString nm = att.name.isEmpty() ? QFileInfo(att.path).fileName() : att.name;
            const QString abs = m_ws ? m_ws->repo().resolveAttachmentAbsPath(ex.projectPath, att) : att.path;
            if (abs.isEmpty()) continue;
            evNames.append(nm);
            evPaths.append(abs);
        }
        stTable->setItem(i, 0, new QTableWidgetItem(QString::number(sr.stepNumber)));
        stTable->setItem(i, 1, new QTableWidgetItem(actionText));
        stTable->setItem(i, 2, new QTableWidgetItem(sr.actualResult));
        stTable->setItem(i, 3, new QTableWidgetItem(sr.measuredValue));
        stTable->setItem(i, 4, new QTableWidgetItem(sr.notes));
        auto* evIt = new QTableWidgetItem(
            evNames.isEmpty()
                ? QStringLiteral("—")
                : (evNames.size() == 1 ? evNames.first() : tr("%1 files ▾").arg(evNames.size())));
        if (!evPaths.isEmpty()) {
            QFont evFont = stTable->font();
            evFont.setUnderline(true);
            evIt->setFont(evFont);
            evIt->setForeground(stTable->palette().brush(QPalette::Link));
            evIt->setIcon(IconProvider::attachment());
            evIt->setData(Qt::UserRole, evPaths);
            evIt->setData(Qt::UserRole + 1, evNames);
            evIt->setToolTip(evPaths.size() == 1
                ? tr("%1\nClick to open evidence file").arg(evNames.first())
                : tr("%1\nClick to choose which evidence file to open").arg(evNames.join(QLatin1Char('\n'))));
        }
        stTable->setItem(i, 5, evIt);
        stTable->setItem(i, 6, new QTableWidgetItem(sr.status));
    }
    stTable->resizeRowsToContents();
    auto openDialogStepEvidence = [&dlg, stTable](int row, int col) {
        if (col != 5 || row < 0) return;
        auto* it = stTable->item(row, 5);
        if (!it) return;
        const QStringList paths = it->data(Qt::UserRole).toStringList();
        const QStringList labels = it->data(Qt::UserRole + 1).toStringList();
        if (paths.isEmpty()) return;
        if (paths.size() == 1) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(paths.first()));
            return;
        }
        QMenu menu(&dlg);
        for (int i = 0; i < paths.size(); ++i) {
            const QString lbl = (i < labels.size() && !labels[i].isEmpty())
                ? labels[i]
                : QFileInfo(paths[i]).fileName();
            const QString p = paths[i];
            menu.addAction(IconProvider::attachment(), lbl, &dlg, [p]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(p));
            });
        }
        menu.addSeparator();
        menu.addAction(TestsView::tr("Open All (%1)").arg(paths.size()), &dlg, [paths]() {
            for (const QString& p : paths) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(p));
            }
        });
        menu.exec(QCursor::pos());
    };
    connect(stTable, &QTableWidget::cellClicked, &dlg, openDialogStepEvidence);
    lay->addWidget(stTable, 1);

    if (!ex.summaryNotes.trimmed().isEmpty()) {
        auto* notesEd = new QTextEdit(&dlg);
        notesEd->setReadOnly(true);
        notesEd->setMaximumHeight(60);
        notesEd->setPlainText(ex.summaryNotes);
        lay->addWidget(notesEd);
    }

    auto* btnRow = new QHBoxLayout();
    auto* btnOpenTc = new QPushButton(IconProvider::editPage(), tr("Open Test Case"), &dlg);
    auto* btnDefect = new QPushButton(IconProvider::workItemType(QStringLiteral("Defect")), tr("Report Defect"), &dlg);
    auto* btnClose  = new QPushButton(tr("Close"), &dlg);
    btnRow->addWidget(btnOpenTc);
    btnRow->addWidget(btnDefect);
    btnRow->addStretch();
    btnRow->addWidget(btnClose);
    lay->addLayout(btnRow);

    connect(btnOpenTc, &QPushButton::clicked, &dlg, [&]() {
        dlg.accept();
        emit requestOpenArtifactEditor(ex.testCaseId);
    });
    connect(btnDefect, &QPushButton::clicked, &dlg, [&]() {
        dlg.accept();
        reportDefectFromFailure(ex.testCaseId);
    });
    connect(btnClose, &QPushButton::clicked, &dlg, &QDialog::accept);
    dlg.exec();
}

} // namespace plm
