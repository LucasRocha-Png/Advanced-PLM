#pragma once

#include <QDockWidget>
#include <QString>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;
struct ProjectNode;

enum class ModuleKind {
    Dashboard,
    Lifecycle,
    Tasks,
    Schedule,
    Requirements,
    Tests,
    Fmea,
    Traceability,
    Wiki
};

class ProjectExplorerDock : public QDockWidget {
    Q_OBJECT

public:
    explicit ProjectExplorerDock(WorkspaceService* workspace, QWidget* parent = nullptr);
    void refresh();
    void selectProject(const QString& projectRelPath);
    QString currentProjectRelPath() const { return m_currentProjectPath; }

signals:
    void projectSelected(const QString& projectRelPath);
    void requestNewSubproject(const QString& parentRelPath);

private:
    void populateNode(QTreeWidgetItem* parentItem, const ProjectNode& node);
    void applySearchFilter(const QString& query);

    WorkspaceService* m_ws = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QTreeWidget* m_tree = nullptr;
    QString m_currentProjectPath;
};

} // namespace plm
