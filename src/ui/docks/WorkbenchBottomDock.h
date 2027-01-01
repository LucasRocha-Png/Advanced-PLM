#pragma once

#include "core/service/GitService.h"

#include <QList>
#include <QObject>
#include <QString>

class QComboBox;
class QDockWidget;
class QLabel;
class QMainWindow;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;

// Manages the 4 independent Eclipse-style bottom workbench QDockWidgets:
//   1. ProblemsDock     ("Problems & Warnings")
//   2. ActivityFeedDock ("Activity Feed")
//   3. TraceabilityDock ("Traceability")
//   4. GitStatusDock    ("Git / Status")
// By default they are docked at Qt::BottomDockWidgetArea and tabified together,
// yet each can be dragged out individually, docked to any area, or re-tabified.
class WorkbenchBottomDock : public QObject {
    Q_OBJECT

public:
    enum class Tab {
        Problems = 0,
        Activity = 1,
        Traceability = 2,
        Git = 3
    };

    explicit WorkbenchBottomDock(WorkspaceService* workspace, QMainWindow* mainWindow);

    QDockWidget* problemsDock() const { return m_problemsDock; }
    QDockWidget* activityDock() const { return m_activityDock; }
    QDockWidget* traceabilityDock() const { return m_traceDock; }
    QDockWidget* gitDock() const { return m_gitDock; }
    QList<QDockWidget*> allDocks() const;
    QDockWidget* dockForTab(Tab tab) const;

    void dockAndTabifyDefault(QMainWindow* mainWindow);
    void dockAndTabifyBelow(QMainWindow* mainWindow, QDockWidget* anchorDock);

    void setScope(const QString& projectPath, bool includeSubprojects);
    void setCurrentArtifact(const QString& artifactId);
    void setGitStatus(const GitStatusSummary& summary, const QString& workspaceRoot);

    void showTab(Tab tab);
    void syncActiveTab(Tab tab);
    Tab currentTab() const { return m_activeTab; }
    bool isAnyVisible() const;
    void showAll(Tab raiseTab);
    void showAll();
    void hideAll();
    void toggleGroupVisibility();

    void refresh();
    void scheduleRefresh();

signals:
    void navigateToArtifact(const QString& artifactId);
    void reviewSuspectLinksRequested();
    void requestGitRefresh();
    void dockVisibilityChanged();

private:
    void rebuildProblemsTab();
    void applyProblemsFilter();
    void rebuildActivityTab();
    void rebuildTraceabilityTab();
    void updateGitDiffForItem(QTreeWidgetItem* item);
    bool isInScope(const QString& projPath) const;

    WorkspaceService* m_ws = nullptr;
    QMainWindow* m_mainWindow = nullptr;
    QString m_projectPath;
    bool m_includeSubs = true;
    QString m_currentArtifactId;
    bool m_refreshPending = false;
    bool m_batchVisibility = false;
    Tab m_activeTab = Tab::Problems;

    GitStatusSummary m_gitSummary;
    QString m_gitWorkspaceRoot;

    // 4 independent real QDockWidgets
    QDockWidget* m_problemsDock = nullptr;
    QDockWidget* m_activityDock = nullptr;
    QDockWidget* m_traceDock = nullptr;
    QDockWidget* m_gitDock = nullptr;

    // Dock 0: Problems & Warnings
    QComboBox* m_problemsFilterCombo = nullptr;
    QLabel* m_problemsSummaryLabel = nullptr;
    QTreeWidget* m_problemsTree = nullptr;

    // Dock 1: Activity Feed
    QTreeWidget* m_activityTree = nullptr;

    // Dock 2: Traceability
    QLabel* m_traceHeaderLabel = nullptr;
    QTreeWidget* m_traceTree = nullptr;

    // Dock 3: Git / Status
    QLabel* m_gitStatusLabel = nullptr;
    QPushButton* m_gitRefreshBtn = nullptr;
    QTreeWidget* m_gitFilesTree = nullptr;
    QPlainTextEdit* m_gitDiffEdit = nullptr;
};

} // namespace plm
