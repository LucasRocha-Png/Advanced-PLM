#include "ui/common/TagPillDelegate.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/SortableItems.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QStyle>
#include <QTableWidgetItem>
#include <QTreeWidgetItem>
#include <algorithm>

namespace plm {
namespace {

QString buildBadgeTooltip(const QList<TagBadge>& badges) {
    if (badges.isEmpty()) return {};
    QStringList lines;
    lines.reserve(badges.size());
    for (const auto& b : badges) {
        if (!b.tooltip.isEmpty()) {
            lines.append(QStringLiteral("%1: %2").arg(b.label, b.tooltip));
        } else {
            lines.append(b.label);
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QFont pillFontFor(const QFont& base, bool /*isAuto*/) {
    QFont f = base;
    if (f.pointSizeF() > 7.5) {
        f.setPointSizeF(std::max(7.5, f.pointSizeF() - 0.5));
    }
    return f;
}

constexpr int kPadLeft = 5;
constexpr int kPadRight = 5;
constexpr int kIconSize = 9;
constexpr int kIconGap = 4;

int pillContentPadding(bool hasIcon) {
    return (hasIcon ? 4 : kPadLeft) + kPadRight + (hasIcon ? (kIconSize + kIconGap) : 0);
}

void drawTagGlyph(QPainter* p,
                  const QRectF& iconRect,
                  const QColor& fill,
                  const QColor& stroke) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);

    const qreal x = iconRect.left();
    const qreal y = iconRect.top();
    const qreal w = iconRect.width();
    const qreal h = iconRect.height();

    // Classic diagonal tag/label polygon pointing top-right
    QPainterPath path;
    path.moveTo(x + w * 0.52, y + h * 0.08);
    path.lineTo(x + w * 0.92, y + h * 0.08);
    path.lineTo(x + w * 0.92, y + h * 0.48);
    path.lineTo(x + w * 0.44, y + h * 0.94);
    path.lineTo(x + w * 0.06, y + h * 0.56);
    path.closeSubpath();

    p->fillPath(path, fill);
    p->setPen(QPen(stroke, 0.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path);

    // Tiny pinhole near top-right corner
    p->setPen(Qt::NoPen);
    p->setBrush(stroke);
    const qreal hole = std::max(1.4, w * 0.17);
    p->drawEllipse(QRectF(x + w * 0.72 - hole / 2.0, y + h * 0.28 - hole / 2.0, hole, hole));

    p->restore();
}

void drawBeveledChip(QPainter* p,
                     const QRect& rect,
                     const QString& text,
                     const QFont& font,
                     const QColor& bg,
                     const QColor& fg,
                     const QColor& bevelLight,
                     const QColor& bevelDark,
                     bool hasTagIcon = false,
                     const QColor& iconFill = QColor(),
                     const QColor& iconStroke = QColor()) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);

    // Crisp classic flat fill with 3D raised 1px bevel (light top/left, dark bottom/right)
    p->fillRect(rect, bg);

    p->setPen(bevelLight);
    p->drawLine(rect.left(), rect.top(), rect.right() - 1, rect.top());
    p->drawLine(rect.left(), rect.top(), rect.left(), rect.bottom() - 1);

    p->setPen(bevelDark);
    p->drawLine(rect.left(), rect.bottom(), rect.right(), rect.bottom());
    p->drawLine(rect.right(), rect.top(), rect.right(), rect.bottom());

    int textLeft = rect.left() + (hasTagIcon ? 4 : kPadLeft);
    if (hasTagIcon) {
        const qreal iconY = rect.top() + (rect.height() - kIconSize) / 2.0;
        drawTagGlyph(p, QRectF(textLeft, iconY, kIconSize, kIconSize), iconFill, iconStroke);
        textLeft += kIconSize + kIconGap;
    }

    p->setRenderHint(QPainter::TextAntialiasing, true);
    p->setFont(font);
    p->setPen(fg);
    const QRect textRect(textLeft, rect.top(), std::max(0, rect.right() - kPadRight - textLeft + 1), rect.height());
    p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, text);

    p->restore();
}

} // namespace

TagPillDelegate::TagPillDelegate(QObject* parent)
    : QStyledItemDelegate(parent) {}

static SemanticTone toneForTagBadge(const TagBadge& badge) {
    if (!badge.isAuto) return SemanticTone::NeutralGray;
    if (badge.category == QLatin1String("danger")
        || badge.category == QLatin1String("blocked")
        || badge.category == QLatin1String("risk")) {
        return SemanticTone::Crimson;
    }
    if (badge.category == QLatin1String("warning"))  return SemanticTone::Yellow;
    if (badge.category == QLatin1String("suspect"))  return SemanticTone::Plum;
    if (badge.category == QLatin1String("untraced")) return SemanticTone::Slate;
    return SemanticTone::NeutralGray;
}

QPair<QColor, QColor> TagPillDelegate::badgeColors(const TagBadge& badge, const QPalette& pal) {
    const SemanticStyle st = semanticStyle(toneForTagBadge(badge), pal);
    return qMakePair(st.bg, st.fg);
}

QPair<QColor, QColor> TagPillDelegate::badgeBevelColors(const TagBadge& badge, const QPalette& pal) {
    const SemanticStyle st = semanticStyle(toneForTagBadge(badge), pal);
    return qMakePair(st.bevelLight, st.bevelDark);
}

QColor TagPillDelegate::badgeBorderColor(const TagBadge& badge, const QPalette& pal) {
    return badgeBevelColors(badge, pal).second;
}

QPair<QColor, QColor> TagPillDelegate::badgeIconColors(const TagBadge& badge, const QPalette& pal) {
    const SemanticStyle st = semanticStyle(toneForTagBadge(badge), pal);
    return qMakePair(st.iconFill, st.iconStroke);
}

QPixmap TagPillDelegate::renderTagIconPixmap(const QColor& fill, const QColor& stroke, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    drawTagGlyph(&p, QRectF(0.5, 0.5, size - 1.0, size - 1.0), fill, stroke);
    return pm;
}

void TagPillDelegate::setBadges(QTreeWidgetItem* item, int col, const QList<TagBadge>& badges) {
    if (!item) return;
    const QString plain = AutoTagEngine::toPlainText(badges);
    item->setData(col, kTagBadgesRole, QVariant::fromValue(badges));
    item->setData(col, Qt::DisplayRole, plain);
    item->setData(col, Qt::ToolTipRole, buildBadgeTooltip(badges));
    item->setData(col, kSortKeyRole, plain);
}

void TagPillDelegate::setBadges(QTableWidgetItem* item, const QList<TagBadge>& badges) {
    if (!item) return;
    const QString plain = AutoTagEngine::toPlainText(badges);
    item->setData(kTagBadgesRole, QVariant::fromValue(badges));
    item->setData(Qt::DisplayRole, plain);
    item->setData(Qt::ToolTipRole, buildBadgeTooltip(badges));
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

    if (badges.isEmpty()) {
        painter->restore();
        return;
    }

    painter->setClipRect(opt.rect);

    const int marginX = 4;
    const int gap = 4;
    const int availRight = opt.rect.right() - marginX;
    int x = opt.rect.left() + marginX;

    const QFont regularFont = pillFontFor(opt.font, false);
    const QFont autoFont = pillFontFor(opt.font, true);
    const QFontMetrics rfm(regularFont);
    const QFontMetrics afm(autoFont);
    const int pillH = std::max(14, std::min(opt.rect.height() - 4, std::max(rfm.height(), afm.height()) + 3));
    const int pillY = opt.rect.top() + (opt.rect.height() - pillH) / 2;

    TagBadge overflowStyle;
    overflowStyle.isAuto = false;
    const auto ovColors = badgeColors(overflowStyle, opt.palette);
    const auto ovBevel = badgeBevelColors(overflowStyle, opt.palette);

    for (int i = 0; i < badges.size(); ++i) {
        const TagBadge& b = badges.at(i);
        const QFont& f = b.isAuto ? autoFont : regularFont;
        const QFontMetrics& fm = b.isAuto ? afm : rfm;
        const bool hasIcon = b.isAuto;
        const int hPad = pillContentPadding(hasIcon);
        const int pillW = std::max(20, fm.horizontalAdvance(b.label) + hPad);

        const int remainingAfter = static_cast<int>(badges.size()) - i - 1;
        int reserveForOverflow = 0;
        if (remainingAfter > 0) {
            const QString ovText = QStringLiteral("+%1").arg(remainingAfter);
            reserveForOverflow = gap + std::max(20, rfm.horizontalAdvance(ovText) + pillContentPadding(false));
        }

        if (x + pillW + reserveForOverflow > availRight) {
            if (i == 0) {
                const int maxFirstW = std::max(0, availRight - x - (remainingAfter > 0 ? reserveForOverflow : 0));
                if (maxFirstW >= 24) {
                    const QString elided = fm.elidedText(b.label, Qt::ElideRight, std::max(8, maxFirstW - hPad));
                    const auto colors = badgeColors(b, opt.palette);
                    const auto bevel = badgeBevelColors(b, opt.palette);
                    const auto iconColors = badgeIconColors(b, opt.palette);
                    drawBeveledChip(painter, QRect(x, pillY, maxFirstW, pillH), elided, f,
                                    colors.first, colors.second, bevel.first, bevel.second,
                                    hasIcon, iconColors.first, iconColors.second);
                    x += maxFirstW + gap;
                    if (remainingAfter > 0 && x < availRight) {
                        const QString ovText = QStringLiteral("+%1").arg(remainingAfter);
                        const int ovW = std::min(availRight - x, std::max(20, rfm.horizontalAdvance(ovText) + pillContentPadding(false)));
                        if (ovW >= 18) {
                            drawBeveledChip(painter, QRect(x, pillY, ovW, pillH), ovText, regularFont,
                                            ovColors.first, ovColors.second, ovBevel.first, ovBevel.second);
                        }
                    }
                    break;
                }
            }
            const int hiddenCount = static_cast<int>(badges.size()) - i;
            const QString ovText = QStringLiteral("+%1").arg(hiddenCount);
            const int ovW = std::min(availRight - x, std::max(20, rfm.horizontalAdvance(ovText) + pillContentPadding(false)));
            if (ovW >= 16) {
                drawBeveledChip(painter, QRect(x, pillY, ovW, pillH), ovText, regularFont,
                                ovColors.first, ovColors.second, ovBevel.first, ovBevel.second);
            }
            break;
        }

        const auto colors = badgeColors(b, opt.palette);
        const auto bevel = badgeBevelColors(b, opt.palette);
        const auto iconColors = badgeIconColors(b, opt.palette);
        drawBeveledChip(painter, QRect(x, pillY, pillW, pillH), b.label, f,
                        colors.first, colors.second, bevel.first, bevel.second,
                        hasIcon, iconColors.first, iconColors.second);
        x += pillW + gap;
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

    const QFont regularFont = pillFontFor(option.font, false);
    const QFont autoFont = pillFontFor(option.font, true);
    const QFontMetrics rfm(regularFont);
    const QFontMetrics afm(autoFont);
    const int pillH = std::max(rfm.height(), afm.height()) + 3;

    int totalW = 8; // left + right margin
    for (int i = 0; i < badges.size(); ++i) {
        const auto& b = badges.at(i);
        const QFontMetrics& fm = b.isAuto ? afm : rfm;
        totalW += std::max(20, fm.horizontalAdvance(b.label) + pillContentPadding(b.isAuto));
        if (i + 1 < badges.size()) totalW += 4;
    }

    return QSize(totalW, std::max(base.height(), pillH + 4));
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
