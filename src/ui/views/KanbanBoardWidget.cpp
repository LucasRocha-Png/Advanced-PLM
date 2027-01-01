#include "ui/views/KanbanBoardWidget.h"

#include "core/model/ArtifactSchema.h"
#include "core/service/AutoTagEngine.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/TagPillDelegate.h"
#include "ui/common/TagRenderer.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOptionProgressBar>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace plm {

namespace {

constexpr const char* kMimeWorkItemId = "application/x-plm-workitem-id";

constexpr int kRoleCardId          = Qt::UserRole;
constexpr int kRoleCardSummary     = Qt::UserRole + 1;
constexpr int kRoleCardPriority    = Qt::UserRole + 2;
constexpr int kRoleCardFooter      = Qt::UserRole + 3;
constexpr int kRoleCardType        = Qt::UserRole + 4;
constexpr int kRoleCardStoryPoints = Qt::UserRole + 5;
constexpr int kRoleCardProgress    = Qt::UserRole + 6;
constexpr int kRoleCardOverdue     = Qt::UserRole + 7;
constexpr int kRoleCardTextColor   = Qt::UserRole + 11;

constexpr int kCollapsedColWidth = 34;

const QStringList& allWorkflowStatuses() {
    static const QStringList kStatuses = {
        QStringLiteral("New"),
        QStringLiteral("Triaged"),
        QStringLiteral("Ready"),
        QStringLiteral("InProgress"),
        QStringLiteral("InReview"),
        QStringLiteral("Blocked"),
        QStringLiteral("Resolved"),
        QStringLiteral("Verified"),
        QStringLiteral("Closed"),
        QStringLiteral("Deferred")
    };
    return kStatuses;
}

const QStringList& defaultVisibleColumns() {
    static const QStringList kDefaults = {
        QStringLiteral("New"),
        QStringLiteral("Ready"),
        QStringLiteral("InProgress"),
        QStringLiteral("InReview"),
        QStringLiteral("Blocked"),
        QStringLiteral("Closed")
    };
    return kDefaults;
}

bool isDoneStatus(const QString& status) {
    return status.compare(QLatin1String("Closed"), Qt::CaseInsensitive) == 0
        || status.compare(QLatin1String("Resolved"), Qt::CaseInsensitive) == 0
        || status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0
        || status.compare(QLatin1String("Done"), Qt::CaseInsensitive) == 0;
}

bool isItemOverdue(const WorkItem& w, const QDate& today) {
    if (isDoneStatus(w.status) || w.percentComplete >= 100 || w.dueDate.trimmed().isEmpty()) {
        return false;
    }
    const QDate due = QDate::fromString(w.dueDate.trimmed(), Qt::ISODate);
    return due.isValid() && due < today;
}

int computeWorkItemProgress(const WorkItem& w) {
    if (w.percentComplete > 0) {
        return std::clamp(w.percentComplete, 0, 100);
    }
    if (w.estimatedHours > 0.0 && w.spentHours > 0.0) {
        return std::clamp(qRound(100.0 * w.spentHours / w.estimatedHours), 0, 100);
    }
    return 0;
}

QString formatHoursCompact(double hours) {
    if (hours <= 0.0) return QStringLiteral("0h");
    if (std::fabs(hours - std::round(hours)) < 0.05) {
        return QStringLiteral("%1h").arg(qRound(hours));
    }
    return QStringLiteral("%1h").arg(hours, 0, 'f', 1);
}

QString formatMetricsSubline(int points, double hours) {
    QStringList parts;
    if (points > 0) parts.append(QStringLiteral("%1 pt").arg(points));
    if (hours > 0.0) parts.append(formatHoursCompact(hours));
    return parts.join(QStringLiteral(" · "));
}

void drawRaisedBevelChip(QPainter* p,
                         const QRect& rect,
                         const QString& text,
                         const QFont& font,
                         SemanticTone tone,
                         const QPalette& pal) {
    if (!p || !rect.isValid() || rect.width() <= 2 || rect.height() <= 2) return;
    const SemanticStyle st = semanticStyle(tone, pal);
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);
    p->fillRect(rect, st.bg);

    p->setPen(st.bevelLight);
    p->drawLine(rect.left(), rect.top(), rect.right() - 1, rect.top());
    p->drawLine(rect.left(), rect.top(), rect.left(), rect.bottom() - 1);

    p->setPen(st.bevelDark);
    p->drawLine(rect.left(), rect.bottom(), rect.right(), rect.bottom());
    p->drawLine(rect.right(), rect.top(), rect.right(), rect.bottom());

    p->setRenderHint(QPainter::TextAntialiasing, true);
    p->setFont(font);
    p->setPen(st.fg);
    const QRect textRect = rect.adjusted(3, 0, -3, 0);
    const QFontMetrics fm(font);
    p->drawText(textRect, Qt::AlignCenter | Qt::TextSingleLine,
                fm.elidedText(text, Qt::ElideRight, std::max(0, textRect.width())));
    p->restore();
}

QStringList buildWrappedLines(const QString& text, const QFont& font, int maxWidth, int maxLines) {
    QString clean = text;
    clean.replace(QLatin1Char('\n'), QLatin1Char(' '));
    clean = clean.simplified();
    if (clean.isEmpty() || maxLines <= 0 || maxWidth <= 0) {
        return {};
    }

    QTextLayout layout(clean, font);
    QTextOption opt;
    opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(opt);

    layout.beginLayout();
    QList<QTextLine> lines;
    for (int i = 0; i < maxLines; ++i) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(maxWidth);
        lines.append(line);
    }
    layout.endLayout();

    QStringList result;
    const QFontMetrics fm(font);
    for (int i = 0; i < lines.size(); ++i) {
        const QTextLine& line = lines[i];
        const bool isLastAllowed = (i == maxLines - 1);
        const int start = line.textStart();
        const int len = line.textLength();
        if (isLastAllowed && (start + len < clean.length())) {
            const QString remainder = clean.mid(start).trimmed();
            result.append(fm.elidedText(remainder, Qt::ElideRight, maxWidth));
        } else {
            result.append(clean.mid(start, len).trimmed());
        }
    }
    return result;
}

int wrappedBlockHeight(const QStringList& lines, const QFontMetrics& fm) {
    if (lines.isEmpty()) return fm.height();
    if (lines.size() == 1) return fm.height();
    return fm.lineSpacing() * (static_cast<int>(lines.size()) - 1) + fm.height();
}

// ---------------------------------------------------------------------------
// IBM ELM / EWM Precision Kanban Card Delegate (0px sharp corners, 3D bevel)
// ---------------------------------------------------------------------------
class KanbanCardDelegate : public QStyledItemDelegate {
public:
    explicit KanbanCardDelegate(KanbanBoardWidget::CardDensity density, QObject* parent = nullptr)
        : QStyledItemDelegate(parent),
          m_density(density) {}

    void setDensity(KanbanBoardWidget::CardDensity density) { m_density = density; }

    static int availableCardWidth(const QStyleOptionViewItem& opt) {
        if (const auto* view = qobject_cast<const QAbstractItemView*>(opt.widget)) {
            if (view->viewport() && view->viewport()->width() > 60) {
                return view->viewport()->width();
            }
        }
        return opt.rect.width() > 60 ? opt.rect.width() : AppSettings::kanbanColumnWidth();
    }

    QList<TagBadge> collectBadges(const QModelIndex& idx) const {
        if (m_density == KanbanBoardWidget::CardDensity::Compact) {
            return {};
        }
        const QList<TagBadge> all = idx.data(kTagBadgesRole).value<QList<TagBadge>>();
        if (m_density == KanbanBoardWidget::CardDensity::Standard) {
            QList<TagBadge> autoOnly;
            for (const TagBadge& b : all) {
                if (b.isAuto) autoOnly.append(b);
            }
            return autoOnly;
        }
        return all;
    }

    static TagRenderer::LayoutOptions tagLayoutOptions() {
        TagRenderer::LayoutOptions opts;
        opts.maxRows = 2;
        opts.marginX = 0;
        opts.marginY = 0;
        opts.hGap = 4;
        opts.vGap = 3;
        opts.centerVertically = false;
        return opts;
    }

    QFont smallFontFor(const QFont& base) const {
        QFont f = base;
        f.setPointSizeF(std::max(7.5, base.pointSizeF() - 1.0));
        return f;
    }

    bool shouldShowFooter(const QModelIndex& idx) const {
        if (m_density == KanbanBoardWidget::CardDensity::Compact) return false;
        if (m_density == KanbanBoardWidget::CardDensity::Standard && !AppSettings::kanbanShowFooter()) {
            return false;
        }
        return !idx.data(kRoleCardFooter).toString().trimmed().isEmpty();
    }

    int maxSummaryLines() const {
        switch (m_density) {
        case KanbanBoardWidget::CardDensity::Compact:  return 1;
        case KanbanBoardWidget::CardDensity::Standard: return 2;
        case KanbanBoardWidget::CardDensity::Detailed: return 3;
        }
        return 2;
    }

    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        p->save();
        p->setClipRect(opt.rect);
        p->setRenderHint(QPainter::Antialiasing, false);

        const QRect card = opt.rect.adjusted(2, 3, -3, -3);
        const bool selected = (opt.state & QStyle::State_Selected);
        const bool dark = opt.palette.color(QPalette::Base).lightness() < 128;

        const QColor surface = dark ? QColor(0x2B, 0x2E, 0x35) : QColor(0xFA, 0xF8, 0xDF);
        const QColor bevelHighlight = dark ? QColor(0x52, 0x56, 0x62) : opt.palette.color(QPalette::Light);
        const QColor bevelShadow = dark ? QColor(0x13, 0x15, 0x19) : QColor(0x6C, 0x6C, 0x66);
        const QColor divider = dark ? QColor(0x45, 0x49, 0x54) : QColor(0xD8, 0xD4, 0xB8);
        const QColor fg = opt.palette.color(QPalette::Text);
        const QColor secondary = dark ? QColor(0xC2, 0xC6, 0xD0) : QColor(0x42, 0x42, 0x3A);

        // Card fill + classic 3D QFrame::Raised bevel (0px sharp corners)
        p->fillRect(card, surface);

        // Classic 3D raised bevel
        p->setPen(bevelHighlight);
        p->drawLine(card.left(), card.top(), card.right() - 1, card.top());
        p->drawLine(card.left(), card.top(), card.left(), card.bottom() - 1);

        p->setPen(bevelShadow);
        p->drawLine(card.left(), card.bottom(), card.right(), card.bottom());
        p->drawLine(card.right(), card.top(), card.right(), card.bottom());

        // Crisp QPalette::Highlight outer selection ring
        if (selected) {
            const QRect selRect = card.adjusted(-1, -1, 1, 1);
            p->setPen(opt.palette.highlight().color());
            p->drawLine(selRect.left(), selRect.top(), selRect.right(), selRect.top());
            p->drawLine(selRect.left(), selRect.bottom(), selRect.right(), selRect.bottom());
            p->drawLine(selRect.left(), selRect.top(), selRect.left(), selRect.bottom());
            p->drawLine(selRect.right(), selRect.top(), selRect.right(), selRect.bottom());
        }

        const int innerLeft = card.left() + 7;
        const int innerRight = card.right() - 7;
        const int innerW = std::max(40, innerRight - innerLeft + 1);
        constexpr int kHeaderH = 24;

        // Top header row: 16x16 icon + regular-weight ID on left; Story Points chip + Priority badge on right
        const QIcon ic = qvariant_cast<QIcon>(idx.data(Qt::DecorationRole));
        if (!ic.isNull()) {
            ic.paint(p, QRect(innerLeft, card.top() + (kHeaderH - 16) / 2, 16, 16));
        }

        QFont badgeFont = AppSettings::makeBoldFont(opt.font);
        if (badgeFont.pointSizeF() > 8.0) {
            badgeFont.setPointSizeF(std::max(8.0, badgeFont.pointSizeF() - 0.5));
        }
        const QFontMetrics bfm(badgeFont);

        const QString prio = idx.data(kRoleCardPriority).toString().trimmed();
        const int prioW = prio.isEmpty() ? 0 : std::min(96, bfm.horizontalAdvance(prio) + 12);
        const int prioH = std::min(18, bfm.height() + 4);

        const int pts = idx.data(kRoleCardStoryPoints).toInt();
        const QString ptsText = pts > 0 ? QStringLiteral("%1pt").arg(pts) : QString();
        QFont ptsFont = AppSettings::makeBoldFont(opt.font);
        ptsFont.setPointSizeF(std::max(7.0, opt.font.pointSizeF() - 1.5));
        const QFontMetrics pfm(ptsFont);
        const int ptsW = ptsText.isEmpty() ? 0 : std::min(46, pfm.horizontalAdvance(ptsText) + 10);
        const int ptsH = std::min(17, pfm.height() + 4);

        int rightCursor = innerRight + 1;
        if (!prio.isEmpty() && prioW > 0) {
            rightCursor -= prioW;
            const QRect prioRect(rightCursor, card.top() + (kHeaderH - prioH) / 2, prioW, prioH);
            BeveledBadgeDelegate::drawBeveledBadge(
                p, prioRect, prio, opt.font, opt.palette, BadgeMode::Priority);
            rightCursor -= 4;
        }
        if (!ptsText.isEmpty() && ptsW > 0) {
            rightCursor -= ptsW;
            const QRect ptsRect(rightCursor, card.top() + (kHeaderH - ptsH) / 2, ptsW, ptsH);
            drawRaisedBevelChip(p, ptsRect, ptsText, ptsFont, SemanticTone::NeutralGray, opt.palette);
            rightCursor -= 4;
        }

        const QFont idFont = opt.font;
        const QFontMetrics idFm(idFont);
        const int idLeft = innerLeft + 20;
        const int idAvailW = std::max(28, rightCursor - idLeft);
        p->setRenderHint(QPainter::TextAntialiasing, true);
        p->setFont(idFont);
        p->setPen(secondary);
        const QString idText = idx.data(kRoleCardId).toString();
        p->drawText(QRect(idLeft, card.top() + 2, idAvailW, kHeaderH - 4),
                    Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                    idFm.elidedText(idText, Qt::ElideRight, idAvailW));

        // Subtle 1px horizontal divider below header row
        p->setRenderHint(QPainter::Antialiasing, false);
        p->setPen(divider);
        p->drawLine(card.left() + 1, card.top() + kHeaderH, card.right() - 1, card.top() + kHeaderH);

        // Body: wrapped bold title
        const QFont titleFont = AppSettings::makeBoldFont(opt.font);
        QColor titleColor = fg;
        if (AppSettings::highlightAutoTagText()) {
            const QVariant colVar = idx.data(kRoleCardTextColor);
            if (colVar.canConvert<QColor>()) {
                const QColor c = colVar.value<QColor>();
                if (c.isValid()) titleColor = c;
            } else if (idx.data(kRoleCardOverdue).toBool()) {
                titleColor = overdueTextColor(opt.palette);
            }
        }
        p->setRenderHint(QPainter::TextAntialiasing, true);
        p->setFont(titleFont);
        p->setPen(titleColor);
        const QFontMetrics fm(titleFont);
        const QString summary = idx.data(kRoleCardSummary).toString();
        const QStringList bodyLines = buildWrappedLines(summary, titleFont, innerW, maxSummaryLines());
        const int bodyTop = card.top() + kHeaderH + 5;
        for (int i = 0; i < bodyLines.size(); ++i) {
            p->drawText(QRect(innerLeft, bodyTop + i * fm.lineSpacing(), innerW, fm.height()),
                        Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                        bodyLines[i]);
        }
        int curY = bodyTop + wrappedBlockHeight(bodyLines, fm);

        // Progress Bar (Standard & Detailed, when progress > 0) — 100% native Qt QStyle::CE_ProgressBar
        const int progress = idx.data(kRoleCardProgress).toInt();
        if (m_density != KanbanBoardWidget::CardDensity::Compact && progress > 0) {
            curY += 5;
            const QFont pLblFont = smallFontFor(opt.font);
            const QFontMetrics plFm(pLblFont);
            const QString pctText = QStringLiteral("%1%").arg(progress);
            const int pctW = plFm.horizontalAdvance(pctText) + 4;
            const int barW = std::max(24, innerW - pctW - 4);
            const int rowH = std::max(14, plFm.height());
            const int barH = 12;
            const int barY = curY + (rowH - barH) / 2;

            QStyleOptionProgressBar pbOpt;
            pbOpt.initFrom(opt.widget);
            pbOpt.palette = opt.palette;
            pbOpt.rect = QRect(innerLeft, barY, barW, barH);
            pbOpt.minimum = 0;
            pbOpt.maximum = 100;
            pbOpt.progress = std::clamp(progress, 0, 100);
            pbOpt.textVisible = false;
            pbOpt.state = QStyle::State_Enabled | QStyle::State_Horizontal;

            QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
            if (style) {
                style->drawControl(QStyle::CE_ProgressBar, &pbOpt, p, opt.widget);
            }

            p->setRenderHint(QPainter::TextAntialiasing, true);
            p->setFont(pLblFont);
            p->setPen(secondary);
            p->drawText(QRect(innerLeft + barW + 4, curY, pctW, rowH),
                        Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
                        pctText);
            curY += rowH;
        }

        // Engineering Alert Chips & Detailed Tags
        const QList<TagBadge> badges = collectBadges(idx);
        if (!badges.isEmpty()) {
            curY += 5;
            const TagRenderer::LayoutResult layout = TagRenderer::paintBadges(
                p, badges, QRect(innerLeft, curY, innerW, 1000), opt.font, opt.palette, tagLayoutOptions());
            curY += layout.totalHeight;
        }

        // Footer row
        if (shouldShowFooter(idx)) {
            const QString footer = idx.data(kRoleCardFooter).toString().trimmed();
            const int footDividerY = curY + 5;
            p->setRenderHint(QPainter::Antialiasing, false);
            p->setPen(divider);
            p->drawLine(card.left() + 1, footDividerY, card.right() - 1, footDividerY);

            const QFont sFont = smallFontFor(opt.font);
            const QFontMetrics sfm(sFont);
            const QStringList footLines = buildWrappedLines(footer, sFont, innerW, 2);
            const int footTop = footDividerY + 4;
            p->setRenderHint(QPainter::TextAntialiasing, true);
            p->setFont(sFont);
            p->setPen(secondary);
            for (int i = 0; i < footLines.size(); ++i) {
                p->drawText(QRect(innerLeft, footTop + i * sfm.lineSpacing(), innerW, sfm.height()),
                            Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                            footLines[i]);
            }
        }

        p->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        const int availW = availableCardWidth(opt);
        const int innerW = std::max(40, availW - 19);
        constexpr int kHeaderH = 24;

        const QFont titleFont = AppSettings::makeBoldFont(opt.font);
        const QFontMetrics fm(titleFont);
        const QString summary = idx.data(kRoleCardSummary).toString();
        const QStringList bodyLines = buildWrappedLines(summary, titleFont, innerW, maxSummaryLines());
        int cardH = kHeaderH + 5 + wrappedBlockHeight(bodyLines, fm);

        const int progress = idx.data(kRoleCardProgress).toInt();
        if (m_density != KanbanBoardWidget::CardDensity::Compact && progress > 0) {
            const QFontMetrics plFm(smallFontFor(opt.font));
            cardH += 5 + std::max(14, plFm.height());
        }

        const QList<TagBadge> badges = collectBadges(idx);
        if (!badges.isEmpty()) {
            const TagRenderer::LayoutResult layout = TagRenderer::layoutBadges(
                badges, QRect(0, 0, innerW, 1000), opt.font, tagLayoutOptions());
            cardH += 5 + layout.totalHeight;
        }

        if (shouldShowFooter(idx)) {
            const QString footer = idx.data(kRoleCardFooter).toString().trimmed();
            const QFont sFont = smallFontFor(opt.font);
            const QFontMetrics sfm(sFont);
            const QStringList footLines = buildWrappedLines(footer, sFont, innerW, 2);
            cardH += 5 + 1 + 4 + wrappedBlockHeight(footLines, sfm) + 5;
        } else {
            cardH += 6;
        }

        const int minH = (m_density == KanbanBoardWidget::CardDensity::Compact) ? 52 : 66;
        return QSize(availW, std::max(minH, 3 + cardH + 3));
    }

private:
    KanbanBoardWidget::CardDensity m_density = KanbanBoardWidget::CardDensity::Standard;
};

// ---------------------------------------------------------------------------
// Compact 3D Beveled Count Badge (turns Crimson on WIP breach)
// ---------------------------------------------------------------------------
class KanbanCountBadge : public QWidget {
public:
    KanbanCountBadge(const QString& text, bool overWip, QWidget* parent = nullptr)
        : QWidget(parent),
          m_text(text),
          m_overWip(overWip) {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        updateGeometry();
    }

    QSize sizeHint() const override {
        QFont f = AppSettings::makeBoldFont(font());
        if (f.pointSizeF() > 8.0) f.setPointSizeF(std::max(8.0, f.pointSizeF() - 0.5));
        const QFontMetrics fm(f);
        return QSize(std::max(22, fm.horizontalAdvance(m_text) + 12), std::max(18, fm.height() + 4));
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        QFont f = AppSettings::makeBoldFont(font());
        if (f.pointSizeF() > 8.0) f.setPointSizeF(std::max(8.0, f.pointSizeF() - 0.5));
        drawRaisedBevelChip(&p, rect().adjusted(0, 0, -1, -1), m_text, f,
                            m_overWip ? SemanticTone::Crimson : SemanticTone::NeutralGray,
                            palette());
    }

private:
    QString m_text;
    bool m_overWip = false;
};

// ---------------------------------------------------------------------------
// Professional Column Header Frame (classic 3D raised bevel + WIP + actions)
// ---------------------------------------------------------------------------
class KanbanColumnHeaderWidget : public QFrame {
public:
    KanbanColumnHeaderWidget(const QString& status,
                             int count,
                             int wipLimit,
                             int points,
                             double hours,
                             std::function<void()> onQuickAdd,
                             std::function<void()> onCollapse,
                             std::function<void(const QPoint&)> onContextMenu,
                             QWidget* parent = nullptr)
        : QFrame(parent),
          m_onContextMenu(std::move(onContextMenu)) {
        const bool overWip = (wipLimit > 0 && count > wipLimit);
        setFrameShape(QFrame::Panel);
        setFrameShadow(QFrame::Raised);
        setAutoFillBackground(true);
        setContextMenuPolicy(Qt::CustomContextMenu);
        connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            if (m_onContextMenu) m_onContextMenu(mapToGlobal(pos));
        });

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(6, 5, 5, 4);
        root->setSpacing(2);

        auto* topRow = new QHBoxLayout();
        topRow->setContentsMargins(0, 0, 0, 0);
        topRow->setSpacing(4);

        auto* titleLbl = new QLabel(status, this);
        titleLbl->setForegroundRole(QPalette::WindowText);
        titleLbl->setFont(AppSettings::makeBoldFont(titleLbl->font()));
        titleLbl->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        topRow->addWidget(titleLbl);

        const QString badgeText = wipLimit > 0
            ? QStringLiteral("%1 / %2").arg(count).arg(wipLimit)
            : QString::number(count);
        auto* badge = new KanbanCountBadge(badgeText, overWip, this);
        if (overWip) {
            badge->setToolTip(QObject::tr("WIP! Limit exceeded (%1 / %2 items)").arg(count).arg(wipLimit));
            setToolTip(QObject::tr("%1: WIP limit exceeded (%2 / %3 items)").arg(status).arg(count).arg(wipLimit));
        } else if (wipLimit > 0) {
            badge->setToolTip(QObject::tr("WIP limit: %1 / %2").arg(count).arg(wipLimit));
        } else {
            badge->setToolTip(QObject::tr("%1 items").arg(count));
        }
        topRow->addWidget(badge);

        topRow->addStretch(1);

        auto* btnAdd = new QToolButton(this);
        btnAdd->setObjectName(QStringLiteral("KanbanColAddBtn_%1").arg(status));
        btnAdd->setIcon(IconProvider::add());
        btnAdd->setIconSize(QSize(12, 12));
        btnAdd->setFixedSize(20, 20);
        btnAdd->setAutoRaise(true);
        btnAdd->setToolTip(QObject::tr("New Work Item in %1...").arg(status));
        connect(btnAdd, &QToolButton::clicked, this, [cb = std::move(onQuickAdd)]() {
            if (cb) cb();
        });
        topRow->addWidget(btnAdd);

        auto* btnCollapse = new QToolButton(this);
        btnCollapse->setObjectName(QStringLiteral("KanbanColCollapseBtn_%1").arg(status));
        btnCollapse->setText(QStringLiteral("«"));
        btnCollapse->setFixedSize(20, 20);
        btnCollapse->setAutoRaise(true);
        btnCollapse->setToolTip(QObject::tr("Collapse %1 column").arg(status));
        connect(btnCollapse, &QToolButton::clicked, this, [cb = std::move(onCollapse)]() {
            if (cb) cb();
        });
        topRow->addWidget(btnCollapse);

        root->addLayout(topRow);

        const QString subText = formatMetricsSubline(points, hours);
        auto* metricsLbl = new QLabel(subText.isEmpty() ? QStringLiteral(" ") : subText, this);
        QFont mf = metricsLbl->font();
        mf.setPointSizeF(std::max(7.5, mf.pointSizeF() - 1.0));
        metricsLbl->setFont(mf);
        metricsLbl->setForegroundRole(QPalette::WindowText);
        if (subText.isEmpty()) {
            metricsLbl->setToolTip(QString());
        }
        root->addWidget(metricsLbl);
    }

private:
    std::function<void(const QPoint&)> m_onContextMenu;
};

// ---------------------------------------------------------------------------
// Sleek 34px Collapsed Column Strip (click anywhere to expand!)
// ---------------------------------------------------------------------------
class KanbanCollapsedColumnWidget : public QFrame {
public:
    KanbanCollapsedColumnWidget(const QString& status,
                                int count,
                                int wipLimit,
                                bool headerOnlyCompact,
                                std::function<void()> onExpand,
                                QWidget* parent = nullptr)
        : QFrame(parent),
          m_status(status),
          m_count(count),
          m_wipLimit(wipLimit),
          m_overWip(wipLimit > 0 && count > wipLimit),
          m_headerOnlyCompact(headerOnlyCompact),
          m_onExpand(std::move(onExpand)) {
        setObjectName(QStringLiteral("KanbanCollapsedCol_%1").arg(status));
        setFrameShape(QFrame::Panel);
        setFrameShadow(QFrame::Raised);
        setAutoFillBackground(true);
        setFixedWidth(kCollapsedColWidth);
        setCursor(Qt::PointingHandCursor);
        const QString tip = m_overWip
            ? QObject::tr("%1 (%2 / %3 — WIP!) — Click to expand").arg(status).arg(count).arg(wipLimit)
            : QObject::tr("%1 (%2 items) — Click to expand").arg(status).arg(count);
        setToolTip(tip);
    }

protected:
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && m_onExpand) {
            auto cb = m_onExpand;
            QTimer::singleShot(0, [cb]() { cb(); });
            e->accept();
            return;
        }
        QFrame::mousePressEvent(e);
    }

    void paintEvent(QPaintEvent* e) override {
        QFrame::paintEvent(e);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);

        p.setRenderHint(QPainter::TextAntialiasing, true);
        p.setPen(palette().color(QPalette::WindowText));
        QFont f = AppSettings::makeBoldFont(font());
        p.setFont(f);
        p.drawText(QRect(2, 4, width() - 4, 16), Qt::AlignCenter, QStringLiteral("»"));

        QFont bf = f;
        bf.setPointSizeF(std::max(7.0, bf.pointSizeF() - 1.5));
        const QString badgeText = m_wipLimit > 0
            ? QStringLiteral("%1/%2").arg(m_count).arg(m_wipLimit)
            : QString::number(m_count);
        drawRaisedBevelChip(&p, QRect(3, 22, width() - 6, 17), badgeText, bf,
                            m_overWip ? SemanticTone::Crimson : SemanticTone::NeutralGray,
                            palette());

        if (!m_headerOnlyCompact && height() > 64) {
            p.save();
            p.setRenderHint(QPainter::TextAntialiasing, true);
            p.setFont(f);
            p.setPen(palette().color(QPalette::WindowText));
            p.translate(width() / 2.0, 48.0);
            p.rotate(90.0);
            const int maxTextW = std::max(10, height() - 56);
            const QFontMetrics fm(f);
            const QString elided = fm.elidedText(m_status, Qt::ElideRight, maxTextW);
            p.drawText(QRect(0, -width() / 2 + 2, maxTextW, width() - 4),
                       Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                       elided);
            p.restore();
        }
    }

private:
    QString m_status;
    int m_count = 0;
    int m_wipLimit = 0;
    bool m_overWip = false;
    bool m_headerOnlyCompact = false;
    std::function<void()> m_onExpand;
};

// ---------------------------------------------------------------------------
// Collapsible Swimlane Header Bar
// ---------------------------------------------------------------------------
class KanbanSwimlaneHeaderWidget : public QFrame {
public:
    KanbanSwimlaneHeaderWidget(const QString& title,
                               const QIcon& icon,
                               bool collapsed,
                               int doneCount,
                               int totalCount,
                               int totalPoints,
                               double totalHours,
                               std::function<void()> onToggle,
                               QWidget* parent = nullptr)
        : QFrame(parent),
          m_onToggle(std::move(onToggle)) {
        setFrameShape(QFrame::Panel);
        setFrameShadow(QFrame::Raised);
        setAutoFillBackground(true);
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(28);

        auto* lay = new QHBoxLayout(this);
        lay->setContentsMargins(7, 2, 8, 2);
        lay->setSpacing(6);

        auto* arrowLbl = new QLabel(collapsed ? QStringLiteral("▸") : QStringLiteral("▾"), this);
        arrowLbl->setForegroundRole(QPalette::WindowText);
        arrowLbl->setFont(AppSettings::makeBoldFont(arrowLbl->font()));
        arrowLbl->setFixedWidth(12);
        lay->addWidget(arrowLbl);

        if (!icon.isNull()) {
            auto* iconLbl = new QLabel(this);
            iconLbl->setPixmap(icon.pixmap(16, 16));
            iconLbl->setFixedSize(16, 16);
            lay->addWidget(iconLbl);
        }

        auto* titleLbl = new QLabel(title, this);
        titleLbl->setForegroundRole(QPalette::WindowText);
        titleLbl->setFont(AppSettings::makeBoldFont(titleLbl->font()));
        lay->addWidget(titleLbl);

        const int pct = (totalCount > 0) ? qRound(100.0 * doneCount / totalCount) : 0;
        auto* progLbl = new QLabel(QStringLiteral("%1 / %2 (%3%)").arg(doneCount).arg(totalCount).arg(pct), this);
        progLbl->setForegroundRole(QPalette::WindowText);
        QFont pf = progLbl->font();
        pf.setPointSizeF(std::max(7.5, pf.pointSizeF() - 0.5));
        progLbl->setFont(pf);
        lay->addWidget(progLbl);

        auto* progBar = new QProgressBar(this);
        progBar->setRange(0, 100);
        progBar->setValue(pct);
        progBar->setTextVisible(false);
        progBar->setFixedSize(90, 14);
        lay->addWidget(progBar);

        lay->addStretch(1);

        const QString metrics = formatMetricsSubline(totalPoints, totalHours);
        if (!metrics.isEmpty()) {
            auto* mLbl = new QLabel(metrics, this);
            mLbl->setForegroundRole(QPalette::WindowText);
            mLbl->setFont(AppSettings::makeBoldFont(pf));
            lay->addWidget(mLbl);
        }
    }

protected:
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && m_onToggle) {
            auto cb = m_onToggle;
            QTimer::singleShot(0, [cb]() { cb(); });
            e->accept();
            return;
        }
        QFrame::mousePressEvent(e);
    }

private:
    std::function<void()> m_onToggle;
};

} // namespace

// ---------------------------------------------------------------------------
// Native Drag-and-Drop Lane List Widget
// ---------------------------------------------------------------------------
namespace detail {

class KanbanLaneListWidget : public QListWidget {
public:
    KanbanLaneListWidget(const QString& status,
                         const QString& laneKey,
                         bool swimlaneCell,
                         QWidget* parent = nullptr)
        : QListWidget(parent),
          m_status(status),
          m_laneKey(laneKey),
          m_swimlaneCell(swimlaneCell) {
        setObjectName(QStringLiteral("KanbanLane_%1_%2").arg(status, laneKey.isEmpty() ? QStringLiteral("default") : laneKey));
        setFrameShape(swimlaneCell ? QFrame::StyledPanel : QFrame::NoFrame);
        setAutoFillBackground(true);
        QPalette pal = palette();
        pal.setColor(QPalette::Base, pal.color(QPalette::Window));
        setPalette(pal);

        setSelectionMode(QAbstractItemView::SingleSelection);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setResizeMode(QListView::Adjust);
        setWordWrap(true);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setContextMenuPolicy(Qt::CustomContextMenu);

        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(false);
        setDragDropMode(QAbstractItemView::DragDrop);
        setDefaultDropAction(Qt::MoveAction);
    }

    QString status() const { return m_status; }
    QString laneKey() const { return m_laneKey; }

    void setOnDropCallback(std::function<void(const QString&, const QString&, const QString&)> cb) {
        m_onDrop = std::move(cb);
    }

    int preferredContentHeight() const {
        if (count() == 0) return 78;
        int total = 10;
        for (int i = 0; i < count(); ++i) {
            const int rh = sizeHintForRow(i);
            total += (rh > 0 ? rh : 72);
        }
        return std::clamp(total, 78, 520);
    }

protected:
    void startDrag(Qt::DropActions /*supportedActions*/) override {
        QListWidgetItem* item = currentItem();
        if (!item) return;
        const QString workItemId = item->data(kRoleCardId).toString();
        if (workItemId.isEmpty()) return;

        auto* mime = new QMimeData();
        mime->setData(QString::fromLatin1(kMimeWorkItemId), workItemId.toUtf8());

        auto* drag = new QDrag(this);
        drag->setMimeData(mime);

        const QModelIndex idx = indexFromItem(item);
        const QRect itemRect = visualItemRect(item);
        const int pmW = std::clamp(itemRect.width() > 40 ? itemRect.width() : viewport()->width(), 160, 280);
        const int pmH = std::clamp(itemRect.height() > 30 ? itemRect.height() : 78, 48, 180);

        QPixmap pm(pmW, pmH);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            QStyleOptionViewItem opt;
            initViewItemOption(&opt);
            opt.rect = QRect(0, 0, pmW, pmH);
            opt.state |= QStyle::State_Selected;
            if (itemDelegate()) {
                itemDelegate()->paint(&p, opt, idx);
            }
        }
        drag->setPixmap(pm);
        drag->setHotSpot(QPoint(pmW / 2, 16));
        drag->exec(Qt::MoveAction);
    }

    void dragEnterEvent(QDragEnterEvent* e) override {
        if (e->mimeData() && e->mimeData()->hasFormat(QString::fromLatin1(kMimeWorkItemId))) {
            m_dropHover = true;
            viewport()->update();
            e->acceptProposedAction();
            return;
        }
        e->ignore();
    }

    void dragMoveEvent(QDragMoveEvent* e) override {
        if (e->mimeData() && e->mimeData()->hasFormat(QString::fromLatin1(kMimeWorkItemId))) {
            if (!m_dropHover) {
                m_dropHover = true;
                viewport()->update();
            }
            e->acceptProposedAction();
            return;
        }
        e->ignore();
    }

    void dragLeaveEvent(QDragLeaveEvent* e) override {
        m_dropHover = false;
        viewport()->update();
        QListWidget::dragLeaveEvent(e);
    }

    void dropEvent(QDropEvent* e) override {
        m_dropHover = false;
        viewport()->update();
        if (!e->mimeData() || !e->mimeData()->hasFormat(QString::fromLatin1(kMimeWorkItemId))) {
            e->ignore();
            return;
        }
        const QString workItemId = QString::fromUtf8(e->mimeData()->data(QString::fromLatin1(kMimeWorkItemId)));
        e->setDropAction(Qt::MoveAction);
        e->accept();
        if (!workItemId.isEmpty() && m_onDrop) {
            auto cb = m_onDrop;
            const QString targetStatus = m_status;
            const QString targetLane = m_laneKey;
            QTimer::singleShot(0, [cb, workItemId, targetStatus, targetLane]() {
                cb(workItemId, targetStatus, targetLane);
            });
        }
    }

    void paintEvent(QPaintEvent* e) override {
        QListWidget::paintEvent(e);
        QPainter p(viewport());
        if (m_dropHover) {
            QColor hl = palette().color(QPalette::Highlight);
            QColor fill = hl;
            fill.setAlpha(24);
            p.fillRect(viewport()->rect(), fill);

            QPen pen(hl, 2, Qt::DashLine);
            p.setPen(pen);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.drawRect(viewport()->rect().adjusted(2, 2, -3, -3));
        } else if (count() == 0 && !m_swimlaneCell) {
            p.setRenderHint(QPainter::TextAntialiasing, true);
            QColor hintCol = palette().color(QPalette::WindowText);
            hintCol.setAlpha(110);
            p.setPen(hintCol);
            QFont f = font();
            f.setPointSizeF(std::max(8.0, f.pointSizeF() - 0.5));
            p.setFont(f);
            p.drawText(viewport()->rect().adjusted(8, 12, -8, -12),
                       Qt::AlignTop | Qt::AlignHCenter,
                       QObject::tr("Drop items here"));
        }
    }

private:
    QString m_status;
    QString m_laneKey;
    bool m_swimlaneCell = false;
    bool m_dropHover = false;
    std::function<void(const QString&, const QString&, const QString&)> m_onDrop;
};

} // namespace detail

// ---------------------------------------------------------------------------
// KanbanBoardWidget Implementation
// ---------------------------------------------------------------------------
KanbanBoardWidget::KanbanBoardWidget(WorkspaceService* ws, QWidget* parent)
    : QWidget(parent),
      m_ws(ws) {
    setObjectName(QStringLiteral("KanbanBoardWidget"));
    loadSettings();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Built-in Edge-to-Edge Control Bar (matching GanttControlsBar & CalendarControlsBar)
    auto barParts = createModuleCommandBar(this, QStringLiteral("KanbanControlsBar"), true);
    auto* row = barParts.rowWidget;
    auto* bar = barParts.rowLayout;

    bar->addWidget(makeToolbarLabel(tr("Swimlanes:"), row));
    m_swimlaneCombo = new QComboBox(row);
    m_swimlaneCombo->setObjectName(QStringLiteral("KanbanSwimlaneCombo"));
    m_swimlaneCombo->addItem(tr("None (Columns Only)"), static_cast<int>(SwimlaneMode::None));
    m_swimlaneCombo->addItem(tr("By Epic / Parent"), static_cast<int>(SwimlaneMode::ByParentEpic));
    m_swimlaneCombo->addItem(tr("By Owner"), static_cast<int>(SwimlaneMode::ByOwner));
    m_swimlaneCombo->addItem(tr("By Priority"), static_cast<int>(SwimlaneMode::ByPriority));
    m_swimlaneCombo->addItem(tr("By Sprint"), static_cast<int>(SwimlaneMode::BySprint));
    m_swimlaneCombo->addItem(tr("By Work Item Type"), static_cast<int>(SwimlaneMode::ByType));
    m_swimlaneCombo->setMinimumWidth(145);
    styleToolbarInput(m_swimlaneCombo);
    bar->addWidget(m_swimlaneCombo);

    bar->addWidget(makeToolbarSeparator(row));

    bar->addWidget(makeToolbarLabel(tr("Cards:"), row));
    m_densityCombo = new QComboBox(row);
    m_densityCombo->setObjectName(QStringLiteral("KanbanDensityCombo"));
    m_densityCombo->addItem(tr("Compact"), static_cast<int>(CardDensity::Compact));
    m_densityCombo->addItem(tr("Standard"), static_cast<int>(CardDensity::Standard));
    m_densityCombo->addItem(tr("Detailed"), static_cast<int>(CardDensity::Detailed));
    m_densityCombo->setMinimumWidth(96);
    styleToolbarInput(m_densityCombo);
    bar->addWidget(m_densityCombo);

    bar->addWidget(makeToolbarSeparator(row));

    m_expandLanesBtn = new QPushButton(tr("Expand Lanes"), row);
    m_expandLanesBtn->setObjectName(QStringLiteral("KanbanExpandLanesBtn"));
    m_expandLanesBtn->setToolTip(tr("Expand all swimlanes"));
    styleToolbarButton(m_expandLanesBtn);
    bar->addWidget(m_expandLanesBtn);

    m_collapseLanesBtn = new QPushButton(tr("Collapse Lanes"), row);
    m_collapseLanesBtn->setObjectName(QStringLiteral("KanbanCollapseLanesBtn"));
    m_collapseLanesBtn->setToolTip(tr("Collapse all swimlanes"));
    styleToolbarButton(m_collapseLanesBtn);
    bar->addWidget(m_collapseLanesBtn);

    bar->addStretch(1);

    m_kpiLabel = makeToolbarLabel(QString(), row);
    m_kpiLabel->setObjectName(QStringLiteral("KanbanKpiLabel"));
    m_kpiLabel->setFont(AppSettings::makeBoldFont(m_kpiLabel->font()));
    m_kpiLabel->setAlignment(Qt::AlignVCenter | Qt::AlignRight);
    bar->addWidget(m_kpiLabel);

    finalizeModuleCommandBar(barParts);
    root->addWidget(barParts.container);

    // Board Canvas Container (6px margins below edge-to-edge control bar)
    auto* canvasHost = new QWidget(this);
    auto* canvasLay = new QVBoxLayout(canvasHost);
    canvasLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                  kModuleContentMargin, kModuleContentMargin);
    canvasLay->setSpacing(4);

    // Sticky Top Column Header Scroll Area (shown in Swimlane modes)
    m_stickyHeaderScroll = new QScrollArea(canvasHost);
    m_stickyHeaderScroll->setObjectName(QStringLiteral("KanbanStickyHeaderScroll"));
    m_stickyHeaderScroll->setFrameShape(QFrame::NoFrame);
    m_stickyHeaderScroll->setWidgetResizable(true);
    m_stickyHeaderScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_stickyHeaderScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_stickyHeaderScroll->setVisible(false);
    canvasLay->addWidget(m_stickyHeaderScroll);

    // Main Board Scroll Area
    m_boardScroll = new QScrollArea(canvasHost);
    m_boardScroll->setObjectName(QStringLiteral("KanbanBoardScroll"));
    m_boardScroll->setFrameShape(QFrame::NoFrame);
    m_boardScroll->setWidgetResizable(true);
    canvasLay->addWidget(m_boardScroll, 1);

    root->addWidget(canvasHost, 1);

    // Sync horizontal scrolling between main board and sticky column header strip
    connect(m_boardScroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (m_stickyHeaderScroll && m_stickyHeaderScroll->isVisible()) {
            m_stickyHeaderScroll->horizontalScrollBar()->setValue(val);
        }
    });
    m_boardScroll->verticalScrollBar()->installEventFilter(this);
    m_boardScroll->viewport()->installEventFilter(this);

    // Wire control bar interactions
    connect(m_swimlaneCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        const int val = m_swimlaneCombo->itemData(idx).toInt();
        setSwimlaneMode(static_cast<SwimlaneMode>(val));
    });
    connect(m_densityCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        const int val = m_densityCombo->itemData(idx).toInt();
        setCardDensity(static_cast<CardDensity>(val));
    });
    connect(m_expandLanesBtn, &QPushButton::clicked, this, &KanbanBoardWidget::expandAllSwimlanes);
    connect(m_collapseLanesBtn, &QPushButton::clicked, this, &KanbanBoardWidget::collapseAllSwimlanes);

    updateControlsBarState();
    updateKpiSummary();
    rebuildBoard();
}

bool KanbanBoardWidget::eventFilter(QObject* watched, QEvent* event) {
    if (m_boardScroll
        && (watched == m_boardScroll->verticalScrollBar() || watched == m_boardScroll->viewport())
        && (event->type() == QEvent::Show || event->type() == QEvent::Hide || event->type() == QEvent::Resize)) {
        syncStickyHeaderScrollbarPadding();
    }
    return QWidget::eventFilter(watched, event);
}

void KanbanBoardWidget::loadSettings() {
    const QSettings s = AppSettings::store();

    const int savedMode = s.value(QStringLiteral("kanban/swimlane_mode"),
                                  static_cast<int>(SwimlaneMode::None)).toInt();
    if (savedMode >= static_cast<int>(SwimlaneMode::None)
        && savedMode <= static_cast<int>(SwimlaneMode::ByType)) {
        m_swimlaneMode = static_cast<SwimlaneMode>(savedMode);
    } else {
        m_swimlaneMode = SwimlaneMode::None;
    }

    const int savedDensity = s.value(QStringLiteral("kanban/card_density"),
                                     static_cast<int>(CardDensity::Standard)).toInt();
    if (savedDensity >= static_cast<int>(CardDensity::Compact)
        && savedDensity <= static_cast<int>(CardDensity::Detailed)) {
        m_cardDensity = static_cast<CardDensity>(savedDensity);
    } else {
        m_cardDensity = CardDensity::Standard;
    }

    const QStringList savedCols = s.value(QStringLiteral("kanban/visible_columns")).toStringList();
    m_visibleCols = savedCols.isEmpty() ? defaultVisibleColumns() : savedCols;

    m_wipLimits.clear();
    for (const QString& st : allWorkflowStatuses()) {
        const int lim = s.value(QStringLiteral("kanban/wip_limits/%1").arg(st), 0).toInt();
        if (lim > 0) {
            m_wipLimits.insert(st, lim);
        }
    }

    m_collapsedCols.clear();
    const QStringList collapsedList = s.value(QStringLiteral("kanban/collapsed_columns")).toStringList();
    for (const QString& st : collapsedList) {
        if (!st.trimmed().isEmpty()) {
            m_collapsedCols.insert(st.trimmed());
        }
    }
}

void KanbanBoardWidget::saveSwimlaneMode() const {
    AppSettings::store().setValue(QStringLiteral("kanban/swimlane_mode"), static_cast<int>(m_swimlaneMode));
}

void KanbanBoardWidget::saveCardDensity() const {
    AppSettings::store().setValue(QStringLiteral("kanban/card_density"), static_cast<int>(m_cardDensity));
}

void KanbanBoardWidget::saveVisibleColumns() const {
    AppSettings::store().setValue(QStringLiteral("kanban/visible_columns"), m_visibleCols);
}

void KanbanBoardWidget::saveWipLimit(const QString& status, int limit) const {
    QSettings s = AppSettings::store();
    const QString key = QStringLiteral("kanban/wip_limits/%1").arg(status);
    if (limit > 0) {
        s.setValue(key, limit);
    } else {
        s.remove(key);
    }
}

void KanbanBoardWidget::saveCollapsedColumns() const {
    QStringList list = m_collapsedCols.values();
    std::sort(list.begin(), list.end());
    AppSettings::store().setValue(QStringLiteral("kanban/collapsed_columns"), list);
}

void KanbanBoardWidget::updateControlsBarState() {
    if (m_swimlaneCombo) {
        const QSignalBlocker blocker(m_swimlaneCombo);
        const int idx = m_swimlaneCombo->findData(static_cast<int>(m_swimlaneMode));
        if (idx >= 0) m_swimlaneCombo->setCurrentIndex(idx);
    }
    if (m_densityCombo) {
        const QSignalBlocker blocker(m_densityCombo);
        const int idx = m_densityCombo->findData(static_cast<int>(m_cardDensity));
        if (idx >= 0) m_densityCombo->setCurrentIndex(idx);
    }
    const bool hasSwimlanes = (m_swimlaneMode != SwimlaneMode::None);
    if (m_expandLanesBtn) m_expandLanesBtn->setVisible(hasSwimlanes);
    if (m_collapseLanesBtn) m_collapseLanesBtn->setVisible(hasSwimlanes);
}

void KanbanBoardWidget::setWorkItems(const QList<WorkItem>& filteredItems,
                                     const QList<WorkItem>& allItems,
                                     const QList<Sprint>& sprints,
                                     const QSet<QString>& suspectIds) {
    m_filteredItems = filteredItems;
    m_allItems = allItems;
    m_sprints = sprints;
    m_suspectIds = suspectIds;
    m_blockedByDepIds = computeBlockedByDepIds();
    updateKpiSummary();
    rebuildBoard();
}

void KanbanBoardWidget::setSwimlaneMode(SwimlaneMode mode) {
    if (m_swimlaneMode == mode) {
        updateControlsBarState();
        return;
    }
    m_swimlaneMode = mode;
    saveSwimlaneMode();
    updateControlsBarState();
    rebuildBoard();
}

void KanbanBoardWidget::setCardDensity(CardDensity density) {
    if (m_cardDensity == density) {
        updateControlsBarState();
        return;
    }
    m_cardDensity = density;
    saveCardDensity();
    updateControlsBarState();
    rebuildBoard();
}

void KanbanBoardWidget::setVisibleColumns(const QStringList& cols) {
    QStringList sanitized;
    for (const QString& c : cols) {
        if (!c.trimmed().isEmpty() && !sanitized.contains(c.trimmed())) {
            sanitized.append(c.trimmed());
        }
    }
    if (sanitized.isEmpty()) {
        sanitized = defaultVisibleColumns();
    }
    m_visibleCols = sanitized;
    saveVisibleColumns();
    updateKpiSummary();
    rebuildBoard();
}

void KanbanBoardWidget::setWipLimit(const QString& status, int limit) {
    const int clamped = std::clamp(limit, 0, 50);
    if (clamped > 0) {
        m_wipLimits.insert(status, clamped);
    } else {
        m_wipLimits.remove(status);
    }
    saveWipLimit(status, clamped);
    updateKpiSummary();
    rebuildBoard();
}

int KanbanBoardWidget::wipLimit(const QString& status) const {
    return m_wipLimits.value(status, 0);
}

void KanbanBoardWidget::setColumnCollapsed(const QString& status, bool collapsed) {
    if (collapsed) {
        m_collapsedCols.insert(status);
    } else {
        m_collapsedCols.remove(status);
    }
    saveCollapsedColumns();
    rebuildBoard();
}

bool KanbanBoardWidget::isColumnCollapsed(const QString& status) const {
    return m_collapsedCols.contains(status);
}

void KanbanBoardWidget::expandAllSwimlanes() {
    if (m_collapsedLanes.isEmpty()) return;
    m_collapsedLanes.clear();
    rebuildBoard();
}

void KanbanBoardWidget::collapseAllSwimlanes() {
    if (m_swimlaneMode == SwimlaneMode::None) return;
    const auto groups = buildSwimlaneGroups();
    for (const auto& g : groups) {
        m_collapsedLanes.insert(g.key);
    }
    rebuildBoard();
}

QString KanbanBoardWidget::kpiSummaryText() const {
    return m_kpiLabel ? m_kpiLabel->text() : QString();
}

int KanbanBoardWidget::visibleColumnCount() const {
    return static_cast<int>(m_visibleCols.size());
}

int KanbanBoardWidget::visibleSwimlaneCount() const {
    return m_visibleSwimlaneCount;
}

bool KanbanBoardWidget::isColumnOverWip(const QString& status) const {
    const int lim = m_wipLimits.value(status, 0);
    if (lim <= 0) return false;
    int count = 0;
    for (const auto& w : m_filteredItems) {
        if (w.status == status) ++count;
    }
    return count > lim;
}

void KanbanBoardWidget::selectCard(const QString& workItemId) {
    m_selectedWorkItemId = workItemId;
    m_syncingSelection = true;
    detail::KanbanLaneListWidget* matchedLane = nullptr;
    QListWidgetItem* matchedItem = nullptr;

    for (auto* lane : m_allLanes) {
        if (!lane) continue;
        QListWidgetItem* foundInLane = nullptr;
        for (int i = 0; i < lane->count(); ++i) {
            QListWidgetItem* it = lane->item(i);
            if (it && it->data(kRoleCardId).toString() == workItemId) {
                foundInLane = it;
                break;
            }
        }
        if (foundInLane && !matchedItem) {
            lane->setCurrentItem(foundInLane);
            foundInLane->setSelected(true);
            lane->scrollToItem(foundInLane, QAbstractItemView::PositionAtCenter);
            matchedLane = lane;
            matchedItem = foundInLane;
        } else {
            lane->clearSelection();
            lane->setCurrentRow(-1);
        }
    }
    m_syncingSelection = false;

    if (matchedLane && m_boardScroll) {
        m_boardScroll->ensureWidgetVisible(matchedLane, 24, 24);
    }
}

void KanbanBoardWidget::showColumnsAndWipMenu(const QPoint& globalPos) {
    QMenu menu(this);
    const QStringList& allStatuses = allWorkflowStatuses();

    for (const QString& st : allStatuses) {
        auto* act = menu.addAction(st);
        act->setCheckable(true);
        act->setChecked(m_visibleCols.contains(st));
        connect(act, &QAction::toggled, this, [this, st](bool checked) {
            if (checked) {
                if (!m_visibleCols.contains(st)) {
                    QStringList ordered;
                    for (const QString& s : allWorkflowStatuses()) {
                        if (m_visibleCols.contains(s) || s == st) ordered.append(s);
                    }
                    setVisibleColumns(ordered);
                }
            } else if (m_visibleCols.size() > 1) {
                QStringList updated = m_visibleCols;
                updated.removeAll(st);
                setVisibleColumns(updated);
            }
        });
    }

    menu.addSeparator();
    auto* wipMenu = menu.addMenu(tr("WIP Limits"));
    for (const QString& st : m_visibleCols) {
        const int lim = wipLimit(st);
        const QString label = (lim > 0)
            ? tr("%1 (Limit: %2)...").arg(st).arg(lim)
            : tr("%1 (No Limit)...").arg(st);
        wipMenu->addAction(label, this, [this, st]() {
            promptWipLimitDialog(st);
        });
    }

    menu.addSeparator();
    menu.addAction(tr("Show All Columns"), this, [this]() {
        setVisibleColumns(allWorkflowStatuses());
    });
    menu.addAction(tr("Reset Default Columns"), this, [this]() {
        setVisibleColumns(defaultVisibleColumns());
    });
    auto* expandColsAct = menu.addAction(tr("Expand All Collapsed Columns"), this, [this]() {
        if (!m_collapsedCols.isEmpty()) {
            m_collapsedCols.clear();
            saveCollapsedColumns();
            rebuildBoard();
        }
    });
    expandColsAct->setEnabled(!m_collapsedCols.isEmpty());

    menu.exec(globalPos);
}

void KanbanBoardWidget::promptWipLimitDialog(const QString& status) {
    bool ok = false;
    const int current = wipLimit(status);
    const int value = QInputDialog::getInt(
        this,
        tr("WIP Limit — %1").arg(status),
        tr("Maximum work items allowed in \"%1\" (0 = No Limit):").arg(status),
        current,
        0,
        50,
        1,
        &ok);
    if (ok) {
        setWipLimit(status, value);
    }
}

void KanbanBoardWidget::showEmptyLaneContextMenu(const QString& status,
                                                 const QString& laneKey,
                                                 const QPoint& globalPos) {
    QMenu menu(this);
    menu.addAction(IconProvider::add(), tr("New Work Item in %1...").arg(status), this, [this, status, laneKey]() {
        emit requestQuickCreate(status, m_swimlaneMode, laneKey);
    });
    menu.addAction(tr("Set WIP Limit..."), this, [this, status]() {
        promptWipLimitDialog(status);
    });
    menu.addAction(tr("Collapse Column"), this, [this, status]() {
        setColumnCollapsed(status, true);
    });
    menu.addSeparator();
    menu.addAction(tr("Configure Columns..."), this, [this, globalPos]() {
        showColumnsAndWipMenu(globalPos);
    });
    menu.exec(globalPos);
}

QSet<QString> KanbanBoardWidget::computeBlockedByDepIds() const {
    QSet<QString> blocked;
    if (!m_ws || !m_ws->isOpen()) return blocked;

    QMap<QString, QString> statusById;
    for (const auto& w : m_allItems) {
        statusById.insert(w.id, w.status);
    }
    for (const auto& w : m_filteredItems) {
        for (const auto& in : m_ws->index().incomingLinks(w.id)) {
            if (in.relation == QLatin1String("blocks")) {
                const QString blockerStatus = statusById.value(in.sourceId);
                if (!isDoneStatus(blockerStatus)) {
                    blocked.insert(w.id);
                    break;
                }
            }
        }
    }
    return blocked;
}

void KanbanBoardWidget::updateKpiSummary() {
    if (!m_kpiLabel) return;

    const QDate today = QDate::currentDate();
    const int totalItems = static_cast<int>(m_filteredItems.size());
    int totalPoints = 0;
    double totalEstHours = 0.0;
    int blockedCount = 0;
    int overdueCount = 0;

    QMap<QString, int> colCounts;
    QMap<QString, int> colPoints;
    QMap<QString, double> colHours;

    for (const auto& w : m_filteredItems) {
        totalPoints += std::max(0, w.storyPoints);
        totalEstHours += std::max(0.0, w.estimatedHours);
        if (w.status == QLatin1String("Blocked") || m_blockedByDepIds.contains(w.id)) {
            ++blockedCount;
        }
        if (isItemOverdue(w, today)) {
            ++overdueCount;
        }
        colCounts[w.status] += 1;
        colPoints[w.status] += std::max(0, w.storyPoints);
        colHours[w.status] += std::max(0.0, w.estimatedHours);
    }

    const QString summary = QStringLiteral("Items: %1  ·  Points: %2  ·  Est: %3  ·  Blocked: %4  ·  Overdue: %5")
                                .arg(totalItems)
                                .arg(totalPoints)
                                .arg(formatHoursCompact(totalEstHours))
                                .arg(blockedCount)
                                .arg(overdueCount);
    m_kpiLabel->setText(summary);

    // Rich breakdown tooltip per column + WIP breaches
    QStringList rows;
    QStringList breaches;
    int visibleTotal = 0;
    for (const QString& col : m_visibleCols) {
        const int c = colCounts.value(col, 0);
        visibleTotal += c;
        const int lim = wipLimit(col);
        const bool over = (lim > 0 && c > lim);
        QString wipText = lim > 0 ? QStringLiteral(" / %1").arg(lim) : QString();
        if (over) {
            wipText += QStringLiteral(" [WIP!]");
            breaches.append(QStringLiteral("%1 (%2 / %3)").arg(col).arg(c).arg(lim));
        }
        rows.append(QStringLiteral("<tr><td><b>%1</b></td><td align='right'>%2%3</td><td align='right'>%4 pt</td><td align='right'>%5</td></tr>")
                        .arg(col.toHtmlEscaped())
                        .arg(c)
                        .arg(wipText.toHtmlEscaped())
                        .arg(colPoints.value(col, 0))
                        .arg(formatHoursCompact(colHours.value(col, 0.0))));
    }
    const int hiddenCount = totalItems - visibleTotal;

    QString tip = QStringLiteral("<b>%1</b><table cellspacing='4'>%2</table>")
                      .arg(tr("Kanban Column Breakdown").toHtmlEscaped(), rows.join(QString()));
    if (hiddenCount > 0) {
        tip += QStringLiteral("<br/><i>%1</i>")
                   .arg(tr("%1 item(s) in hidden status columns").arg(hiddenCount).toHtmlEscaped());
    }
    if (!breaches.isEmpty()) {
        tip += QStringLiteral("<br/><b>%1:</b> %2")
                   .arg(tr("WIP Breaches").toHtmlEscaped(), breaches.join(QStringLiteral(", ")).toHtmlEscaped());
    }
    m_kpiLabel->setToolTip(tip);
}

QString KanbanBoardWidget::resolveEpicGroupId(const WorkItem& w, const QMap<QString, WorkItem>& allById) const {
    const QString normSelf = normalizeWorkItemType(w.workItemType);
    if (normSelf == QLatin1String("Epic") && w.parentId.trimmed().isEmpty()) {
        return w.id;
    }

    QString topEpic;
    QString cur = w.parentId.trimmed();
    QSet<QString> visited;
    visited.insert(w.id);

    while (!cur.isEmpty() && allById.contains(cur) && !visited.contains(cur)) {
        visited.insert(cur);
        const WorkItem& parent = allById.value(cur);
        if (normalizeWorkItemType(parent.workItemType) == QLatin1String("Epic")) {
            topEpic = parent.id;
        }
        cur = parent.parentId.trimmed();
    }

    if (!topEpic.isEmpty()) return topEpic;
    if (!w.parentId.trimmed().isEmpty() && allById.contains(w.parentId.trimmed())) {
        return w.parentId.trimmed();
    }
    if (normSelf == QLatin1String("Epic")) {
        return w.id;
    }
    return {};
}

QString KanbanBoardWidget::laneKeyForItem(const WorkItem& w, const QMap<QString, WorkItem>& allById) const {
    switch (m_swimlaneMode) {
    case SwimlaneMode::None:
        return {};
    case SwimlaneMode::ByParentEpic:
        return resolveEpicGroupId(w, allById);
    case SwimlaneMode::ByOwner:
        return w.owner.trimmed();
    case SwimlaneMode::ByPriority:
        return w.priority.trimmed();
    case SwimlaneMode::BySprint:
        return w.sprint.trimmed();
    case SwimlaneMode::ByType:
        return normalizeWorkItemType(w.workItemType);
    }
    return {};
}

QList<KanbanBoardWidget::SwimlaneGroup> KanbanBoardWidget::buildSwimlaneGroups() const {
    QList<SwimlaneGroup> groups;
    if (m_swimlaneMode == SwimlaneMode::None) return groups;

    QMap<QString, WorkItem> allById;
    for (const auto& w : m_allItems) {
        allById.insert(w.id, w);
    }
    for (const auto& w : m_filteredItems) {
        if (!allById.contains(w.id)) allById.insert(w.id, w);
    }

    QMap<QString, QList<WorkItem>> buckets;
    for (const auto& w : m_filteredItems) {
        const QString key = laneKeyForItem(w, allById);
        buckets[key].append(w);
    }

    QStringList orderedKeys;
    auto appendIfPresent = [&](const QString& k) {
        if (buckets.contains(k) && !orderedKeys.contains(k)) {
            orderedKeys.append(k);
        }
    };

    switch (m_swimlaneMode) {
    case SwimlaneMode::None:
        break;
    case SwimlaneMode::ByParentEpic: {
        QStringList nonEmpty;
        for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
            if (!it.key().isEmpty()) nonEmpty.append(it.key());
        }
        std::sort(nonEmpty.begin(), nonEmpty.end(), [](const QString& a, const QString& b) {
            return a.compare(b, Qt::CaseInsensitive) < 0;
        });
        orderedKeys = nonEmpty;
        appendIfPresent(QString());
        break;
    }
    case SwimlaneMode::ByOwner: {
        QStringList owners;
        for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
            if (!it.key().isEmpty()) owners.append(it.key());
        }
        std::sort(owners.begin(), owners.end(), [](const QString& a, const QString& b) {
            return a.compare(b, Qt::CaseInsensitive) < 0;
        });
        orderedKeys = owners;
        appendIfPresent(QString());
        break;
    }
    case SwimlaneMode::ByPriority: {
        for (const QString& p : workItemPriorities()) {
            appendIfPresent(p);
        }
        QStringList extras;
        for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
            if (!it.key().isEmpty() && !orderedKeys.contains(it.key())) extras.append(it.key());
        }
        std::sort(extras.begin(), extras.end());
        orderedKeys.append(extras);
        appendIfPresent(QString());
        break;
    }
    case SwimlaneMode::BySprint: {
        for (const auto& sp : m_sprints) {
            if (!sp.name.trimmed().isEmpty()) appendIfPresent(sp.name.trimmed());
            if (!sp.id.trimmed().isEmpty()) appendIfPresent(sp.id.trimmed());
        }
        QStringList extras;
        for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
            if (!it.key().isEmpty() && !orderedKeys.contains(it.key())) extras.append(it.key());
        }
        std::sort(extras.begin(), extras.end(), [](const QString& a, const QString& b) {
            return a.compare(b, Qt::CaseInsensitive) < 0;
        });
        orderedKeys.append(extras);
        appendIfPresent(QString());
        break;
    }
    case SwimlaneMode::ByType: {
        for (const QString& t : safeWorkItemTypes()) {
            appendIfPresent(t);
        }
        QStringList extras;
        for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
            if (!it.key().isEmpty() && !orderedKeys.contains(it.key())) extras.append(it.key());
        }
        std::sort(extras.begin(), extras.end());
        orderedKeys.append(extras);
        appendIfPresent(QString());
        break;
    }
    }

    for (const QString& key : orderedKeys) {
        SwimlaneGroup g;
        g.key = key;
        g.items = buckets.value(key);
        switch (m_swimlaneMode) {
        case SwimlaneMode::None:
            g.title = key;
            break;
        case SwimlaneMode::ByParentEpic:
            if (key.isEmpty()) {
                g.title = tr("Unassigned / No Parent");
            } else if (allById.contains(key)) {
                const auto& p = allById.value(key);
                g.title = QStringLiteral("%1 — %2").arg(p.id, p.summary);
            } else {
                g.title = key;
            }
            break;
        case SwimlaneMode::ByOwner:
            g.title = key.isEmpty() ? tr("Unassigned") : key;
            break;
        case SwimlaneMode::ByPriority:
            g.title = key.isEmpty() ? tr("Unset Priority") : key;
            break;
        case SwimlaneMode::BySprint:
            g.title = key.isEmpty() ? tr("Backlog / No Sprint") : key;
            break;
        case SwimlaneMode::ByType:
            g.title = key.isEmpty() ? tr("Other") : workItemTypeDisplayName(key);
            break;
        }
        groups.append(g);
    }

    return groups;
}

detail::KanbanLaneListWidget* KanbanBoardWidget::createLaneList(const QString& status,
                                                                const QString& laneKey,
                                                                const QList<WorkItem>& items,
                                                                bool compactEmptyHeight,
                                                                QWidget* parent) {
    auto* list = new detail::KanbanLaneListWidget(status, laneKey, compactEmptyHeight, parent);
    list->setItemDelegate(new KanbanCardDelegate(m_cardDensity, list));

    const QDate today = QDate::currentDate();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws ? m_ws->collectLinkTagSummary() : LinkTagSummary{};

    for (const auto& w : items) {
        QStringList footerParts;
        if (!w.owner.trimmed().isEmpty()) footerParts.append(w.owner.trimmed());
        if (!w.sprint.trimmed().isEmpty()) footerParts.append(w.sprint.trimmed());
        if (!w.dueDate.trimmed().isEmpty()) footerParts.append(w.dueDate.trimmed());
        if (w.spentHours > 0.0 && w.estimatedHours > 0.0) {
            footerParts.append(QStringLiteral("%1/%2")
                                   .arg(formatHoursCompact(w.spentHours).chopped(1),
                                        formatHoursCompact(w.estimatedHours)));
        } else if (w.estimatedHours > 0.0) {
            footerParts.append(formatHoursCompact(w.estimatedHours));
        } else if (w.spentHours > 0.0) {
            footerParts.append(formatHoursCompact(w.spentHours));
        }

        QList<TagBadge> autoTags = AutoTagEngine::evaluateWorkItem(
            w,
            tagCfg,
            linkSummary.linkedIds.contains(w.id),
            linkSummary.suspectIds.contains(w.id) || m_suspectIds.contains(w.id),
            today);
        if (tagCfg.enabled && tagCfg.blocked && m_blockedByDepIds.contains(w.id)) {
            const bool hasBlocked = std::any_of(autoTags.cbegin(), autoTags.cend(), [](const TagBadge& b) {
                return b.id == QLatin1String("blocked");
            });
            if (!hasBlocked) {
                TagBadge depBlocked;
                depBlocked.id = QStringLiteral("blocked");
                depBlocked.label = QCoreApplication::translate("plm::AutoTagEngine", "Blocked");
                depBlocked.tooltip = tr("Blocked by an unresolved dependency.");
                depBlocked.isAuto = true;
                depBlocked.category = QStringLiteral("blocked");
                autoTags.append(depBlocked);
            }
        }
        const QList<TagBadge> mergedBadges = AutoTagEngine::mergeTags(w.tags, autoTags);

        auto* li = new QListWidgetItem(list);
        li->setIcon(IconProvider::workItemType(w.workItemType));
        li->setData(kRoleCardId, w.id);
        li->setData(kRoleCardSummary, w.summary);
        li->setData(kRoleCardPriority, w.priority);
        li->setData(kRoleCardFooter, footerParts.join(QStringLiteral(" • ")));
        li->setData(kRoleCardType, normalizeWorkItemType(w.workItemType));
        li->setData(kRoleCardStoryPoints, w.storyPoints);
        li->setData(kRoleCardProgress, computeWorkItemProgress(w));
        li->setData(kRoleCardOverdue, isItemOverdue(w, QDate::currentDate()));
        li->setData(kTagBadgesRole, QVariant::fromValue(mergedBadges));
        if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(mergedBadges, list->palette())) {
            li->setData(kRoleCardTextColor, *tagColor);
        }
        if (m_ws) {
            li->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id));
        }
        if (!m_selectedWorkItemId.isEmpty() && w.id == m_selectedWorkItemId) {
            li->setSelected(true);
            list->setCurrentItem(li);
        }
    }

    QPointer<KanbanBoardWidget> self(this);
    list->setOnDropCallback([self](const QString& workItemId, const QString& targetStatus, const QString& targetLane) {
        if (self) self->handleLaneDrop(workItemId, targetStatus, targetLane);
    });

    connect(list, &QListWidget::itemClicked, this, [this, list](QListWidgetItem* it) {
        if (it) handleLaneSelectionChanged(list, it->data(kRoleCardId).toString());
    });
    connect(list, &QListWidget::currentItemChanged, this, [this, list](QListWidgetItem* cur, QListWidgetItem*) {
        if (cur) handleLaneSelectionChanged(list, cur->data(kRoleCardId).toString());
    });
    connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
        if (it) emit requestOpenArtifactEditor(it->data(kRoleCardId).toString());
    });
    connect(list, &QListWidget::customContextMenuRequested, this, [this, list, status, laneKey](const QPoint& pos) {
        const QPoint gPos = list->viewport()->mapToGlobal(pos);
        if (auto* it = list->itemAt(pos)) {
            emit requestContextMenu(it->data(kRoleCardId).toString(), gPos);
        } else {
            showEmptyLaneContextMenu(status, laneKey, gPos);
        }
    });

    m_allLanes.append(list);
    return list;
}

void KanbanBoardWidget::handleLaneSelectionChanged(detail::KanbanLaneListWidget* sourceLane,
                                                   const QString& workItemId) {
    if (m_syncingSelection || workItemId.isEmpty()) return;
    m_syncingSelection = true;
    for (auto* lane : m_allLanes) {
        if (lane && lane != sourceLane) {
            lane->clearSelection();
            lane->setCurrentRow(-1);
        }
    }
    m_syncingSelection = false;
    m_selectedWorkItemId = workItemId;
    emit artifactSelected(workItemId);
}

void KanbanBoardWidget::handleLaneDrop(const QString& workItemId,
                                       const QString& targetStatus,
                                       const QString& targetLaneKey) {
    if (workItemId.isEmpty() || targetStatus.isEmpty()) return;

    QMap<QString, WorkItem> allById;
    for (const auto& w : m_allItems) allById.insert(w.id, w);
    for (const auto& w : m_filteredItems) {
        if (!allById.contains(w.id)) allById.insert(w.id, w);
    }

    if (allById.contains(workItemId)) {
        const WorkItem& existing = allById.value(workItemId);
        const bool sameStatus = (existing.status == targetStatus);
        const bool sameLane = (m_swimlaneMode == SwimlaneMode::None)
            || (laneKeyForItem(existing, allById) == targetLaneKey);
        if (sameStatus && sameLane) {
            return;
        }
    }

    m_selectedWorkItemId = workItemId;
    emit cardMoved(workItemId, targetStatus, m_swimlaneMode, targetLaneKey);
}

void KanbanBoardWidget::rebuildBoard() {
    m_allLanes.clear();
    m_stickyHeaderSpacer = nullptr;
    m_visibleSwimlaneCount = 0;

    if (m_stickyHeaderScroll) {
        if (QWidget* oldHdr = m_stickyHeaderScroll->takeWidget()) {
            oldHdr->deleteLater();
        }
    }
    if (m_boardScroll) {
        if (QWidget* oldBoard = m_boardScroll->takeWidget()) {
            oldBoard->deleteLater();
        }
    }

    if (m_swimlaneMode == SwimlaneMode::None) {
        if (m_stickyHeaderScroll) m_stickyHeaderScroll->setVisible(false);
        buildColumnsOnlyBoard();
    } else {
        if (m_stickyHeaderScroll) m_stickyHeaderScroll->setVisible(true);
        buildSwimlaneBoard();
    }
}

void KanbanBoardWidget::buildColumnsOnlyBoard() {
    auto* container = new QWidget(m_boardScroll);
    auto* hLay = new QHBoxLayout(container);
    hLay->setContentsMargins(0, 0, 0, 0);
    hLay->setSpacing(6);

    const int colMinW = AppSettings::kanbanColumnWidth();
    const QStringList cols = m_visibleCols.isEmpty() ? defaultVisibleColumns() : m_visibleCols;
    QPointer<KanbanBoardWidget> self(this);

    for (const QString& colSt : cols) {
        QList<WorkItem> colItems;
        int colPoints = 0;
        double colHours = 0.0;
        for (const auto& w : m_filteredItems) {
            if (w.status == colSt) {
                colItems.append(w);
                colPoints += std::max(0, w.storyPoints);
                colHours += std::max(0.0, w.estimatedHours);
            }
        }
        const int lim = wipLimit(colSt);

        if (m_collapsedCols.contains(colSt)) {
            auto* strip = new KanbanCollapsedColumnWidget(
                colSt,
                static_cast<int>(colItems.size()),
                lim,
                false,
                [self, colSt]() {
                    if (self) self->setColumnCollapsed(colSt, false);
                },
                container);
            hLay->addWidget(strip, 0);
            continue;
        }

        auto* colFrame = new QFrame(container);
        colFrame->setObjectName(QStringLiteral("KanbanColumn_%1").arg(colSt));
        colFrame->setFrameShape(QFrame::StyledPanel);
        colFrame->setFrameShadow(QFrame::Sunken);
        colFrame->setMinimumWidth(colMinW);

        auto* cLay = new QVBoxLayout(colFrame);
        cLay->setContentsMargins(2, 2, 2, 2);
        cLay->setSpacing(3);

        auto* header = new KanbanColumnHeaderWidget(
            colSt,
            static_cast<int>(colItems.size()),
            lim,
            colPoints,
            colHours,
            [self, colSt]() {
                if (self) emit self->requestQuickCreate(colSt, SwimlaneMode::None, QString());
            },
            [self, colSt]() {
                if (self) self->setColumnCollapsed(colSt, true);
            },
            [self, colSt](const QPoint& gPos) {
                if (self) self->showEmptyLaneContextMenu(colSt, QString(), gPos);
            },
            colFrame);
        cLay->addWidget(header);

        auto* lane = createLaneList(colSt, QString(), colItems, false, colFrame);
        cLay->addWidget(lane, 1);

        hLay->addWidget(colFrame, 1);
    }

    m_boardScroll->setWidget(container);
}

void KanbanBoardWidget::buildSwimlaneBoard() {
    const int colMinW = AppSettings::kanbanColumnWidth();
    const QStringList cols = m_visibleCols.isEmpty() ? defaultVisibleColumns() : m_visibleCols;
    QPointer<KanbanBoardWidget> self(this);

    // 1. Sticky Top Column Headers aligned 1:1 with swimlane cells
    auto* stickyWidget = new QWidget(m_stickyHeaderScroll);
    auto* stickyLay = new QHBoxLayout(stickyWidget);
    stickyLay->setContentsMargins(0, 0, 0, 0);
    stickyLay->setSpacing(6);

    int maxHdrH = 48;
    for (const QString& colSt : cols) {
        int count = 0;
        int pts = 0;
        double hrs = 0.0;
        for (const auto& w : m_filteredItems) {
            if (w.status == colSt) {
                ++count;
                pts += std::max(0, w.storyPoints);
                hrs += std::max(0.0, w.estimatedHours);
            }
        }
        const int lim = wipLimit(colSt);

        if (m_collapsedCols.contains(colSt)) {
            auto* collapsedHdr = new KanbanCollapsedColumnWidget(
                colSt,
                count,
                lim,
                true,
                [self, colSt]() {
                    if (self) self->setColumnCollapsed(colSt, false);
                },
                stickyWidget);
            stickyLay->addWidget(collapsedHdr, 0);
            maxHdrH = std::max(maxHdrH, 48);
        } else {
            auto* header = new KanbanColumnHeaderWidget(
                colSt,
                count,
                lim,
                pts,
                hrs,
                [self, colSt]() {
                    if (self) emit self->requestQuickCreate(colSt, self->m_swimlaneMode, QString());
                },
                [self, colSt]() {
                    if (self) self->setColumnCollapsed(colSt, true);
                },
                [self, colSt](const QPoint& gPos) {
                    if (self) self->showEmptyLaneContextMenu(colSt, QString(), gPos);
                },
                stickyWidget);
            header->setMinimumWidth(colMinW);
            stickyLay->addWidget(header, 1);
            maxHdrH = std::max(maxHdrH, header->sizeHint().height());
        }
    }

    m_stickyHeaderSpacer = new QWidget(stickyWidget);
    m_stickyHeaderSpacer->setFixedWidth(0);
    stickyLay->addWidget(m_stickyHeaderSpacer, 0);

    m_stickyHeaderScroll->setFixedHeight(maxHdrH + 2);
    m_stickyHeaderScroll->setWidget(stickyWidget);

    // 2. Swimlane Rows Body
    auto* boardWidget = new QWidget(m_boardScroll);
    auto* boardLay = new QVBoxLayout(boardWidget);
    boardLay->setContentsMargins(0, 0, 0, 0);
    boardLay->setSpacing(6);

    const QList<SwimlaneGroup> groups = buildSwimlaneGroups();
    m_visibleSwimlaneCount = static_cast<int>(groups.size());

    if (groups.isEmpty()) {
        auto* emptyLbl = new QLabel(tr("No work items match the current filters."), boardWidget);
        emptyLbl->setAlignment(Qt::AlignCenter);
        emptyLbl->setForegroundRole(QPalette::WindowText);
        emptyLbl->setMinimumHeight(80);
        boardLay->addWidget(emptyLbl);
    }

    for (const auto& group : groups) {
        const bool isCollapsed = m_collapsedLanes.contains(group.key);

        int doneCount = 0;
        int totalPts = 0;
        double totalHrs = 0.0;
        for (const auto& w : group.items) {
            if (isDoneStatus(w.status)) ++doneCount;
            totalPts += std::max(0, w.storyPoints);
            totalHrs += std::max(0.0, w.estimatedHours);
        }

        QIcon laneIcon;
        switch (m_swimlaneMode) {
        case SwimlaneMode::ByParentEpic:
            laneIcon = group.key.isEmpty() ? IconProvider::tasks() : IconProvider::workItemType(QStringLiteral("Epic"));
            break;
        case SwimlaneMode::ByOwner:
            laneIcon = IconProvider::tasks();
            break;
        case SwimlaneMode::ByPriority:
            laneIcon = IconProvider::lifecycle();
            break;
        case SwimlaneMode::BySprint:
            laneIcon = IconProvider::sprint();
            break;
        case SwimlaneMode::ByType:
            laneIcon = IconProvider::workItemType(group.key);
            break;
        case SwimlaneMode::None:
            break;
        }

        auto* laneSection = new QWidget(boardWidget);
        laneSection->setObjectName(QStringLiteral("KanbanSwimlane_%1")
                                       .arg(group.key.isEmpty() ? QStringLiteral("unassigned") : group.key));
        auto* secLay = new QVBoxLayout(laneSection);
        secLay->setContentsMargins(0, 0, 0, 0);
        secLay->setSpacing(3);

        const QString laneKeyCopy = group.key;
        auto* laneHeader = new KanbanSwimlaneHeaderWidget(
            group.title,
            laneIcon,
            isCollapsed,
            doneCount,
            static_cast<int>(group.items.size()),
            totalPts,
            totalHrs,
            [self, laneKeyCopy]() {
                if (!self) return;
                if (self->m_collapsedLanes.contains(laneKeyCopy)) {
                    self->m_collapsedLanes.remove(laneKeyCopy);
                } else {
                    self->m_collapsedLanes.insert(laneKeyCopy);
                }
                self->rebuildBoard();
            },
            laneSection);
        secLay->addWidget(laneHeader);

        if (!isCollapsed) {
            auto* cellsHost = new QWidget(laneSection);
            auto* cellsLay = new QHBoxLayout(cellsHost);
            cellsLay->setContentsMargins(0, 0, 0, 0);
            cellsLay->setSpacing(6);

            int rowTargetH = 78;
            QList<detail::KanbanLaneListWidget*> rowLanes;
            QList<QWidget*> collapsedCells;

            for (const QString& colSt : cols) {
                QList<WorkItem> cellItems;
                for (const auto& w : group.items) {
                    if (w.status == colSt) cellItems.append(w);
                }

                if (m_collapsedCols.contains(colSt)) {
                    auto* stub = new QPushButton(cellItems.isEmpty() ? QString() : QString::number(cellItems.size()), cellsHost);
                    stub->setFlat(true);
                    stub->setFixedWidth(kCollapsedColWidth);
                    stub->setCursor(Qt::PointingHandCursor);
                    stub->setToolTip(tr("%1 (%2 items in this swimlane) — Click to expand column")
                                         .arg(colSt)
                                         .arg(cellItems.size()));
                    connect(stub, &QPushButton::clicked, this, [self, colSt]() {
                        if (self) {
                            QTimer::singleShot(0, [self, colSt]() {
                                if (self) self->setColumnCollapsed(colSt, false);
                            });
                        }
                    });
                    cellsLay->addWidget(stub, 0);
                    collapsedCells.append(stub);
                } else {
                    auto* cellLane = createLaneList(colSt, group.key, cellItems, true, cellsHost);
                    cellLane->setMinimumWidth(colMinW);
                    rowTargetH = std::max(rowTargetH, cellLane->preferredContentHeight());
                    cellsLay->addWidget(cellLane, 1);
                    rowLanes.append(cellLane);
                }
            }

            for (auto* lane : rowLanes) {
                lane->setFixedHeight(rowTargetH);
            }
            for (auto* stub : collapsedCells) {
                stub->setFixedHeight(rowTargetH);
            }

            secLay->addWidget(cellsHost);
        }

        boardLay->addWidget(laneSection);
    }

    boardLay->addStretch(1);
    m_boardScroll->setWidget(boardWidget);
    QTimer::singleShot(0, this, [self]() {
        if (self) self->syncStickyHeaderScrollbarPadding();
    });
}

void KanbanBoardWidget::syncStickyHeaderScrollbarPadding() {
    if (!m_stickyHeaderSpacer || !m_boardScroll) return;
    auto* vbar = m_boardScroll->verticalScrollBar();
    const int pad = (vbar && vbar->isVisible()) ? vbar->width() : 0;
    if (m_stickyHeaderSpacer->width() != pad) {
        m_stickyHeaderSpacer->setFixedWidth(pad);
    }
}

} // namespace plm
