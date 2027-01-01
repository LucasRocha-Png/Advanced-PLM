#pragma once

#include "core/model/DashboardConfig.h"
#include "core/service/GitService.h"
#include "ui/dashboard/DashboardContext.h"
#include "ui/docks/ProjectExplorerDock.h"

#include <QString>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QTabBar;
class QToolButton;

namespace plm {

class WorkspaceService;
class DashboardSplitCanvas;

class ProjectHomeView : public QWidget {
    Q_OBJECT

public:
    explicit ProjectHomeView(WorkspaceService* workspace, QWidget* parent = nullptr);
    ~ProjectHomeView() override = default;

    void setProject(const QString& projectRelPath);
    void setIncludeSubprojects(bool include);
    void setGitStatus(const GitStatusSummary& status);
    void refresh();
    void scheduleRefresh();

    bool isDirty() const { return m_dirty; }
    bool isEditMode() const { return m_editMode; }
    void setEditMode(bool editing);
    void setCatalogOpenState(bool open);
    bool confirmDiscardChanges();
    bool saveDashboard();

    // Subproject inheritance controls
    bool isInherited() const { return m_isInherited; }
    QString inheritedFromPath() const { return m_inheritedFromPath; }
    bool customizeLocally();
    bool resetToInheritFromParent();

    // Programmatic IBM ELM layout & tab API
    int tabCount() const { return m_config.tabs.size(); }
    int activeTabIndex() const;
    QString activeTabId() const;
    void selectTab(int index);
    void addNewTab(const QString& title = {});
    void setActiveTabLayout(TabColumnLayout layout);
    QString addWidget(const QString& typeId, int targetColumn = 0, int insertIndex = -1);
    void applyTemplate(const QString& templateId);
    const DashboardConfig& dashboardConfig() const { return m_config; }

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenSuspectLinks();
    void requestJumpToSprints();
    void requestSwitchModule(ModuleKind kind);
    void requestSelectProject(const QString& projectRelPath);
    void requestLocateArtifact(const QString& artifactId);
    void requestOpenInTraceability(const QString& artifactId);
    void requestOpenWikiPage(const QString& relMdPath);
    void requestShowGitStatus();
    void requestToggleWidgetCatalog(bool show, int targetColumn);
    void dirtyChanged(bool dirty);
    void activeTabChanged(int tabIndex);
    void dashboardStructureChanged();

private:
    void loadDashboardFromWorkspace();
    void rebuildTabBar();
    void rebuildActiveCanvas();
    void refreshActiveCanvasData();
    void updateToolbarState();
    void syncLayoutCombo();
    void setDirty(bool dirty);
    DashboardTab* activeTab();
    const DashboardTab* activeTab() const;
    QList<QPair<QString, QString>> tabTargetList() const;

    void onTabContextMenu(const QPoint& pos);
    void onRenameTab(int index);
    void onDuplicateTab(int index);
    void onDeleteTab(int index);
    void onExportTemplate();
    void onImportTemplate();
    void onMaximizeWidget(const QString& instanceId);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    bool m_includeSubprojects = true;
    GitStatusSummary m_gitStatus;

    DashboardConfig m_config;
    DashboardDataSnapshot m_lastSnapshot;
    bool m_isInherited = false;
    QString m_inheritedFromPath;
    bool m_editMode = false; // Clean View Mode by default; customization buttons shown only when Edit is clicked
    bool m_dirty = false;
    bool m_refreshPending = false;
    bool m_syncingTabs = false;
    bool m_syncingLayoutCombo = false;

    // Native Toolbar & Tab Strip
    QTabBar* m_tabBar = nullptr;
    QToolButton* m_btnAddTab = nullptr;
    QLabel* m_inheritedBadge = nullptr;
    QPushButton* m_btnCustomizeLocal = nullptr;
    QPushButton* m_btnEdit = nullptr;

    // Edit-mode-only controls (hidden in View Mode)
    QLabel* m_layoutLabel = nullptr;
    QComboBox* m_layoutCombo = nullptr;
    QToolButton* m_btnAddWidget = nullptr;
    QToolButton* m_btnTemplates = nullptr;
    QPushButton* m_btnSave = nullptr;
    QPushButton* m_btnDoneEdit = nullptr;

    QToolButton* m_btnRefresh = nullptr;

    // IBM ELM Column Canvas
    DashboardSplitCanvas* m_canvas = nullptr;
};

} // namespace plm
