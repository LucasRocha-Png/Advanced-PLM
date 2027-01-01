#include "core/model/DashboardLayoutTree.h"

#include <QMap>
#include <QSet>
#include <QUuid>
#include <algorithm>

namespace plm {

QString DashboardLayoutTree::generateId(const QString& prefix) {
    const QString hex = QUuid::createUuid().toString(QUuid::Id128).left(8);
    return QStringLiteral("%1-%2").arg(prefix, hex);
}

void DashboardLayoutTree::normalizeTab(DashboardTab& tab) {
    const int maxCol = columnCountForLayout(tab.columnLayout) - 1;
    QSet<QString> usedIds;

    // Ensure unique non-empty IDs and valid column indices
    for (auto& w : tab.widgets) {
        if (w.instanceId.isEmpty() || usedIds.contains(w.instanceId)) {
            QString cand;
            do { cand = generateId(QStringLiteral("w")); } while (usedIds.contains(cand));
            w.instanceId = cand;
        }
        usedIds.insert(w.instanceId);
        if (w.column < kDashboardTopZoneColumn) {
            w.column = kDashboardTopZoneColumn;
        } else if (w.column > maxCol) {
            w.column = maxCol;
        }
    }

    // Group indices by column, sort stably by (order, original index), and reassign contiguous 0..k-1
    QMap<int, QList<int>> byCol;
    for (int i = 0; i < tab.widgets.size(); ++i) {
        byCol[tab.widgets[i].column].append(i);
    }
    for (auto it = byCol.begin(); it != byCol.end(); ++it) {
        auto& idxs = it.value();
        std::stable_sort(idxs.begin(), idxs.end(), [&](int a, int b) {
            return tab.widgets[a].order < tab.widgets[b].order;
        });
        for (int pos = 0; pos < idxs.size(); ++pos) {
            tab.widgets[idxs[pos]].order = pos;
        }
    }
}

QList<DashboardWidgetInstance> DashboardLayoutTree::widgetsInColumn(const DashboardTab& tab, int column) {
    QList<DashboardWidgetInstance> list;
    for (const auto& w : tab.widgets) {
        if (w.column == column) list.append(w);
    }
    std::stable_sort(list.begin(), list.end(), [](const DashboardWidgetInstance& a, const DashboardWidgetInstance& b) {
        return a.order < b.order;
    });
    return list;
}

void DashboardLayoutTree::insertWidget(DashboardTab& tab,
                                       DashboardWidgetInstance widget,
                                       int targetColumn,
                                       int insertIndex) {
    const int maxCol = columnCountForLayout(tab.columnLayout) - 1;
    const int col = std::clamp(targetColumn, kDashboardTopZoneColumn, maxCol);
    normalizeTab(tab);

    // Collect existing widget IDs in target column in order
    QList<DashboardWidgetInstance> existing = widgetsInColumn(tab, col);
    const int clampedPos = (insertIndex < 0 || insertIndex > existing.size())
        ? static_cast<int>(existing.size())
        : insertIndex;

    // Shift orders >= clampedPos in target column
    for (auto& w : tab.widgets) {
        if (w.column == col && w.order >= clampedPos) {
            w.order += 1;
        }
    }
    widget.column = col;
    widget.order = clampedPos;
    tab.widgets.append(std::move(widget));
    normalizeTab(tab);
}

bool DashboardLayoutTree::moveWidget(DashboardTab& tab,
                                     const QString& instanceId,
                                     int targetColumn,
                                     int insertIndex) {
    normalizeTab(tab);
    int foundIdx = -1;
    for (int i = 0; i < tab.widgets.size(); ++i) {
        if (tab.widgets[i].instanceId == instanceId) {
            foundIdx = i;
            break;
        }
    }
    if (foundIdx < 0) return false;

    const int maxCol = columnCountForLayout(tab.columnLayout) - 1;
    const int col = std::clamp(targetColumn, kDashboardTopZoneColumn, maxCol);
    const int oldCol = tab.widgets[foundIdx].column;
    const int oldOrder = tab.widgets[foundIdx].order;

    int adjIndex = insertIndex;
    if (oldCol == col && adjIndex > oldOrder) {
        adjIndex -= 1;
    }

    DashboardWidgetInstance moved = tab.widgets.takeAt(foundIdx);
    normalizeTab(tab);
    insertWidget(tab, std::move(moved), col, adjIndex);
    return true;
}

bool DashboardLayoutTree::removeWidget(DashboardTab& tab, const QString& instanceId) {
    for (int i = 0; i < tab.widgets.size(); ++i) {
        if (tab.widgets[i].instanceId == instanceId) {
            tab.widgets.removeAt(i);
            normalizeTab(tab);
            return true;
        }
    }
    return false;
}

void DashboardLayoutTree::setTabColumnLayout(DashboardTab& tab, TabColumnLayout layout) {
    tab.columnLayout = layout;
    normalizeTab(tab);
}

} // namespace plm
