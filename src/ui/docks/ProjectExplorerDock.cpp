#include "ui/docks/ProjectExplorerDock.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/IconProvider.h"

#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace plm {

namespace {
constexpr int kRoleProjectPath = Qt::UserRole + 1;
} // namespace

ProjectExplorerDock::ProjectExplorerDock(WorkspaceService* workspace, QWidget* parent)
    : QDockWidget(tr("Projects"), parent),
      m_ws(workspace) {
    setObjectName(QStringLiteral("ProjectExplorerDock"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    setMinimumWidth(250);

    auto* container = new QWidget(this);
    container->setMinimumWidth(240);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    m_searchEdit = new QLineEdit(container);
    m_searchEdit->setPlaceholderText(tr("Search projects..."));
    m_searchEdit->setClearButtonEnabled(true);
    layout->addWidget(m_searchEdit);

    m_tree = new QTreeWidget(container);
    m_tree->setHeaderLabels({tr("Projects & Subprojects")});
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

    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString projPath = item->data(0, kRoleProjectPath).toString();
        m_currentProjectPath = projPath;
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
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });
}

void ProjectExplorerDock::refresh() {
    m_tree->blockSignals(true);
    m_tree->clear();
    if (!m_ws || !m_ws->isOpen() || !m_ws->rootProject()) {
        m_tree->blockSignals(false);
        return;
    }
    populateNode(nullptr, *m_ws->rootProject());
    m_tree->expandAll();

    // Highlight current project in tree
    auto selectPath = [&](const auto& self, QTreeWidgetItem* p) -> bool {
        if (p->data(0, kRoleProjectPath).toString() == m_currentProjectPath) {
            m_tree->setCurrentItem(p);
            return true;
        }
        for (int i = 0; i < p->childCount(); ++i) {
            if (self(self, p->child(i))) return true;
        }
        return false;
    };
    if (m_tree->topLevelItemCount() > 0) {
        if (!selectPath(selectPath, m_tree->topLevelItem(0))) {
            m_tree->setCurrentItem(m_tree->topLevelItem(0));
        }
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
        bool anyChildVisible = false;
        for (int i = 0; i < item->childCount(); ++i) {
            if (self(self, item->child(i))) {
                anyChildVisible = true;
            }
        }
        const bool selfMatches = q.isEmpty()
            || item->text(0).contains(q, Qt::CaseInsensitive)
            || item->data(0, kRoleProjectPath).toString().contains(q, Qt::CaseInsensitive);
        const bool visible = selfMatches || anyChildVisible;
        item->setHidden(!visible);
        if (anyChildVisible && !q.isEmpty()) {
            item->setExpanded(true);
        }
        return visible;
    };

    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        filterNode(filterNode, m_tree->topLevelItem(i));
    }
}

void ProjectExplorerDock::selectProject(const QString& projectRelPath) {
    m_currentProjectPath = projectRelPath;
    if (!m_tree || m_tree->topLevelItemCount() == 0) return;
    m_tree->blockSignals(true);
    auto findAndSelect = [&](const auto& self, QTreeWidgetItem* p) -> bool {
        if (p->data(0, kRoleProjectPath).toString() == projectRelPath) {
            m_tree->setCurrentItem(p);
            return true;
        }
        for (int i = 0; i < p->childCount(); ++i) {
            if (self(self, p->child(i))) return true;
        }
        return false;
    };
    findAndSelect(findAndSelect, m_tree->topLevelItem(0));
    m_tree->blockSignals(false);
}

void ProjectExplorerDock::populateNode(QTreeWidgetItem* parentItem, const ProjectNode& node) {
    auto* projItem = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_tree);
    const QString rel = node.rawConfig.relativePath;
    const QString label = QStringLiteral("%1 [%2]").arg(node.rawConfig.name, node.rawConfig.prefix);

    const int reqCount  = m_ws->collectRequirements(rel, true).size();
    const int taskCount = m_ws->collectWorkItems(rel, true).size();
    const int tcCount   = m_ws->collectTestCases(rel, true).size();
    const int fmCount   = m_ws->collectFmeaItems(rel, true).size();

    projItem->setText(0, label);
    projItem->setToolTip(0, tr("%1\nRequirements: %2 | Work Items: %3 | Test Cases: %4 | FMEA: %5\nRight-click to add a subproject.")
                             .arg(label).arg(reqCount).arg(taskCount).arg(tcCount).arg(fmCount));
    projItem->setIcon(0, parentItem ? IconProvider::subproject() : IconProvider::project());
    projItem->setData(0, kRoleProjectPath, rel);

    if (!parentItem) {
        QFont bold = projItem->font(0);
        bold.setBold(true);
        projItem->setFont(0, bold);
    }

    for (const auto& sub : node.subprojects) {
        populateNode(projItem, sub);
    }
}

} // namespace plm
