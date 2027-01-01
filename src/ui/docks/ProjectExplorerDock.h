#pragma once

#include <QDockWidget>
#include <QSet>
#include <QString>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;
struct ProjectNode;

enum class ModuleKind {
    ProjectHome,
    Requirements,
    Wiki,
    Tests,
    Fmea,
    Traceability,
    Tasks,
    Kanban,
    Gantt,
    Calendar,
    Milestones,
    Sprints,
    Lifecycle,
    Baselines
};

class ProjectExplorerDock : public QDockWidget {
    Q_OBJECT

public:
    explicit ProjectExplorerDock(WorkspaceService* workspace, QWidget* parent = nullptr);
    void refresh();
    void selectProject(const QString& projectRelPath);
    void selectProjectAndModule(const QString& projectRelPath, ModuleKind kind);
    QString currentProjectRelPath() const { return m_currentProjectPath; }
    QSize sizeHint() const override { return QSize(275, 220); }

signals:
    void projectSelected(const QString& projectRelPath);
    void moduleSelected(const QString& projectRelPath, ModuleKind kind);
    void requestNewSubproject(const QString& parentRelPath);
    void requestRenameSubproject(const QString& projectRelPath);
    void requestDeleteSubproject(const QString& projectRelPath);
    void requestProjectProperties(const QString& projectRelPath);

private:
    void populateNode(QTreeWidgetItem* parentItem, const ProjectNode& node);
    void populateModuleChildren(QTreeWidgetItem* projItem, const QString& projectRelPath,
                                int reqCount, int wikiCount, int tcCount, int fmCount, int taskCount);
    void applySearchFilter(const QString& query);
    void captureExpandedState();
    void restoreExpandedState();
    void expandPathChain(const QString& projectRelPath);
    QTreeWidgetItem* findProjectItem(const QString& projectRelPath) const;
    QTreeWidgetItem* findModuleItem(const QString& projectRelPath, ModuleKind kind) const;

    WorkspaceService* m_ws = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QTreeWidget* m_tree = nullptr;
    QString m_currentProjectPath;
    ModuleKind m_currentModule = ModuleKind::ProjectHome;
    QString m_lastWorkspaceRoot;
    QSet<QString> m_expandedProjectPaths;
};

} // namespace plm
