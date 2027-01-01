#pragma once

#include "ui/common/AppSettings.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMap>
#include <QPainter>
#include <QPair>
#include <QPalette>
#include <QPointer>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <algorithm>

namespace plm {

// Hierarchy depth role stored on column 0:
// 0 = Top-level Module/Worksheet/Epic/RootSuite/Project/H1, 1 = L2, 2 = L3, 3 = L4, 4+ = deeper, -1 or unset = leaf
inline constexpr int kHierarchyLevelRole = Qt::UserRole + 120;

inline QColor lerpColor(const QColor& a, const QColor& b, qreal t) {
    const qreal clamped = std::clamp(t, 0.0, 1.0);
    return QColor(
        qRound(a.red()   * (1.0 - clamped) + b.red()   * clamped),
        qRound(a.green() * (1.0 - clamped) + b.green() * clamped),
        qRound(a.blue()  * (1.0 - clamped) + b.blue()  * clamped));
}

// Pure QPalette-native classic stepped shading (Win95 / Chicago95 / Qt light / Qt dark)
// across 5 distinct depth levels (0..4+), returning an invalid QColor when flat/disabled/leaf.
inline QColor hierarchyBandColor(const QPalette& pal, int level) {
    if (level < 0 || !AppSettings::hierarchyBandShading()) return {};
    const QString style = AppSettings::hierarchyBandStyle();
    if (style == QLatin1String("none")) return {};

    const QColor base = pal.color(QPalette::Base);
    const bool dark = base.lightness() < 128;

    QColor target;
    if (!dark) {
        QColor face = pal.color(QPalette::Window);
        if (face == base) {
            face = base.darker(122);
        }
        if (style == QLatin1String("classic_steel")) {
            target = lerpColor(face, pal.color(QPalette::Highlight), 0.22);
        } else {
            target = face;
        }
    } else {
        const QColor liftedBase(
            std::max(base.red(), 28),
            std::max(base.green(), 28),
            std::max(base.blue(), 28));
        const QColor elevated = liftedBase.lighter(155);
        if (style == QLatin1String("classic_steel")) {
            target = lerpColor(elevated, pal.color(QPalette::Highlight), 0.22);
        } else {
            target = elevated;
        }
    }

    qreal t = 0.06;
    switch (level) {
    case 0: t = 0.72; break;
    case 1: t = 0.44; break;
    case 2: t = 0.25; break;
    case 3: t = 0.13; break;
    default: t = 0.06; break;
    }
    return lerpColor(base, target, t);
}

inline void applyHierarchyRowStyle(QTreeWidgetItem* item,
                                   int colCount,
                                   int level,
                                   const QPalette& pal,
                                   const QFont& baseFont,
                                   bool bold = true,
                                   bool scaleHeight = true) {
    if (!item || colCount <= 0) return;
    item->setData(0, kHierarchyLevelRole, level);

    const QColor bandBg = hierarchyBandColor(pal, level);
    if (bandBg.isValid()) {
        const QBrush bgBrush(bandBg);
        for (int c = 0; c < colCount; ++c) {
            item->setBackground(c, bgBrush);
        }
    }

    if (scaleHeight && AppSettings::hierarchySteppedHeight() && level >= 0) {
        const int baseH = AppSettings::tableRowHeight();
        int extraH = 0;
        if (level == 0) extraH = 6;
        else if (level == 1) extraH = 4;
        else if (level == 2) extraH = 2;
        item->setSizeHint(0, QSize(0, baseH + extraH));
    }

    if (bold && level >= 0) {
        QFont f = AppSettings::makeBoldFont(baseFont);
        if (AppSettings::hierarchySteppedHeight() && f.pointSizeF() > 0.0) {
            if (level == 0) {
                f.setPointSizeF(f.pointSizeF() + 1.0);
            } else if (level == 1) {
                f.setPointSizeF(f.pointSizeF() + 0.5);
            }
        }
        if (level >= 4) {
            if (colCount > 1) {
                item->setFont(1, f);
            } else {
                item->setFont(0, f);
            }
        } else {
            item->setFont(0, f);
            if (colCount > 1) {
                item->setFont(1, f);
            }
        }
    }
}

inline void expandTreeToDepthLevel(QTreeWidget* tree, int maxDepth) {
    if (!tree) return;
    if (maxDepth < 0) {
        tree->expandAll();
        return;
    }
    if (maxDepth == 0) {
        tree->collapseAll();
        return;
    }
    auto recurse = [&](const auto& self, QTreeWidgetItem* item, int depth) -> void {
        if (!item) return;
        item->setExpanded(depth < maxDepth);
        for (int i = 0; i < item->childCount(); ++i) {
            self(self, item->child(i), depth + 1);
        }
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        recurse(recurse, tree->topLevelItem(i), 0);
    }
}

inline QWidget* createHierarchyExpandBar(QTreeWidget* tree,
                                         int levelCount,
                                         const QString& objectName,
                                         QWidget* parent = nullptr) {
    auto* bar = new QWidget(parent);
    if (!objectName.isEmpty()) bar->setObjectName(objectName);
    auto* lay = new QHBoxLayout(bar);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(1);

    const QPointer<QTreeWidget> safeTree(tree);
    auto addBtn = [&](const QString& label, const QString& tip, int maxDepth) {
        auto* btn = new QToolButton(bar);
        btn->setText(label);
        btn->setToolTip(tip);
        btn->setAutoRaise(true);
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        btn->setFixedHeight(24);
        const int w = std::max(24, QFontMetrics(btn->font()).horizontalAdvance(label) + 10);
        btn->setFixedWidth(w);
        QObject::connect(btn, &QToolButton::clicked, bar, [safeTree, maxDepth]() {
            if (safeTree) {
                expandTreeToDepthLevel(safeTree, maxDepth);
            }
        });
        lay->addWidget(btn);
    };

    const int clampedLevels = std::clamp(levelCount, 1, 5);
    for (int lvl = 1; lvl <= clampedLevels; ++lvl) {
        const QString label = QStringLiteral("L%1").arg(lvl);
        const QString tip = (lvl == 1)
            ? QObject::tr("Collapse to Level 1 (top-level groups only)")
            : QObject::tr("Expand hierarchy to Level %1").arg(lvl);
        addBtn(label, tip, lvl - 1);
    }
    addBtn(QObject::tr("All"), QObject::tr("Expand all hierarchy levels"), -1);
    return bar;
}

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
    const bool bevelHeaders = AppSettings::hierarchyBeveledHeaders();
    const bool bandShading = AppSettings::hierarchyBandShading()
        && (AppSettings::hierarchyBandStyle() != QLatin1String("none"));
    const bool unbrokenGroups = AppSettings::hierarchyUnbrokenGroupRows();
    if (!showRows && !showCols && !extendAlt && !bevelHeaders && !bandShading) return;

    QPainter p(vp);
    p.setRenderHint(QPainter::Antialiasing, false);

    const int vpW = vp->width();
    const int vpH = vp->height();
    int lastRowBottom = 0;
    int visibleRowCount = 0;
    int stepH = std::max(18, AppSettings::tableRowHeight());

    struct VisibleTreeRow {
        int top = 0;
        int bottom = 0;
        int hierLevel = -1;
    };
    QList<VisibleTreeRow> visibleRows;
    QModelIndex idx = view->indexAt(QPoint(0, 0));
    while (idx.isValid()) {
        const QRect r = view->visualRect(idx);
        if (r.top() > vpH) break;
        if (r.height() >= 16) stepH = r.height();
        const QVariant lvlVar = idx.siblingAtColumn(0).data(kHierarchyLevelRole);
        const int hierLevel = lvlVar.isValid() ? lvlVar.toInt() : -1;
        visibleRows.append({r.top(), r.bottom(), hierLevel});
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

    const QPalette pal = view->palette();
    p.setPen(tableGridlineColor(pal));

    if (showCols) {
        const int colEndY = extendGrid ? (vpH - 1) : std::min(vpH - 1, std::max(0, lastRowBottom - 1));
        if (colEndY > 0) {
            // Skip vertical column separators across group/heading bands when unbroken group rows is enabled
            QList<QPair<int, int>> colLineSpans;
            int spanStart = -1;
            int spanEnd = -1;
            for (const auto& row : visibleRows) {
                const bool isBand = unbrokenGroups && (row.hierLevel >= 0);
                const int rTop = std::max(0, row.top);
                const int rBot = std::min(vpH - 1, row.bottom);
                if (!isBand && rBot >= rTop) {
                    if (spanStart < 0) {
                        spanStart = rTop;
                        spanEnd = rBot;
                    } else if (rTop <= spanEnd + 1) {
                        spanEnd = std::max(spanEnd, rBot);
                    } else {
                        colLineSpans.append({spanStart, spanEnd});
                        spanStart = rTop;
                        spanEnd = rBot;
                    }
                } else if (spanStart >= 0) {
                    colLineSpans.append({spanStart, spanEnd});
                    spanStart = -1;
                }
            }
            if (extendGrid && lastRowBottom <= colEndY) {
                if (spanStart < 0) {
                    spanStart = lastRowBottom;
                    spanEnd = colEndY;
                } else if (lastRowBottom <= spanEnd + 1) {
                    spanEnd = std::max(spanEnd, colEndY);
                } else {
                    colLineSpans.append({spanStart, spanEnd});
                    spanStart = lastRowBottom;
                    spanEnd = colEndY;
                }
            }
            if (spanStart >= 0) {
                colLineSpans.append({spanStart, spanEnd});
            }

            if (QHeaderView* hh = view->header()) {
                for (int vis = 0; vis < hh->count(); ++vis) {
                    const int logical = hh->logicalIndex(vis);
                    if (logical < 0 || hh->isSectionHidden(logical)) continue;
                    const int x = hh->sectionViewportPosition(logical) + hh->sectionSize(logical) - 1;
                    if (x >= 0 && x < vpW) {
                        for (const auto& span : colLineSpans) {
                            p.drawLine(x, span.first, x, span.second);
                        }
                    }
                }
            }
        }
    }

    if (showRows) {
        for (const auto& row : visibleRows) {
            if (row.bottom >= 0 && row.bottom < vpH) {
                p.drawLine(0, row.bottom, vpW - 1, row.bottom);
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

    // Structural hierarchy borders (painted independently of Excel row/column gridline settings)
    const bool dark = pal.color(QPalette::Base).lightness() < 128;
    if (bevelHeaders) {
        QColor bevelLight = pal.color(QPalette::Light);
        if (dark) bevelLight.setAlpha(60);
        const QColor bevelDark = pal.color(QPalette::Dark);
        for (const auto& row : visibleRows) {
            if (row.hierLevel != 0) continue;
            if (row.top > 0 && row.top < vpH) {
                p.setPen(bevelDark);
                p.drawLine(0, row.top, vpW - 1, row.top);
                if (row.top + 1 < row.bottom && row.top + 1 < vpH) {
                    p.setPen(bevelLight);
                    p.drawLine(0, row.top + 1, vpW - 1, row.top + 1);
                }
            } else if (row.top >= 0 && row.top < row.bottom && row.top < vpH) {
                p.setPen(bevelLight);
                p.drawLine(0, row.top, vpW - 1, row.top);
            }
            if (row.bottom >= 0 && row.bottom < vpH) {
                p.setPen(bevelDark);
                p.drawLine(0, row.bottom, vpW - 1, row.bottom);
            }
        }
    }

    if (bandShading || bevelHeaders) {
        for (const auto& row : visibleRows) {
            if (row.hierLevel < 1 || row.bottom < 0 || row.bottom >= vpH) continue;
            QColor sep = dark ? pal.color(QPalette::Light) : pal.color(QPalette::Dark);
            int alpha = 38;
            if (row.hierLevel == 1)      alpha = dark ? 95 : 145;
            else if (row.hierLevel == 2) alpha = dark ? 65 : 95;
            else if (row.hierLevel == 3) alpha = dark ? 42 : 60;
            else                         alpha = dark ? 28 : 38;
            sep.setAlpha(alpha);
            p.setPen(sep);
            p.drawLine(0, row.bottom, vpW - 1, row.bottom);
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
        const bool isTree = qobject_cast<QTreeView*>(m_view.data()) != nullptr;
        const bool treeStructBorders = isTree && (AppSettings::hierarchyBeveledHeaders() || AppSettings::hierarchyBandShading());
        if (!showRows && !showCols && !extendAlt && !treeStructBorders) {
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
    if (table->property("plm_has_wrapped_cols").toBool()) {
        table->verticalHeader()->setMinimumSectionSize(rowH);
        table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table->resizeRowsToContents();
    } else {
        table->verticalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        table->verticalHeader()->setMinimumSectionSize(std::min(20, rowH));
        table->verticalHeader()->setDefaultSectionSize(rowH);
    }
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
