#include "ui/MainWindow.h"
#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/IconProvider.h"
#include "ui/common/PopupWindowHeader.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/dialogs/ProjectPropertiesDialog.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/dashboard/WidgetCatalogDrawer.h"
#include "ui/docks/ArtifactEditorDock.h"
#include "ui/docks/ArtifactInspectorDock.h"
#include "ui/docks/OutlineDock.h"
#include "ui/docks/TestRunnerDock.h"
#include "ui/docks/ViewsDock.h"
#include "ui/docks/WorkbenchBottomDock.h"
#include "ui/docks/WorkbenchDockTitleBar.h"
#include "ui/editors/ArtifactEditorWidget.h"
#include "ui/views/FmeaView.h"
#include "ui/views/LifecycleView.h"
#include "ui/views/ProjectHomeView.h"
#include "ui/views/RequirementsView.h"
#include "ui/views/ScheduleView.h"
#include "ui/views/TasksView.h"
#include "ui/views/TestsView.h"
#include "ui/views/TraceabilityView.h"
#include "ui/views/WikiView.h"

#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFileDialog>
#include <QFocusEvent>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QContextMenuEvent>
#include <QMenu>
#include <QTabBar>
#include <QDockWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>
#include <utility>

namespace plm {

namespace {
constexpr int kQaRoleKind    = Qt::UserRole;
constexpr int kQaRolePayload = Qt::UserRole + 1;
constexpr int kQaKindHeader   = 0;
constexpr int kQaKindCommand  = 1;
constexpr int kQaKindProject  = 2;
constexpr int kQaKindArtifact = 3;

QString escapeTabMnemonics(QString text) {
    text.replace(QLatin1Char('&'), QStringLiteral("&&"));
    return text;
}

class FlexibleCenterStack : public QStackedWidget {
public:
    using QStackedWidget::QStackedWidget;
    QSize minimumSizeHint() const override { return QSize(240, 160); }
    QSize sizeHint() const override { return QSize(820, 600); }
};

class WorkspaceDockWidget : public QDockWidget {
public:
    using QDockWidget::QDockWidget;
    QSize minimumSizeHint() const override { return QSize(240, 160); }
    QSize sizeHint() const override { return QSize(860, 560); }
};
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent),
      m_ws(new WorkspaceService(this)) {
    installGlobalPopupHeaderFilter(QCoreApplication::instance());
    installEventFilter(this);
    setWindowTitle(tr("Advanced-PLM — Hardware & Software Engineering Management"));
    resize(1420, 880);

    // Classic Eclipse docking: nested & tabbed docks across all areas with North (top) tabs everywhere.
    setDockOptions(QMainWindow::AllowNestedDocks |
                   QMainWindow::AllowTabbedDocks);
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
    setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);

    m_centerStack = new FlexibleCenterStack(this);
    m_centerStack->setObjectName(QStringLiteral("WorkspaceCenterStack"));

    m_welcomeWidget = new QWidget(m_centerStack);
    auto* wOuter = new QVBoxLayout(m_welcomeWidget);
    wOuter->addStretch(1);

    auto* wBox = new QWidget(m_welcomeWidget);
    wBox->setFixedWidth(340);
    auto* wLay = new QVBoxLayout(wBox);
    wLay->setContentsMargins(0, 0, 0, 0);
    wLay->setSpacing(10);

    auto* titleLbl = new QLabel(tr("Advanced-PLM"), wBox);
    QFont tf = AppSettings::makeBoldFont(titleLbl->font());
    tf.setPointSizeF(tf.pointSizeF() + 6.0);
    titleLbl->setFont(tf);
    titleLbl->setAlignment(Qt::AlignCenter);
    wLay->addWidget(titleLbl);

    auto* sep = new QFrame(wBox);
    sep->setFrameShape(QFrame::HLine);
    sep->setFrameShadow(QFrame::Sunken);
    wLay->addWidget(sep);

    auto* wBtns = new QHBoxLayout();
    wBtns->setSpacing(8);
    auto* btnWNew = new QPushButton(IconProvider::add(), tr("New Project..."), wBox);
    auto* btnWOpen = new QPushButton(IconProvider::project(), tr("Open Project..."), wBox);
    btnWNew->setMinimumHeight(28);
    btnWOpen->setMinimumHeight(28);
    wBtns->addWidget(btnWNew, 1);
    wBtns->addWidget(btnWOpen, 1);
    wLay->addLayout(wBtns);

    m_recentContainer = new QWidget(wBox);
    auto* recLay = new QVBoxLayout(m_recentContainer);
    recLay->setContentsMargins(0, 8, 0, 0);
    recLay->setSpacing(4);
    auto* recLbl = new QLabel(tr("Recent Projects"), m_recentContainer);
    recLbl->setForegroundRole(QPalette::PlaceholderText);
    recLay->addWidget(recLbl);

    m_recentList = new QListWidget(m_recentContainer);
    m_recentList->setMaximumHeight(132);
    m_recentList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recentList->setTextElideMode(Qt::ElideMiddle);
    recLay->addWidget(m_recentList);
    wLay->addWidget(m_recentContainer);

    auto* wCenterRow = new QHBoxLayout();
    wCenterRow->addStretch(1);
    wCenterRow->addWidget(wBox);
    wCenterRow->addStretch(1);
    wOuter->addLayout(wCenterRow);
    wOuter->addStretch(1);

    connect(m_recentList, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const QString path = item->data(Qt::UserRole).toString();
        if (!path.isEmpty()) openWorkspacePath(path);
    });
    refreshRecentProjectsList();

    m_projectHomeView = new ProjectHomeView(m_ws, m_centerStack);
    m_lifecycleView = new LifecycleView(m_ws, m_centerStack);
    m_lifecycleView->setGlobalScopeManaged(true);
    m_tasksView = new TasksView(m_ws, m_centerStack);
    m_tasksView->setGlobalScopeManaged(true);
    m_scheduleView = new ScheduleView(m_ws, m_centerStack);
    m_scheduleView->setGlobalScopeManaged(true);
    m_reqView = new RequirementsView(m_ws, m_centerStack);
    m_reqView->setExternalOutlineManaged(true);
    m_reqView->setGlobalScopeManaged(true);
    m_testsView = new TestsView(m_ws, m_centerStack);
    m_testsView->setGlobalScopeManaged(true);
    m_fmeaView = new FmeaView(m_ws, m_centerStack);
    m_fmeaView->setGlobalScopeManaged(true);
    m_traceabilityView = new TraceabilityView(m_ws, m_centerStack);
    m_wikiView = new WikiView(m_ws, m_centerStack);

    m_centerStack->addWidget(m_welcomeWidget);     // 0
    m_centerStack->addWidget(m_projectHomeView);   // 1
    m_centerStack->addWidget(m_lifecycleView);     // 2
    m_centerStack->addWidget(m_tasksView);         // 4
    m_centerStack->addWidget(m_reqView);           // 5
    m_centerStack->addWidget(m_testsView);         // 6
    m_centerStack->addWidget(m_fmeaView);          // 7
    m_centerStack->addWidget(m_wikiView);          // 8
    m_centerStack->addWidget(m_scheduleView);      // 9
    m_centerStack->addWidget(m_traceabilityView);  // 10

    // All-docking workbench: the central Workspace page itself is a first-class native QDockWidget
    // hosting m_centerStack directly, tabifiable/splittable alongside every ArtifactEditorDock.
    // All default docks live inside ONE unified nested split tree (anchored in LeftDockWidgetArea)
    // so there is zero ghost centralWidget void and every splitter drags 1:1 in both directions.
    setCentralWidget(nullptr);
    m_workspaceDock = new WorkspaceDockWidget(tr("Workspace"), this);
    m_workspaceDock->setObjectName(QStringLiteral("WorkspaceDock"));
    installWorkbenchDockTitleBar(m_workspaceDock, Qt::LeftDockWidgetArea);
    m_workspaceDock->setMinimumSize(240, 160);
    m_workspaceDock->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_workspaceDock->setWidget(m_centerStack);

    // Docks: Side/bottom docks hidden on startup (Welcome screen); WorkspaceDock stays visible
    m_explorerDock = new ProjectExplorerDock(m_ws, this);
    m_viewsDock = new ViewsDock(m_ws, this);
    m_outlineDock = new OutlineDock(m_ws, this);
    m_inspectorDock = new ArtifactInspectorDock(m_ws, this);
    m_bottomDock = new WorkbenchBottomDock(m_ws, this);
    m_widgetCatalogDock = new WidgetCatalogDrawer(this);

    addDockWidget(Qt::LeftDockWidgetArea, m_explorerDock);
    splitDockWidget(m_explorerDock, m_workspaceDock, Qt::Horizontal);
    splitDockWidget(m_workspaceDock, m_inspectorDock, Qt::Horizontal);
    splitDockWidget(m_explorerDock, m_viewsDock, Qt::Vertical);
    tabifyDockWidget(m_viewsDock, m_outlineDock);
    m_viewsDock->raise();
    m_bottomDock->dockAndTabifyBelow(this, m_workspaceDock);
    addDockWidget(Qt::BottomDockWidgetArea, m_widgetCatalogDock);
    m_workspaceDock->show();
    m_explorerDock->hide();
    m_viewsDock->hide();
    m_outlineDock->hide();
    m_inspectorDock->hide();
    m_bottomDock->hideAll();
    m_widgetCatalogDock->hide();

    setupMenusAndToolbar();
    setupStatusBar();

    m_gitRefreshTimer = new QTimer(this);
    m_gitRefreshTimer->setSingleShot(true);
    m_gitRefreshTimer->setInterval(500);
    connect(m_gitRefreshTimer, &QTimer::timeout, this, &MainWindow::runGitStatusRefresh);

    // Wire signals
    connect(m_workspaceDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (!visible || m_applyingDockState || m_navigatingHistory) return;
        if (!m_activeEditorId.isEmpty()) {
            auto* edDock = m_openEditorDocks.value(m_activeEditorId, nullptr);
            if (!edDock || !edDock->isFloating()) {
                activateWorkspaceDock(true);
            }
        }
    });
    connect(m_workspaceDock, &QDockWidget::topLevelChanged, this, [this](bool) {
        if (!m_workspaceDock) return;
        const QString rawTitle = (m_ws && m_ws->isOpen()) ? shortModuleTitle(m_currentModule) : tr("Workspace");
        m_workspaceDock->setWindowTitle(m_workspaceDock->isFloating() ? rawTitle : escapeTabMnemonics(rawTitle));
        if (auto* act = m_workspaceDock->toggleViewAction()) {
            act->setText(tr("Workspace"));
        }
    });

    connect(btnWNew, &QPushButton::clicked, this, &MainWindow::onNewWorkspace);
    connect(btnWOpen, &QPushButton::clicked, this, &MainWindow::onOpenWorkspace);

    connect(m_explorerDock, &ProjectExplorerDock::projectSelected, this, [this](const QString& projPath) {
        switchModule(projPath, m_currentModule);
    });
    connect(m_explorerDock, &ProjectExplorerDock::moduleSelected, this, [this](const QString& projPath, ModuleKind kind) {
        switchModule(projPath, kind);
    });
    connect(m_viewsDock, &ViewsDock::moduleSelected, this, [this](ModuleKind kind) {
        if (m_ws && m_ws->isOpen()) {
            switchModule(m_currentProjectPath, kind);
        }
    });
    connect(m_explorerDock, &ProjectExplorerDock::requestNewSubproject, this, &MainWindow::onNewSubproject);
    connect(m_explorerDock, &ProjectExplorerDock::requestRenameSubproject, this, &MainWindow::onRenameSubproject);
    connect(m_explorerDock, &ProjectExplorerDock::requestDeleteSubproject, this, &MainWindow::onDeleteSubproject);
    connect(m_explorerDock, &ProjectExplorerDock::requestProjectProperties, this, &MainWindow::onShowProjectProperties);

    // Classic Eclipse OutlineDock wiring (v2: full bidirectional wiring across all 14 modules)
    connect(m_outlineDock, &OutlineDock::requirementSpecSelected, m_reqView, &RequirementsView::selectSpecFromOutline);
    connect(m_outlineDock, &OutlineDock::requirementHeadingSelected, m_reqView, &RequirementsView::selectHeadingFromOutline);
    connect(m_outlineDock, &OutlineDock::requestOpenRequirementHeading, m_reqView, &RequirementsView::openHeadingEditorFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewSpec, m_reqView, &RequirementsView::promptNewSpecFromOutline);
    connect(m_outlineDock, &OutlineDock::requestRenameSpec, m_reqView, &RequirementsView::promptRenameSpecFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteSpec, m_reqView, &RequirementsView::deleteSpecFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewHeading, this, [this](const QString& specId, const QString& parentReqId) {
        if (m_reqView) m_reqView->promptNewRequirementFromOutline(specId, parentReqId, true);
    });
    connect(m_outlineDock, &OutlineDock::requestNewRequirement, this, [this](const QString& specId, const QString& parentReqId) {
        if (m_reqView) m_reqView->promptNewRequirementFromOutline(specId, parentReqId, false);
    });
    connect(m_outlineDock, &OutlineDock::requestExportSpec, m_reqView, &RequirementsView::exportSpecFromOutline);

    connect(m_outlineDock, &OutlineDock::testAllSelected, m_testsView, &TestsView::selectAllFromOutline);
    connect(m_outlineDock, &OutlineDock::testPlanSelected, m_testsView, &TestsView::selectPlanFromOutline);
    connect(m_outlineDock, &OutlineDock::testSuiteSelected, m_testsView, &TestsView::selectSuiteFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewTestPlan, m_testsView, &TestsView::promptNewPlanFromOutline);
    connect(m_outlineDock, &OutlineDock::requestEditTestPlan, m_testsView, &TestsView::editPlanFromOutline);
    connect(m_outlineDock, &OutlineDock::requestAddBuildToPlan, m_testsView, &TestsView::addBuildFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteTestPlan, m_testsView, &TestsView::deletePlanFromOutline);
    connect(m_outlineDock, &OutlineDock::requestRunTestPlan, m_testsView, &TestsView::runPlanFromOutline);
    connect(m_outlineDock, &OutlineDock::requestRunTestSuite, m_testsView, &TestsView::runSuiteFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewTestCase, m_testsView, &TestsView::promptNewTestCaseFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewTestSuite, m_testsView, &TestsView::promptNewSuiteFromOutline);
    connect(m_outlineDock, &OutlineDock::requestRenameTestSuite, m_testsView, &TestsView::promptRenameSuiteFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteTestSuite, m_testsView, &TestsView::deleteSuiteFromOutline);

    connect(m_outlineDock, &OutlineDock::wikiHeadingSelected, m_wikiView, &WikiView::scrollToHeading);
    connect(m_outlineDock, &OutlineDock::wikiPageSelected, m_wikiView, &WikiView::selectPageByIdOrPath);
    connect(m_outlineDock, &OutlineDock::requestNewWikiPage, m_wikiView, &WikiView::promptNewPageFromOutline);
    connect(m_outlineDock, &OutlineDock::requestEditWikiPage, m_wikiView, &WikiView::editPageFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteWikiPage, m_wikiView, &WikiView::deletePageFromOutline);

    connect(m_outlineDock, &OutlineDock::tasksClearFilterRequested, m_tasksView, &TasksView::clearOutlineFilter);
    connect(m_outlineDock, &OutlineDock::tasksSprintFilterRequested, m_tasksView, &TasksView::filterBySprintFromOutline);
    connect(m_outlineDock, &OutlineDock::tasksEpicFilterRequested, m_tasksView, &TasksView::filterByEpicFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewWorkItem, m_tasksView, &TasksView::promptNewWorkItemFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewChildWorkItem, m_tasksView, &TasksView::promptNewChildWorkItemFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteWorkItem, m_tasksView, &TasksView::deleteWorkItemFromOutline);
    connect(m_outlineDock, &OutlineDock::requestOpenArtifactEditor, this, [this](const QString& id) {
        openArtifactEditorTab(id);
    });

    connect(m_outlineDock, &OutlineDock::ganttItemSelected, m_scheduleView, &ScheduleView::focusItemInGantt);
    connect(m_outlineDock, &OutlineDock::ganttTodayRequested, m_scheduleView, &ScheduleView::scrollGanttToToday);
    connect(m_outlineDock, &OutlineDock::calendarDateSelected, m_scheduleView, &ScheduleView::navigateCalendarToDate);
    connect(m_outlineDock, &OutlineDock::calendarTodayRequested, m_scheduleView, &ScheduleView::navigateCalendarToToday);
    connect(m_outlineDock, &OutlineDock::milestoneSelected, m_scheduleView, &ScheduleView::selectMilestone);
    connect(m_outlineDock, &OutlineDock::sprintSelected, m_scheduleView, &ScheduleView::selectSprint);
    connect(m_outlineDock, &OutlineDock::requestNewMilestone, m_scheduleView, &ScheduleView::promptNewMilestoneFromOutline);
    connect(m_outlineDock, &OutlineDock::requestEditMilestone, m_scheduleView, &ScheduleView::editMilestoneFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteMilestone, m_scheduleView, &ScheduleView::deleteMilestoneFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewSprint, m_scheduleView, &ScheduleView::promptNewSprintFromOutline);
    connect(m_outlineDock, &OutlineDock::requestEditSprint, m_scheduleView, &ScheduleView::editSprintFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteSprint, m_scheduleView, &ScheduleView::deleteSprintFromOutline);
    connect(m_outlineDock, &OutlineDock::requestRolloverSprint, m_scheduleView, &ScheduleView::rolloverSprintFromOutline);

    connect(m_outlineDock, &OutlineDock::artifactActivated, this, &MainWindow::navigateToArtifact);
    connect(m_outlineDock, &OutlineDock::phaseActivated, this, [this](const QString& phaseId) {
        if (m_currentModule != ModuleKind::Lifecycle) {
            switchModule(m_currentProjectPath, ModuleKind::Lifecycle);
        }
        if (m_lifecycleView) m_lifecycleView->selectPhase(phaseId);
    });
    connect(m_outlineDock, &OutlineDock::baselineSelected, this, [this](const QString& id) {
        if (m_currentModule != ModuleKind::Baselines) {
            switchModule(m_currentProjectPath, ModuleKind::Baselines);
        }
        if (m_lifecycleView) m_lifecycleView->selectBaseline(id);
    });
    connect(m_outlineDock, &OutlineDock::requestManagePhases, m_lifecycleView, &LifecycleView::openManagePhasesFromOutline);
    connect(m_outlineDock, &OutlineDock::requestGenerateGateMinutes, m_lifecycleView, &LifecycleView::generateGateMinutesFromOutline);
    connect(m_outlineDock, &OutlineDock::requestCreateBaseline, m_lifecycleView, &LifecycleView::createBaselineFromOutline);
    connect(m_outlineDock, &OutlineDock::requestCompareBaselineVsCurrent, m_lifecycleView, &LifecycleView::compareBaselineVsCurrentFromOutline);
    connect(m_outlineDock, &OutlineDock::requestExportBaseline, m_lifecycleView, &LifecycleView::exportBaselineFromOutline);

    connect(m_outlineDock, &OutlineDock::fmeaAllSelected, m_fmeaView, &FmeaView::selectAllFromOutline);
    connect(m_outlineDock, &OutlineDock::fmeaAnalysisSelected, m_fmeaView, &FmeaView::selectAnalysisFromOutline);
    connect(m_outlineDock, &OutlineDock::fmeaComponentSelected, m_fmeaView, &FmeaView::selectComponentFromOutline);
    connect(m_outlineDock, &OutlineDock::fmeaItemSelected, m_fmeaView, &FmeaView::selectArtifact);
    connect(m_outlineDock, &OutlineDock::fmeaMitigationsSelected, m_fmeaView, &FmeaView::showMitigationsTab);
    connect(m_outlineDock, &OutlineDock::requestNewFmeaWorksheet, m_fmeaView, &FmeaView::promptNewWorksheetFromOutline);
    connect(m_outlineDock, &OutlineDock::requestRenameFmeaSuite, m_fmeaView, &FmeaView::promptRenameAnalysisFromOutline);
    connect(m_outlineDock, &OutlineDock::requestDeleteFmeaSuite, m_fmeaView, &FmeaView::deleteAnalysisFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewFmeaFailureMode, m_fmeaView, &FmeaView::promptNewFailureModeFromOutline);
    connect(m_outlineDock, &OutlineDock::requestNewFmeaMitigation, m_fmeaView, &FmeaView::promptNewMitigationFromOutline);

    connect(m_outlineDock, &OutlineDock::traceabilityResetRequested, m_traceabilityView, &TraceabilityView::clearFocus);
    connect(m_outlineDock, &OutlineDock::traceabilityFocusRequested, m_traceabilityView, &TraceabilityView::focusArtifact);

    connect(m_outlineDock, &OutlineDock::dashboardTabSelected, m_projectHomeView, &ProjectHomeView::selectTab);
    connect(m_outlineDock, &OutlineDock::requestNewDashboardTab, this, [this]() {
        if (m_projectHomeView) m_projectHomeView->addNewTab();
    });

    // Reverse sync: view selections -> OutlineDock
    connect(m_testsView, &TestsView::planSelectionChanged, this, [this](const QString& planId) {
        if (m_outlineDock) m_outlineDock->selectTestPlan(planId);
    });
    connect(m_testsView, &TestsView::suiteSelectionChanged, this, [this](const QString& suiteId) {
        if (m_outlineDock) m_outlineDock->selectTestSuite(suiteId);
    });
    connect(m_testsView, &TestsView::testStructureChanged, this, [this]() {
        if (m_outlineDock) m_outlineDock->refresh();
    });
    connect(m_fmeaView, &FmeaView::analysisSelectionChanged, this, [this](const QString& analysisId) {
        if (m_outlineDock) m_outlineDock->selectFmeaAnalysis(analysisId);
    });
    connect(m_scheduleView, &ScheduleView::sprintSelectionChanged, this, [this](const QString& sprintId) {
        if (m_outlineDock) m_outlineDock->selectSprint(sprintId);
    });
    connect(m_scheduleView, &ScheduleView::milestoneSelectionChanged, this, [this](const QString& milestoneId) {
        if (m_outlineDock) m_outlineDock->selectMilestone(milestoneId);
    });
    connect(m_lifecycleView, &LifecycleView::phaseSelectionChanged, this, [this](const QString& phaseId) {
        if (m_outlineDock) m_outlineDock->selectPhase(phaseId);
    });
    connect(m_lifecycleView, &LifecycleView::baselineSelectionChanged, this, [this](const QString& baselineId) {
        if (m_outlineDock) m_outlineDock->selectBaseline(baselineId);
    });
    connect(m_traceabilityView, &TraceabilityView::focusSelectionChanged, this, [this](const QString& artifactId) {
        if (m_outlineDock) m_outlineDock->selectTraceabilityFocus(artifactId);
    });
    connect(m_projectHomeView, &ProjectHomeView::activeTabChanged, this, [this](int tabIndex) {
        if (m_outlineDock) m_outlineDock->selectDashboardTab(tabIndex);
    });
    connect(m_projectHomeView, &ProjectHomeView::dashboardStructureChanged, this, [this]() {
        if (m_outlineDock && m_projectHomeView) {
            m_outlineDock->setDashboardOutline(m_projectHomeView->dashboardConfig(),
                                               m_projectHomeView->activeTabIndex());
        }
    });

    connect(m_reqView, &RequirementsView::specSelectionChanged, this, [this](const QString& specId) {
        if (m_outlineDock) m_outlineDock->selectRequirementSpec(specId);
        m_activeReqSpecId = specId;
        m_activeReqSpecLabel = resolveReqSpecLabel(specId);
        updateContextStrip();
    });
    connect(m_wikiView, &WikiView::currentPageChanged, this, [this](const QString& title, const QString& markdown) {
        if (m_outlineDock) m_outlineDock->setWikiPageOutline(title, markdown);
        if (m_inspectorDock && m_wikiView) {
            m_inspectorDock->setWikiPageContext(m_wikiView->currentPageArtifactId(), title);
        }
    });

    // Classic Eclipse WorkbenchBottomDock wiring (4 independent tabified docks)
    connect(m_bottomDock, &WorkbenchBottomDock::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(m_bottomDock, &WorkbenchBottomDock::reviewSuspectLinksRequested, this, &MainWindow::onShowSuspectLinksDialog);
    connect(m_bottomDock, &WorkbenchBottomDock::requestGitRefresh, this, [this]() {
        scheduleGitStatusRefresh(true);
    });
    connect(m_bottomDock, &WorkbenchBottomDock::dockVisibilityChanged, this, [this]() {
        saveDockVisibilityPrefs();
    });

    connect(m_inspectorDock, &ArtifactInspectorDock::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(m_inspectorDock, &ArtifactInspectorDock::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });

    connect(m_projectHomeView, &ProjectHomeView::artifactSelected, this, &MainWindow::setActiveArtifactContext);
    connect(m_projectHomeView, &ProjectHomeView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_projectHomeView, &ProjectHomeView::requestOpenSuspectLinks, this, &MainWindow::onShowSuspectLinksDialog);
    connect(m_projectHomeView, &ProjectHomeView::requestJumpToSprints, this, [this]() {
        switchModule(m_currentProjectPath, ModuleKind::Sprints);
    });
    connect(m_projectHomeView, &ProjectHomeView::requestSwitchModule, this, [this](ModuleKind kind) {
        switchModule(m_currentProjectPath, kind);
    });
    connect(m_projectHomeView, &ProjectHomeView::requestSelectProject, this, [this](const QString& projPath) {
        m_explorerDock->selectProject(projPath);
        switchModule(projPath, ModuleKind::ProjectHome);
    });
    connect(m_projectHomeView, &ProjectHomeView::requestLocateArtifact, this, &MainWindow::locateArtifactInModule);
    connect(m_projectHomeView, &ProjectHomeView::requestOpenInTraceability, this, &MainWindow::openArtifactInTraceabilityGraph);
    connect(m_projectHomeView, &ProjectHomeView::requestOpenWikiPage, this, [this](const QString& relPath) {
        switchModule(m_currentProjectPath, ModuleKind::Wiki);
        if (m_wikiView && !relPath.isEmpty()) m_wikiView->selectPageByIdOrPath(relPath);
    });
    connect(m_projectHomeView, &ProjectHomeView::requestShowGitStatus, this, &MainWindow::onShowGitStatusDialog);
    connect(m_projectHomeView, &ProjectHomeView::requestToggleWidgetCatalog, this,
            [this](bool show, int targetCol) {
        if (!m_widgetCatalogDock) return;
        m_widgetCatalogDock->setTargetColumnHint(targetCol);
        if (show) {
            m_widgetCatalogDock->show();
            m_widgetCatalogDock->raise();
        } else {
            m_widgetCatalogDock->hide();
        }
    });
    connect(m_widgetCatalogDock, &WidgetCatalogDrawer::addWidgetRequested, this,
            [this](const QString& typeId, int targetCol) {
        if (m_projectHomeView && m_projectHomeView->isEditMode()) {
            m_projectHomeView->addWidget(typeId, targetCol, -1);
        }
    });
    connect(m_widgetCatalogDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_projectHomeView) {
            m_projectHomeView->setCatalogOpenState(visible);
        }
    });
    connect(m_wikiView, &WikiView::navigateToArtifact, this, &MainWindow::navigateToArtifact);

    connect(m_tasksView, &TasksView::artifactSelected, this, &MainWindow::setActiveArtifactContext);
    connect(m_scheduleView, &ScheduleView::artifactSelected, this, &MainWindow::setActiveArtifactContext);
    connect(m_reqView, &RequirementsView::artifactSelected, this, [this](const QString& id) {
        setActiveArtifactContext(id);
        if (m_outlineDock && m_currentModule == ModuleKind::Requirements) {
            m_outlineDock->selectRequirementHeading(id);
        }
    });
    connect(m_testsView, &TestsView::artifactSelected, this, &MainWindow::setActiveArtifactContext);
    connect(m_fmeaView, &FmeaView::artifactSelected, this, &MainWindow::setActiveArtifactContext);
    connect(m_traceabilityView, &TraceabilityView::artifactSelected, this, &MainWindow::setActiveArtifactContext);
    connect(m_traceabilityView, &TraceabilityView::edgeSelected, this, [this](const IndexedLinkRecord& link) {
        if (m_inspectorDock) m_inspectorDock->setSelectedEdge(link);
    });
    connect(m_traceabilityView, &TraceabilityView::selectionCleared, this, &MainWindow::clearActiveArtifactSelection);

    connect(m_tasksView, &TasksView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_scheduleView, &ScheduleView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_scheduleView, &ScheduleView::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(m_scheduleView, &ScheduleView::requestNavigateToPhase, this, [this](const QString& phaseId) {
        switchModule(m_currentProjectPath, ModuleKind::Lifecycle);
        if (m_lifecycleView) m_lifecycleView->selectPhase(phaseId);
    });
    connect(m_scheduleView, &ScheduleView::requestNavigateToMilestone, this, [this](const QString& milestoneId) {
        switchModule(m_currentProjectPath, ModuleKind::Milestones);
        if (m_scheduleView) m_scheduleView->selectMilestone(milestoneId);
    });
    connect(m_reqView, &RequirementsView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_testsView, &TestsView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_fmeaView, &FmeaView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_fmeaView, &FmeaView::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(m_traceabilityView, &TraceabilityView::openArtifactRequested, this, &MainWindow::navigateToArtifact);

    connect(m_tasksView, &TasksView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });
    connect(m_reqView, &RequirementsView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });
    connect(m_testsView, &TestsView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });
    connect(m_testsView, &TestsView::requestOpenTestRunner, this, &MainWindow::openTestRunnerDock);
    connect(m_fmeaView, &FmeaView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });

    connect(m_lifecycleView, &LifecycleView::lifecycleToggled, this, [this]() {
        m_explorerDock->refresh();
        if (m_outlineDock) m_outlineDock->refresh();
        updateContextStrip();
        updateStatusBar();
    });
    connect(m_lifecycleView, &LifecycleView::artifactSelected, this, &MainWindow::setActiveArtifactContext);
    connect(m_lifecycleView, &LifecycleView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_lifecycleView, &LifecycleView::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(m_lifecycleView, &LifecycleView::requestNavigateForReadinessMetric, this, [this](const QString& metric) {
        if (metric == QLatin1String("requirements.approved_min")) {
            switchModule(m_currentProjectPath, ModuleKind::Requirements);
        } else if (metric == QLatin1String("wiki.pages_min")) {
            switchModule(m_currentProjectPath, ModuleKind::Wiki);
        } else if (metric == QLatin1String("fmea.high_ap_mitigated")) {
            switchModule(m_currentProjectPath, ModuleKind::Fmea);
        } else if (metric == QLatin1String("coverage.req_to_test_pct") ||
                   metric == QLatin1String("tests.executed_min")) {
            switchModule(m_currentProjectPath, ModuleKind::Tests);
        } else if (metric == QLatin1String("links.suspect_max")) {
            switchModule(m_currentProjectPath, ModuleKind::Traceability);
        } else if (metric == QLatin1String("tasks.open_blocker_bugs_max")) {
            switchModule(m_currentProjectPath, ModuleKind::Tasks);
        }
    });
    connect(m_lifecycleView, &LifecycleView::requestOpenWikiPage, this,
            [this](const QString& projectPath, const QString& relativeMdPath) {
        const QString targetProj = (m_ws && m_ws->findProjectNode(projectPath))
            ? projectPath
            : m_currentProjectPath;
        switchModule(targetProj, ModuleKind::Wiki);
        if (m_wikiView && !relativeMdPath.isEmpty()) {
            m_wikiView->selectPageByIdOrPath(relativeMdPath);
        }
    });

    connect(m_ws, &WorkspaceService::workspaceChanged, this, [this]() {
        m_explorerDock->refresh();
        if (m_viewsDock) m_viewsDock->refresh();
        if (m_outlineDock) m_outlineDock->refresh();
        m_inspectorDock->refresh();
        if (m_bottomDock) m_bottomDock->scheduleRefresh();
        if (m_centerStack->currentWidget() == m_projectHomeView) m_projectHomeView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_tasksView) m_tasksView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_scheduleView) m_scheduleView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_reqView) m_reqView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_testsView) m_testsView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_fmeaView) m_fmeaView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_traceabilityView) m_traceabilityView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_lifecycleView) m_lifecycleView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_wikiView) m_wikiView->scheduleRefresh();
        updateContextStrip();
        updateStatusBar();
        scheduleGitStatusRefresh(false);
    });

    connect(m_explorerDock, &QDockWidget::visibilityChanged, this, [this](bool) {
        saveDockVisibilityPrefs();
    });
    connect(m_viewsDock, &QDockWidget::visibilityChanged, this, [this](bool) {
        saveDockVisibilityPrefs();
    });
    connect(m_outlineDock, &QDockWidget::visibilityChanged, this, [this](bool) {
        saveDockVisibilityPrefs();
    });
    connect(m_inspectorDock, &QDockWidget::visibilityChanged, this, [this](bool) {
        saveDockVisibilityPrefs();
    });

    connect(m_ws, &WorkspaceService::externalChangeDetected, this, [this](const QString& path) {
        statusBar()->showMessage(
            tr("External file change detected in %1 — click 'Reload from Disk' to synchronize.").arg(path),
            8000);
    });

    // Debounced auto-save for window geometry & static workbench dock layout
    m_layoutSaveTimer = new QTimer(this);
    m_layoutSaveTimer->setSingleShot(true);
    m_layoutSaveTimer->setInterval(400);
    connect(m_layoutSaveTimer, &QTimer::timeout, this, [this]() {
        if (m_applyingDockState || m_focusModeActive || !isVisible() || !m_pendingStartupState.isEmpty()) {
            return;
        }
        const bool canSaveDocks = ((m_ws && m_ws->isOpen()) || !AppSettings::hidePanelsOnWelcome())
                                  && m_openEditorDocks.isEmpty()
                                  && m_openRunnerDocks.isEmpty();
        saveWorkbenchLayout(canSaveDocks);
    });

    auto wireStaticDockLayoutSave = [this](QDockWidget* dock) {
        if (!dock) return;
        connect(dock, &QDockWidget::dockLocationChanged, this, [this](Qt::DockWidgetArea) {
            scheduleLayoutSave();
        });
        connect(dock, &QDockWidget::topLevelChanged, this, [this](bool) {
            scheduleLayoutSave();
        });
    };
    wireStaticDockLayoutSave(m_workspaceDock);
    wireStaticDockLayoutSave(m_explorerDock);
    wireStaticDockLayoutSave(m_viewsDock);
    wireStaticDockLayoutSave(m_outlineDock);
    wireStaticDockLayoutSave(m_inspectorDock);
    if (m_bottomDock) {
        for (QDockWidget* d : m_bottomDock->allDocks()) {
            wireStaticDockLayoutSave(d);
        }
    }

    // Restore window geometry and saved dock state, keeping docks & nav toolbar hidden on Welcome screen
    // when hidePanelsOnWelcome() is enabled (saved dock layout will be restored when a workspace opens).
    m_applyingDockState = true;
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    if (settings.contains(QStringLiteral("window/geometry_v3"))) {
        restoreGeometry(settings.value(QStringLiteral("window/geometry_v3")).toByteArray());
    }
    const QByteArray savedState = settings.value(QStringLiteral("window/state_v7")).toByteArray();
    const bool hideOnWelcome = AppSettings::hidePanelsOnWelcome();
    bool needDefaultBalance = false;

    if (!hideOnWelcome) {
        if (!savedState.isEmpty() && restoreState(savedState)) {
            syncRestoredDockState(settings);
            if (m_navToolBar) m_navToolBar->show();
            if (isMaximized()) {
                m_pendingStartupState = savedState;
                QTimer::singleShot(1200, this, [this]() {
                    m_pendingStartupState.clear();
                    m_maximizedStartupDone = true;
                });
            }
            QTimer::singleShot(0, this, &MainWindow::ensureFloatingDocksOnScreen);
        } else {
            if (m_explorerDock)  m_explorerDock->show();
            if (m_viewsDock)     m_viewsDock->show();
            if (m_outlineDock)   m_outlineDock->hide();
            if (m_inspectorDock) m_inspectorDock->show();
            if (m_bottomDock)    m_bottomDock->showAll();
            if (m_navToolBar)    m_navToolBar->show();
            needDefaultBalance = true;
        }
    } else {
        if (m_explorerDock)  m_explorerDock->hide();
        if (m_viewsDock)     m_viewsDock->hide();
        if (m_outlineDock)   m_outlineDock->hide();
        if (m_inspectorDock) m_inspectorDock->hide();
        if (m_bottomDock)    m_bottomDock->hideAll();
        if (m_navToolBar)    m_navToolBar->hide();
    }
    if (m_workspaceDock) {
        m_workspaceDock->show();
    }
    if (m_widgetCatalogDock) {
        m_widgetCatalogDock->hide();
    }
    m_applyingDockState = false;
    if (qApp) {
        qApp->installEventFilter(this);
    }

    // Register global workbench actions for the unified ArtifactContextMenuEngine
    WorkbenchActions ctxActions;
    ctxActions.owner = this;
    ctxActions.openEditor = [this](const QString& id, bool startInEditMode) {
        openArtifactEditorTab(id, startInEditMode);
    };
    ctxActions.navigateToArtifact = [this](const QString& id) {
        navigateToArtifact(id);
    };
    ctxActions.locateInModule = [this](const QString& id) {
        locateArtifactInModule(id);
    };
    ctxActions.openInTraceability = [this](const QString& id) {
        openArtifactInTraceabilityGraph(id);
    };
    ctxActions.selectArtifact = [this](const QString& id) {
        setActiveArtifactContext(id);
    };
    ctxActions.openSuspectLinksDialog = [this]() {
        onShowSuspectLinksDialog();
    };
    ctxActions.openTestRunner = [this](const QString& tcId,
                                       const QString& planId,
                                       const QString& buildId,
                                       const QStringList& queueIds) {
        openTestRunnerDock(tcId, planId, buildId, queueIds);
    };
    ctxActions.showStatusMessage = [this](const QString& msg, int timeoutMs) {
        if (statusBar()) statusBar()->showMessage(msg, timeoutMs);
    };
    ArtifactContextMenuEngine::registerWorkbenchActions(ctxActions);

    if (needDefaultBalance) {
        QTimer::singleShot(0, this, &MainWindow::ensureBalancedDockSizes);
    }
}

MainWindow::~MainWindow() {
    ArtifactContextMenuEngine::clearWorkbenchActions(this);
    if (qApp) {
        qApp->removeEventFilter(this);
    }
}

void MainWindow::refreshDockTabChrome() {
    m_dockChromePending = false;
    QHash<quintptr, QDockWidget*> byPtr;
    const auto docks = findChildren<QDockWidget*>();
    for (QDockWidget* d : docks) {
        byPtr.insert(reinterpret_cast<quintptr>(d), d);
        d->installEventFilter(this);
    }

    // Tabbed docks: hide the separate native title bar (controls live in the tab itself).
    for (QDockWidget* d : docks) {
        QWidget* tb = d->titleBarWidget();
        const bool ours = tb && tb->property("plmEmptyTitle").toBool();
        if (tb && !ours) continue; // custom title bar: leave alone
        const bool tabbed = !d->isFloating() && !tabifiedDockWidgets(d).isEmpty();
        if (tabbed && !ours) {
            auto* empty = new QWidget(d);
            empty->setProperty("plmEmptyTitle", true);
            d->setTitleBarWidget(empty);
        } else if (!tabbed && ours) {
            d->setTitleBarWidget(nullptr);
            tb->deleteLater();
        }
    }

    // Float + close buttons inside each docked tab.
    const auto bars = findChildren<QTabBar*>(QString(), Qt::FindDirectChildrenOnly);
    for (QTabBar* bar : bars) {
        bar->installEventFilter(this);
        for (int i = 0; i < bar->count(); ++i) {
            QDockWidget* dock = byPtr.value(bar->tabData(i).value<quintptr>(), nullptr);
            if (!dock) continue;
            QWidget* old = bar->tabButton(i, QTabBar::RightSide);
            if (old && old->property("plmDock").value<quintptr>() == reinterpret_cast<quintptr>(dock)) continue;
            auto* box = new QWidget(bar);
            box->setProperty("plmDock", QVariant::fromValue<quintptr>(reinterpret_cast<quintptr>(dock)));
            auto* lay = new QHBoxLayout(box);
            lay->setContentsMargins(0, 0, 0, 0);
            lay->setSpacing(2);
            auto* closeBtn = new QToolButton(box);
            closeBtn->setAutoRaise(true);
            closeBtn->setFocusPolicy(Qt::NoFocus);
            closeBtn->setFixedSize(16, 16);
            closeBtn->setIconSize(QSize(12, 12));
            closeBtn->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
            closeBtn->setToolTip(tr("Close"));
            lay->addWidget(closeBtn);
            QPointer<QDockWidget> guard(dock);
            connect(closeBtn, &QToolButton::clicked, this, [guard]() { if (guard) guard->close(); });
            bar->setTabButton(i, QTabBar::RightSide, box);
        }
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event && event->type() == QEvent::ContextMenu) {
        auto* ce = static_cast<QContextMenuEvent*>(event);
        QDockWidget* target = nullptr;
        if (auto* bar = qobject_cast<QTabBar*>(watched); bar && bar->parent() == this) {
            const int tab = bar->tabAt(ce->pos());
            if (tab >= 0) {
                for (QDockWidget* d : findChildren<QDockWidget*>()) {
                    if (reinterpret_cast<quintptr>(d) == bar->tabData(tab).value<quintptr>()) { target = d; break; }
                }
            }
        } else if (auto* dock = qobject_cast<QDockWidget*>(watched); dock && dock->isFloating() && ce->pos().y() < 32) {
            target = dock;
        }
        if (target) {
            QMenu menu(this);
            QPointer<QDockWidget> guard(target);
            if (target->isFloating()) {
                menu.addAction(tr("Dock"), [guard]() { if (guard) guard->setFloating(false); });
            } else {
                menu.addAction(tr("Undock"), [guard]() { if (guard) guard->setFloating(true); });
            }
            if (target->features() & QDockWidget::DockWidgetClosable) {
                menu.addAction(tr("Close"), [guard]() { if (guard) guard->close(); });
            }
            menu.exec(ce->globalPos());
            return true;
        }
    }
    if (event) {
        if (auto* bar = qobject_cast<QTabBar*>(watched); bar && bar->parent() == this) {
            const auto t = event->type();
            if (t == QEvent::MouseButtonPress) {
                auto* me = static_cast<QMouseEvent*>(event);
                if (me->button() == Qt::LeftButton) {
                    bar->setProperty("plmPressPos", me->position().toPoint());
                    bar->setProperty("plmPressTab", bar->tabAt(me->position().toPoint()));
                }
            } else if (t == QEvent::MouseButtonRelease) {
                bar->setProperty("plmPressTab", -1);
            } else if (t == QEvent::MouseMove) {
                auto* me = static_cast<QMouseEvent*>(event);
                const int tab = bar->property("plmPressTab").isValid() ? bar->property("plmPressTab").toInt() : -1;
                if ((me->buttons() & Qt::LeftButton) && tab >= 0) {
                    const QPoint pos = me->position().toPoint();
                    const QRect r = bar->rect();
                    const bool outside = pos.y() < r.top() - 20 || pos.y() > r.bottom() + 20 ||
                                         pos.x() < r.left() - 40 || pos.x() > r.right() + 40;
                    if (outside) {
                        bar->setProperty("plmPressTab", -1);
                        const auto docks = findChildren<QDockWidget*>();
                        for (QDockWidget* d : docks) {
                            if (reinterpret_cast<quintptr>(d) == bar->tabData(tab).value<quintptr>() &&
                                !d->isFloating() && (d->features() & QDockWidget::DockWidgetFloatable)) {
                                const QPoint g = me->globalPosition().toPoint();
                                QTimer::singleShot(0, d, [d, g]() {
                                    d->setFloating(true);
                                    d->move(g - QPoint(60, 10));
                                });
                                return true;
                            }
                        }
                    }
                }
            }
        }
    }
    if (event && !m_dockChromePending) {
        const auto t = event->type();
        const bool isBar = qobject_cast<QTabBar*>(watched) != nullptr;
        if ((watched == this && (t == QEvent::LayoutRequest || t == QEvent::ChildAdded)) ||
            (isBar && (t == QEvent::LayoutRequest || t == QEvent::Show || t == QEvent::ChildRemoved))) {
            m_dockChromePending = true;
            QTimer::singleShot(0, this, [this]() { refreshDockTabChrome(); });
        }
    }
    if (event && (event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
        if (auto* dock = qobject_cast<QDockWidget*>(watched)) {
            if (dock != m_widgetCatalogDock &&
                qobject_cast<ArtifactEditorDock*>(dock) == nullptr &&
                qobject_cast<TestRunnerDock*>(dock) == nullptr) {
                scheduleLayoutSave();
            }
        }
    }
    if (watched == m_topQuickFindEdit && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Down) {
            if (!m_quickFindPopup->isVisible()) {
                updateQuickAccessPopup(m_topQuickFindEdit->text(), true);
            } else {
                moveQuickAccessSelection(1);
            }
            return true;
        }
        if (ke->key() == Qt::Key_Up) {
            if (m_quickFindPopup->isVisible()) {
                moveQuickAccessSelection(-1);
                return true;
            }
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            if (m_quickFindPopup->isVisible()) {
                QListWidgetItem* item = m_quickFindPopup->currentItem();
                if (!item || !(item->flags() & Qt::ItemIsEnabled)) {
                    for (int i = 0; i < m_quickFindPopup->count(); ++i) {
                        if (m_quickFindPopup->item(i)->flags() & Qt::ItemIsEnabled) {
                            item = m_quickFindPopup->item(i);
                            break;
                        }
                    }
                }
                if (item && (item->flags() & Qt::ItemIsEnabled)) {
                    executeQuickAccessItem(item);
                    return true;
                }
            }
        }
        if (ke->key() == Qt::Key_Escape) {
            if (m_quickFindPopup) m_quickFindPopup->hide();
            m_topQuickFindEdit->clearFocus();
            if (!m_activeEditorId.isEmpty() && m_openEditors.contains(m_activeEditorId)) {
                if (auto* ed = m_openEditors.value(m_activeEditorId)) ed->setFocus();
            } else if (m_centerStack) {
                if (auto* cw = m_centerStack->currentWidget()) cw->setFocus();
                else m_centerStack->setFocus();
            }
            return true;
        }
    }
    if (event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape &&
            !QApplication::activeModalWidget() &&
            !QApplication::activePopupWidget() &&
            (!m_quickFindPopup || !m_quickFindPopup->isVisible())) {
            auto* w = qobject_cast<QWidget*>(watched);
            if (w && w->window() == this) {
                QWidget* fw = QApplication::focusWidget();
                const bool inTextInput =
                    qobject_cast<QLineEdit*>(fw) != nullptr ||
                    qobject_cast<QComboBox*>(fw) != nullptr ||
                    (qobject_cast<QPlainTextEdit*>(fw) != nullptr && !qobject_cast<QPlainTextEdit*>(fw)->isReadOnly()) ||
                    (qobject_cast<QTextEdit*>(fw) != nullptr && !qobject_cast<QTextEdit*>(fw)->isReadOnly());
                if (!inTextInput && m_inspectorDock &&
                    m_inspectorDock->currentStateIndex() != ArtifactInspectorDock::StatePageContext) {
                    clearActiveArtifactSelection();
                    return true;
                }
            }
        }
    }
    if (event && event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::BackButton || me->button() == Qt::ForwardButton) {
            auto* w = qobject_cast<QWidget*>(watched);
            const bool belongsToWorkbench = w && (w->window() == this ||
                                                  (qobject_cast<ArtifactEditorDock*>(w->window()) &&
                                                   w->window()->parentWidget() == this));
            if (belongsToWorkbench && !QApplication::activeModalWidget()) {
                if (me->button() == Qt::BackButton) {
                    navigateBack();
                } else {
                    navigateForward();
                }
                return true;
            }
        }
    }
    if (event && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::FocusIn)) {
        bool shouldTrack = (event->type() == QEvent::MouseButtonPress);
        if (event->type() == QEvent::FocusIn) {
            auto* fe = static_cast<QFocusEvent*>(event);
            shouldTrack = (fe->reason() == Qt::MouseFocusReason ||
                           fe->reason() == Qt::TabFocusReason ||
                           fe->reason() == Qt::BacktabFocusReason);
        }
        if (shouldTrack && !QApplication::activeModalWidget() && !m_applyingDockState) {
            if (auto* w = qobject_cast<QWidget*>(watched)) {
                for (QWidget* cur = w; cur != nullptr; cur = cur->parentWidget()) {
                    if (auto* edDock = qobject_cast<ArtifactEditorDock*>(cur)) {
                        if (m_openEditorDocks.value(edDock->artifactId(), nullptr) == edDock) {
                            onEditorDockActivated(edDock->artifactId());
                        }
                        break;
                    }
                    if (auto* runDock = qobject_cast<TestRunnerDock*>(cur)) {
                        if (m_openRunnerDocks.value(runDock->testCaseId(), nullptr) == runDock) {
                            onTestRunnerDockActivated(runDock->testCaseId());
                        }
                        break;
                    }
                    if (cur == m_workspaceDock) {
                        if (!m_activeEditorId.isEmpty() || !m_activeRunnerCaseId.isEmpty()) {
                            activateWorkspaceDock(true);
                        }
                        break;
                    }
                    if (cur == this) {
                        break;
                    }
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::ensureBalancedDockSizes() {
    QDockWidget* centerDock = m_workspaceDock;
    if (!m_activeEditorId.isEmpty()) {
        if (auto* ed = m_openEditorDocks.value(m_activeEditorId, nullptr)) {
            if (ed->isVisible() && !ed->isFloating()) {
                centerDock = ed;
            }
        }
    } else if (!m_activeRunnerCaseId.isEmpty()) {
        if (auto* rd = m_openRunnerDocks.value(m_activeRunnerCaseId, nullptr)) {
            if (rd->isVisible() && !rd->isFloating()) {
                centerDock = rd;
            }
        }
    }

    const bool expDocked = m_explorerDock && m_explorerDock->isVisible() && !m_explorerDock->isFloating();
    const bool ctrDocked = centerDock && centerDock->isVisible() && !centerDock->isFloating();
    const bool insDocked = m_inspectorDock && m_inspectorDock->isVisible() && !m_inspectorDock->isFloating();

    const bool needHorizFix =
        (expDocked && m_explorerDock->width() < 250) ||
        (insDocked && m_inspectorDock->width() < 290) ||
        (ctrDocked && centerDock->width() < 320);

    if (needHorizFix) {
        QList<QDockWidget*> hDocks;
        QList<int> hSizes;
        const int totalW = std::max(width(), 960);
        const int expW = expDocked ? std::max(275, m_explorerDock->width()) : 0;
        const int insW = insDocked ? std::max(320, m_inspectorDock->width()) : 0;
        const int ctrW = std::max(360, totalW - expW - insW - 24);
        if (expDocked) { hDocks.append(m_explorerDock); hSizes.append(std::min(expW, 340)); }
        if (ctrDocked) { hDocks.append(centerDock);     hSizes.append(ctrW); }
        if (insDocked) { hDocks.append(m_inspectorDock); hSizes.append(std::min(insW, 380)); }
        if (!hDocks.isEmpty()) {
            resizeDocks(hDocks, hSizes, Qt::Horizontal);
        }
    }

    QDockWidget* activeBottom = nullptr;
    if (m_bottomDock) {
        QDockWidget* preferred = m_bottomDock->dockForTab(m_bottomDock->currentTab());
        if (preferred && preferred->isVisible() && !preferred->isFloating()) {
            activeBottom = preferred;
        } else {
            for (QDockWidget* d : m_bottomDock->allDocks()) {
                if (d && d->isVisible() && !d->isFloating()) {
                    activeBottom = d;
                    break;
                }
            }
        }
    }

    if (ctrDocked && activeBottom) {
        const int availH = std::max(height() - 120, 480);
        if (activeBottom->height() < 150 || centerDock->height() < 260) {
            const int botH = 205;
            resizeDocks({centerDock, activeBottom},
                        {std::max(320, availH - botH), botH},
                        Qt::Vertical);
        }
    } else if (activeBottom && activeBottom->height() < 150) {
        resizeDocks({activeBottom}, {205}, Qt::Vertical);
    }
}

void MainWindow::saveWorkbenchLayout(bool includeDockState) {
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    settings.setValue(QStringLiteral("window/geometry_v3"), saveGeometry());
    if (includeDockState) {
        const bool catalogWasVisible = m_widgetCatalogDock && m_widgetCatalogDock->isVisible();
        if (catalogWasVisible) m_widgetCatalogDock->hide();

        settings.setValue(QStringLiteral("window/state_v7"), saveState());
        if (m_bottomDock) {
            settings.setValue(QStringLiteral("window/bottom_active_tab"),
                              static_cast<int>(m_bottomDock->currentTab()));
        }
        if (AppSettings::rememberPanelVisibility()) {
            settings.setValue(QStringLiteral("window/explorer_visible"), m_explorerDock && !m_explorerDock->isHidden());
            settings.setValue(QStringLiteral("window/views_visible"), m_viewsDock && !m_viewsDock->isHidden());
            settings.setValue(QStringLiteral("window/outline_visible"), m_outlineDock && !m_outlineDock->isHidden());
            settings.setValue(QStringLiteral("window/inspector_visible"), m_inspectorDock && !m_inspectorDock->isHidden());
            settings.setValue(QStringLiteral("window/bottom_visible"), m_bottomDock && m_bottomDock->isAnyVisible());
        }

        if (catalogWasVisible) {
            m_widgetCatalogDock->show();
            m_widgetCatalogDock->raise();
        }
    }
    settings.sync();
}

void MainWindow::scheduleLayoutSave() {
    if (m_applyingDockState || m_focusModeActive || !isVisible() || !m_pendingStartupState.isEmpty()) {
        return;
    }
    if (m_layoutSaveTimer) {
        m_layoutSaveTimer->start();
    }
}

void MainWindow::ensureFloatingDocksOnScreen() {
    const auto screens = QGuiApplication::screens();
    if (screens.isEmpty()) return;
    for (QDockWidget* d : findChildren<QDockWidget*>()) {
        if (!d || d->isHidden() || !d->isFloating()) continue;
        const QRect fg = d->frameGeometry();
        bool visibleOnAnyScreen = false;
        for (QScreen* scr : screens) {
            if (scr && scr->availableGeometry().intersects(fg.adjusted(16, 16, -16, -16))) {
                visibleOnAnyScreen = true;
                break;
            }
        }
        if (!visibleOnAnyScreen) {
            QScreen* target = screen() ? screen() : QGuiApplication::primaryScreen();
            if (!target) continue;
            const QRect avail = target->availableGeometry();
            const int w = std::min(d->width(), std::max(200, avail.width() - 40));
            const int h = std::min(d->height(), std::max(160, avail.height() - 40));
            d->resize(w, h);
            d->move(avail.left() + std::max(0, (avail.width() - w) / 2),
                    avail.top() + std::max(0, (avail.height() - h) / 2));
        }
    }
}

void MainWindow::syncRestoredDockState(const QSettings& settings) {
    if (!AppSettings::rememberPanelVisibility()) {
        if (m_explorerDock)  m_explorerDock->setVisible(true);
        if (m_viewsDock)     m_viewsDock->setVisible(true);
        if (m_outlineDock)   m_outlineDock->setVisible(false);
        if (m_inspectorDock) m_inspectorDock->setVisible(true);
        if (m_bottomDock)    m_bottomDock->showAll();
    }
    if (m_bottomDock) {
        const int tabInt = settings.value(QStringLiteral("window/bottom_active_tab"),
                                          static_cast<int>(WorkbenchBottomDock::Tab::Problems)).toInt();
        const auto tab = (tabInt >= static_cast<int>(WorkbenchBottomDock::Tab::Problems) &&
                          tabInt <= static_cast<int>(WorkbenchBottomDock::Tab::Git))
                             ? static_cast<WorkbenchBottomDock::Tab>(tabInt)
                             : WorkbenchBottomDock::Tab::Problems;
        m_bottomDock->syncActiveTab(tab);
    }
    if (m_workspaceDock) {
        m_workspaceDock->show();
    }
    if (m_widgetCatalogDock) {
        m_widgetCatalogDock->hide();
    }
}

void MainWindow::saveDockVisibilityPrefs() {
    if (m_applyingDockState || m_focusModeActive) return;
    const bool canSave = (m_ws && m_ws->isOpen()) || !AppSettings::hidePanelsOnWelcome();
    if (!canSave) return;
    if (AppSettings::rememberPanelVisibility()) {
        QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
        if (m_explorerDock)  settings.setValue(QStringLiteral("window/explorer_visible"), !m_explorerDock->isHidden());
        if (m_viewsDock)     settings.setValue(QStringLiteral("window/views_visible"), !m_viewsDock->isHidden());
        if (m_outlineDock)   settings.setValue(QStringLiteral("window/outline_visible"), !m_outlineDock->isHidden());
        if (m_inspectorDock) settings.setValue(QStringLiteral("window/inspector_visible"), !m_inspectorDock->isHidden());
        if (m_bottomDock)    settings.setValue(QStringLiteral("window/bottom_visible"), m_bottomDock->isAnyVisible());
    }
    scheduleLayoutSave();
}

void MainWindow::applySavedWorkspaceDockLayout() {
    m_applyingDockState = true;
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    const QByteArray savedState = settings.value(QStringLiteral("window/state_v7")).toByteArray();

    bool restoredFromState = false;
    if (!savedState.isEmpty()) {
        restoredFromState = restoreState(savedState);
    }

    if (restoredFromState) {
        syncRestoredDockState(settings);
        if (m_navToolBar) m_navToolBar->show();
        if (m_workspaceDock) {
            m_workspaceDock->show();
            m_workspaceDock->raise();
        }
        if (m_widgetCatalogDock) m_widgetCatalogDock->hide();
        m_applyingDockState = false;

        if (isMaximized() && !m_maximizedStartupDone) {
            m_pendingStartupState = savedState;
            QTimer::singleShot(1200, this, [this]() {
                m_pendingStartupState.clear();
                m_maximizedStartupDone = true;
            });
        }
        ensureFloatingDocksOnScreen();
        QTimer::singleShot(0, this, &MainWindow::ensureFloatingDocksOnScreen);
        return;
    }

    bool showExplorer = true;
    bool showViews = true;
    bool showOutline = false;
    bool showInspector = true;
    bool showBottom = true;
    if (AppSettings::rememberPanelVisibility()) {
        showExplorer  = settings.value(QStringLiteral("window/explorer_visible"), true).toBool();
        showViews     = settings.value(QStringLiteral("window/views_visible"), true).toBool();
        showOutline   = settings.value(QStringLiteral("window/outline_visible"), false).toBool();
        showInspector = settings.value(QStringLiteral("window/inspector_visible"), true).toBool();
        showBottom    = settings.value(QStringLiteral("window/bottom_visible"), true).toBool();
    }
    if (m_navToolBar)    m_navToolBar->show();
    if (m_workspaceDock) m_workspaceDock->show();
    if (m_explorerDock)  m_explorerDock->setVisible(showExplorer);
    if (m_viewsDock)     m_viewsDock->setVisible(showViews);
    if (m_outlineDock)   m_outlineDock->setVisible(showOutline);
    if (m_viewsDock && showViews && !showOutline) {
        m_viewsDock->raise();
    }
    if (m_inspectorDock) m_inspectorDock->setVisible(showInspector);
    if (m_bottomDock) {
        if (showBottom) m_bottomDock->showAll();
        else m_bottomDock->hideAll();
    }
    if (m_widgetCatalogDock) {
        m_widgetCatalogDock->hide();
    }
    m_applyingDockState = false;
    ensureBalancedDockSizes();
    QTimer::singleShot(0, this, &MainWindow::ensureBalancedDockSizes);
}

QString MainWindow::resolveReqSpecLabel(const QString& specId) const {
    if (specId.isEmpty() || !m_ws || !m_ws->isOpen()) return {};
    const bool incSubs = !m_globalIncludeSubsCheck || m_globalIncludeSubsCheck->isChecked();
    for (const auto& s : m_ws->collectRequirementSpecs(m_currentProjectPath, incSubs)) {
        if (s.id == specId) {
            const QString dt = s.docType.trimmed();
            const QString title = s.title.trimmed();
            if (!dt.isEmpty() && !title.isEmpty()) {
                return QStringLiteral("[%1] %2").arg(dt, title);
            }
            if (!title.isEmpty()) return title;
            return specId;
        }
    }
    return specId;
}

void MainWindow::propagateIncludeSubprojects(bool include) {
    if (m_projectHomeView) m_projectHomeView->setIncludeSubprojects(include);
    if (m_reqView)       m_reqView->setIncludeSubprojects(include);
    if (m_tasksView)     m_tasksView->setIncludeSubprojects(include);
    if (m_scheduleView)  m_scheduleView->setIncludeSubprojects(include);
    if (m_testsView)     m_testsView->setIncludeSubprojects(include);
    if (m_fmeaView)      m_fmeaView->setIncludeSubprojects(include);
    if (m_lifecycleView) m_lifecycleView->setIncludeSubprojects(include);
    if (m_viewsDock)     m_viewsDock->setContext(m_currentProjectPath, m_currentModule, include);
    if (m_outlineDock)   m_outlineDock->setContext(m_currentProjectPath, m_currentModule, include);
    if (m_inspectorDock) m_inspectorDock->setPageContext(m_currentProjectPath, m_currentModule, include);
    if (m_bottomDock)    m_bottomDock->setScope(m_currentProjectPath, include);
    updateContextStrip();
    updateStatusBar();
}

void MainWindow::updateContextStrip() {
    if (!m_breadcrumbWidget || !m_breadcrumbLayout) return;

    // Clear old breadcrumb widgets safely (avoid deleting sender synchronously during click)
    while (QLayoutItem* item = m_breadcrumbLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->setParent(nullptr);
            w->deleteLater();
        }
        delete item;
    }

    if (!m_ws || !m_ws->isOpen() || !m_ws->rootProject()) {
        if (m_breadcrumbWidget) m_breadcrumbWidget->setVisible(false);
        return;
    }
    if (m_breadcrumbWidget) m_breadcrumbWidget->setVisible(true);

    auto addChevron = [&]() {
        auto* sep = new QLabel(QStringLiteral("›"), m_breadcrumbWidget);
        sep->setForegroundRole(QPalette::PlaceholderText);
        m_breadcrumbLayout->addWidget(sep);
    };

    // Build project ancestor path from root down to m_currentProjectPath
    QList<const ProjectNode*> chain;
    auto collectChain = [&](const auto& self, const ProjectNode& node) -> bool {
        chain.append(&node);
        if (node.rawConfig.relativePath == m_currentProjectPath) {
            return true;
        }
        for (const auto& sub : node.subprojects) {
            if (self(self, sub)) return true;
        }
        chain.removeLast();
        return false;
    };
    if (!collectChain(collectChain, *m_ws->rootProject())) {
        chain.clear();
        chain.append(m_ws->rootProject());
    }

    for (int i = 0; i < chain.size(); ++i) {
        if (i > 0) addChevron();
        const ProjectNode* node = chain[i];
        const QString segPath = node->rawConfig.relativePath;
        auto* btn = new QToolButton(m_breadcrumbWidget);
        btn->setAutoRaise(true);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIcon(i == 0 ? IconProvider::project() : IconProvider::subproject());
        btn->setIconSize(QSize(14, 14));
        btn->setText(escapeTabMnemonics(node->rawConfig.name));
        btn->setObjectName(i == 0 ? QStringLiteral("BreadcrumbProj_root")
                                  : QStringLiteral("BreadcrumbProj_%1").arg(i));
        btn->setToolTip(QStringLiteral("%1 [%2]").arg(node->rawConfig.name, node->rawConfig.prefix));
        connect(btn, &QToolButton::clicked, this, [this, segPath]() {
            if (m_ws && m_ws->isOpen()) {
                switchModule(segPath, m_currentModule);
            }
        });
        m_breadcrumbLayout->addWidget(btn);
    }

    // Active Module segment
    addChevron();
    ArtifactEditorWidget* activeEditor = (!m_activeEditorId.isEmpty() && m_openEditors.contains(m_activeEditorId))
        ? m_openEditors.value(m_activeEditorId)
        : nullptr;
    TestRunnerDock* activeRunner = (!m_activeRunnerCaseId.isEmpty() && m_openRunnerDocks.contains(m_activeRunnerCaseId))
        ? m_openRunnerDocks.value(m_activeRunnerCaseId)
        : nullptr;
    const bool onEditorTab = (activeEditor != nullptr);
    const bool onRunnerTab = (!onEditorTab && activeRunner != nullptr);
    const bool hasActiveSpec = !onEditorTab && !onRunnerTab
        && m_currentModule == ModuleKind::Requirements
        && !m_activeReqSpecId.isEmpty();

    auto* modBtn = new QToolButton(m_breadcrumbWidget);
    modBtn->setObjectName(QStringLiteral("BreadcrumbModuleBtn"));
    modBtn->setAutoRaise(true);
    modBtn->setText(escapeTabMnemonics(shortModuleTitle(m_currentModule)));
    modBtn->setToolTip(hasActiveSpec
        ? tr("Show All Requirement Suites in %1").arg(moduleTitle(m_currentModule))
        : tr("Switch back to %1").arg(moduleTitle(m_currentModule)));
    if (!onEditorTab && !onRunnerTab && !hasActiveSpec) {
        modBtn->setFont(AppSettings::makeBoldFont(modBtn->font()));
    }
    connect(modBtn, &QToolButton::clicked, this, [this]() {
        if (!m_activeEditorId.isEmpty() || !m_activeRunnerCaseId.isEmpty()) {
            activateWorkspaceDock(true);
            return;
        }
        if (m_currentModule == ModuleKind::Requirements && !m_activeReqSpecId.isEmpty() && m_reqView) {
            m_reqView->selectSpecFromOutline(QString());
        }
    });
    m_breadcrumbLayout->addWidget(modBtn);

    // Active Artifact editor or Test Runner dock segment
    if (onEditorTab && activeEditor) {
        addChevron();
        auto* artBtn = new QToolButton(m_breadcrumbWidget);
        artBtn->setObjectName(QStringLiteral("BreadcrumbArtifactBtn"));
        artBtn->setAutoRaise(true);
        artBtn->setText(escapeTabMnemonics(activeEditor->artifactId()));
        artBtn->setToolTip(activeEditor->tabToolTip());
        artBtn->setFont(AppSettings::makeBoldFont(artBtn->font()));
        const QString edId = activeEditor->artifactId();
        connect(artBtn, &QToolButton::clicked, this, [this, edId]() {
            if (auto* dock = m_openEditorDocks.value(edId, nullptr)) {
                dock->show();
                dock->raise();
                if (dock->isFloating()) dock->activateWindow();
            }
        });
        m_breadcrumbLayout->addWidget(artBtn);
    } else if (onRunnerTab && activeRunner) {
        addChevron();
        auto* runBtn = new QToolButton(m_breadcrumbWidget);
        runBtn->setObjectName(QStringLiteral("BreadcrumbTestRunnerBtn"));
        runBtn->setAutoRaise(true);
        runBtn->setText(escapeTabMnemonics(tr("Run: %1").arg(activeRunner->testCaseId())));
        runBtn->setToolTip(activeRunner->toolTip());
        runBtn->setFont(AppSettings::makeBoldFont(runBtn->font()));
        const QString tcId = activeRunner->testCaseId();
        connect(runBtn, &QToolButton::clicked, this, [this, tcId]() {
            if (auto* dock = m_openRunnerDocks.value(tcId, nullptr)) {
                dock->show();
                dock->raise();
                if (dock->isFloating()) dock->activateWindow();
            }
        });
        m_breadcrumbLayout->addWidget(runBtn);
    } else if (hasActiveSpec) {
        if (m_activeReqSpecLabel.isEmpty()) {
            m_activeReqSpecLabel = resolveReqSpecLabel(m_activeReqSpecId);
        }
        const QString specText = m_activeReqSpecLabel.isEmpty() ? m_activeReqSpecId : m_activeReqSpecLabel;
        addChevron();
        auto* specBtn = new QToolButton(m_breadcrumbWidget);
        specBtn->setObjectName(QStringLiteral("BreadcrumbSpecBtn"));
        specBtn->setAutoRaise(true);
        specBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        specBtn->setIcon(IconProvider::artifactSuite());
        specBtn->setIconSize(QSize(14, 14));
        specBtn->setText(escapeTabMnemonics(specText));
        specBtn->setToolTip(tr("Active Requirement Suite: %1").arg(specText));
        specBtn->setFont(AppSettings::makeBoldFont(specBtn->font()));
        m_breadcrumbLayout->addWidget(specBtn);
    }
}

bool MainWindow::hasInterfaceLayoutSlot(int slot) const {
    if (slot < 1 || slot > kLayoutSlotCount) return false;
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    return settings.value(QStringLiteral("window/layout_slot_%1/saved").arg(slot), false).toBool();
}

void MainWindow::refreshLayoutSlotActions() {
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    for (int slot = 1; slot <= kLayoutSlotCount; ++slot) {
        const bool saved = settings.value(QStringLiteral("window/layout_slot_%1/saved").arg(slot), false).toBool();
        const QString label = settings.value(QStringLiteral("window/layout_slot_%1/label").arg(slot)).toString();
        if (auto* actLoad = m_loadLayoutActions.value(slot, nullptr)) {
            actLoad->setText(saved
                ? (label.isEmpty() ? tr("Layout F%1 [Saved]").arg(slot)
                                   : tr("Layout F%1 — %2").arg(slot).arg(label))
                : tr("Layout F%1 (Empty)").arg(slot));
        }
        if (auto* actSave = m_saveLayoutActions.value(slot, nullptr)) {
            actSave->setText(saved
                ? tr("Overwrite Slot F%1").arg(slot)
                : tr("Save to Slot F%1").arg(slot));
        }
    }
}

bool MainWindow::saveInterfaceLayoutSlot(int slot) {
    if (slot < 1 || slot > kLayoutSlotCount) return false;
    if (!m_ws || !m_ws->isOpen()) {
        if (statusBar()) statusBar()->showMessage(tr("Open a project before saving a layout slot."), 3000);
        return false;
    }

    // Never persist transient Widget Catalog dock visibility in saved layouts
    const bool catalogWasVisible = m_widgetCatalogDock && m_widgetCatalogDock->isVisible();
    if (catalogWasVisible) m_widgetCatalogDock->hide();

    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    const QString prefix = QStringLiteral("window/layout_slot_%1/").arg(slot);
    settings.setValue(prefix + QStringLiteral("saved"), true);
    settings.setValue(prefix + QStringLiteral("dock_state"), saveState());
    settings.setValue(prefix + QStringLiteral("module"), static_cast<int>(m_currentModule));
    settings.setValue(prefix + QStringLiteral("label"), shortModuleTitle(m_currentModule));
    if (m_projectHomeView) {
        settings.setValue(prefix + QStringLiteral("home_tab"), m_projectHomeView->activeTabIndex());
    }

    if (catalogWasVisible) {
        m_widgetCatalogDock->show();
        m_widgetCatalogDock->raise();
    }

    refreshLayoutSlotActions();
    if (statusBar()) {
        statusBar()->showMessage(tr("Interface layout saved to slot F%1 (press F%1 to restore).").arg(slot), 4000);
    }
    return true;
}

bool MainWindow::loadInterfaceLayoutSlot(int slot) {
    if (slot < 1 || slot > kLayoutSlotCount) return false;
    if (!m_ws || !m_ws->isOpen()) return false;

    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    const QString prefix = QStringLiteral("window/layout_slot_%1/").arg(slot);
    if (!settings.value(prefix + QStringLiteral("saved"), false).toBool()) {
        if (statusBar()) {
            statusBar()->showMessage(tr("Layout slot F%1 is empty — press Ctrl+F%1 to save the current interface.").arg(slot), 4000);
        }
        return false;
    }

    const QByteArray state = settings.value(prefix + QStringLiteral("dock_state")).toByteArray();
    const int modInt = settings.value(prefix + QStringLiteral("module"), static_cast<int>(m_currentModule)).toInt();
    const int homeTab = settings.value(prefix + QStringLiteral("home_tab"), -1).toInt();

    m_pendingStartupState.clear();
    clearFocusModeState();

    m_applyingDockState = true;
    if (!state.isEmpty()) {
        restoreState(state);
    }
    if (m_widgetCatalogDock) {
        m_widgetCatalogDock->hide();
    }
    m_applyingDockState = false;
    saveDockVisibilityPrefs();

    if (modInt >= static_cast<int>(ModuleKind::ProjectHome) &&
        modInt <= static_cast<int>(ModuleKind::Baselines)) {
        const auto kind = static_cast<ModuleKind>(modInt);
        switchModule(m_currentProjectPath, kind);
        if (kind == ModuleKind::ProjectHome && m_projectHomeView && homeTab >= 0 && homeTab < m_projectHomeView->tabCount()) {
            m_projectHomeView->selectTab(homeTab);
        }
    }

    if (statusBar()) {
        statusBar()->showMessage(tr("Loaded interface layout F%1.").arg(slot), 3000);
    }
    return true;
}

void MainWindow::clearFocusModeState() {
    m_focusModeActive = false;
    m_focusHiddenDocks.clear();
    m_focusRaisedDocks.clear();
    m_focusDockSizes.clear();
    if (m_actToggleFocusMode) {
        const QSignalBlocker blocker(m_actToggleFocusMode);
        m_actToggleFocusMode->setChecked(false);
    }
}

void MainWindow::toggleFocusMode() {
    if (!m_ws || !m_ws->isOpen()) {
        clearFocusModeState();
        return;
    }

    if (!m_focusModeActive) {
        m_focusHiddenDocks.clear();
        m_focusRaisedDocks.clear();
        m_focusDockSizes.clear();

        // Capture ONLY currently open, docked surrounding QDockWidgets — never hide WorkspaceDock,
        // open ArtifactEditorDocks, open TestRunnerDocks, or floating windows!
        const auto allDocks = findChildren<QDockWidget*>();
        for (QDockWidget* dock : allDocks) {
            if (!dock || dock == m_workspaceDock ||
                qobject_cast<ArtifactEditorDock*>(dock) != nullptr ||
                qobject_cast<TestRunnerDock*>(dock) != nullptr ||
                dock->isHidden() || dock->isFloating()) {
                continue;
            }
            m_focusHiddenDocks.append(dock);
            m_focusDockSizes.append({dock, dock->size()});
            if (!dock->visibleRegion().isEmpty()) {
                m_focusRaisedDocks.append(dock);
            }
        }
        if (m_bottomDock && m_bottomDock->isAnyVisible()) {
            if (QDockWidget* activeBottom = m_bottomDock->dockForTab(m_bottomDock->currentTab())) {
                if (!activeBottom->isFloating() && !m_focusRaisedDocks.contains(activeBottom)) {
                    m_focusRaisedDocks.append(activeBottom);
                }
            }
        }

        if (m_focusHiddenDocks.isEmpty()) {
            clearFocusModeState();
            if (statusBar()) {
                statusBar()->showMessage(tr("No docked panels are currently visible."), 2500);
            }
            return;
        }

        m_applyingDockState = true;
        for (const auto& dockPtr : m_focusHiddenDocks) {
            if (dockPtr && !dockPtr->isFloating()) {
                dockPtr->hide();
            }
        }
        m_applyingDockState = false;

        m_focusModeActive = true;
        if (m_actToggleFocusMode) {
            const QSignalBlocker blocker(m_actToggleFocusMode);
            m_actToggleFocusMode->setChecked(true);
        }
        if (statusBar()) {
            statusBar()->showMessage(tr("Focus Mode enabled — docked panels hidden (press Ctrl+M to restore)."), 3500);
        }
        return;
    }

    // Restore previously hidden docked panels without touching any floating windows
    const auto docksToRestore = m_focusHiddenDocks;
    const auto raisedToRestore = m_focusRaisedDocks;
    const auto sizesToRestore = m_focusDockSizes;
    clearFocusModeState();

    m_applyingDockState = true;
    for (const auto& dockPtr : docksToRestore) {
        if (dockPtr && !dockPtr->isFloating()) {
            dockPtr->show();
        }
    }
    for (const auto& dockPtr : raisedToRestore) {
        if (dockPtr && !dockPtr->isFloating() && !dockPtr->isHidden()) {
            dockPtr->raise();
        }
    }

    QList<QDockWidget*> hDocks;
    QList<int> hSizes;
    QList<QDockWidget*> vDocks;
    QList<int> vSizes;
    QDockWidget* restoredBottom = nullptr;
    int restoredBottomH = 0;
    for (const auto& entry : sizesToRestore) {
        QDockWidget* dock = entry.first;
        const QSize sz = entry.second;
        if (!dock || dock->isFloating() || dock->isHidden()) continue;
        const bool isBottomPanel = m_bottomDock && m_bottomDock->allDocks().contains(dock);
        if (isBottomPanel) {
            if (!restoredBottom && sz.height() > 40) {
                restoredBottom = m_bottomDock->dockForTab(m_bottomDock->currentTab());
                if (!restoredBottom || restoredBottom->isHidden() || restoredBottom->isFloating()) {
                    restoredBottom = dock;
                }
                restoredBottomH = sz.height();
            }
            continue;
        }
        if ((dock == m_explorerDock || dock == m_inspectorDock) && sz.width() > 40) {
            hDocks.append(dock);
            hSizes.append(sz.width());
        }
    }
    if (!hDocks.isEmpty()) {
        QDockWidget* centerDock = m_workspaceDock;
        if (!m_activeEditorId.isEmpty()) {
            if (auto* ed = m_openEditorDocks.value(m_activeEditorId, nullptr)) {
                if (ed->isVisible() && !ed->isFloating()) centerDock = ed;
            }
        } else if (!m_activeRunnerCaseId.isEmpty()) {
            if (auto* rd = m_openRunnerDocks.value(m_activeRunnerCaseId, nullptr)) {
                if (rd->isVisible() && !rd->isFloating()) centerDock = rd;
            }
        }
        if (centerDock && centerDock->isVisible() && !centerDock->isFloating()) {
            int sideSum = 0;
            for (int w : hSizes) sideSum += w;
            hDocks.append(centerDock);
            hSizes.append(std::max(320, width() - sideSum - 24));
        }
        resizeDocks(hDocks, hSizes, Qt::Horizontal);
    }
    if (restoredBottom && restoredBottomH > 40) {
        vDocks.append(restoredBottom);
        vSizes.append(restoredBottomH);
        if (m_workspaceDock && m_workspaceDock->isVisible() && !m_workspaceDock->isFloating()) {
            vDocks.prepend(m_workspaceDock);
            vSizes.prepend(std::max(320, height() - restoredBottomH - 120));
        }
        resizeDocks(vDocks, vSizes, Qt::Vertical);
    }
    m_applyingDockState = false;

    if (statusBar()) {
        statusBar()->showMessage(tr("Docked panels restored."), 2500);
    }
}

void MainWindow::clearInterfaceLayoutSlots() {
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    for (int slot = 1; slot <= kLayoutSlotCount; ++slot) {
        settings.remove(QStringLiteral("window/layout_slot_%1").arg(slot));
        settings.remove(QStringLiteral("window/dock_layout_slot_%1").arg(slot));
    }
    refreshLayoutSlotActions();
    if (statusBar()) {
        statusBar()->showMessage(tr("Cleared all saved layout slots (F1–F12)."), 3000);
    }
}

void MainWindow::onResetLayout() {
    m_pendingStartupState.clear();
    clearFocusModeState();
    m_applyingDockState = true;
    if (m_navToolBar && m_ws && m_ws->isOpen()) {
        m_navToolBar->show();
    }
    if (m_explorerDock) {
        m_explorerDock->setFloating(false);
        addDockWidget(Qt::LeftDockWidgetArea, m_explorerDock);
        m_explorerDock->show();
    }
    if (m_workspaceDock) {
        m_workspaceDock->setFloating(false);
        if (m_explorerDock) splitDockWidget(m_explorerDock, m_workspaceDock, Qt::Horizontal);
        else addDockWidget(Qt::LeftDockWidgetArea, m_workspaceDock);
        m_workspaceDock->show();
        m_workspaceDock->raise();
    }
    if (m_inspectorDock) {
        m_inspectorDock->setFloating(false);
        if (m_workspaceDock) splitDockWidget(m_workspaceDock, m_inspectorDock, Qt::Horizontal);
        else addDockWidget(Qt::RightDockWidgetArea, m_inspectorDock);
        m_inspectorDock->show();
    }
    if (m_viewsDock) {
        m_viewsDock->setFloating(false);
        if (m_explorerDock) splitDockWidget(m_explorerDock, m_viewsDock, Qt::Vertical);
        else addDockWidget(Qt::LeftDockWidgetArea, m_viewsDock);
        m_viewsDock->show();
        m_viewsDock->raise();
    }
    if (m_outlineDock) {
        m_outlineDock->setFloating(false);
        if (m_viewsDock) tabifyDockWidget(m_viewsDock, m_outlineDock);
        else if (m_explorerDock) splitDockWidget(m_explorerDock, m_outlineDock, Qt::Vertical);
        else addDockWidget(Qt::LeftDockWidgetArea, m_outlineDock);
        m_outlineDock->hide();
    }
    if (m_bottomDock) {
        m_bottomDock->dockAndTabifyBelow(this, m_workspaceDock);
        m_bottomDock->showAll(WorkbenchBottomDock::Tab::Activity);
    }
    // Re-dock and re-tabify any open docked ArtifactEditorDocks and TestRunnerDocks neatly onto WorkspaceDock
    QDockWidget* prevCenterDock = m_workspaceDock;
    for (const QString& id : m_editorOrder) {
        auto* edDock = m_openEditorDocks.value(id, nullptr);
        if (!edDock || edDock->isFloating()) continue;
        addDockWidget(Qt::LeftDockWidgetArea, edDock);
        if (prevCenterDock) {
            tabifyDockWidget(prevCenterDock, edDock);
        }
        edDock->show();
        prevCenterDock = edDock;
    }
    for (const QString& tcId : m_runnerOrder) {
        auto* runDock = m_openRunnerDocks.value(tcId, nullptr);
        if (!runDock || runDock->isFloating()) continue;
        addDockWidget(Qt::LeftDockWidgetArea, runDock);
        if (prevCenterDock) {
            tabifyDockWidget(prevCenterDock, runDock);
        }
        runDock->show();
        prevCenterDock = runDock;
    }
    if (!m_activeRunnerCaseId.isEmpty()) {
        if (auto* activeRun = m_openRunnerDocks.value(m_activeRunnerCaseId, nullptr)) {
            activeRun->show();
            activeRun->raise();
        }
    } else if (!m_activeEditorId.isEmpty()) {
        if (auto* activeEd = m_openEditorDocks.value(m_activeEditorId, nullptr)) {
            activeEd->show();
            activeEd->raise();
        }
    } else if (m_workspaceDock) {
        m_workspaceDock->raise();
    }
    if (m_widgetCatalogDock) {
        m_widgetCatalogDock->setFloating(false);
        addDockWidget(Qt::BottomDockWidgetArea, m_widgetCatalogDock);
        m_widgetCatalogDock->hide();
    }

    QDockWidget* activeCenter = m_workspaceDock;
    if (!m_activeRunnerCaseId.isEmpty()) {
        if (auto* rd = m_openRunnerDocks.value(m_activeRunnerCaseId, nullptr)) {
            if (rd->isVisible() && !rd->isFloating()) activeCenter = rd;
        }
    } else if (!m_activeEditorId.isEmpty()) {
        if (auto* ed = m_openEditorDocks.value(m_activeEditorId, nullptr)) {
            if (ed->isVisible() && !ed->isFloating()) activeCenter = ed;
        }
    }
    const int totalW = std::max(width(), 1200);
    const int centerW = std::max(460, totalW - 275 - 320 - 24);
    resizeDocks({m_explorerDock, activeCenter, m_inspectorDock}, {275, centerW, 320}, Qt::Horizontal);
    if (m_explorerDock && m_viewsDock) {
        const int halfH = std::max(220, (height() - 120) / 2);
        resizeDocks({m_explorerDock, m_viewsDock}, {halfH, halfH}, Qt::Vertical);
    }
    if (m_bottomDock && m_bottomDock->isAnyVisible()) {
        if (QDockWidget* activeBottom = m_bottomDock->dockForTab(m_bottomDock->currentTab())) {
            const int availH = std::max(height() - 120, 520);
            resizeDocks({activeCenter, activeBottom}, {availH - 205, 205}, Qt::Vertical);
        }
    }
    m_applyingDockState = false;
    saveDockVisibilityPrefs();
    {
        QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
        settings.remove(QStringLiteral("window/state_v7"));
        settings.remove(QStringLiteral("window/bottom_active_tab"));
        if (m_openEditorDocks.isEmpty() && m_openRunnerDocks.isEmpty() &&
            ((m_ws && m_ws->isOpen()) || !AppSettings::hidePanelsOnWelcome())) {
            if (layout()) layout()->activate();
            saveWorkbenchLayout(true);
        }
    }
}

QList<MainWindow::QuickCommand> MainWindow::buildQuickCommands() const {
    auto* self = const_cast<MainWindow*>(this);
    QList<QuickCommand> cmds;
    cmds.append({QStringLiteral("toggle_inspector"), tr("> Toggle Properties / Inspector (Ctrl+I)"),
                 IconProvider::inspector(), [self]() {
        if (self->m_inspectorDock) self->m_inspectorDock->toggleViewAction()->trigger();
    }});
    cmds.append({QStringLiteral("toggle_explorer"), tr("> Toggle Project Explorer (Ctrl+B)"),
                 IconProvider::project(), [self]() {
        if (self->m_explorerDock) self->m_explorerDock->toggleViewAction()->trigger();
    }});
    cmds.append({QStringLiteral("toggle_views"), tr("> Toggle Views"),
                 IconProvider::dashboard(), [self]() {
        if (self->m_viewsDock) self->m_viewsDock->toggleViewAction()->trigger();
    }});
    cmds.append({QStringLiteral("toggle_outline"), tr("> Toggle Outline"),
                 IconProvider::reqHeading(), [self]() {
        if (self->m_outlineDock) self->m_outlineDock->toggleViewAction()->trigger();
    }});
    cmds.append({QStringLiteral("toggle_bottom_panel"), tr("> Toggle Bottom Panel (Ctrl+J)"),
                 IconProvider::fmeaWorksheet(), [self]() {
        if (self->m_bottomDock) self->m_bottomDock->toggleGroupVisibility();
    }});
    cmds.append({QStringLiteral("toggle_focus_mode"), tr("> Toggle Focus Mode / Hide Docked Panels (Ctrl+M)"),
                 IconProvider::dashboard(), [self]() {
        self->toggleFocusMode();
    }});
    for (int slot = 1; slot <= kLayoutSlotCount; ++slot) {
        if (hasInterfaceLayoutSlot(slot)) {
            cmds.append({QStringLiteral("load_layout_%1").arg(slot),
                         tr("> Load Layout F%1").arg(slot),
                         IconProvider::dashboard(),
                         [self, slot]() { self->loadInterfaceLayoutSlot(slot); }});
        }
    }
    cmds.append({QStringLiteral("reset_layout"), tr("> Reset Panel Layout"),
                 IconProvider::reload(), [self]() { self->onResetLayout(); }});

    auto addGoTo = [&](const QString& id, const QString& label, const QIcon& ic, ModuleKind kind) {
        cmds.append({id, label, ic, [self, kind]() {
            if (self->m_ws && self->m_ws->isOpen()) self->switchModule(self->m_currentProjectPath, kind);
        }});
    };
    addGoTo(QStringLiteral("goto_project_home"), tr("> Go to: Project Home"),      IconProvider::projectHome(),  ModuleKind::ProjectHome);
    addGoTo(QStringLiteral("goto_requirements"), tr("> Go to: Requirements"),      IconProvider::requirements(), ModuleKind::Requirements);
    addGoTo(QStringLiteral("goto_wiki"),         tr("> Go to: Wiki"),              IconProvider::wiki(),         ModuleKind::Wiki);
    addGoTo(QStringLiteral("goto_tests"),        tr("> Go to: Tests"),             IconProvider::tests(),        ModuleKind::Tests);
    addGoTo(QStringLiteral("goto_fmea"),         tr("> Go to: FMEA"),              IconProvider::fmea(),         ModuleKind::Fmea);
    addGoTo(QStringLiteral("goto_traceability"), tr("> Go to: Traceability"),      IconProvider::traceability(), ModuleKind::Traceability);
    addGoTo(QStringLiteral("goto_tasks"),        tr("> Go to: Tasks"),             IconProvider::tasks(),        ModuleKind::Tasks);
    addGoTo(QStringLiteral("goto_kanban"),       tr("> Go to: Kanban Board"),      IconProvider::kanban(),       ModuleKind::Kanban);
    addGoTo(QStringLiteral("goto_gantt"),        tr("> Go to: Gantt Timeline"),    IconProvider::gantt(),        ModuleKind::Gantt);
    addGoTo(QStringLiteral("goto_calendar"),     tr("> Go to: Calendar"),          IconProvider::calendar(),     ModuleKind::Calendar);
    addGoTo(QStringLiteral("goto_milestones"),   tr("> Go to: Milestones"),        IconProvider::milestones(),   ModuleKind::Milestones);
    addGoTo(QStringLiteral("goto_sprints"),      tr("> Go to: Sprints & Backlog"), IconProvider::sprint(),       ModuleKind::Sprints);
    addGoTo(QStringLiteral("goto_lifecycle"),    tr("> Go to: Lifecycle & Gates"), IconProvider::lifecycle(),    ModuleKind::Lifecycle);
    addGoTo(QStringLiteral("goto_baselines"),    tr("> Go to: Baselines"),         IconProvider::baselines(),    ModuleKind::Baselines);

    cmds.append({QStringLiteral("new_subproject"), tr("> New Subproject..."),
                 IconProvider::newSubproject(), [self]() { self->onNewSubproject(self->m_currentProjectPath); }});
    cmds.append({QStringLiteral("suspect_links"), tr("> Suspect Links..."),
                 IconProvider::suspectLink(), [self]() { self->onShowSuspectLinksDialog(); }});
    cmds.append({QStringLiteral("clone_artifact"), tr("> Clone Selected Artifact"),
                 IconProvider::clone(), [self]() { self->onCloneSelectedArtifact(); }});
    cmds.append({QStringLiteral("project_properties"), tr("> Project Properties..."),
                 IconProvider::properties(), [self]() { self->onShowProjectProperties(self->m_currentProjectPath); }});
    cmds.append({QStringLiteral("reload_disk"), tr("> Reload from Disk (Ctrl+R)"),
                 IconProvider::reload(), [self]() { self->onReloadFromDisk(); }});
    cmds.append({QStringLiteral("settings"), tr("> Settings..."),
                 IconProvider::themed({"preferences-system", "configure"}, "cog"),
                 [self]() { self->onShowSettingsDialog(); }});
    return cmds;
}

void MainWindow::focusQuickAccess() {
    if (!m_topQuickFindEdit) return;
    if (m_navToolBar && !m_navToolBar->isVisible()) {
        m_navToolBar->show();
    }
    m_topQuickFindEdit->setFocus(Qt::ShortcutFocusReason);
    m_topQuickFindEdit->selectAll();
    updateQuickAccessPopup(m_topQuickFindEdit->text(), true);
}

void MainWindow::updateQuickAccessPopup(const QString& text, bool forceShowWhenEmpty) {
    if (!m_quickFindPopup || !m_topQuickFindEdit) return;
    const QString raw = text.trimmed();
    if (raw.isEmpty() && !forceShowWhenEmpty) {
        m_quickFindPopup->hide();
        return;
    }

    m_quickFindPopup->clear();
    auto addHeader = [&](const QString& title) {
        auto* hdr = new QListWidgetItem(title, m_quickFindPopup);
        hdr->setFlags(Qt::NoItemFlags);
        hdr->setData(kQaRoleKind, kQaKindHeader);
        hdr->setFont(AppSettings::makeBoldFont(hdr->font()));
    };

    const auto commands = buildQuickCommands();
    const bool commandMode = raw.startsWith(QLatin1Char('>')) || (raw.isEmpty() && forceShowWhenEmpty);
    if (commandMode) {
        const QString cmdQuery = raw.startsWith(QLatin1Char('>')) ? raw.mid(1).trimmed() : QString();
        QList<QuickCommand> matched;
        for (const auto& cmd : commands) {
            if (cmdQuery.isEmpty() ||
                cmd.label.contains(cmdQuery, Qt::CaseInsensitive) ||
                cmd.id.contains(cmdQuery, Qt::CaseInsensitive)) {
                matched.append(cmd);
            }
        }
        if (!matched.isEmpty()) {
            addHeader(tr("Commands"));
            for (const auto& cmd : matched) {
                auto* it = new QListWidgetItem(cmd.icon, cmd.label, m_quickFindPopup);
                it->setData(kQaRoleKind, kQaKindCommand);
                it->setData(kQaRolePayload, cmd.id);
            }
        }
    } else {
        // 1. Matching Commands (top 3)
        QList<QuickCommand> matchedCmds;
        for (const auto& cmd : commands) {
            if (cmd.label.contains(raw, Qt::CaseInsensitive) ||
                cmd.id.contains(raw, Qt::CaseInsensitive)) {
                matchedCmds.append(cmd);
                if (matchedCmds.size() >= 3) break;
            }
        }
        if (!matchedCmds.isEmpty()) {
            addHeader(tr("Commands"));
            for (const auto& cmd : matchedCmds) {
                auto* it = new QListWidgetItem(cmd.icon, cmd.label, m_quickFindPopup);
                it->setData(kQaRoleKind, kQaKindCommand);
                it->setData(kQaRolePayload, cmd.id);
            }
        }

        // 2. Matching Projects & Subprojects
        if (m_ws && m_ws->isOpen() && m_ws->rootProject()) {
            QList<const ProjectNode*> matchedProjects;
            auto walkProj = [&](const auto& self, const ProjectNode& node) -> void {
                if (node.rawConfig.name.contains(raw, Qt::CaseInsensitive) ||
                    node.rawConfig.prefix.contains(raw, Qt::CaseInsensitive) ||
                    node.rawConfig.relativePath.contains(raw, Qt::CaseInsensitive)) {
                    matchedProjects.append(&node);
                }
                for (const auto& sub : node.subprojects) {
                    self(self, sub);
                }
            };
            walkProj(walkProj, *m_ws->rootProject());
            if (!matchedProjects.isEmpty()) {
                addHeader(tr("Projects & Subprojects"));
                for (const auto* pn : matchedProjects) {
                    const QString lbl = QStringLiteral("%1 [%2]").arg(pn->rawConfig.name, pn->rawConfig.prefix);
                    const QIcon ic = pn->rawConfig.relativePath.isEmpty() ? IconProvider::project() : IconProvider::subproject();
                    auto* it = new QListWidgetItem(ic, lbl, m_quickFindPopup);
                    it->setData(kQaRoleKind, kQaKindProject);
                    it->setData(kQaRolePayload, pn->rawConfig.relativePath);
                }
            }

            // 3. Matching Artifacts & Wiki Pages via FTS5
            const auto results = m_ws->index().searchArtifacts(raw, 15);
            if (!results.isEmpty()) {
                addHeader(tr("Artifacts & Wiki Pages"));
                for (const auto& a : results) {
                    const QString disp = formatArtifactDisplayId(a.id, a.type, m_ws->projectDisplayLabel(a.projectPath), a.projectPath);
                    auto* it = new QListWidgetItem(
                        IconProvider::artifactType(a.type, a.subType),
                        QStringLiteral("%1 — %2  [%3]").arg(disp, a.title, artifactTypeDisplayName(a.type)),
                        m_quickFindPopup);
                    it->setData(kQaRoleKind, kQaKindArtifact);
                    it->setData(kQaRolePayload, a.id);
                }
            }
        }
    }

    if (m_quickFindPopup->count() == 0) {
        auto* none = new QListWidgetItem(tr("No matching commands, projects, or artifacts."), m_quickFindPopup);
        none->setFlags(Qt::NoItemFlags);
        none->setData(kQaRoleKind, kQaKindHeader);
    } else {
        // Auto-select first selectable row for immediate Enter execution
        for (int i = 0; i < m_quickFindPopup->count(); ++i) {
            if (m_quickFindPopup->item(i)->flags() & Qt::ItemIsEnabled) {
                m_quickFindPopup->setCurrentRow(i);
                break;
            }
        }
    }

    const int popupW = std::max(440, m_topQuickFindEdit->width());
    const int popupH = std::min(360, m_quickFindPopup->count() * 24 + 12);
    QPoint below = m_topQuickFindEdit->mapToGlobal(
        QPoint(m_topQuickFindEdit->width() - popupW, m_topQuickFindEdit->height() + 2));
    if (auto* scr = QApplication::screenAt(m_topQuickFindEdit->mapToGlobal(QPoint(0, 0)))) {
        const QRect avail = scr->availableGeometry();
        if (below.x() < avail.left()) {
            below.setX(avail.left());
        }
        if (below.x() + popupW > avail.right()) {
            below.setX(std::max(avail.left(), avail.right() - popupW));
        }
    }
    m_quickFindPopup->move(below);
    m_quickFindPopup->resize(popupW, popupH);
    m_quickFindPopup->show();
}

void MainWindow::moveQuickAccessSelection(int delta) {
    if (!m_quickFindPopup || m_quickFindPopup->count() == 0) return;
    const int n = m_quickFindPopup->count();
    int cur = m_quickFindPopup->currentRow();
    for (int step = 0; step < n; ++step) {
        cur = (cur + delta + n) % n;
        if (m_quickFindPopup->item(cur)->flags() & Qt::ItemIsEnabled) {
            m_quickFindPopup->setCurrentRow(cur);
            return;
        }
    }
}

void MainWindow::executeQuickAccessItem(QListWidgetItem* item) {
    if (!item || !(item->flags() & Qt::ItemIsEnabled)) return;
    const int kind = item->data(kQaRoleKind).toInt();
    const QString payload = item->data(kQaRolePayload).toString();

    if (m_quickFindPopup) m_quickFindPopup->hide();
    if (m_topQuickFindEdit) {
        const QSignalBlocker blocker(m_topQuickFindEdit);
        m_topQuickFindEdit->clear();
        m_topQuickFindEdit->clearFocus();
    }

    if (kind == kQaKindCommand) {
        for (const auto& cmd : buildQuickCommands()) {
            if (cmd.id == payload) {
                if (cmd.execute) cmd.execute();
                return;
            }
        }
    } else if (kind == kQaKindProject) {
        if (m_ws && m_ws->isOpen()) {
            switchModule(payload, m_currentModule);
        }
    } else if (kind == kQaKindArtifact) {
        navigateToArtifact(payload);
    }
}

void MainWindow::scheduleGitStatusRefresh(bool immediate) {
    if (!m_ws || !m_ws->isOpen()) {
        if (m_gitRefreshTimer) m_gitRefreshTimer->stop();
        ++m_gitRequestSeq;
        m_lastGitStatus = {};
        if (m_statusGitBtn) m_statusGitBtn->setVisible(false);
        if (m_bottomDock) m_bottomDock->setGitStatus(m_lastGitStatus, QString());
        return;
    }
    if (immediate) {
        if (m_gitRefreshTimer) m_gitRefreshTimer->stop();
        runGitStatusRefresh();
    } else if (m_gitRefreshTimer) {
        m_gitRefreshTimer->start();
    }
}

void MainWindow::runGitStatusRefresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    const quint64 seq = ++m_gitRequestSeq;
    const QString root = m_ws->workspaceRoot();
    GitService::inspectStatusAsync(root, this, [this, seq, root](GitStatusSummary summary) {
        if (seq != m_gitRequestSeq || !m_ws || !m_ws->isOpen() || m_ws->workspaceRoot() != root) {
            return;
        }
        m_lastGitStatus = summary;
        if (m_projectHomeView) {
            m_projectHomeView->setGitStatus(summary);
        }
        if (m_bottomDock) {
            m_bottomDock->setGitStatus(summary, root);
        }
        if (!m_statusGitBtn) return;
        if (!summary.isRepo) {
            m_statusGitBtn->setVisible(false);
            return;
        }
        const QString branch = summary.branch.isEmpty() ? tr("HEAD") : summary.branch;
        const int modCount = summary.changedFiles.size();
        m_statusGitBtn->setText(modCount > 0
            ? tr("Git: %1 (%2 mod)").arg(branch).arg(modCount)
            : tr("Git: %1").arg(branch));
        m_statusGitBtn->setToolTip(
            tr("Branch: %1\nStaged: %2 | Modified: %3 | Untracked: %4\nAhead: %5 | Behind: %6\nClick to inspect changes and diffs.")
                .arg(branch)
                .arg(summary.stagedCount)
                .arg(summary.modifiedCount)
                .arg(summary.untrackedCount)
                .arg(summary.aheadCount)
                .arg(summary.behindCount));
        m_statusGitBtn->setVisible(true);
    });
}

void MainWindow::onShowGitStatusDialog() {
    if (!m_ws || !m_ws->isOpen() || !m_lastGitStatus.isRepo) return;
    const QString branch = m_lastGitStatus.branch.isEmpty() ? tr("HEAD") : m_lastGitStatus.branch;

    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("GitStatusDialog"));
    dlg.setWindowTitle(tr("Git Status — %1").arg(branch));
    dlg.resize(860, 540);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setSpacing(6);

    auto* summaryLbl = new QLabel(
        tr("Branch: <b>%1</b>  |  Staged: %2  |  Modified: %3  |  Untracked: %4  |  Ahead: %5  |  Behind: %6")
            .arg(branch.toHtmlEscaped())
            .arg(m_lastGitStatus.stagedCount)
            .arg(m_lastGitStatus.modifiedCount)
            .arg(m_lastGitStatus.untrackedCount)
            .arg(m_lastGitStatus.aheadCount)
            .arg(m_lastGitStatus.behindCount),
        &dlg);
    lay->addWidget(summaryLbl);

    auto* splitter = new QSplitter(Qt::Horizontal, &dlg);
    splitter->setChildrenCollapsible(false);

    auto* fileList = new QListWidget(splitter);
    fileList->setObjectName(QStringLiteral("GitChangedFilesList"));
    fileList->setAlternatingRowColors(true);

    auto* diffEdit = new QPlainTextEdit(splitter);
    diffEdit->setObjectName(QStringLiteral("GitDiffViewer"));
    diffEdit->setReadOnly(true);
    diffEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    diffEdit->setLineWrapMode(QPlainTextEdit::NoWrap);

    splitter->addWidget(fileList);
    splitter->addWidget(diffEdit);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({260, 560});
    lay->addWidget(splitter, 1);

    if (m_lastGitStatus.changedFiles.isEmpty()) {
        auto* clean = new QListWidgetItem(tr("Working tree clean — no uncommitted changes."), fileList);
        clean->setFlags(Qt::NoItemFlags);
        diffEdit->setPlainText(tr("No uncommitted file diffs in this repository."));
    } else {
        for (const QString& f : m_lastGitStatus.changedFiles) {
            fileList->addItem(f);
        }
    }

    connect(fileList, &QListWidget::currentTextChanged, &dlg, [this, diffEdit](const QString& relPath) {
        if (relPath.isEmpty()) {
            diffEdit->clear();
            return;
        }
        const QString diff = GitService::fileDiff(m_ws->workspaceRoot(), relPath);
        if (diff.isEmpty()) {
            diffEdit->setPlainText(tr("No git diff available for '%1' (untracked or binary file).").arg(relPath));
        } else {
            diffEdit->setPlainText(diff);
        }
    });
    if (!m_lastGitStatus.changedFiles.isEmpty()) {
        fileList->setCurrentRow(0);
    }

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(btns);

    dlg.exec();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!confirmCloseAllDirtyEditorsAndWiki()) {
        event->ignore();
        return;
    }
    if (m_layoutSaveTimer) {
        m_layoutSaveTimer->stop();
    }
    m_pendingStartupState.clear();

    bool layoutChangedBeforeSave = false;
    if (m_focusModeActive) {
        toggleFocusMode();
        layoutChangedBeforeSave = true;
    }
    if (m_widgetCatalogDock) {
        m_widgetCatalogDock->hide();
    }

    const bool canSaveDockState = (m_ws && m_ws->isOpen()) || !AppSettings::hidePanelsOnWelcome();
    if (canSaveDockState && (!m_openEditorDocks.isEmpty() || !m_openRunnerDocks.isEmpty())) {
        // Close transient dynamic editor/test-runner docks before capturing saveState()
        // so stale dynamic dock names never pollute the persisted workbench layout.
        closeAllEditorDocks(true);
        closeAllTestRunnerDocks(true);
        if (m_workspaceDock) {
            m_workspaceDock->show();
            m_workspaceDock->raise();
        }
        layoutChangedBeforeSave = true;
    }
    if (layoutChangedBeforeSave && layout()) {
        layout()->activate();
    }

    saveWorkbenchLayout(canSaveDockState);
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    if (!m_pendingStartupState.isEmpty() && isMaximized() && !m_applyingDockState) {
        const QByteArray st = std::exchange(m_pendingStartupState, QByteArray());
        m_maximizedStartupDone = true;
        m_applyingDockState = true;
        QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
        if (restoreState(st)) {
            syncRestoredDockState(settings);
        }
        m_applyingDockState = false;
        ensureFloatingDocksOnScreen();
        return;
    }
    if (isVisible() && !m_applyingDockState) {
        scheduleLayoutSave();
    }
}

void MainWindow::moveEvent(QMoveEvent* event) {
    QMainWindow::moveEvent(event);
    if (isVisible() && !m_applyingDockState) {
        scheduleLayoutSave();
    }
}

void MainWindow::setupMenusAndToolbar() {
    // 1. &File
    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    m_actNewProject = fileMenu->addAction(IconProvider::newSubproject(),
                                          tr("&New Project..."), QKeySequence::New,
                                          this, &MainWindow::onNewWorkspace);
    m_actNewProject->setObjectName(QStringLiteral("ActionNewProject"));
    m_actNewProject->setToolTip(tr("Create New Engineering Project"));

    fileMenu->addAction(IconProvider::project(),
                        tr("&Open Project Folder..."), QKeySequence::Open,
                        this, &MainWindow::onOpenWorkspace);

    m_actReload = fileMenu->addAction(IconProvider::reload(),
                                      tr("&Reload from Disk"),
                                      this, &MainWindow::onReloadFromDisk);
    m_actReload->setObjectName(QStringLiteral("ActionReloadFromDisk"));
    m_actReload->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    m_actReload->setToolTip(tr("Reload Project from Disk (Ctrl+R)"));

    fileMenu->addSeparator();
    m_actCloseTab = fileMenu->addAction(tr("&Close Editor"), this, &MainWindow::closeCurrentEditorTab);
    m_actCloseTab->setObjectName(QStringLiteral("ActionCloseTab"));
    {
        QList<QKeySequence> closeSeqs = QKeySequence::keyBindings(QKeySequence::Close);
        const QKeySequence ctrlW(Qt::CTRL | Qt::Key_W);
        if (!closeSeqs.contains(ctrlW)) closeSeqs.prepend(ctrlW);
        m_actCloseTab->setShortcuts(closeSeqs);
    }
    m_actCloseTab->setEnabled(false);

    m_actCloseAllEditors = fileMenu->addAction(tr("Close &All Editors"), this, [this]() {
        closeAllEditorDocks(false);
    });
    m_actCloseAllEditors->setObjectName(QStringLiteral("ActionCloseAllEditors"));
    m_actCloseAllEditors->setEnabled(false);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("E&xit"), QKeySequence::Quit, this, &QWidget::close);

    // 2. &Edit
    auto* editMenu = menuBar()->addMenu(tr("&Edit"));
    m_actQuickAccess = editMenu->addAction(IconProvider::search(),
                                           tr("&Quick Access..."),
                                           this, &MainWindow::focusQuickAccess);
    m_actQuickAccess->setObjectName(QStringLiteral("ActionQuickAccess"));
    m_actQuickAccess->setShortcuts({
        QKeySequence(QStringLiteral("Ctrl+K")),
        QKeySequence(QStringLiteral("Ctrl+3"))
    });

    m_actCloneArtifact = editMenu->addAction(IconProvider::clone(),
                                             tr("Clone Selected &Artifact"),
                                             this, &MainWindow::onCloneSelectedArtifact);
    m_actCloneArtifact->setObjectName(QStringLiteral("ActionCloneArtifact"));

    // 3. &Navigate
    auto* navMenu = menuBar()->addMenu(tr("&Navigate"));
    m_actNavBack = navMenu->addAction(
        style()->standardIcon(QStyle::SP_ArrowBack),
        tr("&Back"),
        this,
        &MainWindow::navigateBack);
    m_actNavBack->setObjectName(QStringLiteral("ActionNavBack"));
    {
        QList<QKeySequence> backSeqs = QKeySequence::keyBindings(QKeySequence::Back);
        const QKeySequence altLeft(Qt::ALT | Qt::Key_Left);
        if (!backSeqs.contains(altLeft)) backSeqs.prepend(altLeft);
        m_actNavBack->setShortcuts(backSeqs);
    }
    m_actNavBack->setToolTip(tr("Back (Alt+Left / Mouse Back)"));
    m_actNavBack->setEnabled(false);

    m_actNavForward = navMenu->addAction(
        style()->standardIcon(QStyle::SP_ArrowForward),
        tr("&Forward"),
        this,
        &MainWindow::navigateForward);
    m_actNavForward->setObjectName(QStringLiteral("ActionNavForward"));
    {
        QList<QKeySequence> fwdSeqs = QKeySequence::keyBindings(QKeySequence::Forward);
        const QKeySequence altRight(Qt::ALT | Qt::Key_Right);
        if (!fwdSeqs.contains(altRight)) fwdSeqs.prepend(altRight);
        m_actNavForward->setShortcuts(fwdSeqs);
    }
    m_actNavForward->setToolTip(tr("Forward (Alt+Right / Mouse Forward)"));
    m_actNavForward->setEnabled(false);

    navMenu->addSeparator();
    auto* goToViewMenu = navMenu->addMenu(tr("&Go to View"));
    auto* modGroup = new QActionGroup(this);
    modGroup->setExclusive(true);
    auto addModAction = [&](ModuleKind kind, const QString& objName, const QIcon& ic, const QString& label) {
        auto* act = goToViewMenu->addAction(ic, label);
        act->setObjectName(objName);
        act->setCheckable(true);
        modGroup->addAction(act);
        m_moduleActions.insert(kind, act);
        connect(act, &QAction::triggered, this, [this, kind]() {
            if (m_ws && m_ws->isOpen()) {
                switchModule(m_currentProjectPath, kind);
            }
        });
    };

    addModAction(ModuleKind::ProjectHome,  QStringLiteral("ActionModule_ProjectHome"),  IconProvider::projectHome(),  tr("Project Home"));
    addModAction(ModuleKind::Requirements, QStringLiteral("ActionModule_Requirements"), IconProvider::requirements(), tr("Requirements"));
    addModAction(ModuleKind::Wiki,         QStringLiteral("ActionModule_Wiki"),         IconProvider::wiki(),         tr("Wiki"));
    addModAction(ModuleKind::Tests,        QStringLiteral("ActionModule_Tests"),        IconProvider::tests(),        tr("Tests"));
    addModAction(ModuleKind::Fmea,         QStringLiteral("ActionModule_Fmea"),         IconProvider::fmea(),         tr("FMEA"));
    addModAction(ModuleKind::Traceability, QStringLiteral("ActionModule_Traceability"), IconProvider::traceability(), tr("Traceability"));
    addModAction(ModuleKind::Tasks,        QStringLiteral("ActionModule_Tasks"),        IconProvider::tasks(),        tr("Tasks"));
    addModAction(ModuleKind::Kanban,       QStringLiteral("ActionModule_Kanban"),       IconProvider::kanban(),       tr("Kanban Board"));
    addModAction(ModuleKind::Gantt,        QStringLiteral("ActionModule_Gantt"),        IconProvider::gantt(),        tr("Gantt Timeline"));
    addModAction(ModuleKind::Calendar,     QStringLiteral("ActionModule_Calendar"),     IconProvider::calendar(),     tr("Calendar"));
    addModAction(ModuleKind::Milestones,   QStringLiteral("ActionModule_Milestones"),   IconProvider::milestones(),   tr("Milestones"));
    addModAction(ModuleKind::Sprints,      QStringLiteral("ActionModule_Sprints"),      IconProvider::sprint(),       tr("Sprints && Backlog"));
    addModAction(ModuleKind::Lifecycle,    QStringLiteral("ActionModule_Lifecycle"),    IconProvider::lifecycle(),    tr("Lifecycle && Gates"));
    addModAction(ModuleKind::Baselines,    QStringLiteral("ActionModule_Baselines"),    IconProvider::baselines(),    tr("Baselines"));

    navMenu->addSeparator();
    navMenu->addAction(IconProvider::traceability(),
                       tr("&Traceability Graph"),
                       QKeySequence(QStringLiteral("Ctrl+Shift+T")),
                       this, [this]() {
        if (m_ws && m_ws->isOpen()) {
            switchModule(m_currentProjectPath, ModuleKind::Traceability);
        }
    });

    // 4. &Project
    auto* projMenu = menuBar()->addMenu(tr("&Project"));
    auto* actNewSubproject = projMenu->addAction(IconProvider::newSubproject(),
                                                 tr("New &Subproject..."), this, [this]() {
        onNewSubproject(m_currentProjectPath);
    });
    actNewSubproject->setObjectName(QStringLiteral("ActionNewSubproject"));
    actNewSubproject->setToolTip(tr("Create New Subproject under Current Project"));
    projMenu->addAction(m_actQuickAccess);
    projMenu->addAction(IconProvider::suspectLink(),
                        tr("&Suspect Links..."),
                        this, &MainWindow::onShowSuspectLinksDialog);
    projMenu->addAction(IconProvider::properties(),
                        tr("Project &Properties..."),
                        this, [this]() {
        onShowProjectProperties(m_currentProjectPath);
    });

    // 5. &Window (Docking Workbench + Workspace Slots F1..F12 + Focus Mode Ctrl+M)
    auto* windowMenu = menuBar()->addMenu(tr("&Window"));
    m_actToggleFocusMode = windowMenu->addAction(
        IconProvider::dashboard(),
        tr("&Focus Mode (Hide Docked Panels)"),
        this,
        &MainWindow::toggleFocusMode);
    m_actToggleFocusMode->setObjectName(QStringLiteral("ActionToggleFocusMode"));
    m_actToggleFocusMode->setCheckable(true);
    m_actToggleFocusMode->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_M));
    m_actToggleFocusMode->setShortcutContext(Qt::WindowShortcut);
    m_actToggleFocusMode->setToolTip(tr("Hide or restore docked panels while keeping floating windows untouched (Ctrl+M)"));
    addAction(m_actToggleFocusMode);

    auto* layoutMenu = windowMenu->addMenu(tr("&Layout Slots (F1–F12)"));
    auto* loadLayoutMenu = layoutMenu->addMenu(tr("&Load Workspace (F1–F12)"));
    auto* saveLayoutMenu = layoutMenu->addMenu(tr("&Save Workspace (Ctrl+F1–F12)"));

    for (int slot = 1; slot <= kLayoutSlotCount; ++slot) {
        const auto fKey = static_cast<Qt::Key>(Qt::Key_F1 + (slot - 1));

        auto* actLoad = loadLayoutMenu->addAction(IconProvider::dashboard(), tr("Layout F%1").arg(slot));
        actLoad->setObjectName(QStringLiteral("ActionLoadLayout_%1").arg(slot));
        actLoad->setShortcut(QKeySequence(fKey));
        actLoad->setShortcutContext(Qt::WindowShortcut);
        connect(actLoad, &QAction::triggered, this, [this, slot]() {
            loadInterfaceLayoutSlot(slot);
        });
        addAction(actLoad);
        m_loadLayoutActions.insert(slot, actLoad);

        auto* actSave = saveLayoutMenu->addAction(IconProvider::save(), tr("Save to Slot F%1").arg(slot));
        actSave->setObjectName(QStringLiteral("ActionSaveLayout_%1").arg(slot));
        actSave->setShortcut(QKeySequence(Qt::CTRL | fKey));
        actSave->setShortcutContext(Qt::WindowShortcut);
        connect(actSave, &QAction::triggered, this, [this, slot]() {
            saveInterfaceLayoutSlot(slot);
        });
        addAction(actSave);
        m_saveLayoutActions.insert(slot, actSave);
    }
    layoutMenu->addSeparator();
    auto* actClearLayouts = layoutMenu->addAction(IconProvider::del(), tr("Clear All Saved Layouts"),
                                                  this, &MainWindow::clearInterfaceLayoutSlots);
    actClearLayouts->setObjectName(QStringLiteral("ActionClearLayouts"));
    auto* actResetLayout = layoutMenu->addAction(IconProvider::reload(), tr("&Reset Panel Layout"),
                                                 this, &MainWindow::onResetLayout);
    actResetLayout->setObjectName(QStringLiteral("ActionResetLayout"));
    refreshLayoutSlotActions();

    windowMenu->addSeparator();
    auto* actWorkspaceToggle = m_workspaceDock->toggleViewAction();
    actWorkspaceToggle->setObjectName(QStringLiteral("ActionToggleWorkspace"));
    actWorkspaceToggle->setIcon(IconProvider::dashboard());
    actWorkspaceToggle->setText(tr("Workspace"));
    windowMenu->addAction(actWorkspaceToggle);

    auto* actExplorerToggle = m_explorerDock->toggleViewAction();
    actExplorerToggle->setIcon(IconProvider::project());
    actExplorerToggle->setText(tr("Project Explorer"));
    actExplorerToggle->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    windowMenu->addAction(actExplorerToggle);

    auto* actViewsToggle = m_viewsDock->toggleViewAction();
    actViewsToggle->setObjectName(QStringLiteral("ActionToggleViews"));
    actViewsToggle->setIcon(IconProvider::dashboard());
    actViewsToggle->setText(tr("Views"));
    windowMenu->addAction(actViewsToggle);

    auto* actOutlineToggle = m_outlineDock->toggleViewAction();
    actOutlineToggle->setObjectName(QStringLiteral("ActionToggleOutline"));
    actOutlineToggle->setIcon(IconProvider::reqHeading());
    actOutlineToggle->setText(tr("Outline"));
    windowMenu->addAction(actOutlineToggle);

    auto* actInspToggle = m_inspectorDock->toggleViewAction();
    actInspToggle->setIcon(IconProvider::inspector());
    actInspToggle->setText(tr("Artifact Inspector"));
    actInspToggle->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    windowMenu->addAction(actInspToggle);

    windowMenu->addSeparator();
    auto wireIndividualBottomToggle = [&](QDockWidget* dock, const QString& objName, const QIcon& ic, const QString& label) {
        if (!dock) return;
        auto* act = dock->toggleViewAction();
        act->setObjectName(objName);
        act->setIcon(ic);
        act->setText(label);
        windowMenu->addAction(act);
    };
    wireIndividualBottomToggle(m_bottomDock->problemsDock(), QStringLiteral("ActionToggleProblemsDock"),
                               IconProvider::fmeaFailure(QStringLiteral("Medium")), tr("Problems && Warnings"));
    wireIndividualBottomToggle(m_bottomDock->activityDock(), QStringLiteral("ActionToggleActivityDock"),
                               IconProvider::calendar(), tr("Activity Feed"));
    wireIndividualBottomToggle(m_bottomDock->traceabilityDock(), QStringLiteral("ActionToggleTraceabilityDock"),
                               IconProvider::traceability(), tr("Traceability"));
    wireIndividualBottomToggle(m_bottomDock->gitDock(), QStringLiteral("ActionToggleGitDock"),
                               IconProvider::properties(), tr("Git / Status"));

    windowMenu->addSeparator();
    auto* actBottomToggle = windowMenu->addAction(
        IconProvider::fmeaWorksheet(),
        tr("Toggle Bottom Panel"),
        QKeySequence(QStringLiteral("Ctrl+J")),
        this, [this]() {
            if (m_bottomDock) {
                m_bottomDock->toggleGroupVisibility();
                if (m_bottomDock->isAnyVisible()) {
                    QTimer::singleShot(0, this, [this]() {
                        if (!m_bottomDock || !m_bottomDock->isAnyVisible()) return;
                        QDockWidget* activeBottom = m_bottomDock->dockForTab(m_bottomDock->currentTab());
                        if (!activeBottom || activeBottom->isHidden() || activeBottom->isFloating()) {
                            for (QDockWidget* d : m_bottomDock->allDocks()) {
                                if (d && !d->isHidden() && !d->isFloating()) {
                                    activeBottom = d;
                                    break;
                                }
                            }
                        }
                        if (activeBottom && activeBottom->height() < 60) {
                            const int botH = 205;
                            if (m_workspaceDock && m_workspaceDock->isVisible() && !m_workspaceDock->isFloating()) {
                                const int availH = std::max(height() - 120, 480);
                                resizeDocks({m_workspaceDock, activeBottom},
                                            {std::max(320, availH - botH), botH},
                                            Qt::Vertical);
                            } else {
                                resizeDocks({activeBottom}, {botH}, Qt::Vertical);
                            }
                        }
                    });
                }
            }
        });
    actBottomToggle->setObjectName(QStringLiteral("ActionToggleWorkbenchPanel"));

    windowMenu->addSeparator();
    windowMenu->addAction(tr("Reset Panel Layout"), this, &MainWindow::onResetLayout);

    // 6. &Settings
    auto* settingsMenu = menuBar()->addMenu(tr("&Settings"));
    QKeySequence prefSeq(QKeySequence::Preferences);
    if (prefSeq.isEmpty()) prefSeq = QKeySequence(QStringLiteral("Ctrl+,"));
    settingsMenu->addAction(IconProvider::themed({"preferences-system", "configure"}, "cog"),
                            tr("&Configure Advanced-PLM..."),
                            prefSeq,
                            this, &MainWindow::onShowSettingsDialog);

    // 7. &Help
    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(tr("&About Advanced-PLM"), this, [this]() {
        QMessageBox::about(this, tr("About Advanced-PLM"),
                           tr("<b>Advanced-PLM %1</b><br>"
                              "Structured Hardware & Software Engineering Management.<br>"
                              "All items are stored as human-readable YAML and Markdown files inside your project folder for clean Git version control.")
                               .arg(QStringLiteral(PLM_APP_VERSION)));
    });

    // Clean Classic Eclipse MainToolBar
    m_navToolBar = addToolBar(tr("Navigation"));
    auto* tb = m_navToolBar;
    tb->setObjectName(QStringLiteral("MainToolBar"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    tb->setIconSize(QSize(16, 16));
    tb->hide();

    auto setIconOnly = [tb](QAction* act) {
        if (auto* btn = qobject_cast<QToolButton*>(tb->widgetForAction(act))) {
            btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        }
    };

    // Left: New Subproject, Reload (F5) | Back, Forward | Clickable Breadcrumb trail
    tb->addAction(actNewSubproject);
    tb->addAction(m_actReload);
    setIconOnly(actNewSubproject);
    setIconOnly(m_actReload);
    tb->addSeparator();

    tb->addAction(m_actNavBack);
    tb->addAction(m_actNavForward);
    setIconOnly(m_actNavBack);
    setIconOnly(m_actNavForward);
    tb->addSeparator();

    // Single expanding toolbar container: Breadcrumb pinned left, Quick Access + Subprojects pinned rock-solid to far right
    auto* toolbarFillW = new QWidget(tb);
    toolbarFillW->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* toolbarFillLay = new QHBoxLayout(toolbarFillW);
    toolbarFillLay->setContentsMargins(2, 0, 4, 0);
    toolbarFillLay->setSpacing(6);

    m_breadcrumbWidget = new QWidget(toolbarFillW);
    m_breadcrumbWidget->setObjectName(QStringLiteral("BreadcrumbWidget"));
    m_breadcrumbWidget->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    m_breadcrumbLayout = new QHBoxLayout(m_breadcrumbWidget);
    m_breadcrumbLayout->setContentsMargins(0, 0, 0, 0);
    m_breadcrumbLayout->setSpacing(2);
    m_breadcrumbWidget->hide();
    toolbarFillLay->addWidget(m_breadcrumbWidget);

    toolbarFillLay->addStretch(1);

    // Right: Quick Access (Ctrl+K) + Global [✓] Subprojects (pinned flush right)
    auto* rightToolsW = new QWidget(toolbarFillW);
    rightToolsW->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto* rightToolsLay = new QHBoxLayout(rightToolsW);
    rightToolsLay->setContentsMargins(0, 0, 0, 0);
    rightToolsLay->setSpacing(8);
    rightToolsLay->setSizeConstraint(QLayout::SetFixedSize);

    m_topQuickFindEdit = new QLineEdit(rightToolsW);
    m_topQuickFindEdit->setObjectName(QStringLiteral("QuickAccessEdit"));
    m_topQuickFindEdit->setPlaceholderText(tr("Quick Access (Ctrl+K)"));
    m_topQuickFindEdit->setToolTip(tr("Search artifacts, projects, or type '>' for commands (Ctrl+K / Ctrl+3)"));
    m_topQuickFindEdit->setFixedWidth(220);
    m_topQuickFindEdit->setClearButtonEnabled(true);
    m_topQuickFindEdit->addAction(IconProvider::search(), QLineEdit::LeadingPosition);

    // Unified Quick Access popup directly below Quick Access input
    m_quickFindPopup = new QListWidget(this);
    m_quickFindPopup->setObjectName(QStringLiteral("QuickAccessPopup"));
    m_quickFindPopup->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    m_quickFindPopup->setFocusPolicy(Qt::NoFocus);
    m_quickFindPopup->setAlternatingRowColors(true);
    m_quickFindPopup->setMinimumWidth(440);
    m_quickFindPopup->setMaximumHeight(360);
    m_quickFindPopup->hide();

    connect(m_topQuickFindEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        updateQuickAccessPopup(text, false);
    });
    connect(m_topQuickFindEdit, &QLineEdit::returnPressed, this, [this]() {
        if (m_quickFindPopup && m_quickFindPopup->isVisible()) {
            executeQuickAccessItem(m_quickFindPopup->currentItem());
        } else {
            updateQuickAccessPopup(m_topQuickFindEdit->text(), true);
        }
    });
    connect(m_topQuickFindEdit, &QLineEdit::editingFinished, this, [this]() {
        QTimer::singleShot(150, this, [this]() {
            if (m_quickFindPopup && m_topQuickFindEdit && !m_topQuickFindEdit->hasFocus()) {
                m_quickFindPopup->hide();
            }
        });
    });
    connect(m_quickFindPopup, &QListWidget::itemClicked, this, &MainWindow::executeQuickAccessItem);

    m_globalIncludeSubsCheck = new QCheckBox(tr("Subprojects"), rightToolsW);
    m_globalIncludeSubsCheck->setObjectName(QStringLiteral("GlobalIncludeSubprojectsCheck"));
    m_globalIncludeSubsCheck->setChecked(true);
    m_globalIncludeSubsCheck->setToolTip(tr("Include artifacts from nested subprojects across views"));
    connect(m_globalIncludeSubsCheck, &QCheckBox::toggled, this, &MainWindow::propagateIncludeSubprojects);

    rightToolsLay->addWidget(m_topQuickFindEdit);
    rightToolsLay->addWidget(m_globalIncludeSubsCheck);
    toolbarFillLay->addWidget(rightToolsW, 0, Qt::AlignRight | Qt::AlignVCenter);

    m_breadcrumbAction = tb->addWidget(toolbarFillW);

    menuBar()->adjustSize();
    menuBar()->updateGeometry();

    m_notifBlinkTimer = new QTimer(this);
    m_notifBlinkTimer->setInterval(650);
    connect(m_notifBlinkTimer, &QTimer::timeout, this, [this]() {
        if (m_notifAlertCount <= 0 || !m_notifBtn) return;
        m_notifBlinkState = !m_notifBlinkState;
        m_notifBtn->setIcon(m_notifBlinkState ? IconProvider::alertSeverity(QStringLiteral("High"))
                                              : IconProvider::suspectLink());
        QPalette pal = m_notifBtn->palette();
        pal.setColor(QPalette::ButtonText, m_notifBlinkState ? QColor(198, 40, 40) : palette().text().color());
        m_notifBtn->setPalette(pal);
    });
}

void MainWindow::setupStatusBar() {
    auto* sb = statusBar();
    m_statusWorkspaceLabel = new QLabel(tr("No project open"), sb);
    m_statusGitBtn = new QPushButton(sb);
    m_statusGitBtn->setObjectName(QStringLiteral("StatusGitButton"));
    m_statusGitBtn->setFlat(true);
    m_statusGitBtn->setVisible(false);

    m_statusPhaseBtn = new QPushButton(IconProvider::lifecycle(), QString(), sb);
    m_statusPhaseBtn->setObjectName(QStringLiteral("ContextPhaseButton"));
    m_statusPhaseBtn->setFlat(true);
    m_statusPhaseBtn->setVisible(false);

    m_statusSprintBtn = new QPushButton(IconProvider::sprint(), QString(), sb);
    m_statusSprintBtn->setObjectName(QStringLiteral("ContextSprintButton"));
    m_statusSprintBtn->setFlat(true);
    m_statusSprintBtn->setVisible(false);

    m_statusSuspectBtn = new QPushButton(tr("Suspect Links: 0"), sb);
    m_statusSuspectBtn->setFlat(true);

    m_notifBtn = new QPushButton(IconProvider::alertSeverity(QStringLiteral("Low")), tr("Warnings (0)"), sb);
    m_notifBtn->setObjectName(QStringLiteral("WarningsButton"));
    m_notifBtn->setFlat(true);
    m_notifBtn->setToolTip(tr("Review Suspect Links, High-Priority FMEA risks, and YAML warnings"));

    sb->addWidget(m_statusWorkspaceLabel, 1);
    sb->addPermanentWidget(m_statusGitBtn);
    sb->addPermanentWidget(m_statusPhaseBtn);
    sb->addPermanentWidget(m_statusSprintBtn);
    sb->addPermanentWidget(m_statusSuspectBtn);
    sb->addPermanentWidget(m_notifBtn);

    connect(m_statusGitBtn, &QPushButton::clicked, this, [this]() {
        if (!m_ws || !m_ws->isOpen() || !m_bottomDock) return;
        m_bottomDock->showTab(WorkbenchBottomDock::Tab::Git);
    });
    connect(m_statusPhaseBtn, &QPushButton::clicked, this, [this]() {
        if (m_ws && m_ws->isOpen()) switchModule(m_currentProjectPath, ModuleKind::Lifecycle);
    });
    connect(m_statusSprintBtn, &QPushButton::clicked, this, [this]() {
        if (m_ws && m_ws->isOpen()) {
            switchModule(m_currentProjectPath, ModuleKind::Sprints);
        }
    });
    connect(m_statusSuspectBtn, &QPushButton::clicked, this, &MainWindow::onShowSuspectLinksDialog);
    connect(m_notifBtn, &QPushButton::clicked, this, &MainWindow::onShowNotificationsDialog);
}

QString MainWindow::moduleTitle(ModuleKind kind) const {
    switch (kind) {
    case ModuleKind::ProjectHome:  return tr("Project Home");
    case ModuleKind::Requirements: return tr("Requirements");
    case ModuleKind::Wiki:         return tr("Documentation (Wiki)");
    case ModuleKind::Tests:        return tr("Tests & Verification");
    case ModuleKind::Fmea:         return tr("Failure Modes (FMEA)");
    case ModuleKind::Traceability: return tr("Traceability Graph");
    case ModuleKind::Tasks:        return tr("Tasks (Work Breakdown)");
    case ModuleKind::Kanban:       return tr("Kanban Board");
    case ModuleKind::Gantt:        return tr("Gantt Timeline");
    case ModuleKind::Calendar:     return tr("Calendar");
    case ModuleKind::Milestones:   return tr("Milestones");
    case ModuleKind::Sprints:      return tr("Sprints & Backlog");
    case ModuleKind::Lifecycle:    return tr("Lifecycle & Gates");
    case ModuleKind::Baselines:    return tr("Baselines & Diff");
    }
    return tr("Workspace");
}

QString MainWindow::shortModuleTitle(ModuleKind kind) const {
    switch (kind) {
    case ModuleKind::ProjectHome:  return tr("Project Home");
    case ModuleKind::Requirements: return tr("Requirements");
    case ModuleKind::Wiki:         return tr("Wiki");
    case ModuleKind::Tests:        return tr("Tests");
    case ModuleKind::Fmea:         return tr("FMEA");
    case ModuleKind::Traceability: return tr("Traceability");
    case ModuleKind::Tasks:        return tr("Tasks");
    case ModuleKind::Kanban:       return tr("Kanban Board");
    case ModuleKind::Gantt:        return tr("Gantt Timeline");
    case ModuleKind::Calendar:     return tr("Calendar");
    case ModuleKind::Milestones:   return tr("Milestones");
    case ModuleKind::Sprints:      return tr("Sprints & Backlog");
    case ModuleKind::Lifecycle:    return tr("Lifecycle & Gates");
    case ModuleKind::Baselines:    return tr("Baselines");
    }
    return tr("Workspace");
}

void MainWindow::openWorkspacePath(const QString& dirPath) {
    const bool wasOpen = (m_ws && m_ws->isOpen());
    QString err;
    if (!m_ws->openWorkspace(dirPath, &err)) {
        QMessageBox::warning(this, tr("Cannot Open Project"), err);
        return;
    }
    // Close any editors and test runners from previous workspace
    m_navigatingHistory = true;
    closeAllEditorDocks(true);
    closeAllTestRunnerDocks(true);
    resetNavHistory();
    m_navigatingHistory = false;
    updateEditorActionsState();

    m_currentProjectPath = QString();
    m_activeReqSpecId.clear();
    m_activeReqSpecLabel.clear();
    if (m_reqView) m_reqView->selectSpecFromOutline(QString());
    recordRecentProject(dirPath);
    m_explorerDock->refresh();
    if (m_focusModeActive) {
        toggleFocusMode();
    }
    clearFocusModeState();
    if (!wasOpen) {
        applySavedWorkspaceDockLayout();
    } else {
        if (m_navToolBar) m_navToolBar->show();
        if (m_workspaceDock) {
            m_workspaceDock->show();
            m_workspaceDock->raise();
        }
        if (m_widgetCatalogDock) m_widgetCatalogDock->hide();
        saveWorkbenchLayout(true);
    }
    if (m_inspectorDock) {
        m_inspectorDock->clearSelection();
    }
    if (m_bottomDock) {
        m_bottomDock->setCurrentArtifact(QString());
        m_bottomDock->setScope(QString(), !m_globalIncludeSubsCheck || m_globalIncludeSubsCheck->isChecked());
    }
    switchModule(QString(), ModuleKind::ProjectHome);
    updateContextStrip();
    updateStatusBar();
    scheduleGitStatusRefresh(true);
}

void MainWindow::recordRecentProject(const QString& dirPath) {
    const QString clean = QDir::cleanPath(dirPath);
    if (clean.isEmpty()) return;
    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    QStringList recent = s.value(QStringLiteral("recent_projects")).toStringList();
    recent.removeAll(clean);
    recent.prepend(clean);
    while (recent.size() > 6) recent.removeLast();
    s.setValue(QStringLiteral("recent_projects"), recent);
    refreshRecentProjectsList();
}

void MainWindow::refreshRecentProjectsList() {
    if (!m_recentList || !m_recentContainer) return;
    m_recentList->clear();
    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    const QStringList recent = s.value(QStringLiteral("recent_projects")).toStringList();
    for (const QString& path : recent) {
        if (!QDir(path).exists()) continue;
        const QFileInfo fi(path);
        auto* item = new QListWidgetItem(IconProvider::project(), fi.fileName(), m_recentList);
        item->setData(Qt::UserRole, path);
        item->setToolTip(path);
    }
    m_recentContainer->setVisible(m_recentList->count() > 0);
}

void MainWindow::onNewWorkspace() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Select Folder for New Project"));
    if (dir.isEmpty()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Create New Engineering Project"));
    dlg.resize(560, 360);
    auto* rootLay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout();

    auto* nameEdit = new QLineEdit(QStringLiteral("My-Engineering-Project"), &dlg);
    auto* prefixEdit = new QLineEdit(QStringLiteral("SYS"), &dlg);
    prefixEdit->setToolTip(tr("Short uppercase prefix used to generate unique item IDs (e.g., SYS-REQ-001, SYS-TASK-001)."));

    auto* tplCombo = new QComboBox(&dlg);
    tplCombo->addItem(projectTemplateDisplayName(QStringLiteral("generic")), QStringLiteral("generic"));
    tplCombo->addItem(projectTemplateDisplayName(QStringLiteral("nasa_se")), QStringLiteral("nasa_se"));
    tplCombo->addItem(projectTemplateDisplayName(QStringLiteral("fsae")), QStringLiteral("fsae"));

    auto* tplExplain = new QLabel(projectTemplateExplanation(QStringLiteral("generic")), &dlg);
    tplExplain->setWordWrap(true);
    tplExplain->setFrameShape(QFrame::StyledPanel);
    tplExplain->setMargin(8);

    connect(tplCombo, &QComboBox::currentIndexChanged, &dlg, [tplCombo, tplExplain]() {
        tplExplain->setText(projectTemplateExplanation(tplCombo->currentData().toString()));
    });

    auto* enableLc = new QCheckBox(
        tr("Enable step-by-step Project Phase Guide (advisory checklist & reviews — can be turned on/off anytime)"),
        &dlg);
    enableLc->setChecked(true);

    form->addRow(tr("Project Name *:"), nameEdit);
    form->addRow(tr("Artifact ID Prefix *:"), prefixEdit);
    form->addRow(tr("Project Workflow Guide:"), tplCombo);
    rootLay->addLayout(form);
    rootLay->addWidget(tplExplain);
    rootLay->addWidget(enableLc);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    rootLay->addWidget(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (nameEdit->text().trimmed().isEmpty() || prefixEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Fields"), tr("Project Name and Artifact ID Prefix are required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;

    const QString tpl = tplCombo->currentData().toString();
    const QString lcTpl = (tpl == QLatin1String("generic")) ? QStringLiteral("evt_dvt_pvt") : tpl;
    auto cfg = makeDefaultProjectConfig(nameEdit->text().trimmed(), prefixEdit->text().trimmed(), tpl);

    const bool wasOpen = (m_ws && m_ws->isOpen());
    QString err;
    if (!m_ws->createWorkspace(dir, cfg, enableLc->isChecked(), lcTpl, &err)) {
        QMessageBox::warning(this, tr("Error Creating Project"), err);
        return;
    }

    m_navigatingHistory = true;
    closeAllEditorDocks(true);
    closeAllTestRunnerDocks(true);
    resetNavHistory();
    m_navigatingHistory = false;
    updateEditorActionsState();

    m_currentProjectPath = QString();
    m_activeReqSpecId.clear();
    m_activeReqSpecLabel.clear();
    if (m_reqView) m_reqView->selectSpecFromOutline(QString());
    m_explorerDock->refresh();
    if (m_focusModeActive) {
        toggleFocusMode();
    }
    clearFocusModeState();
    if (!wasOpen) {
        applySavedWorkspaceDockLayout();
    } else {
        if (m_navToolBar) m_navToolBar->show();
        if (m_workspaceDock) {
            m_workspaceDock->show();
            m_workspaceDock->raise();
        }
        if (m_widgetCatalogDock) m_widgetCatalogDock->hide();
        saveWorkbenchLayout(true);
    }
    if (m_inspectorDock) {
        m_inspectorDock->clearSelection();
    }
    if (m_bottomDock) {
        m_bottomDock->setCurrentArtifact(QString());
        m_bottomDock->setScope(QString(), !m_globalIncludeSubsCheck || m_globalIncludeSubsCheck->isChecked());
    }
    switchModule(QString(), enableLc->isChecked() ? ModuleKind::Lifecycle : ModuleKind::Tasks);
    updateContextStrip();
    updateStatusBar();
    scheduleGitStatusRefresh(true);
}

void MainWindow::onOpenWorkspace() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Open Advanced-PLM Project Folder"));
    if (!dir.isEmpty()) openWorkspacePath(dir);
}

void MainWindow::onNewSubproject(const QString& parentRelPath) {
    if (!m_ws->isOpen()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Create Subproject"));
    dlg.resize(460, 240);
    auto* form = new QFormLayout(&dlg);
    auto* nameEdit = new QLineEdit(&dlg);
    nameEdit->setPlaceholderText(tr("e.g., Powertrain / Electronics / Firmware / Mechanics"));
    auto* slugEdit = new QLineEdit(&dlg);
    slugEdit->setPlaceholderText(tr("Folder name (optional, auto-generated from Name)"));
    auto* prefixEdit = new QLineEdit(&dlg);
    prefixEdit->setPlaceholderText(tr("Short ID prefix, e.g., PT, EL, FW, MECH"));
    auto* inheritCheck = new QCheckBox(
        tr("Inherit disciplines, sprints, statuses, and FMEA rating scales from parent project"), &dlg);
    inheritCheck->setChecked(true);

    form->addRow(tr("Subproject Name *:"), nameEdit);
    form->addRow(tr("Artifact ID Prefix *:"), prefixEdit);
    form->addRow(tr("Folder Slug:"), slugEdit);
    form->addRow(inheritCheck);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (nameEdit->text().trimmed().isEmpty() || prefixEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Fields"), tr("Subproject Name and Artifact ID Prefix are required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;

    ProjectConfig sub;
    sub.name = nameEdit->text().trimmed();
    sub.prefix = prefixEdit->text().trimmed().toUpper();
    sub.inherits = inheritCheck->isChecked();
    const QString slug = slugEdit->text().trimmed().isEmpty() ? sub.name : slugEdit->text().trimmed();

    QString err;
    if (!m_ws->createSubproject(parentRelPath, slug, sub, &err)) {
        QMessageBox::warning(this, tr("Error Creating Subproject"), err);
        return;
    }
    m_explorerDock->refresh();
    refreshAllViews();
}

void MainWindow::onRenameSubproject(const QString& projectRelPath) {
    if (!m_ws || !m_ws->isOpen() || projectRelPath.isEmpty()) return;
    const ProjectNode* node = m_ws->findProjectNode(projectRelPath);
    if (!node) return;

    bool ok = false;
    const QString newName = QInputDialog::getText(
        this,
        tr("Rename Subproject"),
        tr("Subproject Name:"),
        QLineEdit::Normal,
        node->rawConfig.name,
        &ok).trimmed();
    if (!ok || newName.isEmpty() || newName == node->rawConfig.name) return;

    QString err;
    if (!m_ws->renameSubproject(projectRelPath, newName, &err)) {
        QMessageBox::warning(this, tr("Rename Subproject Failed"), err);
        return;
    }
    m_explorerDock->refresh();
    updateContextStrip();
    updateStatusBar();
    refreshAllViews();
}

void MainWindow::onDeleteSubproject(const QString& projectRelPath) {
    if (!m_ws || !m_ws->isOpen() || projectRelPath.isEmpty()) return;
    const ProjectNode* node = m_ws->findProjectNode(projectRelPath);
    if (!node) return;

    const auto ans = QMessageBox::warning(
        this,
        tr("Delete Subproject"),
        tr("Delete subproject '%1 [%2]' and all of its files from disk?\n\nThis action cannot be undone.")
            .arg(node->rawConfig.name, node->rawConfig.prefix),
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel);
    if (ans != QMessageBox::Yes) return;

    // Close any open editors whose artifacts live inside the deleted subproject
    const QStringList openIds = m_openEditors.keys();
    for (const QString& id : openIds) {
        const auto sum = m_ws->index().findArtifact(id);
        if (sum && (sum->projectPath == projectRelPath ||
                    sum->projectPath.startsWith(projectRelPath + QLatin1Char('/')))) {
            closeEditorTabByArtifactId(id);
        }
    }

    QString err;
    if (!m_ws->deleteSubproject(projectRelPath, &err)) {
        QMessageBox::warning(this, tr("Delete Subproject Failed"), err);
        return;
    }

    if (m_currentProjectPath == projectRelPath ||
        m_currentProjectPath.startsWith(projectRelPath + QLatin1Char('/'))) {
        m_currentProjectPath = QString();
    }
    m_explorerDock->refresh();
    switchModule(m_currentProjectPath, m_currentModule);
    updateContextStrip();
    updateStatusBar();
}

void MainWindow::onShowProjectProperties(const QString& projectRelPath) {
    if (!m_ws || !m_ws->isOpen()) return;
    const ProjectNode* node = m_ws->findProjectNode(projectRelPath);
    if (!node) node = m_ws->rootProject();
    if (!node) return;

    ProjectPropertiesDialog dlg(m_ws, node->rawConfig.relativePath, this);
    dlg.exec();
    if (dlg.configChanged()) {
        m_explorerDock->refresh();
        if (m_viewsDock) m_viewsDock->refresh();
        if (m_outlineDock) m_outlineDock->refresh();
        if (m_inspectorDock) m_inspectorDock->refresh();
        if (m_bottomDock) m_bottomDock->scheduleRefresh();
        if (m_centerStack->currentWidget() == m_projectHomeView) m_projectHomeView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_tasksView) m_tasksView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_scheduleView) m_scheduleView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_reqView) m_reqView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_testsView) m_testsView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_fmeaView) m_fmeaView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_traceabilityView) m_traceabilityView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_lifecycleView) m_lifecycleView->scheduleRefresh();
        else if (m_centerStack->currentWidget() == m_wikiView) m_wikiView->scheduleRefresh();
        updateContextStrip();
        updateStatusBar();
    }
}

void MainWindow::onCloneSelectedArtifact() {
    if (!m_ws || !m_ws->isOpen()) return;
    QString sourceId;
    if (!m_activeEditorId.isEmpty() && m_openEditors.contains(m_activeEditorId)) {
        sourceId = m_activeEditorId;
    }
    if (sourceId.isEmpty() && m_inspectorDock) {
        sourceId = m_inspectorDock->currentArtifactId();
    }
    if (sourceId.isEmpty()) {
        statusBar()->showMessage(tr("Select or open an artifact first to clone it."), 4000);
        return;
    }

    const auto clonedId = m_ws->cloneArtifact(sourceId);
    if (!clonedId) {
        statusBar()->showMessage(tr("Artifact '%1' cannot be cloned.").arg(sourceId), 4000);
        return;
    }
    openArtifactEditorTab(*clonedId, true);
    setActiveArtifactContext(*clonedId);
    statusBar()->showMessage(tr("Cloned %1 → %2").arg(sourceId, *clonedId), 4000);
}

void MainWindow::onReloadFromDisk() {
    if (!m_ws->isOpen()) return;
    if (!confirmCloseAllDirtyEditorsAndWiki()) return;
    QString err;
    if (!m_ws->reloadFromDisk(&err)) {
        QMessageBox::warning(this, tr("Reload Error"), err);
        return;
    }
    m_explorerDock->refresh();
    for (auto* ed : m_openEditors) {
        ed->reload();
        updateEditorTabHeader(ed);
    }
    refreshAllViews();
    updateContextStrip();
    scheduleGitStatusRefresh(true);
    statusBar()->showMessage(tr("Project reloaded from disk."), 4000);
}

void MainWindow::onQuickSearch(const QString& initialQuery) {
    if (!m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Quick Find Artifact (Ctrl+K)"));
    dlg.resize(620, 440);
    auto* lay = new QVBoxLayout(&dlg);
    auto* edit = new QLineEdit(initialQuery, &dlg);
    edit->setPlaceholderText(tr("Search by ID, title, statement, component, or subsystem... (Double-click to open)"));
    auto* list = new QListWidget(&dlg);
    lay->addWidget(edit);
    lay->addWidget(list);

    auto populate = [&](const QString& q) {
        list->clear();
        const auto items = q.isEmpty() ? m_ws->index().allArtifacts() : m_ws->index().searchArtifacts(q, 150);
        for (const auto& a : items) {
            auto* it = new QListWidgetItem(
                IconProvider::artifactType(a.type, a.subType),
                QStringLiteral("[%1] %2 — %3 (%4 • %5)")
                    .arg(artifactTypeDisplayName(a.type), a.id, a.title,
                         m_ws->projectDisplayLabel(a.projectPath), a.status),
                list);
            it->setData(Qt::UserRole, a.id);
        }
    };
    populate(initialQuery);
    connect(edit, &QLineEdit::textChanged, &dlg, populate);
    connect(list, &QListWidget::itemDoubleClicked, &dlg, [&](QListWidgetItem* item) {
        if (item) {
            navigateToArtifact(item->data(Qt::UserRole).toString());
            dlg.accept();
        }
    });
    dlg.exec();
}

void MainWindow::onShowSuspectLinksDialog() {
    if (!m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.resize(980, 620);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setSpacing(8);

    auto* introLbl = new QLabel(
        tr("A link becomes Suspect whenever its target artifact's content or version changes. Select a row to inspect exact field changes, then mark reviewed once verified."),
        &dlg);
    introLbl->setWordWrap(true);
    lay->addWidget(introLbl);

    auto* splitter = new QSplitter(Qt::Vertical, &dlg);
    splitter->setChildrenCollapsible(false);

    auto* table = new QTableWidget(0, 6, splitter);
    table->setHorizontalHeaderLabels({
        tr("Dependent Item"), tr("Relationship"), tr("Modified Target"),
        tr("Recorded Ver."), tr("Current Ver."), tr("Action")
    });
    styleCompactTable(table);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    configureInteractiveHeader(table->horizontalHeader(), 40);
    table->setColumnWidth(0, 220);
    table->setColumnWidth(1, 110);
    table->setColumnWidth(2, 220);
    table->setColumnWidth(3, 95);
    table->setColumnWidth(4, 95);
    table->setColumnWidth(5, 110);
    splitter->addWidget(table);

    auto* diffWidget = new HistoryDiffWidget(splitter);
    diffWidget->setShowReviewActions(false);
    splitter->addWidget(diffWidget);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    splitter->setSizes({240, 320});
    lay->addWidget(splitter, 1);

    auto* btnRow = new QHBoxLayout();
    auto* btnMarkSelected = new QPushButton(IconProvider::tests(), tr("Mark Selected Reviewed"), &dlg);
    btnMarkSelected->setEnabled(false);
    auto* closeBtn = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    btnRow->addWidget(btnMarkSelected);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    lay->addLayout(btnRow);

    QList<IndexedLinkRecord> suspects;
    auto updateDiffForRow = [&](int row) {
        if (row < 0 || row >= suspects.size()) {
            btnMarkSelected->setEnabled(false);
            diffWidget->clear(suspects.isEmpty()
                                  ? tr("All suspect links have been reviewed.")
                                  : tr("Select a suspect link above to inspect exact field changes made to its target artifact."));
            return;
        }
        btnMarkSelected->setEnabled(true);
        const auto& s = suspects[row];
        diffWidget->setSuspectDiff(s, m_ws->suspectLinkDiff(s.targetId, s.recordedHash, s.recordedVersion));
    };

    std::function<void()> repopulate = [&]() {
        suspects = m_ws->index().allSuspectLinks();
        dlg.setWindowTitle(tr("Suspect Traceability Links — Impact Review (%1)").arg(suspects.size()));
        table->blockSignals(true);
        table->setRowCount(suspects.size());
        for (int i = 0; i < suspects.size(); ++i) {
            const auto& s = suspects[i];
            const QString srcProj = m_ws->projectDisplayLabel(s.sourceProject);
            const QString tgtProj = m_ws->projectDisplayLabel(s.targetProject);
            const QString srcDisp = formatArtifactDisplayId(s.sourceId, s.sourceType, srcProj, s.sourceProject);
            const QString tgtDisp = formatArtifactDisplayId(s.targetId, s.targetType, tgtProj, s.targetProject);
            auto* srcIt = new QTableWidgetItem(QStringLiteral("%1 — %2").arg(srcDisp, s.sourceTitle));
            srcIt->setData(Qt::UserRole, s.sourceId);
            table->setItem(i, 0, srcIt);
            table->setItem(i, 1, new QTableWidgetItem(s.relation));
            auto* tgtIt = new QTableWidgetItem(QStringLiteral("%1 — %2").arg(tgtDisp, s.targetTitle));
            tgtIt->setData(Qt::UserRole, s.targetId);
            table->setItem(i, 2, tgtIt);
            table->setItem(i, 3, new QTableWidgetItem(s.recordedVersion));
            table->setItem(i, 4, new QTableWidgetItem(s.currentTargetVersion));
            auto* btnClear = new QPushButton(tr("Mark Reviewed"), table);
            connect(btnClear, &QPushButton::clicked, &dlg, [this, s, &repopulate]() {
                m_ws->clearSuspectLink(s.sourceId, s.targetId, s.relation, AppSettings::userName());
                repopulate();
            });
            table->setCellWidget(i, 5, btnClear);
        }
        table->blockSignals(false);
        if (!suspects.isEmpty()) {
            table->selectRow(0);
            updateDiffForRow(0);
        } else {
            updateDiffForRow(-1);
        }
    };

    connect(table, &QTableWidget::itemSelectionChanged, &dlg, [&]() {
        updateDiffForRow(table->currentRow());
    });
    connect(btnMarkSelected, &QPushButton::clicked, &dlg, [&]() {
        const int row = table->currentRow();
        if (row < 0 || row >= suspects.size()) return;
        const auto s = suspects[row];
        m_ws->clearSuspectLink(s.sourceId, s.targetId, s.relation, AppSettings::userName());
        repopulate();
    });
    connect(table, &QTableWidget::cellDoubleClicked, &dlg, [this, table, &dlg](int row, int) {
        if (auto* it = table->item(row, 0)) {
            const QString id = it->data(Qt::UserRole).toString();
            dlg.accept();
            openArtifactEditorTab(id);
            if (AppSettings::traceWarningJumpsToTab()) {
                if (auto* ed = m_openEditors.value(id, nullptr)) {
                    ed->showTraceabilityTab();
                }
            }
        }
    });
    connect(closeBtn, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    repopulate();
    dlg.exec();
}

void MainWindow::switchModule(const QString& projectRelPath, ModuleKind kind) {
    m_currentProjectPath = projectRelPath;
    m_currentModule = kind;
    if (auto* act = m_moduleActions.value(kind, nullptr)) {
        act->setChecked(true);
    }
    if (m_explorerDock) {
        m_explorerDock->selectProjectAndModule(projectRelPath, kind);
    }

    if (kind != ModuleKind::ProjectHome && m_widgetCatalogDock && m_widgetCatalogDock->isVisible()) {
        m_widgetCatalogDock->hide();
    }

    switch (kind) {
    case ModuleKind::ProjectHome:
        m_projectHomeView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_projectHomeView);
        break;
    case ModuleKind::Requirements:
        m_reqView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_reqView);
        break;
    case ModuleKind::Wiki:
        m_wikiView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_wikiView);
        break;
    case ModuleKind::Tests:
        m_testsView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_testsView);
        break;
    case ModuleKind::Fmea:
        m_fmeaView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_fmeaView);
        break;
    case ModuleKind::Traceability:
        m_traceabilityView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_traceabilityView);
        break;
    case ModuleKind::Tasks:
        m_tasksView->showTreePage();
        m_tasksView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_tasksView);
        break;
    case ModuleKind::Kanban:
        m_tasksView->showKanbanPage();
        m_tasksView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_tasksView);
        break;
    case ModuleKind::Gantt:
        m_scheduleView->showGanttPage();
        m_scheduleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_scheduleView);
        break;
    case ModuleKind::Calendar:
        m_scheduleView->showCalendarPage();
        m_scheduleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_scheduleView);
        break;
    case ModuleKind::Milestones:
        m_scheduleView->showMilestonesPage();
        m_scheduleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_scheduleView);
        break;
    case ModuleKind::Sprints:
        m_scheduleView->showSprintsPage();
        m_scheduleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_scheduleView);
        break;
    case ModuleKind::Lifecycle:
        m_lifecycleView->showPhasesPage();
        m_lifecycleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_lifecycleView);
        break;
    case ModuleKind::Baselines:
        m_lifecycleView->showBaselinesPage();
        m_lifecycleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_lifecycleView);
        break;
    }

    if (m_workspaceDock) {
        const QString dockTitle = m_ws->isOpen() ? shortModuleTitle(kind) : tr("Workspace");
        const QString dockTip = m_ws->isOpen()
            ? QStringLiteral("%1 — %2").arg(moduleTitle(kind), m_ws->projectDisplayLabel(projectRelPath))
            : tr("Welcome");
        m_workspaceDock->setWindowTitle(m_workspaceDock->isFloating() ? dockTitle : escapeTabMnemonics(dockTitle));
        m_workspaceDock->setToolTip(dockTip);
        if (auto* act = m_workspaceDock->toggleViewAction()) {
            act->setText(tr("Workspace"));
        }
    }
    activateWorkspaceDock(false);

    const bool incSubs = !m_globalIncludeSubsCheck || m_globalIncludeSubsCheck->isChecked();
    if (m_viewsDock) {
        m_viewsDock->setContext(projectRelPath, kind, incSubs);
    }
    if (m_outlineDock) {
        if (kind == ModuleKind::Wiki && m_wikiView) {
            m_outlineDock->setWikiPageOutline(m_wikiView->currentPageTitle(), m_wikiView->currentPageMarkdown());
        } else if (kind == ModuleKind::ProjectHome && m_projectHomeView) {
            m_outlineDock->setDashboardOutline(m_projectHomeView->dashboardConfig(),
                                               m_projectHomeView->activeTabIndex());
        }
        m_outlineDock->setContext(projectRelPath, kind, incSubs);
    }
    if (m_inspectorDock) {
        if (kind == ModuleKind::Wiki && m_wikiView) {
            m_inspectorDock->setWikiPageContext(m_wikiView->currentPageArtifactId(), m_wikiView->currentPageTitle());
        }
        m_inspectorDock->setPageContext(projectRelPath, kind, incSubs);
        if (kind == ModuleKind::Wiki || kind == ModuleKind::ProjectHome ||
            (kind != ModuleKind::Traceability &&
             m_inspectorDock->currentStateIndex() == ArtifactInspectorDock::StateEdge)) {
            m_inspectorDock->clearSelection();
        }
    }
    if (m_bottomDock) {
        m_bottomDock->setScope(projectRelPath, incSubs);
    }

    updateContextStrip();
    updateStatusBar();
    recordNavLocation({projectRelPath, kind, QString()});
}

void MainWindow::updateEditorActionsState() {
    if (m_actCloseTab) {
        const bool hasActiveEd = !m_activeEditorId.isEmpty() && m_openEditorDocks.contains(m_activeEditorId);
        const bool hasActiveRun = !m_activeRunnerCaseId.isEmpty() && m_openRunnerDocks.contains(m_activeRunnerCaseId);
        m_actCloseTab->setEnabled(hasActiveEd || hasActiveRun);
    }
    if (m_actCloseAllEditors) {
        m_actCloseAllEditors->setEnabled(!m_openEditorDocks.isEmpty());
    }
}

void MainWindow::activateWorkspaceDock(bool recordHistory) {
    const bool hadActivePanel = !m_activeEditorId.isEmpty() || !m_activeRunnerCaseId.isEmpty();
    m_activeEditorId.clear();
    m_activeRunnerCaseId.clear();
    updateEditorActionsState();
    if (m_workspaceDock) {
        const bool prevApply = m_applyingDockState;
        m_applyingDockState = true;
        m_workspaceDock->show();
        m_workspaceDock->raise();
        m_applyingDockState = prevApply;
    }
    if (hadActivePanel) {
        updateContextStrip();
        if (recordHistory && !m_navigatingHistory && m_ws && m_ws->isOpen()) {
            recordNavLocation({m_currentProjectPath, m_currentModule, QString()});
        }
    }
}

void MainWindow::onEditorDockActivated(const QString& artifactId) {
    if (m_applyingDockState || artifactId.isEmpty()) return;
    if (!m_openEditorDocks.contains(artifactId)) return;
    const bool changed = (m_activeEditorId != artifactId) || !m_activeRunnerCaseId.isEmpty();
    m_activeRunnerCaseId.clear();
    m_activeEditorId = artifactId;
    m_editorOrder.removeAll(artifactId);
    m_editorOrder.append(artifactId);
    updateEditorActionsState();
    setActiveArtifactContext(artifactId);
    if (changed) {
        updateContextStrip();
        if (!m_navigatingHistory && m_ws && m_ws->isOpen()) {
            recordNavLocation({m_currentProjectPath, m_currentModule, artifactId});
        }
    }
}

void MainWindow::onEditorDockClosing(const QString& artifactId) {
    auto* dock = m_openEditorDocks.take(artifactId);
    m_openEditors.remove(artifactId);
    m_editorOrder.removeAll(artifactId);
    if (dock) {
        dock->disconnect(this);
        removeDockWidget(dock);
        dock->deleteLater();
    }
    if (m_applyingDockState) {
        updateEditorActionsState();
        return;
    }
    if (m_activeEditorId == artifactId) {
        m_activeEditorId.clear();
        if (!m_editorOrder.isEmpty()) {
            const QString nextId = m_editorOrder.last();
            if (auto* nextDock = m_openEditorDocks.value(nextId, nullptr)) {
                m_activeEditorId = nextId;
                const bool prevApply = m_applyingDockState;
                m_applyingDockState = true;
                nextDock->show();
                nextDock->raise();
                m_applyingDockState = prevApply;
                setActiveArtifactContext(nextId);
                updateEditorActionsState();
                updateContextStrip();
                if (!m_navigatingHistory && m_ws && m_ws->isOpen()) {
                    recordNavLocation({m_currentProjectPath, m_currentModule, nextId});
                }
                return;
            }
        }
        if (m_workspaceDock) {
            const bool prevApply = m_applyingDockState;
            m_applyingDockState = true;
            m_workspaceDock->show();
            m_workspaceDock->raise();
            m_applyingDockState = prevApply;
        }
        updateEditorActionsState();
        updateContextStrip();
        if (!m_navigatingHistory && m_ws && m_ws->isOpen()) {
            recordNavLocation({m_currentProjectPath, m_currentModule, QString()});
        }
    } else {
        updateEditorActionsState();
    }
}

void MainWindow::openArtifactEditorTab(const QString& artifactId, bool startInEditMode) {
    if (!m_ws->isOpen() || artifactId.isEmpty()) return;
    const auto sum = m_ws->index().findArtifact(artifactId);
    if (!sum) return;

    // Only structured editable artifacts open in ArtifactEditorWidget
    if (sum->type != ArtifactType::WorkItem &&
        sum->type != ArtifactType::Requirement &&
        sum->type != ArtifactType::TestCase &&
        sum->type != ArtifactType::TestBuild &&
        sum->type != ArtifactType::FmeaItem &&
        sum->type != ArtifactType::FmeaMitigation) {
        return;
    }

    if (m_openEditorDocks.contains(artifactId)) {
        auto* existingDock = m_openEditorDocks.value(artifactId);
        auto* existing = m_openEditors.value(artifactId);
        if (existing) {
            if (!existing->isDirty()) existing->reload();
            if (startInEditMode) existing->setEditMode(true);
        }
        if (existingDock) {
            existingDock->updateTitle();
            const bool prevApply = m_applyingDockState;
            m_applyingDockState = true;
            existingDock->show();
            existingDock->raise();
            if (existingDock->isFloating()) {
                existingDock->activateWindow();
            }
            m_applyingDockState = prevApply;
        }
        m_activeRunnerCaseId.clear();
        m_activeEditorId = artifactId;
        m_editorOrder.removeAll(artifactId);
        m_editorOrder.append(artifactId);
        updateEditorActionsState();
        setActiveArtifactContext(artifactId);
        updateContextStrip();
        recordNavLocation({m_currentProjectPath, m_currentModule, artifactId});
        return;
    }

    auto* editorDock = new ArtifactEditorDock(m_ws, artifactId, this);
    auto* editor = editorDock->editor();
    if (startInEditMode) editor->setEditMode(true);
    editorDock->updateTitle();

    // Anchor dock: prefer active or last visible docked ArtifactEditorDock,
    // else WorkspaceDock (if docked), else LeftDockWidgetArea (unified split tree).
    QDockWidget* anchorDock = nullptr;
    Qt::DockWidgetArea targetArea = Qt::LeftDockWidgetArea;
    if (!m_activeEditorId.isEmpty()) {
        if (auto* activeEd = m_openEditorDocks.value(m_activeEditorId, nullptr)) {
            if (!activeEd->isFloating() && !activeEd->isHidden()) {
                anchorDock = activeEd;
                targetArea = dockWidgetArea(activeEd);
            }
        }
    }
    if (!anchorDock) {
        for (int i = m_editorOrder.size() - 1; i >= 0; --i) {
            auto* d = m_openEditorDocks.value(m_editorOrder[i], nullptr);
            if (d && !d->isFloating() && !d->isHidden()) {
                anchorDock = d;
                targetArea = dockWidgetArea(d);
                break;
            }
        }
    }
    if (!anchorDock && m_workspaceDock && !m_workspaceDock->isFloating()) {
        anchorDock = m_workspaceDock;
        targetArea = dockWidgetArea(m_workspaceDock);
    }
    if (targetArea == Qt::NoDockWidgetArea) {
        targetArea = Qt::LeftDockWidgetArea;
    }

    m_openEditorDocks.insert(artifactId, editorDock);
    m_openEditors.insert(artifactId, editor);
    m_editorOrder.removeAll(artifactId);
    m_editorOrder.append(artifactId);

    {
        const bool prevApply = m_applyingDockState;
        m_applyingDockState = true;
        addDockWidget(targetArea, editorDock);
        if (anchorDock && !anchorDock->isFloating()) {
            tabifyDockWidget(anchorDock, editorDock);
        }
        editorDock->show();
        editorDock->raise();
        m_applyingDockState = prevApply;
    }

    m_activeRunnerCaseId.clear();
    m_activeEditorId = artifactId;
    updateEditorActionsState();
    setActiveArtifactContext(artifactId);
    updateContextStrip();
    recordNavLocation({m_currentProjectPath, m_currentModule, artifactId});

    connect(editorDock, &ArtifactEditorDock::activated, this, &MainWindow::onEditorDockActivated);
    connect(editorDock, &ArtifactEditorDock::aboutToClose, this, &MainWindow::onEditorDockClosing);

    connect(editor, &ArtifactEditorWidget::dirtyChanged, this, [this, editor](bool) {
        updateEditorTabHeader(editor);
    });
    connect(editor, &ArtifactEditorWidget::artifactSaved, this, [this, editor](const QString&) {
        updateEditorTabHeader(editor);
    });
    connect(editor, &ArtifactEditorWidget::artifactDeleted, this, [this](const QString& id) {
        closeEditorTabByArtifactId(id);
    });
    connect(editor, &ArtifactEditorWidget::artifactCloned, this, [this, artifactId](const QString& newId) {
        openArtifactEditorTab(newId, true);
        setActiveArtifactContext(newId);
        statusBar()->showMessage(tr("Cloned %1 → %2").arg(artifactId, newId), 4000);
    });
    connect(editor, &ArtifactEditorWidget::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(editor, &ArtifactEditorWidget::requestLocateInModule, this, &MainWindow::locateArtifactInModule);
    connect(editor, &ArtifactEditorWidget::openInTraceabilityGraph, this, &MainWindow::openArtifactInTraceabilityGraph);
    connect(editor, &ArtifactEditorWidget::requestDetachWindow, this, [this](const QString& id) {
        if (auto* dock = m_openEditorDocks.value(id, nullptr)) {
            dock->setFloating(true);
            dock->resize(960, 680);
            dock->show();
            dock->raise();
            dock->activateWindow();
        }
    });
}

void MainWindow::updateEditorTabHeader(ArtifactEditorWidget* editor) {
    if (!editor) return;
    if (auto* dock = m_openEditorDocks.value(editor->artifactId(), nullptr)) {
        dock->updateTitle();
    }
}

bool MainWindow::confirmCloseAllDirtyEditorsAndWiki() {
    for (const QString& id : m_editorOrder) {
        auto* dock = m_openEditorDocks.value(id, nullptr);
        auto* ed = dock ? dock->editor() : nullptr;
        if (ed && ed->isDirty()) {
            dock->show();
            dock->raise();
            if (dock->isFloating()) dock->activateWindow();
            if (!ed->confirmDiscardChanges()) return false;
        }
    }
    for (const QString& tcId : m_runnerOrder) {
        auto* dock = m_openRunnerDocks.value(tcId, nullptr);
        if (dock && dock->isDirty()) {
            dock->show();
            dock->raise();
            if (dock->isFloating()) dock->activateWindow();
            if (!dock->confirmDiscardChanges()) return false;
        }
    }
    if (m_projectHomeView && m_projectHomeView->isDirty()) {
        activateWorkspaceDock(false);
        if (m_centerStack) m_centerStack->setCurrentWidget(m_projectHomeView);
        if (!m_projectHomeView->confirmDiscardChanges()) return false;
    }
    if (m_wikiView && m_wikiView->isDirty()) {
        activateWorkspaceDock(false);
        if (m_centerStack) m_centerStack->setCurrentWidget(m_wikiView);
        if (!m_wikiView->confirmDiscardChanges()) return false;
    }
    return true;
}

void MainWindow::closeCurrentEditorTab() {
    if (!m_activeRunnerCaseId.isEmpty()) {
        if (auto* runDock = m_openRunnerDocks.value(m_activeRunnerCaseId, nullptr)) {
            runDock->close(); // Respects dirty-state confirmation via TestRunnerDock::closeEvent
            return;
        }
    }
    if (m_activeEditorId.isEmpty()) return;
    auto* dock = m_openEditorDocks.value(m_activeEditorId, nullptr);
    if (!dock) return;
    dock->close(); // Respects dirty-state confirmation via ArtifactEditorDock::closeEvent
}

void MainWindow::openTestRunnerDock(const QString& testCaseId,
                                    const QString& planId,
                                    const QString& buildId,
                                    const QStringList& queueCaseIds) {
    if (!m_ws || !m_ws->isOpen() || testCaseId.isEmpty()) return;
    if (!m_ws->findTestCaseById(testCaseId)) return;

    if (m_openRunnerDocks.contains(testCaseId)) {
        auto* existingDock = m_openRunnerDocks.value(testCaseId);
        if (existingDock) {
            if (!existingDock->isDirty()) {
                existingDock->loadTestCase(testCaseId, planId, buildId, queueCaseIds);
            }
            const bool prevApply = m_applyingDockState;
            m_applyingDockState = true;
            existingDock->show();
            existingDock->raise();
            if (existingDock->isFloating()) {
                existingDock->activateWindow();
            }
            m_applyingDockState = prevApply;
        }
        m_activeEditorId.clear();
        m_activeRunnerCaseId = testCaseId;
        m_runnerOrder.removeAll(testCaseId);
        m_runnerOrder.append(testCaseId);
        updateEditorActionsState();
        setActiveArtifactContext(testCaseId);
        updateContextStrip();
        return;
    }

    auto* runnerDock = new TestRunnerDock(m_ws, testCaseId, planId, buildId, queueCaseIds, this);

    // Anchor cleanly onto active center dock (TestRunnerDock, ArtifactEditorDock, or WorkspaceDock)
    QDockWidget* anchorDock = nullptr;
    Qt::DockWidgetArea targetArea = Qt::LeftDockWidgetArea;
    if (!m_activeRunnerCaseId.isEmpty()) {
        if (auto* activeRun = m_openRunnerDocks.value(m_activeRunnerCaseId, nullptr)) {
            if (!activeRun->isFloating() && !activeRun->isHidden()) {
                anchorDock = activeRun;
                targetArea = dockWidgetArea(activeRun);
            }
        }
    }
    if (!anchorDock) {
        for (int i = m_runnerOrder.size() - 1; i >= 0; --i) {
            auto* d = m_openRunnerDocks.value(m_runnerOrder[i], nullptr);
            if (d && !d->isFloating() && !d->isHidden()) {
                anchorDock = d;
                targetArea = dockWidgetArea(d);
                break;
            }
        }
    }
    if (!anchorDock && !m_activeEditorId.isEmpty()) {
        if (auto* activeEd = m_openEditorDocks.value(m_activeEditorId, nullptr)) {
            if (!activeEd->isFloating() && !activeEd->isHidden()) {
                anchorDock = activeEd;
                targetArea = dockWidgetArea(activeEd);
            }
        }
    }
    if (!anchorDock && m_workspaceDock && !m_workspaceDock->isFloating()) {
        anchorDock = m_workspaceDock;
        targetArea = dockWidgetArea(m_workspaceDock);
    }
    if (targetArea == Qt::NoDockWidgetArea) {
        targetArea = Qt::LeftDockWidgetArea;
    }

    m_openRunnerDocks.insert(testCaseId, runnerDock);
    m_runnerOrder.removeAll(testCaseId);
    m_runnerOrder.append(testCaseId);

    {
        const bool prevApply = m_applyingDockState;
        m_applyingDockState = true;
        addDockWidget(targetArea, runnerDock);
        if (anchorDock && !anchorDock->isFloating()) {
            tabifyDockWidget(anchorDock, runnerDock);
        }
        runnerDock->show();
        runnerDock->raise();
        m_applyingDockState = prevApply;
    }

    m_activeEditorId.clear();
    m_activeRunnerCaseId = testCaseId;
    updateEditorActionsState();
    setActiveArtifactContext(testCaseId);
    updateContextStrip();

    connect(runnerDock, &TestRunnerDock::activated, this, &MainWindow::onTestRunnerDockActivated);
    connect(runnerDock, &TestRunnerDock::aboutToClose, this, &MainWindow::onTestRunnerDockClosing);
    connect(runnerDock, &TestRunnerDock::testCaseChanged, this,
            [this, runnerDock](const QString& oldId, const QString& newId) {
                if (m_openRunnerDocks.value(oldId, nullptr) == runnerDock) {
                    m_openRunnerDocks.remove(oldId);
                }
                if (auto* dup = m_openRunnerDocks.take(newId)) {
                    if (dup != runnerDock) {
                        dup->disconnect(this);
                        dup->forceClose();
                        removeDockWidget(dup);
                        dup->deleteLater();
                    }
                }
                m_openRunnerDocks.insert(newId, runnerDock);
                m_runnerOrder.removeAll(oldId);
                m_runnerOrder.removeAll(newId);
                m_runnerOrder.append(newId);
                if (m_activeRunnerCaseId == oldId) {
                    m_activeRunnerCaseId = newId;
                }
                setActiveArtifactContext(newId);
                updateContextStrip();
            });
    connect(runnerDock, &TestRunnerDock::requestOpenArtifactEditor, this, [this](const QString& id) {
        openArtifactEditorTab(id);
    });
    connect(runnerDock, &TestRunnerDock::requestOpenNewArtifactEditor, this, [this](const QString& id) {
        openArtifactEditorTab(id, true);
    });
    connect(runnerDock, &TestRunnerDock::executionRecorded, this,
            [this](const QString& execId, const QString& tcId, const QString& overallStatus) {
                if (m_testsView) m_testsView->refresh();
                if (auto* openEd = m_openEditors.value(tcId, nullptr)) {
                    if (!openEd->isDirty()) openEd->reload();
                }
                if (m_outlineDock) m_outlineDock->refresh();
                if (m_bottomDock) m_bottomDock->refresh();
                if (m_inspectorDock) m_inspectorDock->refresh();
                if (m_projectHomeView) m_projectHomeView->scheduleRefresh();
                updateContextStrip();
                updateStatusBar();
                if (statusBar()) {
                    statusBar()->showMessage(tr("Recorded %1 for %2 (%3)").arg(execId, tcId, overallStatus), 4000);
                }
            });
}

void MainWindow::onTestRunnerDockActivated(const QString& testCaseId) {
    if (m_applyingDockState || testCaseId.isEmpty()) return;
    if (!m_openRunnerDocks.contains(testCaseId)) return;
    const bool changed = (m_activeRunnerCaseId != testCaseId) || !m_activeEditorId.isEmpty();
    m_activeEditorId.clear();
    m_activeRunnerCaseId = testCaseId;
    m_runnerOrder.removeAll(testCaseId);
    m_runnerOrder.append(testCaseId);
    updateEditorActionsState();
    setActiveArtifactContext(testCaseId);
    if (changed) {
        updateContextStrip();
    }
}

void MainWindow::onTestRunnerDockClosing(const QString& testCaseId) {
    auto* dock = m_openRunnerDocks.take(testCaseId);
    m_runnerOrder.removeAll(testCaseId);
    if (dock) {
        dock->disconnect(this);
        removeDockWidget(dock);
        dock->deleteLater();
    }
    if (m_applyingDockState) {
        updateEditorActionsState();
        return;
    }
    if (m_activeRunnerCaseId == testCaseId) {
        m_activeRunnerCaseId.clear();
        if (!m_runnerOrder.isEmpty()) {
            const QString nextId = m_runnerOrder.last();
            if (auto* nextDock = m_openRunnerDocks.value(nextId, nullptr)) {
                m_activeRunnerCaseId = nextId;
                const bool prevApply = m_applyingDockState;
                m_applyingDockState = true;
                nextDock->show();
                nextDock->raise();
                m_applyingDockState = prevApply;
                setActiveArtifactContext(nextId);
                updateEditorActionsState();
                updateContextStrip();
                return;
            }
        }
        if (m_workspaceDock) {
            const bool prevApply = m_applyingDockState;
            m_applyingDockState = true;
            m_workspaceDock->show();
            m_workspaceDock->raise();
            m_applyingDockState = prevApply;
        }
        updateEditorActionsState();
        updateContextStrip();
    } else {
        updateEditorActionsState();
    }
}

void MainWindow::closeAllTestRunnerDocks(bool force) {
    if (force) {
        const bool prevApply = m_applyingDockState;
        m_applyingDockState = true;
        const auto docks = m_openRunnerDocks.values();
        m_openRunnerDocks.clear();
        m_runnerOrder.clear();
        m_activeRunnerCaseId.clear();
        for (auto* dock : docks) {
            if (!dock) continue;
            dock->disconnect(this);
            dock->forceClose();
            removeDockWidget(dock);
            dock->deleteLater();
        }
        m_applyingDockState = prevApply;
        updateEditorActionsState();
        return;
    }

    const QStringList ids = m_runnerOrder;
    for (int i = ids.size() - 1; i >= 0; --i) {
        auto* dock = m_openRunnerDocks.value(ids[i], nullptr);
        if (!dock) continue;
        if (dock->isDirty()) {
            dock->show();
            dock->raise();
            if (dock->isFloating()) dock->activateWindow();
        }
        if (!dock->close()) {
            updateEditorActionsState();
            return;
        }
    }
    updateEditorActionsState();
}

void MainWindow::closeAllEditorDocks(bool force) {
    if (force) {
        const bool prevGuard = m_navigatingHistory;
        const bool prevApply = m_applyingDockState;
        m_navigatingHistory = true;
        m_applyingDockState = true;
        const auto docks = m_openEditorDocks.values();
        m_openEditorDocks.clear();
        m_openEditors.clear();
        m_editorOrder.clear();
        m_activeEditorId.clear();
        for (auto* dock : docks) {
            if (!dock) continue;
            dock->disconnect(this);
            dock->forceClose();
            removeDockWidget(dock);
            dock->deleteLater();
        }
        m_applyingDockState = prevApply;
        m_navigatingHistory = prevGuard;
        updateEditorActionsState();
        return;
    }

    const QStringList ids = m_editorOrder;
    const bool prevGuard = m_navigatingHistory;
    m_navigatingHistory = true;
    for (int i = ids.size() - 1; i >= 0; --i) {
        auto* dock = m_openEditorDocks.value(ids[i], nullptr);
        if (!dock) continue;
        if (dock->editor() && dock->editor()->isDirty()) {
            dock->show();
            dock->raise();
            if (dock->isFloating()) dock->activateWindow();
        }
        if (!dock->close()) {
            m_navigatingHistory = prevGuard;
            updateEditorActionsState();
            return;
        }
    }
    m_navigatingHistory = prevGuard;
    activateWorkspaceDock(true);
}

void MainWindow::closeEditorTabByArtifactId(const QString& artifactId) {
    auto* dock = m_openEditorDocks.value(artifactId, nullptr);
    if (!dock) return;
    dock->forceClose();
}

void MainWindow::navigateToArtifact(const QString& artifactId) {
    if (!m_ws->isOpen()) return;
    const auto sum = m_ws->index().findArtifact(artifactId);
    if (!sum) {
        const auto sprints = m_ws->collectSprints(QString(), true);
        for (const auto& sp : sprints) {
            if (sp.id == artifactId || sp.name == artifactId) {
                const bool prevGuard = m_navigatingHistory;
                m_navigatingHistory = true;
                const QString targetProj = m_ws->findProjectNode(sp.projectPath)
                    ? sp.projectPath
                    : m_currentProjectPath;
                switchModule(targetProj, ModuleKind::Sprints);
                const QString sprintKey = !sp.id.isEmpty() ? sp.id : sp.name;
                if (m_scheduleView) m_scheduleView->selectSprint(sprintKey);
                m_navigatingHistory = prevGuard;
                recordNavLocation({targetProj, ModuleKind::Sprints, sprintKey});
                return;
            }
        }
        statusBar()->showMessage(tr("Artifact not found: %1").arg(artifactId), 4000);
        return;
    }

    if (sum->type == ArtifactType::WorkItem ||
        sum->type == ArtifactType::Requirement ||
        sum->type == ArtifactType::TestCase ||
        sum->type == ArtifactType::TestBuild ||
        sum->type == ArtifactType::FmeaItem ||
        sum->type == ArtifactType::FmeaMitigation) {
        openArtifactEditorTab(artifactId);
        setActiveArtifactContext(artifactId);
        return;
    }

    const bool prevGuard = m_navigatingHistory;
    m_navigatingHistory = true;
    if (sum->type == ArtifactType::WikiPage) {
        switchModule(sum->projectPath, ModuleKind::Wiki);
        if (m_wikiView) m_wikiView->selectPageByIdOrPath(artifactId);
    } else if (sum->type == ArtifactType::RequirementSpec) {
        switchModule(sum->projectPath, ModuleKind::Requirements);
    } else if (sum->type == ArtifactType::TestSuite || sum->type == ArtifactType::TestPlan || sum->type == ArtifactType::TestExecution) {
        switchModule(sum->projectPath, ModuleKind::Tests);
        if (m_testsView) m_testsView->selectArtifact(artifactId);
    } else if (sum->type == ArtifactType::FmeaAnalysis) {
        switchModule(sum->projectPath, ModuleKind::Fmea);
    } else if (sum->type == ArtifactType::Milestone) {
        switchModule(sum->projectPath, ModuleKind::Milestones);
        if (m_scheduleView) m_scheduleView->selectMilestone(artifactId);
    } else if (sum->type == ArtifactType::Sprint) {
        switchModule(sum->projectPath, ModuleKind::Sprints);
        if (m_scheduleView) m_scheduleView->selectSprint(artifactId);
    } else if (sum->type == ArtifactType::Baseline) {
        switchModule(sum->projectPath, ModuleKind::Baselines);
        if (m_lifecycleView) m_lifecycleView->selectBaseline(artifactId);
    } else {
        switchModule(sum->projectPath, ModuleKind::Lifecycle);
    }
    m_navigatingHistory = prevGuard;
    recordNavLocation({sum->projectPath, m_currentModule, artifactId});
}

void MainWindow::locateArtifactInModule(const QString& artifactId) {
    if (!m_ws->isOpen() || artifactId.isEmpty()) return;
    const auto sum = m_ws->index().findArtifact(artifactId);
    if (!sum) {
        statusBar()->showMessage(tr("Artifact not found: %1").arg(artifactId), 4000);
        return;
    }

    // Keep current scope if it already contains the artifact; otherwise jump to the artifact's project
    QString targetProj = m_currentProjectPath;
    const bool inCurrentScope = targetProj.isEmpty()
        || sum->projectPath == targetProj
        || sum->projectPath.startsWith(targetProj + QLatin1Char('/'));
    if (!inCurrentScope) {
        targetProj = sum->projectPath;
        if (m_explorerDock) m_explorerDock->selectProject(targetProj);
    }

    const bool prevGuard = m_navigatingHistory;
    m_navigatingHistory = true;
    activateWorkspaceDock(false);

    switch (sum->type) {
    case ArtifactType::Requirement:
    case ArtifactType::RequirementSpec:
        switchModule(targetProj, ModuleKind::Requirements);
        if (m_reqView) m_reqView->selectArtifact(artifactId);
        break;
    case ArtifactType::WorkItem:
        switchModule(targetProj, ModuleKind::Tasks);
        if (m_tasksView) m_tasksView->selectArtifact(artifactId);
        break;
    case ArtifactType::TestCase:
    case ArtifactType::TestSuite:
    case ArtifactType::TestPlan:
    case ArtifactType::TestBuild:
    case ArtifactType::TestExecution:
        switchModule(targetProj, ModuleKind::Tests);
        if (m_testsView) m_testsView->selectArtifact(artifactId);
        break;
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaMitigation:
    case ArtifactType::FmeaAnalysis:
        switchModule(targetProj, ModuleKind::Fmea);
        if (m_fmeaView) m_fmeaView->selectArtifact(artifactId);
        break;
    case ArtifactType::Milestone:
        switchModule(targetProj, ModuleKind::Milestones);
        if (m_scheduleView) m_scheduleView->selectMilestone(artifactId);
        break;
    case ArtifactType::Sprint:
        switchModule(targetProj, ModuleKind::Sprints);
        if (m_scheduleView) m_scheduleView->selectSprint(artifactId);
        break;
    case ArtifactType::Baseline:
        switchModule(targetProj, ModuleKind::Baselines);
        if (m_lifecycleView) m_lifecycleView->selectBaseline(artifactId);
        break;
    case ArtifactType::WikiPage:
        switchModule(targetProj, ModuleKind::Wiki);
        if (m_wikiView) m_wikiView->selectPageByIdOrPath(artifactId);
        break;
    default:
        break;
    }

    m_navigatingHistory = prevGuard;
    recordNavLocation({targetProj, m_currentModule, QString()});
    updateContextStrip();

    setActiveArtifactContext(artifactId);
    statusBar()->showMessage(tr("Located %1").arg(artifactId), 3000);
}

void MainWindow::openArtifactInTraceabilityGraph(const QString& artifactId) {
    if (!m_ws || !m_ws->isOpen() || artifactId.isEmpty()) return;
    const auto sum = m_ws->index().findArtifact(artifactId);
    QString targetProj = m_currentProjectPath;
    if (sum) {
        const bool inCurrentScope = targetProj.isEmpty()
            || sum->projectPath == targetProj
            || sum->projectPath.startsWith(targetProj + QLatin1Char('/'));
        if (!inCurrentScope) {
            targetProj = QString();
            if (m_explorerDock) m_explorerDock->selectProject(targetProj);
        }
    }
    switchModule(targetProj, ModuleKind::Traceability);
    if (m_traceabilityView) {
        m_traceabilityView->focusArtifact(artifactId);
    }
}

bool MainWindow::canNavigateBack() const {
    return m_navHistoryIndex > 0 && m_navHistoryIndex < m_navHistory.size();
}

bool MainWindow::canNavigateForward() const {
    return m_navHistoryIndex >= 0 && (m_navHistoryIndex + 1) < m_navHistory.size();
}

void MainWindow::navigateBack() {
    if (!canNavigateBack()) return;
    --m_navHistoryIndex;
    restoreNavLocation(m_navHistory[m_navHistoryIndex]);
    updateNavHistoryActions();
}

void MainWindow::navigateForward() {
    if (!canNavigateForward()) return;
    ++m_navHistoryIndex;
    restoreNavLocation(m_navHistory[m_navHistoryIndex]);
    updateNavHistoryActions();
}

void MainWindow::resetNavHistory() {
    m_navHistory.clear();
    m_navHistoryIndex = -1;
    updateNavHistoryActions();
}

void MainWindow::updateNavHistoryActions() {
    if (m_actNavBack) {
        m_actNavBack->setEnabled(canNavigateBack());
    }
    if (m_actNavForward) {
        m_actNavForward->setEnabled(canNavigateForward());
    }
}

void MainWindow::recordNavLocation(const NavLocation& loc) {
    if (m_navigatingHistory || !m_ws || !m_ws->isOpen()) return;
    if (m_navHistoryIndex >= 0 && m_navHistoryIndex < m_navHistory.size() &&
        m_navHistory[m_navHistoryIndex] == loc) {
        updateNavHistoryActions();
        return;
    }
    if (m_navHistoryIndex + 1 < m_navHistory.size()) {
        m_navHistory.resize(m_navHistoryIndex + 1);
    }
    m_navHistory.append(loc);
    while (m_navHistory.size() > kMaxNavHistory) {
        m_navHistory.removeFirst();
    }
    m_navHistoryIndex = m_navHistory.size() - 1;
    updateNavHistoryActions();
}

void MainWindow::restoreNavLocation(const NavLocation& loc) {
    if (!m_ws || !m_ws->isOpen()) return;
    const bool prevGuard = m_navigatingHistory;
    m_navigatingHistory = true;
    struct GuardReset {
        bool& flag;
        bool prev;
        ~GuardReset() { flag = prev; }
    } reset{m_navigatingHistory, prevGuard};

    if (m_explorerDock && loc.projectPath != m_currentProjectPath) {
        m_explorerDock->selectProject(loc.projectPath);
    }

    if (!loc.artifactId.isEmpty()) {
        if (m_openEditorDocks.contains(loc.artifactId)) {
            if (loc.projectPath != m_currentProjectPath || loc.module != m_currentModule) {
                switchModule(loc.projectPath, loc.module);
            }
            if (auto* dock = m_openEditorDocks.value(loc.artifactId)) {
                const bool prevApply = m_applyingDockState;
                m_applyingDockState = true;
                dock->show();
                dock->raise();
                if (dock->isFloating()) dock->activateWindow();
                m_applyingDockState = prevApply;
            }
            m_activeEditorId = loc.artifactId;
            m_editorOrder.removeAll(loc.artifactId);
            m_editorOrder.append(loc.artifactId);
            updateEditorActionsState();
            setActiveArtifactContext(loc.artifactId);
            updateContextStrip();
            updateStatusBar();
            return;
        }
        const auto sum = m_ws->index().findArtifact(loc.artifactId);
        if (sum) {
            if (sum->type == ArtifactType::WorkItem ||
                sum->type == ArtifactType::Requirement ||
                sum->type == ArtifactType::TestCase ||
                sum->type == ArtifactType::TestBuild ||
                sum->type == ArtifactType::FmeaItem ||
                sum->type == ArtifactType::FmeaMitigation) {
                if (loc.projectPath != m_currentProjectPath || loc.module != m_currentModule) {
                    switchModule(loc.projectPath, loc.module);
                }
                openArtifactEditorTab(loc.artifactId);
                setActiveArtifactContext(loc.artifactId);
                updateContextStrip();
                updateStatusBar();
                return;
            }
            navigateToArtifact(loc.artifactId);
            updateContextStrip();
            return;
        }
    }

    switchModule(loc.projectPath, loc.module);
    updateContextStrip();
}

void MainWindow::setActiveArtifactContext(const QString& artifactId) {
    if (m_inspectorDock) m_inspectorDock->setCurrentArtifact(artifactId);
    if (m_bottomDock) m_bottomDock->setCurrentArtifact(artifactId);
}

void MainWindow::clearActiveArtifactSelection() {
    if (m_inspectorDock) m_inspectorDock->clearSelection();
    if (m_bottomDock) m_bottomDock->setCurrentArtifact(QString());
}

void MainWindow::refreshAllViews() {
    const bool prevGuard = m_navigatingHistory;
    m_navigatingHistory = true;
    switchModule(m_currentProjectPath, m_currentModule);
    m_navigatingHistory = prevGuard;
    if (m_viewsDock) m_viewsDock->refresh();
    if (m_outlineDock) m_outlineDock->refresh();
    m_inspectorDock->refresh();
    if (m_bottomDock) m_bottomDock->refresh();
    updateStatusBar();
}

void MainWindow::updateStatusBar() {
    if (!m_ws->isOpen()) {
        m_statusWorkspaceLabel->setText(tr("No project open"));
        if (m_statusGitBtn) m_statusGitBtn->setVisible(false);
        if (m_statusPhaseBtn) m_statusPhaseBtn->setVisible(false);
        if (m_statusSprintBtn) m_statusSprintBtn->setVisible(false);
        m_statusSuspectBtn->setText(tr("Suspect Links: 0"));
        return;
    }

    m_statusWorkspaceLabel->setText(tr("Folder: %1").arg(m_ws->workspaceRoot()));

    if (m_statusPhaseBtn) {
        bool showPhase = false;
        const auto lc = m_ws->repo().loadLifecycleConfig(m_currentProjectPath);
        if (lc && lc->enabled) {
            QString phaseCode = lc->currentPhaseId;
            QString phaseName;
            for (const auto& p : m_ws->repo().loadLifecyclePhases(m_currentProjectPath)) {
                if (p.id == lc->currentPhaseId) {
                    phaseCode = p.code.isEmpty() ? p.name : p.code;
                    phaseName = p.name;
                    break;
                }
            }
            if (!phaseCode.isEmpty()) {
                m_statusPhaseBtn->setText(tr("Phase: %1").arg(phaseCode));
                m_statusPhaseBtn->setToolTip(phaseName.isEmpty()
                    ? tr("Active Lifecycle Phase: %1").arg(phaseCode)
                    : tr("Active Lifecycle Phase: %1 — %2").arg(phaseCode, phaseName));
                showPhase = true;
            }
        }
        m_statusPhaseBtn->setVisible(showPhase);
    }

    if (m_statusSprintBtn) {
        bool showSprint = false;
        const auto sprints = m_ws->collectSprints(m_currentProjectPath, true);
        for (const auto& sp : sprints) {
            if (sp.status.compare(QStringLiteral("Active"), Qt::CaseInsensitive) == 0) {
                m_statusSprintBtn->setText(tr("Sprint: %1").arg(sp.name));
                m_statusSprintBtn->setToolTip(tr("Active Sprint: %1 (%2 → %3)").arg(sp.name, sp.startDate, sp.endDate));
                showSprint = true;
                break;
            }
        }
        m_statusSprintBtn->setVisible(showSprint);
    }

    const int suspects = m_ws->index().totalSuspectLinkCount();
    m_statusSuspectBtn->setText(tr("Suspect Links: %1").arg(suspects));
    updateNotificationsIndicator();
}

void MainWindow::updateNotificationsIndicator() {
    if (!m_notifBtn) return;
    if (!m_ws || !m_ws->isOpen()) {
        m_notifAlertCount = 0;
        m_notifBlinkTimer->stop();
        m_notifBtn->setText(tr("Warnings (0)"));
        m_notifBtn->setIcon(IconProvider::alertSeverity(QStringLiteral("Low")));
        return;
    }

    const int suspects = m_ws->index().totalSuspectLinkCount();
    const int highRisks = AppSettings::fmeaWarnHighAp()
        ? m_ws->index().countUnmitigatedHighApFmea(QString())
        : 0;
    const int parseWarns = m_ws->parseWarnings().size();
    m_notifAlertCount = suspects + highRisks + parseWarns;
    m_notifBtn->setText(tr("Warnings (%1)").arg(m_notifAlertCount));

    if (m_notifAlertCount > 0) {
        if (!m_notifBlinkTimer->isActive()) m_notifBlinkTimer->start();
    } else {
        m_notifBlinkTimer->stop();
        m_notifBtn->setIcon(IconProvider::alertSeverity(QStringLiteral("Low")));
        m_notifBtn->setPalette(palette());
    }
}

void MainWindow::onShowNotificationsDialog() {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Project Warnings & Alerts (%1)").arg(m_notifAlertCount));
    dlg.resize(740, 460);
    auto* lay = new QVBoxLayout(&dlg);

    auto* list = new QListWidget(&dlg);
    list->setAlternatingRowColors(true);

    const auto suspects = m_ws->index().allSuspectLinks();
    for (const auto& s : suspects) {
        auto* it = new QListWidgetItem(
            IconProvider::suspectLink(),
            tr("[Suspect Link] %1 (%2) → %3 — Target changed (v%4 → v%5)  [Double-click to review]")
                .arg(s.sourceId, s.relation, s.targetId, s.recordedVersion, s.currentTargetVersion),
            list);
        it->setData(Qt::UserRole, s.sourceId);
        it->setData(Qt::UserRole + 1, true); // jump straight to Traceability tab
    }

    if (AppSettings::fmeaWarnHighAp()) {
        for (const auto& f : m_ws->collectFmeaItems(QString(), true)) {
            if (f.isHighRiskOpen()) {
                const int effectiveRpn = f.hasPostEvaluation() ? f.postRpn() : f.rpn();
                auto* it = new QListWidgetItem(
                    IconProvider::fmeaFailure(QStringLiteral("High")),
                    tr("[High-Priority FMEA] %1 — %2: %3 (RPN %4 | %5)")
                        .arg(f.id, f.itemComponent, f.failureMode).arg(effectiveRpn).arg(f.riskStatus),
                    list);
                it->setData(Qt::UserRole, f.id);
            }
        }
    }

    const auto parseWarns = m_ws->parseWarnings();
    for (const auto& pw : parseWarns) {
        auto* it = new QListWidgetItem(
            IconProvider::fmeaFailure(QStringLiteral("Medium")),
            tr("[YAML Parse Warning] %1 — %2").arg(pw.filePath, pw.message),
            list);
        it->setToolTip(QStringLiteral("%1\n%2").arg(pw.filePath, pw.message));
    }

    if (list->count() == 0) {
        list->addItem(tr("All clear — no suspect links, unmitigated high-priority risks, or YAML parse warnings."));
    }
    lay->addWidget(list, 1);

    auto* btnRow = new QHBoxLayout();
    auto* btnReviewSus = new QPushButton(IconProvider::suspectLink(), tr("Review Suspect Links..."), &dlg);
    auto* btnClose = new QPushButton(tr("Close"), &dlg);
    btnRow->addWidget(btnReviewSus);
    btnRow->addStretch();
    btnRow->addWidget(btnClose);
    lay->addLayout(btnRow);

    connect(list, &QListWidget::itemDoubleClicked, &dlg, [&](QListWidgetItem* it) {
        if (!it) return;
        const QString id = it->data(Qt::UserRole).toString();
        const bool openTraceTab = it->data(Qt::UserRole + 1).toBool();
        if (!id.isEmpty()) {
            dlg.accept();
            if (openTraceTab && AppSettings::traceWarningJumpsToTab()) {
                openArtifactEditorTab(id);
                if (auto* ed = m_openEditors.value(id, nullptr)) {
                    ed->showTraceabilityTab();
                }
            } else {
                navigateToArtifact(id);
            }
        }
    });
    connect(btnReviewSus, &QPushButton::clicked, &dlg, [&]() {
        dlg.accept();
        onShowSuspectLinksDialog();
    });
    connect(btnClose, &QPushButton::clicked, &dlg, &QDialog::reject);
    dlg.exec();
}

void MainWindow::onShowSettingsDialog() {
    SettingsDialog dlg(this);
    connect(&dlg, &SettingsDialog::settingsApplied, this, &MainWindow::applyAllSettings);
    dlg.exec();
}

void MainWindow::applyAllSettings() {
    for (auto* t : findChildren<QTreeWidget*>()) {
        if (auto* conn = dynamic_cast<ConnectedTreeWidget*>(t)) {
            conn->applySavedHierarchyColumn();
        } else if (t->columnCount() > 1) {
            ensureGridlineOverlay(t);
        }
    }
    for (auto* tw : findChildren<QTableWidget*>()) {
        styleCompactTable(tw);
    }
    for (auto* fb : findChildren<CustomFilterBar*>()) {
        fb->applySettings();
    }

    if (m_ws && m_ws->isOpen()) {
        const QString prevActiveEditor = m_activeEditorId;
        if (m_explorerDock) m_explorerDock->refresh();
        refreshAllViews();
        if (m_projectHomeView && m_centerStack->currentWidget() != m_projectHomeView) m_projectHomeView->refresh();
        if (m_lifecycleView && m_centerStack->currentWidget() != m_lifecycleView) m_lifecycleView->refresh();
        if (m_tasksView && m_centerStack->currentWidget() != m_tasksView) m_tasksView->refresh();
        if (m_scheduleView && m_centerStack->currentWidget() != m_scheduleView) m_scheduleView->refresh();
        if (m_reqView && m_centerStack->currentWidget() != m_reqView) m_reqView->refresh();
        if (m_testsView && m_centerStack->currentWidget() != m_testsView) m_testsView->refresh();
        if (m_fmeaView && m_centerStack->currentWidget() != m_fmeaView) m_fmeaView->refresh();
        if (m_traceabilityView && m_centerStack->currentWidget() != m_traceabilityView) m_traceabilityView->refresh();
        if (!prevActiveEditor.isEmpty() && m_openEditorDocks.contains(prevActiveEditor)) {
            const bool prevGuard = m_navigatingHistory;
            const bool prevApply = m_applyingDockState;
            m_navigatingHistory = true;
            m_applyingDockState = true;
            if (auto* dock = m_openEditorDocks.value(prevActiveEditor)) {
                dock->show();
                dock->raise();
            }
            m_activeEditorId = prevActiveEditor;
            m_applyingDockState = prevApply;
            m_navigatingHistory = prevGuard;
            updateEditorActionsState();
            updateContextStrip();
        }
    } else {
        const bool hideOnWelcome = AppSettings::hidePanelsOnWelcome();
        if (hideOnWelcome) {
            m_applyingDockState = true;
            if (m_explorerDock) m_explorerDock->hide();
            if (m_viewsDock) m_viewsDock->hide();
            if (m_outlineDock) m_outlineDock->hide();
            if (m_inspectorDock) m_inspectorDock->hide();
            if (m_bottomDock) m_bottomDock->hideAll();
            if (m_navToolBar) m_navToolBar->hide();
            m_applyingDockState = false;
        } else {
            applySavedWorkspaceDockLayout();
        }
        updateContextStrip();
        if (m_inspectorDock) m_inspectorDock->refresh();
        if (m_viewsDock) m_viewsDock->refresh();
        if (m_outlineDock) m_outlineDock->refresh();
        if (m_bottomDock) m_bottomDock->refresh();
        updateNotificationsIndicator();
    }

    for (auto* ed : m_openEditors) {
        if (ed) {
            ed->applySettings();
            if (!ed->isDirty()) ed->reload();
            updateEditorTabHeader(ed);
        }
    }
}

} // namespace plm
