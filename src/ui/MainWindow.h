#pragma once

#include "core/service/GitService.h"
#include "ui/docks/ProjectExplorerDock.h"

#include <QByteArray>
#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QPair>
#include <QPointer>
#include <QSize>
#include <QString>
#include <functional>

class QAction;
class QButtonGroup;
class QCheckBox;
class QDockWidget;
class QFrame;
class QHBoxLayout;
class QIcon;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMoveEvent;
class QPushButton;
class QResizeEvent;
class QSettings;
class QStackedWidget;
class QTimer;
class QToolBar;
class QToolButton;

namespace plm {

class WorkspaceService;
class ViewsDock;
class OutlineDock;
class ArtifactEditorDock;
class TestRunnerDock;
class ArtifactInspectorDock;
class WorkbenchBottomDock;
class WidgetCatalogDrawer;
class ArtifactEditorWidget;
class ProjectHomeView;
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
    static constexpr int kLayoutSlotCount = 12;

    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void openWorkspacePath(const QString& dirPath);
    bool hasInterfaceLayoutSlot(int slot) const;
    bool isFocusModeActive() const { return m_focusModeActive; }
    int openEditorCount() const { return m_openEditorDocks.size(); }
    QString activeEditorArtifactId() const { return m_activeEditorId; }
    int openTestRunnerCount() const { return m_openRunnerDocks.size(); }
    QString activeTestRunnerCaseId() const { return m_activeRunnerCaseId; }

public slots:
    void applyAllSettings();
    void navigateBack();
    void navigateForward();
    bool saveInterfaceLayoutSlot(int slot);
    bool loadInterfaceLayoutSlot(int slot);
    void clearInterfaceLayoutSlots();
    void toggleFocusMode();
    void onResetLayout();

public:
    bool canNavigateBack() const;
    bool canNavigateForward() const;

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refreshDockTabChrome();
    bool m_dockChromePending = false;

    struct NavLocation {
        QString projectPath;
        ModuleKind module = ModuleKind::ProjectHome;
        QString artifactId;
        bool operator==(const NavLocation& o) const = default;
    };
    struct QuickCommand {
        QString id;
        QString label;
        QIcon icon;
        std::function<void()> execute;
    };
    static constexpr int kMaxNavHistory = 80;

    void setupMenusAndToolbar();
    void setupStatusBar();
    void ensureBalancedDockSizes();
    void applySavedWorkspaceDockLayout();
    void syncRestoredDockState(const QSettings& settings);
    void saveWorkbenchLayout(bool includeDockState);
    void scheduleLayoutSave();
    void ensureFloatingDocksOnScreen();
    void saveDockVisibilityPrefs();
    void refreshLayoutSlotActions();
    void clearFocusModeState();
    void updateContextStrip();
    QString resolveReqSpecLabel(const QString& specId) const;
    void propagateIncludeSubprojects(bool include);
    void focusQuickAccess();
    QList<QuickCommand> buildQuickCommands() const;
    void updateQuickAccessPopup(const QString& text, bool forceShowWhenEmpty = false);
    void executeQuickAccessItem(QListWidgetItem* item);
    void moveQuickAccessSelection(int delta);
    void scheduleGitStatusRefresh(bool immediate = false);
    void runGitStatusRefresh();
    void onShowGitStatusDialog();
    void onNewWorkspace();
    void onOpenWorkspace();
    void onNewSubproject(const QString& parentRelPath);
    void onRenameSubproject(const QString& projectRelPath);
    void onDeleteSubproject(const QString& projectRelPath);
    void onShowProjectProperties(const QString& projectRelPath);
    void onCloneSelectedArtifact();
    void onReloadFromDisk();
    void onQuickSearch(const QString& initialQuery = {});
    void onShowSuspectLinksDialog();
    void onShowNotificationsDialog();
    void onShowSettingsDialog();
    void updateNotificationsIndicator();
    void switchModule(const QString& projectRelPath, ModuleKind kind);
    void openArtifactEditorTab(const QString& artifactId, bool startInEditMode = false);
    void closeCurrentEditorTab();
    void closeAllEditorDocks(bool force = false);
    void closeEditorTabByArtifactId(const QString& artifactId);
    void activateWorkspaceDock(bool recordHistory);
    void onEditorDockActivated(const QString& artifactId);
    void onEditorDockClosing(const QString& artifactId);
    void openTestRunnerDock(const QString& testCaseId,
                            const QString& planId,
                            const QString& buildId,
                            const QStringList& queueCaseIds = {});
    void closeAllTestRunnerDocks(bool force = false);
    void onTestRunnerDockActivated(const QString& testCaseId);
    void onTestRunnerDockClosing(const QString& testCaseId);
    void updateEditorActionsState();
    void updateEditorTabHeader(ArtifactEditorWidget* editor);
    bool confirmCloseAllDirtyEditorsAndWiki();
    void navigateToArtifact(const QString& artifactId);
    void locateArtifactInModule(const QString& artifactId);
    void openArtifactInTraceabilityGraph(const QString& artifactId);
    void recordNavLocation(const NavLocation& loc);
    void restoreNavLocation(const NavLocation& loc);
    void resetNavHistory();
    void updateNavHistoryActions();
    void setActiveArtifactContext(const QString& artifactId);
    void clearActiveArtifactSelection();
    void refreshAllViews();
    void updateStatusBar();
    void refreshRecentProjectsList();
    void recordRecentProject(const QString& dirPath);
    QString moduleTitle(ModuleKind kind) const;
    QString shortModuleTitle(ModuleKind kind) const;

    WorkspaceService* m_ws = nullptr;
    QString m_currentProjectPath;
    ModuleKind m_currentModule = ModuleKind::Tasks;

    ProjectExplorerDock* m_explorerDock = nullptr;
    ViewsDock* m_viewsDock = nullptr;
    OutlineDock* m_outlineDock = nullptr;
    ArtifactInspectorDock* m_inspectorDock = nullptr;
    WorkbenchBottomDock* m_bottomDock = nullptr;
    WidgetCatalogDrawer* m_widgetCatalogDock = nullptr;
    QDockWidget* m_workspaceDock = nullptr;
    QToolBar* m_navToolBar = nullptr;
    bool m_applyingDockState = false;
    QTimer* m_layoutSaveTimer = nullptr;
    QByteArray m_pendingStartupState;
    bool m_maximizedStartupDone = false;

    // Unified MainToolBar Breadcrumb & Global Scope
    QWidget* m_breadcrumbWidget = nullptr;
    QAction* m_breadcrumbAction = nullptr;
    QHBoxLayout* m_breadcrumbLayout = nullptr;
    QCheckBox* m_globalIncludeSubsCheck = nullptr;
    QString m_activeReqSpecId;
    QString m_activeReqSpecLabel;

    QStackedWidget* m_centerStack = nullptr;
    QWidget* m_welcomeWidget = nullptr;
    QWidget* m_recentContainer = nullptr;
    QListWidget* m_recentList = nullptr;
    ProjectHomeView* m_projectHomeView = nullptr;
    LifecycleView* m_lifecycleView = nullptr;
    TasksView* m_tasksView = nullptr;
    ScheduleView* m_scheduleView = nullptr;
    RequirementsView* m_reqView = nullptr;
    TestsView* m_testsView = nullptr;
    FmeaView* m_fmeaView = nullptr;
    TraceabilityView* m_traceabilityView = nullptr;
    WikiView* m_wikiView = nullptr;

    QMap<QString, ArtifactEditorDock*> m_openEditorDocks;
    QMap<QString, ArtifactEditorWidget*> m_openEditors;
    QStringList m_editorOrder;
    QString m_activeEditorId;
    QMap<QString, TestRunnerDock*> m_openRunnerDocks;
    QStringList m_runnerOrder;
    QString m_activeRunnerCaseId;
    QMap<ModuleKind, QAction*> m_moduleActions;
    QMap<int, QAction*> m_loadLayoutActions;
    QMap<int, QAction*> m_saveLayoutActions;
    QAction* m_actToggleFocusMode = nullptr;
    bool m_focusModeActive = false;
    QList<QPointer<QDockWidget>> m_focusHiddenDocks;
    QList<QPointer<QDockWidget>> m_focusRaisedDocks;
    QList<QPair<QPointer<QDockWidget>, QSize>> m_focusDockSizes;

    QList<NavLocation> m_navHistory;
    int m_navHistoryIndex = -1;
    bool m_navigatingHistory = false;
    QAction* m_actNewProject = nullptr;
    QAction* m_actReload = nullptr;
    QAction* m_actQuickAccess = nullptr;
    QAction* m_actCloneArtifact = nullptr;
    QAction* m_actNavBack = nullptr;
    QAction* m_actNavForward = nullptr;
    QAction* m_actCloseTab = nullptr;
    QAction* m_actCloseAllEditors = nullptr;

    QLineEdit* m_topQuickFindEdit = nullptr;
    QListWidget* m_quickFindPopup = nullptr;
    QPushButton* m_notifBtn = nullptr;
    QTimer* m_notifBlinkTimer = nullptr;
    bool m_notifBlinkState = false;
    int m_notifAlertCount = 0;

    QLabel* m_statusWorkspaceLabel = nullptr;
    QPushButton* m_statusGitBtn = nullptr;
    QPushButton* m_statusPhaseBtn = nullptr;
    QPushButton* m_statusSprintBtn = nullptr;
    QPushButton* m_statusSuspectBtn = nullptr;
    QTimer* m_gitRefreshTimer = nullptr;
    GitStatusSummary m_lastGitStatus;
    quint64 m_gitRequestSeq = 0;
};

} // namespace plm
