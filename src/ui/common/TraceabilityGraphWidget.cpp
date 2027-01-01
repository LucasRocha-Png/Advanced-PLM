#include "ui/common/TraceabilityGraphWidget.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/IconProvider.h"

#include <QApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QLinearGradient>
#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPair>
#include <QPolygonF>
#include <QQueue>
#include <QShowEvent>
#include <QStyleOptionGraphicsItem>
#include <QVarLengthArray>
#include <QVector>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace plm {

namespace {

// Exact integer card width and dynamic height geometry
constexpr int kNodeW = 240;
constexpr int kHalfNodeW = kNodeW / 2; // 120
constexpr int kCardBorderPad = 2;      // 1px outer border + 1px inner bevel
constexpr int kTitleBarH = 21;
constexpr int kFooterH = 18;
constexpr int kBodyPadX = 8;
constexpr int kBodyIconSize = 16;
constexpr int kBodyIconGap = 8;
constexpr int kBodyPadY = 6;
constexpr int kBodyTitleW = kNodeW - 2 * kCardBorderPad - 2 * kBodyPadX - kBodyIconSize - kBodyIconGap; // 196
constexpr int kMinNodeH = 76;

constexpr qreal kColGap = 152.0;
constexpr qreal kColSpacing = static_cast<qreal>(kNodeW) + kColGap; // 392
constexpr qreal kCardGapY = 12.0;
constexpr qreal kGroupOuterGapY = 18.0;
constexpr qreal kOrphanGapY = 64.0;
constexpr qreal kOrphanGapX = 24.0;
constexpr qreal kMinScale = 0.15;
constexpr qreal kMaxScale = 3.0;

constexpr int kGridSpacing = 12;
constexpr int kGroupPadX = 12;
constexpr int kGroupPadBottom = 12;
constexpr int kGroupTitleGap = 10;
constexpr int kGroupTitleInsetX = 10;

struct GraphTheme {
    bool dark = false;
    QColor canvasBg;
    QColor canvasDot;
    QColor groupShadow;
    QColor groupHighlight;
    QColor groupTitle;
    QColor groupDividerTitle;
    QColor cardBorder;
    QColor cardFocusBorder;
    QColor cardHoverBorder;
    QColor cardBevelLight;
    QColor cardBevelDark;
    QColor titleBarTop;
    QColor titleBarBottom;
    QColor titleBarSep;
    QColor bodyBg;
    QColor bodyText;
    QColor footerBg;
    QColor footerSep;
    QColor footerText;
    QColor edgeLabelBg;
    QColor edgeLabelBevelLight;
    QColor edgeLabelBevelDark;
};

GraphTheme makeGraphTheme(const QPalette& pal) {
    GraphTheme t;
    t.dark = pal.color(QPalette::Base).lightness() < 128;
    if (t.dark) {
        t.canvasBg = QColor(QStringLiteral("#22252A"));
        t.canvasDot = QColor(QStringLiteral("#4B525E"));
        t.groupShadow = QColor(QStringLiteral("#111317"));
        t.groupHighlight = QColor(QStringLiteral("#3B4049"));
        t.groupTitle = QColor(QStringLiteral("#E2E8F0"));
        t.groupDividerTitle = QColor(QStringLiteral("#94A3B8"));
        t.cardBorder = QColor(QStringLiteral("#101216"));
        t.cardFocusBorder = QColor(QStringLiteral("#93C5FD"));
        t.cardHoverBorder = QColor(QStringLiteral("#60A5FA"));
        t.cardBevelLight = QColor(255, 255, 255, 55);
        t.cardBevelDark = QColor(0, 0, 0, 145);
        t.titleBarTop = QColor(QStringLiteral("#162C56"));
        t.titleBarBottom = QColor(QStringLiteral("#21407A"));
        t.titleBarSep = QColor(QStringLiteral("#0E1D3B"));
        t.bodyBg = pal.base().color();
        t.bodyText = pal.text().color();
        t.footerBg = QColor(QStringLiteral("#2E3238"));
        t.footerSep = QColor(QStringLiteral("#1B1E23"));
        t.footerText = QColor(QStringLiteral("#CBD5E1"));
        t.edgeLabelBg = QColor(QStringLiteral("#2B2F36"));
        t.edgeLabelBevelLight = QColor(QStringLiteral("#464C56"));
        t.edgeLabelBevelDark = QColor(QStringLiteral("#16181C"));
    } else {
        t.canvasBg = QColor(QStringLiteral("#D8D8D4"));
        t.canvasDot = QColor(QStringLiteral("#9A9A96"));
        t.groupShadow = QColor(QStringLiteral("#969692"));
        t.groupHighlight = QColor(QStringLiteral("#F4F4F2"));
        t.groupTitle = QColor(QStringLiteral("#1E293B"));
        t.groupDividerTitle = QColor(QStringLiteral("#475569"));
        t.cardBorder = QColor(QStringLiteral("#4B5563"));
        t.cardFocusBorder = QColor(QStringLiteral("#0F172A"));
        t.cardHoverBorder = QColor(QStringLiteral("#1D4ED8"));
        t.cardBevelLight = QColor(255, 255, 255, 175);
        t.cardBevelDark = QColor(0, 0, 0, 90);
        t.titleBarTop = QColor(QStringLiteral("#10246E"));
        t.titleBarBottom = QColor(QStringLiteral("#10246E"));
        t.titleBarSep = QColor(QStringLiteral("#091542"));
        t.bodyBg = pal.base().color();
        t.bodyText = pal.text().color();
        t.footerBg = QColor(QStringLiteral("#D6D6D2"));
        t.footerSep = QColor(QStringLiteral("#B0B0AA"));
        t.footerText = QColor(QStringLiteral("#374151"));
        t.edgeLabelBg = QColor(QStringLiteral("#F4F4F0"));
        t.edgeLabelBevelLight = QColor(255, 255, 255);
        t.edgeLabelBevelDark = QColor(QStringLiteral("#B8B8B0"));
    }
    return t;
}

QColor statusDotColor(const QString& status, bool isMissing, bool hasSuspect) {
    if (isMissing) return QColor(QStringLiteral("#DC2626"));
    const QString s = status.trimmed().toLower();
    if (s == QLatin1String("blocked") || s == QLatin1String("failed") || s == QLatin1String("fail") ||
        s == QLatin1String("rejected") || s == QLatin1String("critical")) {
        return QColor(QStringLiteral("#DC2626"));
    }
    if (s == QLatin1String("implemented") || s == QLatin1String("approved") || s == QLatin1String("done") ||
        s == QLatin1String("closed") || s == QLatin1String("passed") || s == QLatin1String("pass") ||
        s == QLatin1String("verified") || s == QLatin1String("released") ||
        s == QLatin1String("mitigated") || s == QLatin1String("completed")) {
        return QColor(QStringLiteral("#16A34A"));
    }
    if (s == QLatin1String("inreview") || s == QLatin1String("in review") ||
        s == QLatin1String("inprogress") || s == QLatin1String("in progress") ||
        s == QLatin1String("active") || s == QLatin1String("open") ||
        s == QLatin1String("accepted")) {
        return QColor(QStringLiteral("#2563EB"));
    }
    if (hasSuspect || s == QLatin1String("draft") || s == QLatin1String("pending") ||
        s == QLatin1String("conditionalpass") || s == QLatin1String("mitigating")) {
        return QColor(QStringLiteral("#D97706"));
    }
    return QColor(QStringLiteral("#64748B"));
}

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

struct TitleWrapLayout {
    int height = 0;
    int flags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
};

TitleWrapLayout measureTitleWrap(const QString& rawTitle) {
    const QString titleText = rawTitle.trimmed().isEmpty() ? QObject::tr("(Untitled)") : rawTitle;
    const QFont titleFont = makeGraphFont(0, true);
    const QFontMetrics fm(titleFont);

    int flags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
    QRect bounds = fm.boundingRect(QRect(0, 0, kBodyTitleW, 4000), flags, titleText);
    if (bounds.width() > kBodyTitleW) {
        flags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWrapAnywhere;
        bounds = fm.boundingRect(QRect(0, 0, kBodyTitleW, 4000), flags, titleText);
    }
    return {std::max(kBodyIconSize + 2, bounds.height() + 2), flags};
}

int computeNodeHeight(const QString& rawTitle) {
    const TitleWrapLayout layout = measureTitleWrap(rawTitle);
    const int bodyH = kBodyPadY + layout.height + kBodyPadY;
    int totalH = kCardBorderPad + kTitleBarH + 1 + bodyH + 1 + kFooterH + kCardBorderPad;
    if (totalH % 2 != 0) {
        ++totalH;
    }
    return std::max(kMinNodeH, totalH);
}

void drawPinIndicator(QPainter* painter, const QRect& box, const QColor& color) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const qreal cx = box.center().x();
    const qreal cy = box.center().y();
    // Crisp tilted engineering pushpin / diamond marker
    QPolygonF head;
    head << QPointF(cx - 1.5, cy - 4.5)
         << QPointF(cx + 4.0, cy - 1.5)
         << QPointF(cx + 1.5, cy + 1.0)
         << QPointF(cx - 2.5, cy - 1.0);
    painter->setPen(QPen(color, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(color);
    painter->drawPolygon(head);
    painter->drawLine(QPointF(cx - 0.5, cy + 0.2), QPointF(cx - 4.0, cy + 4.5));
    painter->restore();
}

void drawWarningTriangle(QPainter* painter, const QRect& box, bool darkMode) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const qreal l = box.left() + 0.5;
    const qreal r = box.right() + 0.5;
    const qreal t = box.top() + 0.5;
    const qreal b = box.bottom() + 0.5;
    const qreal cx = (l + r) * 0.5;
    QPolygonF tri;
    tri << QPointF(cx, t) << QPointF(r, b) << QPointF(l, b);
    painter->setPen(QPen(darkMode ? QColor(QStringLiteral("#92400E")) : QColor(QStringLiteral("#78350F")),
                         1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter->setBrush(QColor(QStringLiteral("#F59E0B")));
    painter->drawPolygon(tri);

    painter->setPen(QPen(QColor(QStringLiteral("#1F2937")), 1.25, Qt::SolidLine, Qt::RoundCap));
    const qreal topBang = t + (b - t) * 0.34;
    const qreal botBang = t + (b - t) * 0.66;
    painter->drawLine(QPointF(cx, topBang), QPointF(cx, botBang));
    painter->drawPoint(QPointF(cx, t + (b - t) * 0.84));
    painter->restore();
}

void drawBrokenMark(QPainter* painter, const QRect& box) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setPen(QPen(QColor(QStringLiteral("#991B1B")), 1.0));
    painter->setBrush(QColor(QStringLiteral("#DC2626")));
    painter->drawEllipse(r);
    painter->setPen(QPen(Qt::white, 1.3, Qt::SolidLine, Qt::RoundCap));
    const qreal m = 2.6;
    painter->drawLine(QPointF(r.left() + m, r.top() + m), QPointF(r.right() - m, r.bottom() - m));
    painter->drawLine(QPointF(r.right() - m, r.top() + m), QPointF(r.left() + m, r.bottom() - m));
    painter->restore();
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
    case ArtifactType::TestBuild:
    case ArtifactType::TestExecution:
        return 2;
    case ArtifactType::FmeaAnalysis:
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaMitigation:
        return 3;
    case ArtifactType::WikiPage:
    case ArtifactType::Milestone:
    case ArtifactType::Sprint:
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

constexpr int kHeaderIconSize = 14;
constexpr int kHeaderIconGap  = 5;

QString formatHeaderDisplayTitle(const QString& title,
                                 TraceabilityGraphWidget::HeaderDirection dir,
                                 int hopCount) {
    if (dir != TraceabilityGraphWidget::HeaderDirection::None && hopCount > 1) {
        return QStringLiteral("(%1) %2").arg(hopCount).arg(title);
    }
    return title;
}

struct GroupTitleLayout {
    QString displayTitle;
    int firstLineH = 16;
    int textWidth = 60;
    int textHeight = 16;
    int totalHeight = 16;
    int iconAdvance = 0;
};

GroupTitleLayout computeGroupTitleLayout(const QString& title,
                                         qreal contentWidth,
                                         TraceabilityGraphWidget::HeaderDirection dir,
                                         int hopCount) {
    const QFont hdrFont = makeGraphFont(0, true);
    const QFontMetrics fm(hdrFont);

    const int groupW = static_cast<int>(std::max(120.0, std::round(contentWidth))) + 2 * kGroupPadX;
    const int iconAdvance = (dir != TraceabilityGraphWidget::HeaderDirection::None)
        ? (kHeaderIconSize + kHeaderIconGap)
        : 0;
    const int maxTextW = std::max(60, groupW - 2 * kGroupTitleInsetX - iconAdvance);
    const QString displayTitle = formatHeaderDisplayTitle(title, dir, hopCount);

    const QRect textBounds = fm.boundingRect(
        QRect(0, 0, maxTextW, 2000),
        Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
        displayTitle);

    GroupTitleLayout out;
    out.displayTitle = displayTitle;
    out.firstLineH = std::max(kHeaderIconSize, fm.height());
    out.textWidth = std::min(maxTextW, std::max(24, textBounds.width() + 2));
    out.textHeight = std::max(kHeaderIconSize, textBounds.height());
    out.totalHeight = out.textHeight;
    out.iconAdvance = iconAdvance;
    return out;
}

} // namespace

// ===========================================================================
// GraphGroupItem (Classic Qt QGroupBox etched double-line groove container)
// ===========================================================================
class GraphGroupItem : public QGraphicsItem {
public:
    GraphGroupItem(const QString& title,
                   const QRectF& contentRect,
                   bool isSectionDivider,
                   TraceabilityGraphWidget::HeaderDirection direction,
                   int hopCount,
                   const QString& tooltip)
        : m_title(title),
          m_titleLayout(computeGroupTitleLayout(title, contentRect.width(), direction, hopCount)),
          m_isSectionDivider(isSectionDivider),
          m_direction(direction),
          m_hopCount(hopCount) {
        const qreal itemLeft = std::round(contentRect.left() - kGroupPadX);
        const qreal itemTop = std::round(contentRect.top() - kGroupTitleGap - m_titleLayout.totalHeight);
        m_width = std::round(contentRect.width() + 2.0 * kGroupPadX);
        m_frameTop = static_cast<int>(std::round(m_titleLayout.firstLineH * 0.5));
        m_frameBottom = static_cast<int>(std::round(
            m_titleLayout.totalHeight + kGroupTitleGap + contentRect.height() + kGroupPadBottom));
        m_height = static_cast<qreal>(m_frameBottom + 1);

        setPos(itemLeft, itemTop);
        setZValue(-10.0);
        setFlag(QGraphicsItem::ItemIsSelectable, false);
        setAcceptedMouseButtons(Qt::NoButton);
        if (!tooltip.isEmpty()) {
            setToolTip(tooltip);
        }
    }

    QRectF boundingRect() const override {
        return QRectF(0.0, 0.0, m_width + 1.0, m_height + 1.0);
    }

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override {
        const QPalette pal = widget ? widget->palette() : QApplication::palette();
        const GraphTheme theme = makeGraphTheme(pal);

        const int wInt = static_cast<int>(m_width);
        const int frameH = std::max(8, m_frameBottom - m_frameTop + 1);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setBrush(Qt::NoBrush);

        // Classic Qt QGroupBox thin etched double-line groove rectangle (outer shadow + inner highlight)
        painter->setPen(QPen(theme.groupShadow, 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter->drawRect(0, m_frameTop, wInt - 2, frameH - 2);
        painter->setPen(QPen(theme.groupHighlight, 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter->drawRect(1, m_frameTop + 1, wInt - 2, frameH - 2);

        // Cleanly break the top border line behind the title (+ icon)
        const int breakX = kGroupTitleInsetX - 4;
        const int maxBreakW = std::max(24, wInt - breakX - 6);
        const int breakW = std::min(maxBreakW, m_titleLayout.iconAdvance + m_titleLayout.textWidth + 8);
        const int breakH = m_titleLayout.totalHeight + 2;
        painter->fillRect(QRect(breakX, 0, breakW, breakH), theme.canvasBg);

        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::TextAntialiasing, true);
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

        int textX = kGroupTitleInsetX;
        if (m_direction != TraceabilityGraphWidget::HeaderDirection::None) {
            const QIcon dirIcon = (m_direction == TraceabilityGraphWidget::HeaderDirection::Upstream)
                ? IconProvider::upstream()
                : IconProvider::downstream();
            if (!dirIcon.isNull()) {
                const int iconY = std::max(0, (m_titleLayout.firstLineH - kHeaderIconSize) / 2);
                dirIcon.paint(painter, QRect(kGroupTitleInsetX, iconY, kHeaderIconSize, kHeaderIconSize));
            }
            textX += m_titleLayout.iconAdvance;
        }

        const int textW = std::max(40, wInt - textX - kGroupTitleInsetX);
        painter->setFont(makeGraphFont(0, true));
        painter->setPen(m_isSectionDivider ? theme.groupDividerTitle : theme.groupTitle);
        painter->drawText(QRect(textX, 0, textW, m_titleLayout.totalHeight + 2),
                          Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                          m_titleLayout.displayTitle);

        painter->restore();
        Q_UNUSED(option);
    }

private:
    QString m_title;
    GroupTitleLayout m_titleLayout;
    qreal m_width = kNodeW + 2 * kGroupPadX;
    qreal m_height = 48.0;
    int m_frameTop = 8;
    int m_frameBottom = 46;
    bool m_isSectionDivider = false;
    TraceabilityGraphWidget::HeaderDirection m_direction = TraceabilityGraphWidget::HeaderDirection::None;
    int m_hopCount = 0;
};

// ===========================================================================
// GraphNodeItem (Classic 3D Raised PLM Artifact Card with Dynamic Full-Wrap Height)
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
          m_height(computeNodeHeight(summary.title)),
          m_halfH(m_height / 2),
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
    QRect cardIntRect() const { return QRect(-kHalfNodeW, -m_halfH, kNodeW, m_height); }
    QRectF sceneNodeRect() const { return mapRectToScene(QRectF(cardIntRect())); }
    void setDisplayMode(TraceabilityGraphWidget::NodeDisplayMode mode) {
        if (m_displayMode != mode) {
            m_displayMode = mode;
            update();
        }
    }

    QRectF boundingRect() const override {
        return QRectF(-kHalfNodeW - 2.0, -m_halfH - 2.0, kNodeW + 4.0, m_height + 4.0);
    }

    QPainterPath shape() const override {
        QPainterPath p;
        p.addRect(QRectF(cardIntRect()));
        return p;
    }

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override {
        const QPalette pal = widget ? widget->palette() : QApplication::palette();
        const GraphTheme theme = makeGraphTheme(pal);
        const QRect cardRect = cardIntRect();
        const QRect innerRect = cardRect.adjusted(1, 1, -1, -1);
        const bool selected = isSelected();

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);

        // Section rects inside inner 1px border (0px sharp corners throughout)
        const QRect titleBarRect(innerRect.left(), innerRect.top(), innerRect.width(), kTitleBarH);
        const int titleSepY = titleBarRect.bottom() + 1;
        const int bodyTop = titleSepY + 1;
        const int footerTop = innerRect.bottom() - kFooterH + 1;
        const int footerSepY = footerTop - 1;
        const int bodyH = std::max(1, footerSepY - bodyTop);
        const QRect bodyRect(innerRect.left(), bodyTop, innerRect.width(), bodyH);
        const QRect footerRect(innerRect.left(), footerTop, innerRect.width(), kFooterH);

        // 1. Classic Dark-Navy Title Bar (vertical gradient)
        QLinearGradient titleGrad(titleBarRect.topLeft(), titleBarRect.bottomLeft());
        if (m_isMissing) {
            titleGrad.setColorAt(0.0, QColor(QStringLiteral("#7F1D1D")));
            titleGrad.setColorAt(1.0, QColor(QStringLiteral("#991B1B")));
        } else {
            titleGrad.setColorAt(0.0, theme.titleBarTop);
            titleGrad.setColorAt(1.0, theme.titleBarBottom);
        }
        painter->fillRect(titleBarRect, titleGrad);

        // Title bar bottom 1px separator
        painter->setPen(m_isMissing ? QColor(QStringLiteral("#450A0A")) : theme.titleBarSep);
        painter->drawLine(innerRect.left(), titleSepY, innerRect.right(), titleSepY);

        // 2. Clean Base Body
        painter->fillRect(bodyRect, theme.bodyBg);

        // 3. Classic Sunken/Gray Footer Strip + crisp 1px top hairline
        painter->setPen(theme.footerSep);
        painter->drawLine(innerRect.left(), footerSepY, innerRect.right(), footerSepY);
        painter->fillRect(footerRect, theme.footerBg);

        // 4. Inner 3D raised bevel (1px light top/left, 1px dark bottom/right)
        painter->setPen(theme.cardBevelLight);
        painter->drawLine(innerRect.left(), innerRect.top(), innerRect.right() - 1, innerRect.top());
        painter->drawLine(innerRect.left(), innerRect.top(), innerRect.left(), innerRect.bottom() - 1);
        painter->setPen(theme.cardBevelDark);
        painter->drawLine(innerRect.left(), innerRect.bottom(), innerRect.right(), innerRect.bottom());
        painter->drawLine(innerRect.right(), innerRect.top(), innerRect.right(), innerRect.bottom());

        // 5. Outer 1px crisp dark border (and prominent 2px dark focus border if current/selected)
        painter->setBrush(Qt::NoBrush);
        if (selected || m_isFocus) {
            const QColor focusCol = m_isMissing ? QColor(QStringLiteral("#DC2626")) : theme.cardFocusBorder;
            painter->setPen(QPen(focusCol, 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(cardRect.left(), cardRect.top(), cardRect.width() - 1, cardRect.height() - 1);
            painter->drawRect(cardRect.left() - 1, cardRect.top() - 1, cardRect.width() + 1, cardRect.height() + 1);
        } else if (m_isMissing) {
            painter->setPen(QPen(QColor(QStringLiteral("#DC2626")), 1.0, Qt::DashLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(cardRect.left(), cardRect.top(), cardRect.width() - 1, cardRect.height() - 1);
        } else if (m_hovered) {
            painter->setPen(QPen(theme.cardHoverBorder, 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(cardRect.left(), cardRect.top(), cardRect.width() - 1, cardRect.height() - 1);
        } else {
            painter->setPen(QPen(theme.cardBorder, 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawRect(cardRect.left(), cardRect.top(), cardRect.width() - 1, cardRect.height() - 1);
        }

        // Enable antialiasing for crisp icons, vector badges & text
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::TextAntialiasing, true);
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QIcon typeIcon = m_isMissing
            ? IconProvider::fmea()
            : IconProvider::artifactType(m_summary.type, m_summary.subType);
        const QString titleText = m_summary.title.trimmed().isEmpty()
            ? QObject::tr("(Untitled)")
            : m_summary.title;
        const QString verStr = formatVer(m_summary.version);
        const QString statusStr = m_isMissing ? QObject::tr("Missing") : m_summary.status.trimmed();

        const QFont idFont = makeGraphFont(-1, true);
        const QFont statusFont = makeGraphFont(-1, false);
        const QFont bodyFont = makeGraphFont(0, true);
        const QFont footerFont = makeGraphFont(-1, false);
        const QFontMetrics idFm(idFont);
        const QFontMetrics statusFm(statusFont);
        const QFontMetrics footerFm(footerFont);

        // --- Title Bar Content: Left = small icon + bold white ID | Right = crisp white status + pin ---
        const int tbPadX = 5;
        const int tbIconSize = 13;
        int tbLeft = titleBarRect.left() + tbPadX;
        if (!typeIcon.isNull()) {
            const int iconY = titleBarRect.top() + (titleBarRect.height() - tbIconSize) / 2;
            typeIcon.paint(painter, QRect(tbLeft, iconY, tbIconSize, tbIconSize));
            tbLeft += tbIconSize + 4;
        }

        int tbRight = titleBarRect.right() - tbPadX;
        if (m_isFocus) {
            const int pinSize = 10;
            const int pinY = titleBarRect.top() + (titleBarRect.height() - pinSize) / 2;
            const QRect pinRect(tbRight - pinSize, pinY, pinSize, pinSize);
            drawPinIndicator(painter, pinRect, QColor(QStringLiteral("#FDE68A")));
            tbRight -= pinSize + 4;
        }

        const int tbAvailW = std::max(32, tbRight - tbLeft);
        const int desiredIdW = idFm.horizontalAdvance(m_displayId);
        const int desiredStatusW = statusStr.isEmpty() ? 0 : statusFm.horizontalAdvance(statusStr);
        int statusW = 0;
        int idW = tbAvailW;
        if (desiredStatusW > 0) {
            const int maxStatusW = std::max(44, tbAvailW - std::min(desiredIdW, tbAvailW / 2) - 6);
            statusW = std::min(desiredStatusW, maxStatusW);
            idW = std::max(24, tbAvailW - statusW - 6);
        }

        painter->setFont(idFont);
        painter->setPen(Qt::white);
        painter->drawText(QRect(tbLeft, titleBarRect.top(), idW, titleBarRect.height()),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          idFm.elidedText(m_displayId, Qt::ElideRight, idW));

        if (statusW > 0) {
            painter->setFont(statusFont);
            painter->setPen(QColor(255, 255, 255, 240));
            painter->drawText(QRect(tbRight - statusW, titleBarRect.top(), statusW, titleBarRect.height()),
                              Qt::AlignRight | Qt::AlignVCenter,
                              statusFm.elidedText(statusStr, Qt::ElideRight, statusW));
        }

        // --- Body Content: Left = 16x16 icon | Right = Full wrapped title (NO elision) ---
        const int bodyIconX = bodyRect.left() + kBodyPadX;
        const int bodyIconY = bodyRect.top() + kBodyPadY + 1;
        if (!typeIcon.isNull()) {
            typeIcon.paint(painter, QRect(bodyIconX, bodyIconY, kBodyIconSize, kBodyIconSize));
        }

        const int bodyTitleX = bodyIconX + kBodyIconSize + kBodyIconGap;
        const int bodyTitleH = std::max(kBodyIconSize + 2, bodyRect.height() - 2 * kBodyPadY);
        const TitleWrapLayout wrapLayout = measureTitleWrap(titleText);
        painter->setFont(bodyFont);
        painter->setPen(theme.bodyText);
        painter->drawText(QRect(bodyTitleX, bodyRect.top() + kBodyPadY, kBodyTitleW, bodyTitleH),
                          wrapLayout.flags,
                          titleText);

        // --- Footer Strip: Colored square dot + non-redundant metadata (NO status word!) ---
        int ftLeft = footerRect.left() + 6;
        int ftRight = footerRect.right() - 6;

        // Crisp 6x6 colored square dot
        const int dotSize = 6;
        const int dotY = footerRect.top() + (footerRect.height() - dotSize) / 2;
        const QColor dotCol = statusDotColor(m_summary.status, m_isMissing, m_hasSuspect);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->fillRect(QRect(ftLeft, dotY, dotSize, dotSize), dotCol);
        painter->setPen(dotCol.darker(150));
        painter->drawRect(QRect(ftLeft, dotY, dotSize - 1, dotSize - 1));
        painter->restore();
        ftLeft += dotSize + 6;

        // Right-side suspect / orphan vector badge
        const bool isOrphan = (m_incomingCount == 0 && m_outgoingCount == 0);
        if (m_isMissing) {
            const int sz = 11;
            const int y = footerRect.top() + (footerRect.height() - sz) / 2;
            drawBrokenMark(painter, QRect(ftRight - sz, y, sz, sz));
            ftRight -= sz + 4;
        } else if (m_hasSuspect) {
            const int sz = 11;
            const int y = footerRect.top() + (footerRect.height() - sz) / 2;
            drawWarningTriangle(painter, QRect(ftRight - sz, y, sz, sz), theme.dark);
            ftRight -= sz + 4;
        }
        if (isOrphan && !m_isMissing) {
            const int sz = 8;
            const int y = footerRect.top() + (footerRect.height() - sz) / 2;
            painter->save();
            painter->setPen(QPen(theme.footerText, 1.1));
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(QRectF(ftRight - sz + 0.5, y + 0.5, sz - 1.0, sz - 1.0));
            painter->restore();
            ftRight -= sz + 4;
        }

        // Non-redundant metadata: ID ▪ v1.0 (or v1.0 ▪ Discipline in IdFirst mode if available)
        QStringList metaParts;
        const QString disc = m_summary.discipline.trimmed();
        if (m_displayMode == TraceabilityGraphWidget::NodeDisplayMode::IdFirst && !verStr.isEmpty() && !disc.isEmpty()) {
            metaParts << verStr << disc;
        } else {
            metaParts << m_displayId;
            if (!verStr.isEmpty()) metaParts << verStr;
            if (!disc.isEmpty()) metaParts << disc;
        }
        const QString footerText = metaParts.join(QStringLiteral("  \u25AA  "));
        const int ftAvail = std::max(24, ftRight - ftLeft);
        painter->setFont(footerFont);
        painter->setPen(m_isMissing ? QColor(QStringLiteral("#DC2626")) : theme.footerText);
        painter->drawText(QRect(ftLeft, footerRect.top(), ftAvail, footerRect.height()),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          footerFm.elidedText(footerText, Qt::ElideRight, ftAvail));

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

    void contextMenuEvent(QGraphicsSceneContextMenuEvent* event) override {
        if (!m_owner) { QGraphicsItem::contextMenuEvent(event); return; }
        setSelected(true);
        m_owner->onNodeContextMenu(m_summary.id, m_summary.title, event->screenPos());
        event->accept();
    }

    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override {
        if (m_owner) m_owner->onNodeDoubleClicked(m_summary.id);
        QGraphicsItem::mouseDoubleClickEvent(event);
    }

private:
    TraceabilityGraphWidget* m_owner = nullptr;
    IndexedArtifactSummary m_summary;
    QString m_displayId;
    int m_height = kMinNodeH;
    int m_halfH = kMinNodeH / 2;
    int m_incomingCount = 0;
    int m_outgoingCount = 0;
    bool m_hasSuspect = false;
    bool m_isFocus = false;
    bool m_isMissing = false;
    bool m_hovered = false;
    TraceabilityGraphWidget::NodeDisplayMode m_displayMode = TraceabilityGraphWidget::NodeDisplayMode::TitleFirst;
};

// ===========================================================================
// GraphEdgeItem (Crisp Orthogonal Stepped Bus + Beveled Rectangular Labels)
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
        const GraphTheme theme = makeGraphTheme(pal);
        const bool selected = isSelected();

        QColor edgeColor(22, 163, 74); // #16A34A crisp green for standard links
        Qt::PenStyle penStyle = Qt::SolidLine;
        qreal penWidth = m_edge.isReferenceOnly ? 1.6 : 2.0;

        if (m_edge.anyBroken) {
            edgeColor = QColor(220, 38, 38); // #DC2626 crimson red
            penStyle = Qt::DashLine;
            penWidth = 2.4;
        } else if (m_edge.anySuspect) {
            edgeColor = QColor(217, 119, 6); // #D97706 amber/orange
            penStyle = Qt::DashLine;
            penWidth = 2.4;
        }

        if (selected || m_hovered) {
            penWidth = (m_edge.anyBroken || m_edge.anySuspect) ? 3.0 : 2.8;
        }

        painter->save();

        // Crisp orthogonal stepped lines (antialiased off for pixel-sharp 0/90 deg lines)
        painter->setRenderHint(QPainter::Antialiasing, false);
        QPen pen(edgeColor, penWidth, penStyle, Qt::SquareCap, Qt::MiterJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(m_path);

        // Clean triangular arrowhead
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(edgeColor);
        painter->drawPolygon(m_arrowHead);

        // Beveled rectangular edge label box (0px corners, subtle border, warning icon if suspect)
        const bool drawLabel = m_showAllLabels || m_edge.anySuspect || m_edge.anyBroken || m_hovered || selected;
        if (drawLabel && !m_labelText.isEmpty()) {
            const QRect lblInt = m_labelRect.toAlignedRect();
            const QRect innerLbl = lblInt.adjusted(1, 1, -1, -1);

            QColor boxBg = theme.edgeLabelBg;
            QColor boxBorder = theme.dark ? QColor(QStringLiteral("#4B5563")) : QColor(QStringLiteral("#9CA3AF"));
            QColor bevelL = theme.edgeLabelBevelLight;
            QColor bevelD = theme.edgeLabelBevelDark;
            if (selected) {
                boxBg = pal.highlight().color();
                boxBorder = pal.highlight().color().darker(130);
            } else if (m_edge.anyBroken) {
                boxBg = theme.dark ? QColor(QStringLiteral("#3B1416")) : QColor(QStringLiteral("#FEE2E2"));
                boxBorder = QColor(QStringLiteral("#DC2626"));
                bevelL = theme.dark ? QColor(QStringLiteral("#5C1F24")) : QColor(QStringLiteral("#FFF5F5"));
                bevelD = theme.dark ? QColor(QStringLiteral("#240A0C")) : QColor(QStringLiteral("#FCA5A5"));
            } else if (m_edge.anySuspect) {
                boxBg = theme.dark ? QColor(QStringLiteral("#3D2B10")) : QColor(QStringLiteral("#FEF3C7"));
                boxBorder = QColor(QStringLiteral("#D97706"));
                bevelL = theme.dark ? QColor(QStringLiteral("#5C4219")) : QColor(QStringLiteral("#FFFBEB"));
                bevelD = theme.dark ? QColor(QStringLiteral("#261A08")) : QColor(QStringLiteral("#FCD34D"));
            } else if (m_hovered) {
                boxBorder = edgeColor;
            }

            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->fillRect(innerLbl, boxBg);
            if (!selected) {
                painter->setPen(bevelL);
                painter->drawLine(innerLbl.left(), innerLbl.top(), innerLbl.right() - 1, innerLbl.top());
                painter->drawLine(innerLbl.left(), innerLbl.top(), innerLbl.left(), innerLbl.bottom() - 1);
                painter->setPen(bevelD);
                painter->drawLine(innerLbl.left(), innerLbl.bottom(), innerLbl.right(), innerLbl.bottom());
                painter->drawLine(innerLbl.right(), innerLbl.top(), innerLbl.right(), innerLbl.bottom());
            }
            painter->setPen(QPen(boxBorder, 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(QRect(lblInt.left(), lblInt.top(), lblInt.width() - 1, lblInt.height() - 1));

            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setRenderHint(QPainter::TextAntialiasing, true);

            int textLeft = innerLbl.left() + 5;
            if (m_edge.anyBroken || m_edge.anySuspect) {
                const int iconSz = 10;
                const int iconY = innerLbl.top() + (innerLbl.height() - iconSz) / 2;
                const QRect iconBox(textLeft, iconY, iconSz, iconSz);
                if (m_edge.anyBroken) {
                    drawBrokenMark(painter, iconBox);
                } else {
                    drawWarningTriangle(painter, iconBox, theme.dark);
                }
                textLeft += iconSz + 4;
            }

            const QFont f = makeGraphFont(-1, selected || m_edge.anySuspect || m_edge.anyBroken);
            painter->setFont(f);
            if (selected) {
                painter->setPen(pal.highlightedText().color());
            } else if (m_edge.anyBroken) {
                painter->setPen(theme.dark ? QColor(QStringLiteral("#FCA5A5")) : QColor(QStringLiteral("#B91C1C")));
            } else if (m_edge.anySuspect) {
                painter->setPen(theme.dark ? QColor(QStringLiteral("#FCD34D")) : QColor(QStringLiteral("#92400E")));
            } else {
                painter->setPen(theme.bodyText);
            }
            const QRect textRect(textLeft, innerLbl.top(), std::max(8, innerLbl.right() - 4 - textLeft + 1), innerLbl.height());
            painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, m_labelText);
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
        const bool hasIcon = m_edge.anyBroken || m_edge.anySuspect;
        const QFont f = makeGraphFont(-1, hasIcon);
        const QFontMetrics fm(f);
        const int iconExtra = hasIcon ? 14 : 0;
        const int pw = fm.horizontalAdvance(m_labelText) + 12 + iconExtra;
        const int ph = std::max(16, fm.height() + 6);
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

void TraceabilityGraphWidget::setWorkspaceService(WorkspaceService* ws) {
    m_ws = ws;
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
        const GraphTheme theme = makeGraphTheme(palette());
        m_scene->setBackgroundBrush(theme.canvasBg);
    }
}

void TraceabilityGraphWidget::drawBackground(QPainter* painter, const QRectF& rect) {
    const GraphTheme theme = makeGraphTheme(palette());

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->fillRect(rect, theme.canvasBg);

    const qreal scale = transform().m11();
    const int step = (scale < 0.45) ? (kGridSpacing * 2) : kGridSpacing;
    const int left = static_cast<int>(std::floor(rect.left() / step)) * step;
    const int right = static_cast<int>(std::ceil(rect.right()));
    const int top = static_cast<int>(std::floor(rect.top() / step)) * step;
    const int bottom = static_cast<int>(std::ceil(rect.bottom()));

    QVarLengthArray<QPointF, 1024> dots;
    for (int y = top; y <= bottom; y += step) {
        for (int x = left; x <= right; x += step) {
            dots.append(QPointF(x, y));
        }
    }
    if (!dots.isEmpty()) {
        painter->setPen(QPen(theme.canvasDot, 0.0));
        painter->drawPoints(dots.constData(), dots.size());
    }
    painter->restore();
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

    QHash<QString, QString> missingTitleOf;
    for (const auto& e : allCanon) {
        if (!byId.contains(e.visualTarget) && !missingTitleOf.contains(e.visualTarget)) {
            missingTitleOf.insert(e.visualTarget,
                                  e.primaryLink.targetTitle.isEmpty() ? tr("Missing Target Artifact")
                                                                      : e.primaryLink.targetTitle);
        }
    }

    auto heightForId = [&](const QString& id) -> int {
        if (byId.contains(id)) {
            return computeNodeHeight(byId.value(id).title);
        }
        return computeNodeHeight(missingTitleOf.value(id, tr("Missing Target Artifact")));
    };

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

        // Compute total vertical stack height (including dynamic card heights and etched group headers)
        qreal totalH = 0.0;
        QList<QString> clusterTitles;
        QList<QString> clusterTooltips;
        QList<HeaderDirection> clusterDirs;
        QList<int> clusterHops;
        QList<qreal> clusterHeaderHeights;
        QList<qreal> clusterCardHeights;
        clusterTitles.reserve(projOrder.size());
        clusterTooltips.reserve(projOrder.size());
        clusterDirs.reserve(projOrder.size());
        clusterHops.reserve(projOrder.size());
        clusterHeaderHeights.reserve(projOrder.size());
        clusterCardHeights.reserve(projOrder.size());

        for (int ci = 0; ci < projOrder.size(); ++ci) {
            const QString& pKey = projOrder[ci];
            auto& ids = byProj[pKey];
            std::sort(ids.begin(), ids.end(), [&](const QString& a, const QString& b) {
                const int la = byId.contains(a) ? globalLayerForType(byId.value(a).type) : 99;
                const int lb = byId.contains(b) ? globalLayerForType(byId.value(b).type) : 99;
                if (la != lb) return la < lb;
                return a < b;
            });

            const QString pLabel = (pKey == QLatin1String("__missing__"))
                ? tr("Missing Targets")
                : resolveProjectLabel(pKey);
            QString hdrTitle;
            QString hdrTooltip;
            HeaderDirection hdrDir = HeaderDirection::None;
            int hdrHops = 0;
            if (col == 0) {
                hdrTitle = tr("Current Artifact");
                hdrTooltip = hdrTitle;
            } else if (col < 0) {
                hdrTitle = pLabel;
                hdrDir = HeaderDirection::Upstream;
                hdrHops = -col;
                hdrTooltip = (hdrHops == 1)
                    ? tr("Upstream (1 hop) — %1").arg(pLabel)
                    : tr("Upstream (%1 hops) — %2").arg(hdrHops).arg(pLabel);
            } else {
                hdrTitle = pLabel;
                hdrDir = HeaderDirection::Downstream;
                hdrHops = col;
                hdrTooltip = (hdrHops == 1)
                    ? tr("Downstream (1 hop) — %1").arg(pLabel)
                    : tr("Downstream (%1 hops) — %2").arg(hdrHops).arg(pLabel);
            }
            const qreal hdrH = static_cast<qreal>(
                computeGroupTitleLayout(hdrTitle, static_cast<qreal>(kNodeW), hdrDir, hdrHops).totalHeight);

            qreal cHeight = 0.0;
            for (int i = 0; i < ids.size(); ++i) {
                if (i > 0) cHeight += kCardGapY;
                cHeight += static_cast<qreal>(heightForId(ids[i]));
            }

            clusterTitles.append(hdrTitle);
            clusterTooltips.append(hdrTooltip);
            clusterDirs.append(hdrDir);
            clusterHops.append(hdrHops);
            clusterHeaderHeights.append(hdrH);
            clusterCardHeights.append(cHeight);

            if (ci > 0) {
                totalH += kGroupPadBottom + kGroupOuterGapY + kGroupTitleGap + hdrH;
            }
            totalH += cHeight;
        }

        qreal curTop = std::round(-totalH * 0.5);
        for (int ci = 0; ci < projOrder.size(); ++ci) {
            const QString& pKey = projOrder[ci];
            const QStringList& ids = byProj[pKey];
            const qreal clusterTop = curTop;
            const qreal cHeight = clusterCardHeights[ci];

            qreal cardTopY = clusterTop;
            for (int i = 0; i < ids.size(); ++i) {
                const int h = heightForId(ids[i]);
                const qreal cy = std::round(cardTopY + h * 0.5);
                positions.insert(ids[i], QPointF(x, cy));
                cardTopY += h + kCardGapY;
            }

            headers.append({
                clusterTitles[ci],
                QRectF(x - kHalfNodeW, clusterTop, static_cast<qreal>(kNodeW), cHeight),
                false,
                clusterDirs[ci],
                clusterHops[ci],
                clusterTooltips[ci]
            });

            if (ci + 1 < projOrder.size()) {
                const qreal nextGap = kGroupPadBottom + kGroupOuterGapY + kGroupTitleGap + clusterHeaderHeights[ci + 1];
                curTop = std::round(clusterTop + cHeight + nextGap);
            }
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
    QHash<QString, QString> missingTitleOf;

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
            missingTitleOf.insert(e.visualTarget,
                                  e.primaryLink.targetTitle.isEmpty() ? tr("Missing Target Artifact")
                                                                      : e.primaryLink.targetTitle);
        }
    }

    QHash<QString, int> nodeHeights;
    for (const auto& a : artifacts) {
        nodeHeights.insert(a.id, computeNodeHeight(a.title));
    }
    for (auto it = missingTitleOf.cbegin(); it != missingTitleOf.cend(); ++it) {
        nodeHeights.insert(it.key(), computeNodeHeight(it.value()));
    }
    auto heightForId = [&](const QString& id) -> int {
        return nodeHeights.value(id, kMinNodeH);
    };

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
        QVector<qreal> cardOffsets; // center Y offset relative to topY
        qreal cardsHeight = 0.0;
        qreal headerHeight = 16.0;
        qreal topY = 0.0;

        qreal height() const { return cardsHeight; }
        qreal topExt() const { return headerHeight + kGroupTitleGap; }
        qreal boxHeight() const { return topExt() + cardsHeight + kGroupPadBottom; }

        void recomputeGeometry(const QHash<QString, int>& heights) {
            cardOffsets.resize(nodeIds.size());
            qreal cur = 0.0;
            for (int i = 0; i < nodeIds.size(); ++i) {
                const qreal h = static_cast<qreal>(heights.value(nodeIds[i], kMinNodeH));
                cardOffsets[i] = cur + h * 0.5;
                cur += h;
                if (i + 1 < nodeIds.size()) {
                    cur += kCardGapY;
                }
            }
            cardsHeight = cur;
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

            // Determine clean etched group container title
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
            c.headerHeight = static_cast<qreal>(
                computeGroupTitleLayout(c.title, static_cast<qreal>(kNodeW), HeaderDirection::None, 0).totalHeight);
            c.recomputeGeometry(nodeHeights);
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
            c.recomputeGeometry(nodeHeights);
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

    auto applyClusterBoxTops = [&](int r, const QVector<qreal>& boxTops) {
        auto& clusters = rankClusters[r];
        for (int ci = 0; ci < clusters.size(); ++ci) {
            const qreal cardTop = boxTops[ci] + clusters[ci].topExt();
            clusters[ci].topY = cardTop;
            for (int i = 0; i < clusters[ci].nodeIds.size(); ++i) {
                nodeY[clusters[ci].nodeIds[i]] = cardTop + clusters[ci].cardOffsets[i];
            }
        }
    };

    // Initial placement of Rank 0
    if (maxRank >= 0) {
        QVector<qreal> boxTops;
        qreal curBoxTop = 0.0;
        for (const auto& c : rankClusters[0]) {
            boxTops.append(curBoxTop);
            curBoxTop += c.boxHeight() + kGroupOuterGapY;
        }
        applyClusterBoxTops(0, boxTops);
    }

    // Helper: align rank r to neighbors (mode: -1 upstream only, +1 downstream only, 0 both)
    auto alignRankY = [&](int r, int mode) {
        const auto& clusters = rankClusters[r];
        const int m = clusters.size();
        if (m == 0) return;

        QVector<ClusterSpan> spans(m);
        qreal fallbackBoxTop = 0.0;
        for (int ci = 0; ci < m; ++ci) {
            const auto& c = clusters[ci];
            qreal idealSum = 0.0;
            qreal wSum = 0.0;

            for (int i = 0; i < c.nodeIds.size(); ++i) {
                const QString& id = c.nodeIds[i];
                const qreal cardOffset = c.cardOffsets[i];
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

            spans[ci].height = c.boxHeight();
            if (wSum > 0.0) {
                const qreal desiredCardTop = idealSum / wSum;
                spans[ci].idealTop = desiredCardTop - c.topExt();
                spans[ci].weight = std::min(8.0, wSum);
                fallbackBoxTop = spans[ci].idealTop + c.boxHeight() + kGroupOuterGapY;
            } else {
                spans[ci].idealTop = (ci == 0) ? (c.topY - c.topExt()) : fallbackBoxTop;
                spans[ci].weight = 0.25;
                fallbackBoxTop = spans[ci].idealTop + c.boxHeight() + kGroupOuterGapY;
            }
        }

        const QVector<qreal> packedBoxTops = packClusterTopsPAV(spans, kGroupOuterGapY);
        applyClusterBoxTops(r, packedBoxTops);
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
                const qreal cy = std::round(cTop + c.cardOffsets[i]);
                positions.insert(c.nodeIds[i], QPointF(x, cy));
            }
            const qreal cBottom = cTop + c.cardsHeight;
            maxConnectedBottom = std::max(maxConnectedBottom, cBottom + kGroupPadBottom);
            headers.append({c.title,
                            QRectF(x - kHalfNodeW, cTop, static_cast<qreal>(kNodeW), c.cardsHeight),
                            false, HeaderDirection::None, 0, c.title});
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
        const int orphanRows = (orphanNodes.size() + orphanCols - 1) / orphanCols;
        QVector<int> rowHeights(orphanRows, kMinNodeH);
        for (int i = 0; i < orphanNodes.size(); ++i) {
            const int row = i / orphanCols;
            rowHeights[row] = std::max(rowHeights[row], heightForId(orphanNodes[i].id));
        }

        QVector<qreal> rowTops(orphanRows, 0.0);
        const qreal startTopY = hasConnected ? std::round(maxConnectedBottom + kOrphanGapY) : 0.0;
        qreal curRowTop = startTopY;
        for (int row = 0; row < orphanRows; ++row) {
            rowTops[row] = curRowTop;
            curRowTop += static_cast<qreal>(rowHeights[row]) + kCardGapY;
        }
        const qreal orphanContentH = std::max(0.0, (curRowTop - kCardGapY) - startTopY);

        const qreal pitchX = static_cast<qreal>(kNodeW) + kOrphanGapX;
        for (int i = 0; i < orphanNodes.size(); ++i) {
            const int col = i % orphanCols;
            const int row = i / orphanCols;
            const int h = heightForId(orphanNodes[i].id);
            const qreal x = std::round(col * pitchX);
            const qreal y = std::round(rowTops[row] + h * 0.5);
            positions.insert(orphanNodes[i].id, QPointF(x, y));
            rankOf.insert(orphanNodes[i].id, col);
        }

        const int colsUsed = std::min<int>(orphanNodes.size(), orphanCols);
        const qreal sectionW = colsUsed * kNodeW + std::max(0, colsUsed - 1) * kOrphanGapX;
        const QString orphanTitle = tr("Unlinked / Orphan Artifacts (%1)").arg(orphanNodes.size());
        headers.append({orphanTitle,
                        QRectF(-kHalfNodeW, startTopY, sectionW, orphanContentH),
                        true, HeaderDirection::None, 0, orphanTitle});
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

    // Classic Qt QGroupBox-style etched group containers
    for (const auto& h : headers) {
        auto* grp = new GraphGroupItem(h.title, h.contentRect, h.isSectionDivider,
                                       h.direction, h.hopCount, h.tooltip);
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
        const qreal gLeft = colRightX.value(g, g * kColSpacing + kHalfNodeW) + kGroupPadX + 14.0;
        const qreal gRight = colLeftX.value(g + 1, (g + 1) * kColSpacing - kHalfNodeW) - (kGroupPadX + 14.0);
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
            const qreal outLeft = colRightX.value(cU, srcR.right()) + kGroupPadX + 10.0;
            const qreal outRight = colLeftX.value(cU + 1, srcR.right() + kColGap) - (kGroupPadX + 10.0);
            const int outSlot = longSpanExitCount[cU]++;
            const qreal busOutX = std::round(safeClamp(outLeft + 10.0 + (outSlot % 5) * 9.0, outLeft, outRight));

            const qreal inLeft = colRightX.value(cV - 1, dstR.left() - kColGap) + kGroupPadX + 10.0;
            const qreal inRight = colLeftX.value(cV, dstR.left()) - (kGroupPadX + 10.0);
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
            // Case 4: Same-column edge -> clean right gutter outside all cards & group box in column cU
            const int slot = sameColLaneCount[cU]++;
            const qreal laneX = std::round(colRightX.value(cU, srcR.right()) + kGroupPadX + 18.0 + (slot % 6) * 10.0);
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
                const qreal outX = std::round(colLeftX.value(cU, srcR.left()) - (kGroupPadX + 14.0));
                const qreal inX = std::round(colRightX.value(cV, dstR.right()) + kGroupPadX + 14.0);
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

void TraceabilityGraphWidget::onNodeFocusRequested(const QString& artifactId) {
    if (!artifactId.isEmpty()) emit nodeFocusRequested(artifactId);
}

void TraceabilityGraphWidget::onNodeContextMenu(const QString& artifactId,
                                                const QString& fallbackTitle,
                                                const QPoint& globalPos) {
    if (artifactId.isEmpty()) return;

    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = this;
    req.artifactId = artifactId;
    req.globalPos = globalPos;
    req.source = ArtifactMenuSource::TraceabilityGraph;
    req.fallbackTitle = fallbackTitle;
    req.onOpen = [this](const QString& id) { onNodeDoubleClicked(id); };
    req.onMutated = [this](const QString& id) { emit artifactMutated(id); };
    req.primaryActions.append({
        QStringLiteral("traceability.focusNeighborhood"),
        tr("Focus Neighborhood"),
        IconProvider::search(),
        [this, artifactId]() { onNodeFocusRequested(artifactId); },
        true, false, false, false, false
    });
    ArtifactContextMenuEngine::execMenu(req);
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
