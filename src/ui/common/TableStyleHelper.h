#pragma once

#include "ui/common/AppSettings.h"

#include <QHeaderView>
#include <QMap>
#include <QTableWidget>
#include <QTreeWidget>
#include <algorithm>

namespace plm {

// Enforces configured compact desktop row density (default 22px) and alternating row shading
// and hides the redundant numbered vertical row header across all QTableWidgets.
inline void styleCompactTable(QTableWidget* table) {
    if (!table) return;
    const int rowH = AppSettings::tableRowHeight();
    table->setAlternatingRowColors(AppSettings::alternatingRowColors());
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setMinimumSectionSize(std::min(20, rowH));
    table->verticalHeader()->setDefaultSectionSize(rowH);
}

// Configures all header columns as Interactive (never Stretch/ResizeToContents/Fixed on
// individual columns) while enabling stretchLastSection(true) so every table fills 100% of
// its container cleanly without fighting manual dragging or jumping in the opposite direction.
inline void configureInteractiveHeader(QHeaderView* header, int minSectionSize = 36) {
    if (!header) return;
    header->setMinimumSectionSize(minSectionSize);
    header->setSectionResizeMode(QHeaderView::Interactive);
    for (int c = 0; c < header->count(); ++c) {
        header->setSectionResizeMode(c, QHeaderView::Interactive);
    }
    header->setStretchLastSection(true);
}

// Computes sensible initial widths for an Interactive QTreeWidget:
// non-primary visible columns auto-fit (clamped) or use fixedHints, and primaryCol
// fills the remaining viewport width (at least minPrimaryWidth).
inline void fitInteractiveTreeColumns(QTreeWidget* tree,
                                      int primaryCol = 1,
                                      int minPrimaryWidth = 240,
                                      const QMap<int, int>& fixedHints = {},
                                      int maxAutoColWidth = 260) {
    if (!tree || !tree->header()) return;
    QHeaderView* hdr = tree->header();
    const int count = tree->columnCount();
    const int minW = std::max(32, hdr->minimumSectionSize());
    int usedWidth = 0;
    for (int c = 0; c < count; ++c) {
        if (tree->isColumnHidden(c) || c == primaryCol) continue;
        if (fixedHints.contains(c)) {
            const int w = std::max(minW, fixedHints.value(c));
            tree->setColumnWidth(c, w);
            usedWidth += w;
        } else {
            tree->resizeColumnToContents(c);
            const int w = std::clamp(tree->columnWidth(c) + 12, minW, maxAutoColWidth);
            tree->setColumnWidth(c, w);
            usedWidth += w;
        }
    }
    if (primaryCol >= 0 && primaryCol < count && !tree->isColumnHidden(primaryCol)) {
        const int vpW = tree->viewport() ? tree->viewport()->width() : 0;
        const int targetW = (vpW > 0)
            ? std::max(minPrimaryWidth, vpW - usedWidth - 8)
            : minPrimaryWidth;
        tree->setColumnWidth(primaryCol, targetW);
    }
}

// Computes sensible initial widths for an Interactive QTableWidget:
// non-primary visible columns auto-fit (clamped) or use fixedHints, and primaryCol
// fills the remaining viewport width (at least minPrimaryWidth).
inline void fitInteractiveTableColumns(QTableWidget* table,
                                       int primaryCol = 1,
                                       int minPrimaryWidth = 220,
                                       const QMap<int, int>& fixedHints = {},
                                       int maxAutoColWidth = 260) {
    if (!table || !table->horizontalHeader()) return;
    QHeaderView* hdr = table->horizontalHeader();
    const int count = table->columnCount();
    const int minW = std::max(32, hdr->minimumSectionSize());
    int usedWidth = 0;
    for (int c = 0; c < count; ++c) {
        if (table->isColumnHidden(c) || c == primaryCol) continue;
        if (fixedHints.contains(c)) {
            const int w = std::max(minW, fixedHints.value(c));
            table->setColumnWidth(c, w);
            usedWidth += w;
        } else {
            table->resizeColumnToContents(c);
            const int w = std::clamp(table->columnWidth(c) + 12, minW, maxAutoColWidth);
            table->setColumnWidth(c, w);
            usedWidth += w;
        }
    }
    if (primaryCol >= 0 && primaryCol < count && !table->isColumnHidden(primaryCol)) {
        const int vpW = table->viewport() ? table->viewport()->width() : 0;
        const int targetW = (vpW > 0)
            ? std::max(minPrimaryWidth, vpW - usedWidth - 8)
            : minPrimaryWidth;
        table->setColumnWidth(primaryCol, targetW);
    }
}

} // namespace plm
