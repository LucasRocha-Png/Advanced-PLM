#include "ui/dashboard/WidgetCatalogDrawer.h"
#include "ui/common/IconProvider.h"
#include "ui/common/LayoutPersistence.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/dashboard/DashboardWidgetFrame.h"
#include "ui/docks/WorkbenchDockTitleBar.h"

#include <QDrag>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

namespace plm {

namespace {

class DraggableCatalogTable : public QTableWidget {
public:
    explicit DraggableCatalogTable(QWidget* parent = nullptr)
        : QTableWidget(parent) {
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
    }

protected:
    void startDrag(Qt::DropActions) override {
        const int row = currentRow();
        if (row < 0) return;
        const QTableWidgetItem* it = item(row, 0);
        if (!it) return;
        const QString typeId = it->data(Qt::UserRole).toString();
        if (typeId.isEmpty()) return;

        auto* drag = new QDrag(this);
        auto* mime = new QMimeData();
        mime->setData(QString::fromLatin1(DashboardWidgetFrame::kMimeNewWidget), typeId.toUtf8());
        drag->setMimeData(mime);
        drag->exec(Qt::CopyAction);
    }
};

} // namespace

WidgetCatalogDrawer::WidgetCatalogDrawer(QWidget* parent)
    : QDockWidget(tr("Widget Catalog"), parent) {
    setObjectName(QStringLiteral("WidgetCatalogDock"));
    setAllowedAreas(Qt::AllDockWidgetAreas);
    installWorkbenchDockTitleBar(this, Qt::BottomDockWidgetArea);
    setMinimumSize(280, 160);

    auto* container = new QWidget(this);
    auto* outer = new QVBoxLayout(container);
    outer->setContentsMargins(4, 4, 4, 4);
    outer->setSpacing(4);

    // Compact filter & add strip (clean — title & close/float live in WorkbenchDockTitleBar)
    auto* bar = new QHBoxLayout();
    bar->setContentsMargins(0, 0, 0, 0);
    bar->setSpacing(6);

    m_searchEdit = new QLineEdit(container);
    m_searchEdit->setPlaceholderText(tr("Filter widgets..."));
    m_searchEdit->setClearButtonEnabled(true);
    bar->addWidget(m_searchEdit, 1);

    m_btnAddSelected = new QPushButton(IconProvider::add(), tr("Add Selected"), container);
    m_btnAddSelected->setFixedHeight(22);
    m_btnAddSelected->setEnabled(false);
    connect(m_btnAddSelected, &QPushButton::clicked, this, &WidgetCatalogDrawer::addSelectedWidget);
    bar->addWidget(m_btnAddSelected);
    outer->addLayout(bar);

    // Resizable splitter between Category list and TasksView-style compact table
    auto* splitter = new QSplitter(Qt::Horizontal, container);
    splitter->setChildrenCollapsible(true);

    m_categoryList = new QListWidget(splitter);
    m_categoryList->setMinimumWidth(110);
    m_categoryList->addItem(tr("All (%1)").arg(DashboardWidgetRegistry::allDescriptors().size()));
    m_categoryList->item(0)->setData(Qt::UserRole, -1);

    for (WidgetCategory cat : DashboardWidgetRegistry::allCategories()) {
        int cnt = 0;
        for (const auto& d : DashboardWidgetRegistry::allDescriptors()) {
            if (d.category == cat) ++cnt;
        }
        auto* item = new QListWidgetItem(
            QStringLiteral("%1 (%2)").arg(DashboardWidgetRegistry::categoryDisplayName(cat)).arg(cnt),
            m_categoryList);
        item->setData(Qt::UserRole, static_cast<int>(cat));
    }
    m_categoryList->setCurrentRow(0);
    splitter->addWidget(m_categoryList);

    m_table = new DraggableCatalogTable(splitter);
    m_table->setObjectName(QStringLiteral("WidgetCatalogTable"));
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({tr("Widget"), tr("Category"), tr("Description")});
    plm::styleCompactTable(m_table);
    m_table->setMinimumWidth(0);
    m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    splitter->addWidget(m_table);
    splitter->setSizes({175, 520});
    bindPersistentSplitter(splitter, QStringLiteral("widget_catalog"));

    outer->addWidget(splitter, 1);
    setWidget(container);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &WidgetCatalogDrawer::rebuildTable);
    connect(m_categoryList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (auto* it = m_categoryList->item(row)) {
            m_selectedCategory = it->data(Qt::UserRole).toInt();
        } else {
            m_selectedCategory = -1;
        }
        rebuildTable();
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
        m_btnAddSelected->setEnabled(m_table->currentRow() >= 0 &&
                                     m_table->item(m_table->currentRow(), 0) != nullptr &&
                                     !m_table->item(m_table->currentRow(), 0)->data(Qt::UserRole).toString().isEmpty());
    });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        addSelectedWidget();
    });

    rebuildTable();
}

void WidgetCatalogDrawer::setTargetColumnHint(int targetColumn) {
    m_targetColumn = targetColumn;
}

void WidgetCatalogDrawer::addSelectedWidget() {
    const int row = m_table->currentRow();
    if (row < 0) return;
    if (const auto* it = m_table->item(row, 0)) {
        const QString typeId = it->data(Qt::UserRole).toString();
        if (!typeId.isEmpty()) {
            emit addWidgetRequested(typeId, m_targetColumn);
        }
    }
}

void WidgetCatalogDrawer::rebuildTable() {
    const QString query = m_searchEdit ? m_searchEdit->text().trimmed().toLower() : QString();
    m_table->setSortingEnabled(false);
    m_table->clearSpans();
    m_table->setRowCount(0);

    int row = 0;
    for (const auto& desc : DashboardWidgetRegistry::allDescriptors()) {
        if (m_selectedCategory >= 0 && static_cast<int>(desc.category) != m_selectedCategory) {
            continue;
        }
        if (!query.isEmpty()) {
            const bool match = desc.displayName.toLower().contains(query) ||
                               desc.description.toLower().contains(query) ||
                               desc.typeId.toLower().contains(query) ||
                               DashboardWidgetRegistry::categoryDisplayName(desc.category).toLower().contains(query);
            if (!match) continue;
        }

        m_table->insertRow(row);
        auto* nameIt = new QTableWidgetItem(desc.iconFn ? desc.iconFn() : IconProvider::dashboard(),
                                            desc.displayName);
        nameIt->setData(Qt::UserRole, desc.typeId);
        nameIt->setToolTip(tr("Drag onto any column or double-click to add %1").arg(desc.displayName));
        m_table->setItem(row, 0, nameIt);

        auto* catIt = new QTableWidgetItem(DashboardWidgetRegistry::categoryDisplayName(desc.category));
        m_table->setItem(row, 1, catIt);

        auto* descIt = new QTableWidgetItem(desc.description);
        descIt->setToolTip(desc.description);
        m_table->setItem(row, 2, descIt);
        ++row;
    }

    if (row == 0) {
        m_table->setRowCount(1);
        auto* empty = new QTableWidgetItem(tr("No matching widgets found."));
        empty->setFlags(Qt::ItemIsEnabled);
        empty->setForeground(m_table->palette().color(QPalette::PlaceholderText));
        empty->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(0, 0, empty);
        m_table->setSpan(0, 0, 1, 3);
        m_btnAddSelected->setEnabled(false);
    } else {
        m_table->resizeColumnToContents(0);
        m_table->resizeColumnToContents(1);
        m_table->selectRow(0);
        m_btnAddSelected->setEnabled(true);
    }
}

} // namespace plm
