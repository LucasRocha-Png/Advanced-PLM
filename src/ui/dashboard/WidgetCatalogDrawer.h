#pragma once

#include "ui/dashboard/DashboardWidgetRegistry.h"

#include <QDockWidget>
#include <QString>

class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;

namespace plm {

// Native dockable & floatable IBM ELM Widget Catalog (QDockWidget with WorkbenchDockTitleBar).
// Uses a compact TasksView-style QTableWidget with search, category filter, double-click,
// Add Selected button, and row Drag & Drop onto any Project Home column.
class WidgetCatalogDrawer : public QDockWidget {
    Q_OBJECT

public:
    explicit WidgetCatalogDrawer(QWidget* parent = nullptr);

    void setTargetColumnHint(int targetColumn);
    int targetColumnHint() const { return m_targetColumn; }
    QSize sizeHint() const override { return QSize(680, 240); }

signals:
    void addWidgetRequested(const QString& widgetTypeId, int targetColumn);

private:
    void rebuildTable();
    void addSelectedWidget();

    QLineEdit* m_searchEdit = nullptr;
    QPushButton* m_btnAddSelected = nullptr;
    QListWidget* m_categoryList = nullptr;
    QTableWidget* m_table = nullptr;
    int m_targetColumn = 0;
    int m_selectedCategory = -1; // -1 = All
};

} // namespace plm
