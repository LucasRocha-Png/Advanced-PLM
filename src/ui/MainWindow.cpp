#include "ui/MainWindow.h"
#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/docks/ArtifactInspectorDock.h"
#include "ui/editors/ArtifactEditorWidget.h"
#include "ui/views/DashboardView.h"
#include "ui/views/FmeaView.h"
#include "ui/views/LifecycleView.h"
#include "ui/views/RequirementsView.h"
#include "ui/views/ScheduleView.h"
#include "ui/views/TasksView.h"
#include "ui/views/TestsView.h"
#include "ui/views/TraceabilityView.h"
#include "ui/views/WikiView.h"

#include <QActionGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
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
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace plm {

namespace {
QString escapeTabMnemonics(QString text) {
    text.replace(QLatin1Char('&'), QStringLiteral("&&"));
    return text;
}

// Native-theme adaptive tab bar: shows full artifact titles when space permits,
// smoothly elides tabs proportionally when the bar fills up, and falls back to
// native scroll arrows once tabs reach a readable minimum width.
class AdaptiveTabBar : public QTabBar {
public:
    using QTabBar::QTabBar;

protected:
    QSize tabSizeHint(int index) const override {
        QSize sz = QTabBar::tabSizeHint(index);
        const int n = count();
        if (index <= 0 || n <= 1) return sz;

        const QWidget* pw = parentWidget();
        const int totalW = pw ? pw->width() : width();
        if (totalW <= 0) return sz;

        const int tab0W = QTabBar::tabSizeHint(0).width();
        const int availEditorW = std::max(160, totalW - tab0W - 64);
        const int editorCount = n - 1;

        int sumNaturalW = 0;
        for (int i = 1; i < n; ++i) {
            sumNaturalW += QTabBar::tabSizeHint(i).width() + 6;
        }

        const int desiredW = sz.width() + 6;
        if (sumNaturalW <= availEditorW) {
            const int singleCap = std::max(260, (availEditorW * 7) / 10);
            sz.setWidth(std::min(desiredW, singleCap));
        } else {
            const int perTabMax = std::max(140, availEditorW / editorCount);
            sz.setWidth(std::min(desiredW, perTabMax));
        }
        return sz;
    }

    QSize minimumTabSizeHint(int index) const override {
        QSize sz = QTabBar::minimumTabSizeHint(index);
        if (index > 0) {
            const QSize natural = QTabBar::tabSizeHint(index);
            sz.setWidth(std::min(natural.width() + 6, 140));
        }
        return sz;
    }
};

class AdaptiveWorkspaceTabWidget : public QTabWidget {
public:
    explicit AdaptiveWorkspaceTabWidget(QWidget* parent = nullptr)
        : QTabWidget(parent) {
        auto* bar = new AdaptiveTabBar(this);
        bar->setExpanding(false);
        bar->setElideMode(Qt::ElideRight);
        bar->setUsesScrollButtons(true);
        setTabBar(bar);
    }

    void setTabListButton(QToolButton* btn) {
        m_tabListBtn = btn;
        setCornerWidget(btn, Qt::TopRightCorner);
        syncCornerVisibility();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QTabWidget::resizeEvent(event);
        if (auto* bar = tabBar()) bar->updateGeometry();
    }
    void tabInserted(int index) override {
        QTabWidget::tabInserted(index);
        syncCornerVisibility();
        if (auto* bar = tabBar()) bar->updateGeometry();
    }
    void tabRemoved(int index) override {
        QTabWidget::tabRemoved(index);
        syncCornerVisibility();
        if (auto* bar = tabBar()) bar->updateGeometry();
    }

private:
    void syncCornerVisibility() {
        if (m_tabListBtn) m_tabListBtn->setVisible(count() > 1);
    }

    QToolButton* m_tabListBtn = nullptr;
};
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent),
      m_ws(new WorkspaceService(this)) {
    setWindowTitle(tr("Advanced-PLM — Hardware & Software Engineering Management"));
    resize(1420, 880);

    // Central Document Tab Workbench (Tab 0 = Pinned Module Browser; Tabs 1..N = Dedicated Artifact Editors)
    auto* adaptiveTabs = new AdaptiveWorkspaceTabWidget(this);
    m_workspaceTabs = adaptiveTabs;
    m_workspaceTabs->setTabsClosable(true);
    m_workspaceTabs->setMovable(false);
    m_workspaceTabs->setDocumentMode(true);
    m_workspaceTabs->setElideMode(Qt::ElideRight);
    m_workspaceTabs->setUsesScrollButtons(true);

    // Native top-right open-tabs switcher menu (visible when 2+ tabs are open)
    auto* tabListBtn = new QToolButton(m_workspaceTabs);
    tabListBtn->setAutoRaise(true);
    tabListBtn->setArrowType(Qt::DownArrow);
    tabListBtn->setPopupMode(QToolButton::InstantPopup);
    tabListBtn->setToolTip(tr("List open tabs"));
    auto* tabListMenu = new QMenu(tabListBtn);
    tabListBtn->setMenu(tabListMenu);
    connect(tabListMenu, &QMenu::aboutToShow, this, [this, tabListMenu]() {
        tabListMenu->clear();
        const int cur = m_workspaceTabs->currentIndex();
        for (int i = 0; i < m_workspaceTabs->count(); ++i) {
            const QString tip = m_workspaceTabs->tabToolTip(i);
            const QString label = escapeTabMnemonics(tip.isEmpty() ? m_workspaceTabs->tabText(i) : tip);
            auto* act = tabListMenu->addAction(m_workspaceTabs->tabIcon(i), label);
            act->setCheckable(true);
            act->setChecked(i == cur);
            connect(act, &QAction::triggered, this, [this, i]() {
                if (i >= 0 && i < m_workspaceTabs->count()) {
                    m_workspaceTabs->setCurrentIndex(i);
                }
            });
        }
        if (m_workspaceTabs->count() > 1) {
            tabListMenu->addSeparator();
            auto* actCloseAll = tabListMenu->addAction(tr("Close All Editor Tabs"));
            connect(actCloseAll, &QAction::triggered, this, [this]() {
                while (m_workspaceTabs->count() > 1) {
                    const int idx = m_workspaceTabs->count() - 1;
                    auto* w = qobject_cast<ArtifactEditorWidget*>(m_workspaceTabs->widget(idx));
                    m_workspaceTabs->removeTab(idx);
                    if (w) {
                        m_openEditors.remove(w->artifactId());
                        w->deleteLater();
                    }
                }
            });
        }
    });
    adaptiveTabs->setTabListButton(tabListBtn);

    m_centerStack = new QStackedWidget(m_workspaceTabs);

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

    m_dashboardView = new DashboardView(m_ws, m_centerStack);
    m_lifecycleView = new LifecycleView(m_ws, m_centerStack);
    m_tasksView = new TasksView(m_ws, m_centerStack);
    m_scheduleView = new ScheduleView(m_ws, m_centerStack);
    m_reqView = new RequirementsView(m_ws, m_centerStack);
    m_testsView = new TestsView(m_ws, m_centerStack);
    m_fmeaView = new FmeaView(m_ws, m_centerStack);
    m_traceabilityView = new TraceabilityView(m_ws, m_centerStack);
    m_wikiView = new WikiView(m_ws, m_centerStack);

    m_centerStack->addWidget(m_welcomeWidget);     // 0
    m_centerStack->addWidget(m_dashboardView);     // 1
    m_centerStack->addWidget(m_lifecycleView);     // 2
    m_centerStack->addWidget(m_tasksView);         // 3
    m_centerStack->addWidget(m_reqView);           // 4
    m_centerStack->addWidget(m_testsView);         // 5
    m_centerStack->addWidget(m_fmeaView);          // 6
    m_centerStack->addWidget(m_wikiView);          // 7
    m_centerStack->addWidget(m_scheduleView);      // 8
    m_centerStack->addWidget(m_traceabilityView);  // 9

    m_workspaceTabs->addTab(m_centerStack, tr("Welcome"));
    // Hide close button on pinned Tab 0
    if (auto* bar = m_workspaceTabs->tabBar()) {
        bar->setTabButton(0, QTabBar::RightSide, nullptr);
        bar->setTabButton(0, QTabBar::LeftSide, nullptr);
    }
    setCentralWidget(m_workspaceTabs);

    // Docks: Hidden on startup (Welcome screen) until a project is opened or created
    m_explorerDock = new ProjectExplorerDock(m_ws, this);
    m_inspectorDock = new ArtifactInspectorDock(m_ws, this);
    addDockWidget(Qt::LeftDockWidgetArea, m_explorerDock);
    addDockWidget(Qt::RightDockWidgetArea, m_inspectorDock);
    m_explorerDock->hide();
    m_inspectorDock->hide();

    setupMenusAndToolbar();
    setupStatusBar();

    // Wire signals
    connect(m_workspaceTabs, &QTabWidget::tabCloseRequested, this, [this](int index) {
        if (index <= 0) return; // Tab 0 is pinned
        auto* w = qobject_cast<ArtifactEditorWidget*>(m_workspaceTabs->widget(index));
        m_workspaceTabs->removeTab(index);
        if (w) {
            m_openEditors.remove(w->artifactId());
            w->deleteLater();
        }
    });

    connect(btnWNew, &QPushButton::clicked, this, &MainWindow::onNewWorkspace);
    connect(btnWOpen, &QPushButton::clicked, this, &MainWindow::onOpenWorkspace);

    connect(m_explorerDock, &ProjectExplorerDock::projectSelected, this, [this](const QString& projPath) {
        switchModule(projPath, m_currentModule);
        refreshProjectScopeCombo();
    });
    connect(m_explorerDock, &ProjectExplorerDock::requestNewSubproject, this, &MainWindow::onNewSubproject);
    connect(m_inspectorDock, &ArtifactInspectorDock::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(m_inspectorDock, &ArtifactInspectorDock::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_wikiView, &WikiView::navigateToArtifact, this, &MainWindow::navigateToArtifact);

    connect(m_tasksView, &TasksView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);
    connect(m_scheduleView, &ScheduleView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);
    connect(m_reqView, &RequirementsView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);
    connect(m_testsView, &TestsView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);
    connect(m_fmeaView, &FmeaView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);
    connect(m_traceabilityView, &TraceabilityView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);

    connect(m_dashboardView, &DashboardView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);
    connect(m_dashboardView, &DashboardView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_dashboardView, &DashboardView::requestOpenSuspectLinks, this, &MainWindow::onShowSuspectLinksDialog);
    connect(m_dashboardView, &DashboardView::requestJumpToSprints, this, [this]() {
        switchModule(m_currentProjectPath, ModuleKind::Tasks);
        m_tasksView->showSprintsTab();
    });
    connect(m_dashboardView, &DashboardView::requestSwitchModule, this, [this](ModuleKind kind) {
        switchModule(m_currentProjectPath, kind);
    });
    connect(m_dashboardView, &DashboardView::requestSelectProject, this, [this](const QString& projPath) {
        m_explorerDock->selectProject(projPath);
        switchModule(projPath, ModuleKind::Dashboard);
        refreshProjectScopeCombo();
    });
    connect(m_dashboardView, &DashboardView::requestLocateArtifact, this, &MainWindow::locateArtifactInModule);
    connect(m_dashboardView, &DashboardView::requestOpenInTraceability, this, &MainWindow::openArtifactInTraceabilityGraph);

    connect(m_tasksView, &TasksView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_scheduleView, &ScheduleView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_reqView, &RequirementsView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_testsView, &TestsView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_fmeaView, &FmeaView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_fmeaView, &FmeaView::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(m_traceabilityView, &TraceabilityView::openArtifactRequested, this, &MainWindow::navigateToArtifact);

    connect(m_tasksView, &TasksView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });
    connect(m_reqView, &RequirementsView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });
    connect(m_testsView, &TestsView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });
    connect(m_fmeaView, &FmeaView::requestOpenNewArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id, true); });

    connect(m_lifecycleView, &LifecycleView::lifecycleToggled, this, [this]() {
        m_explorerDock->refresh();
        updateStatusBar();
    });
    connect(m_lifecycleView, &LifecycleView::artifactSelected, m_inspectorDock, &ArtifactInspectorDock::setCurrentArtifact);
    connect(m_lifecycleView, &LifecycleView::requestOpenArtifactEditor, this, [this](const QString& id) { openArtifactEditorTab(id); });
    connect(m_lifecycleView, &LifecycleView::navigateToArtifact, this, &MainWindow::navigateToArtifact);

    connect(m_ws, &WorkspaceService::workspaceChanged, this, [this]() {
        m_explorerDock->refresh();
        refreshProjectScopeCombo();
        m_inspectorDock->refresh();
        if (m_centerStack->currentWidget() == m_dashboardView) m_dashboardView->refresh();
        else if (m_centerStack->currentWidget() == m_tasksView) m_tasksView->refresh();
        else if (m_centerStack->currentWidget() == m_scheduleView) m_scheduleView->refresh();
        else if (m_centerStack->currentWidget() == m_reqView) m_reqView->refresh();
        else if (m_centerStack->currentWidget() == m_testsView) m_testsView->refresh();
        else if (m_centerStack->currentWidget() == m_fmeaView) m_fmeaView->refresh();
        else if (m_centerStack->currentWidget() == m_traceabilityView) m_traceabilityView->refresh();
        else if (m_centerStack->currentWidget() == m_lifecycleView) m_lifecycleView->refresh();
        updateStatusBar();
    });

    connect(m_explorerDock, &QDockWidget::visibilityChanged, this, [this](bool) {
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

    // Restore window geometry and saved dock state, but keep docks & nav toolbar hidden on Welcome screen
    m_applyingDockState = true;
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    if (settings.contains(QStringLiteral("window/geometry_v3"))) {
        restoreGeometry(settings.value(QStringLiteral("window/geometry_v3")).toByteArray());
    }
    if (settings.contains(QStringLiteral("window/state_v3"))) {
        restoreState(settings.value(QStringLiteral("window/state_v3")).toByteArray());
    }
    if (!m_ws->isOpen()) {
        if (AppSettings::hidePanelsOnWelcome()) {
            m_explorerDock->hide();
            m_inspectorDock->hide();
            if (m_navToolBar) m_navToolBar->hide();
        } else {
            m_explorerDock->show();
            m_inspectorDock->show();
            if (m_navToolBar) m_navToolBar->show();
        }
    }
    m_applyingDockState = false;
    QTimer::singleShot(0, this, &MainWindow::ensureBalancedDockSizes);
}

MainWindow::~MainWindow() = default;

void MainWindow::ensureBalancedDockSizes() {
    if (m_explorerDock && m_explorerDock->isVisible() && !m_explorerDock->isFloating()) {
        if (m_explorerDock->width() < 260) {
            resizeDocks({m_explorerDock}, {275}, Qt::Horizontal);
        }
    }
    if (m_inspectorDock && m_inspectorDock->isVisible() && !m_inspectorDock->isFloating()) {
        if (m_inspectorDock->width() < 290) {
            resizeDocks({m_inspectorDock}, {320}, Qt::Horizontal);
        }
    }
}

void MainWindow::saveDockVisibilityPrefs() {
    if (m_applyingDockState || !m_ws || !m_ws->isOpen()) return;
    if (!AppSettings::rememberPanelVisibility()) return;
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    if (m_explorerDock)  settings.setValue(QStringLiteral("window/explorer_visible"), m_explorerDock->isVisible());
    if (m_inspectorDock) settings.setValue(QStringLiteral("window/inspector_visible"), m_inspectorDock->isVisible());
}

void MainWindow::applySavedWorkspaceDockLayout() {
    m_applyingDockState = true;
    bool showExplorer = true;
    bool showInspector = true;
    if (AppSettings::rememberPanelVisibility()) {
        QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
        showExplorer  = settings.value(QStringLiteral("window/explorer_visible"), true).toBool();
        showInspector = settings.value(QStringLiteral("window/inspector_visible"), true).toBool();
    }
    if (m_navToolBar)    m_navToolBar->show();
    if (m_explorerDock)  m_explorerDock->setVisible(showExplorer);
    if (m_inspectorDock) m_inspectorDock->setVisible(showInspector);
    m_applyingDockState = false;
    ensureBalancedDockSizes();
    QTimer::singleShot(0, this, &MainWindow::ensureBalancedDockSizes);
}

void MainWindow::refreshProjectScopeCombo() {
    if (!m_projectScopeCombo) return;
    const QSignalBlocker blocker(m_projectScopeCombo);
    m_projectScopeCombo->clear();
    if (!m_ws || !m_ws->isOpen() || !m_ws->rootProject()) {
        m_projectScopeCombo->setVisible(false);
        return;
    }
    m_projectScopeCombo->setVisible(true);

    // Locate current node and its parent for cd/ls-style single-level navigation
    const ProjectNode* currentNode = m_ws->rootProject();
    const ProjectNode* parentNode = nullptr;
    auto findNode = [&](const auto& self, const ProjectNode& node, const ProjectNode* parent) -> bool {
        if (node.rawConfig.relativePath == m_currentProjectPath) {
            currentNode = &node;
            parentNode = parent;
            return true;
        }
        for (const auto& sub : node.subprojects) {
            if (self(self, sub, &node)) return true;
        }
        return false;
    };
    findNode(findNode, *m_ws->rootProject(), nullptr);

    // 1. Parent entry ('..') when not at root
    if (parentNode) {
        const QString upLabel = QStringLiteral("..  (%1 [%2])")
                                    .arg(parentNode->rawConfig.name, parentNode->rawConfig.prefix);
        const QIcon upIcon = QIcon::fromTheme(QStringLiteral("go-up"), IconProvider::project());
        m_projectScopeCombo->addItem(upIcon, upLabel, parentNode->rawConfig.relativePath);
    }

    // 2. Current level entry (selected)
    const int currentIdx = m_projectScopeCombo->count();
    const QString curLabel = QStringLiteral("%1 [%2]")
                                 .arg(currentNode->rawConfig.name, currentNode->rawConfig.prefix);
    m_projectScopeCombo->addItem(parentNode ? IconProvider::subproject() : IconProvider::project(),
                                 curLabel,
                                 currentNode->rawConfig.relativePath);

    // 3. Direct child subprojects at the next level down (ls)
    if (!currentNode->subprojects.isEmpty()) {
        m_projectScopeCombo->insertSeparator(m_projectScopeCombo->count());
        for (const auto& sub : currentNode->subprojects) {
            const QString childLabel = QStringLiteral("%1 [%2]")
                                           .arg(sub.rawConfig.name, sub.rawConfig.prefix);
            m_projectScopeCombo->addItem(IconProvider::subproject(),
                                         childLabel,
                                         sub.rawConfig.relativePath);
        }
    }

    m_projectScopeCombo->setCurrentIndex(currentIdx);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    settings.setValue(QStringLiteral("window/geometry_v3"), saveGeometry());
    if (m_ws && m_ws->isOpen()) {
        settings.setValue(QStringLiteral("window/state_v3"), saveState());
        if (AppSettings::rememberPanelVisibility()) {
            settings.setValue(QStringLiteral("window/explorer_visible"), m_explorerDock && m_explorerDock->isVisible());
            settings.setValue(QStringLiteral("window/inspector_visible"), m_inspectorDock && m_inspectorDock->isVisible());
        }
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::setupMenusAndToolbar() {
    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(IconProvider::newSubproject(),
                        tr("&New Project..."), QKeySequence::New,
                        this, &MainWindow::onNewWorkspace);
    fileMenu->addAction(IconProvider::project(),
                        tr("&Open Project Folder..."), QKeySequence::Open,
                        this, &MainWindow::onOpenWorkspace);
    fileMenu->addAction(IconProvider::reload(),
                        tr("&Reload from Disk"), QKeySequence::Refresh,
                        this, &MainWindow::onReloadFromDisk);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("E&xit"), QKeySequence::Quit, this, &QWidget::close);

    auto* projMenu = menuBar()->addMenu(tr("&Project"));
    projMenu->addAction(IconProvider::newSubproject(),
                        tr("New &Subproject..."), this, [this]() {
        onNewSubproject(m_currentProjectPath);
    });
    projMenu->addAction(IconProvider::search(),
                        tr("&Quick Find"),
                        QKeySequence(QStringLiteral("Ctrl+K")),
                        this, [this]() { onQuickSearch(); });
    projMenu->addAction(IconProvider::suspectLink(),
                        tr("&Suspect Links"),
                        this, &MainWindow::onShowSuspectLinksDialog);
    projMenu->addAction(IconProvider::traceability(),
                        tr("&Traceability Graph"),
                        QKeySequence(QStringLiteral("Ctrl+Shift+T")),
                        this, [this]() {
        if (m_ws && m_ws->isOpen()) {
            switchModule(m_currentProjectPath, ModuleKind::Traceability);
        }
    });

    auto* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_explorerDock->toggleViewAction());
    auto* actInspToggle = m_inspectorDock->toggleViewAction();
    actInspToggle->setIcon(IconProvider::inspector());
    actInspToggle->setText(tr("Inspector"));
    connect(actInspToggle, &QAction::toggled, this, [this](bool visible) {
        if (visible) QTimer::singleShot(0, this, &MainWindow::ensureBalancedDockSizes);
    });
    viewMenu->addAction(actInspToggle);
    viewMenu->addSeparator();
    viewMenu->addAction(tr("Reset Panel Layout"), this, [this]() {
        m_explorerDock->setFloating(false);
        m_explorerDock->show();
        m_inspectorDock->hide();
        resizeDocks({m_explorerDock}, {275}, Qt::Horizontal);
    });

    auto* settingsMenu = menuBar()->addMenu(tr("&Settings"));
    QKeySequence prefSeq(QKeySequence::Preferences);
    if (prefSeq.isEmpty()) prefSeq = QKeySequence(QStringLiteral("Ctrl+,"));
    settingsMenu->addAction(IconProvider::themed({"preferences-system", "configure"}, "cog"),
                            tr("&Configure Advanced-PLM..."),
                            prefSeq,
                            this, &MainWindow::onShowSettingsDialog);

    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(tr("&About Advanced-PLM"), this, [this]() {
        QMessageBox::about(this, tr("About Advanced-PLM"),
                           tr("<b>Advanced-PLM 0.3.1</b><br>"
                              "Structured Hardware & Software Engineering Management.<br>"
                              "All items are stored as human-readable YAML and Markdown files inside your project folder for clean Git version control."));
    });

    m_navToolBar = addToolBar(tr("Navigation"));
    auto* tb = m_navToolBar;
    tb->setObjectName(QStringLiteral("MainToolBar"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    tb->setIconSize(QSize(16, 16));
    tb->hide();

    // Top Module Switcher (exclusive checkable actions)
    auto* modGroup = new QActionGroup(this);
    modGroup->setExclusive(true);
    auto addModAction = [&](ModuleKind kind, const QIcon& ic, const QString& label) {
        auto* act = tb->addAction(ic, label);
        act->setCheckable(true);
        modGroup->addAction(act);
        m_moduleActions.insert(kind, act);
        connect(act, &QAction::triggered, this, [this, kind]() {
            if (m_ws && m_ws->isOpen()) {
                switchModule(m_currentProjectPath, kind);
            }
        });
    };

    addModAction(ModuleKind::Dashboard,    IconProvider::dashboard(),    tr("Dashboard"));
    addModAction(ModuleKind::Requirements, IconProvider::requirements(), tr("Requirements"));
    addModAction(ModuleKind::Tasks,        IconProvider::tasks(),        tr("Plans && Tasks"));
    addModAction(ModuleKind::Schedule,     IconProvider::calendar(),     tr("Schedule"));
    addModAction(ModuleKind::Tests,        IconProvider::tests(),        tr("Tests"));
    addModAction(ModuleKind::Fmea,         IconProvider::fmea(),         tr("FMEA"));
    addModAction(ModuleKind::Traceability, IconProvider::traceability(), tr("Traceability"));
    addModAction(ModuleKind::Wiki,         IconProvider::wiki(),         tr("Wiki"));
    addModAction(ModuleKind::Lifecycle,    IconProvider::lifecycle(),    tr("Milestones && Baselines"));

    // Right side of main toolbar: Expanding spacer + Project Scope Dropdown + Inline Live Quick Find + Blinking Warnings
    auto* rightSpacer = new QWidget(tb);
    rightSpacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(rightSpacer);

    auto* cornerW = new QWidget(tb);
    auto* cornerLay = new QHBoxLayout(cornerW);
    cornerLay->setContentsMargins(4, 0, 6, 0);
    cornerLay->setSpacing(6);
    cornerLay->setSizeConstraint(QLayout::SetFixedSize);

    m_projectScopeCombo = new QComboBox(cornerW);
    m_projectScopeCombo->setObjectName(QStringLiteral("ProjectScopeCombo"));
    m_projectScopeCombo->setFixedWidth(220);
    m_projectScopeCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_projectScopeCombo->setToolTip(tr("Switch active project or subproject scope"));
    m_projectScopeCombo->setVisible(false);

    connect(m_projectScopeCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (idx < 0 || !m_ws || !m_ws->isOpen()) return;
        const QString projPath = m_projectScopeCombo->currentData().toString();
        if (projPath == m_currentProjectPath) return;
        if (m_explorerDock) m_explorerDock->selectProject(projPath);
        switchModule(projPath, m_currentModule);
        QTimer::singleShot(0, this, &MainWindow::refreshProjectScopeCombo);
    });

    m_topQuickFindEdit = new QLineEdit(cornerW);
    m_topQuickFindEdit->setPlaceholderText(tr("Quick Find (Ctrl+K)..."));
    m_topQuickFindEdit->setFixedWidth(230);
    m_topQuickFindEdit->setClearButtonEnabled(true);
    m_topQuickFindEdit->addAction(IconProvider::search(), QLineEdit::LeadingPosition);

    // Live search results dropdown directly below Quick Find
    m_quickFindPopup = new QListWidget(this);
    m_quickFindPopup->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    m_quickFindPopup->setFocusPolicy(Qt::NoFocus);
    m_quickFindPopup->setAlternatingRowColors(true);
    m_quickFindPopup->setMinimumWidth(360);
    m_quickFindPopup->setMaximumHeight(280);
    m_quickFindPopup->hide();

    auto updatePopup = [this](const QString& text) {
        const QString q = text.trimmed();
        if (!m_ws || !m_ws->isOpen() || q.isEmpty()) {
            m_quickFindPopup->hide();
            return;
        }
        m_quickFindPopup->clear();
        const auto results = m_ws->index().searchArtifacts(q, 8);
        for (const auto& a : results) {
            auto* it = new QListWidgetItem(
                IconProvider::artifactType(a.type, a.subType),
                QStringLiteral("%1 — %2  [%3]").arg(a.id, a.title, artifactTypeDisplayName(a.type)),
                m_quickFindPopup);
            it->setData(Qt::UserRole, a.id);
        }
        if (results.isEmpty()) {
            auto* none = new QListWidgetItem(tr("No matching artifacts found."), m_quickFindPopup);
            none->setFlags(Qt::NoItemFlags);
        }
        auto* moreIt = new QListWidgetItem(IconProvider::search(), tr("View more results..."), m_quickFindPopup);
        moreIt->setData(Qt::UserRole, QStringLiteral("__VIEW_MORE__"));
        QFont mf = moreIt->font(); mf.setBold(true); moreIt->setFont(mf);

        const QPoint below = m_topQuickFindEdit->mapToGlobal(QPoint(m_topQuickFindEdit->width() - 360, m_topQuickFindEdit->height() + 2));
        m_quickFindPopup->move(below);
        m_quickFindPopup->resize(360, std::min(280, m_quickFindPopup->count() * 26 + 10));
        m_quickFindPopup->show();
    };

    connect(m_topQuickFindEdit, &QLineEdit::textChanged, this, updatePopup);
    connect(m_topQuickFindEdit, &QLineEdit::returnPressed, this, [this]() {
        const QString q = m_topQuickFindEdit->text().trimmed();
        m_quickFindPopup->hide();
        onQuickSearch(q);
    });
    connect(m_topQuickFindEdit, &QLineEdit::editingFinished, this, [this]() {
        QTimer::singleShot(150, m_quickFindPopup, &QWidget::hide);
    });
    connect(m_quickFindPopup, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
        if (!it) return;
        const QString id = it->data(Qt::UserRole).toString();
        m_quickFindPopup->hide();
        if (id == QLatin1String("__VIEW_MORE__")) {
            onQuickSearch(m_topQuickFindEdit->text().trimmed());
        } else if (!id.isEmpty()) {
            navigateToArtifact(id);
            m_topQuickFindEdit->clear();
        }
    });

    m_notifBtn = new QPushButton(IconProvider::fmeaFailure(QStringLiteral("Low")), tr("Warnings (0)"), cornerW);
    m_notifBtn->setFlat(true);
    m_notifBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_notifBtn->setToolTip(tr("Review Suspect Links, High-Priority FMEA risks, and project warnings"));
    connect(m_notifBtn, &QPushButton::clicked, this, &MainWindow::onShowNotificationsDialog);

    cornerLay->addWidget(m_projectScopeCombo);
    cornerLay->addWidget(m_topQuickFindEdit);
    cornerLay->addWidget(m_notifBtn);
    tb->addWidget(cornerW);
    menuBar()->adjustSize();
    menuBar()->updateGeometry();

    m_notifBlinkTimer = new QTimer(this);
    m_notifBlinkTimer->setInterval(650);
    connect(m_notifBlinkTimer, &QTimer::timeout, this, [this]() {
        if (m_notifAlertCount <= 0 || !m_notifBtn) return;
        m_notifBlinkState = !m_notifBlinkState;
        m_notifBtn->setIcon(m_notifBlinkState ? IconProvider::fmeaFailure(QStringLiteral("High"))
                                              : IconProvider::suspectLink());
        QPalette pal = m_notifBtn->palette();
        pal.setColor(QPalette::ButtonText, m_notifBlinkState ? QColor(198, 40, 40) : palette().text().color());
        m_notifBtn->setPalette(pal);
    });
}

void MainWindow::setupStatusBar() {
    m_statusWorkspaceLabel = new QLabel(tr("No project open"), this);
    m_statusPhaseBtn = new QPushButton(this);
    m_statusPhaseBtn->setFlat(true);
    m_statusPhaseBtn->setVisible(false);
    m_statusSuspectBtn = new QPushButton(tr("Suspect Links: 0"), this);
    m_statusSuspectBtn->setFlat(true);

    statusBar()->addWidget(m_statusWorkspaceLabel, 1);
    statusBar()->addPermanentWidget(m_statusPhaseBtn);
    statusBar()->addPermanentWidget(m_statusSuspectBtn);

    connect(m_statusPhaseBtn, &QPushButton::clicked, this, [this]() {
        if (m_ws->isOpen()) switchModule(m_currentProjectPath, ModuleKind::Lifecycle);
    });
    connect(m_statusSuspectBtn, &QPushButton::clicked, this, &MainWindow::onShowSuspectLinksDialog);
}

QString MainWindow::moduleTitle(ModuleKind kind) const {
    switch (kind) {
    case ModuleKind::Dashboard:    return tr("Project Dashboard");
    case ModuleKind::Lifecycle:    return tr("Phases, Milestones & Baselines");
    case ModuleKind::Tasks:        return tr("Plans, Sprints & Tasks");
    case ModuleKind::Schedule:     return tr("Schedule (Gantt & Calendar)");
    case ModuleKind::Requirements: return tr("Requirements");
    case ModuleKind::Tests:        return tr("Tests & Verification");
    case ModuleKind::Fmea:         return tr("Failure Modes (FMEA)");
    case ModuleKind::Traceability: return tr("Traceability Graph");
    case ModuleKind::Wiki:         return tr("Documentation (Wiki)");
    }
    return tr("Workspace");
}

void MainWindow::openWorkspacePath(const QString& dirPath) {
    QString err;
    if (!m_ws->openWorkspace(dirPath, &err)) {
        QMessageBox::warning(this, tr("Cannot Open Project"), err);
        return;
    }
    // Close any editors from previous workspace
    while (m_workspaceTabs->count() > 1) {
        auto* w = m_workspaceTabs->widget(1);
        m_workspaceTabs->removeTab(1);
        w->deleteLater();
    }
    m_openEditors.clear();

    m_currentProjectPath = QString();
    recordRecentProject(dirPath);
    m_explorerDock->refresh();
    refreshProjectScopeCombo();
    applySavedWorkspaceDockLayout();
    switchModule(QString(), ModuleKind::Dashboard);
    updateStatusBar();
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

    QString err;
    if (!m_ws->createWorkspace(dir, cfg, enableLc->isChecked(), lcTpl, &err)) {
        QMessageBox::warning(this, tr("Error Creating Project"), err);
        return;
    }

    while (m_workspaceTabs->count() > 1) {
        auto* w = m_workspaceTabs->widget(1);
        m_workspaceTabs->removeTab(1);
        w->deleteLater();
    }
    m_openEditors.clear();

    m_currentProjectPath = QString();
    m_explorerDock->refresh();
    refreshProjectScopeCombo();
    applySavedWorkspaceDockLayout();
    switchModule(QString(), enableLc->isChecked() ? ModuleKind::Lifecycle : ModuleKind::Tasks);
    updateStatusBar();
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

void MainWindow::onReloadFromDisk() {
    if (!m_ws->isOpen()) return;
    QString err;
    if (!m_ws->reloadFromDisk(&err)) {
        QMessageBox::warning(this, tr("Reload Error"), err);
        return;
    }
    m_explorerDock->refresh();
    for (auto* ed : m_openEditors) ed->reload();
    refreshAllViews();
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
                m_ws->clearSuspectLink(s.sourceId, s.targetId, s.relation, tr("Engineer"));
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
        m_ws->clearSuspectLink(s.sourceId, s.targetId, s.relation, tr("Engineer"));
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

    switch (kind) {
    case ModuleKind::Dashboard:
        m_dashboardView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_dashboardView);
        break;
    case ModuleKind::Lifecycle:
        m_lifecycleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_lifecycleView);
        break;
    case ModuleKind::Tasks:
        m_tasksView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_tasksView);
        break;
    case ModuleKind::Schedule:
        m_scheduleView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_scheduleView);
        break;
    case ModuleKind::Requirements:
        m_reqView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_reqView);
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
    case ModuleKind::Wiki:
        m_wikiView->setProject(projectRelPath);
        m_centerStack->setCurrentWidget(m_wikiView);
        break;
    }

    const QString tab0Title = m_ws->isOpen() ? moduleTitle(kind) : tr("Welcome");
    const QString tab0Tip = m_ws->isOpen()
        ? QStringLiteral("%1 — %2").arg(moduleTitle(kind), m_ws->projectDisplayLabel(projectRelPath))
        : tr("Welcome");
    m_workspaceTabs->setTabText(0, escapeTabMnemonics(tab0Title));
    m_workspaceTabs->setTabToolTip(0, tab0Tip);
    m_workspaceTabs->setCurrentIndex(0);
    updateStatusBar();
}

void MainWindow::openArtifactEditorTab(const QString& artifactId, bool startInEditMode) {
    if (!m_ws->isOpen() || artifactId.isEmpty()) return;
    const auto sum = m_ws->index().findArtifact(artifactId);
    if (!sum) return;

    // Only structured editable artifacts open in ArtifactEditorWidget
    if (sum->type != ArtifactType::WorkItem &&
        sum->type != ArtifactType::Requirement &&
        sum->type != ArtifactType::TestCase &&
        sum->type != ArtifactType::FmeaItem) {
        return;
    }

    if (m_openEditors.contains(artifactId)) {
        auto* existing = m_openEditors.value(artifactId);
        existing->reload();
        if (startInEditMode) existing->setEditMode(true);
        m_workspaceTabs->setCurrentWidget(existing);
        return;
    }

    auto* editor = new ArtifactEditorWidget(m_ws, artifactId, true, m_workspaceTabs);
    if (startInEditMode) editor->setEditMode(true);
    m_openEditors.insert(artifactId, editor);
    const QIcon icon = AppSettings::editorTabShowIcon() ? editor->tabIcon() : QIcon();
    const int idx = m_workspaceTabs->addTab(editor, icon, escapeTabMnemonics(editor->tabTitle()));
    m_workspaceTabs->setTabToolTip(idx, editor->tabToolTip());
    m_workspaceTabs->setCurrentIndex(idx);

    connect(editor, &ArtifactEditorWidget::artifactSaved, this, [this, editor](const QString&) {
        const int i = m_workspaceTabs->indexOf(editor);
        if (i >= 0) {
            m_workspaceTabs->setTabText(i, escapeTabMnemonics(editor->tabTitle()));
            m_workspaceTabs->setTabIcon(i, AppSettings::editorTabShowIcon() ? editor->tabIcon() : QIcon());
            m_workspaceTabs->setTabToolTip(i, editor->tabToolTip());
        }
    });
    connect(editor, &ArtifactEditorWidget::artifactDeleted, this, [this](const QString& id) {
        closeEditorTabByArtifactId(id);
    });
    connect(editor, &ArtifactEditorWidget::navigateToArtifact, this, &MainWindow::navigateToArtifact);
    connect(editor, &ArtifactEditorWidget::requestLocateInModule, this, &MainWindow::locateArtifactInModule);
    connect(editor, &ArtifactEditorWidget::openInTraceabilityGraph, this, &MainWindow::openArtifactInTraceabilityGraph);
    connect(editor, &ArtifactEditorWidget::requestDetachWindow, this, [this](const QString& id) {
        closeEditorTabByArtifactId(id);
        if (auto* detached = ArtifactEditorWidget::openDetachedWindow(m_ws, id, this)) {
            connect(detached, &ArtifactEditorWidget::navigateToArtifact, this, &MainWindow::navigateToArtifact);
            connect(detached, &ArtifactEditorWidget::openInTraceabilityGraph, this, &MainWindow::openArtifactInTraceabilityGraph);
        }
    });
}

void MainWindow::closeEditorTabByArtifactId(const QString& artifactId) {
    if (!m_openEditors.contains(artifactId)) return;
    auto* w = m_openEditors.take(artifactId);
    const int idx = m_workspaceTabs->indexOf(w);
    if (idx >= 1) m_workspaceTabs->removeTab(idx);
    w->deleteLater();
}

void MainWindow::navigateToArtifact(const QString& artifactId) {
    if (!m_ws->isOpen()) return;
    const auto sum = m_ws->index().findArtifact(artifactId);
    if (!sum) {
        statusBar()->showMessage(tr("Artifact not found: %1").arg(artifactId), 4000);
        return;
    }

    if (sum->type == ArtifactType::WorkItem ||
        sum->type == ArtifactType::Requirement ||
        sum->type == ArtifactType::TestCase ||
        sum->type == ArtifactType::FmeaItem) {
        openArtifactEditorTab(artifactId);
        m_inspectorDock->setCurrentArtifact(artifactId);
        return;
    }

    if (sum->type == ArtifactType::WikiPage) {
        switchModule(sum->projectPath, ModuleKind::Wiki);
    } else if (sum->type == ArtifactType::RequirementSpec) {
        switchModule(sum->projectPath, ModuleKind::Requirements);
    } else if (sum->type == ArtifactType::TestSuite || sum->type == ArtifactType::TestPlan || sum->type == ArtifactType::TestExecution) {
        switchModule(sum->projectPath, ModuleKind::Tests);
    } else if (sum->type == ArtifactType::FmeaAnalysis) {
        switchModule(sum->projectPath, ModuleKind::Fmea);
    } else {
        switchModule(sum->projectPath, ModuleKind::Lifecycle);
    }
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

    m_workspaceTabs->setCurrentIndex(0);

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
    case ArtifactType::TestExecution:
        switchModule(targetProj, ModuleKind::Tests);
        if (m_testsView) m_testsView->selectArtifact(artifactId);
        break;
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaAnalysis:
        switchModule(targetProj, ModuleKind::Fmea);
        if (m_fmeaView) m_fmeaView->selectArtifact(artifactId);
        break;
    case ArtifactType::Milestone:
        switchModule(targetProj, ModuleKind::Lifecycle);
        break;
    case ArtifactType::WikiPage:
        switchModule(targetProj, ModuleKind::Wiki);
        break;
    default:
        break;
    }

    refreshProjectScopeCombo();

    if (m_inspectorDock) m_inspectorDock->setCurrentArtifact(artifactId);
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

void MainWindow::refreshAllViews() {
    switchModule(m_currentProjectPath, m_currentModule);
    m_inspectorDock->refresh();
    updateStatusBar();
}

void MainWindow::updateStatusBar() {
    if (!m_ws->isOpen()) {
        m_statusWorkspaceLabel->setText(tr("No project open"));
        m_statusPhaseBtn->setVisible(false);
        m_statusSuspectBtn->setText(tr("Suspect Links: 0"));
        return;
    }

    m_statusWorkspaceLabel->setText(
        tr("Folder: %1  |  Scope: %2 (includes subprojects)").arg(
            m_ws->workspaceRoot(), m_ws->projectDisplayLabel(m_currentProjectPath)));

    const auto lc = m_ws->repo().loadLifecycleConfig(m_currentProjectPath);
    if (lc && lc->enabled) {
        QString phaseText = lc->currentPhaseId;
        for (const auto& p : m_ws->repo().loadLifecyclePhases(m_currentProjectPath)) {
            if (p.id == lc->currentPhaseId) {
                phaseText = tr("Active Phase: %1 — %2").arg(p.code, p.name);
                break;
            }
        }
        m_statusPhaseBtn->setText(phaseText);
        m_statusPhaseBtn->setVisible(true);
    } else {
        m_statusPhaseBtn->setVisible(false);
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
        m_notifBtn->setIcon(IconProvider::fmeaFailure(QStringLiteral("Low")));
        return;
    }

    const int suspects = m_ws->index().totalSuspectLinkCount();
    int highRisks = 0;
    if (AppSettings::fmeaWarnHighAp()) {
        for (const auto& f : m_ws->collectFmeaItems(QString(), true)) {
            if (f.actionPriority() == QLatin1String("High") && f.actionStatus != QLatin1String("Completed")) {
                ++highRisks;
            }
        }
    }
    m_notifAlertCount = suspects + highRisks;
    m_notifBtn->setText(tr("Warnings (%1)").arg(m_notifAlertCount));

    if (m_notifAlertCount > 0) {
        if (!m_notifBlinkTimer->isActive()) m_notifBlinkTimer->start();
    } else {
        m_notifBlinkTimer->stop();
        m_notifBtn->setIcon(IconProvider::fmeaFailure(QStringLiteral("Low")));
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
            if (f.actionPriority() == QLatin1String("High") && f.actionStatus != QLatin1String("Completed")) {
                auto* it = new QListWidgetItem(
                    IconProvider::fmeaFailure(QStringLiteral("High")),
                    tr("[High-Priority FMEA] %1 — %2: %3 (RPN %4 | %5)")
                        .arg(f.id, f.itemComponent, f.failureMode).arg(f.rpn()).arg(f.actionStatus),
                    list);
                it->setData(Qt::UserRole, f.id);
            }
        }
    }

    if (list->count() == 0) {
        list->addItem(tr("All clear — no suspect links or unmitigated high-priority risks."));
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
        const int prevTab = m_workspaceTabs ? m_workspaceTabs->currentIndex() : 0;
        refreshAllViews();
        if (m_dashboardView && m_centerStack->currentWidget() != m_dashboardView) m_dashboardView->refresh();
        if (m_lifecycleView && m_centerStack->currentWidget() != m_lifecycleView) m_lifecycleView->refresh();
        if (m_tasksView && m_centerStack->currentWidget() != m_tasksView) m_tasksView->refresh();
        if (m_scheduleView && m_centerStack->currentWidget() != m_scheduleView) m_scheduleView->refresh();
        if (m_reqView && m_centerStack->currentWidget() != m_reqView) m_reqView->refresh();
        if (m_testsView && m_centerStack->currentWidget() != m_testsView) m_testsView->refresh();
        if (m_fmeaView && m_centerStack->currentWidget() != m_fmeaView) m_fmeaView->refresh();
        if (m_traceabilityView && m_centerStack->currentWidget() != m_traceabilityView) m_traceabilityView->refresh();
        if (m_workspaceTabs && prevTab > 0 && prevTab < m_workspaceTabs->count()) {
            m_workspaceTabs->setCurrentIndex(prevTab);
        }
    } else {
        const bool hideOnWelcome = AppSettings::hidePanelsOnWelcome();
        if (m_explorerDock) m_explorerDock->setVisible(!hideOnWelcome);
        if (m_inspectorDock) m_inspectorDock->setVisible(!hideOnWelcome);
        if (m_navToolBar) m_navToolBar->setVisible(!hideOnWelcome);
        if (m_inspectorDock) m_inspectorDock->refresh();
        updateNotificationsIndicator();
    }

    for (auto* ed : m_openEditors) {
        if (ed) {
            ed->applySettings();
            ed->reload();
            const int i = m_workspaceTabs ? m_workspaceTabs->indexOf(ed) : -1;
            if (i >= 0) {
                m_workspaceTabs->setTabText(i, escapeTabMnemonics(ed->tabTitle()));
                m_workspaceTabs->setTabIcon(i, AppSettings::editorTabShowIcon() ? ed->tabIcon() : QIcon());
                m_workspaceTabs->setTabToolTip(i, ed->tabToolTip());
            }
        }
    }
}

} // namespace plm
