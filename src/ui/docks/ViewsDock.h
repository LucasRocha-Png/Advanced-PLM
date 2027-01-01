#pragma once

#include "ui/docks/ProjectExplorerDock.h"

#include <QDockWidget>
#include <QString>

class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;

class ViewsDock : public QDockWidget {
    Q_OBJECT

public:
    explicit ViewsDock(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setContext(const QString& projectPath, ModuleKind activeModule, bool includeSubprojects);
    void setActiveModule(ModuleKind activeModule);
    void refresh();

    ModuleKind currentModule() const { return m_activeModule; }
    QSize sizeHint() const override { return QSize(275, 260); }

signals:
    void moduleSelected(ModuleKind kind);

private:
    void syncSelection();

    WorkspaceService* m_ws = nullptr;
    QTreeWidget* m_tree = nullptr;
    QString m_projectPath;
    ModuleKind m_activeModule = ModuleKind::ProjectHome;
    bool m_includeSubs = true;
};

} // namespace plm
