#pragma once

#include "core/model/DashboardConfig.h"

#include <QList>
#include <QString>

namespace plm {

// Pure IBM ELM column-zone layout operations (100% headless & unit-testable)
class DashboardLayoutTree {
public:
    static QString generateId(const QString& prefix);

    // Normalizes column indices to fit tab.columnLayout and re-numbers order 0..N-1 per zone/column.
    static void normalizeTab(DashboardTab& tab);

    // Returns widget instances in a given zone/column (-1 for top banner, 0..2 for columns) sorted by order.
    static QList<DashboardWidgetInstance> widgetsInColumn(const DashboardTab& tab, int column);

    // Inserts a new widget instance into (column, insertIndex) and re-normalizes ordering.
    static void insertWidget(DashboardTab& tab,
                             DashboardWidgetInstance widget,
                             int targetColumn,
                             int insertIndex = -1);

    // Moves an existing widget to (targetColumn, insertIndex) and re-normalizes ordering.
    static bool moveWidget(DashboardTab& tab,
                           const QString& instanceId,
                           int targetColumn,
                           int insertIndex);

    // Removes a widget instance from the tab and re-normalizes ordering.
    static bool removeWidget(DashboardTab& tab, const QString& instanceId);

    // Changes the tab's IBM ELM column layout and clamps widgets from removed columns cleanly.
    static void setTabColumnLayout(DashboardTab& tab, TabColumnLayout layout);
};

} // namespace plm
