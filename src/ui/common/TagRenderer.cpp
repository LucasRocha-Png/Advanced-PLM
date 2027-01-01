#include "ui/common/TagRenderer.h"

#include <QEvent>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QToolButton>
#include <algorithm>

namespace plm {

SemanticTone TagRenderer::toneFor(const TagBadge& badge) {
    if (!badge.isAuto) return SemanticTone::NeutralGray;
    if (badge.id == QLatin1String("overdue") || badge.category == QLatin1String("danger")) {
        return SemanticTone::Crimson;
    }
    if (badge.id == QLatin1String("blocked") || badge.category == QLatin1String("blocked")) {
        return SemanticTone::Burgundy;
    }
    if (badge.id == QLatin1String("high_risk") || badge.category == QLatin1String("risk")) {
        return SemanticTone::Amber;
    }
    if (badge.id == QLatin1String("suspect_link") || badge.category == QLatin1String("suspect")) {
        return SemanticTone::Plum;
    }
    if (badge.id == QLatin1String("due_soon") || badge.category == QLatin1String("warning")) {
        return SemanticTone::Yellow;
    }
    if (badge.id == QLatin1String("untraced") || badge.category == QLatin1String("untraced")) {
        return SemanticTone::Teal;
    }
    if (badge.id == QLatin1String("unassigned")) {
        return SemanticTone::SteelBlue;
    }
    if (badge.id == QLatin1String("stale")) {
        return SemanticTone::Slate;
    }
    return SemanticTone::NeutralGray;
}

SemanticStyle TagRenderer::styleFor(const TagBadge& badge, const QPalette& pal) {
    return semanticStyle(toneFor(badge), pal);
}

SemanticStyle TagRenderer::overflowStyle(const QPalette& pal) {
    return semanticStyle(SemanticTone::NeutralGray, pal);
}

std::optional<QColor> TagRenderer::dominantAutoTagTextColor(const QList<TagBadge>& badges,
                                                            const QPalette& pal) {
    auto priorityFor = [](const TagBadge& b) -> int {
        if (!b.isAuto) return 999;
        if (b.id == QLatin1String("overdue") || b.category == QLatin1String("danger"))       return 1;
        if (b.id == QLatin1String("blocked") || b.category == QLatin1String("blocked"))      return 2;
        if (b.id == QLatin1String("high_risk") || b.category == QLatin1String("risk"))       return 3;
        if (b.id == QLatin1String("suspect_link") || b.category == QLatin1String("suspect")) return 4;
        if (b.id == QLatin1String("due_soon") || b.category == QLatin1String("warning"))     return 5;
        if (b.id == QLatin1String("untraced") || b.category == QLatin1String("untraced"))    return 6;
        if (b.id == QLatin1String("unassigned"))                                             return 7;
        if (b.id == QLatin1String("stale"))                                                  return 8;
        return 999;
    };

    const TagBadge* best = nullptr;
    int bestPrio = 999;
    for (const TagBadge& b : badges) {
        const int p = priorityFor(b);
        if (p < bestPrio) {
            bestPrio = p;
            best = &b;
        }
    }
    if (!best) return std::nullopt;
    return semanticTextColor(toneFor(*best), pal);
}

QFont TagRenderer::chipFont(const QFont& baseFont) {
    QFont f = baseFont;
    if (f.pointSizeF() > 7.5) {
        f.setPointSizeF(std::max(7.5, f.pointSizeF() - 0.5));
    }
    return f;
}

QString TagRenderer::buildTooltip(const QList<TagBadge>& badges) {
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

int TagRenderer::chipContentPadding(bool hasIcon, int extraRightWidth) {
    return (hasIcon ? kPadLeftIcon : kPadLeft)
         + kPadRight
         + (hasIcon ? (kIconSize + kIconGap) : 0)
         + std::max(0, extraRightWidth);
}

int TagRenderer::chipHeight(const QFont& baseFont, int maxHeight) {
    const QFontMetrics fm(chipFont(baseFont));
    const int natural = std::max(14, fm.height() + 3);
    if (maxHeight > 0) {
        return std::max(14, std::min(maxHeight, natural));
    }
    return natural;
}

int TagRenderer::chipWidth(const TagBadge& badge, const QFont& chipFnt, int extraRightWidth) {
    const QFontMetrics fm(chipFnt);
    return std::max(kMinChipWidth,
                    fm.horizontalAdvance(badge.label) + chipContentPadding(badge.isAuto, extraRightWidth));
}

int TagRenderer::overflowChipWidth(int hiddenCount, const QFont& chipFnt) {
    const QFontMetrics fm(chipFnt);
    const QString text = QStringLiteral("+%1").arg(hiddenCount);
    return std::max(kMinChipWidth, fm.horizontalAdvance(text) + chipContentPadding(false));
}

void TagRenderer::drawTagGlyph(QPainter* p,
                               const QRectF& iconRect,
                               const QColor& fill,
                               const QColor& stroke) {
    if (!p) return;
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

QPixmap TagRenderer::renderTagIconPixmap(const QColor& fill, const QColor& stroke, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    drawTagGlyph(&p, QRectF(0.5, 0.5, size - 1.0, size - 1.0), fill, stroke);
    return pm;
}

void TagRenderer::drawChip(QPainter* p,
                           const QRect& rect,
                           const QString& text,
                           const QFont& font,
                           const SemanticStyle& style,
                           bool hasTagIcon,
                           int extraRightPad) {
    if (!p || !rect.isValid() || rect.width() <= 2 || rect.height() <= 2) return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);

    // Crisp classic flat fill with 3D raised 1px bevel (light top/left, dark bottom/right)
    p->fillRect(rect, style.bg);

    p->setPen(style.bevelLight);
    p->drawLine(rect.left(), rect.top(), rect.right() - 1, rect.top());
    p->drawLine(rect.left(), rect.top(), rect.left(), rect.bottom() - 1);

    p->setPen(style.bevelDark);
    p->drawLine(rect.left(), rect.bottom(), rect.right(), rect.bottom());
    p->drawLine(rect.right(), rect.top(), rect.right(), rect.bottom());

    int textLeft = rect.left() + (hasTagIcon ? kPadLeftIcon : kPadLeft);
    if (hasTagIcon) {
        const qreal iconY = rect.top() + (rect.height() - kIconSize) / 2.0;
        drawTagGlyph(p, QRectF(textLeft, iconY, kIconSize, kIconSize), style.iconFill, style.iconStroke);
        textLeft += kIconSize + kIconGap;
    }

    p->setRenderHint(QPainter::TextAntialiasing, true);
    p->setFont(font);
    p->setPen(style.fg);
    const QRect textRect(textLeft,
                         rect.top(),
                         std::max(0, rect.right() - kPadRight - std::max(0, extraRightPad) - textLeft + 1),
                         rect.height());
    p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, text);

    p->restore();
}

void TagRenderer::drawBadge(QPainter* p,
                            const QRect& rect,
                            const TagBadge& badge,
                            const QFont& font,
                            const QPalette& pal,
                            const QString& textOverride,
                            int extraRightPad) {
    const QString& text = textOverride.isNull() ? badge.label : textOverride;
    drawChip(p, rect, text, font, styleFor(badge, pal), badge.isAuto, extraRightPad);
}

void TagRenderer::drawOverflowChip(QPainter* p,
                                   const QRect& rect,
                                   int hiddenCount,
                                   const QFont& font,
                                   const QPalette& pal) {
    drawChip(p, rect, QStringLiteral("+%1").arg(hiddenCount), font, overflowStyle(pal), false, 0);
}

TagRenderer::LayoutResult TagRenderer::layoutBadges(const QList<TagBadge>& badges,
                                                    const QRect& bounds,
                                                    const QFont& baseFont,
                                                    const LayoutOptions& opts) {
    LayoutResult result;
    if (badges.isEmpty()) return result;

    const int leftX = bounds.left() + opts.marginX;
    const int availRight = bounds.left() + bounds.width() - opts.marginX;
    const int availRowWidth = availRight - leftX;
    if (availRowWidth <= 0) {
        result.hiddenCount = static_cast<int>(badges.size());
        return result;
    }

    const QFont cFont = chipFont(baseFont);
    const QFontMetrics fm(cFont);
    const int chipH = chipHeight(baseFont, opts.maxRowHeight);

    const int startY = (opts.maxRows == 1 && opts.centerVertically && bounds.height() > 0)
        ? bounds.top() + (bounds.height() - chipH) / 2
        : bounds.top() + opts.marginY;

    const bool unlimitedRows = (opts.maxRows <= 0);
    int row = 0;
    int x = leftX;
    int y = startY;
    bool isRowFirst = true;

    for (int i = 0; i < badges.size(); ++i) {
        const TagBadge& b = badges.at(i);
        const int hPad = chipContentPadding(b.isAuto);
        const int w = chipWidth(b, cFont);

        if (!isRowFirst && (unlimitedRows || row + 1 < opts.maxRows) && (x + w > availRight)) {
            ++row;
            x = leftX;
            y += chipH + opts.vGap;
            isRowFirst = true;
        }

        const bool onLastRow = (!unlimitedRows && row == opts.maxRows - 1);
        if (onLastRow) {
            const int remainingAfter = static_cast<int>(badges.size()) - i - 1;
            const int reserveForOverflow = (remainingAfter > 0)
                ? (opts.hGap + overflowChipWidth(remainingAfter, cFont))
                : 0;

            if (x + w + reserveForOverflow > availRight) {
                if (isRowFirst) {
                    const int maxFirstW = std::max(0, availRight - x - reserveForOverflow);
                    if (maxFirstW >= 24) {
                        const QString elided = fm.elidedText(b.label, Qt::ElideRight, std::max(8, maxFirstW - hPad));
                        result.chips.append({QRect(x, y, maxFirstW, chipH), elided, b, false, 0});
                        x += maxFirstW + opts.hGap;
                        if (remainingAfter > 0 && x < availRight) {
                            const int ovW = std::min(availRight - x, overflowChipWidth(remainingAfter, cFont));
                            if (ovW >= 18) {
                                result.chips.append({
                                    QRect(x, y, ovW, chipH),
                                    QStringLiteral("+%1").arg(remainingAfter),
                                    TagBadge{},
                                    true,
                                    remainingAfter
                                });
                            }
                        }
                        result.hiddenCount = remainingAfter;
                        break;
                    }
                }

                const int hiddenCount = static_cast<int>(badges.size()) - i;
                const int ovW = std::min(availRight - x, overflowChipWidth(hiddenCount, cFont));
                if (ovW >= 16) {
                    result.chips.append({
                        QRect(x, y, ovW, chipH),
                        QStringLiteral("+%1").arg(hiddenCount),
                        TagBadge{},
                        true,
                        hiddenCount
                    });
                }
                result.hiddenCount = hiddenCount;
                break;
            }

            result.chips.append({QRect(x, y, w, chipH), b.label, b, false, 0});
            x += w + opts.hGap;
            isRowFirst = false;
        } else {
            if (isRowFirst && x + w > availRight) {
                const int clampedW = availRowWidth;
                const QString elided = fm.elidedText(b.label, Qt::ElideRight, std::max(8, clampedW - hPad));
                result.chips.append({QRect(x, y, clampedW, chipH), elided, b, false, 0});
                x += clampedW + opts.hGap;
                isRowFirst = false;
            } else {
                result.chips.append({QRect(x, y, w, chipH), b.label, b, false, 0});
                x += w + opts.hGap;
                isRowFirst = false;
            }
        }
    }

    if (!result.chips.isEmpty()) {
        int maxRight = leftX;
        int maxBottom = startY;
        for (const PlacedChip& chip : result.chips) {
            maxRight = std::max(maxRight, chip.rect.right() + 1);
            maxBottom = std::max(maxBottom, chip.rect.bottom() + 1);
        }
        result.totalWidth = (maxRight - leftX) + 2 * opts.marginX;
        result.totalHeight = (maxBottom - startY) + 2 * opts.marginY;
    }

    return result;
}

TagRenderer::LayoutResult TagRenderer::paintBadges(QPainter* painter,
                                                   const QList<TagBadge>& badges,
                                                   const QRect& bounds,
                                                   const QFont& baseFont,
                                                   const QPalette& pal,
                                                   const LayoutOptions& opts) {
    const LayoutResult layout = layoutBadges(badges, bounds, baseFont, opts);
    if (!painter || layout.chips.isEmpty()) return layout;

    const QFont cFont = chipFont(baseFont);
    for (const PlacedChip& chip : layout.chips) {
        if (chip.isOverflow) {
            drawOverflowChip(painter, chip.rect, chip.overflowCount, cFont, pal);
        } else {
            drawBadge(painter, chip.rect, chip.badge, cFont, pal, chip.text);
        }
    }
    return layout;
}

QSize TagRenderer::measureSingleRow(const QList<TagBadge>& badges,
                                    const QFont& baseFont,
                                    int marginX,
                                    int hGap) {
    if (badges.isEmpty()) return QSize(0, 0);
    const QFont cFont = chipFont(baseFont);
    const int pillH = chipHeight(baseFont);

    int totalW = 2 * marginX;
    for (int i = 0; i < badges.size(); ++i) {
        totalW += chipWidth(badges.at(i), cFont);
        if (i + 1 < badges.size()) totalW += hGap;
    }
    return QSize(totalW, pillH + 4);
}

// ---------------------------------------------------------------------------
// TagChipWidget
// ---------------------------------------------------------------------------

TagChipWidget::TagChipWidget(const TagBadge& badge, bool removable, QWidget* parent)
    : QWidget(parent),
      m_badge(badge),
      m_removable(removable) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    if (!m_badge.tooltip.isEmpty()) {
        setToolTip(m_badge.tooltip);
    }

    if (m_removable) {
        m_removeButton = new QToolButton(this);
        m_removeButton->setText(QStringLiteral("×"));
        m_removeButton->setAutoRaise(true);
        m_removeButton->setCursor(Qt::PointingHandCursor);
        m_removeButton->setFixedSize(kRemoveBtnSize, kRemoveBtnSize);
        m_removeButton->setToolTip(tr("Remove tag '%1'").arg(m_badge.label));
        connect(m_removeButton, &QToolButton::clicked, this, &TagChipWidget::removeRequested);
        updateButtonAppearance();
        updateButtonGeometry();
    }
}

QSize TagChipWidget::sizeHint() const {
    const QFont cFont = TagRenderer::chipFont(font());
    const int extraRight = m_removable ? kRemoveBtnExtraPad : 0;
    const int w = TagRenderer::chipWidth(m_badge, cFont, extraRight);
    const int h = std::max(TagRenderer::chipHeight(font()), m_removable ? (kRemoveBtnSize + 2) : 0);
    return QSize(w + 1, h + 1);
}

QSize TagChipWidget::minimumSizeHint() const {
    return sizeHint();
}

void TagChipWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    const QFont cFont = TagRenderer::chipFont(font());
    const int extraRight = m_removable ? kRemoveBtnExtraPad : 0;
    TagRenderer::drawBadge(&p,
                           rect().adjusted(0, 0, -1, -1),
                           m_badge,
                           cFont,
                           palette(),
                           QString(),
                           extraRight);
}

void TagChipWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateButtonGeometry();
}

void TagChipWidget::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) {
        updateButtonAppearance();
        updateButtonGeometry();
        updateGeometry();
        update();
    }
}

void TagChipWidget::updateButtonAppearance() {
    if (!m_removeButton) return;
    const SemanticStyle style = TagRenderer::styleFor(m_badge, palette());
    m_removeButton->setStyleSheet(QStringLiteral(
        "QToolButton { color: %1; border: none; background: transparent; padding: 0px; }"
        "QToolButton:hover { background-color: rgba(128, 128, 128, 55); }")
        .arg(style.fg.name()));
}

void TagChipWidget::updateButtonGeometry() {
    if (!m_removeButton) return;
    const QRect drawRect = rect().adjusted(0, 0, -1, -1);
    const int btnX = std::max(0, drawRect.right() - kRemoveBtnSize - 1);
    const int btnY = std::max(0, drawRect.top() + (drawRect.height() - kRemoveBtnSize) / 2);
    m_removeButton->move(btnX, btnY);
}

// ---------------------------------------------------------------------------
// TagBadgeStripWidget
// ---------------------------------------------------------------------------

TagBadgeStripWidget::TagBadgeStripWidget(QWidget* parent)
    : QWidget(parent) {
    m_opts.maxRows = 0;
    m_opts.marginX = 0;
    m_opts.marginY = 0;
    m_opts.hGap = TagRenderer::kDefaultGapX;
    m_opts.vGap = TagRenderer::kDefaultGapY;
    m_opts.centerVertically = false;

    QSizePolicy sp(QSizePolicy::Preferred, QSizePolicy::Preferred);
    sp.setHeightForWidth(true);
    setSizePolicy(sp);
}

TagBadgeStripWidget::TagBadgeStripWidget(const QList<TagBadge>& badges, QWidget* parent)
    : TagBadgeStripWidget(parent) {
    setBadges(badges);
}

void TagBadgeStripWidget::setBadges(const QList<TagBadge>& badges) {
    m_badges = badges;
    setToolTip(TagRenderer::buildTooltip(m_badges));
    updateGeometry();
    update();
}

void TagBadgeStripWidget::setLayoutOptions(const TagRenderer::LayoutOptions& opts) {
    m_opts = opts;
    updateGeometry();
    update();
}

int TagBadgeStripWidget::heightForWidth(int width) const {
    if (m_badges.isEmpty()) return 0;
    const int effW = std::max(width, 40);
    const auto layout = TagRenderer::layoutBadges(m_badges, QRect(0, 0, effW, 0), font(), m_opts);
    return layout.totalHeight;
}

QSize TagBadgeStripWidget::sizeHint() const {
    if (m_badges.isEmpty()) return QSize(0, 0);
    const QSize single = TagRenderer::measureSingleRow(m_badges, font(), m_opts.marginX, m_opts.hGap);
    const int refW = (width() > 20) ? width() : std::max(40, std::min(240, single.width()));
    return QSize(refW, heightForWidth(refW));
}

QSize TagBadgeStripWidget::minimumSizeHint() const {
    if (m_badges.isEmpty()) return QSize(0, 0);
    const QSize single = TagRenderer::measureSingleRow(m_badges, font(), m_opts.marginX, m_opts.hGap);
    const int minW = std::min(60, std::max(TagRenderer::kMinChipWidth, single.width()));
    const int minH = TagRenderer::chipHeight(font(), m_opts.maxRowHeight) + 2 * m_opts.marginY;
    return QSize(minW, minH);
}

void TagBadgeStripWidget::paintEvent(QPaintEvent* /*event*/) {
    if (m_badges.isEmpty()) return;
    QPainter p(this);
    TagRenderer::paintBadges(&p, m_badges, rect(), font(), palette(), m_opts);
}

void TagBadgeStripWidget::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) {
        updateGeometry();
        update();
    }
}

} // namespace plm
