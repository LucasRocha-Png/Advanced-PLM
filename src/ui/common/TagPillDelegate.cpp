#include "ui/common/TagPillDelegate.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TagRenderer.h"

#include <QApplication>
#include <QPainter>
#include <QSet>
#include <QStyle>
#include <QTableWidgetItem>
#include <QTreeWidgetItem>
#include <algorithm>

namespace plm {

TagPillDelegate::TagPillDelegate(QObject* parent)
    : QStyledItemDelegate(parent) {}

QPair<QColor, QColor> TagPillDelegate::badgeColors(const TagBadge& badge, const QPalette& pal) {
    const SemanticStyle st = TagRenderer::styleFor(badge, pal);
    return qMakePair(st.bg, st.fg);
}

QPair<QColor, QColor> TagPillDelegate::badgeBevelColors(const TagBadge& badge, const QPalette& pal) {
    const SemanticStyle st = TagRenderer::styleFor(badge, pal);
    return qMakePair(st.bevelLight, st.bevelDark);
}

QColor TagPillDelegate::badgeBorderColor(const TagBadge& badge, const QPalette& pal) {
    return TagRenderer::styleFor(badge, pal).bevelDark;
}

QPair<QColor, QColor> TagPillDelegate::badgeIconColors(const TagBadge& badge, const QPalette& pal) {
    const SemanticStyle st = TagRenderer::styleFor(badge, pal);
    return qMakePair(st.iconFill, st.iconStroke);
}

QPixmap TagPillDelegate::renderTagIconPixmap(const QColor& fill, const QColor& stroke, int size) {
    return TagRenderer::renderTagIconPixmap(fill, stroke, size);
}

void TagPillDelegate::setBadges(QTreeWidgetItem* item, int col, const QList<TagBadge>& badges) {
    if (!item) return;
    const QString plain = AutoTagEngine::toPlainText(badges);
    item->setData(col, kTagBadgesRole, QVariant::fromValue(badges));
    item->setData(col, Qt::DisplayRole, plain);
    item->setData(col, Qt::ToolTipRole, TagRenderer::buildTooltip(badges));
    item->setData(col, kSortKeyRole, plain);
}

void TagPillDelegate::setBadges(QTableWidgetItem* item, const QList<TagBadge>& badges) {
    if (!item) return;
    const QString plain = AutoTagEngine::toPlainText(badges);
    item->setData(kTagBadgesRole, QVariant::fromValue(badges));
    item->setData(Qt::DisplayRole, plain);
    item->setData(Qt::ToolTipRole, TagRenderer::buildTooltip(badges));
    item->setData(kSortKeyRole, plain);
}

void TagPillDelegate::setBadges(QTableWidgetItem* item, int /*col*/, const QList<TagBadge>& badges) {
    setBadges(item, badges);
}

void TagPillDelegate::paint(QPainter* painter,
                            const QStyleOptionViewItem& option,
                            const QModelIndex& index) const {
    const QVariant rawBadges = index.data(kTagBadgesRole);
    if (!rawBadges.isValid()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const auto badges = rawBadges.value<QList<TagBadge>>();

    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    opt.text.clear();
    opt.icon = QIcon();

    const QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();

    painter->save();
    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, opt.widget);

    if (!badges.isEmpty()) {
        painter->setClipRect(opt.rect);
        TagRenderer::LayoutOptions opts;
        opts.maxRows = 1;
        opts.marginX = 4;
        opts.marginY = 0;
        opts.hGap = TagRenderer::kDefaultGapX;
        opts.maxRowHeight = std::max(14, opt.rect.height() - 4);
        opts.centerVertically = true;
        TagRenderer::paintBadges(painter, badges, opt.rect, opt.font, opt.palette, opts);
    }

    painter->restore();
}

QSize TagPillDelegate::sizeHint(const QStyleOptionViewItem& option,
                                const QModelIndex& index) const {
    QSize base = QStyledItemDelegate::sizeHint(option, index);
    const QVariant rawBadges = index.data(kTagBadgesRole);
    if (!rawBadges.isValid()) return base;

    const auto badges = rawBadges.value<QList<TagBadge>>();
    if (badges.isEmpty()) return base;

    const QSize measured = TagRenderer::measureSingleRow(badges, option.font);
    return QSize(measured.width(), std::max(base.height(), measured.height()));
}

QStringList TagPillDelegate::combinedTagSuggestions(const AutoTagConfig& cfg,
                                                    const QStringList& manualTags) {
    QStringList out = AutoTagEngine::allAutoTagLabels(cfg);
    QSet<QString> seen;
    seen.reserve(out.size() + manualTags.size());
    for (const QString& s : out) {
        seen.insert(s.toLower());
    }
    for (const QString& raw : manualTags) {
        const QString t = raw.trimmed();
        if (t.isEmpty()) continue;
        const QString key = t.toLower();
        if (seen.contains(key)) continue;
        seen.insert(key);
        out.append(t);
    }
    return out;
}

} // namespace plm
