#include "ui/docks/ProjectExplorerDock.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/docks/WorkbenchDockTitleBar.h"

#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace plm {

namespace {
constexpr int kRoleProjectPath = Qt::UserRole + 1;
constexpr int kRoleIsModule    = Qt::UserRole + 2;
constexpr int kRoleModuleKind  = Qt::UserRole + 3;
} // namespace

ProjectExplorerDock::ProjectExplorerDock(WorkspaceService* workspace, QWidget* parent)
    : QDockWidget(tr("Project Explorer"), parent),
      m_ws(workspace) {
    setObjectName(QStringLiteral("ProjectExplorerDock"));
    installWorkbenchDockTitleBar(this, Qt::LeftDockWidgetArea);
    setMinimumSize(160, 90);

    auto* container = new QWidget(this);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    m_searchEdit = new QLineEdit(container);
    m_searchEdit->setObjectName(QStringLiteral("ProjectExplorerSearchEdit"));
    m_searchEdit->setPlaceholderText(tr("Filter projects..."));
    m_searchEdit->setClearButtonEnabled(true);
    layout->addWidget(m_searchEdit);

    m_tree = new QTreeWidget(container);
    m_tree->setObjectName(QStringLiteral("ProjectExplorerTree"));
    m_tree->setHeaderLabels({tr("Projects")});
    m_tree->setHeaderHidden(true);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setIndentation(16);
    m_tree->setTextElideMode(Qt::ElideNone);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    layout->addWidget(m_tree);
    setWidget(container);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &ProjectExplorerDock::applySearchFilter);

    connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
        if (!item || item->data(0, kRoleIsModule).toBool()) return;
        m_expandedProjectPaths.insert(item->data(0, kRoleProjectPath).toString());
    });
    connect(m_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) {
        if (!item || item->data(0, kRoleIsModule).toBool()) return;
        m_expandedProjectPaths.remove(item->data(0, kRoleProjectPath).toString());
    });

    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString projPath = item->data(0, kRoleProjectPath).toString();
        m_currentProjectPath = projPath;
        if (item->data(0, kRoleIsModule).toBool()) {
            const auto kind = static_cast<ModuleKind>(item->data(0, kRoleModuleKind).toInt());
            m_currentModule = kind;
            emit moduleSelected(projPath, kind);
            return;
        }
        if (item->childCount() > 0) {
            item->setExpanded(true);
            m_expandedProjectPaths.insert(projPath);
        }
        emit projectSelected(projPath);
    });

    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = m_tree->itemAt(pos);
        const QString projPath = item ? item->data(0, kRoleProjectPath).toString() : m_currentProjectPath;
        QMenu menu(this);
        auto* actNewSub = menu.addAction(IconProvider::newSubproject(), tr("New Subproject..."));
        connect(actNewSub, &QAction::triggered, this, [this, projPath]() {
            emit requestNewSubproject(projPath);
        });
        if (!projPath.isEmpty()) {
            auto* actRename = menu.addAction(IconProvider::rename(), tr("Rename Subproject..."));
            connect(actRename, &QAction::triggered, this, [this, projPath]() {
                emit requestRenameSubproject(projPath);
            });
            auto* actDelete = menu.addAction(IconProvider::del(), tr("Delete Subproject..."));
            connect(actDelete, &QAction::triggered, this, [this, projPath]() {
                emit requestDeleteSubproject(projPath);
            });
        }
        menu.addSeparator();
        auto* actProps = menu.addAction(IconProvider::properties(), tr("Project Properties..."));
        connect(actProps, &QAction::triggered, this, [this, projPath]() {
            emit requestProjectProperties(projPath);
        });
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });
}

void ProjectExplorerDock::captureExpandedState() {
    if (!m_tree || m_tree->topLevelItemCount() == 0) return;
    m_expandedProjectPaths.clear();
    auto walk = [&](const auto& self, QTreeWidgetItem* item) -> void {
        if (!item || item->data(0, kRoleIsModule).toBool()) return;
        if (item->isExpanded()) {
            m_expandedProjectPaths.insert(item->data(0, kRoleProjectPath).toString());
        }
        for (int i = 0; i < item->childCount(); ++i) {
            self(self, item->child(i));
        }
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        walk(walk, m_tree->topLevelItem(i));
    }
}

void ProjectExplorerDock::restoreExpandedState() {
    if (!m_tree) return;
    auto walk = [&](const auto& self, QTreeWidgetItem* item) -> void {
        if (!item || item->data(0, kRoleIsModule).toBool()) return;
        const QString path = item->data(0, kRoleProjectPath).toString();
        item->setExpanded(m_expandedProjectPaths.contains(path));
        for (int i = 0; i < item->childCount(); ++i) {
            self(self, item->child(i));
        }
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        walk(walk, m_tree->topLevelItem(i));
    }
}

void ProjectExplorerDock::expandPathChain(const QString& projectRelPath) {
    QTreeWidgetItem* target = findProjectItem(projectRelPath);
    if (!target) return;
    for (QTreeWidgetItem* cur = target; cur != nullptr; cur = cur->parent()) {
        cur->setExpanded(true);
        m_expandedProjectPaths.insert(cur->data(0, kRoleProjectPath).toString());
    }
}

QTreeWidgetItem* ProjectExplorerDock::findProjectItem(const QString& projectRelPath) const {
    if (!m_tree) return nullptr;
    auto walk = [&](const auto& self, QTreeWidgetItem* item) -> QTreeWidgetItem* {
        if (!item || item->data(0, kRoleIsModule).toBool()) return nullptr;
        if (item->data(0, kRoleProjectPath).toString() == projectRelPath) return item;
        for (int i = 0; i < item->childCount(); ++i) {
            if (auto* found = self(self, item->child(i))) return found;
        }
        return nullptr;
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        if (auto* found = walk(walk, m_tree->topLevelItem(i))) return found;
    }
    return nullptr;
}

QTreeWidgetItem* ProjectExplorerDock::findModuleItem(const QString& projectRelPath, ModuleKind kind) const {
    QTreeWidgetItem* projItem = findProjectItem(projectRelPath);
    if (!projItem) return nullptr;
    for (int i = 0; i < projItem->childCount(); ++i) {
        QTreeWidgetItem* ch = projItem->child(i);
        if (ch->data(0, kRoleIsModule).toBool() &&
            static_cast<ModuleKind>(ch->data(0, kRoleModuleKind).toInt()) == kind) {
            return ch;
        }
    }
    return nullptr;
}

void ProjectExplorerDock::refresh() {
    if (!m_tree) return;
    const QString wsRoot = (m_ws && m_ws->isOpen()) ? m_ws->workspaceRoot() : QString();
    const bool sameWorkspace = !wsRoot.isEmpty() && wsRoot == m_lastWorkspaceRoot;
    if (sameWorkspace && m_tree->topLevelItemCount() > 0) {
        captureExpandedState();
    } else {
        m_expandedProjectPaths.clear();
        m_lastWorkspaceRoot = wsRoot;
    }

    const bool showViews = AppSettings::showViewsInProjectExplorer();
    m_tree->setHeaderLabels({showViews ? tr("Projects & Views") : tr("Projects")});
    if (m_searchEdit) {
        m_searchEdit->setPlaceholderText(showViews ? tr("Filter projects & views...") : tr("Filter projects..."));
    }

    m_tree->blockSignals(true);
    m_tree->clear();
    if (!m_ws || !m_ws->isOpen() || !m_ws->rootProject()) {
        m_tree->blockSignals(false);
        return;
    }
    populateNode(nullptr, *m_ws->rootProject());

    // Keep root + active path expanded by default while preserving user expansion states
    if (!sameWorkspace || m_expandedProjectPaths.isEmpty()) {
        m_expandedProjectPaths.insert(QString());
        if (!m_currentProjectPath.isEmpty()) {
            m_expandedProjectPaths.insert(m_currentProjectPath);
        }
    }
    restoreExpandedState();
    expandPathChain(m_currentProjectPath);

    QTreeWidgetItem* toSelect = showViews ? findModuleItem(m_currentProjectPath, m_currentModule) : nullptr;
    if (!toSelect) {
        toSelect = findProjectItem(m_currentProjectPath);
    }
    if (!toSelect && m_tree->topLevelItemCount() > 0) {
        toSelect = m_tree->topLevelItem(0);
    }
    if (toSelect) {
        m_tree->setCurrentItem(toSelect);
    }
    m_tree->blockSignals(false);

    if (m_searchEdit && !m_searchEdit->text().trimmed().isEmpty()) {
        applySearchFilter(m_searchEdit->text());
    }
}

void ProjectExplorerDock::applySearchFilter(const QString& query) {
    if (!m_tree) return;
    const QString q = query.trimmed();

    auto filterNode = [&](const auto& self, QTreeWidgetItem* item) -> bool {
        const bool selfMatches = q.isEmpty()
            || item->text(0).contains(q, Qt::CaseInsensitive)
            || item->data(0, kRoleProjectPath).toString().contains(q, Qt::CaseInsensitive);

        bool anyChildVisible = false;
        for (int i = 0; i < item->childCount(); ++i) {
            if (self(self, item->child(i))) {
                anyChildVisible = true;
            }
        }

        const bool visible = q.isEmpty() || selfMatches || anyChildVisible;
        item->setHidden(!visible);
        if (!q.isEmpty() && (anyChildVisible || selfMatches)) {
            item->setExpanded(true);
        }
        return visible;
    };

    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        filterNode(filterNode, m_tree->topLevelItem(i));
    }
    if (q.isEmpty()) {
        restoreExpandedState();
    }
}

void ProjectExplorerDock::selectProject(const QString& projectRelPath) {
    m_currentProjectPath = projectRelPath;
    if (!m_tree || m_tree->topLevelItemCount() == 0) return;
    m_tree->blockSignals(true);
    expandPathChain(projectRelPath);
    if (auto* item = findProjectItem(projectRelPath)) {
        m_tree->setCurrentItem(item);
    }
    m_tree->blockSignals(false);
}

void ProjectExplorerDock::selectProjectAndModule(const QString& projectRelPath, ModuleKind kind) {
    m_currentProjectPath = projectRelPath;
    m_currentModule = kind;
    if (!m_tree || m_tree->topLevelItemCount() == 0) return;
    m_tree->blockSignals(true);
    expandPathChain(projectRelPath);
    QTreeWidgetItem* target = AppSettings::showViewsInProjectExplorer()
        ? findModuleItem(projectRelPath, kind)
        : nullptr;
    if (!target) {
        target = findProjectItem(projectRelPath);
    }
    if (target) {
        m_tree->setCurrentItem(target);
    }
    m_tree->blockSignals(false);
}

void ProjectExplorerDock::populateModuleChildren(QTreeWidgetItem* projItem, const QString& projectRelPath,
                                                 int reqCount, int wikiCount, int tcCount,
                                                 int fmCount, int taskCount) {
    auto addMod = [&](ModuleKind kind, const QIcon& icon, const QString& label) {
        auto* modItem = new QTreeWidgetItem(projItem);
        modItem->setText(0, label);
        modItem->setIcon(0, icon);
        modItem->setData(0, kRoleProjectPath, projectRelPath);
        modItem->setData(0, kRoleIsModule, true);
        modItem->setData(0, kRoleModuleKind, static_cast<int>(kind));
    };

    const int msCount     = m_ws->collectMilestones(projectRelPath, true).size();
    const int sprintCount = m_ws->collectSprints(projectRelPath, true).size();
    const int blCount     = m_ws->repo().loadBaselines(projectRelPath).size();

    addMod(ModuleKind::ProjectHome,  IconProvider::projectHome(),  tr("Project Home"));
    addMod(ModuleKind::Requirements, IconProvider::requirements(), tr("Requirements (%1)").arg(reqCount));
    addMod(ModuleKind::Wiki,         IconProvider::wiki(),         tr("Wiki (%1)").arg(wikiCount));
    addMod(ModuleKind::Tests,        IconProvider::tests(),        tr("Tests (%1)").arg(tcCount));
    addMod(ModuleKind::Fmea,         IconProvider::fmea(),         tr("FMEA (%1)").arg(fmCount));
    addMod(ModuleKind::Traceability, IconProvider::traceability(), tr("Traceability"));
    addMod(ModuleKind::Tasks,        IconProvider::tasks(),        tr("Tasks (%1)").arg(taskCount));
    addMod(ModuleKind::Kanban,       IconProvider::kanban(),       tr("Kanban Board"));
    addMod(ModuleKind::Gantt,        IconProvider::gantt(),        tr("Gantt Timeline"));
    addMod(ModuleKind::Calendar,     IconProvider::calendar(),     tr("Calendar"));
    addMod(ModuleKind::Milestones,   IconProvider::milestones(),   tr("Milestones (%1)").arg(msCount));
    addMod(ModuleKind::Sprints,      IconProvider::sprint(),       tr("Sprints & Backlog (%1)").arg(sprintCount));
    addMod(ModuleKind::Lifecycle,    IconProvider::lifecycle(),    tr("Lifecycle & Gates"));
    addMod(ModuleKind::Baselines,    IconProvider::baselines(),    tr("Baselines (%1)").arg(blCount));
}

void ProjectExplorerDock::populateNode(QTreeWidgetItem* parentItem, const ProjectNode& node) {
    auto* projItem = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_tree);
    const QString rel = node.rawConfig.relativePath;

    // Clean display label driven by user settings; full details always kept in tooltip.
    QString label = node.rawConfig.name;
    if (AppSettings::projectExplorerShowPrefix() && !node.rawConfig.prefix.trimmed().isEmpty()) {
        label += QStringLiteral(" [%1]").arg(node.rawConfig.prefix.trimmed());
    }
    if (parentItem && AppSettings::projectExplorerShowInheritance()) {
        label += node.rawConfig.inherits ? QStringLiteral(" [inherits]") : QStringLiteral(" [custom]");
    }

    QString fullTipTitle = QStringLiteral("%1 [%2]").arg(node.rawConfig.name, node.rawConfig.prefix);
    if (parentItem) {
        fullTipTitle += node.rawConfig.inherits ? QStringLiteral(" · inherits") : QStringLiteral(" · custom");
    }

    const int reqCount  = m_ws->collectRequirements(rel, true).size();
    const int wikiCount = m_ws->repo().loadWikiPages(rel).size();
    const int tcCount   = m_ws->collectTestCases(rel, true).size();
    const int fmCount   = m_ws->collectFmeaItems(rel, true).size();
    const int taskCount = m_ws->collectWorkItems(rel, true).size();

    projItem->setText(0, label);
    projItem->setToolTip(0, tr("%1\nRequirements: %2 | Wiki: %3 | Tests: %4 | FMEA: %5 | Tasks: %6\nRight-click for project actions.")
                             .arg(fullTipTitle).arg(reqCount).arg(wikiCount).arg(tcCount).arg(fmCount).arg(taskCount));
    projItem->setIcon(0, parentItem ? IconProvider::subproject() : IconProvider::project());
    projItem->setData(0, kRoleProjectPath, rel);
    projItem->setData(0, kRoleIsModule, false);

    if (!parentItem) {
        QFont bold = projItem->font(0);
        bold.setBold(true);
        projItem->setFont(0, bold);
    }

    if (AppSettings::showViewsInProjectExplorer()) {
        populateModuleChildren(projItem, rel, reqCount, wikiCount, tcCount, fmCount, taskCount);
    }

    for (const auto& sub : node.subprojects) {
        populateNode(projItem, sub);
    }
}

} // namespace plm
