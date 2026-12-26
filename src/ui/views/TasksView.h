#pragma once

#include "core/model/LifecycleArtifacts.h"
#include "core/model/WorkItem.h"

#include <QWidget>

class QCalendarWidget;
class QCheckBox;
class QComboBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;
class ConfigurableColumnsHelper;
class CustomFilterBar;

class TasksView : public QWidget {
    Q_OBJECT

public:
    explicit TasksView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void selectArtifact(const QString& id);
    void showSprintsTab();
    void refresh();

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenNewArtifactEditor(const QString& artifactId);

private:
    void setupSprintsTab(QWidget* tab);
    void setupTreeTab(QWidget* tab);
    void setupKanbanTab(QWidget* tab);

    void syncFilterFieldCombo();
    void rebuildAllViews();
    void rebuildSprintsView();
    void rebuildTreeView(const QList<WorkItem>& filtered);
    void rebuildKanbanView(const QList<WorkItem>& filtered);
    void loadKanbanVisibleColumns();
    void saveKanbanVisibleColumns() const;
    void showKanbanColumnsMenu(const QPoint& globalPos);

    void promptNewWorkItem(const QString& defaultParentId = {}, const QString& defaultSprint = {});
    void promptNewSprint();
    void editSelectedSprint();
    void deleteWorkItemById(const QString& id);
    void assignItemToSprint(const QString& id, const QString& sprintName);
    void changeItemStatus(const QString& id, const QString& status);
    void showItemContextMenu(const QString& id, const QPoint& globalPos);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QList<WorkItem> m_items;
    QList<WorkItem> m_filteredItems;
    QList<Sprint> m_sprints;
    QList<Milestone> m_milestones;
    QString m_currentId;

    // Calm top bar
    CustomFilterBar* m_filterBar = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    QTabWidget* m_planTabs = nullptr;
    ConfigurableColumnsHelper* m_colHelper = nullptr;

    // Tab 0: Sprints & Backlog
    QComboBox* m_activeSprintCombo = nullptr;
    QLabel* m_sprintInfoLabel = nullptr;
    QProgressBar* m_sprintCapBar = nullptr;
    QListWidget* m_backlogList = nullptr;
    QListWidget* m_sprintItemsList = nullptr;

    // Tab 1: Work Breakdown Tree
    QTreeWidget* m_tree = nullptr;

    // Tab 2: Kanban
    QWidget* m_kanbanContainer = nullptr;
    QStringList m_kanbanVisibleCols;
};

} // namespace plm
