#include "ui/views/TestsView.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagPillDelegate.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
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
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace plm {

namespace {
constexpr int kRoleNodeId  = Qt::UserRole + 1;
constexpr int kRoleIsSuite = Qt::UserRole + 2;

QColor statusBgColor(const QString& st) {
    if (st == QLatin1String("Pass")) return QColor(200, 230, 201);
    if (st == QLatin1String("Fail")) return QColor(255, 179, 179);
    if (st == QLatin1String("Blocked") || st == QLatin1String("ConditionalPass")) return QColor(255, 224, 130);
    return {};
}

QString projectPrefixFor(WorkspaceService* ws, const QString& relPath) {
    if (ws) {
        if (const auto* node = ws->findProjectNode(relPath)) {
            if (!node->effectiveConfig.prefix.isEmpty()) return node->effectiveConfig.prefix;
        }
    }
    return QStringLiteral("PRJ");
}

QString defaultTesterName() {
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty()) user = qEnvironmentVariable("USERNAME");
    return user;
}
} // namespace

TestsView::TestsView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    // Standardized module toolbar (cohesive with FmeaView, TasksView, RequirementsView)
    auto* btnCreate = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(IconProvider::testCase(), tr("New Test Case..."), this, [this]() { promptNewTestCase(); });
    createMenu->addAction(IconProvider::testSuite(), tr("New Test Suite..."), this, [this]() { promptNewSuite(); });
    createMenu->addAction(IconProvider::testSuite(), tr("New Child Test Suite..."), this, [this]() { promptNewSuite(m_selectedSuiteId); });
    createMenu->addSeparator();
    createMenu->addAction(IconProvider::testPlan(), tr("New Test Plan..."), this, &TestsView::promptNewPlan);
    btnCreate->setMenu(createMenu);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("tests"),
        {
            {QStringLiteral("id"),         tr("ID"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("title"),      tr("Title"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("result"),     tr("Result"),          FilterFieldDef::Kind::Enum,
                {QStringLiteral("Pass"), QStringLiteral("Fail"), QStringLiteral("Blocked"),
                 QStringLiteral("ConditionalPass"), QStringLiteral("NotRun")}},
            {QStringLiteral("priority"),   tr("Priority"),        FilterFieldDef::Kind::Enum,
                {QStringLiteral("High"), QStringLiteral("Medium"), QStringLiteral("Low"),
                 QStringLiteral("Critical")}},
            {QStringLiteral("testType"),   tr("Test Type"),       FilterFieldDef::Kind::Enum,
                {QStringLiteral("HIL/Bench"), QStringLiteral("Track/Field"), QStringLiteral("Manual"),
                 QStringLiteral("Automated"), QStringLiteral("Functional"), QStringLiteral("Integration"),
                 QStringLiteral("Safety"), QStringLiteral("Performance"), QStringLiteral("Environmental"),
                 QStringLiteral("HIL"), QStringLiteral("Bench"), QStringLiteral("Track")}},
            {QStringLiteral("discipline"), tr("Discipline"),      FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("owner"),      tr("Owner"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),    tr("Project"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("tags"),       tr("Tags"),            FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"), tr("Has Suspect Links"), FilterFieldDef::Kind::Bool, {}}
        },
        {
            {tr("Failed & Blocked"), true, true,
                {{QStringLiteral("result"), QStringLiteral("in"), QStringLiteral("Fail, Blocked")}}},
            {tr("Not Run"), true, true,
                {{QStringLiteral("result"), QStringLiteral("eq"), QStringLiteral("NotRun")}}},
            {tr("Passed"), true, true,
                {{QStringLiteral("result"), QStringLiteral("eq"), QStringLiteral("Pass")}}},
            {tr("Safety & HIL"), true, false,
                {{QStringLiteral("testType"), QStringLiteral("in"), QStringLiteral("HIL/Bench, HIL, Bench, Safety")},
                 {QStringLiteral("discipline"), QStringLiteral("eq"), QStringLiteral("Safety")}}}
        },
        this);

    m_planFilterCombo = new QComboBox(this);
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

    auto* btnCols = new QPushButton(tr("Columns ▾"), this);

    root->addWidget(buildStandardModuleToolbar(this, {
        btnCreate,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        m_planFilterCombo,
        m_globalFilterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        btnCols
    }));
    root->addWidget(m_filterBar);

    // 4 flat, single-purpose tabs (zero nested stacks or TOC sidebars)
    m_tabs = new QTabWidget(this);
    auto* casesTab   = new QWidget(m_tabs);
    auto* runTab     = new QWidget(m_tabs);
    auto* plansTab   = new QWidget(m_tabs);
    auto* historyTab = new QWidget(m_tabs);

    setupCasesTab(casesTab);
    setupRunTab(runTab);
    setupPlansTab(plansTab);
    setupHistoryTab(historyTab);

    m_tabs->addTab(casesTab,   IconProvider::testCase(),      tr("Test Cases"));
    m_tabs->addTab(runTab,     IconProvider::testRun(),       tr("Run Tests"));
    m_tabs->addTab(plansTab,   IconProvider::testPlan(),      tr("Test Plans"));
    m_tabs->addTab(historyTab, IconProvider::fmeaWorksheet(), tr("Execution History"));
    root->addWidget(m_tabs, 1);

    syncFilterFieldCombo();

    // Column helpers sync
    if (m_casesCols) {
        connect(m_casesCols, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
            if (m_tabs->currentIndex() == 0) syncFilterFieldCombo();
            rebuildCasesTree();
        });
    }
    if (m_execCols) {
        connect(m_execCols, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
            if (m_tabs->currentIndex() == 1) syncFilterFieldCombo();
            rebuildExecutionTree();
        });
    }
    if (m_plansCols) {
        connect(m_plansCols, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
            if (m_tabs->currentIndex() == 2) syncFilterFieldCombo();
            rebuildPlansTable();
        });
    }
    if (m_historyCols) {
        connect(m_historyCols, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
            if (m_tabs->currentIndex() == 3) syncFilterFieldCombo();
            rebuildHistoryTable();
        });
    }

    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) {
        syncFilterFieldCombo();
        if (!m_globalFilterEdit->text().trimmed().isEmpty()) {
            rebuildAllViews();
        }
    });

    connect(btnCols, &QPushButton::clicked, this, [this, btnCols]() {
        switch (m_tabs->currentIndex()) {
        case 0: if (m_casesCols)   m_casesCols->showColumnsMenuUnder(btnCols); break;
        case 1: if (m_execCols)    m_execCols->showColumnsMenuUnder(btnCols); break;
        case 2: if (m_plansCols)   m_plansCols->showColumnsMenuUnder(btnCols); break;
        case 3: if (m_historyCols) m_historyCols->showColumnsMenuUnder(btnCols); break;
        default: break;
        }
    });

    connect(m_planFilterCombo, &QComboBox::currentIndexChanged, this, [this]() {
        rebuildExecBuildCombo();
        rebuildAllViews();
    });
    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &TestsView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setTestsFlatList(v);
        rebuildCasesTree();
        rebuildExecutionTree();
    });
    connect(m_globalFilterEdit, &QLineEdit::textChanged, this, &TestsView::rebuildAllViews);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &TestsView::rebuildAllViews);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &TestsView::rebuildAllViews);
}

void TestsView::syncFilterFieldCombo() {
    if (!m_filterFieldCombo || !m_tabs) return;
    QHeaderView* header = nullptr;
    switch (m_tabs->currentIndex()) {
    case 0: if (m_casesTree)    header = m_casesTree->header(); break;
    case 1: if (m_execTree)     header = m_execTree->header(); break;
    case 2: if (m_plansTable)   header = m_plansTable->horizontalHeader(); break;
    case 3: if (m_historyTable) header = m_historyTable->horizontalHeader(); break;
    default: break;
    }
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
// Tab 0: Test Cases (Full-Width Standardized Tree / Flat Table)
// ---------------------------------------------------------------------------
void TestsView::setupCasesTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);

    auto* connTree = new ConnectedTreeWidget(tab);
    m_casesTree = connTree;
    m_casesTree->setObjectName(QStringLiteral("TestsSpecTree"));
    m_casesTree->setIndentation(18);
    m_casesTree->setHeaderLabels({
        tr("ID"),
        tr("Title"),
        tr("Project"),
        tr("Priority"),
        tr("Level"),
        tr("Status"),
        tr("Last Result"),
        tr("Test Plans"),
        tr("Type"),
        tr("Tags")
    });
    m_casesTree->setItemDelegateForColumn(3, new BeveledBadgeDelegate(BadgeMode::Priority, m_casesTree));
    m_casesTree->setItemDelegateForColumn(5, new BeveledBadgeDelegate(BadgeMode::Status, m_casesTree));
    m_casesTree->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, m_casesTree));
    m_casesTree->setItemDelegateForColumn(9, new TagPillDelegate(m_casesTree));
    connTree->setHierarchySettingsKey(QStringLiteral("tests/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    m_casesTree->setSortingEnabled(true);
    m_casesTree->setTextElideMode(Qt::ElideRight);
    configureInteractiveHeader(m_casesTree->header(), 48);
    m_casesTree->header()->setSortIndicatorShown(true);
    m_casesTree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    m_casesTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_casesCols = new ConfigurableColumnsHelper(
        m_casesTree->header(), QStringLiteral("tests_cases_tree_v5"), {2, 4, 7}, m_casesTree);

    lay->addWidget(m_casesTree, 1);

    connect(m_casesTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        const QString id = cur->data(0, kRoleNodeId).toString();
        const bool isSuite = cur->data(0, kRoleIsSuite).toBool();
        if (isSuite) {
            m_selectedSuiteId = id;
            m_selectedCaseId.clear();
        } else {
            m_selectedCaseId = id;
            if (const auto tc = m_ws ? m_ws->findTestCaseById(id) : std::nullopt) {
                m_selectedSuiteId = tc->suiteId;
            }
            emit artifactSelected(id);
        }
    });

    connect(m_casesTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item || item->data(0, kRoleIsSuite).toBool()) return;
        const QString id = item->data(0, kRoleNodeId).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });

    connect(m_casesTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = m_casesTree->itemAt(pos);
        QMenu menu(this);
        if (item && !item->data(0, kRoleIsSuite).toBool()) {
            const QString id = item->data(0, kRoleNodeId).toString();
            menu.addAction(IconProvider::testRun(), tr("Run Test"), this, [this, id]() {
                m_tabs->setCurrentIndex(1);
                loadCaseIntoExecutionRunner(id);
                // Highlight in exec tree if visible
                auto findInTree = [&](const auto& self, QTreeWidgetItem* p) -> QTreeWidgetItem* {
                    if (p->data(0, kRoleNodeId).toString() == id && !p->data(0, kRoleIsSuite).toBool()) return p;
                    for (int i = 0; i < p->childCount(); ++i) {
                        if (auto* r = self(self, p->child(i))) return r;
                    }
                    return nullptr;
                };
                for (int i = 0; i < m_execTree->topLevelItemCount(); ++i) {
                    if (auto* found = findInTree(findInTree, m_execTree->topLevelItem(i))) {
                        m_execTree->setCurrentItem(found);
                        break;
                    }
                }
            });
            menu.addAction(IconProvider::editPage(), tr("Open Editor"), this, [this, id]() {
                emit requestOpenArtifactEditor(id);
            });

            if (!m_plans.isEmpty()) {
                auto* planMenu = menu.addMenu(IconProvider::testPlan(), tr("Test Plans"));
                for (const auto& p : m_plans) {
                    auto* act = planMenu->addAction(QStringLiteral("%1 — %2").arg(p.id, p.title));
                    act->setCheckable(true);
                    const bool inPlan = p.testCaseIds.contains(id);
                    act->setChecked(inPlan);
                    const QString pid = p.id;
                    connect(act, &QAction::triggered, this, [this, id, pid](bool checked) {
                        toggleCaseInPlan(id, pid, checked);
                    });
                }
            }

            menu.addAction(IconProvider::workItemType(QStringLiteral("Defect")), tr("Report Defect..."), this, [this, id]() {
                reportDefectFromFailure(id);
            });
            menu.addSeparator();
            menu.addAction(IconProvider::del(), tr("Delete Test Case"), this, [this, id]() {
                deleteSuiteOrCase(id, false);
            });
        } else {
            const QString suiteId = item ? item->data(0, kRoleNodeId).toString() : QString();
            menu.addAction(IconProvider::testCase(), tr("New Test Case..."), this, [this, suiteId]() {
                promptNewTestCase(suiteId);
            });
            menu.addAction(IconProvider::testSuite(),
                           suiteId.isEmpty() ? tr("New Test Suite...") : tr("New Child Test Suite..."),
                           this, [this, suiteId]() { promptNewSuite(suiteId); });
            if (!suiteId.isEmpty()) {
                menu.addAction(IconProvider::editPage(), tr("Rename Test Suite..."), this, [this, suiteId]() {
                    promptRenameSuite(suiteId);
                });
                menu.addSeparator();
                menu.addAction(IconProvider::del(), tr("Delete Test Suite"), this, [this, suiteId]() {
                    deleteSuiteOrCase(suiteId, true);
                });
            }
        }
        menu.addSeparator();
        menu.addAction(tr("Configure Columns..."), this, [this, pos]() {
            m_casesCols->showColumnsMenu(m_casesTree->viewport()->mapToGlobal(pos));
        });
        menu.exec(m_casesTree->viewport()->mapToGlobal(pos));
    });
}

// ---------------------------------------------------------------------------
// Tab 1: Run Tests (Clean 2-Pane Runner)
// ---------------------------------------------------------------------------
void TestsView::setupRunTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    // Compact status & build bar
    auto* topBar = new QHBoxLayout();
    topBar->setSpacing(6);

    auto* lblBuild = new QLabel(tr("Build:"), tab);
    lblBuild->setForegroundRole(QPalette::PlaceholderText);
    m_execBuildCombo = new QComboBox(tab);
    m_execBuildCombo->setMinimumWidth(160);
    m_execBuildCombo->setMaximumWidth(240);

    m_btnAddBuild = new QPushButton(IconProvider::add(), QString(), tab);
    m_btnAddBuild->setToolTip(tr("Add Build to Selected Test Plan"));
    m_btnAddBuild->setFixedWidth(28);
    m_btnAddBuild->setEnabled(false);

    m_execProgressBar = new QProgressBar(tab);
    m_execProgressBar->setFixedWidth(150);
    m_execProgressBar->setTextVisible(true);
    m_execProgressBar->setFormat(tr("%p% Passed"));

    m_execProgressLabel = new QLabel(tab);
    m_execProgressLabel->setMinimumWidth(0);
    m_execProgressLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    topBar->addWidget(lblBuild);
    topBar->addWidget(m_execBuildCombo);
    topBar->addWidget(m_btnAddBuild);
    topBar->addSpacing(12);
    topBar->addWidget(m_execProgressBar);
    topBar->addWidget(m_execProgressLabel, 1);
    lay->addLayout(topBar);

    auto* split = new QSplitter(Qt::Horizontal, tab);
    split->setObjectName(QStringLiteral("TestsRunSplitter"));
    split->setChildrenCollapsible(false);

    // Left: Cases to Execute
    auto* execConn = new ConnectedTreeWidget(split);
    m_execTree = execConn;
    m_execTree->setObjectName(QStringLiteral("TestsExecTree"));
    m_execTree->setIndentation(16);
    m_execTree->setMinimumWidth(160);
    m_execTree->setTextElideMode(Qt::ElideRight);
    m_execTree->setHeaderLabels({tr("ID"), tr("Title"), tr("Result"), tr("Type")});
    m_execTree->setItemDelegateForColumn(2, new BeveledBadgeDelegate(BadgeMode::Status, m_execTree));
    execConn->setHierarchySettingsKey(QStringLiteral("tests/hierarchy_column"));
    execConn->applySavedHierarchyColumn();
    m_execTree->setSortingEnabled(true);
    configureInteractiveHeader(m_execTree->header(), 44);
    m_execTree->header()->setSortIndicatorShown(true);
    m_execTree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    m_execTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_execCols = new ConfigurableColumnsHelper(
        m_execTree->header(), QStringLiteral("tests_exec_tree_v6"), {}, m_execTree);
    split->addWidget(m_execTree);

    // Right: Empty state (0) + Direct Step Runner (1)
    m_runnerStack = new QStackedWidget(split);
    m_runnerStack->setMinimumWidth(260);

    auto* emptyPage = new QWidget(m_runnerStack);
    auto* eLay = new QVBoxLayout(emptyPage);
    auto* eLbl = new QLabel(tr("Select a test case"), emptyPage);
    eLbl->setAlignment(Qt::AlignCenter);
    eLbl->setForegroundRole(QPalette::PlaceholderText);
    eLay->addStretch();
    eLay->addWidget(eLbl);
    eLay->addStretch();
    m_runnerStack->addWidget(emptyPage);

    auto* runnerW = new QWidget(m_runnerStack);
    auto* rLay = new QVBoxLayout(runnerW);
    rLay->setContentsMargins(6, 0, 0, 0);
    rLay->setSpacing(6);

    // Compact 1-line title header
    auto* hdrRow = new QHBoxLayout();
    m_runnerTitleLabel = new QLabel(runnerW);
    m_runnerTitleLabel->setMinimumWidth(0);
    m_runnerTitleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont tf = m_runnerTitleLabel->font();
    tf.setBold(true);
    tf.setPointSize(tf.pointSize() + 1);
    m_runnerTitleLabel->setFont(tf);
    auto* btnOpenEd = new QPushButton(IconProvider::editPage(), tr("Open Editor"), runnerW);
    hdrRow->addWidget(m_runnerTitleLabel, 1);
    hdrRow->addWidget(btnOpenEd);
    rLay->addLayout(hdrRow);

    // Optional 1-line preconditions/equipment strip (hidden when empty)
    m_runnerContextLabel = new QLabel(runnerW);
    m_runnerContextLabel->setMinimumWidth(0);
    m_runnerContextLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_runnerContextLabel->setWordWrap(true);
    m_runnerContextLabel->setForegroundRole(QPalette::PlaceholderText);
    m_runnerContextLabel->setVisible(false);
    rLay->addWidget(m_runnerContextLabel);

    // Compact single-row execution context strip
    auto* metaFrame = new QFrame(runnerW);
    metaFrame->setMinimumWidth(0);
    metaFrame->setFrameShape(QFrame::StyledPanel);
    metaFrame->setFrameShadow(QFrame::Plain);
    auto* metaLay = new QHBoxLayout(metaFrame);
    metaLay->setContentsMargins(6, 4, 6, 4);
    metaLay->setSpacing(6);

    m_runnerSerialEdit = new QLineEdit(metaFrame);
    m_runnerSerialEdit->setMinimumWidth(36);
    m_runnerSerialEdit->setPlaceholderText(tr("Unit / Serial"));
    m_runnerTesterEdit = new QLineEdit(defaultTesterName(), metaFrame);
    m_runnerTesterEdit->setMinimumWidth(36);
    m_runnerTesterEdit->setPlaceholderText(tr("Tester"));
    m_runnerEnvEdit = new QLineEdit(metaFrame);
    m_runnerEnvEdit->setMinimumWidth(36);
    m_runnerEnvEdit->setPlaceholderText(tr("Environment"));
    m_runnerDurationSpin = new QSpinBox(metaFrame);
    m_runnerDurationSpin->setRange(0, 2880);
    m_runnerDurationSpin->setSuffix(tr(" min"));
    m_runnerDurationSpin->setFixedWidth(74);

    auto makeFieldLbl = [&](const QString& text) {
        auto* l = new QLabel(text, metaFrame);
        l->setForegroundRole(QPalette::PlaceholderText);
        return l;
    };
    metaLay->addWidget(makeFieldLbl(tr("Unit:")));
    metaLay->addWidget(m_runnerSerialEdit, 1);
    metaLay->addWidget(makeFieldLbl(tr("Tester:")));
    metaLay->addWidget(m_runnerTesterEdit, 1);
    metaLay->addWidget(makeFieldLbl(tr("Env:")));
    metaLay->addWidget(m_runnerEnvEdit, 1);
    metaLay->addWidget(makeFieldLbl(tr("Duration:")));
    metaLay->addWidget(m_runnerDurationSpin);
    rLay->addWidget(metaFrame);

    // Steps table
    m_runnerStepsTable = new QTableWidget(0, 6, runnerW);
    m_runnerStepsTable->setMinimumWidth(0);
    m_runnerStepsTable->setHorizontalHeaderLabels({
        tr("#"), tr("Action"), tr("Expected Result"),
        tr("Actual Result"), tr("Measured"), tr("Verdict")
    });
    styleCompactTable(m_runnerStepsTable);
    configureInteractiveHeader(m_runnerStepsTable->horizontalHeader(), 32);
    m_runnerStepsTable->setColumnWidth(0, 36);
    m_runnerStepsTable->setColumnWidth(1, 220);
    m_runnerStepsTable->setColumnWidth(2, 180);
    m_runnerStepsTable->setColumnWidth(3, 220);
    m_runnerStepsTable->setColumnWidth(4, 100);
    m_runnerStepsTable->setColumnWidth(5, 100);
    rLay->addWidget(m_runnerStepsTable, 1);

    // Compact notes box
    m_runnerNotesEdit = new QTextEdit(runnerW);
    m_runnerNotesEdit->setMaximumHeight(46);
    m_runnerNotesEdit->setPlaceholderText(tr("Notes..."));
    rLay->addWidget(m_runnerNotesEdit);

    // Direct, self-explanatory action bar
    auto* actionBar = new QHBoxLayout();
    actionBar->setSpacing(4);
    auto* btnPass = new QPushButton(IconProvider::testResult(QStringLiteral("Pass")), tr("Pass"), runnerW);
    auto* btnFail = new QPushButton(IconProvider::testResult(QStringLiteral("Fail")), tr("Fail"), runnerW);
    auto* btnBlocked = new QPushButton(IconProvider::testResult(QStringLiteral("Blocked")), tr("Blocked"), runnerW);
    auto* btnSaveSteps = new QPushButton(IconProvider::save(), tr("Save"), runnerW);
    btnSaveSteps->setToolTip(tr("Save step verdicts"));
    m_runnerStatusLabel = new QLabel(runnerW);
    m_runnerStatusLabel->setMinimumWidth(0);
    m_runnerStatusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_runnerStatusLabel->setForegroundRole(QPalette::PlaceholderText);

    auto* btnAttachEv = new QPushButton(IconProvider::attachment(), tr("Evidence"), runnerW);
    btnAttachEv->setToolTip(tr("Attach evidence file"));
    auto* btnReportBug = new QPushButton(IconProvider::workItemType(QStringLiteral("Defect")), tr("Defect"), runnerW);
    btnReportBug->setToolTip(tr("Report defect"));

    actionBar->addWidget(btnPass);
    actionBar->addWidget(btnFail);
    actionBar->addWidget(btnBlocked);
    actionBar->addWidget(btnSaveSteps);
    actionBar->addSpacing(6);
    actionBar->addWidget(m_runnerStatusLabel, 1);
    actionBar->addWidget(btnAttachEv);
    actionBar->addWidget(btnReportBug);
    rLay->addLayout(actionBar);

    m_runnerStack->addWidget(runnerW);
    m_runnerStack->setCurrentIndex(0);
    split->addWidget(m_runnerStack);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({340, 860});
    lay->addWidget(split, 1);

    // Connections
    connect(m_execBuildCombo, &QComboBox::currentIndexChanged, this, &TestsView::rebuildExecutionTree);
    connect(m_btnAddBuild, &QPushButton::clicked, this, &TestsView::promptQuickAddBuild);
    connect(btnOpenEd, &QPushButton::clicked, this, [this]() {
        if (!m_runnerCaseId.isEmpty()) emit requestOpenArtifactEditor(m_runnerCaseId);
    });

    connect(m_execTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur || cur->data(0, kRoleIsSuite).toBool()) return;
        const QString tcId = cur->data(0, kRoleNodeId).toString();
        loadCaseIntoExecutionRunner(tcId);
        emit artifactSelected(tcId);
    });
    connect(m_execTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item || item->data(0, kRoleIsSuite).toBool()) return;
        const QString tcId = item->data(0, kRoleNodeId).toString();
        if (!tcId.isEmpty()) emit requestOpenArtifactEditor(tcId);
    });
    connect(m_execTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* it = m_execTree->itemAt(pos);
        QMenu menu(this);
        if (it && !it->data(0, kRoleIsSuite).toBool()) {
            const QString tcId = it->data(0, kRoleNodeId).toString();
            menu.addAction(IconProvider::editPage(), tr("Open Editor"), this, [this, tcId]() {
                emit requestOpenArtifactEditor(tcId);
            });
            menu.addAction(IconProvider::workItemType(QStringLiteral("Defect")), tr("Report Defect..."), this, [this, tcId]() {
                reportDefectFromFailure(tcId);
            });
            menu.addSeparator();
        }
        menu.addAction(tr("Configure Columns..."), this, [this, pos]() {
            m_execCols->showColumnsMenu(m_execTree->viewport()->mapToGlobal(pos));
        });
        menu.exec(m_execTree->viewport()->mapToGlobal(pos));
    });

    connect(btnPass,      &QPushButton::clicked, this, [this]() { recordExecutionWithStatus(QStringLiteral("Pass")); });
    connect(btnFail,      &QPushButton::clicked, this, [this]() { recordExecutionWithStatus(QStringLiteral("Fail")); });
    connect(btnBlocked,   &QPushButton::clicked, this, [this]() { recordExecutionWithStatus(QStringLiteral("Blocked")); });
    connect(btnSaveSteps, &QPushButton::clicked, this, [this]() { recordExecutionWithStatus(); });
    connect(btnAttachEv,  &QPushButton::clicked, this, &TestsView::attachEvidenceToLastExecution);
    connect(btnReportBug, &QPushButton::clicked, this, [this]() { reportDefectFromFailure(); });
}

// ---------------------------------------------------------------------------
// Tab 2: Test Plans (Clean Full-Width Table + Modal Edit Dialog)
// ---------------------------------------------------------------------------
void TestsView::setupPlansTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);

    m_plansTable = new QTableWidget(0, 8, tab);
    m_plansTable->setHorizontalHeaderLabels({
        tr("ID"), tr("Title"), tr("Milestone"), tr("Builds"),
        tr("Cases"), tr("Pass Rate"), tr("Project"), tr("Type")
    });
    styleCompactTable(m_plansTable);
    m_plansTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_plansTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_plansTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    configureInteractiveHeader(m_plansTable->horizontalHeader(), 40);
    m_plansTable->setContextMenuPolicy(Qt::CustomContextMenu);
    m_plansCols = new ConfigurableColumnsHelper(
        m_plansTable->horizontalHeader(), QStringLiteral("tests_plans_table_v5"), {6}, m_plansTable);
    lay->addWidget(m_plansTable, 1);

    connect(m_plansTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || !m_plansTable->item(row, 0)) return;
        openPlanDialog(m_plansTable->item(row, 0)->text());
    });

    connect(m_plansTable, &QTableWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int row = m_plansTable->rowAt(pos.y());
        QMenu menu(this);
        if (row >= 0 && m_plansTable->item(row, 0)) {
            const QString planId = m_plansTable->item(row, 0)->text();
            menu.addAction(IconProvider::editPage(), tr("Edit Test Plan..."), this, [this, planId]() {
                openPlanDialog(planId);
            });
            menu.addAction(IconProvider::testRun(), tr("Run This Plan"), this, [this, planId]() {
                const int idx = m_planFilterCombo->findData(planId);
                if (idx >= 0) m_planFilterCombo->setCurrentIndex(idx);
                m_tabs->setCurrentIndex(1);
            });
            menu.addAction(IconProvider::testCase(), tr("Show Assigned Cases"), this, [this, planId]() {
                const int idx = m_planFilterCombo->findData(planId);
                if (idx >= 0) m_planFilterCombo->setCurrentIndex(idx);
                m_tabs->setCurrentIndex(0);
            });
            menu.addSeparator();
            menu.addAction(IconProvider::del(), tr("Delete Test Plan"), this, [this, planId]() {
                deletePlan(planId);
            });
            menu.addSeparator();
        }
        menu.addAction(IconProvider::testPlan(), tr("New Test Plan..."), this, &TestsView::promptNewPlan);
        menu.addSeparator();
        menu.addAction(tr("Configure Columns..."), this, [this, pos]() {
            m_plansCols->showColumnsMenu(m_plansTable->viewport()->mapToGlobal(pos));
        });
        menu.exec(m_plansTable->viewport()->mapToGlobal(pos));
    });
}

// ---------------------------------------------------------------------------
// Tab 3: Execution History (Clean Full-Width Table + Details Dialog)
// ---------------------------------------------------------------------------
void TestsView::setupHistoryTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);

    m_historyTable = new QTableWidget(0, 10, tab);
    m_historyTable->setHorizontalHeaderLabels({
        tr("Execution ID"), tr("Test Case"), tr("Test Plan"), tr("Build"),
        tr("Unit / Serial"), tr("Tester"), tr("Result"), tr("Date"), tr("Project"), tr("Type")
    });
    m_historyTable->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, m_historyTable));
    styleCompactTable(m_historyTable);
    m_historyTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_historyTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_historyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    configureInteractiveHeader(m_historyTable->horizontalHeader(), 40);
    m_historyTable->setContextMenuPolicy(Qt::CustomContextMenu);
    m_historyCols = new ConfigurableColumnsHelper(
        m_historyTable->horizontalHeader(), QStringLiteral("tests_history_table_v5"), {8}, m_historyTable);
    lay->addWidget(m_historyTable, 1);

    connect(m_historyTable, &QTableWidget::currentCellChanged, this, [this](int row, int, int, int) {
        if (row < 0 || !m_historyTable->item(row, 1)) return;
        const QString tcId = m_historyTable->item(row, 1)->data(Qt::UserRole).toString();
        if (!tcId.isEmpty()) emit artifactSelected(tcId);
    });

    connect(m_historyTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || !m_historyTable->item(row, 0)) return;
        openExecutionDetailsDialog(m_historyTable->item(row, 0)->text());
    });

    connect(m_historyTable, &QTableWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int row = m_historyTable->rowAt(pos.y());
        QMenu menu(this);
        if (row >= 0 && m_historyTable->item(row, 0) && m_historyTable->item(row, 1)) {
            const QString execId = m_historyTable->item(row, 0)->text();
            const QString tcId = m_historyTable->item(row, 1)->data(Qt::UserRole).toString();
            menu.addAction(IconProvider::inspector(), tr("View Details..."), this, [this, execId]() {
                openExecutionDetailsDialog(execId);
            });
            menu.addAction(IconProvider::editPage(), tr("Open Test Case"), this, [this, tcId]() {
                if (!tcId.isEmpty()) emit requestOpenArtifactEditor(tcId);
            });
            menu.addAction(IconProvider::testRun(), tr("Run Test Again"), this, [this, tcId]() {
                m_tabs->setCurrentIndex(1);
                loadCaseIntoExecutionRunner(tcId);
            });
            menu.addAction(IconProvider::workItemType(QStringLiteral("Defect")), tr("Report Defect..."), this, [this, tcId]() {
                reportDefectFromFailure(tcId);
            });
            menu.addSeparator();
        }
        menu.addAction(tr("Configure Columns..."), this, [this, pos]() {
            m_historyCols->showColumnsMenu(m_historyTable->viewport()->mapToGlobal(pos));
        });
        menu.exec(m_historyTable->viewport()->mapToGlobal(pos));
    });
}

// ---------------------------------------------------------------------------
// Data Loading, Refresh & Shared Helpers
// ---------------------------------------------------------------------------
void TestsView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void TestsView::selectArtifact(const QString& id) {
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
                m_tabs->setCurrentIndex(0);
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
            rebuildAllViews();
            trySelect();
        }
    }
}

void TestsView::refresh() {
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

    rebuildPlanFilterCombo();
    rebuildExecBuildCombo();
    if (m_filterBar) {
        QMap<QString, QStringList> suggestions;
        for (const auto& tc : m_cases) {
            suggestions[QStringLiteral("id")].append(tc.id);
            suggestions[QStringLiteral("title")].append(tc.title);
            suggestions[QStringLiteral("discipline")].append(tc.discipline);
            suggestions[QStringLiteral("owner")].append(tc.owner);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(tc.projectPath));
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

void TestsView::rebuildAllViews() {
    rebuildCasesTree();
    rebuildExecutionTree();
    rebuildPlansTable();
    rebuildHistoryTable();
}

QString TestsView::activePlanFilterId() const {
    return m_planFilterCombo ? m_planFilterCombo->currentData().toString() : QString();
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

QString TestsView::latestResultForCase(const QString& tcId, const QString& planId, const QString& buildId) const {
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
    return latestStatus;
}

bool TestsView::matchesCustomFilter(const TestCase& tc,
                                    const QString& resultStatus,
                                    const QSet<QString>& suspectIds,
                                    const AutoTagConfig& tagCfg,
                                    const LinkTagSummary& linkSummary) const {
    if (!m_filterBar || !m_filterBar->hasActiveFilters()) return true;
    const QString projLabel = m_ws ? m_ws->projectDisplayLabel(tc.projectPath) : tc.projectPath;
    const auto autoTags = AutoTagEngine::evaluateTestCase(
        tc, tagCfg, linkSummary.linkedIds.contains(tc.id), linkSummary.suspectIds.contains(tc.id));
    const QString tagsText = AutoTagEngine::toFilterText(AutoTagEngine::mergeTags(tc.tags, autoTags));
    return m_filterBar->matches([&](const QString& key) -> QString {
        if (key == QLatin1String("id"))         return tc.id;
        if (key == QLatin1String("title"))      return tc.title;
        if (key == QLatin1String("result"))     return resultStatus;
        if (key == QLatin1String("priority"))   return tc.importance;
        if (key == QLatin1String("testType"))   return tc.executionType;
        if (key == QLatin1String("discipline")) return tc.discipline;
        if (key == QLatin1String("owner"))      return tc.owner;
        if (key == QLatin1String("project"))    return projLabel;
        if (key == QLatin1String("tags"))       return tagsText;
        if (key == QLatin1String("hasSuspect")) return suspectIds.contains(tc.id) ? QStringLiteral("true") : QStringLiteral("false");
        return {};
    });
}

// ---------------------------------------------------------------------------
// Tab 0 Logic: Test Cases
// ---------------------------------------------------------------------------
void TestsView::rebuildCasesTree() {
    const bool wasSorting = m_casesTree->isSortingEnabled();
    m_casesTree->setSortingEnabled(false);
    m_casesTree->clear();
    if (!m_ws || !m_ws->isOpen()) {
        m_casesTree->setSortingEnabled(wasSorting);
        return;
    }

    const QString planId = activePlanFilterId();
    const QSet<QString> planAllowed = allowedCaseIdsForPlan(planId);
    const QString q = m_globalFilterEdit->text().trimmed().toLower();
    const int colIdx = (m_tabs && m_tabs->currentIndex() == 0 && m_filterFieldCombo)
        ? m_filterFieldCombo->currentData().toInt()
        : -1;
    const bool flatList = AppSettings::testsFlatList();
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const bool isFiltered = !planId.isEmpty() || !q.isEmpty() || useCustomFilter;
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    auto badgesForCase = [&](const TestCase& tc) -> QList<TagBadge> {
        const auto autoTags = AutoTagEngine::evaluateTestCase(
            tc, tagCfg, linkSummary.linkedIds.contains(tc.id), linkSummary.suspectIds.contains(tc.id));
        return AutoTagEngine::mergeTags(tc.tags, autoTags);
    };
    m_casesTree->setRootIsDecorated(!flatList);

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

    QList<TestCase> matchedCases;
    QSet<QString> neededSuites;
    for (const auto& tc : m_cases) {
        if (!planId.isEmpty() && !planAllowed.contains(tc.id)) continue;

        const QString lastRes = latestResultForCase(tc.id, planId);
        const QString projLabel = m_ws->projectDisplayLabel(tc.projectPath);
        const QString statusSteps = AppSettings::testsShowStepCount()
            ? QStringLiteral("%1 (%2)").arg(tc.status).arg(tc.steps.size())
            : tc.status;
        const QString plansStr = plansByCase.value(tc.id).join(QStringLiteral(", "));

        if (!q.isEmpty()) {
            auto colText = [&](int col) -> QString {
                switch (col) {
                case 0: return tc.id;
                case 1: return tc.title;
                case 2: return projLabel;
                case 3: return tc.importance;
                case 4: return tc.testLevel;
                case 5: return statusSteps;
                case 6: return lastRes;
                case 7: return plansStr;
                case 8: return tc.executionType.trimmed().isEmpty() ? tr("Test Case") : tc.executionType;
                case 9: return AutoTagEngine::toPlainText(badgesForCase(tc));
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
        if (!matchesCustomFilter(tc, lastRes, suspectIds, tagCfg, linkSummary)) continue;

        matchedCases.append(tc);
        if (!flatList && !tc.suiteId.isEmpty()) {
            QString cur = tc.suiteId;
            QSet<QString> guard;
            while (!cur.isEmpty() && suiteById.contains(cur) && !guard.contains(cur)) {
                guard.insert(cur);
                neededSuites.insert(cur);
                cur = suiteById.value(cur).parentSuiteId;
            }
        }
    }

    const bool boldSuites = AppSettings::testsBoldSuites();
    const QFont suiteFont = AppSettings::makeBoldFont(m_casesTree->font());
    QMap<QString, QTreeWidgetItem*> suiteNodes;
    if (!flatList) {
        for (const auto& s : m_suites) {
            if (isFiltered && !neededSuites.contains(s.id)) continue;
            auto* item = new SortableTreeWidgetItem();
            item->setText(0, s.id);
            item->setIcon(0, IconProvider::testSuite());
            item->setText(1, s.title);
            item->setText(2, m_ws->projectDisplayLabel(s.projectPath));
            item->setText(3, QStringLiteral("—"));
            item->setText(4, QStringLiteral("—"));
            item->setText(5, tr("Suite"));
            item->setText(6, QStringLiteral("—"));
            item->setText(7, QStringLiteral("—"));
            item->setText(8, tr("Test Suite"));
            item->setIcon(8, IconProvider::testSuite());
            item->setData(0, kRoleNodeId, s.id);
            item->setData(0, kRoleIsSuite, true);
            if (boldSuites) {
                item->setFont(0, suiteFont);
                item->setFont(1, suiteFont);
            }
            suiteNodes.insert(s.id, item);
        }

        for (const auto& s : m_suites) {
            if (!suiteNodes.contains(s.id)) continue;
            if (!s.parentSuiteId.isEmpty() && suiteNodes.contains(s.parentSuiteId) && s.parentSuiteId != s.id) {
                suiteNodes[s.parentSuiteId]->addChild(suiteNodes[s.id]);
            } else {
                m_casesTree->addTopLevelItem(suiteNodes[s.id]);
            }
        }
    }

    for (const auto& tc : matchedCases) {
        const QString lastRes = latestResultForCase(tc.id, planId);
        const QString projLabel = m_ws->projectDisplayLabel(tc.projectPath);
        const QString statusSteps = AppSettings::testsShowStepCount()
            ? QStringLiteral("%1 (%2)").arg(tc.status).arg(tc.steps.size())
            : tc.status;
        const QString plansStr = plansByCase.value(tc.id).join(QStringLiteral(", "));

        auto* item = new SortableTreeWidgetItem();
        item->setText(0, tc.id);
        item->setIcon(0, IconProvider::testCase());
        item->setText(1, tc.title);
        item->setText(2, projLabel);
        item->setText(3, tc.importance);
        item->setText(4, tc.testLevel);
        item->setText(5, statusSteps);
        item->setText(6, lastRes);
        item->setIcon(6, IconProvider::testResult(lastRes));
        item->setText(7, plansStr.isEmpty() ? QStringLiteral("—") : plansStr);
        item->setText(8, tc.executionType.trimmed().isEmpty() ? tr("Test Case") : tc.executionType);
        item->setIcon(8, IconProvider::testCase());
        TagPillDelegate::setBadges(item, 9, badgesForCase(tc));

        const QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, tc.id);
        item->setToolTip(0, tip);
        item->setToolTip(1, tip);
        item->setData(0, kRoleNodeId, tc.id);
        item->setData(0, kRoleIsSuite, false);

        if (!flatList && !tc.suiteId.isEmpty() && suiteNodes.contains(tc.suiteId)) {
            suiteNodes[tc.suiteId]->addChild(item);
        } else {
            m_casesTree->addTopLevelItem(item);
        }
    }

    if (!flatList) m_casesTree->expandAll();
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
}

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
    m_tabs->setCurrentIndex(0);
    refresh();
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
    levelCombo->addItems(testLevels());
    levelCombo->setCurrentText(QStringLiteral("System"));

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
    form->addRow(tr("Execution Method *:"), execCombo);
    form->addRow(QString(), hintLbl);
    form->addRow(tr("Execution Detail:"), execDetailEdit);

    auto adaptExec = [&]() {
        const QString et = execCombo->currentData().toString();
        hintLbl->setText(testCaseExecutionGuidance(et));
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
    tc.testLevel = levelCombo->currentText();
    tc.executionType = execCombo->currentData().toString();
    if (!activeDetailKey.isEmpty() && !execDetailEdit->text().trimmed().isEmpty()) {
        tc.typeFields.insert(activeDetailKey, execDetailEdit->text().trimmed());
    }
    tc.steps.append({1, tr("Apply test stimulus"), {}, tr("System responds within specification")});
    m_ws->saveTestCase(m_projectPath, tc);

    // If a specific Test Plan is active in the toolbar, automatically include the new case in it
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
        if (m_selectedCaseId == id) m_selectedCaseId.clear();
        if (m_runnerCaseId == id) {
            m_runnerCaseId.clear();
            m_runnerStack->setCurrentIndex(0);
        }
        refresh();
    } else {
        for (const auto& s : m_suites) {
            if (s.id != id) continue;
            if (QMessageBox::question(this, tr("Delete Test Suite"),
                                      tr("Delete Test Suite %1?").arg(s.id)) != QMessageBox::Yes) return;
            m_ws->deleteTestSuite(s.projectPath, s.id);
            if (m_selectedSuiteId == id) m_selectedSuiteId.clear();
            refresh();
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
}

// ---------------------------------------------------------------------------
// Tab 1 Logic: Run Tests
// ---------------------------------------------------------------------------
void TestsView::rebuildExecBuildCombo() {
    const QString prevBuild = m_execBuildCombo->currentData().toString();
    const QString planId = activePlanFilterId();
    QSignalBlocker blocker(m_execBuildCombo);
    m_execBuildCombo->clear();

    bool hasPlan = false;
    if (!planId.isEmpty()) {
        for (const auto& p : m_plans) {
            if (p.id == planId) {
                hasPlan = true;
                for (const auto& b : p.builds) {
                    m_execBuildCombo->addItem(QStringLiteral("%1 (%2)").arg(b.name, b.id), b.id);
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
    m_btnAddBuild->setEnabled(hasPlan);
}

void TestsView::rebuildExecutionTree() {
    const bool wasSorting = m_execTree->isSortingEnabled();
    m_execTree->setSortingEnabled(false);
    m_execTree->clear();

    const QString planId = activePlanFilterId();
    const QString buildId = m_execBuildCombo->currentData().toString();
    const QSet<QString> allowedCases = allowedCaseIdsForPlan(planId);
    const bool flatList = AppSettings::testsFlatList();
    m_execTree->setRootIsDecorated(!flatList);

    const bool boldSuites = AppSettings::testsBoldSuites();
    const QFont suiteFont = AppSettings::makeBoldFont(m_execTree->font());
    QMap<QString, QTreeWidgetItem*> suiteNodes;
    if (!flatList) {
        for (const auto& s : m_suites) {
            auto* item = new SortableTreeWidgetItem();
            item->setText(0, s.id);
            item->setIcon(0, IconProvider::testSuite());
            item->setText(1, s.title);
            item->setText(2, QStringLiteral("—"));
            item->setText(3, tr("Test Suite"));
            item->setIcon(3, IconProvider::testSuite());
            item->setData(0, kRoleNodeId, s.id);
            item->setData(0, kRoleIsSuite, true);
            if (boldSuites) {
                item->setFont(0, suiteFont);
                item->setFont(1, suiteFont);
            }
            suiteNodes.insert(s.id, item);
        }
    }

    int total = 0, passed = 0, failed = 0, blocked = 0;
    QTreeWidgetItem* firstCaseItem = nullptr;
    QTreeWidgetItem* activeCaseItem = nullptr;

    const QString q = m_globalFilterEdit->text().trimmed().toLower();
    const int colIdx = (m_tabs && m_tabs->currentIndex() == 1 && m_filterFieldCombo)
        ? m_filterFieldCombo->currentData().toInt()
        : -1;
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws ? m_ws->collectLinkTagSummary() : LinkTagSummary{};

    QSet<QString> suspectIds;
    if (useCustomFilter && m_ws && m_ws->isOpen()) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    QMap<QString, TestSuite> suiteById;
    for (const auto& s : m_suites) suiteById.insert(s.id, s);
    QSet<QString> neededSuites;

    for (const auto& tc : m_cases) {
        if (!planId.isEmpty() && !allowedCases.contains(tc.id)) continue;
        const QString status = latestResultForCase(tc.id, planId, buildId);
        if (!q.isEmpty()) {
            auto execColText = [&](int col) -> QString {
                switch (col) {
                case 0: return tc.id;
                case 1: return tc.title;
                case 2: return status;
                case 3: return tc.executionType.trimmed().isEmpty() ? tr("Test Case") : tc.executionType;
                default: return {};
                }
            };
            bool match = false;
            if (colIdx >= 0) {
                match = execColText(colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_execTree->columnCount(); ++c) {
                    if (m_execTree->isColumnHidden(c)) continue;
                    if (execColText(c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (!matchesCustomFilter(tc, status, suspectIds, tagCfg, linkSummary)) continue;

        ++total;
        if (status == QLatin1String("Pass")) ++passed;
        else if (status == QLatin1String("Fail")) ++failed;
        else if (status == QLatin1String("Blocked")) ++blocked;

        auto* item = new SortableTreeWidgetItem();
        item->setText(0, tc.id);
        item->setIcon(0, IconProvider::testCase());
        item->setText(1, tc.title);
        item->setText(2, status);
        item->setIcon(2, IconProvider::testResult(status));
        item->setText(3, tc.executionType.trimmed().isEmpty() ? tr("Test Case") : tc.executionType);
        item->setIcon(3, IconProvider::testCase());
        item->setData(0, kRoleNodeId, tc.id);
        item->setData(0, kRoleIsSuite, false);
        const QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, tc.id);
        item->setToolTip(0, tip);
        item->setToolTip(1, tip);

        if (!flatList && !tc.suiteId.isEmpty() && suiteNodes.contains(tc.suiteId)) {
            suiteNodes[tc.suiteId]->addChild(item);
            QString cur = tc.suiteId;
            QSet<QString> guard;
            while (!cur.isEmpty() && suiteById.contains(cur) && !guard.contains(cur)) {
                guard.insert(cur);
                neededSuites.insert(cur);
                cur = suiteById.value(cur).parentSuiteId;
            }
        } else {
            m_execTree->addTopLevelItem(item);
        }
        if (!firstCaseItem) firstCaseItem = item;
        if (tc.id == m_runnerCaseId) activeCaseItem = item;
    }

    if (!flatList) {
        for (const auto& s : m_suites) {
            auto* node = suiteNodes[s.id];
            if (neededSuites.contains(s.id)) {
                if (!s.parentSuiteId.isEmpty() && suiteNodes.contains(s.parentSuiteId) &&
                    neededSuites.contains(s.parentSuiteId) && s.parentSuiteId != s.id) {
                    suiteNodes[s.parentSuiteId]->addChild(node);
                } else {
                    m_execTree->addTopLevelItem(node);
                }
            } else {
                delete node;
            }
        }
        m_execTree->expandAll();
    }

    m_execTree->setSortingEnabled(wasSorting);
    if (m_execCols && m_execCols->hasSavedWidths()) {
        m_execCols->applySavedWidths();
    } else {
        auto doFit = [&]() {
            m_execTree->resizeColumnToContents(0);
            m_execTree->resizeColumnToContents(2);
            m_execTree->resizeColumnToContents(3);
            m_execTree->setColumnWidth(0, qBound(70, m_execTree->columnWidth(0), 115));
            m_execTree->setColumnWidth(2, qBound(68, m_execTree->columnWidth(2), 110));
            m_execTree->setColumnWidth(3, qBound(70, m_execTree->columnWidth(3), 110));
            const int vpW = m_execTree->viewport() ? m_execTree->viewport()->width() : 0;
            m_execTree->setColumnWidth(1, std::max(180, vpW - m_execTree->columnWidth(0) - m_execTree->columnWidth(2) - m_execTree->columnWidth(3) - 8));
        };
        if (m_execCols) m_execCols->runWithoutSaving(doFit);
        else doFit();
    }

    const int notRun = total - passed - failed - blocked;
    m_execProgressBar->setRange(0, qMax(1, total));
    m_execProgressBar->setValue(passed);
    m_execProgressLabel->setText(
        tr("Pass: %1  ·  Fail: %2  ·  Blocked: %3  ·  Not Run: %4")
            .arg(passed).arg(failed).arg(blocked).arg(notRun));

    if (activeCaseItem) {
        const QSignalBlocker b(m_execTree);
        m_execTree->setCurrentItem(activeCaseItem);
    } else if (firstCaseItem && m_runnerCaseId.isEmpty()) {
        m_execTree->setCurrentItem(firstCaseItem);
    } else if (total == 0) {
        m_runnerCaseId.clear();
        m_runnerStack->setCurrentIndex(0);
    }
}

void TestsView::loadCaseIntoExecutionRunner(const QString& testCaseId) {
    m_runnerCaseId = testCaseId;
    m_lastSavedExecutionId.clear();
    m_runnerStatusLabel->clear();

    if (!m_ws || testCaseId.isEmpty()) {
        m_runnerStack->setCurrentIndex(0);
        return;
    }
    const auto tcOpt = m_ws->findTestCaseById(testCaseId);
    if (!tcOpt) {
        m_runnerStack->setCurrentIndex(0);
        return;
    }

    m_runnerStack->setCurrentIndex(1);
    const TestCase& tc = *tcOpt;

    m_runnerTitleLabel->setText(QStringLiteral("%1 — %2  (v%3)").arg(tc.id, tc.title, tc.version));

    QStringList ctxParts;
    if (!tc.preconditions.trimmed().isEmpty()) {
        ctxParts.append(tr("Preconditions: %1").arg(tc.preconditions.trimmed()));
    }
    if (!tc.testEquipment.isEmpty()) {
        ctxParts.append(tr("Equipment: %1").arg(tc.testEquipment.join(QStringLiteral(", "))));
    }
    m_runnerContextLabel->setText(ctxParts.join(QStringLiteral("   ·   ")));
    m_runnerContextLabel->setVisible(!ctxParts.isEmpty());

    m_runnerDurationSpin->setValue(tc.estimatedDurationMin);
    m_runnerNotesEdit->clear();

    m_runnerStepsTable->setRowCount(tc.steps.size());
    for (int i = 0; i < tc.steps.size(); ++i) {
        const auto& st = tc.steps[i];
        auto* numIt = new QTableWidgetItem(QString::number(i + 1));
        numIt->setFlags(numIt->flags() & ~Qt::ItemIsEditable);
        auto* actIt = new QTableWidgetItem(st.action);
        actIt->setFlags(actIt->flags() & ~Qt::ItemIsEditable);
        auto* expIt = new QTableWidgetItem(st.expectedResult);
        expIt->setFlags(expIt->flags() & ~Qt::ItemIsEditable);

        m_runnerStepsTable->setItem(i, 0, numIt);
        m_runnerStepsTable->setItem(i, 1, actIt);
        m_runnerStepsTable->setItem(i, 2, expIt);
        m_runnerStepsTable->setItem(i, 3, new QTableWidgetItem());
        m_runnerStepsTable->setItem(i, 4, new QTableWidgetItem());

        auto* resCombo = new QComboBox(m_runnerStepsTable);
        resCombo->addItems(testExecutionStatuses());
        resCombo->setCurrentText(QStringLiteral("Pass"));
        m_runnerStepsTable->setCellWidget(i, 5, resCombo);
    }
}

void TestsView::recordExecutionWithStatus(const QString& forcedOverallStatus) {
    if (!m_ws || m_runnerCaseId.isEmpty()) return;

    const auto tcOpt = m_ws->findTestCaseById(m_runnerCaseId);
    if (!tcOpt) return;

    TestExecution ex;
    const QString prefix = projectPrefixFor(m_ws, tcOpt->projectPath);
    ex.id = m_ws->repo().nextArtifactId(tcOpt->projectPath, prefix, QStringLiteral("TEX"), QStringLiteral("tests/executions"));
    ex.testCaseId = tcOpt->id;
    ex.testCaseVersion = tcOpt->version;
    ex.testPlanId = activePlanFilterId();
    ex.buildId = m_execBuildCombo->currentData().toString();
    ex.executedBy = m_runnerTesterEdit->text().trimmed();
    ex.uutId = m_runnerSerialEdit->text().trimmed();
    ex.environmentUsed = m_runnerEnvEdit->text().trimmed();
    ex.actualDurationMin = m_runnerDurationSpin->value();
    ex.summaryNotes = m_runnerNotesEdit->toPlainText();

    bool anyFail = false;
    bool anyBlocked = false;
    bool allPass = (m_runnerStepsTable->rowCount() > 0);

    for (int i = 0; i < m_runnerStepsTable->rowCount(); ++i) {
        auto* combo = qobject_cast<QComboBox*>(m_runnerStepsTable->cellWidget(i, 5));
        QString stepStatus = combo ? combo->currentText() : QStringLiteral("Pass");
        if (forcedOverallStatus == QLatin1String("Pass")) {
            stepStatus = QStringLiteral("Pass");
            if (combo) combo->setCurrentText(stepStatus);
        }
        if (stepStatus == QLatin1String("Fail")) { anyFail = true; allPass = false; }
        else if (stepStatus == QLatin1String("Blocked")) { anyBlocked = true; allPass = false; }
        else if (stepStatus != QLatin1String("Pass")) { allPass = false; }

        TestStepResult sr;
        sr.stepNumber = i + 1;
        sr.actualResult = m_runnerStepsTable->item(i, 3) ? m_runnerStepsTable->item(i, 3)->text() : QString();
        sr.measuredValue = m_runnerStepsTable->item(i, 4) ? m_runnerStepsTable->item(i, 4)->text() : QString();
        sr.status = stepStatus;
        ex.stepResults.append(sr);
    }

    if (!forcedOverallStatus.isEmpty()) {
        ex.overallStatus = forcedOverallStatus;
    } else if (anyFail) {
        ex.overallStatus = QStringLiteral("Fail");
    } else if (anyBlocked) {
        ex.overallStatus = QStringLiteral("Blocked");
    } else if (allPass) {
        ex.overallStatus = QStringLiteral("Pass");
    } else {
        ex.overallStatus = QStringLiteral("NotRun");
    }

    m_ws->saveTestExecution(tcOpt->projectPath, ex);
    m_lastSavedExecutionId = ex.id;
    refresh();
    m_runnerStatusLabel->setText(tr("Saved %1 (%2)").arg(ex.id, ex.overallStatus));
}

void TestsView::attachEvidenceToLastExecution() {
    if (!m_ws || m_runnerCaseId.isEmpty()) return;
    const QString file = QFileDialog::getOpenFileName(this, tr("Attach Evidence"));
    if (file.isEmpty()) return;
    const QString targetId = m_lastSavedExecutionId.isEmpty() ? m_runnerCaseId : m_lastSavedExecutionId;
    m_ws->attachFileToArtifact(targetId, file, true);
    m_runnerStatusLabel->setText(tr("Attached to %1").arg(targetId));
}

void TestsView::reportDefectFromFailure(const QString& explicitCaseId) {
    const QString tcId = explicitCaseId.isEmpty() ? m_runnerCaseId : explicitCaseId;
    if (!m_ws || tcId.isEmpty()) return;
    const auto tcOpt = m_ws->findTestCaseById(tcId);
    if (!tcOpt) return;

    WorkItem defect;
    const QString prefix = projectPrefixFor(m_ws, tcOpt->projectPath);
    defect.id = m_ws->repo().nextArtifactId(tcOpt->projectPath, prefix, QStringLiteral("DEF"), QStringLiteral("tasks"));
    defect.workItemType = QStringLiteral("Defect");
    defect.summary = tr("Test Failure: %1 — %2").arg(tcOpt->id, tcOpt->title);
    defect.priority = QStringLiteral("P2-High");
    defect.severity = QStringLiteral("Critical");
    defect.foundIn = m_execBuildCombo->currentText();
    defect.environment = m_runnerEnvEdit->text().trimmed();
    defect.description = tr("Test Case: %1\nUnit: %2\nNotes:\n%3")
        .arg(tcOpt->id, m_runnerSerialEdit->text().trimmed(), m_runnerNotesEdit->toPlainText());
    m_ws->saveWorkItem(tcOpt->projectPath, defect);
    m_ws->addLink(defect.id, tcOpt->id, QStringLiteral("relates_to"));
    emit requestOpenNewArtifactEditor(defect.id);
}

void TestsView::promptQuickAddBuild() {
    const QString planId = activePlanFilterId();
    if (!m_ws || planId.isEmpty()) return;
    auto tpOpt = m_ws->findTestPlanById(planId);
    if (!tpOpt) return;

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Add Build"));
    auto* form = new QFormLayout(&dlg);
    auto* idEd = new QLineEdit(QStringLiteral("BUILD-%1").arg(tpOpt->builds.size() + 1, 2, 10, QLatin1Char('0')), &dlg);
    auto* nameEd = new QLineEdit(&dlg);
    auto* hwEd = new QLineEdit(&dlg);
    auto* fwEd = new QLineEdit(&dlg);
    auto* dateEd = new QLineEdit(QDate::currentDate().toString(Qt::ISODate), &dlg);
    form->addRow(tr("Build ID *:"), idEd);
    form->addRow(tr("Name *:"), nameEd);
    form->addRow(tr("Hardware Rev:"), hwEd);
    form->addRow(tr("Firmware / SW:"), fwEd);
    form->addRow(tr("Date:"), dateEd);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (idEd->text().trimmed().isEmpty() || nameEd->text().trimmed().isEmpty()) return;
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    tpOpt->builds.append({
        idEd->text().trimmed(), nameEd->text().trimmed(),
        dateEd->text().trimmed(), hwEd->text().trimmed(), fwEd->text().trimmed(), {}
    });
    m_ws->saveTestPlan(tpOpt->projectPath, *tpOpt);
    refresh();
    const int idx = m_execBuildCombo->findData(idEd->text().trimmed());
    if (idx >= 0) m_execBuildCombo->setCurrentIndex(idx);
}

// ---------------------------------------------------------------------------
// Tab 2 Logic: Test Plans
// ---------------------------------------------------------------------------
void TestsView::rebuildPlansTable() {
    const QString q = m_globalFilterEdit->text().trimmed().toLower();
    const int colIdx = (m_tabs && m_tabs->currentIndex() == 2 && m_filterFieldCombo)
        ? m_filterFieldCombo->currentData().toInt()
        : -1;

    m_plansTable->setSortingEnabled(false);
    m_plansTable->setRowCount(0);

    for (const auto& p : m_plans) {
        int passed = 0;
        int failed = 0;
        for (const QString& tcId : p.testCaseIds) {
            const QString res = latestResultForCase(tcId, p.id);
            if (res == QLatin1String("Pass")) ++passed;
            else if (res == QLatin1String("Fail")) ++failed;
        }
        const int total = p.testCaseIds.size();
        const int pct = total > 0 ? (passed * 100 / total) : 0;
        const QString progressText = QStringLiteral("%1% (%2/%3)").arg(pct).arg(passed).arg(total);
        const QString projLabel = m_ws ? m_ws->projectDisplayLabel(p.projectPath) : p.projectPath;

        if (!q.isEmpty()) {
            auto planColText = [&](int col) -> QString {
                switch (col) {
                case 0: return p.id;
                case 1: return p.title;
                case 2: return p.milestoneId;
                case 3: return QString::number(p.builds.size());
                case 4: return QString::number(total);
                case 5: return progressText;
                case 6: return projLabel;
                case 7: return tr("Test Plan");
                default: return {};
                }
            };
            bool match = false;
            if (colIdx >= 0) {
                match = planColText(colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_plansTable->columnCount(); ++c) {
                    if (m_plansTable->isColumnHidden(c)) continue;
                    if (planColText(c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }

        const int row = m_plansTable->rowCount();
        m_plansTable->insertRow(row);
        m_plansTable->setItem(row, 0, new QTableWidgetItem(IconProvider::testPlan(), p.id));
        m_plansTable->setItem(row, 1, new QTableWidgetItem(p.title));
        m_plansTable->setItem(row, 2, new QTableWidgetItem(p.milestoneId));
        m_plansTable->setItem(row, 3, new QTableWidgetItem(QString::number(p.builds.size())));
        m_plansTable->setItem(row, 4, new QTableWidgetItem(QString::number(total)));
        auto* progIt = new QTableWidgetItem(progressText);
        if (AppSettings::testsColorizeResults() && total > 0) {
            if (failed > 0) {
                progIt->setBackground(statusBgColor(QStringLiteral("Fail")));
                progIt->setForeground(Qt::black);
            } else if (passed == total) {
                progIt->setBackground(statusBgColor(QStringLiteral("Pass")));
                progIt->setForeground(Qt::black);
            }
        }
        m_plansTable->setItem(row, 5, progIt);
        m_plansTable->setItem(row, 6, new QTableWidgetItem(projLabel));
        m_plansTable->setItem(row, 7, new QTableWidgetItem(IconProvider::testPlan(), tr("Test Plan")));
    }

    m_plansTable->setSortingEnabled(true);
    if (m_plansCols && m_plansCols->hasSavedWidths()) {
        m_plansCols->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTableColumns(m_plansTable, 1, 240);
        };
        if (m_plansCols) m_plansCols->runWithoutSaving(doFit);
        else doFit();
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
    tp.builds.append({
        QStringLiteral("BUILD-01"),
        buildEd->text().trimmed().isEmpty() ? tr("Initial Build") : buildEd->text().trimmed(),
        QDate::currentDate().toString(Qt::ISODate), QStringLiteral("Rev A"), QStringLiteral("0.1.0"), {}
    });
    m_ws->saveTestPlan(m_projectPath, tp);
    m_tabs->setCurrentIndex(2);
    refresh();
}

void TestsView::openPlanDialog(const QString& planId) {
    if (!m_ws || planId.isEmpty()) return;
    auto tpOpt = m_ws->findTestPlanById(planId);
    if (!tpOpt) return;
    TestPlan plan = *tpOpt;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("%1 — %2").arg(plan.id, plan.title));
    dlg.resize(680, 480);
    auto* root = new QVBoxLayout(&dlg);

    auto* tabs = new QTabWidget(&dlg);

    // Dialog Tab 0: Details
    auto* detTab = new QWidget(tabs);
    auto* form = new QFormLayout(detTab);
    auto* titleEd = new QLineEdit(plan.title, detTab);
    auto* msEd    = new QLineEdit(plan.milestoneId, detTab);
    auto* scopeEd = new QTextEdit(detTab); scopeEd->setPlainText(plan.scope); scopeEd->setMaximumHeight(80);
    auto* entryEd = new QTextEdit(detTab); entryEd->setPlainText(plan.entryCriteria); entryEd->setMaximumHeight(65);
    auto* exitEd  = new QTextEdit(detTab); exitEd->setPlainText(plan.exitCriteria); exitEd->setMaximumHeight(65);
    form->addRow(tr("Title *:"), titleEd);
    form->addRow(tr("Milestone:"), msEd);
    form->addRow(tr("Scope:"), scopeEd);
    form->addRow(tr("Entry Criteria:"), entryEd);
    form->addRow(tr("Exit Criteria:"), exitEd);
    tabs->addTab(detTab, IconProvider::testPlan(), tr("Details"));

    // Dialog Tab 1: Test Cases (checkable suite tree)
    auto* casesTab = new QWidget(tabs);
    auto* cLay = new QVBoxLayout(casesTab);
    auto* cBar = new QHBoxLayout();
    auto* caseFilterEd = new QLineEdit(casesTab);
    caseFilterEd->setPlaceholderText(tr("Filter test cases..."));
    caseFilterEd->setClearButtonEnabled(true);
    auto* btnSelAll = new QPushButton(tr("Select All"), casesTab);
    auto* btnSelNone = new QPushButton(tr("Clear"), casesTab);
    cBar->addWidget(caseFilterEd, 1);
    cBar->addWidget(btnSelAll);
    cBar->addWidget(btnSelNone);
    cLay->addLayout(cBar);

    auto* caseTree = new QTreeWidget(casesTab);
    caseTree->setHeaderLabels({tr("Suite / Test Case"), tr("Project")});
    configureInteractiveHeader(caseTree->header(), 40);
    caseTree->setColumnWidth(0, 280);
    caseTree->setColumnWidth(1, 110);
    const QSet<QString> assigned(plan.testCaseIds.begin(), plan.testCaseIds.end());
    QMap<QString, QTreeWidgetItem*> suiteNodes;
    for (const auto& s : m_suites) {
        auto* item = new QTreeWidgetItem();
        item->setText(0, QStringLiteral("%1 — %2").arg(s.id, s.title));
        item->setIcon(0, IconProvider::testSuite());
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
        item->setIcon(0, IconProvider::testCase());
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
    tabs->addTab(casesTab, IconProvider::testCase(), tr("Test Cases (%1)").arg(plan.testCaseIds.size()));

    // Dialog Tab 2: Builds
    auto* buildsTab = new QWidget(tabs);
    auto* bLay = new QVBoxLayout(buildsTab);
    auto* bBar = new QHBoxLayout();
    auto* btnAddB = new QPushButton(IconProvider::add(), tr("Add Build"), buildsTab);
    auto* btnRemB = new QPushButton(IconProvider::del(), tr("Remove"), buildsTab);
    bBar->addWidget(btnAddB);
    bBar->addWidget(btnRemB);
    bBar->addStretch();
    bLay->addLayout(bBar);

    auto* bTable = new QTableWidget(0, 5, buildsTab);
    bTable->setHorizontalHeaderLabels({tr("Build ID"), tr("Name"), tr("Hardware Rev"), tr("Firmware / SW"), tr("Date")});
    styleCompactTable(bTable);
    bTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    configureInteractiveHeader(bTable->horizontalHeader(), 40);
    bTable->setColumnWidth(0, 100);
    bTable->setColumnWidth(1, 220);
    bTable->setColumnWidth(2, 110);
    bTable->setColumnWidth(3, 110);
    bTable->setColumnWidth(4, 110);
    for (const auto& b : plan.builds) {
        const int r = bTable->rowCount();
        bTable->insertRow(r);
        bTable->setItem(r, 0, new QTableWidgetItem(b.id));
        bTable->setItem(r, 1, new QTableWidgetItem(b.name));
        bTable->setItem(r, 2, new QTableWidgetItem(b.hardwareRev));
        bTable->setItem(r, 3, new QTableWidgetItem(b.firmwareRev));
        bTable->setItem(r, 4, new QTableWidgetItem(b.releaseDate));
    }
    bLay->addWidget(bTable, 1);

    connect(btnAddB, &QPushButton::clicked, &dlg, [bTable]() {
        const int r = bTable->rowCount();
        bTable->insertRow(r);
        bTable->setItem(r, 0, new QTableWidgetItem(QStringLiteral("BUILD-%1").arg(r + 1, 2, 10, QLatin1Char('0'))));
        bTable->setItem(r, 1, new QTableWidgetItem(QObject::tr("New Build")));
        bTable->setItem(r, 2, new QTableWidgetItem());
        bTable->setItem(r, 3, new QTableWidgetItem());
        bTable->setItem(r, 4, new QTableWidgetItem(QDate::currentDate().toString(Qt::ISODate)));
        bTable->editItem(bTable->item(r, 1));
    });
    connect(btnRemB, &QPushButton::clicked, &dlg, [bTable]() {
        const int r = bTable->currentRow();
        if (r >= 0) bTable->removeRow(r);
    });
    tabs->addTab(buildsTab, IconProvider::testBuild(), tr("Builds (%1)").arg(plan.builds.size()));

    root->addWidget(tabs, 1);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    root->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEd->text().trimmed().isEmpty()) {
            tabs->setCurrentIndex(0);
            titleEd->setFocus();
            return;
        }
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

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

    plan.builds.clear();
    for (int r = 0; r < bTable->rowCount(); ++r) {
        const QString bid = bTable->item(r, 0) ? bTable->item(r, 0)->text().trimmed() : QString();
        const QString bname = bTable->item(r, 1) ? bTable->item(r, 1)->text().trimmed() : QString();
        if (bid.isEmpty() && bname.isEmpty()) continue;
        plan.builds.append({
            bid.isEmpty() ? QStringLiteral("BUILD-%1").arg(r + 1, 2, 10, QLatin1Char('0')) : bid,
            bname.isEmpty() ? bid : bname,
            bTable->item(r, 4) ? bTable->item(r, 4)->text().trimmed() : QString(),
            bTable->item(r, 2) ? bTable->item(r, 2)->text().trimmed() : QString(),
            bTable->item(r, 3) ? bTable->item(r, 3)->text().trimmed() : QString(),
            {}
        });
    }

    m_ws->saveTestPlan(plan.projectPath, plan);
    refresh();
}

void TestsView::deletePlan(const QString& planId) {
    if (!m_ws || planId.isEmpty()) return;
    const auto tp = m_ws->findTestPlanById(planId);
    if (!tp) return;
    if (QMessageBox::question(this, tr("Delete Test Plan"),
                              tr("Delete Test Plan %1?").arg(tp->id)) != QMessageBox::Yes) return;
    m_ws->deleteTestPlan(tp->projectPath, tp->id);
    refresh();
}

// ---------------------------------------------------------------------------
// Tab 3 Logic: Execution History
// ---------------------------------------------------------------------------
void TestsView::rebuildHistoryTable() {
    const QString planId = activePlanFilterId();
    const QString q = m_globalFilterEdit->text().trimmed().toLower();
    const int colIdx = (m_tabs && m_tabs->currentIndex() == 3 && m_filterFieldCombo)
        ? m_filterFieldCombo->currentData().toInt()
        : -1;
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws ? m_ws->collectLinkTagSummary() : LinkTagSummary{};

    QSet<QString> suspectIds;
    if (useCustomFilter && m_ws && m_ws->isOpen()) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    QMap<QString, TestCase> caseMap;
    for (const auto& c : m_cases) caseMap.insert(c.id, c);

    m_historyTable->setSortingEnabled(false);
    m_historyTable->setRowCount(0);

    for (const auto& ex : m_execs) {
        if (!planId.isEmpty() && ex.testPlanId != planId) continue;

        const TestCase tc = caseMap.value(ex.testCaseId);
        const QString tcLabel = tc.id.isEmpty()
            ? ex.testCaseId
            : QStringLiteral("%1 — %2").arg(ex.testCaseId, tc.title);
        const QString dateStr = ex.executedAt.left(10);
        const QString projLabel = m_ws ? m_ws->projectDisplayLabel(ex.projectPath) : ex.projectPath;

        if (!q.isEmpty()) {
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
                case 8: return projLabel;
                case 9: return tr("Test Execution");
                default: return {};
                }
            };
            bool match = false;
            if (colIdx >= 0) {
                match = histColText(colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_historyTable->columnCount(); ++c) {
                    if (m_historyTable->isColumnHidden(c)) continue;
                    if (histColText(c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (useCustomFilter) {
            TestCase proxy = tc;
            if (proxy.id.isEmpty()) proxy.id = ex.testCaseId;
            if (proxy.owner.isEmpty()) proxy.owner = ex.executedBy;
            if (proxy.projectPath.isEmpty()) proxy.projectPath = ex.projectPath;
            if (!matchesCustomFilter(proxy, ex.overallStatus, suspectIds, tagCfg, linkSummary)) continue;
        }

        const int row = m_historyTable->rowCount();
        m_historyTable->insertRow(row);
        m_historyTable->setItem(row, 0, new QTableWidgetItem(ex.id));
        auto* tcIt = new QTableWidgetItem(IconProvider::testCase(), tcLabel);
        tcIt->setData(Qt::UserRole, ex.testCaseId);
        m_historyTable->setItem(row, 1, tcIt);
        m_historyTable->setItem(row, 2, new QTableWidgetItem(ex.testPlanId));
        m_historyTable->setItem(row, 3, new QTableWidgetItem(ex.buildId));
        m_historyTable->setItem(row, 4, new QTableWidgetItem(ex.uutId));
        m_historyTable->setItem(row, 5, new QTableWidgetItem(ex.executedBy));
        auto* resIt = new QTableWidgetItem(ex.overallStatus);
        m_historyTable->setItem(row, 6, resIt);
        m_historyTable->setItem(row, 7, new QTableWidgetItem(dateStr));
        m_historyTable->setItem(row, 8, new QTableWidgetItem(projLabel));
        m_historyTable->setItem(row, 9, new QTableWidgetItem(IconProvider::testRun(), tr("Test Execution")));
    }

    m_historyTable->setSortingEnabled(true);
    m_historyTable->sortItems(7, Qt::DescendingOrder);
    if (m_historyCols && m_historyCols->hasSavedWidths()) {
        m_historyCols->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTableColumns(m_historyTable, 1, 240);
        };
        if (m_historyCols) m_historyCols->runWithoutSaving(doFit);
        else doFit();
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

    auto* stTable = new QTableWidget(ex.stepResults.size(), 5, &dlg);
    stTable->setHorizontalHeaderLabels({tr("#"), tr("Action"), tr("Actual Result"), tr("Measured"), tr("Verdict")});
    stTable->setItemDelegateForColumn(4, new BeveledBadgeDelegate(BadgeMode::Status, stTable));
    styleCompactTable(stTable);
    stTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    configureInteractiveHeader(stTable->horizontalHeader(), 32);
    stTable->setColumnWidth(0, 36);
    stTable->setColumnWidth(1, 220);
    stTable->setColumnWidth(2, 200);
    stTable->setColumnWidth(3, 100);
    stTable->setColumnWidth(4, 160);
    for (int i = 0; i < ex.stepResults.size(); ++i) {
        const auto& sr = ex.stepResults[i];
        QString actionText;
        if (tcOpt && i < tcOpt->steps.size()) actionText = tcOpt->steps[i].action;
        stTable->setItem(i, 0, new QTableWidgetItem(QString::number(sr.stepNumber)));
        stTable->setItem(i, 1, new QTableWidgetItem(actionText));
        stTable->setItem(i, 2, new QTableWidgetItem(sr.actualResult));
        stTable->setItem(i, 3, new QTableWidgetItem(sr.measuredValue));
        stTable->setItem(i, 4, new QTableWidgetItem(sr.status));
    }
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
