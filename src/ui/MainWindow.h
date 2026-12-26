#pragma once

#include "ui/docks/ProjectExplorerDock.h"

#include <QMainWindow>
#include <QMap>
#include <QString>

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTimer;
class QToolBar;

namespace plm {

class WorkspaceService;
class ArtifactInspectorDock;
class ArtifactEditorWidget;
class DashboardView;
class LifecycleView;
class TasksView;
class ScheduleView;
class RequirementsView;
class TestsView;
class FmeaView;
class TraceabilityView;
class WikiView;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void openWorkspacePath(const QString& dirPath);

public slots:
    void applyAllSettings();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void setupMenusAndToolbar();
    void setupStatusBar();
    void ensureBalancedDockSizes();
    void applySavedWorkspaceDockLayout();
    void saveDockVisibilityPrefs();
    void refreshProjectScopeCombo();
    void onNewWorkspace();
    void onOpenWorkspace();
    void onNewSubproject(const QString& parentRelPath);
    void onReloadFromDisk();
    void onQuickSearch(const QString& initialQuery = {});
    void onShowSuspectLinksDialog();
    void onShowNotificationsDialog();
    void onShowSettingsDialog();
    void updateNotificationsIndicator();
    void switchModule(const QString& projectRelPath, ModuleKind kind);
    void openArtifactEditorTab(const QString& artifactId, bool startInEditMode = false);
    void closeEditorTabByArtifactId(const QString& artifactId);
    void navigateToArtifact(const QString& artifactId);
    void locateArtifactInModule(const QString& artifactId);
    void openArtifactInTraceabilityGraph(const QString& artifactId);
    void refreshAllViews();
    void updateStatusBar();
    void refreshRecentProjectsList();
    void recordRecentProject(const QString& dirPath);
    QString moduleTitle(ModuleKind kind) const;

    WorkspaceService* m_ws = nullptr;
    QString m_currentProjectPath;
    ModuleKind m_currentModule = ModuleKind::Tasks;

    ProjectExplorerDock* m_explorerDock = nullptr;
    ArtifactInspectorDock* m_inspectorDock = nullptr;
    QToolBar* m_navToolBar = nullptr;
    QComboBox* m_projectScopeCombo = nullptr;
    bool m_applyingDockState = false;

    QTabWidget* m_workspaceTabs = nullptr;
    QStackedWidget* m_centerStack = nullptr;
    QWidget* m_welcomeWidget = nullptr;
    QWidget* m_recentContainer = nullptr;
    QListWidget* m_recentList = nullptr;
    DashboardView* m_dashboardView = nullptr;
    LifecycleView* m_lifecycleView = nullptr;
    TasksView* m_tasksView = nullptr;
    ScheduleView* m_scheduleView = nullptr;
    RequirementsView* m_reqView = nullptr;
    TestsView* m_testsView = nullptr;
    FmeaView* m_fmeaView = nullptr;
    TraceabilityView* m_traceabilityView = nullptr;
    WikiView* m_wikiView = nullptr;

    QMap<QString, ArtifactEditorWidget*> m_openEditors;
    QMap<ModuleKind, QAction*> m_moduleActions;

    QLineEdit* m_topQuickFindEdit = nullptr;
    QListWidget* m_quickFindPopup = nullptr;
    QPushButton* m_notifBtn = nullptr;
    QTimer* m_notifBlinkTimer = nullptr;
    bool m_notifBlinkState = false;
    int m_notifAlertCount = 0;

    QLabel* m_statusWorkspaceLabel = nullptr;
    QPushButton* m_statusPhaseBtn = nullptr;
    QPushButton* m_statusSuspectBtn = nullptr;
};

} // namespace plm
