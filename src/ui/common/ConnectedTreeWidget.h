#pragma once

#include "ui/common/AppSettings.h"
#include "ui/common/TableStyleHelper.h"

#include <QHeaderView>
#include <QPainter>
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
                                        .value(m_hierarchySettingsKey, QStringLiteral("id"))
                                        .toString();
                treePos = (col == QLatin1String("title")) ? 1 : 0;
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
        if (selectionModel() && selectionModel()->isSelected(index)) {
            painter->fillRect(rect, opt.palette.highlight());
        } else {
            const QVariant bg = index.data(Qt::BackgroundRole);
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

        const bool selected = selectionModel() && selectionModel()->isSelected(index);
        const QColor lineColor = selected ? opt.palette.highlightedText().color() : QColor(145, 152, 162);
        const QString lineStyle = AppSettings::branchLineStyle();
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

        const bool hasKids = model()->hasChildren(index);
        const int selfX = xForLevel(depth);

        // 2. Direct parent-to-child elbow at parent's column xForLevel(depth - 1)
        if (drawLines && depth >= 1) {
            const int px = xForLevel(depth - 1);
            painter->drawLine(px, rect.top(), px, hasNextSibling(index) ? rect.bottom() : midY);
            const int armEndX = hasKids ? (selfX - 5) : (rect.right() - 2);
            if (armEndX > px) {
                painter->drawLine(px, midY, armEndX, midY);
            }
        }

        // 3. Own expand/collapse box + downward stem into children when expanded
        if (hasKids) {
            const QRect box(selfX - 4, midY - 4, 9, 9);
            painter->fillRect(box, opt.palette.base());
            painter->setPen(QPen(selected ? opt.palette.highlightedText().color() : QColor(115, 125, 138), 1));
            painter->drawRect(box.adjusted(0, 0, -1, -1));
            painter->drawLine(box.left() + 2, midY, box.right() - 2, midY);
            if (!isExpanded(index)) {
                painter->drawLine(selfX, box.top() + 2, selfX, box.bottom() - 2);
            } else if (drawLines) {
                painter->setPen(branchPen);
                painter->drawLine(selfX, box.bottom() + 1, selfX, rect.bottom());
            }
        }

        painter->restore();
    }

private:
    QString m_hierarchySettingsKey;
};

} // namespace plm
