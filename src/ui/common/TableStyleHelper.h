#pragma once

#include "ui/common/AppSettings.h"

#include <QCoreApplication>
#include <QEvent>
#include <QHeaderView>
#include <QMap>
#include <QPainter>
#include <QPointer>
#include <QTableWidget>
#include <QTreeWidget>
#include <algorithm>

namespace plm {

inline QColor tableGridlineColor(const QPalette& pal) {
    const bool dark = pal.color(QPalette::Base).lightness() < 128;
    return dark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 34);
}

inline void paintTableViewGridlines(QTableView* view, QWidget* vp) {
    if (!view || !vp) return;
    const bool showRows = AppSettings::showTableRowGridlines();
    const bool showCols = AppSettings::showTableColumnGridlines();
    const bool extendGrid = AppSettings::extendTableGridToViewport();
    const bool extendAlt = AppSettings::extendTableAltRowsToViewport() && AppSettings::alternatingRowColors();
    if (!showRows && !showCols && !extendAlt) return;

    QPainter p(vp);
    p.setRenderHint(QPainter::Antialiasing, false);

    const int vpW = vp->width();
    const int vpH = vp->height();
    int lastRowBottom = 0;
    int visibleRowCount = 0;
    int stepH = std::max(18, AppSettings::tableRowHeight());

    if (QHeaderView* vh = view->verticalHeader()) {
        if (vh->defaultSectionSize() >= 16) {
            stepH = vh->defaultSectionSize();
        }
        for (int vis = 0; vis < vh->count(); ++vis) {
            const int logical = vh->logicalIndex(vis);
            if (logical < 0 || vh->isSectionHidden(logical)) continue;
            const int y = vh->sectionViewportPosition(logical) + vh->sectionSize(logical) - 1;
            if (y >= lastRowBottom) lastRowBottom = y + 1;
            ++visibleRowCount;
        }
    }

    // 1. Continue alternating row shading into empty area below last row
    if (extendAlt && lastRowBottom < vpH) {
        const QColor altBg = view->palette().color(QPalette::AlternateBase);
        int rowIdx = visibleRowCount;
        for (int y = lastRowBottom; y < vpH; y += stepH, ++rowIdx) {
            if ((rowIdx & 1) == 1) {
                p.fillRect(QRect(0, y, vpW, std::min(stepH, vpH - y)), altBg);
            }
        }
    }

    p.setPen(tableGridlineColor(view->palette()));

    // 2. Vertical column separators
    if (showCols) {
        const int colEndY = extendGrid ? (vpH - 1) : std::min(vpH - 1, std::max(0, lastRowBottom - 1));
        if (colEndY > 0) {
            if (QHeaderView* hh = view->horizontalHeader()) {
                for (int vis = 0; vis < hh->count(); ++vis) {
                    const int logical = hh->logicalIndex(vis);
                    if (logical < 0 || hh->isSectionHidden(logical)) continue;
                    const int x = hh->sectionViewportPosition(logical) + hh->sectionSize(logical) - 1;
                    if (x >= 0 && x < vpW) {
                        p.drawLine(x, 0, x, colEndY);
                    }
                }
            }
        }
    }

    // 3. Horizontal row separators (existing rows + optional continuation into empty area)
    if (showRows) {
        if (QHeaderView* vh = view->verticalHeader()) {
            for (int vis = 0; vis < vh->count(); ++vis) {
                const int logical = vh->logicalIndex(vis);
                if (logical < 0 || vh->isSectionHidden(logical)) continue;
                const int y = vh->sectionViewportPosition(logical) + vh->sectionSize(logical) - 1;
                if (y >= 0 && y < vpH) {
                    p.drawLine(0, y, vpW - 1, y);
                }
            }
        }
        if (extendGrid && lastRowBottom < vpH) {
            for (int y = lastRowBottom + stepH - 1; y < vpH; y += stepH) {
                if (y >= 0) {
                    p.drawLine(0, y, vpW - 1, y);
                }
            }
        }
    }
}

inline void paintTreeViewGridlines(QTreeView* view, QWidget* vp) {
    if (!view || !vp) return;
    const bool showRows = AppSettings::showTableRowGridlines();
    const bool showCols = AppSettings::showTableColumnGridlines();
    const bool extendGrid = AppSettings::extendTableGridToViewport();
    const bool extendAlt = AppSettings::extendTableAltRowsToViewport() && AppSettings::alternatingRowColors();
    if (!showRows && !showCols && !extendAlt) return;

    QPainter p(vp);
    p.setRenderHint(QPainter::Antialiasing, false);

    const int vpW = vp->width();
    const int vpH = vp->height();
    int lastRowBottom = 0;
    int visibleRowCount = 0;
    int stepH = std::max(18, AppSettings::tableRowHeight());

    QList<int> rowBottoms;
    QModelIndex idx = view->indexAt(QPoint(0, 0));
    while (idx.isValid()) {
        const QRect r = view->visualRect(idx);
        if (r.top() > vpH) break;
        if (r.height() >= 16) stepH = r.height();
        rowBottoms.append(r.bottom());
        if (r.bottom() + 1 > lastRowBottom) lastRowBottom = r.bottom() + 1;
        ++visibleRowCount;
        idx = view->indexBelow(idx);
    }

    // Determine exact parity of the next virtual row so alternating shading stays seamless
    int totalRowsBeforeEmpty = visibleRowCount;
    if (extendAlt && lastRowBottom < vpH && view->model()) {
        // Count rows from top of model down to first visible row if scrolled
        QModelIndex firstVis = view->indexAt(QPoint(0, 0));
        int offset = 0;
        if (firstVis.isValid()) {
            QModelIndex cur = view->indexAbove(firstVis);
            while (cur.isValid() && offset < 10000) {
                ++offset;
                cur = view->indexAbove(cur);
            }
        }
        totalRowsBeforeEmpty = offset + visibleRowCount;

        const QColor altBg = view->palette().color(QPalette::AlternateBase);
        int rowIdx = totalRowsBeforeEmpty;
        for (int y = lastRowBottom; y < vpH; y += stepH, ++rowIdx) {
            if ((rowIdx & 1) == 1) {
                p.fillRect(QRect(0, y, vpW, std::min(stepH, vpH - y)), altBg);
            }
        }
    }

    p.setPen(tableGridlineColor(view->palette()));

    if (showCols) {
        const int colEndY = extendGrid ? (vpH - 1) : std::min(vpH - 1, std::max(0, lastRowBottom - 1));
        if (colEndY > 0) {
            if (QHeaderView* hh = view->header()) {
                for (int vis = 0; vis < hh->count(); ++vis) {
                    const int logical = hh->logicalIndex(vis);
                    if (logical < 0 || hh->isSectionHidden(logical)) continue;
                    const int x = hh->sectionViewportPosition(logical) + hh->sectionSize(logical) - 1;
                    if (x >= 0 && x < vpW) {
                        p.drawLine(x, 0, x, colEndY);
                    }
                }
            }
        }
    }

    if (showRows) {
        for (int y : rowBottoms) {
            if (y >= 0 && y < vpH) {
                p.drawLine(0, y, vpW - 1, y);
            }
        }
        if (extendGrid && lastRowBottom < vpH) {
            for (int y = lastRowBottom + stepH - 1; y < vpH; y += stepH) {
                if (y >= 0) {
                    p.drawLine(0, y, vpW - 1, y);
                }
            }
        }
    }
}

class TableGridlineOverlayFilter : public QObject {
public:
    explicit TableGridlineOverlayFilter(QAbstractItemView* view)
        : QObject(view), m_view(view) {}

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() != QEvent::Paint || m_inPaint || !m_view) {
            return false;
        }
        auto* vp = qobject_cast<QWidget*>(watched);
        if (!vp || vp != m_view->viewport()) {
            return false;
        }
        const bool showRows = AppSettings::showTableRowGridlines();
        const bool showCols = AppSettings::showTableColumnGridlines();
        const bool extendAlt = AppSettings::extendTableAltRowsToViewport() && AppSettings::alternatingRowColors();
        if (!showRows && !showCols && !extendAlt) {
            return false;
        }

        m_inPaint = true;
        QCoreApplication::sendEvent(vp, event);
        m_inPaint = false;

        if (auto* tv = qobject_cast<QTableView*>(m_view.data())) {
            paintTableViewGridlines(tv, vp);
        } else if (auto* trv = qobject_cast<QTreeView*>(m_view.data())) {
            paintTreeViewGridlines(trv, vp);
        }
        return true;
    }

private:
    QPointer<QAbstractItemView> m_view;
    bool m_inPaint = false;
};

inline void ensureGridlineOverlay(QAbstractItemView* view) {
    if (!view || !view->viewport()) return;
    if (!view->property("plm_gridline_filter_installed").toBool()) {
        view->setProperty("plm_gridline_filter_installed", true);
        view->viewport()->installEventFilter(new TableGridlineOverlayFilter(view));
    }
    view->viewport()->update();
}

// Enforces configured compact desktop row density (default 22px), alternating row shading,
// independent horizontal/vertical gridlines, and hides the redundant numbered vertical header.
inline void styleCompactTable(QTableWidget* table) {
    if (!table) return;
    const int rowH = AppSettings::tableRowHeight();
    table->setAlternatingRowColors(AppSettings::alternatingRowColors());
    table->setShowGrid(false);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setMinimumSectionSize(std::min(20, rowH));
    table->verticalHeader()->setDefaultSectionSize(rowH);
    ensureGridlineOverlay(table);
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
