#include "ui/common/TraceabilityGraphWidget.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"

#include <QApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPair>
#include <QPolygonF>
#include <QQueue>
#include <QShowEvent>
#include <QStyleOptionGraphicsItem>
#include <QVector>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace plm {

namespace {

// Exact integer card geometry so edges and text baselines land on integer pixels
constexpr int kNodeW = 224;
constexpr int kNodeH = 56;
constexpr int kHalfNodeW = kNodeW / 2; // 112
constexpr int kHalfNodeH = kNodeH / 2; // 28
constexpr int kAccentBarW = 4;

constexpr qreal kColGap = 116.0;
constexpr qreal kColSpacing = static_cast<qreal>(kNodeW) + kColGap; // 340
constexpr qreal kCardGapY = 12.0;
constexpr qreal kCardPitchY = static_cast<qreal>(kNodeH) + kCardGapY; // 68
constexpr qreal kClusterGapY = 44.0;
constexpr qreal kHeaderOffsetY = 22.0;
constexpr qreal kOrphanGapY = 64.0;
constexpr qreal kOrphanGapX = 24.0;
constexpr qreal kMinScale = 0.15;
constexpr qreal kMaxScale = 3.0;

QFont makeGraphFont(int deltaPt, bool bold = false) {
    QFont f = QApplication::font();
    const int rawPt = f.pointSize();
    const int basePt = std::max(9, rawPt > 0 ? rawPt : 9);
    const int pt = std::max(8, basePt + deltaPt);
    if (bold) {
        f = AppSettings::makeBoldFont(f);
    } else {
        f.setStyleName(QString());
        f.setBold(false);
    }
    f.setPointSize(pt);
    f.setStyleStrategy(static_cast<QFont::StyleStrategy>(QFont::PreferAntialias | QFont::PreferQuality));
    f.setHintingPreference(QFont::PreferNoHinting); // Smooth vector outlines at every zoom level in QGraphicsView
    return f;
}

QColor accentColorForType(ArtifactType type) {
    switch (type) {
    case ArtifactType::Requirement:
    case ArtifactType::RequirementSpec:
        return QColor(QStringLiteral("#2563EB")); // blue
    case ArtifactType::WorkItem:
        return QColor(QStringLiteral("#0D9488")); // teal
    case ArtifactType::TestCase:
    case ArtifactType::TestSuite:
    case ArtifactType::TestPlan:
    case ArtifactType::TestExecution:
        return QColor(QStringLiteral("#16A34A")); // green
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaAnalysis:
        return QColor(QStringLiteral("#EA580C")); // orange
    case ArtifactType::WikiPage:
        return QColor(QStringLiteral("#7C3AED")); // purple
    case ArtifactType::Milestone:
    case ArtifactType::Baseline:
        return QColor(QStringLiteral("#64748B")); // slate
    }
    return QColor(QStringLiteral("#64748B"));
}

int globalLayerForType(ArtifactType type) {
    switch (type) {
    case ArtifactType::RequirementSpec:
    case ArtifactType::Requirement:
        return 0;
    case ArtifactType::WorkItem:
        return 1;
    case ArtifactType::TestSuite:
    case ArtifactType::TestCase:
    case ArtifactType::TestPlan:
    case ArtifactType::TestExecution:
        return 2;
    case ArtifactType::FmeaAnalysis:
    case ArtifactType::FmeaItem:
        return 3;
    case ArtifactType::WikiPage:
    case ArtifactType::Milestone:
    case ArtifactType::Baseline:
        return 4;
    }
    return 4;
}

QString layerDisplayName(int layer) {
    switch (layer) {
    case 0: return QObject::tr("Requirements");
    case 1: return QObject::tr("Plans & Tasks");
    case 2: return QObject::tr("Tests");
    case 3: return QObject::tr("FMEA");
    case 4: return QObject::tr("Wiki & Milestones");
    default: return QObject::tr("Other");
    }
}

QString fallbackProjectLabel(const QString& projectPath) {
    const QString trimmed = projectPath.trimmed();
    if (trimmed.isEmpty()) {
        return QObject::tr("Root Project");
    }
    QString normalized = trimmed;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (int i = parts.size() - 1; i >= 0; --i) {
        if (parts[i].compare(QStringLiteral("subprojects"), Qt::CaseInsensitive) != 0) {
            QString seg = parts[i];
            seg.replace(QLatin1Char('_'), QLatin1Char(' '));
            seg.replace(QLatin1Char('-'), QLatin1Char(' '));
            if (!seg.isEmpty()) {
                seg[0] = seg[0].toUpper();
            }
            return seg;
        }
    }
    return trimmed;
}

QString formatVer(const QString& v) {
    if (v.isEmpty()) return {};
    return v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? v : QStringLiteral("v%1").arg(v);
}

// Draw clean 1-to-2 line word-wrapped text with exact integer line spacing and zero 3rd-line clipping
void drawTwoLineElidedText(QPainter* painter, const QRect& rect, const QFont& font, const QString& text) {
    if (text.isEmpty() || rect.width() <= 8 || rect.height() <= 8) return;
    painter->setFont(font);
    const QFontMetrics fm(font);
    const int lineH = std::max(1, fm.lineSpacing());

    if (fm.horizontalAdvance(text) <= rect.width() || rect.height() < lineH * 2 - 2) {
        const QString elided = fm.elidedText(text, Qt::ElideRight, rect.width());
        painter->drawText(QRect(rect.left(), rect.top(), rect.width(), std::min(rect.height(), lineH)),
                          Qt::AlignLeft | Qt::AlignVCenter, elided);
        return;
    }

    // Greedy word-wrap for line 1
    QString line1;
    QString rest;
    const QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.size() <= 1) {
        // Single long token: split by characters that fit on line 1
        int splitIdx = 1;
        while (splitIdx < text.size() && fm.horizontalAdvance(text.left(splitIdx + 1)) <= rect.width()) {
            ++splitIdx;
        }
        line1 = text.left(splitIdx);
        rest = text.mid(splitIdx);
    } else {
        int idx = 0;
        while (idx < words.size()) {
            const QString candidate = line1.isEmpty() ? words[idx] : (line1 + QLatin1Char(' ') + words[idx]);
            if (fm.horizontalAdvance(candidate) <= rect.width()) {
                line1 = candidate;
                ++idx;
            } else {
                if (line1.isEmpty()) {
                    line1 = fm.elidedText(words[idx], Qt::ElideRight, rect.width());
                    ++idx;
                }
                break;
            }
        }
        if (idx < words.size()) {
            rest = words.mid(idx).join(QLatin1Char(' '));
        }
    }

    painter->drawText(QRect(rect.left(), rect.top(), rect.width(), lineH),
                      Qt::AlignLeft | Qt::AlignVCenter, line1);
    if (!rest.isEmpty()) {
        const QString line2 = fm.elidedText(rest, Qt::ElideRight, rect.width());
        painter->drawText(QRect(rect.left(), rect.top() + lineH, rect.width(), lineH),
                          Qt::AlignLeft | Qt::AlignVCenter, line2);
    }
}

struct OrientedRelation {
    bool reverse = false;
    QString canonicalLabel;
    bool isReference = false;
    int specificity = 2; // Higher = preferred as primary relation when merging
};

OrientedRelation orientRelation(const IndexedLinkRecord& l,
                                const QHash<QString, IndexedArtifactSummary>& byId) {
    const QString rel = l.relation.trimmed().toLower();
    // Broken targets missing from workspace always sit downstream (right) of their referencing artifact
    if (l.broken && !byId.contains(l.targetId)) {
        return {false, rel.isEmpty() ? QStringLiteral("relates_to") : l.relation,
                rel == QLatin1String("references"), 3};
    }

    if (rel == QLatin1String("derives_from")) {
        return {true, QStringLiteral("derives"), false, 3};
    }
    if (rel == QLatin1String("refines")) {
        return {true, QStringLiteral("refines"), false, 3};
    }
    if (rel == QLatin1String("implements")) {
        return {true, QStringLiteral("implements"), false, 3};
    }
    if (rel == QLatin1String("implemented_by")) {
        return {false, QStringLiteral("implements"), false, 3};
    }
    if (rel == QLatin1String("verifies")) {
        return {true, QStringLiteral("verifies"), false, 3};
    }
    if (rel == QLatin1String("tests")) {
        return {true, QStringLiteral("tests"), false, 3};
    }
    if (rel == QLatin1String("verified_by")) {
        return {false, QStringLiteral("verifies"), false, 3};
    }
    if (rel == QLatin1String("analyzes")) {
        return {true, QStringLiteral("analyzes"), false, 3};
    }
    if (rel == QLatin1String("mitigates")) {
        return {true, QStringLiteral("mitigates"), false, 3};
    }
    if (rel == QLatin1String("mitigated_by")) {
        return {false, QStringLiteral("mitigates"), false, 3};
    }
    if (rel == QLatin1String("depends_on")) {
        return {true, QStringLiteral("depends_on"), false, 2};
    }
    if (rel == QLatin1String("blocks")) {
        return {false, QStringLiteral("blocks"), false, 2};
    }
    if (rel == QLatin1String("references")) {
        return {true, QStringLiteral("references"), true, 1};
    }

    // relates_to or custom relation: orient deterministically lower-layer -> higher-layer
    const ArtifactType sType = byId.contains(l.sourceId) ? byId.value(l.sourceId).type : l.sourceType;
    const ArtifactType tType = byId.contains(l.targetId) ? byId.value(l.targetId).type : l.targetType;
    const int sLayer = globalLayerForType(sType);
    const int tLayer = globalLayerForType(tType);
    const bool rev = (sLayer > tLayer);
    return {rev, rel.isEmpty() ? QStringLiteral("relates_to") : l.relation, false, 1};
}

int linkPriority(const IndexedLinkRecord& l, int specificity) {
    int p = specificity;
    if (l.suspect) p += 20;
    if (l.broken) p += 40;
    return p;
}

// 1D Pool-Adjacent-Violators (PAV) optimal non-overlapping cluster Y placement
struct ClusterSpan {
    qreal idealTop = 0.0;
    qreal height = 0.0;
    qreal weight = 1.0;
};

QVector<qreal> packClusterTopsPAV(const QVector<ClusterSpan>& spans, qreal minGap) {
    const int n = spans.size();
    QVector<qreal> result(n, 0.0);
    if (n == 0) return result;

    struct Block {
        int start = 0;
        int end = 0; // inclusive
        qreal sumW = 0.0;
        qreal sumWIdealMinusOffset = 0.0;
        qreal totalHeight = 0.0; // distance from start.top to end.bottom
        qreal top() const { return sumW > 0.0 ? (sumWIdealMinusOffset / sumW) : 0.0; }
    };

    QVector<qreal> offsetInBlock(n, 0.0);
    QVector<Block> blocks;
    blocks.reserve(n);

    for (int i = 0; i < n; ++i) {
        Block b;
        b.start = i;
        b.end = i;
        b.sumW = std::max(0.1, spans[i].weight);
        b.sumWIdealMinusOffset = b.sumW * spans[i].idealTop;
        b.totalHeight = spans[i].height;
        offsetInBlock[i] = 0.0;
        blocks.append(b);

        while (blocks.size() >= 2) {
            Block& prev = blocks[blocks.size() - 2];
            const Block& curr = blocks.last();
            if (prev.top() + prev.totalHeight + minGap <= curr.top() + 1e-6) {
                break;
            }
            const qreal shift = prev.totalHeight + minGap;
            for (int k = curr.start; k <= curr.end; ++k) {
                offsetInBlock[k] += shift;
            }
            prev.end = curr.end;
            prev.sumW += curr.sumW;
            prev.sumWIdealMinusOffset += curr.sumWIdealMinusOffset - curr.sumW * shift;
            prev.totalHeight += minGap + curr.totalHeight;
            blocks.pop_back();
        }
    }

    for (const auto& b : blocks) {
        const qreal bTop = b.top();
        for (int k = b.start; k <= b.end; ++k) {
            result[k] = bTop + offsetInBlock[k];
        }
    }
    return result;
}

} // namespace

// ===========================================================================
// GraphGroupItem (Clean airy IBM ENI-style floating cluster header)
// ===========================================================================
class GraphGroupItem : public QGraphicsItem {
public:
    GraphGroupItem(const QString& title,
                   const QPointF& anchorTopLeft,
                   qreal width,
                   bool isSectionDivider)
        : m_title(title),
          m_width(std::max(120.0, std::round(width))),
          m_isSectionDivider(isSectionDivider) {
        setPos(std::round(anchorTopLeft.x()), std::round(anchorTopLeft.y()));
        setZValue(-10.0);
        setFlag(QGraphicsItem::ItemIsSelectable, false);
        setAcceptedMouseButtons(Qt::NoButton);
    }

    QRectF boundingRect() const override {
        return QRectF(0.0, -2.0, m_width + 2.0, 22.0);
    }

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override {
        const QPalette pal = widget ? widget->palette() : QApplication::palette();

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::TextAntialiasing, true);

        const QFont hdrFont = makeGraphFont(0, true);
        painter->setFont(hdrFont);
        const QFontMetrics fm(hdrFont);

        QColor titleCol = m_isSectionDivider ? pal.placeholderText().color() : pal.text().color();
        painter->setPen(titleCol);
        const int wInt = static_cast<int>(m_width);
        const QString elided = fm.elidedText(m_title, Qt::ElideMiddle, wInt);
        painter->drawText(QRect(0, 0, wInt, 16), Qt::AlignLeft | Qt::AlignVCenter, elided);

        // Subtle crisp 1px underline anchoring the floating header to its cards
        painter->setRenderHint(QPainter::Antialiasing, false);
        QColor ruleCol = pal.mid().color();
        ruleCol.setAlpha(m_isSectionDivider ? 160 : 105);
        painter->setPen(QPen(ruleCol, 1.0));
        painter->drawLine(0, 18, wInt, 18);

        painter->restore();
        Q_UNUSED(option);
    }

private:
    QString m_title;
    qreal m_width = kNodeW;
    bool m_isSectionDivider = false;
};

// ===========================================================================
// GraphNodeItem (Compact 224x56 sharp rectangular Kanban card)
// ===========================================================================
class GraphNodeItem : public QGraphicsItem {
public:
    GraphNodeItem(TraceabilityGraphWidget* owner,
                  const IndexedArtifactSummary& summary,
                  const QString& displayId,
                  const QString& projectDisplayLabel,
                  int incomingCount,
                  int outgoingCount,
                  bool hasSuspect,
                  bool isFocus,
                  TraceabilityGraphWidget::NodeDisplayMode displayMode,
                  bool isMissingPlaceholder = false)
        : m_owner(owner),
          m_summary(summary),
          m_displayId(displayId.isEmpty() ? summary.id : displayId),
          m_incomingCount(incomingCount),
          m_outgoingCount(outgoingCount),
          m_hasSuspect(hasSuspect),
          m_isFocus(isFocus),
          m_isMissing(isMissingPlaceholder),
          m_displayMode(displayMode) {
        setFlag(QGraphicsItem::ItemIsSelectable, true);
        setAcceptHoverEvents(true);
        setZValue(10.0);

        const QString projLabel = projectDisplayLabel.isEmpty()
            ? fallbackProjectLabel(summary.projectPath)
            : projectDisplayLabel;
        QString tip = QStringLiteral("<b>%1</b> [%2]<br>%3<br><br>"
                                     "<b>Status:</b> %4 &nbsp;|&nbsp; <b>Version:</b> %5<br>"
                                     "<b>Project:</b> %6<br>"
                                     "<b>Links:</b> %7 upstream, %8 downstream")
                          .arg(m_displayId.toHtmlEscaped(),
                               artifactTypeDisplayName(summary.type).toHtmlEscaped(),
                               summary.title.toHtmlEscaped(),
                               summary.status.isEmpty() ? QStringLiteral("—") : summary.status.toHtmlEscaped(),
                               summary.version.isEmpty() ? QStringLiteral("—") : formatVer(summary.version).toHtmlEscaped(),
                               projLabel.toHtmlEscaped())
                          .arg(incomingCount)
                          .arg(outgoingCount);
        if (hasSuspect) {
            tip += QObject::tr("<br><span style='color:#D97706;'><b>⚠ Has suspect traceability links</b></span>");
        }
        if (isMissingPlaceholder) {
            tip += QObject::tr("<br><span style='color:#DC2626;'><b>✖ Missing target artifact (broken link)</b></span>");
        }
        setToolTip(tip);
    }

    QString artifactId() const { return m_summary.id; }
    QRectF sceneNodeRect() const { return mapRectToScene(boundingRect()); }
    void setDisplayMode(TraceabilityGraphWidget::NodeDisplayMode mode) {
        if (m_displayMode != mode) {
            m_displayMode = mode;
            update();
        }
    }

    QRectF boundingRect() const override {
        return QRectF(-kHalfNodeW, -kHalfNodeH, kNodeW, kNodeH);
    }

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override {
        const QPalette pal = widget ? widget->palette() : QApplication::palette();
        const QRect cardRect(-kHalfNodeW, -kHalfNodeH, kNodeW, kNodeH);
        const bool selected = isSelected();

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setRenderHint(QPainter::TextAntialiasing, true);
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

        // Crisp rectangular card fill
        painter->fillRect(cardRect, pal.base());

        // Left 4px vertical type accent bar
        const QColor accent = m_isMissing ? QColor(QStringLiteral("#DC2626"))
                                          : accentColorForType(m_summary.type);
        painter->fillRect(QRect(cardRect.left(), cardRect.top(), kAccentBarW, cardRect.height()), accent);

        // Crisp sharp rectangular border (NO rounded corners!)
        painter->setBrush(Qt::NoBrush);
        if (selected || m_isFocus) {
            painter->setPen(QPen(pal.highlight().color(), 2.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(QRect(-kHalfNodeW + 1, -kHalfNodeH + 1, kNodeW - 3, kNodeH - 3));
        } else if (m_isMissing) {
            painter->setPen(QPen(QColor(QStringLiteral("#DC2626")), 1.0, Qt::DashLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(QRect(-kHalfNodeW, -kHalfNodeH, kNodeW - 1, kNodeH - 1));
        } else if (m_hovered) {
            painter->setPen(QPen(pal.highlight().color(), 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(QRect(-kHalfNodeW, -kHalfNodeH, kNodeW - 1, kNodeH - 1));
        } else {
            painter->setPen(QPen(pal.mid().color(), 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(QRect(-kHalfNodeW, -kHalfNodeH, kNodeW - 1, kNodeH - 1));
        }

        // Re-enable full antialiasing for crisp vector text & icon rendering
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::TextAntialiasing, true);
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

        // Exact integer interior content rect
        const int contentLeft = -kHalfNodeW + kAccentBarW + 7; // -101
        const int contentTop = -kHalfNodeH + 4;                // -24
        const int contentRight = kHalfNodeW - 7;               // 105
        const int contentBottom = kHalfNodeH - 4;              // 24
        const int contentW = contentRight - contentLeft;       // 206

        const QFont primaryFont = makeGraphFont(0, true);
        const QFont secondaryFont = makeGraphFont(-1, false);
        const QFontMetrics primaryFm(primaryFont);
        const QFontMetrics secondaryFm(secondaryFont);

        const QIcon icon = m_isMissing
            ? IconProvider::fmea()
            : IconProvider::artifactType(m_summary.type, m_summary.subType);
        const QString titleText = m_summary.title.isEmpty() ? QObject::tr("(Untitled)") : m_summary.title;
        const QString verStr = formatVer(m_summary.version);
        const QString statusStr = m_isMissing ? QObject::tr("Missing") : m_summary.status;

        QString badge;
        if (m_hasSuspect) badge += QStringLiteral("⚠ ");
        if (m_incomingCount == 0 && m_outgoingCount == 0) badge += QStringLiteral("○");
        badge = badge.trimmed();
        const int badgeW = badge.isEmpty() ? 0 : (secondaryFm.horizontalAdvance(badge) + 4);

        // Paint crisp 16x16 icon at top-left
        if (!icon.isNull()) {
            icon.paint(painter, QRect(contentLeft, contentTop + 2, 16, 16));
        }
        const int textLeft = contentLeft + 20;
        const int textW = std::max(40, contentRight - textLeft);

        if (m_displayMode == TraceabilityGraphWidget::NodeDisplayMode::TitleFirst) {
            // Top area: Bold Title (1-2 lines clean wrap/elide)
            const int footerH = 15;
            const int titleH = (contentBottom - footerH) - contentTop; // 33px
            painter->setPen(pal.text().color());
            drawTwoLineElidedText(painter, QRect(textLeft, contentTop, textW, titleH), primaryFont, titleText);

            // Bottom muted line: ShortID • v1.0 • Status + suspect/orphan badge
            const int footerTop = contentBottom - footerH;
            painter->setFont(secondaryFont);
            if (badgeW > 0) {
                painter->setPen(m_hasSuspect ? QColor(QStringLiteral("#D97706")) : pal.placeholderText().color());
                painter->drawText(QRect(contentRight - badgeW, footerTop, badgeW, footerH),
                                  Qt::AlignRight | Qt::AlignVCenter, badge);
            }

            QStringList metaParts;
            metaParts << m_displayId;
            if (!verStr.isEmpty()) metaParts << verStr;
            if (!statusStr.isEmpty()) metaParts << statusStr;
            const QString footerText = metaParts.join(QStringLiteral(" • "));
            const int footerAvail = std::max(24, contentW - (badgeW > 0 ? (badgeW + 4) : 0));
            painter->setPen(m_isMissing ? QColor(QStringLiteral("#DC2626")) : pal.placeholderText().color());
            painter->drawText(QRect(contentLeft, footerTop, footerAvail, footerH),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              secondaryFm.elidedText(footerText, Qt::ElideRight, footerAvail));
        } else {
            // IdFirst mode: Top line = Bold ShortID • v1.0 + Status on right
            const int topH = 17;
            const int statusW = statusStr.isEmpty() ? 0 : std::min(72, secondaryFm.horizontalAdvance(statusStr) + 4);
            if (statusW > 0) {
                painter->setFont(secondaryFont);
                painter->setPen(m_isMissing ? QColor(QStringLiteral("#DC2626")) : pal.placeholderText().color());
                painter->drawText(QRect(contentRight - statusW, contentTop, statusW, topH),
                                  Qt::AlignRight | Qt::AlignVCenter,
                                  secondaryFm.elidedText(statusStr, Qt::ElideRight, statusW));
            }
            const int idAvail = std::max(24, textW - (statusW > 0 ? (statusW + 4) : 0));
            const QString idHeader = verStr.isEmpty()
                ? m_displayId
                : QStringLiteral("%1 • %2").arg(m_displayId, verStr);
            painter->setFont(primaryFont);
            painter->setPen(pal.text().color());
            painter->drawText(QRect(textLeft, contentTop, idAvail, topH),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              primaryFm.elidedText(idHeader, Qt::ElideRight, idAvail));

            // Below: Title (1-2 lines) + optional bottom-right badge
            const int titleTop = contentTop + topH + 2;
            const int titleH = contentBottom - titleTop; // 29px
            const int titleW = std::max(24, contentW - (badgeW > 0 ? (badgeW + 4) : 0));
            painter->setPen(pal.text().color());
            drawTwoLineElidedText(painter, QRect(contentLeft, titleTop, titleW, titleH), secondaryFont, titleText);

            if (badgeW > 0) {
                painter->setFont(secondaryFont);
                painter->setPen(m_hasSuspect ? QColor(QStringLiteral("#D97706")) : pal.placeholderText().color());
                painter->drawText(QRect(contentRight - badgeW, contentBottom - 15, badgeW, 15),
                                  Qt::AlignRight | Qt::AlignVCenter, badge);
            }
        }

        painter->restore();
        Q_UNUSED(option);
    }

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override {
        m_hovered = true;
        update();
        if (m_owner) m_owner->onNodeHovered(m_summary.id, true);
        QGraphicsItem::hoverEnterEvent(event);
    }

    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override {
        m_hovered = false;
        update();
        if (m_owner) m_owner->onNodeHovered(m_summary.id, false);
        QGraphicsItem::hoverLeaveEvent(event);
    }

    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override {
        if (m_owner) m_owner->onNodeDoubleClicked(m_summary.id);
        QGraphicsItem::mouseDoubleClickEvent(event);
    }

private:
    TraceabilityGraphWidget* m_owner = nullptr;
    IndexedArtifactSummary m_summary;
    QString m_displayId;
    int m_incomingCount = 0;
    int m_outgoingCount = 0;
    bool m_hasSuspect = false;
    bool m_isFocus = false;
    bool m_isMissing = false;
    bool m_hovered = false;
    TraceabilityGraphWidget::NodeDisplayMode m_displayMode = TraceabilityGraphWidget::NodeDisplayMode::TitleFirst;
};

// ===========================================================================
// GraphEdgeItem (Shared-Trunk Orthogonal Bus + Clutter-Free Vibrant Arrows)
// ===========================================================================
class GraphEdgeItem : public QGraphicsItem {
public:
    GraphEdgeItem(const TraceabilityGraphWidget::CanonicalEdge& edge,
                  const QVector<QPointF>& waypoints,
                  const QPointF& arrowDir,
                  const QPointF& labelCenter,
                  const QString& tooltipHtml,
                  bool showAllLabels)
        : m_edge(edge),
          m_showAllLabels(showAllLabels) {
        setFlag(QGraphicsItem::ItemIsSelectable, true);
        setAcceptHoverEvents(true);
        setZValue(baseZValue());
        setToolTip(tooltipHtml);

        buildGeometry(waypoints, arrowDir, labelCenter);
    }

    const IndexedLinkRecord& link() const { return m_edge.primaryLink; }
    QString visualSourceId() const { return m_edge.visualSource; }
    QString visualTargetId() const { return m_edge.visualTarget; }

    void setShowAllLabels(bool show) {
        if (m_showAllLabels != show) {
            m_showAllLabels = show;
            update();
        }
    }

    QRectF boundingRect() const override {
        return m_path.boundingRect()
            .united(m_arrowHead.boundingRect())
            .united(m_labelRect)
            .adjusted(-10.0, -10.0, 10.0, 10.0);
    }

    QPainterPath shape() const override {
        return m_hitShape;
    }

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override {
        const QPalette pal = widget ? widget->palette() : QApplication::palette();
        const bool selected = isSelected();

        QColor edgeColor(22, 163, 74); // #16A34A vibrant green for healthy links
        Qt::PenStyle penStyle = Qt::SolidLine;
        qreal penWidth = m_edge.isReferenceOnly ? 1.6 : 2.1;

        if (m_edge.anyBroken) {
            edgeColor = QColor(220, 38, 38); // #DC2626 crimson red
            penStyle = Qt::DashLine;
            penWidth = 2.6;
        } else if (m_edge.anySuspect) {
            edgeColor = QColor(217, 119, 6); // #D97706 bold amber
            penStyle = Qt::DashLine;
            penWidth = 2.6;
        }

        if (selected || m_hovered) {
            penWidth = (m_edge.anyBroken || m_edge.anySuspect) ? 3.2 : 3.0;
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::TextAntialiasing, true);

        // Orthogonal bus polyline
        QPen pen(edgeColor, penWidth, penStyle, Qt::SquareCap, Qt::MiterJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(m_path);

        // Crisp filled triangular arrowhead
        painter->setPen(Qt::NoPen);
        painter->setBrush(edgeColor);
        painter->drawPolygon(m_arrowHead);

        // Clutter-free label: only shown when global toggle is on, or edge is suspect/broken/hovered/selected
        const bool drawLabel = m_showAllLabels || m_edge.anySuspect || m_edge.anyBroken || m_hovered || selected;
        if (drawLabel && !m_labelText.isEmpty()) {
            const QRect lblInt = m_labelRect.toAlignedRect();
            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->fillRect(lblInt, selected ? pal.highlight() : pal.base());
            QColor borderCol = edgeColor;
            if (!selected) borderCol.setAlpha(195);
            painter->setPen(QPen(selected ? pal.highlight().color() : borderCol, 1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(QRect(lblInt.left(), lblInt.top(), lblInt.width() - 1, lblInt.height() - 1));

            const QFont f = makeGraphFont(-1, selected || m_edge.anySuspect || m_edge.anyBroken);
            painter->setFont(f);
            if (selected) {
                painter->setPen(pal.highlightedText().color());
            } else if (m_edge.anyBroken) {
                painter->setPen(QColor(220, 38, 38));
            } else if (m_edge.anySuspect) {
                painter->setPen(QColor(217, 119, 6));
            } else {
                painter->setPen(pal.text().color());
            }
            painter->drawText(lblInt, Qt::AlignCenter, m_labelText);
        }

        painter->restore();
        Q_UNUSED(option);
    }

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override {
        m_hovered = true;
        setZValue(9.0);
        update();
        QGraphicsItem::hoverEnterEvent(event);
    }

    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override {
        m_hovered = false;
        setZValue(baseZValue());
        update();
        QGraphicsItem::hoverLeaveEvent(event);
    }

private:
    qreal baseZValue() const {
        if (m_edge.anyBroken) return 6.0;
        if (m_edge.anySuspect) return 5.0;
        return 2.0;
    }

    void buildGeometry(const QVector<QPointF>& waypoints,
                       const QPointF& arrowDir,
                       const QPointF& labelCenter) {
        prepareGeometryChange();
        m_path = QPainterPath();
        m_arrowHead.clear();

        if (waypoints.size() >= 2) {
            m_path.moveTo(std::round(waypoints.first().x()), std::round(waypoints.first().y()));
            for (int i = 1; i < waypoints.size(); ++i) {
                const QPointF pt(std::round(waypoints[i].x()), std::round(waypoints[i].y()));
                const QPointF prev = m_path.currentPosition();
                if (std::abs(pt.x() - prev.x()) > 0.25 || std::abs(pt.y() - prev.y()) > 0.25) {
                    m_path.lineTo(pt);
                }
            }
            const QPointF tip(std::round(waypoints.last().x()), std::round(waypoints.last().y()));
            buildArrowHead(tip, arrowDir);
        }

        m_labelText = m_edge.displayRelation;
        if (m_edge.anyBroken) {
            m_labelText = QStringLiteral("✖ ") + m_labelText;
        } else if (m_edge.anySuspect) {
            m_labelText = QStringLiteral("⚠ ") + m_labelText;
        }
        const QFont f = makeGraphFont(-1, m_edge.anySuspect || m_edge.anyBroken);
        const QFontMetrics fm(f);
        const int pw = fm.horizontalAdvance(m_labelText) + 12;
        const int ph = fm.height() + 4;
        const int lx = static_cast<int>(std::round(labelCenter.x() - pw * 0.5));
        const int ly = static_cast<int>(std::round(labelCenter.y() - ph * 0.5));
        m_labelRect = QRectF(lx, ly, pw, ph);

        QPainterPathStroker stroker;
        stroker.setWidth(12.0);
        m_hitShape = stroker.createStroke(m_path);
        m_hitShape.addRect(m_labelRect.adjusted(-2.0, -2.0, 2.0, 2.0));
    }

    void buildArrowHead(const QPointF& tip, const QPointF& dir) {
        const qreal len = std::hypot(dir.x(), dir.y());
        if (len < 1e-4) return;
        const QPointF u(dir.x() / len, dir.y() / len);
        const QPointF n(-u.y(), u.x());
        const qreal arrowLen = 9.0;
        const qreal arrowHalfW = 4.2;
        m_arrowHead.clear();
        m_arrowHead << tip
                    << (tip - u * arrowLen + n * arrowHalfW)
                    << (tip - u * arrowLen - n * arrowHalfW);
    }

    TraceabilityGraphWidget::CanonicalEdge m_edge;
    bool m_showAllLabels = false;
    QPainterPath m_path;
    QPainterPath m_hitShape;
    QPolygonF m_arrowHead;
    QRectF m_labelRect;
    QString m_labelText;
    bool m_hovered = false;
};

// ===========================================================================
// TraceabilityGraphWidget
// ===========================================================================
TraceabilityGraphWidget::TraceabilityGraphWidget(QWidget* parent)
    : QGraphicsView(parent),
      m_scene(new QGraphicsScene(this)) {
    setScene(m_scene);
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    setViewportUpdateMode(QGraphicsView::SmartViewportUpdate);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setResizeAnchor(QGraphicsView::AnchorViewCenter);
    setFrameShape(QFrame::StyledPanel);
    updateSceneBackground();

    connect(m_scene, &QGraphicsScene::selectionChanged,
            this, &TraceabilityGraphWidget::onSceneSelectionChanged);
}

TraceabilityGraphWidget::~TraceabilityGraphWidget() {
    m_suppressSelectionSignal = true;
    if (m_scene) {
        m_scene->disconnect(this);
        m_scene->clear();
    }
}

void TraceabilityGraphWidget::setDisplayMode(NodeDisplayMode mode) {
    if (m_displayMode == mode) return;
    m_displayMode = mode;
    for (auto* node : m_nodeItems) {
        if (node) node->setDisplayMode(mode);
    }
    if (viewport()) viewport()->update();
}

void TraceabilityGraphWidget::setGroupingMode(GraphGroupingMode mode) {
    if (m_groupingMode == mode) return;
    m_groupingMode = mode;
    if (m_isGlobalMode && !m_lastArtifacts.isEmpty()) {
        setGlobalGraph(m_lastArtifacts, m_lastLinks, m_focusArtifactId);
    }
}

void TraceabilityGraphWidget::setProjectDisplayLabels(const QHash<QString, QString>& labels) {
    m_projectLabels = labels;
}

void TraceabilityGraphWidget::setShowAllEdgeLabels(bool show) {
    if (m_showAllEdgeLabels == show) return;
    m_showAllEdgeLabels = show;
    for (auto* edge : m_edgeItems) {
        if (edge) edge->setShowAllLabels(show);
    }
    if (viewport()) viewport()->update();
}

QString TraceabilityGraphWidget::resolveProjectLabel(const QString& projectPath) const {
    const QString key = projectPath.trimmed();
    const auto it = m_projectLabels.constFind(key);
    if (it != m_projectLabels.cend() && !it.value().trimmed().isEmpty()) {
        return it.value().trimmed();
    }
    return fallbackProjectLabel(key);
}

QString TraceabilityGraphWidget::resolveDisplayId(const IndexedArtifactSummary& summary) const {
    const QString projLabel = m_projectLabels.value(summary.projectPath.trimmed());
    return formatArtifactDisplayId(summary.id, summary.type, projLabel, summary.projectPath);
}

QString TraceabilityGraphWidget::resolveDisplayIdById(const QString& rawId,
                                                      const QHash<QString, IndexedArtifactSummary>& byId,
                                                      ArtifactType fallbackType,
                                                      const QString& fallbackProj) const {
    const auto it = byId.constFind(rawId);
    if (it != byId.cend()) {
        return resolveDisplayId(it.value());
    }
    const QString projLabel = m_projectLabels.value(fallbackProj.trimmed());
    return formatArtifactDisplayId(rawId, fallbackType, projLabel, fallbackProj);
}

QList<TraceabilityGraphWidget::CanonicalEdge> TraceabilityGraphWidget::buildCanonicalEdges(
    const QHash<QString, IndexedArtifactSummary>& byId,
    const QList<IndexedLinkRecord>& rawLinks) const {

    QList<CanonicalEdge> result;
    QHash<QString, int> orderedPairIndex;
    QHash<QString, int> unorderedPairIndex;
    QHash<int, int> primaryPrio;

    for (const auto& l : rawLinks) {
        if (!byId.contains(l.sourceId)) continue;
        if (!byId.contains(l.targetId) && !l.broken) continue;

        const OrientedRelation ori = orientRelation(l, byId);
        const QString u = ori.reverse ? l.targetId : l.sourceId;
        const QString v = ori.reverse ? l.sourceId : l.targetId;
        const int prio = linkPriority(l, ori.specificity);

        const QString ordKey = u + QLatin1Char('\x1f') + v;
        const QString unordKey = (u <= v) ? (u + QLatin1Char('\x1f') + v) : (v + QLatin1Char('\x1f') + u);

        int existingIdx = orderedPairIndex.value(ordKey, -1);
        if (existingIdx < 0) {
            existingIdx = unorderedPairIndex.value(unordKey, -1);
        }

        if (existingIdx >= 0) {
            CanonicalEdge& ce = result[existingIdx];
            ce.mergedLinks.append(l);
            ce.anySuspect = ce.anySuspect || l.suspect;
            ce.anyBroken = ce.anyBroken || l.broken;
            if (!ori.isReference) {
                ce.isReferenceOnly = false;
            }
            if (prio > primaryPrio.value(existingIdx, -1)) {
                ce.primaryLink = l;
                ce.displayRelation = ori.canonicalLabel;
                primaryPrio.insert(existingIdx, prio);
            }
        } else {
            CanonicalEdge ce;
            ce.visualSource = u;
            ce.visualTarget = v;
            ce.displayRelation = ori.canonicalLabel;
            ce.primaryLink = l;
            ce.mergedLinks.append(l);
            ce.anySuspect = l.suspect;
            ce.anyBroken = l.broken;
            ce.isReferenceOnly = ori.isReference;

            const int newIdx = result.size();
            result.append(ce);
            orderedPairIndex.insert(ordKey, newIdx);
            unorderedPairIndex.insert(unordKey, newIdx);
            primaryPrio.insert(newIdx, prio);
        }
    }

    return result;
}

void TraceabilityGraphWidget::updateSceneBackground() {
    if (m_scene) {
        m_scene->setBackgroundBrush(palette().window());
    }
}

void TraceabilityGraphWidget::changeEvent(QEvent* event) {
    QGraphicsView::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        updateSceneBackground();
        if (viewport()) viewport()->update();
    }
}

void TraceabilityGraphWidget::showEvent(QShowEvent* event) {
    QGraphicsView::showEvent(event);
    if (m_needsInitialFit && !m_nodeItems.isEmpty()) {
        m_needsInitialFit = false;
        fitGraphToView();
        // On initial open, never shrink text below 85% readability; snap to crisp 100% centered on focus
        if (transform().m11() < 0.85) {
            resetTransform();
            if (!m_focusArtifactId.isEmpty() && m_nodeItems.contains(m_focusArtifactId)) {
                centerOn(m_nodeItems.value(m_focusArtifactId));
            } else {
                centerOn(m_scene->itemsBoundingRect().center());
            }
        }
    }
}

void TraceabilityGraphWidget::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y();
    if (delta == 0) {
        QGraphicsView::wheelEvent(event);
        return;
    }
    const qreal factor = (delta > 0) ? 1.15 : (1.0 / 1.15);
    applyZoomFactor(factor);
    event->accept();
}

void TraceabilityGraphWidget::applyZoomFactor(qreal factor) {
    const qreal curScale = transform().m11();
    const qreal nextScale = curScale * factor;
    if (nextScale < kMinScale || nextScale > kMaxScale) return;
    scale(factor, factor);
}

void TraceabilityGraphWidget::zoomIn() {
    applyZoomFactor(1.2);
}

void TraceabilityGraphWidget::zoomOut() {
    applyZoomFactor(1.0 / 1.2);
}

void TraceabilityGraphWidget::resetZoom() {
    resetTransform();
}

void TraceabilityGraphWidget::fitGraphToView() {
    if (!m_scene || m_nodeItems.isEmpty()) return;
    const QRectF bounds = m_scene->itemsBoundingRect().adjusted(-48.0, -48.0, 48.0, 48.0);
    m_scene->setSceneRect(bounds);
    fitInView(bounds, Qt::KeepAspectRatio);
    // Clamp view scale to <= 1.0 so small graphs render razor-sharp at 100% pixel resolution
    if (transform().m11() > 1.0) {
        resetTransform();
        centerOn(bounds.center());
    }
}

void TraceabilityGraphWidget::clearGraph() {
    m_suppressSelectionSignal = true;
    m_scene->clear();
    m_nodeItems.clear();
    m_edgeItems.clear();
    m_groupItems.clear();
    m_lastArtifacts.clear();
    m_lastLinks.clear();
    m_isGlobalMode = false;
    m_focusArtifactId.clear();
    m_hoveredArtifactId.clear();
    m_needsInitialFit = false;
    m_suppressSelectionSignal = false;
}

void TraceabilityGraphWidget::focusNode(const QString& artifactId) {
    auto* item = m_nodeItems.value(artifactId, nullptr);
    if (!item) return;
    m_scene->clearSelection();
    item->setSelected(true);
    centerOn(item);
}

// ===========================================================================
// Local Neighborhood Graph (Canonical Flow + Project Sub-Clusters)
// ===========================================================================
void TraceabilityGraphWidget::setLocalGraph(const QString& focusArtifactId,
                                            const QList<IndexedArtifactSummary>& artifacts,
                                            const QList<IndexedLinkRecord>& links,
                                            int maxHops) {
    m_isGlobalMode = false;
    m_lastArtifacts.clear();
    m_lastLinks.clear();
    const int hops = std::clamp(maxHops, 1, 6);

    QHash<QString, IndexedArtifactSummary> byId;
    for (const auto& a : artifacts) {
        byId.insert(a.id, a);
    }
    if (!byId.contains(focusArtifactId)) {
        clearGraph();
        return;
    }

    const QList<CanonicalEdge> allCanon = buildCanonicalEdges(byId, links);

    QHash<QString, QStringList> downAdj;
    QHash<QString, QStringList> upAdj;
    for (const auto& e : allCanon) {
        if (e.visualSource == e.visualTarget) continue;
        downAdj[e.visualSource].append(e.visualTarget);
        upAdj[e.visualTarget].append(e.visualSource);
    }

    QHash<QString, int> colOf;
    colOf.insert(focusArtifactId, 0);

    // Downstream BFS (+1 .. +hops) along canonical visual flow
    {
        QQueue<QPair<QString, int>> q;
        q.enqueue({focusArtifactId, 0});
        QSet<QString> visited{focusArtifactId};
        while (!q.isEmpty()) {
            const auto [cur, depth] = q.dequeue();
            if (depth >= hops) continue;
            for (const QString& nxt : downAdj.value(cur)) {
                if (!visited.contains(nxt)) {
                    visited.insert(nxt);
                    if (!colOf.contains(nxt)) {
                        colOf.insert(nxt, depth + 1);
                    }
                    q.enqueue({nxt, depth + 1});
                }
            }
        }
    }

    // Upstream BFS (-1 .. -hops) along canonical visual flow
    {
        QQueue<QPair<QString, int>> q;
        q.enqueue({focusArtifactId, 0});
        QSet<QString> visited{focusArtifactId};
        while (!q.isEmpty()) {
            const auto [cur, depth] = q.dequeue();
            if (depth >= hops) continue;
            for (const QString& prev : upAdj.value(cur)) {
                if (!visited.contains(prev)) {
                    visited.insert(prev);
                    if (!colOf.contains(prev)) {
                        colOf.insert(prev, -(depth + 1));
                    }
                    q.enqueue({prev, depth + 1});
                }
            }
        }
    }

    QList<IndexedArtifactSummary> visArtifacts;
    QMap<int, QStringList> colNodes;
    for (auto it = colOf.cbegin(); it != colOf.cend(); ++it) {
        const QString& id = it.key();
        colNodes[it.value()].append(id);
        if (byId.contains(id)) {
            visArtifacts.append(byId.value(id));
        }
    }

    QList<CanonicalEdge> visEdges;
    for (const auto& e : allCanon) {
        if (colOf.contains(e.visualSource) && colOf.contains(e.visualTarget)) {
            visEdges.append(e);
        }
    }

    // Group each column into crisp project sub-clusters centered vertically on y = 0
    QHash<QString, QPointF> positions;
    QList<ClusterHeaderSpec> headers;

    for (auto it = colNodes.begin(); it != colNodes.end(); ++it) {
        const int col = it.key();
        const qreal x = std::round(col * kColSpacing);

        QMap<QString, QStringList> byProj;
        for (const QString& id : it.value()) {
            const QString projKey = byId.contains(id) ? byId.value(id).projectPath.trimmed()
                                                      : QStringLiteral("__missing__");
            byProj[projKey].append(id);
        }

        QStringList projOrder = byProj.keys();
        std::sort(projOrder.begin(), projOrder.end(), [&](const QString& a, const QString& b) {
            if (a == QLatin1String("__missing__")) return false;
            if (b == QLatin1String("__missing__")) return true;
            if (a.isEmpty() != b.isEmpty()) return a.isEmpty();
            return resolveProjectLabel(a).compare(resolveProjectLabel(b), Qt::CaseInsensitive) < 0;
        });

        // Compute total vertical stack height so the column centers cleanly around focus y = 0
        qreal totalH = 0.0;
        for (int ci = 0; ci < projOrder.size(); ++ci) {
            auto& ids = byProj[projOrder[ci]];
            std::sort(ids.begin(), ids.end(), [&](const QString& a, const QString& b) {
                const int la = byId.contains(a) ? globalLayerForType(byId.value(a).type) : 99;
                const int lb = byId.contains(b) ? globalLayerForType(byId.value(b).type) : 99;
                if (la != lb) return la < lb;
                return a < b;
            });
            if (ci > 0) totalH += kClusterGapY;
            totalH += ids.size() * kNodeH + std::max(0, static_cast<int>(ids.size()) - 1) * kCardGapY;
        }

        qreal curTop = std::round(-totalH * 0.5);
        for (int ci = 0; ci < projOrder.size(); ++ci) {
            const QString& pKey = projOrder[ci];
            const QStringList& ids = byProj[pKey];
            const qreal clusterTop = curTop;

            for (int i = 0; i < ids.size(); ++i) {
                const qreal cy = std::round(clusterTop + kHalfNodeH + i * kCardPitchY);
                positions.insert(ids[i], QPointF(x, cy));
            }

            const QString pLabel = (pKey == QLatin1String("__missing__"))
                ? tr("Missing Targets")
                : resolveProjectLabel(pKey);
            QString hdrTitle;
            if (col == 0) {
                hdrTitle = tr("Current Artifact");
            } else if (col == -1) {
                hdrTitle = tr("Upstream — %1").arg(pLabel);
            } else if (col < -1) {
                hdrTitle = tr("Upstream (%1 hops) — %2").arg(-col).arg(pLabel);
            } else if (col == 1) {
                hdrTitle = tr("Downstream — %1").arg(pLabel);
            } else {
                hdrTitle = tr("Downstream (%1 hops) — %2").arg(col).arg(pLabel);
            }
            headers.append({hdrTitle, QPointF(x - kHalfNodeW, clusterTop - kHeaderOffsetY),
                            static_cast<qreal>(kNodeW), false});

            const qreal cHeight = ids.size() * kNodeH + std::max(0, static_cast<int>(ids.size()) - 1) * kCardGapY;
            curTop = std::round(clusterTop + cHeight + kClusterGapY);
        }
    }

    buildScene(visArtifacts, visEdges, positions, colOf, headers, focusArtifactId);
}

// ===========================================================================
// Global Organic Sugiyama Layered Layout + Brandes-Kopf Y-Alignment
// ===========================================================================
void TraceabilityGraphWidget::setGlobalGraph(const QList<IndexedArtifactSummary>& artifacts,
                                             const QList<IndexedLinkRecord>& links,
                                             const QString& focusArtifactId) {
    if (artifacts.isEmpty()) {
        clearGraph();
        return;
    }

    m_isGlobalMode = true;
    m_lastArtifacts = artifacts;
    m_lastLinks = links;

    QHash<QString, IndexedArtifactSummary> byId;
    for (const auto& a : artifacts) {
        byId.insert(a.id, a);
    }

    // -----------------------------------------------------------------------
    // Phase 1: Canonical Edge Deduplication & Natural Engineering Flow
    // -----------------------------------------------------------------------
    const QList<CanonicalEdge> canonEdges = buildCanonicalEdges(byId, links);

    // Separate connected nodes (degree > 0) from isolated/orphan nodes (degree == 0)
    QSet<QString> connectedSet;
    QHash<QString, QStringList> outAdj;
    QHash<QString, QStringList> inAdj;
    QHash<QString, QStringList> undirAdj;
    QHash<QString, QString> missingSourceOf;

    for (const auto& e : canonEdges) {
        connectedSet.insert(e.visualSource);
        connectedSet.insert(e.visualTarget);
        if (e.visualSource != e.visualTarget) {
            outAdj[e.visualSource].append(e.visualTarget);
            inAdj[e.visualTarget].append(e.visualSource);
            undirAdj[e.visualSource].append(e.visualTarget);
            undirAdj[e.visualTarget].append(e.visualSource);
        }
        if (!byId.contains(e.visualTarget) && !missingSourceOf.contains(e.visualTarget)) {
            missingSourceOf.insert(e.visualTarget, e.visualSource);
        }
    }

    QStringList connectedIds;
    QList<IndexedArtifactSummary> orphanNodes;
    for (const auto& a : artifacts) {
        if (connectedSet.contains(a.id)) {
            connectedIds.append(a.id);
        } else {
            orphanNodes.append(a);
        }
    }
    // Include broken missing target placeholders in connectedIds
    for (const QString& id : connectedSet) {
        if (!byId.contains(id)) {
            connectedIds.append(id);
        }
    }

    // -----------------------------------------------------------------------
    // Phase 2: Cycle Breaking + Topological Longest-Path Rank Assignment
    // -----------------------------------------------------------------------
    QHash<QString, int> rankOf;

    if (!connectedIds.isEmpty()) {
        if (m_groupingMode == GraphGroupingMode::ByType) {
            // V-Model engineering layers (0..4)
            for (const QString& id : connectedIds) {
                if (byId.contains(id)) {
                    rankOf.insert(id, globalLayerForType(byId.value(id).type));
                } else {
                    rankOf.insert(id, 5);
                }
            }
            for (auto it = missingSourceOf.cbegin(); it != missingSourceOf.cend(); ++it) {
                rankOf[it.key()] = std::min(5, rankOf.value(it.value(), 0) + 1);
            }
        } else {
            // Organic Traceability Flow (ByProject default)
            // Step 2a: Deterministic 3-color DFS to break true cycle back-edges
            QStringList dfsOrder = connectedIds;
            std::sort(dfsOrder.begin(), dfsOrder.end(), [&](const QString& a, const QString& b) {
                const int la = byId.contains(a) ? globalLayerForType(byId.value(a).type) : 99;
                const int lb = byId.contains(b) ? globalLayerForType(byId.value(b).type) : 99;
                if (la != lb) return la < lb;
                const int ina = inAdj.value(a).size();
                const int inb = inAdj.value(b).size();
                if (ina != inb) return ina < inb;
                return a < b;
            });

            QHash<QString, int> color; // 0=unvisited, 1=visiting, 2=done
            QSet<QString> backEdges;   // "u\x1fv"
            auto dfs = [&](const auto& self, const QString& u) -> void {
                color[u] = 1;
                QStringList nbrs = outAdj.value(u);
                std::sort(nbrs.begin(), nbrs.end());
                for (const QString& v : nbrs) {
                    const int c = color.value(v, 0);
                    if (c == 1) {
                        backEdges.insert(u + QLatin1Char('\x1f') + v);
                    } else if (c == 0) {
                        self(self, v);
                    }
                }
                color[u] = 2;
            };
            for (const QString& id : dfsOrder) {
                if (color.value(id, 0) == 0) {
                    dfs(dfs, id);
                }
            }

            // Build acyclic DAG adjacency
            QHash<QString, QStringList> dagOut;
            QHash<QString, QStringList> dagIn;
            QHash<QString, int> inDeg;
            for (const QString& id : connectedIds) {
                inDeg.insert(id, 0);
            }
            for (const auto& e : canonEdges) {
                if (e.visualSource == e.visualTarget) continue;
                const QString key = e.visualSource + QLatin1Char('\x1f') + e.visualTarget;
                if (backEdges.contains(key)) continue;
                dagOut[e.visualSource].append(e.visualTarget);
                dagIn[e.visualTarget].append(e.visualSource);
                inDeg[e.visualTarget] += 1;
            }

            // Step 2b: Kahn's topological sort + longest-path rank assignment
            QQueue<QString> q;
            for (const QString& id : dfsOrder) {
                if (inDeg.value(id, 0) == 0) {
                    q.enqueue(id);
                }
                rankOf.insert(id, 0);
            }
            QStringList topoOrder;
            topoOrder.reserve(connectedIds.size());
            while (!q.isEmpty()) {
                const QString u = q.dequeue();
                topoOrder.append(u);
                const int ru = rankOf.value(u, 0);
                for (const QString& v : dagOut.value(u)) {
                    rankOf[v] = std::max(rankOf.value(v, 0), ru + 1);
                    inDeg[v] -= 1;
                    if (inDeg[v] == 0) {
                        q.enqueue(v);
                    }
                }
            }

            // Step 2c: Sink-pulling / rank compaction (keeps side-chains tight next to their targets)
            for (int pass = 0; pass < 2; ++pass) {
                for (int i = topoOrder.size() - 1; i >= 0; --i) {
                    const QString& u = topoOrder[i];
                    const auto& outs = dagOut.value(u);
                    if (outs.isEmpty()) continue;

                    int minSucc = std::numeric_limits<int>::max();
                    for (const QString& v : outs) {
                        minSucc = std::min(minSucc, rankOf.value(v, 0));
                    }
                    const auto& ins = dagIn.value(u);
                    int maxPred = -1;
                    for (const QString& p : ins) {
                        maxPred = std::max(maxPred, rankOf.value(p, 0));
                    }

                    const int targetRank = minSucc - 1;
                    if (targetRank > rankOf.value(u, 0) && targetRank > maxPred &&
                        (ins.isEmpty() || outs.size() > ins.size())) {
                        rankOf[u] = targetRank;
                    }
                }
            }
        }

        // Compress occupied ranks cleanly to contiguous 0 .. maxRank
        QSet<int> usedRanks;
        for (const QString& id : connectedIds) {
            usedRanks.insert(rankOf.value(id, 0));
        }
        QList<int> sortedRanks = usedRanks.values();
        std::sort(sortedRanks.begin(), sortedRanks.end());
        QHash<int, int> rankRemap;
        for (int i = 0; i < sortedRanks.size(); ++i) {
            rankRemap.insert(sortedRanks[i], i);
        }
        for (const QString& id : connectedIds) {
            rankOf[id] = rankRemap.value(rankOf.value(id, 0), 0);
        }
    }

    int maxRank = -1;
    for (auto it = rankOf.cbegin(); it != rankOf.cend(); ++it) {
        maxRank = std::max(maxRank, it.value());
    }

    // -----------------------------------------------------------------------
    // Phase 3: Project Sub-Clustering + 8-Pass Barycenter Crossing Minimization
    // -----------------------------------------------------------------------
    struct RankCluster {
        QString projectKey;
        QString title;
        QStringList nodeIds;
        qreal topY = 0.0;
        qreal height() const {
            const int n = nodeIds.size();
            return (n <= 0) ? 0.0 : (n * kNodeH + (n - 1) * kCardGapY);
        }
    };

    QVector<QVector<RankCluster>> rankClusters(std::max(0, maxRank + 1));

    // Track how many distinct ranks each project occupies (for crisp sub-cluster titles)
    QHash<QString, QSet<int>> projectRanks;
    for (const QString& id : connectedIds) {
        const QString pKey = byId.contains(id) ? byId.value(id).projectPath.trimmed()
                                               : QStringLiteral("__missing__");
        projectRanks[pKey].insert(rankOf.value(id, 0));
    }

    for (int r = 0; r <= maxRank; ++r) {
        QHash<QString, QStringList> grouped;
        for (const QString& id : connectedIds) {
            if (rankOf.value(id, 0) != r) continue;
            const QString pKey = byId.contains(id) ? byId.value(id).projectPath.trimmed()
                                                   : QStringLiteral("__missing__");
            grouped[pKey].append(id);
        }

        QStringList pKeys = grouped.keys();
        std::sort(pKeys.begin(), pKeys.end(), [&](const QString& a, const QString& b) {
            if (a == QLatin1String("__missing__")) return false;
            if (b == QLatin1String("__missing__")) return true;
            if (a.isEmpty() != b.isEmpty()) return a.isEmpty();
            return resolveProjectLabel(a).compare(resolveProjectLabel(b), Qt::CaseInsensitive) < 0;
        });

        for (const QString& pKey : pKeys) {
            RankCluster c;
            c.projectKey = pKey;
            c.nodeIds = grouped.value(pKey);
            std::sort(c.nodeIds.begin(), c.nodeIds.end(), [&](const QString& a, const QString& b) {
                const int la = byId.contains(a) ? globalLayerForType(byId.value(a).type) : 99;
                const int lb = byId.contains(b) ? globalLayerForType(byId.value(b).type) : 99;
                if (la != lb) return la < lb;
                return a < b;
            });

            // Determine clean IBM ENI-style cluster header label
            if (pKey == QLatin1String("__missing__")) {
                c.title = tr("Missing Targets");
            } else {
                const QString projLbl = resolveProjectLabel(pKey);
                QSet<int> layersInCluster;
                for (const QString& id : c.nodeIds) {
                    if (byId.contains(id)) layersInCluster.insert(globalLayerForType(byId.value(id).type));
                }
                if (m_groupingMode == GraphGroupingMode::ByType && layersInCluster.size() == 1) {
                    const QString layerLbl = layerDisplayName(*layersInCluster.cbegin());
                    c.title = (pKeys.size() == 1) ? layerLbl
                                                  : QStringLiteral("%1 • %2").arg(layerLbl, projLbl);
                } else if (projectRanks.value(pKey).size() > 1 && layersInCluster.size() == 1) {
                    c.title = QStringLiteral("%1 • %2").arg(projLbl, layerDisplayName(*layersInCluster.cbegin()));
                } else {
                    c.title = projLbl;
                }
            }
            rankClusters[r].append(c);
        }
    }

    // Maintain ordinal index of every node inside its rank
    QHash<QString, qreal> ordinalPos;
    auto updateOrdinals = [&](int r) {
        int idx = 0;
        for (const auto& c : rankClusters[r]) {
            for (const QString& id : c.nodeIds) {
                ordinalPos[id] = static_cast<qreal>(idx++);
            }
        }
    };
    for (int r = 0; r <= maxRank; ++r) {
        updateOrdinals(r);
    }

    auto nodeBarycenter = [&](const QString& id, int refDir) -> std::pair<bool, qreal> {
        // refDir = -1 looks at rank < r (preferring r-1); refDir = +1 looks at rank > r (preferring r+1)
        const int myR = rankOf.value(id, 0);
        qreal adjSum = 0.0;
        int adjCnt = 0;
        qreal farSum = 0.0;
        int farCnt = 0;
        for (const QString& nb : undirAdj.value(id)) {
            const int nbR = rankOf.value(nb, 0);
            if (refDir < 0 && nbR < myR) {
                const qreal p = ordinalPos.value(nb, 0.0);
                if (nbR == myR - 1) { adjSum += p; ++adjCnt; }
                else { farSum += p; ++farCnt; }
            } else if (refDir > 0 && nbR > myR) {
                const qreal p = ordinalPos.value(nb, 0.0);
                if (nbR == myR + 1) { adjSum += p; ++adjCnt; }
                else { farSum += p; ++farCnt; }
            }
        }
        if (adjCnt > 0) return {true, adjSum / adjCnt};
        if (farCnt > 0) return {true, farSum / farCnt};
        return {false, ordinalPos.value(id, 0.0)};
    };

    auto reorderRank = [&](int r, int refDir) {
        auto& clusters = rankClusters[r];
        QHash<QString, std::pair<bool, qreal>> baryCache;
        for (auto& c : clusters) {
            for (const QString& id : c.nodeIds) {
                baryCache.insert(id, nodeBarycenter(id, refDir));
            }
            std::stable_sort(c.nodeIds.begin(), c.nodeIds.end(), [&](const QString& a, const QString& b) {
                const auto ba = baryCache.value(a);
                const auto bb = baryCache.value(b);
                if (ba.first && bb.first && std::abs(ba.second - bb.second) > 1e-4) {
                    return ba.second < bb.second;
                }
                return false;
            });
        }

        // Sort clusters in rank r by mean barycenter of their connected nodes
        QVector<std::pair<int, std::pair<bool, qreal>>> clusterOrder;
        clusterOrder.reserve(clusters.size());
        for (int ci = 0; ci < clusters.size(); ++ci) {
            qreal sum = 0.0;
            int cnt = 0;
            for (const QString& id : clusters[ci].nodeIds) {
                const auto b = baryCache.value(id);
                if (b.first) {
                    sum += b.second;
                    ++cnt;
                }
            }
            clusterOrder.append({ci, {cnt > 0, cnt > 0 ? (sum / cnt) : static_cast<qreal>(ci * 100)}});
        }
        std::stable_sort(clusterOrder.begin(), clusterOrder.end(), [](const auto& a, const auto& b) {
            if (a.second.first != b.second.first) return a.second.first;
            if (a.second.first && std::abs(a.second.second - b.second.second) > 1e-4) {
                return a.second.second < b.second.second;
            }
            return a.first < b.first;
        });

        QVector<RankCluster> reordered;
        reordered.reserve(clusters.size());
        for (const auto& entry : clusterOrder) {
            reordered.append(clusters[entry.first]);
        }
        clusters = std::move(reordered);
        updateOrdinals(r);
    };

    // 8 alternating sweeps (4 left-to-right, 4 right-to-left)
    if (maxRank >= 1) {
        for (int sweep = 0; sweep < 4; ++sweep) {
            for (int r = 1; r <= maxRank; ++r) {
                reorderRank(r, -1);
            }
            for (int r = maxRank - 1; r >= 0; --r) {
                reorderRank(r, +1);
            }
        }
    }

    // -----------------------------------------------------------------------
    // Phase 4: Brandes-Kopf-style Organic Y-Coordinate Alignment + PAV Packing
    // -----------------------------------------------------------------------
    QHash<QString, qreal> nodeY;

    auto applyClusterTops = [&](int r, const QVector<qreal>& tops) {
        auto& clusters = rankClusters[r];
        for (int ci = 0; ci < clusters.size(); ++ci) {
            clusters[ci].topY = tops[ci];
            for (int i = 0; i < clusters[ci].nodeIds.size(); ++i) {
                nodeY[clusters[ci].nodeIds[i]] = tops[ci] + kHalfNodeH + i * kCardPitchY;
            }
        }
    };

    // Initial placement of Rank 0
    if (maxRank >= 0) {
        QVector<qreal> tops;
        qreal curTop = 0.0;
        for (const auto& c : rankClusters[0]) {
            tops.append(curTop);
            curTop += c.height() + kClusterGapY;
        }
        applyClusterTops(0, tops);
    }

    // Helper: align rank r to neighbors (mode: -1 upstream only, +1 downstream only, 0 both)
    auto alignRankY = [&](int r, int mode) {
        const auto& clusters = rankClusters[r];
        const int m = clusters.size();
        if (m == 0) return;

        QVector<ClusterSpan> spans(m);
        qreal fallbackTop = 0.0;
        for (int ci = 0; ci < m; ++ci) {
            const auto& c = clusters[ci];
            qreal idealSum = 0.0;
            qreal wSum = 0.0;

            for (int i = 0; i < c.nodeIds.size(); ++i) {
                const QString& id = c.nodeIds[i];
                const qreal cardOffset = kHalfNodeH + i * kCardPitchY;
                qreal nbSum = 0.0;
                qreal nbW = 0.0;

                for (const QString& nb : undirAdj.value(id)) {
                    if (!nodeY.contains(nb)) continue;
                    const int nbR = rankOf.value(nb, 0);
                    if (mode < 0 && nbR >= r) continue;
                    if (mode > 0 && nbR <= r) continue;
                    if (nbR == r) continue;

                    const int dist = std::abs(nbR - r);
                    const qreal w = (dist == 1) ? 2.0 : 0.75;
                    nbSum += nodeY.value(nb) * w;
                    nbW += w;
                }
                if (nbW > 0.0) {
                    const qreal desiredNodeY = nbSum / nbW;
                    idealSum += (desiredNodeY - cardOffset) * nbW;
                    wSum += nbW;
                }
            }

            spans[ci].height = c.height();
            if (wSum > 0.0) {
                spans[ci].idealTop = idealSum / wSum;
                spans[ci].weight = std::min(8.0, wSum);
                fallbackTop = spans[ci].idealTop + c.height() + kClusterGapY;
            } else {
                spans[ci].idealTop = (ci == 0) ? c.topY : fallbackTop;
                spans[ci].weight = 0.25;
                fallbackTop = spans[ci].idealTop + c.height() + kClusterGapY;
            }
        }

        const QVector<qreal> packed = packClusterTopsPAV(spans, kClusterGapY);
        applyClusterTops(r, packed);
    };

    // Initial forward sweep (align every downstream cluster directly across from its upstream parents)
    for (int r = 1; r <= maxRank; ++r) {
        alignRankY(r, -1);
    }

    // 2 gentle backward + forward relaxation passes (centers parent trees smoothly over fan-outs)
    if (maxRank >= 1) {
        for (int pass = 0; pass < 2; ++pass) {
            for (int r = maxRank - 1; r >= 0; --r) {
                alignRankY(r, (r == 0) ? +1 : 0);
            }
            for (int r = 1; r <= maxRank; ++r) {
                alignRankY(r, (r == maxRank) ? -1 : 0);
            }
        }
    }

    // Normalize connected diagram so topmost card top edge sits cleanly at y = 0, and integer-snap
    qreal minConnectedTop = std::numeric_limits<qreal>::max();
    for (int r = 0; r <= maxRank; ++r) {
        for (const auto& c : rankClusters[r]) {
            minConnectedTop = std::min(minConnectedTop, c.topY);
        }
    }
    const qreal shiftY = (minConnectedTop < 1e8) ? -std::round(minConnectedTop) : 0.0;

    QHash<QString, QPointF> positions;
    QList<ClusterHeaderSpec> headers;
    qreal maxConnectedBottom = 0.0;
    bool hasConnected = false;

    for (int r = 0; r <= maxRank; ++r) {
        const qreal x = std::round(r * kColSpacing);
        for (const auto& c : rankClusters[r]) {
            if (c.nodeIds.isEmpty()) continue;
            hasConnected = true;
            const qreal cTop = std::round(c.topY + shiftY);
            for (int i = 0; i < c.nodeIds.size(); ++i) {
                const qreal cy = std::round(cTop + kHalfNodeH + i * kCardPitchY);
                positions.insert(c.nodeIds[i], QPointF(x, cy));
            }
            const qreal cBottom = cTop + c.height();
            maxConnectedBottom = std::max(maxConnectedBottom, cBottom);
            headers.append({c.title, QPointF(x - kHalfNodeW, cTop - kHeaderOffsetY),
                            static_cast<qreal>(kNodeW), false});
        }
    }

    // -----------------------------------------------------------------------
    // Compact Orphan / Isolated Artifacts Grid (below connected flow)
    // -----------------------------------------------------------------------
    if (!orphanNodes.isEmpty()) {
        std::sort(orphanNodes.begin(), orphanNodes.end(), [&](const IndexedArtifactSummary& a, const IndexedArtifactSummary& b) {
            const QString pa = a.projectPath.trimmed();
            const QString pb = b.projectPath.trimmed();
            if (pa != pb) {
                if (pa.isEmpty() != pb.isEmpty()) return pa.isEmpty();
                return resolveProjectLabel(pa).compare(resolveProjectLabel(pb), Qt::CaseInsensitive) < 0;
            }
            const int la = globalLayerForType(a.type);
            const int lb = globalLayerForType(b.type);
            if (la != lb) return la < lb;
            return a.id < b.id;
        });

        const int orphanCols = (orphanNodes.size() >= 10) ? 5 : 4;
        const qreal startTopY = hasConnected ? std::round(maxConnectedBottom + kOrphanGapY) : 0.0;
        const qreal pitchX = static_cast<qreal>(kNodeW) + kOrphanGapX;

        for (int i = 0; i < orphanNodes.size(); ++i) {
            const int col = i % orphanCols;
            const int row = i / orphanCols;
            const qreal x = std::round(col * pitchX);
            const qreal y = std::round(startTopY + kHalfNodeH + row * kCardPitchY);
            positions.insert(orphanNodes[i].id, QPointF(x, y));
            rankOf.insert(orphanNodes[i].id, col);
        }

        const int colsUsed = std::min<int>(orphanNodes.size(), orphanCols);
        const qreal sectionW = colsUsed * kNodeW + std::max(0, colsUsed - 1) * kOrphanGapX;
        headers.append({tr("Unlinked / Orphan Artifacts (%1)").arg(orphanNodes.size()),
                        QPointF(-kHalfNodeW, startTopY - kHeaderOffsetY),
                        sectionW, true});
    }

    buildScene(artifacts, canonEdges, positions, rankOf, headers, focusArtifactId);
}

// ===========================================================================
// Scene Builder + Shared-Trunk Orthogonal Bus & Obstacle-Avoiding Routing
// ===========================================================================
void TraceabilityGraphWidget::buildScene(const QList<IndexedArtifactSummary>& visibleArtifacts,
                                         const QList<CanonicalEdge>& canonicalEdges,
                                         const QHash<QString, QPointF>& positions,
                                         const QHash<QString, int>& columnOf,
                                         const QList<ClusterHeaderSpec>& headers,
                                         const QString& focusArtifactId) {
    m_suppressSelectionSignal = true;
    m_scene->clear();
    m_nodeItems.clear();
    m_edgeItems.clear();
    m_groupItems.clear();
    m_focusArtifactId = focusArtifactId;
    m_hoveredArtifactId.clear();

    // Floating clean cluster headers
    for (const auto& h : headers) {
        auto* grp = new GraphGroupItem(h.title, h.anchorTopLeft, h.width, h.isSectionDivider);
        m_scene->addItem(grp);
        m_groupItems.append(grp);
    }

    QHash<QString, IndexedArtifactSummary> byId;
    for (const auto& a : visibleArtifacts) {
        byId.insert(a.id, a);
    }

    QHash<QString, int> incomingCount;
    QHash<QString, int> outgoingCount;
    QSet<QString> suspectNodes;
    for (const auto& e : canonicalEdges) {
        outgoingCount[e.visualSource] += 1;
        incomingCount[e.visualTarget] += 1;
        if (e.anySuspect || e.anyBroken) {
            suspectNodes.insert(e.visualSource);
            suspectNodes.insert(e.visualTarget);
        }
    }

    // Create crisp integer-snapped artifact cards
    for (const auto& a : visibleArtifacts) {
        const bool isFocus = (!focusArtifactId.isEmpty() && a.id == focusArtifactId);
        const bool hasSuspect = suspectNodes.contains(a.id) || a.suspectLinkCount > 0;
        const QString dispId = resolveDisplayId(a);
        const QString projLbl = resolveProjectLabel(a.projectPath);
        auto* node = new GraphNodeItem(this, a, dispId, projLbl,
                                       incomingCount.value(a.id, 0),
                                       outgoingCount.value(a.id, 0),
                                       hasSuspect,
                                       isFocus,
                                       m_displayMode,
                                       false);
        const QPointF p = positions.value(a.id, QPointF(0.0, 0.0));
        node->setPos(std::round(p.x()), std::round(p.y()));
        m_scene->addItem(node);
        m_nodeItems.insert(a.id, node);
    }

    // Create placeholder cards for broken missing targets
    for (const auto& e : canonicalEdges) {
        const QString& targetId = e.visualTarget;
        if (!m_nodeItems.contains(targetId) && positions.contains(targetId)) {
            IndexedArtifactSummary missing;
            missing.id = targetId;
            missing.type = e.primaryLink.targetType;
            missing.projectPath = e.primaryLink.targetProject;
            missing.title = e.primaryLink.targetTitle.isEmpty() ? tr("Missing Target Artifact")
                                                                : e.primaryLink.targetTitle;
            missing.status = tr("Missing");
            const QString dispId = resolveDisplayId(missing);
            auto* node = new GraphNodeItem(this, missing, dispId, tr("Missing Targets"),
                                           incomingCount.value(targetId, 0),
                                           0,
                                           true,
                                           false,
                                           m_displayMode,
                                           true);
            const QPointF p = positions.value(targetId);
            node->setPos(std::round(p.x()), std::round(p.y()));
            m_scene->addItem(node);
            m_nodeItems.insert(targetId, node);
        }
    }

    // Collect exact node rects & per-column geometry for obstacle-free bus routing
    // (Skip unranked orphan nodes so their bottom grid X-coords never pollute column 0 bounds.)
    QHash<QString, QRectF> nodeRects;
    QHash<int, QList<QRectF>> colRects;
    QHash<int, qreal> colLeftX;
    QHash<int, qreal> colRightX;

    for (auto it = m_nodeItems.cbegin(); it != m_nodeItems.cend(); ++it) {
        const QRectF r = it.value()->sceneNodeRect();
        nodeRects.insert(it.key(), r);
        if (!columnOf.contains(it.key())) continue;
        const int c = columnOf.value(it.key());
        colRects[c].append(r);
        if (!colLeftX.contains(c) || r.left() < colLeftX[c]) colLeftX[c] = r.left();
        if (!colRightX.contains(c) || r.right() > colRightX[c]) colRightX[c] = r.right();
    }

    auto safeClamp = [](qreal v, qreal lo, qreal hi) -> qreal {
        if (hi < lo) return (lo + hi) * 0.5;
        return std::clamp(v, lo, hi);
    };

    // -----------------------------------------------------------------------
    // Shared-Trunk Vertical Bus X-Allocation (Interval-Colored per Inter-Column Gutter)
    // -----------------------------------------------------------------------
    // Group vertical bus requests by gutter index g (between column g and column g + 1)
    struct BusRequest {
        QString ownerKey; // source node id (shared trunk!)
        qreal minY = 0.0;
        qreal maxY = 0.0;
    };
    QHash<int, QHash<QString, QPair<qreal, qreal>>> gutterSourceSpans;

    for (const auto& e : canonicalEdges) {
        if (!nodeRects.contains(e.visualSource) || !nodeRects.contains(e.visualTarget)) continue;
        if (e.visualSource == e.visualTarget) continue;
        const int cU = columnOf.value(e.visualSource, 0);
        const int cV = columnOf.value(e.visualTarget, 0);
        const qreal y1 = std::round(nodeRects[e.visualSource].center().y());
        const qreal y2 = std::round(nodeRects[e.visualTarget].center().y());

        if (cV == cU + 1 && std::abs(y2 - y1) > 1.0) {
            auto& spans = gutterSourceSpans[cU];
            if (!spans.contains(e.visualSource)) {
                spans.insert(e.visualSource, {std::min(y1, y2), std::max(y1, y2)});
            } else {
                spans[e.visualSource].first = std::min(spans[e.visualSource].first, std::min(y1, y2));
                spans[e.visualSource].second = std::max(spans[e.visualSource].second, std::max(y1, y2));
            }
        }
    }

    // Assign interval-colored busX slots in each gutter so non-overlapping trunks share the center
    // and overlapping trunks sit neatly separated by 10px
    QHash<int, QHash<QString, qreal>> sharedBusX;
    for (auto gIt = gutterSourceSpans.cbegin(); gIt != gutterSourceSpans.cend(); ++gIt) {
        const int g = gIt.key();
        const qreal gLeft = colRightX.value(g, g * kColSpacing + kHalfNodeW) + 18.0;
        const qreal gRight = colLeftX.value(g + 1, (g + 1) * kColSpacing - kHalfNodeW) - 18.0;
        const qreal gMid = std::round((gLeft + gRight) * 0.5);

        QVector<BusRequest> reqs;
        for (auto sIt = gIt.value().cbegin(); sIt != gIt.value().cend(); ++sIt) {
            reqs.append({sIt.key(), sIt.value().first, sIt.value().second});
        }
        std::sort(reqs.begin(), reqs.end(), [](const BusRequest& a, const BusRequest& b) {
            if (std::abs(a.minY - b.minY) > 0.5) return a.minY < b.minY;
            return a.maxY < b.maxY;
        });

        // Greedy interval coloring
        QVector<QVector<QPair<qreal, qreal>>> lanes;
        QHash<QString, int> laneOf;
        for (const auto& req : reqs) {
            int chosen = -1;
            for (int l = 0; l < lanes.size(); ++l) {
                bool conflict = false;
                for (const auto& iv : lanes[l]) {
                    if (!(req.maxY + 6.0 < iv.first || req.minY - 6.0 > iv.second)) {
                        conflict = true;
                        break;
                    }
                }
                if (!conflict) {
                    chosen = l;
                    break;
                }
            }
            if (chosen < 0) {
                chosen = lanes.size();
                lanes.emplaceBack();
            }
            lanes[chosen].append({req.minY, req.maxY});
            laneOf.insert(req.ownerKey, chosen);
        }

        const int numLanes = std::max(1, static_cast<int>(lanes.size()));
        const qreal laneStep = (numLanes > 1)
            ? std::min(11.0, std::max(6.0, (gRight - gLeft) / static_cast<qreal>(numLanes)))
            : 0.0;
        for (auto lIt = laneOf.cbegin(); lIt != laneOf.cend(); ++lIt) {
            const qreal centered = static_cast<qreal>(lIt.value()) - (static_cast<qreal>(numLanes - 1) * 0.5);
            const qreal bx = std::round(safeClamp(gMid + centered * laneStep, gLeft, gRight));
            sharedBusX[g].insert(lIt.key(), bx);
        }
    }

    // Helper: check if horizontal segment at y crosses any card in columns (cStart .. cEnd inclusive)
    auto isHorizontalClear = [&](int cStart, int cEnd, qreal y) -> bool {
        const qreal margin = 9.0;
        for (int c = cStart; c <= cEnd; ++c) {
            for (const QRectF& r : colRects.value(c)) {
                if (y >= r.top() - margin && y <= r.bottom() + margin) {
                    return false;
                }
            }
        }
        return true;
    };

    // Helper: find nearest obstacle-free horizontal corridor across columns (cStart .. cEnd)
    QHash<int, int> corridorUsage; // bucketized Y -> count for parallel lane staggering
    auto findClearCorridorY = [&](int cStart, int cEnd, qreal preferredY) -> qreal {
        QVector<QPair<qreal, qreal>> blocked;
        const qreal margin = 10.0;
        for (int c = cStart; c <= cEnd; ++c) {
            for (const QRectF& r : colRects.value(c)) {
                blocked.append({r.top() - margin, r.bottom() + margin});
            }
        }
        if (blocked.isEmpty()) return std::round(preferredY);

        std::sort(blocked.begin(), blocked.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });
        QVector<QPair<qreal, qreal>> merged;
        for (const auto& iv : blocked) {
            if (merged.isEmpty() || iv.first > merged.last().second) {
                merged.append(iv);
            } else {
                merged.last().second = std::max(merged.last().second, iv.second);
            }
        }

        QVector<QPair<qreal, qreal>> candidates; // {y, halfWidthAvailable}
        // Above topmost obstacle
        candidates.append({merged.first().first - 14.0, 200.0});
        // Gaps between merged obstacle intervals
        for (int i = 0; i + 1 < merged.size(); ++i) {
            const qreal gapH = merged[i + 1].first - merged[i].second;
            if (gapH >= 8.0) {
                const qreal mid = (merged[i].second + merged[i + 1].first) * 0.5;
                candidates.append({mid, gapH * 0.5});
            }
        }
        // Below bottommost obstacle
        candidates.append({merged.last().second + 14.0, 200.0});

        qreal bestY = candidates.first().first;
        qreal bestAvail = candidates.first().second;
        qreal bestDist = std::abs(bestY - preferredY);
        for (const auto& cand : candidates) {
            const qreal d = std::abs(cand.first - preferredY);
            if (d < bestDist) {
                bestDist = d;
                bestY = cand.first;
                bestAvail = cand.second;
            }
        }

        const int bucket = static_cast<int>(std::llround(bestY / 16.0));
        const int used = corridorUsage[bucket]++;
        qreal offset = 0.0;
        if (used > 0) {
            const int step = ((used + 1) / 2) * 8;
            const qreal rawOff = (used % 2 == 1) ? static_cast<qreal>(step) : -static_cast<qreal>(step);
            if (bestAvail >= 50.0) {
                // Above/below bounds: expand outward away from cards
                offset = (bestY < merged.first().first) ? -static_cast<qreal>(used * 9)
                                                        : static_cast<qreal>(used * 9);
            } else {
                const qreal maxOff = std::max(0.0, bestAvail - 2.0);
                offset = safeClamp(rawOff, -maxOff, maxOff);
            }
        }
        return std::round(bestY + offset);
    };

    // Track per-column same-column lane count & long-span exit offsets
    QHash<int, int> sameColLaneCount;
    QHash<int, int> longSpanExitCount;
    QHash<int, int> longSpanEntryCount;

    // -----------------------------------------------------------------------
    // Build All GraphEdgeItems
    // -----------------------------------------------------------------------
    for (const auto& e : canonicalEdges) {
        if (!nodeRects.contains(e.visualSource) || !nodeRects.contains(e.visualTarget)) continue;
        const QRectF srcR = nodeRects[e.visualSource];
        const QRectF dstR = nodeRects[e.visualTarget];
        const int cU = columnOf.value(e.visualSource, 0);
        const int cV = columnOf.value(e.visualTarget, 0);

        const qreal y1 = std::round(srcR.center().y());
        const qreal y2 = std::round(dstR.center().y());

        QVector<QPointF> pts;
        QPointF arrowDir(1.0, 0.0);
        QPointF labelPos((srcR.right() + dstR.left()) * 0.5, (y1 + y2) * 0.5);

        if (e.visualSource == e.visualTarget) {
            // Case 1: Orthogonal self-loop above top border
            const qreal topY = std::round(srcR.top() - 24.0);
            const qreal cx = std::round(srcR.center().x());
            pts << QPointF(cx - 20.0, srcR.top())
                << QPointF(cx - 20.0, topY)
                << QPointF(cx + 20.0, topY)
                << QPointF(cx + 20.0, srcR.top());
            arrowDir = QPointF(0.0, 1.0);
            labelPos = QPointF(cx, topY - 10.0);
        } else if (cV == cU + 1) {
            // Case 2: Adjacent forward edge -> Shared-Trunk Orthogonal Bus Routing!
            if (std::abs(y2 - y1) <= 1.0) {
                // Perfectly aligned horizontal arrow
                pts << QPointF(srcR.right(), y1)
                    << QPointF(dstR.left(), y1);
                labelPos = QPointF(std::round((srcR.right() + dstR.left()) * 0.5), y1);
            } else {
                const qreal gMid = std::round((srcR.right() + dstR.left()) * 0.5);
                const qreal busX = sharedBusX.value(cU).value(e.visualSource, gMid);
                pts << QPointF(srcR.right(), y1)
                    << QPointF(busX, y1)
                    << QPointF(busX, y2)
                    << QPointF(dstR.left(), y2);
                // Place label on final horizontal entry arm so sibling branches never overlap labels
                labelPos = QPointF(std::round((busX + dstR.left()) * 0.5), y2);
            }
            arrowDir = QPointF(1.0, 0.0);
        } else if (cV > cU + 1) {
            // Case 3: Long-span forward edge -> Obstacle-Avoiding Corridor Routing!
            const qreal outLeft = colRightX.value(cU, srcR.right()) + 16.0;
            const qreal outRight = colLeftX.value(cU + 1, srcR.right() + kColGap) - 16.0;
            const int outSlot = longSpanExitCount[cU]++;
            const qreal busOutX = std::round(safeClamp(outLeft + 10.0 + (outSlot % 5) * 9.0, outLeft, outRight));

            const qreal inLeft = colRightX.value(cV - 1, dstR.left() - kColGap) + 16.0;
            const qreal inRight = colLeftX.value(cV, dstR.left()) - 16.0;
            const int inSlot = longSpanEntryCount[cV]++;
            const qreal busInX = std::round(safeClamp(inRight - 10.0 - (inSlot % 5) * 9.0, inLeft, inRight));

            if (isHorizontalClear(cU + 1, cV - 1, y2)) {
                pts << QPointF(srcR.right(), y1)
                    << QPointF(busOutX, y1)
                    << QPointF(busOutX, y2)
                    << QPointF(dstR.left(), y2);
                labelPos = QPointF(std::round((busOutX + dstR.left()) * 0.5), y2);
            } else if (isHorizontalClear(cU + 1, cV - 1, y1)) {
                pts << QPointF(srcR.right(), y1)
                    << QPointF(busInX, y1)
                    << QPointF(busInX, y2)
                    << QPointF(dstR.left(), y2);
                labelPos = QPointF(std::round((srcR.right() + busInX) * 0.5), y1);
            } else {
                const qreal corrY = findClearCorridorY(cU + 1, cV - 1, (y1 + y2) * 0.5);
                pts << QPointF(srcR.right(), y1)
                    << QPointF(busOutX, y1)
                    << QPointF(busOutX, corrY)
                    << QPointF(busInX, corrY)
                    << QPointF(busInX, y2)
                    << QPointF(dstR.left(), y2);
                labelPos = QPointF(std::round((busOutX + busInX) * 0.5), corrY);
            }
            arrowDir = QPointF(1.0, 0.0);
        } else if (cV == cU) {
            // Case 4: Same-column edge -> clean right gutter outside all cards in column cU
            const int slot = sameColLaneCount[cU]++;
            const qreal laneX = std::round(colRightX.value(cU, srcR.right()) + 22.0 + (slot % 6) * 10.0);
            pts << QPointF(srcR.right(), y1)
                << QPointF(laneX, y1)
                << QPointF(laneX, y2)
                << QPointF(dstR.right(), y2);
            arrowDir = QPointF(-1.0, 0.0);
            labelPos = QPointF(laneX, std::round((y1 + y2) * 0.5));
        } else {
            // Case 5: Backward edge (cV < cU, true cycle back-edge) -> Obstacle-Avoiding
            if (cV == cU - 1) {
                const qreal gMid = std::round((dstR.right() + srcR.left()) * 0.5);
                pts << QPointF(srcR.left(), y1)
                    << QPointF(gMid, y1)
                    << QPointF(gMid, y2)
                    << QPointF(dstR.right(), y2);
                labelPos = QPointF(gMid, std::round((y1 + y2) * 0.5));
            } else {
                const qreal outX = std::round(colLeftX.value(cU, srcR.left()) - 20.0);
                const qreal inX = std::round(colRightX.value(cV, dstR.right()) + 20.0);
                const qreal corrY = findClearCorridorY(cV + 1, cU - 1, (y1 + y2) * 0.5);
                pts << QPointF(srcR.left(), y1)
                    << QPointF(outX, y1)
                    << QPointF(outX, corrY)
                    << QPointF(inX, corrY)
                    << QPointF(inX, y2)
                    << QPointF(dstR.right(), y2);
                labelPos = QPointF(std::round((outX + inX) * 0.5), corrY);
            }
            arrowDir = QPointF(-1.0, 0.0);
        }

        // Build clean rich tooltip using formatted display IDs
        const QString srcDisp = resolveDisplayIdById(e.visualSource, byId, e.primaryLink.sourceType, e.primaryLink.sourceProject);
        const QString dstDisp = resolveDisplayIdById(e.visualTarget, byId, e.primaryLink.targetType, e.primaryLink.targetProject);
        QString tip = QStringLiteral("<b>%1</b> —[%2]→ <b>%3</b>")
                          .arg(srcDisp.toHtmlEscaped(),
                               e.displayRelation.toHtmlEscaped(),
                               dstDisp.toHtmlEscaped());
        if (e.mergedLinks.size() > 1) {
            tip += QObject::tr("<br><span style='color:#64748B;'>(%1 reciprocal/merged links)</span>")
                       .arg(e.mergedLinks.size());
        }
        if (e.anyBroken) {
            tip += QObject::tr("<br><span style='color:#DC2626;'><b>✖ Broken link — target artifact not found</b></span>");
        } else if (e.anySuspect) {
            tip += QObject::tr("<br><span style='color:#D97706;'><b>⚠ Suspect link</b> (verified at %1, current %2)</span>")
                       .arg(formatVer(e.primaryLink.recordedVersion).toHtmlEscaped(),
                            formatVer(e.primaryLink.currentTargetVersion).toHtmlEscaped());
        } else if (!e.primaryLink.recordedVersion.isEmpty()) {
            tip += QObject::tr("<br>Verified at %1").arg(formatVer(e.primaryLink.recordedVersion).toHtmlEscaped());
        }

        auto* edgeItem = new GraphEdgeItem(e, pts, arrowDir, labelPos, tip, m_showAllEdgeLabels);
        m_scene->addItem(edgeItem);
        m_edgeItems.append(edgeItem);
    }

    const QRectF bounds = m_scene->itemsBoundingRect().adjusted(-60.0, -60.0, 60.0, 60.0);
    m_scene->setSceneRect(bounds);

    if (isVisible() && viewport()->width() > 20 && viewport()->height() > 20) {
        fitGraphToView();
        // Keep initial framing comfortably readable (>= 85% scale), centered on focus if wider
        if (transform().m11() < 0.85) {
            resetTransform();
            if (!focusArtifactId.isEmpty() && m_nodeItems.contains(focusArtifactId)) {
                centerOn(m_nodeItems.value(focusArtifactId));
            } else {
                centerOn(bounds.center());
            }
        }
        m_needsInitialFit = false;
    } else {
        m_needsInitialFit = true;
    }

    if (!focusArtifactId.isEmpty() && m_nodeItems.contains(focusArtifactId)) {
        m_nodeItems.value(focusArtifactId)->setSelected(true);
    }
    m_suppressSelectionSignal = false;
}

// ===========================================================================
// Full Upstream + Downstream Chain Highlight on Node Hover
// ===========================================================================
void TraceabilityGraphWidget::onNodeHovered(const QString& artifactId, bool entered) {
    if (entered) {
        m_hoveredArtifactId = artifactId;

        QHash<QString, QList<GraphEdgeItem*>> outEdges;
        QHash<QString, QList<GraphEdgeItem*>> inEdges;
        for (auto* edge : m_edgeItems) {
            outEdges[edge->visualSourceId()].append(edge);
            inEdges[edge->visualTargetId()].append(edge);
        }

        QSet<QString> chainNodes{artifactId};
        QSet<GraphEdgeItem*> chainEdges;

        // BFS downstream from hovered node
        {
            QQueue<QString> q;
            QSet<QString> visited{artifactId};
            q.enqueue(artifactId);
            while (!q.isEmpty()) {
                const QString cur = q.dequeue();
                for (auto* e : outEdges.value(cur)) {
                    chainEdges.insert(e);
                    const QString nxt = e->visualTargetId();
                    chainNodes.insert(nxt);
                    if (!visited.contains(nxt)) {
                        visited.insert(nxt);
                        q.enqueue(nxt);
                    }
                }
            }
        }

        // BFS upstream from hovered node
        {
            QQueue<QString> q;
            QSet<QString> visited{artifactId};
            q.enqueue(artifactId);
            while (!q.isEmpty()) {
                const QString cur = q.dequeue();
                for (auto* e : inEdges.value(cur)) {
                    chainEdges.insert(e);
                    const QString prev = e->visualSourceId();
                    chainNodes.insert(prev);
                    if (!visited.contains(prev)) {
                        visited.insert(prev);
                        q.enqueue(prev);
                    }
                }
            }
        }

        for (auto* edge : m_edgeItems) {
            edge->setOpacity(chainEdges.contains(edge) ? 1.0 : 0.22);
        }
        for (auto it = m_nodeItems.cbegin(); it != m_nodeItems.cend(); ++it) {
            it.value()->setOpacity(chainNodes.contains(it.key()) ? 1.0 : 0.22);
        }
    } else if (m_hoveredArtifactId == artifactId) {
        m_hoveredArtifactId.clear();
        for (auto* edge : m_edgeItems) edge->setOpacity(1.0);
        for (auto* node : m_nodeItems) node->setOpacity(1.0);
    }
}

void TraceabilityGraphWidget::onNodeDoubleClicked(const QString& artifactId) {
    if (!artifactId.isEmpty()) {
        emit nodeActivated(artifactId);
    }
}

void TraceabilityGraphWidget::onSceneSelectionChanged() {
    if (m_suppressSelectionSignal || !m_scene) return;
    const auto selected = m_scene->selectedItems();
    if (selected.isEmpty()) {
        emit selectionCleared();
        return;
    }

    // Prioritize node if selected, otherwise edge
    for (auto* item : selected) {
        if (auto* node = dynamic_cast<GraphNodeItem*>(item)) {
            emit nodeSelected(node->artifactId());
            return;
        }
    }
    for (auto* item : selected) {
        if (auto* edge = dynamic_cast<GraphEdgeItem*>(item)) {
            emit edgeSelected(edge->link());
            return;
        }
    }
}

} // namespace plm
