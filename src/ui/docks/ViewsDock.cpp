#include "ui/docks/ViewsDock.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/docks/WorkbenchDockTitleBar.h"

#include <QHeaderView>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace plm {

namespace {
constexpr int kRoleModuleKind = Qt::UserRole + 1;
constexpr int kRoleIsCategory = Qt::UserRole + 2;
} // namespace

ViewsDock::ViewsDock(WorkspaceService* workspace, QWidget* parent)
    : QDockWidget(tr("Views"), parent),
      m_ws(workspace) {
    setObjectName(QStringLiteral("ViewsDock"));
    installWorkbenchDockTitleBar(this, Qt::LeftDockWidgetArea);
    setMinimumSize(160, 90);

    auto* container = new QWidget(this);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(0);

    m_tree = new QTreeWidget(container);
    m_tree->setObjectName(QStringLiteral("ViewsTree"));
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(false);
    m_tree->setIndentation(0);
    m_tree->setIconSize(QSize(16, 16));
    m_tree->setUniformRowHeights(true);
    m_tree->setTextElideMode(Qt::ElideRight);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree);
    setWidget(container);

    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item || item->data(0, kRoleIsCategory).toBool()) return;
        const auto kind = static_cast<ModuleKind>(item->data(0, kRoleModuleKind).toInt());
        m_activeModule = kind;
        syncSelection();
        emit moduleSelected(kind);
    });
}

void ViewsDock::setContext(const QString& projectPath, ModuleKind activeModule, bool includeSubprojects) {
    m_projectPath = projectPath;
    m_activeModule = activeModule;
    m_includeSubs = includeSubprojects;
    refresh();
}

void ViewsDock::setActiveModule(ModuleKind activeModule) {
    m_activeModule = activeModule;
    syncSelection();
}

void ViewsDock::refresh() {
    if (!m_tree) return;
    const QSignalBlocker blocker(m_tree);
    m_tree->clear();

    if (!m_ws || !m_ws->isOpen()) {
        return;
    }

    const int reqCount    = m_ws->collectRequirements(m_projectPath, m_includeSubs).size();
    const int wikiCount   = m_ws->repo().loadWikiPages(m_projectPath).size();
    const int tcCount     = m_ws->collectTestCases(m_projectPath, m_includeSubs).size();
    const int fmCount     = m_ws->collectFmeaItems(m_projectPath, m_includeSubs).size();
    const int taskCount   = m_ws->collectWorkItems(m_projectPath, m_includeSubs).size();
    const int msCount     = m_ws->collectMilestones(m_projectPath, m_includeSubs).size();
    const int sprintCount = m_ws->collectSprints(m_projectPath, m_includeSubs).size();
    const int blCount     = m_ws->repo().loadBaselines(m_projectPath).size();

    const bool grouped = AppSettings::viewsDockGroupByCategory();
    m_tree->setRootIsDecorated(grouped);
    m_tree->setIndentation(grouped ? 16 : 0);

    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());
    auto makeCategory = [&](const QString& title) -> QTreeWidgetItem* {
        if (!grouped) return nullptr;
        auto* cat = new QTreeWidgetItem(m_tree);
        cat->setText(0, title);
        cat->setFont(0, boldFont);
        cat->setFlags(Qt::ItemIsEnabled);
        cat->setData(0, kRoleIsCategory, true);
        cat->setExpanded(true);
        return cat;
    };

    auto addView = [&](QTreeWidgetItem* parentCat, ModuleKind kind, const QIcon& icon, const QString& text) {
        auto* item = parentCat ? new QTreeWidgetItem(parentCat) : new QTreeWidgetItem(m_tree);
        item->setText(0, text);
        item->setIcon(0, icon);
        item->setData(0, kRoleModuleKind, static_cast<int>(kind));
        item->setData(0, kRoleIsCategory, false);
    };

    // Overview
    auto* catOverview = makeCategory(tr("Overview"));
    addView(catOverview, ModuleKind::ProjectHome,  IconProvider::projectHome(),  tr("Project Home"));

    // Engineering
    auto* catEng = makeCategory(tr("Engineering"));
    addView(catEng, ModuleKind::Requirements, IconProvider::requirements(), tr("Requirements (%1)").arg(reqCount));
    addView(catEng, ModuleKind::Wiki,         IconProvider::wiki(),         tr("Wiki (%1)").arg(wikiCount));
    addView(catEng, ModuleKind::Tests,        IconProvider::tests(),        tr("Tests (%1)").arg(tcCount));
    addView(catEng, ModuleKind::Fmea,         IconProvider::fmea(),         tr("FMEA (%1)").arg(fmCount));
    addView(catEng, ModuleKind::Traceability, IconProvider::traceability(), tr("Traceability"));

    // Planning
    auto* catPlan = makeCategory(tr("Planning"));
    addView(catPlan, ModuleKind::Tasks,      IconProvider::tasks(),      tr("Tasks (%1)").arg(taskCount));
    addView(catPlan, ModuleKind::Kanban,     IconProvider::kanban(),     tr("Kanban Board"));
    addView(catPlan, ModuleKind::Gantt,      IconProvider::gantt(),      tr("Gantt Timeline"));
    addView(catPlan, ModuleKind::Calendar,   IconProvider::calendar(),   tr("Calendar"));
    addView(catPlan, ModuleKind::Milestones, IconProvider::milestones(), tr("Milestones (%1)").arg(msCount));
    addView(catPlan, ModuleKind::Sprints,    IconProvider::sprint(),     tr("Sprints & Backlog (%1)").arg(sprintCount));

    // Governance
    auto* catGov = makeCategory(tr("Governance"));
    addView(catGov, ModuleKind::Lifecycle, IconProvider::lifecycle(), tr("Lifecycle & Gates"));
    addView(catGov, ModuleKind::Baselines, IconProvider::baselines(), tr("Baselines (%1)").arg(blCount));

    syncSelection();
}

void ViewsDock::syncSelection() {
    if (!m_tree) return;
    const QSignalBlocker blocker(m_tree);
    const QFont regularFont = m_tree->font();
    const QFont boldFont = AppSettings::makeBoldFont(regularFont);
    const int targetKind = static_cast<int>(m_activeModule);
    QTreeWidgetItem* activeItem = nullptr;

    auto walk = [&](const auto& self, QTreeWidgetItem* item) -> void {
        if (!item) return;
        if (!item->data(0, kRoleIsCategory).toBool()) {
            const bool isCurrent = (item->data(0, kRoleModuleKind).toInt() == targetKind);
            item->setFont(0, isCurrent ? boldFont : regularFont);
            if (isCurrent) {
                activeItem = item;
            }
        }
        for (int i = 0; i < item->childCount(); ++i) {
            self(self, item->child(i));
        }
    };

    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        walk(walk, m_tree->topLevelItem(i));
    }
    if (activeItem) {
        m_tree->setCurrentItem(activeItem);
    }
}

} // namespace plm
