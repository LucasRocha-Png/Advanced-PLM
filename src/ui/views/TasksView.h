#pragma once

#include "core/model/LifecycleArtifacts.h"
#include "core/model/WorkItem.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;
class ConfigurableColumnsHelper;
class CustomFilterBar;
class KanbanBoardWidget;

class TasksView : public QWidget {
    Q_OBJECT

public:
    explicit TasksView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void setIncludeSubprojects(bool include);
    void setGlobalScopeManaged(bool managed);
    void selectArtifact(const QString& id);
    int currentPageIndex() const;
    void setPage(int index);
    void showTreePage();
    void showKanbanPage();
    void refresh();
    void scheduleRefresh();

    // OutlineDock bridge APIs
    void clearOutlineFilter();
    void filterBySprintFromOutline(const QString& sprintName);
    void filterByEpicFromOutline(const QString& epicId);
    void promptNewWorkItemFromOutline();
    void promptNewChildWorkItemFromOutline(const QString& parentId);
    void deleteWorkItemFromOutline(const QString& itemId);

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenNewArtifactEditor(const QString& artifactId);

private:
    void setupTreeTab(QWidget* tab);
    void setupKanbanTab(QWidget* tab);

    void syncFilterFieldCombo();
    void updateToolbarState();
    void rebuildAllViews();
    void rebuildTreeView(const QList<WorkItem>& filtered);

    void promptNewWorkItem(const QString& defaultParentId = {},
                           const QString& defaultSprint = {},
                           const QString& defaultStatus = {},
                           const QString& defaultOwner = {},
                           const QString& defaultPriority = {},
                           const QString& defaultType = {});
    void deleteWorkItemById(const QString& id);
    void assignItemToSprint(const QString& id, const QString& sprintName);
    void changeItemStatus(const QString& id, const QString& status);
    void showItemContextMenu(const QString& id, const QPoint& globalPos);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    bool m_refreshPending = false;
    QList<WorkItem> m_items;
    QList<WorkItem> m_filteredItems;
    QList<Sprint> m_sprints;
    QList<Milestone> m_milestones;
    QString m_currentId;
    QString m_outlineSprintFilter;
    QString m_outlineEpicFilter;

    // Calm top bar
    CustomFilterBar* m_filterBar = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    QWidget* m_expandBar = nullptr;
    QPushButton* m_btnCols = nullptr;
    QStackedWidget* m_planPages = nullptr;
    ConfigurableColumnsHelper* m_colHelper = nullptr;

    // Tab 0: Work Breakdown Tree
    QTreeWidget* m_tree = nullptr;

    // Tab 1: Kanban
    KanbanBoardWidget* m_kanbanBoard = nullptr;
};

} // namespace plm
