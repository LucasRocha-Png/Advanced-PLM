#pragma once

#include "ui/common/AppSettings.h"
#include "ui/common/TableStyleHelper.h"

#include <QHeaderView>
#include <QPainter>
#include <QPolygonF>
#include <QStyleOptionViewItem>
#include <QTreeWidget>
#include <algorithm>

namespace plm {

// Standardized QTreeWidget with crisp, pixel-connected parent-child branch lines
// across all hierarchical views (Requirements, Tasks, FMEA, Tests).
class ConnectedTreeWidget : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

    void setHierarchySettingsKey(const QString& key) {
        m_hierarchySettingsKey = key;
    }

    void applySettings() {
        setAlternatingRowColors(AppSettings::alternatingRowColors());
        if (columnCount() >= 2) {
            int treePos = 0;
            if (!m_hierarchySettingsKey.isEmpty()) {
                const QString col = AppSettings::store()
                                        .value(m_hierarchySettingsKey, QStringLiteral("title"))
                                        .toString();
                treePos = (col == QLatin1String("id")) ? 0 : 1;
            }
            setTreePosition(treePos);
            if (rootIsDecorated() && header() && header()->isSectionHidden(treePos)) {
                header()->setSectionHidden(treePos, false);
            }
        }
        doItemsLayout();
        viewport()->update();
    }

    void applySavedHierarchyColumn() {
        applySettings();
    }

    void expandToDepthLevel(int maxDepth) {
        expandTreeToDepthLevel(this, maxDepth);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        QTreeWidget::paintEvent(event);
        if (columnCount() > 1) {
            paintTreeViewGridlines(this, viewport());
        }
    }

    void drawBranches(QPainter* painter, const QRect& rect, const QModelIndex& index) const override {
        if (!index.isValid() || !model()) return;

        painter->save();
        QStyleOptionViewItem opt;
        initViewItemOption(&opt);
        opt.rect = rect;
        const bool selected = selectionModel() && selectionModel()->isSelected(index);
        if (selected) {
            painter->fillRect(rect, opt.palette.highlight());
        } else {
            QVariant bg = index.data(Qt::BackgroundRole);
            if (!bg.canConvert<QBrush>() || qvariant_cast<QBrush>(bg).style() == Qt::NoBrush) {
                bg = index.siblingAtColumn(0).data(Qt::BackgroundRole);
            }
            if (bg.canConvert<QBrush>() && qvariant_cast<QBrush>(bg).style() != Qt::NoBrush) {
                painter->fillRect(rect, qvariant_cast<QBrush>(bg));
            }
        }

        const int ind = std::max(14, indentation());
        QList<QModelIndex> chain;
        for (QModelIndex cur = index; cur.isValid(); cur = cur.parent()) {
            chain.prepend(cur);
        }
        const int depth = chain.size() - 1;
        const int midY = rect.center().y();

        auto xForLevel = [&](int lvl) {
            return rect.left() + lvl * ind + ind / 2;
        };
        auto hasNextSibling = [&](const QModelIndex& idx) {
            return idx.row() + 1 < model()->rowCount(idx.parent());
        };

        const bool hasKids = model()->hasChildren(index);
        const int selfX = xForLevel(depth);
        const QString lineStyle = AppSettings::branchLineStyle();

        if (lineStyle == QLatin1String("modern")) {
            // Subtle 1px vertical indent guides for active ancestor levels only (no endless barcode lines)
            if (depth >= 1) {
                QColor guideColor = selected
                    ? opt.palette.highlightedText().color()
                    : opt.palette.color(QPalette::Text);
                guideColor.setAlpha(selected ? 90 : 55);
                painter->setRenderHint(QPainter::Antialiasing, false);
                painter->setPen(QPen(guideColor, 1, Qt::SolidLine));
                for (int a = 0; a <= depth - 2; ++a) {
                    if (hasNextSibling(chain[a + 1])) {
                        const int ax = xForLevel(a);
                        painter->drawLine(ax, rect.top(), ax, rect.bottom());
                    }
                }
                const int px = xForLevel(depth - 1);
                painter->drawLine(px, rect.top(), px, hasNextSibling(index) ? rect.bottom() : midY);
            }

            // Crisp anti-aliased vector chevrons for parent nodes
            if (hasKids) {
                painter->setRenderHint(QPainter::Antialiasing, true);
                QColor chevronColor = selected
                    ? opt.palette.highlightedText().color()
                    : opt.palette.color(QPalette::Text);
                chevronColor.setAlpha(selected ? 255 : 190);
                painter->setPen(QPen(chevronColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter->setBrush(Qt::NoBrush);

                const qreal cx = selfX;
                const qreal cy = midY;
                QPolygonF chevron;
                if (isExpanded(index)) {
                    chevron << QPointF(cx - 3.5, cy - 2.0)
                            << QPointF(cx,       cy + 2.0)
                            << QPointF(cx + 3.5, cy - 2.0);
                } else {
                    chevron << QPointF(cx - 2.0, cy - 3.5)
                            << QPointF(cx + 2.0, cy)
                            << QPointF(cx - 2.0, cy + 3.5);
                }
                painter->drawPolyline(chevron);
            }
        } else {
            painter->setRenderHint(QPainter::Antialiasing, false);
            const bool dark = opt.palette.color(QPalette::Base).lightness() < 128;
            const QColor neutralLine = dark ? opt.palette.color(QPalette::Mid) : opt.palette.color(QPalette::Dark);
            const QColor lineColor = selected ? opt.palette.highlightedText().color() : neutralLine;
            const bool drawLines = (lineStyle != QLatin1String("none"));
            const Qt::PenStyle penStyle = (lineStyle == QLatin1String("solid")) ? Qt::SolidLine : Qt::DotLine;
            const QPen branchPen(lineColor, 1, penStyle);
            painter->setPen(branchPen);

            // 1. Ancestor continuation trunks
            if (drawLines) {
                for (int a = 0; a <= depth - 2; ++a) {
                    if (hasNextSibling(chain[a + 1])) {
                        const int ax = xForLevel(a);
                        painter->drawLine(ax, rect.top(), ax, rect.bottom());
                    }
                }
            }

            // 2. Direct parent-to-child elbow at parent's column xForLevel(depth - 1)
            if (drawLines && depth >= 1) {
                const int px = xForLevel(depth - 1);
                painter->drawLine(px, rect.top(), px, hasNextSibling(index) ? rect.bottom() : midY);
                const int armEndX = hasKids ? (selfX - 5) : (rect.right() - 2);
                if (armEndX > px) {
                    painter->drawLine(px, midY, armEndX, midY);
                }
            }

            // 3. Classic Win95 9x9 expand/collapse box + downward stem into children when expanded
            if (hasKids) {
                const QRect box(selfX - 4, midY - 4, 9, 9);
                painter->fillRect(box, opt.palette.base());
                const QColor boxBorder = dark ? opt.palette.color(QPalette::Mid) : opt.palette.color(QPalette::Dark);
                painter->setPen(QPen(boxBorder, 1, Qt::SolidLine));
                painter->drawRect(box.adjusted(0, 0, -1, -1));
                painter->setPen(QPen(opt.palette.color(QPalette::Text), 1, Qt::SolidLine));
                painter->drawLine(box.left() + 2, midY, box.right() - 2, midY);
                if (!isExpanded(index)) {
                    painter->drawLine(selfX, box.top() + 2, selfX, box.bottom() - 2);
                } else if (drawLines) {
                    painter->setPen(branchPen);
                    painter->drawLine(selfX, box.bottom() + 1, selfX, rect.bottom());
                }
            }
        }

        painter->restore();
    }

private:
    QString m_hierarchySettingsKey;
};

} // namespace plm
