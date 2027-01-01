#include "ui/views/ScheduleView.h"
#include "core/service/SprintMetricsService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/IconProvider.h"
#include "ui/common/LayoutPersistence.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/SortableItems.h"
#include "ui/common/SprintBurndownWidget.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagEditorWidget.h"
#include "ui/common/TagPillDelegate.h"
#include "ui/common/TagRenderer.h"
#include "ui/common/WrappedColumnsHelper.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextCharFormat>
#include <QTextEdit>
#include <QTimer>
#include <QToolTip>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace plm {

namespace {
constexpr int kRoleItemId      = Qt::UserRole + 1;
constexpr int kRoleEventDate   = Qt::UserRole + 2;
constexpr int kRoleRowKind     = Qt::UserRole + 3;
constexpr int kRoleSourceIndex = Qt::UserRole + 4;
constexpr int kRoleHasChildren = Qt::UserRole + 5;

constexpr int kRoleMsKind      = Qt::UserRole;     // "milestone", "work_item", "test_plan", "baseline"
constexpr int kRoleMsId        = Qt::UserRole + 1; // artifact / milestone ID
constexpr int kRoleMsParentId  = Qt::UserRole + 2; // owning milestone ID for child rows

QString milestoneColumnText(const Milestone& ms,
                            int col,
                            const QString& projectLabel,
                            const QString& progressText,
                            const QString& tagsText = {}) {
    switch (col) {
    case 0: return ms.id;
    case 1: return ms.title;
    case 2: return projectLabel;
    case 3: return ms.phaseId;
    case 4: return ms.gateCode;
    case 5: return ms.targetDate;
    case 6: return ms.status;
    case 7: return ms.owner;
    case 8: return progressText;
    case 9: return QObject::tr("Milestone");
    case 10: return tagsText;
    default: return {};
    }
}

enum GanttRowKind {
    RowProjectHeader = 0,
    RowSprintGroup   = 1,
    RowMilestone     = 2,
    RowWorkItem      = 3
};

QString formatDateRange(const QString& startDate, const QString& endDate) {
    if (!startDate.isEmpty() && !endDate.isEmpty()) {
        return QStringLiteral("%1 → %2").arg(startDate, endDate);
    }
    return !endDate.isEmpty() ? endDate : startDate;
}

enum class EventVisualKind {
    Milestone,
    Sprint,
    CriticalTask,
    StandardTask
};

struct CalendarEvent {
    QDate date;
    QString artifactId;
    QString displayId;
    QString title;
    QString category;
    QIcon icon;
    QString status;
    QString owner;
    QString tooltipHtml;
    QColor bgColor;
    QColor bgBottomColor;
    QColor bevelLight;
    QColor bevelDark;
    QColor borderColor;
    QColor textColor;
    QColor autoTagTextColor;
    EventVisualKind visualKind = EventVisualKind::StandardTask;
    int sortOrder = 0; // 0 = Milestone, 1 = Sprint, 2 = WorkItem
    bool overdue = false;
};

struct GanttMinimapBand {
    double x1 = 0.0;
    double x2 = 0.0;
};

struct GanttMinimapBar {
    double x1 = 0.0;
    double x2 = 0.0;
    int row = 0;
    QColor color;
    bool isMilestone = false;
};

// Crisp 3D raised beveled header cell for the 3-tier Gantt timeline header
class GanttHeaderCellItem : public QGraphicsItem {
public:
    GanttHeaderCellItem(const QRectF& rect,
                        const QString& text,
                        const QFont& font,
                        const QColor& textColor,
                        const QColor& fillTop,
                        const QColor& fillBot,
                        const QColor& bevelHi,
                        const QColor& bevelLo)
        : m_rect(rect),
          m_text(text),
          m_font(font),
          m_textColor(textColor),
          m_fillTop(fillTop),
          m_fillBot(fillBot),
          m_bevelHi(bevelHi),
          m_bevelLo(bevelLo) {
        setZValue(10.0);
    }

    QRectF boundingRect() const override { return m_rect.adjusted(-1.0, -1.0, 1.0, 1.0); }

    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override {
        const int x0 = qRound(m_rect.left());
        const int y0 = qRound(m_rect.top());
        const int x1 = qRound(m_rect.right());
        const int y1 = qRound(m_rect.bottom());
        const QRect r(x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0));

        p->save();
        p->setRenderHint(QPainter::Antialiasing, false);
        p->setRenderHint(QPainter::TextAntialiasing, true);
        p->setClipRect(r);

        QLinearGradient grad(r.topLeft(), r.bottomLeft());
        grad.setColorAt(0.0, m_fillTop);
        grad.setColorAt(1.0, m_fillBot);
        p->fillRect(r, grad);

        // Classic 3D raised bevel: light top/left, dark bottom/right
        p->setPen(m_bevelHi);
        p->drawLine(r.left(), r.top(), r.right() - 1, r.top());
        p->drawLine(r.left(), r.top(), r.left(), r.bottom() - 1);

        p->setPen(m_bevelLo);
        p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
        p->drawLine(r.right(), r.top(), r.right(), r.bottom());

        if (!m_text.isEmpty() && r.width() >= 6) {
            p->setFont(m_font);
            p->setPen(m_textColor);
            p->drawText(r.adjusted(1, 0, -1, 0), Qt::AlignCenter | Qt::TextSingleLine, m_text);
        }
        p->restore();
    }

private:
    QRectF m_rect;
    QString m_text;
    QFont m_font;
    QColor m_textColor;
    QColor m_fillTop;
    QColor m_fillBot;
    QColor m_bevelHi;
    QColor m_bevelLo;
};

// Crisp framed TODAY (YYYY-MM-DD) marker badge beside the vertical crimson TODAY line
class GanttTodayBadgeItem : public QGraphicsItem {
public:
    GanttTodayBadgeItem(const QRectF& rect,
                        const QString& text,
                        const QFont& font,
                        const QColor& bg,
                        const QColor& border,
                        const QColor& fg)
        : m_rect(rect), m_text(text), m_font(font), m_bg(bg), m_border(border), m_fg(fg) {
        setZValue(22.0);
    }

    QRectF boundingRect() const override { return m_rect.adjusted(-1.0, -1.0, 1.0, 1.0); }

    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override {
        const QRect r = m_rect.toAlignedRect();
        p->save();
        p->setRenderHint(QPainter::Antialiasing, false);
        p->setRenderHint(QPainter::TextAntialiasing, true);
        p->fillRect(r, m_bg);
        p->setPen(QPen(m_border, 1));
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->setFont(m_font);
        p->setPen(m_fg);
        p->drawText(r.adjusted(4, 0, -4, 0), Qt::AlignCenter | Qt::TextSingleLine, m_text);
        p->restore();
    }

private:
    QRectF m_rect;
    QString m_text;
    QFont m_font;
    QColor m_bg;
    QColor m_border;
    QColor m_fg;
};

// Classic 3D metallic-gradient horizontal task bar (single-click inspects, double-click opens editor)
class ClickableGanttBar : public QGraphicsItem {
public:
    ClickableGanttBar(const QRectF& rect,
                      int pct,
                      bool blocked,
                      bool dark,
                      const QString& artifactId,
                      std::function<void(const QString&)> onSelect,
                      std::function<void(const QString&)> onOpen)
        : m_rect(rect),
          m_pct(std::clamp(pct, 0, 100)),
          m_blocked(blocked),
          m_dark(dark),
          m_id(artifactId),
          m_onSelect(std::move(onSelect)),
          m_onOpen(std::move(onOpen)) {
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
        setZValue(5.0);
        if (!m_id.isEmpty()) {
            setData(kRoleItemId, m_id);
            setData(kRoleRowKind, static_cast<int>(RowWorkItem));
        }
    }

    QRectF boundingRect() const override { return m_rect.adjusted(-1.0, -1.0, 1.0, 1.0); }

    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override {
        const QRectF r = m_rect;
        if (r.width() <= 0.5 || r.height() <= 0.5) return;

        p->save();
        p->setRenderHint(QPainter::Antialiasing, false);

        // Remaining portion gradient (silver-gray or crimson-red if Blocked)
        QLinearGradient remGrad(r.topLeft(), r.bottomLeft());
        if (m_blocked) {
            remGrad.setColorAt(0.0,  QColor(0xE0, 0x52, 0x52));
            remGrad.setColorAt(0.48, QColor(0xB4, 0x23, 0x23));
            remGrad.setColorAt(1.0,  QColor(0x87, 0x14, 0x14));
        } else if (m_dark) {
            remGrad.setColorAt(0.0,  QColor(0xC2, 0xC6, 0xCC));
            remGrad.setColorAt(0.48, QColor(0x98, 0x9E, 0xA8));
            remGrad.setColorAt(1.0,  QColor(0x74, 0x7A, 0x84));
        } else {
            remGrad.setColorAt(0.0,  QColor(0xEC, 0xEC, 0xEC));
            remGrad.setColorAt(0.48, QColor(0xCE, 0xCE, 0xCE));
            remGrad.setColorAt(1.0,  QColor(0xB2, 0xB2, 0xB2));
        }
        p->fillRect(r, remGrad);

        // Completed progress portion: metallic emerald-green gradient
        if (m_pct > 0) {
            const double progW = std::clamp(r.width() * (m_pct / 100.0), 2.0, r.width());
            const QRectF progRect(r.left(), r.top(), progW, r.height());
            QLinearGradient doneGrad(progRect.topLeft(), progRect.bottomLeft());
            doneGrad.setColorAt(0.0,  QColor(0x5B, 0xD3, 0x88));
            doneGrad.setColorAt(0.48, QColor(0x27, 0x9D, 0x55));
            doneGrad.setColorAt(1.0,  QColor(0x1B, 0x7D, 0x42));
            p->fillRect(progRect, doneGrad);

            if (m_pct < 100 && progW < r.width() - 1.5) {
                p->setPen(QPen(QColor(0x1E, 0x5E, 0x36), 1.0));
                p->drawLine(QPointF(r.left() + progW, r.top() + 1.0),
                            QPointF(r.left() + progW, r.bottom() - 1.0));
            }
        }

        // Sharp 1px dark outer outline
        QColor borderCol = m_dark ? QColor(0x1B, 0x1E, 0x24) : QColor(0x3D, 0x42, 0x4B);
        if (m_blocked && m_pct < 100) {
            borderCol = QColor(0x5C, 0x10, 0x10);
        } else if (m_pct >= 100) {
            borderCol = QColor(0x14, 0x55, 0x2D);
        }
        p->setPen(QPen(borderCol, 1.0));
        p->drawRect(r);

        p->restore();
    }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onSelect && !m_id.isEmpty()) m_onSelect(m_id);
        QGraphicsItem::mousePressEvent(ev);
    }
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onOpen && !m_id.isEmpty()) m_onOpen(m_id);
        QGraphicsItem::mouseDoubleClickEvent(ev);
    }

private:
    QRectF m_rect;
    int m_pct = 0;
    bool m_blocked = false;
    bool m_dark = false;
    QString m_id;
    std::function<void(const QString&)> m_onSelect;
    std::function<void(const QString&)> m_onOpen;
};

// Classic MS Project summary bar (thin charcoal/black bar with metallic highlight & downward bracket end-caps)
class ClickableGanttSummaryBar : public QGraphicsItem {
public:
    ClickableGanttSummaryBar(double x1,
                             double x2,
                             double cy,
                             int pct,
                             bool showProgressOverlay,
                             bool dark,
                             const QString& artifactId,
                             std::function<void(const QString&)> onSelect,
                             std::function<void(const QString&)> onOpen)
        : m_x1(x1),
          m_x2(x2),
          m_cy(cy),
          m_pct(std::clamp(pct, 0, 100)),
          m_showProgressOverlay(showProgressOverlay),
          m_dark(dark),
          m_id(artifactId),
          m_onSelect(std::move(onSelect)),
          m_onOpen(std::move(onOpen)) {
        if (!m_id.isEmpty()) {
            setAcceptHoverEvents(true);
            setCursor(Qt::PointingHandCursor);
        }
        setZValue(6.0);
    }

    QRectF boundingRect() const override {
        return QRectF(m_x1 - 2.0, m_cy - 5.0, std::max(6.0, m_x2 - m_x1 + 4.0), 14.0);
    }

    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override {
        const double w = std::max(4.0, m_x2 - m_x1);
        const double barH = 5.0;
        const double barY = m_cy - 3.0;
        const double capW = std::min(6.0, std::max(2.5, w * 0.28));
        const double capDrop = 4.0;

        p->save();
        p->setRenderHint(QPainter::Antialiasing, false);

        const QRectF barRect(m_x1, barY, w, barH);

        // Remaining portion: metallic silver/white matching ClickableGanttBar
        QLinearGradient remGrad(barRect.topLeft(), barRect.bottomLeft());
        if (m_dark) {
            remGrad.setColorAt(0.0,  QColor(0x62, 0x68, 0x74));
            remGrad.setColorAt(0.45, QColor(0x47, 0x4C, 0x56));
            remGrad.setColorAt(1.0,  QColor(0x32, 0x36, 0x3E));
        } else {
            remGrad.setColorAt(0.0,  QColor(0xEC, 0xEC, 0xEC));
            remGrad.setColorAt(0.45, QColor(0xCE, 0xCE, 0xCE));
            remGrad.setColorAt(1.0,  QColor(0xB2, 0xB2, 0xB2));
        }
        p->fillRect(barRect, remGrad);

        // Completed portion: metallic emerald-green matching ClickableGanttBar
        const int pct = std::clamp(m_pct, 0, 100);
        if (pct > 0) {
            const double progW = std::clamp(w * (pct / 100.0), 1.0, w);
            QLinearGradient doneGrad(barRect.topLeft(), barRect.bottomLeft());
            doneGrad.setColorAt(0.0,  QColor(0x5B, 0xD3, 0x88));
            doneGrad.setColorAt(0.45, QColor(0x27, 0x9D, 0x55));
            doneGrad.setColorAt(1.0,  QColor(0x1B, 0x7D, 0x42));
            p->fillRect(QRectF(m_x1, barY, progW, barH), doneGrad);
            if (pct < 100) {
                p->setPen(QPen(QColor(0x16, 0x5C, 0x31), 1.0));
                p->drawLine(QPointF(m_x1 + progW, barY), QPointF(m_x1 + progW, barY + barH));
            }
        }

        const QColor borderCol = m_dark ? QColor(0x18, 0x1B, 0x20) : QColor(0x4A, 0x4E, 0x54);
        const QColor greenCap  = QColor(0x27, 0x9D, 0x55);
        const QColor lightCap  = m_dark ? QColor(0x4E, 0x54, 0x5F) : QColor(0xD2, 0xD2, 0xD2);

        p->setPen(QPen(borderCol, 1.0));
        // Crisp 1px border around bar
        p->drawLine(QPointF(m_x1, barY), QPointF(m_x1 + w, barY));
        p->drawLine(QPointF(m_x1, barY + barH), QPointF(m_x1 + w, barY + barH));

        // Downward-pointing diamond/bracket end-caps at left & right ends
        p->setRenderHint(QPainter::Antialiasing, true);
        p->setBrush(pct > 0 ? greenCap : lightCap);
        QPolygonF leftCap;
        leftCap << QPointF(m_x1, barY)
                << QPointF(m_x1 + capW, barY)
                << QPointF(m_x1 + capW, barY + barH)
                << QPointF(m_x1 + capW * 0.5, barY + barH + capDrop)
                << QPointF(m_x1, barY + barH);
        p->drawPolygon(leftCap);

        p->setBrush(pct >= 100 ? greenCap : lightCap);
        QPolygonF rightCap;
        rightCap << QPointF(m_x1 + w - capW, barY)
                 << QPointF(m_x1 + w, barY)
                 << QPointF(m_x1 + w, barY + barH)
                 << QPointF(m_x1 + w - capW * 0.5, barY + barH + capDrop)
                 << QPointF(m_x1 + w - capW, barY + barH);
        p->drawPolygon(rightCap);

        p->restore();
    }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onSelect && !m_id.isEmpty()) m_onSelect(m_id);
        QGraphicsItem::mousePressEvent(ev);
    }
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onOpen && !m_id.isEmpty()) m_onOpen(m_id);
        QGraphicsItem::mouseDoubleClickEvent(ev);
    }

private:
    double m_x1 = 0.0;
    double m_x2 = 0.0;
    double m_cy = 0.0;
    int m_pct = 0;
    bool m_showProgressOverlay = false;
    bool m_dark = false;
    QString m_id;
    std::function<void(const QString&)> m_onSelect;
    std::function<void(const QString&)> m_onOpen;
};

// Classic 3D beveled deep-blue milestone diamond
class ClickableGanttDiamond : public QGraphicsPolygonItem {
public:
    ClickableGanttDiamond(double cx,
                          double cy,
                          double radius,
                          const QString& artifactId,
                          std::function<void(const QString&)> onSelect,
                          std::function<void(const QString&)> onOpen)
        : QGraphicsPolygonItem(QPolygonF()
                               << QPointF(cx, cy - radius)
                               << QPointF(cx + radius, cy)
                               << QPointF(cx, cy + radius)
                               << QPointF(cx - radius, cy)),
          m_cx(cx),
          m_cy(cy),
          m_r(radius),
          m_id(artifactId),
          m_onSelect(std::move(onSelect)),
          m_onOpen(std::move(onOpen)) {
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
        setZValue(7.0);
        if (!m_id.isEmpty()) {
            setData(kRoleItemId, m_id);
            setData(kRoleRowKind, static_cast<int>(RowMilestone));
        }
    }

    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override {
        const QPointF top(m_cx, m_cy - m_r);
        const QPointF right(m_cx + m_r, m_cy);
        const QPointF bottom(m_cx, m_cy + m_r);
        const QPointF left(m_cx - m_r, m_cy);

        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);

        QLinearGradient grad(QPointF(m_cx - m_r, m_cy - m_r), QPointF(m_cx + m_r, m_cy + m_r));
        grad.setColorAt(0.0, QColor(0x4E, 0x74, 0xC4));
        grad.setColorAt(0.5, QColor(0x2B, 0x52, 0xA6));
        grad.setColorAt(1.0, QColor(0x1D, 0x3A, 0x8A));

        p->setPen(QPen(QColor(0x0F, 0x20, 0x52), 1.1));
        p->setBrush(grad);
        p->drawPolygon(polygon());

        // Inner top-left 3D highlight & bottom-right shadow edge
        p->setPen(QPen(QColor(0x88, 0xAB, 0xEE), 1.0));
        p->drawLine(QPointF(left.x() + 1.2, left.y()), QPointF(top.x(), top.y() + 1.2));
        p->drawLine(QPointF(top.x(), top.y() + 1.2), QPointF(right.x() - 1.2, right.y()));

        p->setPen(QPen(QColor(0x11, 0x24, 0x5A), 1.0));
        p->drawLine(QPointF(right.x() - 1.2, right.y()), QPointF(bottom.x(), bottom.y() - 1.2));
        p->drawLine(QPointF(bottom.x(), bottom.y() - 1.2), QPointF(left.x() + 1.2, left.y()));

        p->restore();
    }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onSelect && !m_id.isEmpty()) m_onSelect(m_id);
        QGraphicsPolygonItem::mousePressEvent(ev);
    }
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onOpen && !m_id.isEmpty()) m_onOpen(m_id);
        QGraphicsPolygonItem::mouseDoubleClickEvent(ev);
    }

private:
    double m_cx = 0.0;
    double m_cy = 0.0;
    double m_r = 6.0;
    QString m_id;
    std::function<void(const QString&)> m_onSelect;
    std::function<void(const QString&)> m_onOpen;
};

QColor blendColors(const QColor& a, const QColor& b, double bRatio) {
    const double aRatio = 1.0 - bRatio;
    return QColor(
        qRound(a.red() * aRatio + b.red() * bRatio),
        qRound(a.green() * aRatio + b.green() * bRatio),
        qRound(a.blue() * aRatio + b.blue() * bRatio)
    );
}
} // namespace

// ---------------------------------------------------------------------------
// EvolutionCalendarGrid: native Qt6 custom calendar grid (Month / Week / WorkWeek / Day)
// ---------------------------------------------------------------------------
class EvolutionCalendarGrid : public QWidget {
public:
    enum class Mode { Day, WorkWeek, Week, Month };

    EvolutionCalendarGrid(std::function<void(const QDate&)> onDateSelected,
                          std::function<void(const QString&)> onArtifactSelected,
                          std::function<void(const QString&)> onArtifactOpen,
                          std::function<void(const QString&, const QPoint&)> onArtifactContextMenu = {},
                          QWidget* parent = nullptr)
        : QWidget(parent),
          m_onDateSelected(std::move(onDateSelected)),
          m_onArtifactSelected(std::move(onArtifactSelected)),
          m_onArtifactOpen(std::move(onArtifactOpen)),
          m_onArtifactContextMenu(std::move(onArtifactContextMenu)) {
        setObjectName(QStringLiteral("EvolutionCalendarGrid"));
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumSize(400, 300);
    }

    void setMode(Mode mode) {
        if (m_mode == mode) return;
        m_mode = mode;
        update();
    }

    void setAnchorDate(const QDate& date) {
        if (!date.isValid() || m_anchorDate == date) return;
        m_anchorDate = date;
        update();
    }

    void setEvents(const QList<CalendarEvent>& events) {
        m_eventsByDate.clear();
        for (const auto& ev : events) {
            if (ev.date.isValid()) {
                m_eventsByDate[ev.date].append(ev);
            }
        }
        update();
    }

    void setSelectedArtifactId(const QString& id) {
        if (m_selectedArtifactId == id) return;
        m_selectedArtifactId = id;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        m_eventHits.clear();
        m_dayHits.clear();

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);

        const QPalette pal = palette();
        const QColor baseBg = pal.base().color();
        const bool dark = baseBg.lightness() < 128;
        const QColor outMonthBg = dark ? QColor(0x22, 0x24, 0x28) : QColor(0xC8, 0xC8, 0xC8);
        QColor weekendBg = dark ? blendColors(baseBg, QColor(0, 0, 0), 0.16) : QColor(0xF4, 0xF4, 0xF2);
        if (weekendBg == baseBg) weekendBg = blendColors(baseBg, pal.mid().color(), 0.08);
        const QColor gridColor = dark ? QColor(0x1E, 0x21, 0x26) : QColor(0x8E, 0x8E, 0x8A);
        const QColor hdrBg = dark ? QColor(0x36, 0x3A, 0x40) : QColor(0xDF, 0xDF, 0xDB);

        const int w = width();
        const int h = height();
        if (w < 40 || h < 40) return;

        p.fillRect(rect(), baseBg);

        if (m_mode == Mode::Month) {
            paintMonthMode(p, w, h, pal, dark, baseBg, outMonthBg, weekendBg, gridColor);
        } else if (m_mode == Mode::Week || m_mode == Mode::WorkWeek) {
            paintWeekMode(p, w, h, pal, dark, baseBg, weekendBg, hdrBg, gridColor,
                          m_mode == Mode::WorkWeek ? 5 : 7);
        } else {
            paintDayMode(p, w, h, pal, dark, baseBg, hdrBg, gridColor);
        }
    }

    void mousePressEvent(QMouseEvent* ev) override {
        if (ev->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(ev);
            return;
        }
        const QPoint pos = ev->pos();
        for (int i = m_eventHits.size() - 1; i >= 0; --i) {
            if (m_eventHits[i].rect.contains(pos)) {
                const CalendarEvent& hit = m_eventHits[i].event;
                if (hit.date.isValid() && m_onDateSelected) {
                    m_onDateSelected(hit.date);
                }
                if (!hit.artifactId.isEmpty()) {
                    m_selectedArtifactId = hit.artifactId;
                    if (m_onArtifactSelected) m_onArtifactSelected(hit.artifactId);
                }
                update();
                return;
            }
        }
        for (const auto& dayHit : m_dayHits) {
            if (dayHit.rect.contains(pos)) {
                if (m_onDateSelected) m_onDateSelected(dayHit.date);
                return;
            }
        }
        QWidget::mousePressEvent(ev);
    }

    void mouseDoubleClickEvent(QMouseEvent* ev) override {
        if (ev->button() != Qt::LeftButton) {
            QWidget::mouseDoubleClickEvent(ev);
            return;
        }
        const QPoint pos = ev->pos();
        for (int i = m_eventHits.size() - 1; i >= 0; --i) {
            if (m_eventHits[i].rect.contains(pos)) {
                const CalendarEvent& hit = m_eventHits[i].event;
                if (!hit.artifactId.isEmpty() && m_onArtifactOpen) {
                    m_onArtifactOpen(hit.artifactId);
                }
                return;
            }
        }
        QWidget::mouseDoubleClickEvent(ev);
    }

    void mouseMoveEvent(QMouseEvent* ev) override {
        const QPoint pos = ev->pos();
        for (int i = m_eventHits.size() - 1; i >= 0; --i) {
            if (m_eventHits[i].rect.contains(pos)) {
                setCursor(Qt::PointingHandCursor);
                const QString& tip = m_eventHits[i].event.tooltipHtml;
                if (!tip.isEmpty()) {
                    QToolTip::showText(ev->globalPosition().toPoint(), tip, this, m_eventHits[i].rect);
                }
                return;
            }
        }
        unsetCursor();
        QToolTip::hideText();
        QWidget::mouseMoveEvent(ev);
    }

    void leaveEvent(QEvent* ev) override {
        unsetCursor();
        QToolTip::hideText();
        QWidget::leaveEvent(ev);
    }

    void contextMenuEvent(QContextMenuEvent* ev) override {
        const QPoint pos = ev->pos();
        for (int i = m_eventHits.size() - 1; i >= 0; --i) {
            if (m_eventHits[i].rect.contains(pos)) {
                const CalendarEvent& hit = m_eventHits[i].event;
                if (!hit.artifactId.isEmpty()) {
                    if (hit.date.isValid() && m_onDateSelected) {
                        m_onDateSelected(hit.date);
                    }
                    m_selectedArtifactId = hit.artifactId;
                    if (m_onArtifactSelected) m_onArtifactSelected(hit.artifactId);
                    update();
                    if (m_onArtifactContextMenu) {
                        m_onArtifactContextMenu(hit.artifactId, ev->globalPos());
                    }
                    ev->accept();
                    return;
                }
            }
        }
        QWidget::contextMenuEvent(ev);
    }

private:
    static void drawBeveledHeaderCell(QPainter& p,
                                      const QRect& r,
                                      const QString& text,
                                      const QFont& font,
                                      bool dark,
                                      const QColor& textColor,
                                      int alignFlags = Qt::AlignCenter,
                                      int hPad = 4) {
        if (r.width() <= 2 || r.height() <= 2) return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setRenderHint(QPainter::TextAntialiasing, true);

        const QColor fillCol = dark ? QColor(0x35, 0x39, 0x41) : QColor(0xE0, 0xE0, 0xDC);
        p.fillRect(r, fillCol);

        const QColor bevelHi = dark ? QColor(0x58, 0x5E, 0x69) : QColor(0xFF, 0xFF, 0xFF);
        const QColor bevelLo = dark ? QColor(0x1B, 0x1D, 0x22) : QColor(0x94, 0x94, 0x90);

        p.setPen(bevelHi);
        p.drawLine(r.left(), r.top(), r.right() - 1, r.top());
        p.drawLine(r.left(), r.top(), r.left(), r.bottom() - 1);

        p.setPen(bevelLo);
        p.drawLine(r.left(), r.bottom(), r.right(), r.bottom());
        p.drawLine(r.right(), r.top(), r.right(), r.bottom());

        p.setFont(font);
        p.setPen(textColor);
        p.drawText(r.adjusted(hPad, 0, -hPad, 0), alignFlags | Qt::TextSingleLine, text);
        p.restore();
    }

    static void drawSemanticEventIcon(QPainter& p, const QRect& iconRect, const CalendarEvent& ev) {
        const int cx = iconRect.center().x();
        const int cy = iconRect.center().y();

        p.save();
        switch (ev.visualKind) {
        case EventVisualKind::Milestone: {
            p.setRenderHint(QPainter::Antialiasing, true);
            QPolygonF dm;
            dm << QPointF(cx, cy - 4.0)
               << QPointF(cx + 4.0, cy)
               << QPointF(cx, cy + 4.0)
               << QPointF(cx - 4.0, cy);
            p.setPen(QPen(QColor(0x1C, 0x35, 0x58), 1.0));
            p.setBrush(QColor(0xFF, 0xFF, 0xFF));
            p.drawPolygon(dm);
            break;
        }
        case EventVisualKind::Sprint: {
            p.setRenderHint(QPainter::Antialiasing, false);
            // Tiny flag: vertical pole + pennant
            p.setPen(QPen(QColor(0x2B, 0x1C, 0x06), 1.0));
            p.drawLine(cx - 3, cy - 4, cx - 3, cy + 4);
            QPolygon pennant;
            pennant << QPoint(cx - 2, cy - 4)
                    << QPoint(cx + 4, cy - 2)
                    << QPoint(cx - 2, cy + 1);
            p.setBrush(QColor(0xFF, 0xF5, 0xD6));
            p.drawPolygon(pennant);
            break;
        }
        case EventVisualKind::CriticalTask: {
            p.setRenderHint(QPainter::Antialiasing, true);
            QPolygonF dm;
            dm << QPointF(cx, cy - 4.0)
               << QPointF(cx + 4.0, cy)
               << QPointF(cx, cy + 4.0)
               << QPointF(cx - 4.0, cy);
            p.setPen(QPen(QColor(0x68, 0x18, 0x18), 1.0));
            p.setBrush(QColor(0xFF, 0xEB, 0xEB));
            p.drawPolygon(dm);
            break;
        }
        case EventVisualKind::StandardTask:
        default: {
            p.setRenderHint(QPainter::Antialiasing, false);
            // Tiny crisp tag icon (angled tag with pinhole)
            QPolygon tag;
            tag << QPoint(cx - 4, cy - 2)
                << QPoint(cx - 1, cy - 4)
                << QPoint(cx + 4, cy - 4)
                << QPoint(cx + 4, cy + 3)
                << QPoint(cx - 1, cy + 3)
                << QPoint(cx - 4, cy + 1);
            p.setPen(QPen(QColor(0x4E, 0x28, 0x07), 1.0));
            p.setBrush(QColor(0xFF, 0xF5, 0xE6));
            p.drawPolygon(tag);
            p.setPen(QColor(0x4E, 0x28, 0x07));
            p.drawPoint(cx + 1, cy - 1);
            break;
        }
        }
        p.restore();
    }

    static void drawBeveledEventBar(QPainter& p,
                                    const QRect& rect,
                                    const CalendarEvent& ev,
                                    const QFont& font,
                                    const QFontMetrics& fm,
                                    const QPalette& pal,
                                    bool selected) {
        if (rect.width() <= 4 || rect.height() <= 4) return;

        p.save();
        p.setRenderHint(QPainter::Antialiasing, false);

        // Classic 0px-corner flat solid fill (no gradient)
        p.fillRect(rect, ev.bgColor);

        // 1px light top/left bevel, 1px dark bottom/right bevel
        const QColor bevelHi = ev.bevelLight.isValid() ? ev.bevelLight : ev.bgColor.lighter(125);
        const QColor bevelLo = ev.bevelDark.isValid() ? ev.bevelDark : ev.bgColor.darker(145);

        p.setPen(bevelHi);
        p.drawLine(rect.left(), rect.top(), rect.right() - 1, rect.top());
        p.drawLine(rect.left(), rect.top(), rect.left(), rect.bottom() - 1);

        p.setPen(bevelLo);
        p.drawLine(rect.left(), rect.bottom(), rect.right(), rect.bottom());
        p.drawLine(rect.right(), rect.top(), rect.right(), rect.bottom());

        if (selected) {
            p.setPen(QPen(pal.highlight().color(), 2));
            p.drawRect(rect.adjusted(1, 1, -1, -1));
        }

        int textLeft = rect.left() + 4;
        if (rect.width() >= 22) {
            const QRect iconRect(rect.left() + 4, rect.top() + (rect.height() - 10) / 2, 10, 10);
            drawSemanticEventIcon(p, iconRect, ev);
            textLeft = rect.left() + 17;
        }

        const int textW = std::max(4, rect.right() - textLeft - 3);
        const QString elided = fm.elidedText(ev.title, Qt::ElideRight, textW);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        p.setFont(font);
        p.setPen(ev.textColor);
        p.drawText(QRect(textLeft, rect.top(), textW, rect.height()),
                   Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, elided);

        p.restore();
    }

    void paintMonthMode(QPainter& p, int w, int h, const QPalette& pal,
                        bool dark, const QColor& baseBg, const QColor& outMonthBg,
                        const QColor& weekendBg, const QColor& gridColor) {
        constexpr int cols = 7;
        constexpr int rows = 6;
        constexpr int headerH = 24;
        const int usableW = w - 1;
        const int usableH = h - 1;

        static const char* kDayNamesFull[7] = {
            "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
        };
        static const char* kDayNamesShort[7] = {
            "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"
        };

        QFont hdrFont = font();
        hdrFont.setBold(true);
        QFont smallFont = font();
        smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
        QFont smallBold = smallFont;
        smallBold.setBold(true);

        // Classic 3D raised beveled gray day-of-week header cells
        for (int c = 0; c < cols; ++c) {
            const int x0 = (c * usableW) / cols;
            const int x1 = ((c + 1) * usableW) / cols;
            const QRect hRect(x0, 0, std::max(1, x1 - x0), headerH);
            const QString colTitle = (hRect.width() >= 78)
                ? tr(kDayNamesFull[c])
                : tr(kDayNamesShort[c]);
            drawBeveledHeaderCell(p, hRect, colTitle, hdrFont, dark, pal.text().color());
        }

        const QDate firstOfMonth(m_anchorDate.year(), m_anchorDate.month(), 1);
        const int offset = firstOfMonth.dayOfWeek() - 1; // Mon=0 .. Sun=6
        const QDate gridStart = firstOfMonth.addDays(-offset);
        const QDate today = QDate::currentDate();
        const QColor todayCellBg = dark ? QColor(0x36, 0x2A, 0x26) : QColor(0xFD, 0xFB, 0xF0);
        const QColor todayHdrBg(0x9E, 0x1A, 0x1A);

        QRect selectedCellRect;
        bool hasSelectedCell = false;

        const QFont itemFont = font();
        const QFontMetrics itemFm(itemFont);
        constexpr int dayHdrH = 18;
        const int stripH = AppSettings::tableRowHeight();
        constexpr int stripGap = 2;

        for (int r = 0; r < rows; ++r) {
            const int y0 = headerH + (r * (usableH - headerH)) / rows;
            const int y1 = headerH + ((r + 1) * (usableH - headerH)) / rows;

            for (int c = 0; c < cols; ++c) {
                const int x0 = (c * usableW) / cols;
                const int x1 = ((c + 1) * usableW) / cols;
                const QRect cellRect(x0, y0, x1 - x0, y1 - y0);
                const QDate cellDate = gridStart.addDays(r * 7 + c);
                m_dayHits.append({cellRect, cellDate});

                const bool inMonth = (cellDate.month() == m_anchorDate.month() &&
                                      cellDate.year() == m_anchorDate.year());
                const bool isWeekend = (c >= 5);
                const bool isToday = (cellDate == today);
                const bool isSelected = (cellDate == m_anchorDate);

                QColor cellBg = baseBg;
                if (isToday) {
                    cellBg = todayCellBg;
                } else if (!inMonth) {
                    cellBg = outMonthBg;
                } else if (isWeekend) {
                    cellBg = weekendBg;
                }
                p.fillRect(cellRect, cellBg);

                // Day number header strip inside cell
                const QRect dayHdrRect(cellRect.left() + 1, cellRect.top() + 1,
                                       std::max(1, cellRect.width() - 1), dayHdrH);
                if (isToday) {
                    p.fillRect(dayHdrRect, todayHdrBg);
                    p.setPen(QColor(0xFF, 0xFF, 0xFF));
                    p.setFont(smallBold);
                } else {
                    const QColor numColor = inMonth
                        ? pal.text().color()
                        : (dark ? QColor(0x7B, 0x81, 0x8C) : QColor(0x50, 0x54, 0x5C));
                    p.setPen(numColor);
                    p.setFont((isSelected || cellDate.day() == 1) ? smallBold : smallFont);
                }

                const QString dayText = (cellDate.day() == 1)
                    ? QLocale::c().toString(cellDate, QStringLiteral("d MMM"))
                    : QString::number(cellDate.day());
                p.drawText(dayHdrRect.adjusted(5, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, dayText);

                // Classic 3D raised beveled event bars
                const QList<CalendarEvent> evs = m_eventsByDate.value(cellDate);
                if (!evs.isEmpty()) {
                    int ey = cellRect.top() + dayHdrH + 3;
                    const int availBottom = cellRect.bottom() - 2;
                    const int availH = availBottom - ey;
                    const int step = stripH + stripGap;
                    int maxFit = (availH >= stripH) ? (1 + (availH - stripH) / step) : 0;

                    int drawCount = evs.size();
                    bool hasOverflow = false;
                    if (evs.size() > maxFit) {
                        hasOverflow = true;
                        const int availWithMore = availH - 13;
                        const int fitWithMore = (availWithMore >= stripH)
                            ? (1 + (availWithMore - stripH) / step)
                            : 0;
                        drawCount = std::max(0, std::min(static_cast<int>(evs.size()) - 1, fitWithMore));
                    }

                    for (int i = 0; i < drawCount; ++i) {
                        const CalendarEvent& ev = evs[i];
                        const QRect stripRect(cellRect.left() + 2, ey,
                                              std::max(8, cellRect.width() - 4), stripH);
                        const bool evSelected = !ev.artifactId.isEmpty() && ev.artifactId == m_selectedArtifactId;
                        drawBeveledEventBar(p, stripRect, ev, itemFont, itemFm, pal, evSelected);

                        m_eventHits.append({stripRect, ev});
                        ey += step;
                    }

                    if (hasOverflow) {
                        const int remaining = static_cast<int>(evs.size()) - drawCount;
                        const QRect moreRect(cellRect.left() + 4, ey,
                                             std::max(8, cellRect.width() - 8),
                                             std::max(10, availBottom - ey));
                        p.setFont(smallBold);
                        p.setPen(dark ? QColor(0xA6, 0xAC, 0xB8) : QColor(0x4E, 0x54, 0x5E));
                        p.drawText(moreRect, Qt::AlignVCenter | Qt::AlignLeft,
                                   tr("+%1 more").arg(remaining));
                    }
                }

                if (isSelected) {
                    selectedCellRect = cellRect;
                    hasSelectedCell = true;
                }
            }
        }

        // Crisp 1px grid lines
        p.setPen(QPen(gridColor, 1));
        for (int c = 0; c <= cols; ++c) {
            const int x = (c * usableW) / cols;
            p.drawLine(x, 0, x, usableH);
        }
        p.drawLine(0, 0, usableW, 0);
        p.drawLine(0, headerH, usableW, headerH);
        for (int r = 1; r <= rows; ++r) {
            const int y = headerH + (r * (usableH - headerH)) / rows;
            p.drawLine(0, y, usableW, y);
        }

        // Clean outline around selected date cell
        if (hasSelectedCell) {
            p.setPen(QPen(pal.highlight().color(), 2));
            p.drawRect(selectedCellRect.adjusted(1, 1, -1, -1));
        }
    }

    void paintWeekMode(QPainter& p, int w, int h, const QPalette& pal,
                       bool dark, const QColor& baseBg, const QColor& weekendBg,
                       const QColor& /*hdrBg*/, const QColor& gridColor, int cols) {
        constexpr int headerH = 28;
        const int usableW = w - 1;
        const int usableH = h - 1;
        const QDate weekStart = m_anchorDate.addDays(-(m_anchorDate.dayOfWeek() - 1));
        const QDate today = QDate::currentDate();
        const QColor todayCellBg = dark ? QColor(0x36, 0x2A, 0x26) : QColor(0xFD, 0xFB, 0xF0);
        const QColor todayHdrBg(0x9E, 0x1A, 0x1A);

        QFont hdrFont = font();
        hdrFont.setBold(true);
        QFont smallFont = font();
        smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
        QFont smallBold = smallFont;
        smallBold.setBold(true);

        const QFont itemFont = font();
        const QFontMetrics itemFm(itemFont);
        QRect selectedColRect;
        bool hasSelectedCol = false;

        const int cardH = AppSettings::tableRowHeight();
        constexpr int cardGap = 2;

        for (int c = 0; c < cols; ++c) {
            const int x0 = (c * usableW) / cols;
            const int x1 = ((c + 1) * usableW) / cols;
            const QDate d = weekStart.addDays(c);
            const QRect colRect(x0, 0, x1 - x0, usableH);
            const QRect hdrRect(x0, 0, std::max(1, x1 - x0), headerH);
            const QRect bodyRect(x0, headerH, x1 - x0, usableH - headerH);
            m_dayHits.append({colRect, d});

            const bool isToday = (d == today);
            const bool isSelected = (d == m_anchorDate);
            const bool isWeekend = (d.dayOfWeek() >= 6);

            const QString hdrText = QLocale::c().toString(d, QStringLiteral("ddd d MMM"));
            if (isToday) {
                p.fillRect(hdrRect, todayHdrBg);
                p.setPen(QColor(0xFF, 0xFF, 0xFF));
                p.setFont(hdrFont);
                p.drawText(hdrRect.adjusted(4, 0, -4, 0), Qt::AlignCenter, hdrText);
            } else {
                drawBeveledHeaderCell(p, hdrRect, hdrText, hdrFont, dark, pal.text().color());
            }

            p.fillRect(bodyRect, isToday ? todayCellBg : (isWeekend ? weekendBg : baseBg));

            // Stacked beveled event bars
            const QList<CalendarEvent> evs = m_eventsByDate.value(d);
            int ey = bodyRect.top() + 4;
            const int availBottom = bodyRect.bottom() - 4;
            const int availH = availBottom - ey;
            const int step = cardH + cardGap;
            const int maxFit = (availH >= cardH) ? (1 + (availH - cardH) / step) : 0;

            int drawCount = evs.size();
            bool hasOverflow = false;
            if (evs.size() > maxFit) {
                hasOverflow = true;
                const int availWithMore = availH - 16;
                const int fitWithMore = (availWithMore >= cardH) ? (1 + (availWithMore - cardH) / step) : 0;
                drawCount = std::max(0, std::min(static_cast<int>(evs.size()) - 1, fitWithMore));
            }

            for (int i = 0; i < drawCount; ++i) {
                const CalendarEvent& ev = evs[i];
                const QRect cardRect(bodyRect.left() + 2, ey,
                                     std::max(12, bodyRect.width() - 4), cardH);
                const bool evSelected = !ev.artifactId.isEmpty() && ev.artifactId == m_selectedArtifactId;
                drawBeveledEventBar(p, cardRect, ev, itemFont, itemFm, pal, evSelected);

                m_eventHits.append({cardRect, ev});
                ey += step;
            }

            if (hasOverflow) {
                const int remaining = static_cast<int>(evs.size()) - drawCount;
                p.setFont(smallBold);
                p.setPen(dark ? QColor(0xA6, 0xAC, 0xB8) : QColor(0x4E, 0x54, 0x5E));
                p.drawText(QRect(bodyRect.left() + 5, ey, std::max(10, bodyRect.width() - 10), 16),
                           Qt::AlignVCenter | Qt::AlignLeft,
                           tr("+%1 more").arg(remaining));
            }

            if (isSelected) {
                selectedColRect = colRect;
                hasSelectedCol = true;
            }
        }

        // Crisp 1px grid lines
        p.setPen(QPen(gridColor, 1));
        for (int c = 0; c <= cols; ++c) {
            const int x = (c * usableW) / cols;
            p.drawLine(x, 0, x, usableH);
        }
        p.drawLine(0, 0, usableW, 0);
        p.drawLine(0, headerH, usableW, headerH);
        p.drawLine(0, usableH, usableW, usableH);

        if (hasSelectedCol) {
            p.setPen(QPen(pal.highlight().color(), 2));
            p.drawRect(selectedColRect.adjusted(1, 1, -1, -1));
        }
    }

    void paintDayMode(QPainter& p, int w, int h, const QPalette& pal,
                      bool dark, const QColor& baseBg, const QColor& /*hdrBg*/,
                      const QColor& gridColor) {
        constexpr int headerH = 28;
        const int usableW = w - 1;
        const int usableH = h - 1;
        const QRect fullRect(0, 0, usableW, usableH);
        const QRect hdrRect(0, 0, usableW, headerH);
        const QRect bodyRect(0, headerH, usableW, usableH - headerH);
        m_dayHits.append({fullRect, m_anchorDate});

        const bool isToday = (m_anchorDate == QDate::currentDate());
        const QColor todayCellBg = dark ? QColor(0x36, 0x2A, 0x26) : QColor(0xFD, 0xFB, 0xF0);
        const QColor todayHdrBg(0x9E, 0x1A, 0x1A);

        QFont hdrFont = font();
        hdrFont.setBold(true);
        QFont rowBold = font();
        rowBold.setBold(true);

        const QString hdrText = QLocale::c().toString(m_anchorDate, QStringLiteral("dddd, d MMMM yyyy"));
        if (isToday) {
            p.fillRect(hdrRect, todayHdrBg);
            p.setPen(QColor(0xFF, 0xFF, 0xFF));
            p.setFont(hdrFont);
            p.drawText(hdrRect.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, hdrText);
        } else {
            drawBeveledHeaderCell(p, hdrRect, hdrText, hdrFont, dark, pal.text().color(),
                                  Qt::AlignVCenter | Qt::AlignLeft, 10);
        }

        p.fillRect(bodyRect, isToday ? todayCellBg : baseBg);

        const QList<CalendarEvent> evs = m_eventsByDate.value(m_anchorDate);
        if (evs.isEmpty()) {
            p.setFont(font());
            p.setPen(pal.placeholderText().color());
            p.drawText(bodyRect, Qt::AlignCenter,
                       tr("No events scheduled for %1.").arg(m_anchorDate.toString(Qt::ISODate)));
        } else {
            const int rowH = AppSettings::tableRowHeight();
            constexpr int rowGap = 2;
            const QFont itemFont = font();
            const QFontMetrics itemFm(itemFont);
            int ey = bodyRect.top() + 6;
            const int availBottom = bodyRect.bottom() - 6;

            int drawCount = 0;
            for (int i = 0; i < evs.size(); ++i) {
                const bool needMoreSpace = (i < evs.size() - 1) ? (ey + rowH + 18 > availBottom) : (ey + rowH > availBottom);
                if (needMoreSpace) break;
                const CalendarEvent& ev = evs[i];
                const QRect rowRect(bodyRect.left() + 6, ey, std::max(40, bodyRect.width() - 12), rowH);
                const bool evSelected = !ev.artifactId.isEmpty() && ev.artifactId == m_selectedArtifactId;
                drawBeveledEventBar(p, rowRect, ev, itemFont, itemFm, pal, evSelected);

                m_eventHits.append({rowRect, ev});
                ey += rowH + rowGap;
                ++drawCount;
            }

            if (drawCount < evs.size()) {
                p.setFont(rowBold);
                p.setPen(dark ? QColor(0xA6, 0xAC, 0xB8) : QColor(0x4E, 0x54, 0x5E));
                p.drawText(QRect(bodyRect.left() + 8, ey, std::max(40, bodyRect.width() - 16), 16),
                           Qt::AlignVCenter | Qt::AlignLeft,
                           tr("+%1 more").arg(evs.size() - drawCount));
            }
        }

        p.setPen(QPen(gridColor, 1));
        p.drawRect(fullRect);
        p.drawLine(0, headerH, usableW, headerH);
    }

    struct EventHit {
        QRect rect;
        CalendarEvent event;
    };
    struct DayHit {
        QRect rect;
        QDate date;
    };

    Mode m_mode = Mode::Month;
    QDate m_anchorDate = QDate::currentDate();
    QMap<QDate, QList<CalendarEvent>> m_eventsByDate;
    QString m_selectedArtifactId;
    QList<EventHit> m_eventHits;
    QList<DayHit> m_dayHits;

    std::function<void(const QDate&)> m_onDateSelected;
    std::function<void(const QString&)> m_onArtifactSelected;
    std::function<void(const QString&)> m_onArtifactOpen;
    std::function<void(const QString&, const QPoint&)> m_onArtifactContextMenu;
};

// ---------------------------------------------------------------------------
// GanttMinimapWidget: bird's-eye overview & drag-to-scroll viewport indicator
// ---------------------------------------------------------------------------
class GanttMinimapWidget : public QWidget {
public:
    explicit GanttMinimapWidget(QGraphicsView* view, QWidget* parent = nullptr)
        : QWidget(parent),
          m_view(view) {
        setObjectName(QStringLiteral("GanttMinimapWidget"));
        setFixedHeight(44);
        setCursor(Qt::PointingHandCursor);
        setToolTip(tr("Timeline Minimap — Click or drag to scroll horizontally"));
    }

    void setTimelineData(double sceneW,
                         int totalRows,
                         double todayX,
                         const QList<GanttMinimapBand>& sprintBands,
                         const QList<GanttMinimapBar>& bars) {
        m_sceneW = std::max(1.0, sceneW);
        m_totalRows = std::max(1, totalRows);
        m_todayX = todayX;
        m_sprintBands = sprintBands;
        m_bars = bars;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);

        const QPalette pal = palette();
        const int w = width();
        const int h = height();
        if (w < 10 || h < 10) return;

        p.fillRect(rect(), pal.base());

        const double innerW = std::max(1.0, static_cast<double>(w - 2));
        const double innerH = std::max(1.0, static_cast<double>(h - 6));
        const double scaleX = innerW / m_sceneW;

        // Sprint bands
        for (const auto& band : m_sprintBands) {
            const double x1 = 1.0 + band.x1 * scaleX;
            const double x2 = 1.0 + band.x2 * scaleX;
            p.fillRect(QRectF(x1, 1.0, std::max(1.5, x2 - x1), static_cast<double>(h - 2)),
                       QColor(255, 236, 179, 130));
        }

        // Bars & milestone diamonds
        const double rowStep = innerH / static_cast<double>(m_totalRows);
        const double barH = std::clamp(rowStep * 0.72, 2.0, 5.0);
        for (const auto& b : m_bars) {
            const double y = 3.0 + b.row * rowStep + (rowStep - barH) * 0.5;
            const double x1 = 1.0 + b.x1 * scaleX;
            if (b.isMilestone) {
                const QRectF mRect(x1 - 2.0, y - 1.0, 4.0, std::max(4.0, barH));
                p.fillRect(mRect, b.color);
            } else {
                const double bw = std::max(2.0, (b.x2 - b.x1) * scaleX);
                p.fillRect(QRectF(x1, y, bw, barH), b.color);
            }
        }

        // Today vertical line
        if (m_todayX >= 0.0 && m_todayX <= m_sceneW) {
            const double tx = 1.0 + m_todayX * scaleX;
            p.setPen(QPen(QColor(211, 47, 47), 1.2));
            p.drawLine(QPointF(tx, 1.0), QPointF(tx, static_cast<double>(h - 2)));
        }

        // Current viewport slice rectangle
        if (m_view && m_view->viewport()) {
            const QRectF vis = m_view->mapToScene(m_view->viewport()->rect()).boundingRect();
            const double visLeft = std::clamp(vis.left(), 0.0, m_sceneW);
            const double visRight = std::clamp(vis.right(), 0.0, m_sceneW);
            double vx1 = 1.0 + visLeft * scaleX;
            double vx2 = 1.0 + visRight * scaleX;
            double vw = std::max(8.0, vx2 - vx1);
            if (vx1 + vw > static_cast<double>(w - 1)) {
                vx1 = std::max(1.0, static_cast<double>(w - 1) - vw);
            }

            QColor hlFill = pal.highlight().color();
            hlFill.setAlpha(45);
            const QRectF vpRect(vx1, 1.5, std::min(vw, innerW), static_cast<double>(h - 3));
            p.fillRect(vpRect, hlFill);
            p.setPen(QPen(pal.highlight().color(), 1.5));
            p.drawRect(vpRect);
        }

        // Crisp 1px outer border
        p.setPen(QPen(pal.mid().color(), 1));
        p.drawRect(0, 0, w - 1, h - 1);
    }

    void mousePressEvent(QMouseEvent* ev) override {
        if (ev->button() == Qt::LeftButton) {
            m_dragging = true;
            setCursor(Qt::SizeHorCursor);
            scrollViewToX(ev->position().x());
            return;
        }
        QWidget::mousePressEvent(ev);
    }

    void mouseMoveEvent(QMouseEvent* ev) override {
        if (m_dragging && (ev->buttons() & Qt::LeftButton)) {
            scrollViewToX(ev->position().x());
            return;
        }
        QWidget::mouseMoveEvent(ev);
    }

    void mouseReleaseEvent(QMouseEvent* ev) override {
        if (ev->button() == Qt::LeftButton && m_dragging) {
            m_dragging = false;
            setCursor(Qt::PointingHandCursor);
            return;
        }
        QWidget::mouseReleaseEvent(ev);
    }

private:
    void scrollViewToX(double mx) {
        if (!m_view || !m_view->viewport()) return;
        QScrollBar* hbar = m_view->horizontalScrollBar();
        if (!hbar) return;

        const double innerW = std::max(1.0, static_cast<double>(width() - 2));
        const double frac = std::clamp((mx - 1.0) / innerW, 0.0, 1.0);
        const double targetSceneX = frac * m_sceneW;
        const double vpW = static_cast<double>(m_view->viewport()->width());
        const double maxScrollScene = std::max(0.0, m_sceneW - vpW);
        if (maxScrollScene <= 0.0) {
            hbar->setValue(hbar->minimum());
            return;
        }
        const double desiredLeft = std::clamp(targetSceneX - vpW * 0.5, 0.0, maxScrollScene);
        const double scrollFrac = desiredLeft / maxScrollScene;
        const int span = hbar->maximum() - hbar->minimum();
        hbar->setValue(hbar->minimum() + qRound(scrollFrac * span));
        update();
    }

    QGraphicsView* m_view = nullptr;
    double m_sceneW = 1.0;
    int m_totalRows = 1;
    double m_todayX = -1.0;
    QList<GanttMinimapBand> m_sprintBands;
    QList<GanttMinimapBar> m_bars;
    bool m_dragging = false;
};

// ---------------------------------------------------------------------------
// ScheduleView
// ---------------------------------------------------------------------------
ScheduleView::ScheduleView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("schedule"),
        {
            {QStringLiteral("id"),              tr("ID"),                FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("summary"),         tr("Summary"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("type"),            tr("Type"),              FilterFieldDef::Kind::Enum,
                safeWorkItemTypes()},
            {QStringLiteral("status"),          tr("Status"),            FilterFieldDef::Kind::Enum,
                {QStringLiteral("New"), QStringLiteral("Triaged"), QStringLiteral("Ready"),
                 QStringLiteral("InProgress"), QStringLiteral("InReview"), QStringLiteral("Blocked"),
                 QStringLiteral("Resolved"), QStringLiteral("Verified"), QStringLiteral("Closed"),
                 QStringLiteral("Deferred")}},
            {QStringLiteral("priority"),        tr("Priority"),          FilterFieldDef::Kind::Enum,
                {QStringLiteral("P1-Critical"), QStringLiteral("P2-High"),
                 QStringLiteral("P3-Medium"), QStringLiteral("P4-Low")}},
            {QStringLiteral("severity"),        tr("Severity"),          FilterFieldDef::Kind::Enum,
                {QStringLiteral("Blocker"), QStringLiteral("Critical"), QStringLiteral("Major"),
                 QStringLiteral("Minor"), QStringLiteral("Trivial")}},
            {QStringLiteral("discipline"),      tr("Discipline"),        FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("subsystem"),       tr("Subsystem"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("sprint"),          tr("Sprint"),            FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("owner"),           tr("Owner"),             FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),         tr("Project"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("storyPoints"),     tr("Story Points"),      FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("percentComplete"), tr("% Complete"),        FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("tags"),            tr("Tags"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"),      tr("Has Suspect Links"), FilterFieldDef::Kind::Bool, {}}
        },
        {
            {tr("Critical & High Priority"), true, true,
                {{QStringLiteral("priority"), QStringLiteral("in"), QStringLiteral("P1-Critical, P2-High")}}},
            {tr("Open Defects"), true, true,
                {{QStringLiteral("type"), QStringLiteral("eq"), QStringLiteral("Defect")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Closed")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Resolved")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Verified")}}},
            {tr("Blocked Items"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("Blocked")}}},
            {tr("In Progress"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("InProgress")}}}
        },
        this);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(tr("Search..."));

    m_filterFieldCombo = new QComboBox(this);

    m_includeSubsCheck = new QCheckBox(tr("Include Subprojects"), this);
    m_includeSubsCheck->setChecked(true);

    m_flatListCheck = new QCheckBox(tr("Flat List"), this);
    m_flatListCheck->setToolTip(tr("Flatten project/sprint/work-item hierarchy into a flat list"));
    m_flatListCheck->setChecked(AppSettings::scheduleFlatList());

    auto* btnCreate = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(IconProvider::lifecycle(), tr("New Milestone..."), this, [this]() {
        promptMilestoneDialog(nullptr);
    });
    createMenu->addAction(IconProvider::sprint(), tr("New Sprint..."), this, &ScheduleView::promptNewSprint);
    btnCreate->setMenu(createMenu);

    m_btnCols = new QPushButton(tr("Columns ▾"), this);

    m_topToolbar = buildStandardModuleToolbar(this, {
        btnCreate,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        nullptr,
        m_filterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        m_btnCols
    });
    root->addWidget(m_topToolbar);
    root->addWidget(m_filterBar);

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(QStringLiteral("SchedulePagesStack"));
    auto* ganttTab = new QWidget(m_pages);
    auto* calTab = new QWidget(m_pages);
    auto* msTab = new QWidget(m_pages);
    auto* spTab = new QWidget(m_pages);
    setupGanttTab(ganttTab);
    setupCalendarTab(calTab);
    setupMilestonesTab(msTab);
    setupSprintsTab(spTab);

    m_pages->addWidget(ganttTab); // 0: Gantt Timeline
    m_pages->addWidget(calTab);   // 1: Calendar
    m_pages->addWidget(msTab);    // 2: Milestones
    m_pages->addWidget(spTab);    // 3: Sprints & Backlog
    root->addWidget(m_pages, 1);
    updateToolbarState();

    connect(m_btnCols, &QPushButton::clicked, this, [this]() {
        if (m_colHelper && m_btnCols) m_colHelper->showColumnsMenuUnder(m_btnCols);
    });
    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &ScheduleView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setScheduleFlatList(v);
        rebuildGantt();
    });
    connect(m_filterEdit, &QLineEdit::textChanged, this, &ScheduleView::rebuildFilteredViews);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &ScheduleView::rebuildFilteredViews);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &ScheduleView::rebuildFilteredViews);
}

bool ScheduleView::eventFilter(QObject* watched, QEvent* event) {
    if (m_ganttView && watched == m_ganttView->viewport() && event->type() == QEvent::Resize) {
        if (m_ganttMinimap) m_ganttMinimap->update();
    }
    return QWidget::eventFilter(watched, event);
}

void ScheduleView::setupGanttTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // Secondary Gantt Controls Bar: < / Today / > | Progress Line / Dependencies <stretch> | Scale: Day / Week / Month / Quarter
    auto ganttParts = createModuleCommandBar(tab, QStringLiteral("GanttControlsBar"), true);
    auto* ganttRow = ganttParts.rowWidget;
    auto* ganttBar = ganttParts.rowLayout;

    auto* btnPrev = new QPushButton(QStringLiteral("<"), ganttRow);
    styleToolbarButton(btnPrev, true);
    btnPrev->setToolTip(tr("Scroll timeline earlier"));
    auto* btnToday = new QPushButton(tr("Today"), ganttRow);
    styleToolbarButton(btnToday);
    btnToday->setToolTip(tr("Scroll timeline to Today"));
    auto* btnNext = new QPushButton(QStringLiteral(">"), ganttRow);
    styleToolbarButton(btnNext, true);
    btnNext->setToolTip(tr("Scroll timeline later"));

    ganttBar->addWidget(btnPrev);
    ganttBar->addWidget(btnToday);
    ganttBar->addWidget(btnNext);
    ganttBar->addWidget(makeToolbarSeparator(ganttRow));

    m_ganttProgressLineCheck = new QCheckBox(tr("Progress Line"), ganttRow);
    m_ganttProgressLineCheck->setChecked(true);
    m_ganttProgressLineCheck->setToolTip(tr("Show red progress line relative to Today"));

    m_ganttDepsCheck = new QCheckBox(tr("Dependencies"), ganttRow);
    m_ganttDepsCheck->setChecked(AppSettings::ganttShowDependencies());
    m_ganttDepsCheck->setToolTip(tr("Show blocking dependency arrows between tasks"));

    ganttBar->addWidget(m_ganttProgressLineCheck);
    ganttBar->addWidget(m_ganttDepsCheck);
    const int ganttExpandInsertIdx = ganttBar->count();
    ganttBar->addStretch(1);
    ganttBar->addWidget(makeToolbarSeparator(ganttRow));
    ganttBar->addWidget(makeToolbarLabel(tr("Scale:"), ganttRow));

    m_ganttScaleGroup = new QButtonGroup(tab);
    m_ganttScaleGroup->setExclusive(true);

    auto addScaleBtn = [&](const QString& text, GanttScaleMode mode, bool checked) {
        auto* b = new QPushButton(text, ganttRow);
        b->setAutoDefault(false);
        b->setCheckable(true);
        b->setChecked(checked);
        styleToolbarButton(b);
        m_ganttScaleGroup->addButton(b, static_cast<int>(mode));
        ganttBar->addWidget(b);
    };
    addScaleBtn(tr("Day"), GanttScaleMode::Day, false);
    addScaleBtn(tr("Week"), GanttScaleMode::Week, true);
    addScaleBtn(tr("Month"), GanttScaleMode::Month, false);
    addScaleBtn(tr("Quarter"), GanttScaleMode::Quarter, false);

    lay->addWidget(ganttParts.container);

    auto* split = new QSplitter(Qt::Horizontal, tab);

    // Left: Synchronized ConnectedTreeWidget matching TasksView (11 configurable columns)
    auto* connTree = new ConnectedTreeWidget(split);
    m_ganttTree = connTree;

    m_ganttExpandBar = createHierarchyExpandBar(
        m_ganttTree, 3, QStringLiteral("ScheduleGanttExpandLevelBar"), ganttRow);
    const bool initGanttFlat = m_flatListCheck && m_flatListCheck->isChecked();
    m_ganttExpandBar->setVisible(!initGanttFlat);
    m_ganttExpandBar->setEnabled(!initGanttFlat);
    ganttBar->insertWidget(ganttExpandInsertIdx, makeToolbarSeparator(ganttRow));
    ganttBar->insertWidget(ganttExpandInsertIdx + 1, m_ganttExpandBar);
    finalizeModuleCommandBar(ganttParts);
    m_ganttTree->setMinimumWidth(440);
    m_ganttTree->setColumnCount(11);
    m_ganttTree->setHeaderLabels({
        tr("ID"), tr("Title / Summary"), tr("Type"), tr("Status"), tr("Priority"),
        tr("Assignee"), tr("Sprint"), tr("Dates"), tr("%"), tr("Project"),
        tr("Tags")
    });
    m_ganttTree->setItemDelegateForColumn(3, new BeveledBadgeDelegate(BadgeMode::Status, m_ganttTree));
    m_ganttTree->setItemDelegateForColumn(4, new BeveledBadgeDelegate(BadgeMode::Priority, m_ganttTree));
    m_ganttTree->setItemDelegateForColumn(10, new TagPillDelegate(m_ganttTree));
    m_ganttTree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_ganttTree->setIndentation(16);
    m_ganttTree->setUniformRowHeights(true);
    m_ganttTree->header()->setFixedHeight(48);
    configureInteractiveHeader(m_ganttTree->header(), 40);
    m_ganttTree->setColumnWidth(0, 110);
    m_ganttTree->setColumnWidth(1, 260);
    m_ganttTree->setColumnWidth(2, 76);
    m_ganttTree->setColumnWidth(3, 96);
    m_ganttTree->setColumnWidth(4, 94);
    m_ganttTree->setColumnWidth(5, 96);
    m_ganttTree->setColumnWidth(6, 96);
    m_ganttTree->setColumnWidth(7, 138);
    m_ganttTree->setColumnWidth(8, 44);
    m_ganttTree->setColumnWidth(9, 110);
    m_ganttTree->setColumnWidth(10, 150);

    connTree->setHierarchySettingsKey(QStringLiteral("schedule/hierarchy_column"));
    connTree->applySavedHierarchyColumn();

    m_colHelper = new ConfigurableColumnsHelper(
        m_ganttTree->header(), QStringLiteral("gantt_tree"), {2, 6, 7, 8, 9}, this);
    syncFilterFieldCombo();
    connect(m_colHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        syncFilterFieldCombo();
        rebuildFilteredViews();
    });

    // Right: Gantt Canvas + Interactive Minimap
    auto* rightPane = new QWidget(split);
    auto* rightLay = new QVBoxLayout(rightPane);
    rightLay->setContentsMargins(0, 0, 0, 0);
    rightLay->setSpacing(4);

    m_ganttScene = new QGraphicsScene(tab);
    m_ganttView = new QGraphicsView(m_ganttScene, rightPane);
    m_ganttView->setRenderHint(QPainter::Antialiasing, true);
    m_ganttView->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_ganttView->setDragMode(QGraphicsView::ScrollHandDrag);
    m_ganttView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_ganttView->viewport()->installEventFilter(this);

    m_ganttMinimap = new GanttMinimapWidget(m_ganttView, rightPane);

    rightLay->addWidget(m_ganttView, 1);
    rightLay->addWidget(m_ganttMinimap, 0);

    // Synchronize vertical scrollbars bidirectionally (tree <-> hand-dragged Gantt canvas)
    connect(m_ganttTree->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
        const int target = v * AppSettings::tableRowHeight();
        if (m_ganttView->verticalScrollBar()->value() != target) {
            m_ganttView->verticalScrollBar()->setValue(target);
        }
    });
    connect(m_ganttView->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
        const int rowH = std::max(1, AppSettings::tableRowHeight());
        const int targetRow = v / rowH;
        if (m_ganttTree->verticalScrollBar()->value() != targetRow) {
            m_ganttTree->verticalScrollBar()->setValue(targetRow);
        }
    });
    connect(m_ganttView->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
        if (m_ganttMinimap) m_ganttMinimap->update();
    });
    connect(m_ganttView->horizontalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int) {
        if (m_ganttMinimap) m_ganttMinimap->update();
    });

    split->addWidget(m_ganttTree);
    split->addWidget(rightPane);
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 5);
    split->setSizes({440, 920});
    bindPersistentSplitter(split, QStringLiteral("schedule_gantt"));

    auto* ganttContentLay = new QVBoxLayout();
    ganttContentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                        kModuleContentMargin, kModuleContentMargin);
    ganttContentLay->setSpacing(kModuleContentMargin);
    ganttContentLay->addWidget(split, 1);
    lay->addLayout(ganttContentLay, 1);

    connect(btnPrev, &QPushButton::clicked, this, [this]() { scrollGanttByPages(-1); });
    connect(btnToday, &QPushButton::clicked, this, &ScheduleView::scrollGanttToToday);
    connect(btnNext, &QPushButton::clicked, this, [this]() { scrollGanttByPages(1); });
    connect(m_ganttProgressLineCheck, &QCheckBox::toggled, this, &ScheduleView::redrawGanttCanvas);
    connect(m_ganttDepsCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setGanttShowDependencies(v);
        redrawGanttCanvas();
    });

    connect(m_ganttScaleGroup, &QButtonGroup::idClicked, this, [this](int id) {
        const auto nextScale = static_cast<GanttScaleMode>(id);
        if (m_ganttScale == nextScale) return;

        // Preserve center date across scale change
        QDate centerDate = QDate::currentDate();
        if (m_ganttView && m_ganttView->viewport() && m_ganttMinDate.isValid() && m_ganttDayW > 0.0) {
            const QRectF vis = m_ganttView->mapToScene(m_ganttView->viewport()->rect()).boundingRect();
            const int days = qRound(vis.center().x() / m_ganttDayW);
            centerDate = m_ganttMinDate.addDays(days);
        }

        m_ganttScale = nextScale;
        redrawGanttCanvas();

        if (m_ganttView && m_ganttView->viewport() && m_ganttMinDate.isValid()) {
            const double targetX = m_ganttMinDate.daysTo(centerDate) * m_ganttDayW;
            const double vpW = static_cast<double>(m_ganttView->viewport()->width());
            const double sceneW = m_ganttScene->sceneRect().width();
            const double maxScroll = std::max(0.0, sceneW - vpW);
            QScrollBar* hbar = m_ganttView->horizontalScrollBar();
            if (hbar && maxScroll > 0.0) {
                const double desiredLeft = std::clamp(targetX - vpW * 0.5, 0.0, maxScroll);
                const int span = hbar->maximum() - hbar->minimum();
                hbar->setValue(hbar->minimum() + qRound((desiredLeft / maxScroll) * span));
            }
        }
    });

    connect(m_ganttTree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem*) {
        redrawGanttCanvas();
    });
    connect(m_ganttTree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem*) {
        redrawGanttCanvas();
    });
    connect(m_ganttTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        const QString id = cur->data(0, kRoleItemId).toString();
        if (!id.isEmpty()) emit artifactSelected(id);
    });
    connect(m_ganttTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it, int) {
        if (!it) return;
        const QString id = it->data(0, kRoleItemId).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });

    auto openScheduleArtifact = [this](const QString& id) {
        for (const auto& ms : m_milestones) {
            if (ms.id == id) {
                promptMilestoneDialog(&ms);
                return;
            }
        }
        if (m_ws && m_ws->isOpen()) {
            if (const auto sum = m_ws->index().findArtifact(id)) {
                if (!ArtifactContextMenuEngine::supportsEditor(sum->type)) {
                    emit navigateToArtifact(id);
                    return;
                }
            }
        }
        emit requestOpenArtifactEditor(id);
    };

    ArtifactContextMenuEngine::attachToTree(
        m_ganttTree,
        this,
        m_ws,
        [](QTreeWidgetItem* item) -> QString {
            if (!item) return {};
            const int kind = item->data(0, kRoleRowKind).toInt();
            if (kind == RowWorkItem || kind == RowMilestone) {
                return item->data(0, kRoleItemId).toString();
            }
            return {};
        },
        ArtifactMenuSource::ScheduleModule,
        [this, openScheduleArtifact](ArtifactMenuRequest& req, QTreeWidgetItem* item) {
            Q_UNUSED(item);
            req.onOpen = openScheduleArtifact;
            req.onMutated = [this](const QString&) { refresh(); };
            if (m_colHelper) {
                req.onConfigureColumns = [this](const QPoint& gpos) {
                    m_colHelper->showColumnsMenu(gpos);
                };
            }
        });

    m_ganttView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_ganttView, &QGraphicsView::customContextMenuRequested, this, [this, openScheduleArtifact](const QPoint& pos) {
        const QPoint vpPos = m_ganttView->viewport()->mapFrom(m_ganttView, pos);
        QString id;
        for (QGraphicsItem* item : m_ganttView->items(vpPos)) {
            if (!item) continue;
            const int kind = item->data(kRoleRowKind).toInt();
            const QString itemId = item->data(kRoleItemId).toString();
            if (!itemId.isEmpty() && (kind == RowWorkItem || kind == RowMilestone)) {
                id = itemId;
                break;
            }
        }
        if (id.isEmpty()) return;

        emit artifactSelected(id);
        ArtifactMenuRequest req;
        req.ws = m_ws;
        req.parent = m_ganttView;
        req.artifactId = id;
        req.globalPos = m_ganttView->mapToGlobal(pos);
        req.source = ArtifactMenuSource::ScheduleModule;
        req.onOpen = openScheduleArtifact;
        req.onMutated = [this](const QString&) { refresh(); };
        ArtifactContextMenuEngine::execMenu(req);
    });
}

void ScheduleView::setupCalendarTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // Secondary Control Bar inside Calendar tab
    auto calParts = createModuleCommandBar(tab, QStringLiteral("CalendarControlsBar"), true);
    auto* ctrlRow = calParts.rowWidget;
    auto* ctrlBar = calParts.rowLayout;

    auto* btnPrev = new QPushButton(QStringLiteral("<"), ctrlRow);
    styleToolbarButton(btnPrev, true);
    btnPrev->setToolTip(tr("Previous period"));
    auto* btnToday = new QPushButton(tr("Today"), ctrlRow);
    styleToolbarButton(btnToday);
    btnToday->setToolTip(tr("Jump to Today"));
    auto* btnNext = new QPushButton(QStringLiteral(">"), ctrlRow);
    styleToolbarButton(btnNext, true);
    btnNext->setToolTip(tr("Next period"));

    m_calRangeLabel = new QLabel(ctrlRow);
    QFont rangeFont = m_calRangeLabel->font();
    rangeFont.setBold(true);
    rangeFont.setPointSizeF(rangeFont.pointSizeF() + 1.0);
    m_calRangeLabel->setFont(rangeFont);
    m_calRangeLabel->setContentsMargins(6, 0, 6, 0);

    ctrlBar->addWidget(btnPrev);
    ctrlBar->addWidget(btnToday);
    ctrlBar->addWidget(btnNext);
    ctrlBar->addWidget(m_calRangeLabel);
    ctrlBar->addStretch(1);

    m_calModeGroup = new QButtonGroup(tab);
    m_calModeGroup->setExclusive(true);
    auto addModeBtn = [&](const QString& label, CalendarViewMode mode, bool checked) {
        auto* b = new QPushButton(label, ctrlRow);
        b->setAutoDefault(false);
        b->setCheckable(true);
        b->setChecked(checked);
        styleToolbarButton(b);
        m_calModeGroup->addButton(b, static_cast<int>(mode));
        ctrlBar->addWidget(b);
    };
    addModeBtn(tr("Day"), CalendarViewMode::Day, false);
    addModeBtn(tr("Work Week"), CalendarViewMode::WorkWeek, false);
    addModeBtn(tr("Week"), CalendarViewMode::Week, false);
    addModeBtn(tr("Month"), CalendarViewMode::Month, true);
    addModeBtn(tr("List"), CalendarViewMode::List, false);

    ctrlBar->addWidget(makeToolbarSeparator(ctrlRow));
    ctrlBar->addWidget(makeToolbarLabel(tr("Filter:"), ctrlRow));
    m_calCategoryCombo = new QComboBox(ctrlRow);
    m_calCategoryCombo->addItem(tr("All Categories"), static_cast<int>(CalendarCategory::All));
    m_calCategoryCombo->addItem(tr("Milestones"), static_cast<int>(CalendarCategory::Milestones));
    m_calCategoryCombo->addItem(tr("Work Items"), static_cast<int>(CalendarCategory::WorkItems));
    m_calCategoryCombo->addItem(tr("Sprints"), static_cast<int>(CalendarCategory::Sprints));
    styleToolbarInput(m_calCategoryCombo);
    ctrlBar->addWidget(m_calCategoryCombo);

    finalizeModuleCommandBar(calParts);
    lay->addWidget(calParts.container);

    // Main Splitter: Left mini-calendar + agenda (~245px) | Right Evolution Grid / List
    auto* split = new QSplitter(Qt::Horizontal, tab);

    auto* leftW = new QWidget(split);
    leftW->setMinimumWidth(220);
    auto* leftLay = new QVBoxLayout(leftW);
    leftLay->setContentsMargins(0, 0, 0, 0);
    leftLay->setSpacing(6);

    m_calendar = new QCalendarWidget(leftW);
    m_calendar->setFixedHeight(220);
    m_calendar->setNavigationBarVisible(true);
    m_calendar->setGridVisible(false);
    m_calendar->setFirstDayOfWeek(Qt::Monday);
    m_calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    m_calendar->setSelectedDate(m_calAnchorDate);

    m_agendaTitle = new QLabel(tr("Selected Date"), leftW);
    QFont bf = m_agendaTitle->font();
    bf.setBold(true);
    m_agendaTitle->setFont(bf);

    m_agendaList = new QListWidget(leftW);
    m_agendaList->setAlternatingRowColors(AppSettings::alternatingRowColors());

    leftLay->addWidget(m_calendar);
    leftLay->addWidget(m_agendaTitle);
    leftLay->addWidget(m_agendaList, 1);

    // Right: QStackedWidget holding EvolutionCalendarGrid + List QTableWidget
    m_calMainStack = new QStackedWidget(split);

    auto openCalendarArtifact = [this](const QString& id) {
        for (const auto& ms : m_milestones) {
            if (ms.id == id) {
                promptMilestoneDialog(&ms);
                return;
            }
        }
        if (m_ws && m_ws->isOpen()) {
            if (const auto sum = m_ws->index().findArtifact(id)) {
                if (!ArtifactContextMenuEngine::supportsEditor(sum->type)) {
                    emit navigateToArtifact(id);
                    return;
                }
            }
        }
        emit requestOpenArtifactEditor(id);
    };

    m_calGrid = new EvolutionCalendarGrid(
        [this](const QDate& d) { setCalendarAnchorDate(d); },
        [this](const QString& id) { emit artifactSelected(id); },
        [this](const QString& id) { emit requestOpenArtifactEditor(id); },
        [this, openCalendarArtifact](const QString& id, const QPoint& globalPos) {
            ArtifactMenuRequest req;
            req.ws = m_ws;
            req.parent = m_calGrid;
            req.artifactId = id;
            req.globalPos = globalPos;
            req.source = ArtifactMenuSource::ScheduleModule;
            req.onOpen = openCalendarArtifact;
            req.onMutated = [this](const QString&) { refresh(); };
            ArtifactContextMenuEngine::execMenu(req);
        },
        m_calMainStack
    );

    m_calListTable = new QTableWidget(0, 6, m_calMainStack);
    m_calListTable->setHorizontalHeaderLabels({
        tr("Date"), tr("Type"), tr("ID"), tr("Title"), tr("Status"), tr("Owner")
    });
    registerWrappableView(QStringLiteral("schedule_cal"), m_calListTable, {});
    styleCompactTable(m_calListTable);
    applyWrappedColumns(m_calListTable, AppSettings::scheduleCalWrappedColumns(), {});
    m_calListTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_calListTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_calListTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_calListTable->setSortingEnabled(true);
    configureInteractiveHeader(m_calListTable->horizontalHeader(), 40);
    m_calListTable->setColumnWidth(0, 96);
    m_calListTable->setColumnWidth(1, 104);
    m_calListTable->setColumnWidth(2, 100);
    m_calListTable->setColumnWidth(3, 280);
    m_calListTable->setColumnWidth(4, 96);
    m_calListTable->setColumnWidth(5, 110);

    m_calMainStack->addWidget(m_calGrid);      // 0: Grid modes
    m_calMainStack->addWidget(m_calListTable); // 1: List mode

    split->addWidget(leftW);
    split->addWidget(m_calMainStack);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({245, 760});
    bindPersistentSplitter(split, QStringLiteral("schedule_milestones"));

    auto* calContentLay = new QVBoxLayout();
    calContentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                      kModuleContentMargin, kModuleContentMargin);
    calContentLay->setSpacing(kModuleContentMargin);
    calContentLay->addWidget(split, 1);
    lay->addLayout(calContentLay, 1);

    // Wiring
    connect(btnPrev, &QPushButton::clicked, this, [this]() { stepCalendarPeriod(-1); });
    connect(btnToday, &QPushButton::clicked, this, [this]() { setCalendarAnchorDate(QDate::currentDate()); });
    connect(btnNext, &QPushButton::clicked, this, [this]() { stepCalendarPeriod(1); });

    connect(m_calModeGroup, &QButtonGroup::idClicked, this, [this](int id) {
        m_calViewMode = static_cast<CalendarViewMode>(id);
        if (m_calViewMode == CalendarViewMode::List) {
            m_calMainStack->setCurrentWidget(m_calListTable);
        } else {
            m_calMainStack->setCurrentWidget(m_calGrid);
            switch (m_calViewMode) {
            case CalendarViewMode::Day:
                m_calGrid->setMode(EvolutionCalendarGrid::Mode::Day);
                break;
            case CalendarViewMode::WorkWeek:
                m_calGrid->setMode(EvolutionCalendarGrid::Mode::WorkWeek);
                break;
            case CalendarViewMode::Week:
                m_calGrid->setMode(EvolutionCalendarGrid::Mode::Week);
                break;
            case CalendarViewMode::Month:
            case CalendarViewMode::List:
                m_calGrid->setMode(EvolutionCalendarGrid::Mode::Month);
                break;
            }
        }
        updateCalendarHeaderLabel();
    });

    connect(m_calCategoryCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        m_calCategory = static_cast<CalendarCategory>(m_calCategoryCombo->itemData(idx).toInt());
        rebuildCalendar();
    });

    connect(m_calendar, &QCalendarWidget::clicked, this, [this](const QDate& d) {
        setCalendarAnchorDate(d);
    });
    connect(m_calendar, &QCalendarWidget::selectionChanged, this, [this]() {
        setCalendarAnchorDate(m_calendar->selectedDate());
    });

    connect(m_agendaList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* cur, QListWidgetItem*) {
        if (!cur) return;
        const QString id = cur->data(kRoleItemId).toString();
        if (!id.isEmpty()) {
            m_calGrid->setSelectedArtifactId(id);
            emit artifactSelected(id);
        }
    });
    connect(m_agendaList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
        if (!it) return;
        const QString id = it->data(kRoleItemId).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });

    ArtifactContextMenuEngine::attachToList(
        m_agendaList,
        this,
        m_ws,
        [](QListWidgetItem* item) -> QString {
            return item ? item->data(kRoleItemId).toString() : QString();
        },
        ArtifactMenuSource::ScheduleModule,
        [this, openCalendarArtifact](ArtifactMenuRequest& req, QListWidgetItem*) {
            req.onOpen = openCalendarArtifact;
            req.onMutated = [this](const QString&) { refresh(); };
        });

    connect(m_calListTable, &QTableWidget::itemClicked, this, [this](QTableWidgetItem* it) {
        if (!it) return;
        const int r = it->row();
        auto* dateCell = m_calListTable->item(r, 0);
        if (!dateCell) return;
        const QString id = dateCell->data(kRoleItemId).toString();
        const QDate d = dateCell->data(kRoleEventDate).toDate();
        if (d.isValid()) {
            m_calAnchorDate = d;
            {
                const QSignalBlocker blocker(m_calendar);
                m_calendar->setSelectedDate(d);
            }
            m_calGrid->setAnchorDate(d);
            populateAgendaForDate(d);
            updateCalendarHeaderLabel();
        }
        if (!id.isEmpty()) {
            m_calGrid->setSelectedArtifactId(id);
            emit artifactSelected(id);
        }
    });
    connect(m_calListTable, &QTableWidget::itemDoubleClicked, this, [this](QTableWidgetItem* it) {
        if (!it) return;
        auto* dateCell = m_calListTable->item(it->row(), 0);
        if (!dateCell) return;
        const QString id = dateCell->data(kRoleItemId).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });

    ArtifactContextMenuEngine::attachToTable(
        m_calListTable,
        this,
        m_ws,
        [this](int row) -> QString {
            auto* dateCell = m_calListTable->item(row, 0);
            return dateCell ? dateCell->data(kRoleItemId).toString() : QString();
        },
        ArtifactMenuSource::ScheduleModule,
        [this, openCalendarArtifact](ArtifactMenuRequest& req, int) {
            req.onOpen = openCalendarArtifact;
            req.onMutated = [this](const QString&) { refresh(); };
        });

    updateCalendarHeaderLabel();
}

void ScheduleView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void ScheduleView::setIncludeSubprojects(bool include) {
    bool changed = false;
    if (m_includeSubsCheck && m_includeSubsCheck->isChecked() != include) {
        m_includeSubsCheck->setChecked(include);
        changed = true;
    }
    if (m_msIncludeSubsCheck && m_msIncludeSubsCheck->isChecked() != include) {
        const QSignalBlocker blocker(m_msIncludeSubsCheck);
        m_msIncludeSubsCheck->setChecked(include);
        if (!changed) refreshMilestones();
    }
}

void ScheduleView::setGlobalScopeManaged(bool managed) {
    if (m_includeSubsCheck) {
        m_includeSubsCheck->setVisible(!managed);
    }
    if (m_msIncludeSubsCheck) {
        m_msIncludeSubsCheck->setVisible(!managed);
    }
}

void ScheduleView::selectMilestone(const QString& milestoneId) {
    if (milestoneId.isEmpty() || !m_pages || !m_msTree) return;
    showMilestonesPage();

    auto findInTree = [&]() -> QTreeWidgetItem* {
        for (int i = 0; i < m_msTree->topLevelItemCount(); ++i) {
            auto* item = m_msTree->topLevelItem(i);
            if (item && item->data(0, kRoleMsKind).toString() == QLatin1String("milestone") &&
                item->data(0, kRoleMsId).toString() == milestoneId) {
                return item;
            }
        }
        return nullptr;
    };

    QTreeWidgetItem* found = findInTree();
    if (!found && ((m_msFilterEdit && !m_msFilterEdit->text().isEmpty()) ||
                   (m_msFilterBar && m_msFilterBar->hasActiveFilters()))) {
        if (m_msFilterEdit) m_msFilterEdit->clear();
        if (m_msFilterBar) m_msFilterBar->clearFilters();
        rebuildMilestonesTree();
        found = findInTree();
    }
    if (found) {
        m_msTree->setCurrentItem(found);
        m_msTree->scrollToItem(found, QAbstractItemView::PositionAtCenter);
        m_msTree->setFocus();
    }
}

void ScheduleView::selectSprint(const QString& sprintIdOrName) {
    showSprintsPage();
    if (sprintIdOrName.isEmpty() || !m_activeSprintCombo) return;

    int matchIdx = m_activeSprintCombo->findData(sprintIdOrName, Qt::UserRole + 1);
    if (matchIdx < 0) {
        matchIdx = m_activeSprintCombo->findData(sprintIdOrName, Qt::UserRole);
    }
    if (matchIdx < 0) {
        for (int i = 0; i < m_activeSprintCombo->count(); ++i) {
            const QString idVal = m_activeSprintCombo->itemData(i, Qt::UserRole + 1).toString();
            const QString nameVal = m_activeSprintCombo->itemData(i, Qt::UserRole).toString();
            if ((!idVal.isEmpty() && idVal.compare(sprintIdOrName, Qt::CaseInsensitive) == 0) ||
                (!nameVal.isEmpty() && nameVal.compare(sprintIdOrName, Qt::CaseInsensitive) == 0)) {
                matchIdx = i;
                break;
            }
        }
    }
    if (matchIdx >= 0) {
        const QSignalBlocker blocker(m_activeSprintCombo);
        m_activeSprintCombo->setCurrentIndex(matchIdx);
        rebuildSprintsView();
    }
}

void ScheduleView::focusItemInGantt(const QString& itemId) {
    showGanttPage();
    if (itemId.isEmpty() || !m_ganttTree) return;

    auto findInTree = [&]() -> QTreeWidgetItem* {
        for (QTreeWidgetItemIterator it(m_ganttTree); *it; ++it) {
            QTreeWidgetItem* item = *it;
            const QString roleId = item->data(0, kRoleItemId).toString();
            const QString userRoleId = item->data(0, Qt::UserRole).toString();
            const int rowKind = item->data(0, kRoleRowKind).toInt();
            if ((!roleId.isEmpty() && roleId == itemId) ||
                (!userRoleId.isEmpty() && userRoleId == itemId) ||
                item->text(0) == itemId ||
                (rowKind == static_cast<int>(RowSprintGroup) && item->text(1) == itemId)) {
                return item;
            }
        }
        return nullptr;
    };

    QTreeWidgetItem* found = findInTree();
    if (!found && ((m_filterEdit && !m_filterEdit->text().isEmpty()) ||
                   (m_filterBar && m_filterBar->hasActiveFilters()))) {
        if (m_filterEdit) m_filterEdit->clear();
        if (m_filterBar) m_filterBar->clearFilters();
        rebuildGantt();
        found = findInTree();
    }
    if (!found) return;

    for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
        p->setExpanded(true);
    }
    m_ganttTree->setCurrentItem(found);
    m_ganttTree->scrollToItem(found, QAbstractItemView::PositionAtCenter);
    m_ganttTree->setFocus();

    QDate focusDate;
    const int rowKind = found->data(0, kRoleRowKind).toInt();
    const int srcIdx = found->data(0, kRoleSourceIndex).toInt();
    if (rowKind == static_cast<int>(RowWorkItem) && srcIdx >= 0 && srcIdx < m_items.size()) {
        focusDate = QDate::fromString(m_items[srcIdx].startDate, Qt::ISODate);
        if (!focusDate.isValid()) {
            focusDate = QDate::fromString(m_items[srcIdx].dueDate, Qt::ISODate);
        }
    } else if (rowKind == static_cast<int>(RowMilestone) && srcIdx >= 0 && srcIdx < m_milestones.size()) {
        focusDate = QDate::fromString(m_milestones[srcIdx].targetDate, Qt::ISODate);
    } else if (rowKind == static_cast<int>(RowSprintGroup) && srcIdx >= 0 && srcIdx < m_sprints.size()) {
        focusDate = QDate::fromString(m_sprints[srcIdx].startDate, Qt::ISODate);
        if (!focusDate.isValid()) {
            focusDate = QDate::fromString(m_sprints[srcIdx].endDate, Qt::ISODate);
        }
    }

    if (focusDate.isValid() && m_ganttView && m_ganttView->viewport() && m_ganttScene && m_ganttMinDate.isValid()) {
        const double targetX = m_ganttMinDate.daysTo(focusDate) * m_ganttDayW;
        const double vpW = static_cast<double>(m_ganttView->viewport()->width());
        const double sceneW = m_ganttScene->sceneRect().width();
        const double maxScroll = std::max(0.0, sceneW - vpW);
        if (QScrollBar* hbar = m_ganttView->horizontalScrollBar(); hbar && maxScroll > 0.0) {
            const double desiredLeft = std::clamp(targetX - vpW * 0.35, 0.0, maxScroll);
            const int span = hbar->maximum() - hbar->minimum();
            hbar->setValue(hbar->minimum() + qRound((desiredLeft / maxScroll) * span));
        }
    }
}

void ScheduleView::navigateCalendarToDate(const QDate& date) {
    if (!date.isValid()) return;
    showCalendarPage();
    setCalendarAnchorDate(date);
    rebuildCalendar();
}

void ScheduleView::navigateCalendarToToday() {
    navigateCalendarToDate(QDate::currentDate());
}

void ScheduleView::promptNewMilestoneFromOutline() {
    promptMilestoneDialog(nullptr);
}

void ScheduleView::editMilestoneFromOutline(const QString& msId) {
    if (msId.isEmpty()) return;
    for (const auto& ms : m_milestones) {
        if (ms.id == msId) {
            promptMilestoneDialog(&ms);
            return;
        }
    }
    if (m_ws && m_ws->isOpen()) {
        for (const auto& ms : m_ws->collectMilestones(QString(), true)) {
            if (ms.id == msId) {
                promptMilestoneDialog(&ms);
                return;
            }
        }
    }
}

void ScheduleView::deleteMilestoneFromOutline(const QString& msId) {
    if (!m_ws || !m_ws->isOpen() || msId.isEmpty()) return;
    QString projPath = m_projectPath;
    QString msTitle = msId;
    for (const auto& ms : m_ws->collectMilestones(QString(), true)) {
        if (ms.id == msId) {
            projPath = ms.projectPath;
            msTitle = ms.title.isEmpty() ? ms.id : ms.title;
            break;
        }
    }
    if (QMessageBox::question(
            this, tr("Delete Milestone"),
            tr("Delete milestone '%1' (%2)?").arg(msTitle, msId),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    m_ws->deleteMilestone(projPath, msId);
    refresh();
}

void ScheduleView::promptNewSprintFromOutline() {
    promptNewSprint();
}

void ScheduleView::editSprintFromOutline(const QString& sprintIdOrName) {
    selectSprint(sprintIdOrName);
    editSelectedSprint();
}

void ScheduleView::deleteSprintFromOutline(const QString& sprintId) {
    if (sprintId.isEmpty()) return;
    selectSprint(sprintId);
    deleteSelectedSprint();
}

void ScheduleView::rolloverSprintFromOutline(const QString& sprintIdOrName) {
    selectSprint(sprintIdOrName);
    promptRolloverSprint();
}

int ScheduleView::currentPageIndex() const {
    return m_pages ? m_pages->currentIndex() : 0;
}

void ScheduleView::updateToolbarState() {
    const int idx = currentPageIndex();
    const bool showTopBar = (idx == 0 || idx == 1);
    const bool isGantt = (idx == 0);
    if (m_topToolbar) m_topToolbar->setVisible(showTopBar);
    if (m_filterBar && !showTopBar) m_filterBar->setVisible(false);
    if (m_flatListCheck) {
        m_flatListCheck->setVisible(isGantt);
        m_flatListCheck->setEnabled(isGantt);
    }
    if (m_btnCols) {
        m_btnCols->setVisible(isGantt);
        m_btnCols->setEnabled(isGantt);
    }
}

void ScheduleView::setPage(int index) {
    if (!m_pages || index < 0 || index >= m_pages->count()) return;
    m_pages->setCurrentIndex(index);
    updateToolbarState();
    syncFilterFieldCombo();
}

void ScheduleView::showGanttPage() { setPage(0); }
void ScheduleView::showCalendarPage() { setPage(1); }
void ScheduleView::showMilestonesPage() { setPage(2); }
void ScheduleView::showSprintsPage() { setPage(3); }
void ScheduleView::showSprintsTab() { showSprintsPage(); }

void ScheduleView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void ScheduleView::refresh() {
    m_refreshPending = false;
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::scheduleFlatList());
    }
    if (m_msFlatListCheck) {
        const QSignalBlocker blocker(m_msFlatListCheck);
        m_msFlatListCheck->setChecked(AppSettings::milestonesFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_items = m_ws->collectWorkItems(m_projectPath, incSubs);
    m_sprints = m_ws->collectSprints(m_projectPath, incSubs);
    m_milestones = m_ws->collectMilestones(m_projectPath, incSubs);
    m_phases = m_ws->repo().loadLifecyclePhases(m_projectPath);

    if (m_activeSprintCombo) {
        const QString prevId = m_activeSprintCombo->currentData(Qt::UserRole + 1).toString();
        const QString prevActive = m_activeSprintCombo->currentData(Qt::UserRole).toString();
        const QSignalBlocker blocker(m_activeSprintCombo);
        m_activeSprintCombo->clear();

        QStringList sprintNames;
        for (const auto& sp : m_sprints) {
            const QString lbl = sp.status.isEmpty()
                ? sp.name
                : QStringLiteral("%1 [%2]").arg(sp.name, sp.status);
            m_activeSprintCombo->addItem(lbl, sp.name);
            m_activeSprintCombo->setItemData(m_activeSprintCombo->count() - 1, sp.id, Qt::UserRole + 1);
            sprintNames.append(sp.name);
        }
        if (const auto* node = m_ws->findProjectNode(m_projectPath)) {
            for (const QString& sName : node->effectiveConfig.sprints) {
                if (!sprintNames.contains(sName)) {
                    m_activeSprintCombo->addItem(sName, sName);
                    m_activeSprintCombo->setItemData(m_activeSprintCombo->count() - 1, QString(), Qt::UserRole + 1);
                }
            }
        }
        int aIdx = !prevId.isEmpty() ? m_activeSprintCombo->findData(prevId, Qt::UserRole + 1) : -1;
        if (aIdx < 0 && !prevActive.isEmpty()) {
            aIdx = m_activeSprintCombo->findData(prevActive, Qt::UserRole);
        }
        if (aIdx >= 0) m_activeSprintCombo->setCurrentIndex(aIdx);
    }

    if (m_filterBar) {
        QMap<QString, QStringList> suggestions;
        for (const auto& w : m_items) {
            suggestions[QStringLiteral("id")].append(w.id);
            suggestions[QStringLiteral("summary")].append(w.summary);
            suggestions[QStringLiteral("discipline")].append(w.discipline);
            suggestions[QStringLiteral("subsystem")].append(w.subsystem);
            suggestions[QStringLiteral("sprint")].append(w.sprint);
            suggestions[QStringLiteral("owner")].append(w.owner);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(w.projectPath));
            suggestions[QStringLiteral("storyPoints")].append(QString::number(w.storyPoints));
            suggestions[QStringLiteral("percentComplete")].append(QString::number(w.percentComplete));
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_filterBar->setAllFieldSuggestions(suggestions);
    }

    rebuildFilteredViews();
    refreshMilestones();
}

void ScheduleView::syncFilterFieldCombo() {
    if (!m_filterFieldCombo || !m_ganttTree) return;
    QHeaderView* header = m_ganttTree->header();
    if (!header || !header->model()) return;

    const int prevCol = (m_filterFieldCombo->count() > 0) ? m_filterFieldCombo->currentData().toInt() : -1;
    const QSignalBlocker blocker(m_filterFieldCombo);
    m_filterFieldCombo->clear();
    m_filterFieldCombo->addItem(tr("All Visible Columns"), -1);
    for (int vis = 0; vis < header->count(); ++vis) {
        const int logicalIdx = header->logicalIndex(vis);
        if (logicalIdx < 0 || header->isSectionHidden(logicalIdx)) continue;
        const QString label = header->model()->headerData(logicalIdx, Qt::Horizontal).toString();
        m_filterFieldCombo->addItem(label.isEmpty() ? tr("Column %1").arg(logicalIdx + 1) : label, logicalIdx);
    }
    const int restoreIdx = m_filterFieldCombo->findData(prevCol);
    m_filterFieldCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
}

void ScheduleView::rebuildFilteredViews() {
    rebuildGantt();
    rebuildCalendar();
    rebuildSprintsView();
}

double ScheduleView::ganttDayWidthForScale() const {
    switch (m_ganttScale) {
    case GanttScaleMode::Day:     return 24.0;
    case GanttScaleMode::Week:    return 14.0;
    case GanttScaleMode::Month:   return 7.0;
    case GanttScaleMode::Quarter: return 3.5;
    }
    return 14.0;
}

void ScheduleView::scrollGanttToToday() {
    if (!m_ganttView || !m_ganttView->viewport() || !m_ganttScene || !m_ganttMinDate.isValid()) return;
    const double todayX = m_ganttMinDate.daysTo(QDate::currentDate()) * m_ganttDayW;
    const double vpW = static_cast<double>(m_ganttView->viewport()->width());
    const double sceneW = m_ganttScene->sceneRect().width();
    const double maxScroll = std::max(0.0, sceneW - vpW);
    QScrollBar* hbar = m_ganttView->horizontalScrollBar();
    if (!hbar || maxScroll <= 0.0) return;

    const double desiredLeft = std::clamp(todayX - vpW * 0.45, 0.0, maxScroll);
    const int span = hbar->maximum() - hbar->minimum();
    hbar->setValue(hbar->minimum() + qRound((desiredLeft / maxScroll) * span));
}

void ScheduleView::scrollGanttByPages(int direction) {
    if (!m_ganttView || !m_ganttView->viewport()) return;
    QScrollBar* hbar = m_ganttView->horizontalScrollBar();
    if (!hbar) return;
    const int step = std::max(100, (m_ganttView->viewport()->width() * 3) / 5);
    hbar->setValue(hbar->value() + direction * step);
}

void ScheduleView::rebuildGantt() {
    if (!m_ganttTree || !m_ganttScene) return;

    if (m_ganttDepsCheck) {
        const QSignalBlocker blocker(m_ganttDepsCheck);
        m_ganttDepsCheck->setChecked(AppSettings::ganttShowDependencies());
    }

    const bool altRows = AppSettings::alternatingRowColors();
    if (m_agendaList) m_agendaList->setAlternatingRowColors(altRows);
    m_ganttTree->applySettings();

    const bool flatList = m_flatListCheck ? m_flatListCheck->isChecked() : false;
    if (m_ganttExpandBar) {
        m_ganttExpandBar->setVisible(!flatList);
        m_ganttExpandBar->setEnabled(!flatList);
    }
    const QString q = m_filterEdit ? m_filterEdit->text().trimmed().toLower() : QString();
    const int colIdx = m_filterFieldCombo ? m_filterFieldCombo->currentData().toInt() : -1;
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const bool filterActive = (!q.isEmpty() || useCustomFilter);
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws ? m_ws->collectLinkTagSummary() : LinkTagSummary{};

    auto badgesForWorkItem = [&](const WorkItem& w) -> QList<TagBadge> {
        const auto autoTags = AutoTagEngine::evaluateWorkItem(
            w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id));
        return AutoTagEngine::mergeTags(w.tags, autoTags);
    };
    auto badgesForMilestone = [&](const Milestone& ms) -> QList<TagBadge> {
        return AutoTagEngine::mergeTags(ms.tags, AutoTagEngine::evaluateMilestone(ms, tagCfg));
    };

    QSet<QString> suspectIds;
    if (useCustomFilter && m_ws && m_ws->isOpen()) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    auto projLabelFor = [&](const QString& p) -> QString {
        return m_ws ? m_ws->projectDisplayLabel(p) : p;
    };

    auto ganttColumnText = [&](const WorkItem& w, int col) -> QString {
        switch (col) {
        case 0: return w.id;
        case 1: return w.summary;
        case 2: return workItemTypeDisplayName(w.workItemType);
        case 3: return w.status;
        case 4: return w.priority;
        case 5: return w.owner;
        case 6: return w.sprint;
        case 7: return formatDateRange(w.startDate, w.dueDate);
        case 8: return QStringLiteral("%1%").arg(std::clamp(w.percentComplete, 0, 100));
        case 9: return projLabelFor(w.projectPath);
        case 10: return AutoTagEngine::toPlainText(badgesForWorkItem(w));
        default: return {};
        }
    };

    QMap<QString, int> itemIndexById;
    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
        itemIndexById.insert(m_items[i].id, i);
    }

    QSet<QString> allParentIds;
    for (const auto& w : m_items) {
        if (!w.parentId.isEmpty() && itemIndexById.contains(w.parentId) && w.parentId != w.id) {
            allParentIds.insert(w.parentId);
        }
    }

    m_filteredItems.clear();
    QSet<QString> treeIncludedIds;
    for (const auto& w : m_items) {
        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = ganttColumnText(w, colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_ganttTree->columnCount(); ++c) {
                    if (m_ganttTree->isColumnHidden(c)) continue;
                    if (ganttColumnText(w, c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (useCustomFilter) {
            const bool ok = m_filterBar->matches([&](const QString& key) -> QString {
                if (key == QLatin1String("id"))              return w.id;
                if (key == QLatin1String("summary"))         return w.summary;
                if (key == QLatin1String("type"))            return w.workItemType;
                if (key == QLatin1String("status"))          return w.status;
                if (key == QLatin1String("priority"))        return w.priority;
                if (key == QLatin1String("severity"))        return w.severity;
                if (key == QLatin1String("discipline"))      return w.discipline;
                if (key == QLatin1String("subsystem"))       return w.subsystem;
                if (key == QLatin1String("sprint"))          return w.sprint;
                if (key == QLatin1String("owner"))           return w.owner;
                if (key == QLatin1String("project"))         return projLabelFor(w.projectPath);
                if (key == QLatin1String("storyPoints"))     return QString::number(w.storyPoints);
                if (key == QLatin1String("percentComplete")) return QString::number(w.percentComplete);
                if (key == QLatin1String("tags"))            return AutoTagEngine::toFilterText(badgesForWorkItem(w));
                if (key == QLatin1String("hasSuspect"))      return suspectIds.contains(w.id) ? QStringLiteral("true") : QStringLiteral("false");
                return {};
            });
            if (!ok) continue;
        }
        m_filteredItems.append(w);
        treeIncludedIds.insert(w.id);
    }

    // Preserve parent work items in tree mode if any child matches
    if (!flatList && filterActive) {
        const QList<QString> matchedSnapshot = treeIncludedIds.values();
        for (const QString& id : matchedSnapshot) {
            QString cur = m_items[itemIndexById.value(id)].parentId;
            QSet<QString> guard;
            while (!cur.isEmpty() && itemIndexById.contains(cur) && !guard.contains(cur)) {
                guard.insert(cur);
                treeIncludedIds.insert(cur);
                cur = m_items[itemIndexById.value(cur)].parentId;
            }
        }
    }

    // Compute overall date range for the timeline
    const QDate today = QDate::currentDate();
    QDate minDate = today.addDays(-14);
    QDate maxDate = today.addDays(42);
    auto expandDate = [&](const QDate& d) {
        if (!d.isValid()) return;
        if (d < minDate) minDate = d.addDays(-4);
        if (d > maxDate) maxDate = d.addDays(10);
    };
    for (const auto& sp : m_sprints) {
        expandDate(QDate::fromString(sp.startDate, Qt::ISODate));
        expandDate(QDate::fromString(sp.endDate, Qt::ISODate));
    }
    for (const auto& ms : m_milestones) {
        expandDate(QDate::fromString(ms.targetDate, Qt::ISODate));
    }
    for (const auto& w : m_items) {
        expandDate(QDate::fromString(w.startDate, Qt::ISODate));
        expandDate(QDate::fromString(w.dueDate, Qt::ISODate));
    }
    // Snap minDate back to Monday for clean Redmine week alignment
    minDate = minDate.addDays(-(minDate.dayOfWeek() - 1));
    m_ganttMinDate = minDate;
    m_ganttMaxDate = maxDate;

    // Build parent -> filtered children map
    QMap<QString, QList<int>> childrenByParent;
    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
        const WorkItem& w = m_items[i];
        if (!treeIncludedIds.contains(w.id)) continue;
        if (!w.parentId.isEmpty() && treeIncludedIds.contains(w.parentId) && w.parentId != w.id) {
            childrenByParent[w.parentId].append(i);
        }
    }

    const int rowHInt = AppSettings::tableRowHeight();
    const bool boldParents = AppSettings::tasksBoldParents();
    const QFont treeBaseFont = m_ganttTree->font();
    const QFont treeBold = AppSettings::makeBoldFont(treeBaseFont);
    const QPalette ganttPal = m_ganttTree->palette();

    auto milestoneMatchesQuery = [&](const Milestone& ms) -> bool {
        if (useCustomFilter) return false;
        if (q.isEmpty()) return true;
        const QString pLbl = projLabelFor(ms.projectPath);
        auto colTxt = [&](int col) -> QString {
            switch (col) {
            case 0: return ms.id;
            case 1: return ms.title;
            case 2: return tr("Milestone");
            case 3: return ms.status;
            case 5: return ms.owner;
            case 7: return ms.targetDate;
            case 9: return pLbl;
            case 10: return AutoTagEngine::toPlainText(badgesForMilestone(ms));
            default: return {};
            }
        };
        if (colIdx >= 0) return colTxt(colIdx).toLower().contains(q);
        for (int c = 0; c < m_ganttTree->columnCount(); ++c) {
            if (m_ganttTree->isColumnHidden(c)) continue;
            if (colTxt(c).toLower().contains(q)) return true;
        }
        return false;
    };

    auto sprintMatchesQuery = [&](const Sprint& sp) -> bool {
        if (useCustomFilter) return false;
        if (q.isEmpty()) return true;
        const QString pLbl = projLabelFor(sp.projectPath);
        auto colTxt = [&](int col) -> QString {
            switch (col) {
            case 0: return sp.id;
            case 1: return sp.name;
            case 2: return tr("Sprint");
            case 3: return sp.status;
            case 6: return sp.name;
            case 7: return formatDateRange(sp.startDate, sp.endDate);
            case 9: return pLbl;
            default: return {};
            }
        };
        if (colIdx >= 0) return colTxt(colIdx).toLower().contains(q);
        for (int c = 0; c < m_ganttTree->columnCount(); ++c) {
            if (m_ganttTree->isColumnHidden(c)) continue;
            if (colTxt(c).toLower().contains(q)) return true;
        }
        return false;
    };

    const bool showTitleIcons = AppSettings::showTitleIcons();

    auto populateWorkItemNode = [&](QTreeWidgetItem* parentItem, int itemIdx) -> QTreeWidgetItem* {
        const WorkItem& w = m_items[itemIdx];
        auto* tItem = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_ganttTree);
        tItem->setSizeHint(0, QSize(0, rowHInt));

        const int pct = std::clamp(w.percentComplete, 0, 100);
        const bool hasKids = allParentIds.contains(w.id);

        tItem->setText(0, w.id);
        tItem->setText(1, w.summary);
        if (showTitleIcons) {
            tItem->setIcon(1, IconProvider::workItemType(w.workItemType));
        }
        tItem->setIcon(2, IconProvider::workItemType(w.workItemType));
        tItem->setText(2, workItemTypeDisplayName(w.workItemType));
        tItem->setText(3, w.status);
        tItem->setText(4, w.priority);
        tItem->setText(5, w.owner);
        tItem->setText(6, w.sprint);
        tItem->setText(7, formatDateRange(w.startDate, w.dueDate));
        tItem->setText(8, QStringLiteral("%1%").arg(pct));
        tItem->setText(9, projLabelFor(w.projectPath));
        const QList<TagBadge> wiBadges = badgesForWorkItem(w);
        TagPillDelegate::setBadges(tItem, 10, wiBadges);

        if (AppSettings::highlightAutoTagText()) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(wiBadges, ganttPal)) {
                const QBrush tagBrush(*tagColor);
                tItem->setForeground(0, tagBrush);
                tItem->setForeground(1, tagBrush);
                tItem->setForeground(7, tagBrush);
            }
        }
        const bool isContainerType = (w.workItemType == QLatin1String("Epic") ||
                                      w.workItemType == QLatin1String("PortfolioEpic") ||
                                      w.workItemType == QLatin1String("Feature") ||
                                      w.workItemType == QLatin1String("Capability"));
        if (!flatList && (hasKids || isContainerType)) {
            int depth = 0;
            for (const QTreeWidgetItem* p = tItem->parent(); p; p = p->parent()) {
                ++depth;
            }
            applyHierarchyRowStyle(tItem, m_ganttTree->columnCount(), depth,
                                   ganttPal, treeBaseFont, boldParents, /*scaleHeight=*/false);
        } else if (boldParents && (hasKids || isContainerType)) {
            tItem->setFont(0, treeBold);
            tItem->setFont(1, treeBold);
        }

        const QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id);
        tItem->setToolTip(0, tip);
        tItem->setToolTip(1, tip);

        tItem->setData(0, kRoleItemId, w.id);
        tItem->setData(0, kRoleRowKind, static_cast<int>(RowWorkItem));
        tItem->setData(0, kRoleSourceIndex, itemIdx);
        tItem->setData(0, kRoleHasChildren, hasKids);
        return tItem;
    };

    auto populateMilestoneNode = [&](QTreeWidgetItem* parentItem, int msIdx) -> QTreeWidgetItem* {
        const Milestone& ms = m_milestones[msIdx];
        auto* tItem = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_ganttTree);
        tItem->setSizeHint(0, QSize(0, rowHInt));

        tItem->setText(0, ms.id);
        tItem->setText(1, ms.title);
        if (showTitleIcons) {
            tItem->setIcon(1, IconProvider::lifecycle());
        }
        tItem->setText(2, tr("Milestone"));
        tItem->setIcon(2, IconProvider::lifecycle());
        tItem->setText(3, ms.status);
        tItem->setText(5, ms.owner);
        tItem->setText(7, ms.targetDate);
        tItem->setText(9, projLabelFor(ms.projectPath));
        const QList<TagBadge> msBadges = badgesForMilestone(ms);
        TagPillDelegate::setBadges(tItem, 10, msBadges);

        if (AppSettings::highlightAutoTagText()) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(msBadges, ganttPal)) {
                const QBrush tagBrush(*tagColor);
                tItem->setForeground(0, tagBrush);
                tItem->setForeground(1, tagBrush);
                tItem->setForeground(7, tagBrush);
            }
        }

        const QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, ms.id);
        if (!tip.isEmpty()) {
            tItem->setToolTip(0, tip);
            tItem->setToolTip(1, tip);
        }

        tItem->setData(0, kRoleItemId, ms.id);
        tItem->setData(0, kRoleRowKind, static_cast<int>(RowMilestone));
        tItem->setData(0, kRoleSourceIndex, msIdx);
        return tItem;
    };

    auto populateSprintNode = [&](QTreeWidgetItem* parentItem, int spIdx) -> QTreeWidgetItem* {
        const Sprint& sp = m_sprints[spIdx];
        int cnt = 0;
        int sumPct = 0;
        for (const auto& w : m_items) {
            if (w.projectPath == sp.projectPath && (w.sprint == sp.name || w.sprint == sp.id)) {
                sumPct += std::clamp(w.percentComplete, 0, 100);
                ++cnt;
            }
        }
        const int spPct = (cnt > 0) ? qRound(static_cast<double>(sumPct) / cnt)
                                    : (sp.status == QLatin1String("Closed") ? 100 : 0);

        auto* tItem = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_ganttTree);
        tItem->setSizeHint(0, QSize(0, rowHInt));

        tItem->setText(0, sp.id.isEmpty() ? tr("Sprint") : sp.id);
        tItem->setText(1, sp.name);
        if (showTitleIcons) {
            tItem->setIcon(1, IconProvider::sprint());
        }
        tItem->setText(2, tr("Sprint"));
        tItem->setIcon(2, IconProvider::sprint());
        tItem->setText(3, sp.status);
        tItem->setText(6, sp.name);
        tItem->setText(7, formatDateRange(sp.startDate, sp.endDate));
        tItem->setText(8, QStringLiteral("%1%").arg(spPct));
        tItem->setText(9, projLabelFor(sp.projectPath));

        applyHierarchyRowStyle(tItem, m_ganttTree->columnCount(), parentItem ? 1 : 0,
                               ganttPal, treeBaseFont, true, /*scaleHeight=*/false);

        tItem->setData(0, kRoleItemId, sp.id);
        tItem->setData(0, kRoleRowKind, static_cast<int>(RowSprintGroup));
        tItem->setData(0, kRoleSourceIndex, spIdx);
        return tItem;
    };

    {
        const QSignalBlocker treeBlocker(m_ganttTree);
        m_ganttTree->clear();
        m_ganttTree->setRootIsDecorated(!flatList);

        if (flatList) {
            for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
                if (treeIncludedIds.contains(m_items[i].id)) {
                    populateWorkItemNode(nullptr, i);
                }
            }
            for (int i = 0; i < static_cast<int>(m_milestones.size()); ++i) {
                if (milestoneMatchesQuery(m_milestones[i])) {
                    populateMilestoneNode(nullptr, i);
                }
            }
        } else {
            // Collect distinct project paths in stable order
            QStringList projectOrder;
            auto registerProj = [&](const QString& p) {
                if (!projectOrder.contains(p)) projectOrder.append(p);
            };
            for (const auto& sp : m_sprints) registerProj(sp.projectPath);
            for (const auto& ms : m_milestones) registerProj(ms.projectPath);
            for (const auto& w : m_items) registerProj(w.projectPath);

            const bool showProjectHeaders = (projectOrder.size() > 1);
            QSet<QString> emittedItems;

            auto emitWorkItemSubtree = [&](const auto& self, int itemIdx, QTreeWidgetItem* parentNode) -> void {
                const WorkItem& w = m_items[itemIdx];
                if (emittedItems.contains(w.id)) return;
                emittedItems.insert(w.id);
                QTreeWidgetItem* node = populateWorkItemNode(parentNode, itemIdx);
                for (int childIdx : childrenByParent.value(w.id)) {
                    self(self, childIdx, node);
                }
            };

            for (const QString& proj : projectOrder) {
                QTreeWidgetItem* projNode = nullptr;
                if (showProjectHeaders) {
                    projNode = new QTreeWidgetItem(m_ganttTree);
                    projNode->setSizeHint(0, QSize(0, rowHInt));
                    projNode->setText(0, tr("Project"));
                    projNode->setText(1, projLabelFor(proj));
                    if (showTitleIcons) {
                        projNode->setIcon(1, IconProvider::project());
                    }
                    projNode->setText(2, tr("Project"));
                    projNode->setIcon(2, IconProvider::project());
                    projNode->setText(9, projLabelFor(proj));
                    applyHierarchyRowStyle(projNode, m_ganttTree->columnCount(), 0,
                                           ganttPal, treeBaseFont, true, /*scaleHeight=*/false);
                    projNode->setData(0, kRoleItemId, QString());
                    projNode->setData(0, kRoleRowKind, static_cast<int>(RowProjectHeader));
                }

                // Sprints in this project + their work items
                for (int spIdx = 0; spIdx < static_cast<int>(m_sprints.size()); ++spIdx) {
                    const Sprint& sp = m_sprints[spIdx];
                    if (sp.projectPath != proj) continue;

                    QList<int> sprintRoots;
                    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
                        const WorkItem& w = m_items[i];
                        if (!treeIncludedIds.contains(w.id) || emittedItems.contains(w.id)) continue;
                        if (w.projectPath != proj) continue;
                        if (w.sprint != sp.name && w.sprint != sp.id) continue;
                        if (!w.parentId.isEmpty() && treeIncludedIds.contains(w.parentId)) continue;
                        sprintRoots.append(i);
                    }

                    if (filterActive && sprintRoots.isEmpty() && !sprintMatchesQuery(sp)) {
                        continue;
                    }

                    QTreeWidgetItem* spNode = populateSprintNode(projNode, spIdx);
                    for (int rootIdx : sprintRoots) {
                        emitWorkItemSubtree(emitWorkItemSubtree, rootIdx, spNode);
                    }
                }

                // Milestones in this project
                for (int msIdx = 0; msIdx < static_cast<int>(m_milestones.size()); ++msIdx) {
                    const Milestone& ms = m_milestones[msIdx];
                    if (ms.projectPath != proj) continue;
                    if (!milestoneMatchesQuery(ms)) continue;
                    populateMilestoneNode(projNode, msIdx);
                }

                // Remaining non-sprint work items in this project
                for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
                    const WorkItem& w = m_items[i];
                    if (w.projectPath != proj || !treeIncludedIds.contains(w.id) || emittedItems.contains(w.id)) continue;
                    if (!w.parentId.isEmpty() && treeIncludedIds.contains(w.parentId) && !emittedItems.contains(w.parentId)) continue;
                    emitWorkItemSubtree(emitWorkItemSubtree, i, projNode);
                }
                for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
                    const WorkItem& w = m_items[i];
                    if (w.projectPath != proj || !treeIncludedIds.contains(w.id) || emittedItems.contains(w.id)) continue;
                    emitWorkItemSubtree(emitWorkItemSubtree, i, projNode);
                }

                if (projNode && projNode->childCount() == 0) {
                    delete projNode;
                }
            }
        }

        m_ganttTree->expandAll();
    }

    redrawGanttCanvas();
}

void ScheduleView::redrawGanttCanvas() {
    if (!m_ganttTree || !m_ganttScene) return;

    const int prevHScroll = (m_ganttView && m_ganttView->horizontalScrollBar())
                                ? m_ganttView->horizontalScrollBar()->value()
                                : 0;

    m_ganttScene->clear();

    const QPalette pal = m_ganttTree->palette();
    m_ganttScene->setBackgroundBrush(pal.base());

    const QDate today = QDate::currentDate();
    QDate minDate = m_ganttMinDate.isValid() ? m_ganttMinDate : today.addDays(-14);
    minDate = minDate.addDays(-(minDate.dayOfWeek() - 1));
    QDate maxDate = m_ganttMaxDate.isValid() ? m_ganttMaxDate : today.addDays(42);
    if (m_ganttScale == GanttScaleMode::Quarter && minDate.daysTo(maxDate) < 180) {
        maxDate = minDate.addDays(180);
    } else if (m_ganttScale == GanttScaleMode::Month && minDate.daysTo(maxDate) < 90) {
        maxDate = minDate.addDays(90);
    }
    m_ganttMinDate = minDate;
    m_ganttDayW = ganttDayWidthForScale();

    // Traverse ONLY currently visible QTreeWidgetItems in top-to-bottom visual order
    QList<QTreeWidgetItem*> visibleItems;
    QTreeWidgetItemIterator it(m_ganttTree);
    while (*it) {
        QTreeWidgetItem* item = *it;
        bool visible = !item->isHidden();
        for (QTreeWidgetItem* p = item->parent(); p && visible; p = p->parent()) {
            if (!p->isExpanded() || p->isHidden()) visible = false;
        }
        if (visible) visibleItems.append(item);
        ++it;
    }

    const int totalDays = std::max(35, static_cast<int>(minDate.daysTo(maxDate)));
    const double dayW = m_ganttDayW;
    const double tierH = 16.0;
    const double headerH = tierH * 3.0; // 48px Redmine 3-tier header
    const int rowHInt = AppSettings::tableRowHeight();
    const double rowH = static_cast<double>(rowHInt);
    const bool altRows = AppSettings::alternatingRowColors();
    const bool showToday = AppSettings::ganttShowTodayLine();
    const bool showProgressLine = m_ganttProgressLineCheck ? m_ganttProgressLineCheck->isChecked() : true;
    const bool showDeps = m_ganttDepsCheck ? m_ganttDepsCheck->isChecked() : AppSettings::ganttShowDependencies();
    const bool showLabels = AppSettings::ganttShowLabels();
    const int totalRows = static_cast<int>(visibleItems.size());
    const double sceneW = totalDays * dayW + 180.0;
    const double sceneH = headerH + std::max(6, totalRows) * rowH + 20.0;

    QFont smallFont = font();
    smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
    QFont smallBold = AppSettings::makeBoldFont(smallFont);
    QFont tinyFont = font();
    tinyFont.setPointSizeF(std::max(7.0, smallFont.pointSizeF() - 1.0));
    QFont tinyBold = AppSettings::makeBoldFont(tinyFont);

    const bool dark = pal.base().color().lightness() < 128;

    const QColor hdrTop     = dark ? QColor(0x3D, 0x42, 0x49) : QColor(0xF0, 0xF0, 0xED);
    const QColor hdrBot     = dark ? QColor(0x2D, 0x31, 0x37) : QColor(0xDC, 0xDC, 0xD8);
    const QColor hdrBevelHi = dark ? QColor(0x55, 0x5B, 0x64) : QColor(0xFF, 0xFF, 0xFF);
    const QColor hdrBevelLo = dark ? QColor(0x1B, 0x1D, 0x21) : QColor(0x98, 0x98, 0x94);

    const QColor tier1Navy  = dark ? QColor(0x93, 0xC5, 0xFD) : QColor(0x1E, 0x3A, 0x8A);
    const QColor tier2Text  = dark ? QColor(0xD1, 0xD5, 0xDB) : QColor(0x26, 0x2A, 0x32);
    const QColor weekdayTxt = dark ? QColor(0xCB, 0xD5, 0xE1) : QColor(0x33, 0x38, 0x42);
    const QColor satTxt     = dark ? QColor(0x60, 0xA5, 0xFA) : QColor(0x25, 0x63, 0xEB);
    const QColor sunTxt     = dark ? QColor(0xF8, 0x71, 0x71) : QColor(0xC6, 0x28, 0x28);

    const QColor altRowBg = pal.alternateBase().color();
    // On white (#FFFFFF), alpha 21 black produces exact #EAEAEA
    const QColor weekendOverlay = dark ? QColor(0, 0, 0, 42) : QColor(0, 0, 0, 21);
    const QColor gridDayLine    = dark ? QColor(0x34, 0x38, 0x3F) : QColor(0xE2, 0xE2, 0xE2);
    const QColor gridWeekLine   = dark ? QColor(0x46, 0x4B, 0x54) : QColor(0xC6, 0xC6, 0xC6);
    const QColor rowDivider     = dark ? QColor(0x36, 0x3A, 0x42) : QColor(0xE4, 0xE4, 0xE4);
    const QColor labelTextCol   = dark ? QColor(0xD1, 0xD5, 0xDB) : QColor(0x37, 0x41, 0x51);

    // 1. Alternating Row Backgrounds & Horizontal Row Dividers (1-to-1 with visible tree rows)
    for (int row = 0; row < totalRows; ++row) {
        const double y = headerH + row * rowH;
        if (altRows && (row % 2 == 1)) {
            auto* rowRect = m_ganttScene->addRect(0, y, sceneW, rowH, QPen(Qt::NoPen), QBrush(altRowBg));
            rowRect->setZValue(0.0);
        }
        auto* divLine = m_ganttScene->addLine(0, y + rowH, sceneW, y + rowH, QPen(rowDivider, 1.0));
        divLine->setZValue(1.5);
    }

    // 2. Weekend Column Shading (#EAEAEA light / subtle dark tint) & Crisp 1px Vertical Gridlines
    for (int d = 0; d <= totalDays; ++d) {
        const QDate cur = minDate.addDays(d);
        const double x = d * dayW;
        const int dow = cur.dayOfWeek();
        if (d < totalDays && (dow == 6 || dow == 7) && m_ganttScale != GanttScaleMode::Quarter) {
            auto* wknd = m_ganttScene->addRect(x, headerH, dayW, sceneH - headerH,
                                               QPen(Qt::NoPen), QBrush(weekendOverlay));
            wknd->setZValue(0.5);
        }
        if (m_ganttScale == GanttScaleMode::Day || m_ganttScale == GanttScaleMode::Week) {
            auto* gl = m_ganttScene->addLine(x, headerH, x, sceneH,
                                             QPen(dow == 1 ? gridWeekLine : gridDayLine, 1.0));
            gl->setZValue(1.5);
        } else if (m_ganttScale == GanttScaleMode::Month) {
            if (dow == 1) {
                auto* gl = m_ganttScene->addLine(x, headerH, x, sceneH, QPen(gridWeekLine, 1.0));
                gl->setZValue(1.5);
            }
        } else {
            if (cur.day() == 1) {
                auto* gl = m_ganttScene->addLine(x, headerH, x, sceneH, QPen(gridWeekLine, 1.0));
                gl->setZValue(1.5);
            }
        }
    }

    // 3. 3-Tier Classic Beveled Timeline Header
    auto addHeaderCell = [&](const QRectF& rect, const QString& text, const QFont& f, const QColor& tc) {
        m_ganttScene->addItem(new GanttHeaderCellItem(
            rect, text, f, tc, hdrTop, hdrBot, hdrBevelHi, hdrBevelLo));
    };

    // Tier 1: YYYY-MM (or YYYY / Q# in Quarter scale) in bold navy-blue
    if (m_ganttScale == GanttScaleMode::Quarter) {
        int dIdx = 0;
        while (dIdx < totalDays) {
            const QDate startQ = minDate.addDays(dIdx);
            const int qNum = (startQ.month() - 1) / 3 + 1;
            int spanDays = 1;
            while (dIdx + spanDays < totalDays) {
                const QDate nxt = minDate.addDays(dIdx + spanDays);
                if (nxt.year() != startQ.year() || ((nxt.month() - 1) / 3 + 1) != qNum) break;
                ++spanDays;
            }
            const double x = dIdx * dayW;
            const double w = spanDays * dayW;
            const QString qStr = (w >= 54.0)
                ? QStringLiteral("%1 / Q%2").arg(startQ.year()).arg(qNum)
                : QString();
            addHeaderCell(QRectF(x, 0.0, w, tierH), qStr, smallBold, tier1Navy);
            dIdx += spanDays;
        }
    } else {
        int dIdx = 0;
        while (dIdx < totalDays) {
            const QDate startM = minDate.addDays(dIdx);
            int spanDays = 1;
            while (dIdx + spanDays < totalDays) {
                const QDate nxt = minDate.addDays(dIdx + spanDays);
                if (nxt.year() != startM.year() || nxt.month() != startM.month()) break;
                ++spanDays;
            }
            const double x = dIdx * dayW;
            const double w = spanDays * dayW;
            const QString ym = (w >= 46.0)
                ? QStringLiteral("%1-%2").arg(startM.year()).arg(startM.month(), 2, 10, QLatin1Char('0'))
                : QString();
            addHeaderCell(QRectF(x, 0.0, w, tierH), ym, smallBold, tier1Navy);
            dIdx += spanDays;
        }
    }

    // Tier 2 & Tier 3
    static const char* kDayLetters[8] = {"", "M", "T", "W", "T", "F", "S", "S"};
    if (m_ganttScale == GanttScaleMode::Day || m_ganttScale == GanttScaleMode::Week) {
        // Tier 2: ISO week numbers (46, 47, 48, ...) in classic beveled header cells
        int dIdx = 0;
        while (dIdx < totalDays) {
            const QDate startW = minDate.addDays(dIdx);
            const int wk = startW.weekNumber();
            int wy = 0;
            startW.weekNumber(&wy);
            int spanDays = 1;
            while (dIdx + spanDays < totalDays) {
                const QDate nxt = minDate.addDays(dIdx + spanDays);
                int ny = 0;
                if (nxt.weekNumber(&ny) != wk || ny != wy) break;
                ++spanDays;
            }
            const double x = dIdx * dayW;
            const double w = spanDays * dayW;
            const QString wkStr = (w >= 18.0) ? QString::number(wk) : QString();
            addHeaderCell(QRectF(x, tierH, w, tierH), wkStr, smallFont, tier2Text);
            dIdx += spanDays;
        }

        // Tier 3: Day initials (M T W T F S S) in beveled day cells
        const QFont& dayFnt = (m_ganttScale == GanttScaleMode::Day) ? smallFont : tinyFont;
        for (int d = 0; d < totalDays; ++d) {
            const QDate cur = minDate.addDays(d);
            const double x = d * dayW;
            const int dow = cur.dayOfWeek();
            const QColor dayCol = (dow == 6) ? satTxt : (dow == 7 ? sunTxt : weekdayTxt);
            addHeaderCell(QRectF(x, tierH * 2.0, dayW, tierH),
                          QString::fromLatin1(kDayLetters[dow]), dayFnt, dayCol);
        }
    } else if (m_ganttScale == GanttScaleMode::Month) {
        // Tier 2: ISO week numbers (46, 47, 48, ...), Tier 3: week-start day numbers
        int dIdx = 0;
        while (dIdx < totalDays) {
            const QDate startW = minDate.addDays(dIdx);
            const int wk = startW.weekNumber();
            int wy = 0;
            startW.weekNumber(&wy);
            int spanDays = 1;
            while (dIdx + spanDays < totalDays) {
                const QDate nxt = minDate.addDays(dIdx + spanDays);
                int ny = 0;
                if (nxt.weekNumber(&ny) != wk || ny != wy) break;
                ++spanDays;
            }
            const double x = dIdx * dayW;
            const double w = spanDays * dayW;
            addHeaderCell(QRectF(x, tierH, w, tierH),
                          w >= 18.0 ? QString::number(wk) : QString(), smallFont, tier2Text);
            addHeaderCell(QRectF(x, tierH * 2.0, w, tierH),
                          w >= 18.0 ? QString::number(startW.day()) : QString(), tinyFont, weekdayTxt);
            dIdx += spanDays;
        }
    } else { // Quarter
        // Tier 2: Month abbreviations (Oct, Nov, Dec), Tier 3: ISO week numbers
        int dIdx = 0;
        while (dIdx < totalDays) {
            const QDate startM = minDate.addDays(dIdx);
            int spanDays = 1;
            while (dIdx + spanDays < totalDays) {
                const QDate nxt = minDate.addDays(dIdx + spanDays);
                if (nxt.year() != startM.year() || nxt.month() != startM.month()) break;
                ++spanDays;
            }
            const double x = dIdx * dayW;
            const double w = spanDays * dayW;
            addHeaderCell(QRectF(x, tierH, w, tierH),
                          w >= 26.0 ? QLocale::c().toString(startM, QStringLiteral("MMM")) : QString(),
                          tinyFont, tier2Text);
            dIdx += spanDays;
        }

        dIdx = 0;
        while (dIdx < totalDays) {
            const QDate startW = minDate.addDays(dIdx);
            const int wk = startW.weekNumber();
            int wy = 0;
            startW.weekNumber(&wy);
            int spanDays = 1;
            while (dIdx + spanDays < totalDays) {
                const QDate nxt = minDate.addDays(dIdx + spanDays);
                int ny = 0;
                if (nxt.weekNumber(&ny) != wk || ny != wy) break;
                ++spanDays;
            }
            const double x = dIdx * dayW;
            const double w = spanDays * dayW;
            addHeaderCell(QRectF(x, tierH * 2.0, w, tierH),
                          w >= 16.0 ? QString::number(wk) : QString(), tinyFont, weekdayTxt);
            dIdx += spanDays;
        }
    }

    // Trailing header cap to fill sceneW cleanly past totalDays
    const double timelineEndX = totalDays * dayW;
    if (sceneW > timelineEndX + 1.0) {
        const double tailW = sceneW - timelineEndX;
        addHeaderCell(QRectF(timelineEndX, 0.0, tailW, tierH), QString(), smallFont, tier1Navy);
        addHeaderCell(QRectF(timelineEndX, tierH, tailW, tierH), QString(), smallFont, tier2Text);
        addHeaderCell(QRectF(timelineEndX, tierH * 2.0, tailW, tierH), QString(), tinyFont, weekdayTxt);
    }

    QList<GanttMinimapBand> minimapBands;
    QList<GanttMinimapBar> minimapBars;
    for (const auto& sp : m_sprints) {
        const QDate s = QDate::fromString(sp.startDate, Qt::ISODate);
        const QDate e = QDate::fromString(sp.endDate, Qt::ISODate);
        if (s.isValid() && e.isValid() && e >= s) {
            minimapBands.append({minDate.daysTo(s) * dayW, (minDate.daysTo(e) + 1) * dayW});
        }
    }

    // 4. TODAY Marker header (triangle + framed label); vertical line is drawn in step 6 so it
    //    can render dotted wherever the progress line detaches from TODAY.
    const double todayX = minDate.daysTo(today) * dayW + dayW * 0.5;
    const QColor todayCrimson(0xB9, 0x1C, 0x1C);
    if (showToday) {
        QPolygonF tri;
        tri << QPointF(todayX - 5.0, headerH)
            << QPointF(todayX + 5.0, headerH)
            << QPointF(todayX, headerH + 6.0);
        auto* triItem = m_ganttScene->addPolygon(tri, QPen(QColor(0x8E, 0x13, 0x13), 1.0),
                                                 QBrush(todayCrimson));
        triItem->setZValue(21.0);

        const QString todayText = QStringLiteral("TODAY (%1)").arg(today.toString(Qt::ISODate));
        const QFontMetrics todayFm(tinyBold);
        const double badgeW = todayFm.horizontalAdvance(todayText) + 10.0;
        const double badgeH = 14.0;
        const QColor badgeBg = dark ? QColor(0x2B, 0x1B, 0x1B) : QColor(0xFF, 0xFD, 0xF5);
        const QColor badgeFg = dark ? QColor(0xFC, 0xA5, 0xA5) : QColor(0x99, 0x1B, 0x1B);
        m_ganttScene->addItem(new GanttTodayBadgeItem(
            QRectF(todayX + 7.0, headerH + 2.0, badgeW, badgeH),
            todayText, tinyBold, badgeBg, todayCrimson, badgeFg));
    }

    auto onSelect = [this](const QString& id) { emit artifactSelected(id); };
    auto onOpen   = [this](const QString& id) { emit requestOpenArtifactEditor(id); };

    // 5. Render Classic Precision Bars/Diamonds for Visible Rows
    QMap<QString, QPointF> barEndPoint;
    QMap<QString, QPointF> barStartPoint;
    QList<QPointF> progressPoints;
    progressPoints.append(QPointF(todayX, headerH));

    auto isDoneStatus = [](const QString& status, int pct) {
        return pct >= 100
            || status.compare(QLatin1String("Done"), Qt::CaseInsensitive) == 0
            || status.compare(QLatin1String("Closed"), Qt::CaseInsensitive) == 0
            || status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0
            || status.compare(QLatin1String("Rejected"), Qt::CaseInsensitive) == 0;
    };

    auto addRowLabel = [&](const QString& text, double lx, double rowTop, const QColor& col) {
        auto* lbl = m_ganttScene->addSimpleText(text, smallFont);
        lbl->setBrush(col);
        const double ly = rowTop + (rowH - lbl->boundingRect().height()) * 0.5;
        lbl->setPos(lx, ly);
        lbl->setZValue(8.0);
    };

    for (int row = 0; row < totalRows; ++row) {
        QTreeWidgetItem* tItem = visibleItems[row];
        const int kind = tItem->data(0, kRoleRowKind).toInt();
        const int srcIdx = tItem->data(0, kRoleSourceIndex).toInt();
        const double y = headerH + row * rowH;
        const double cy = y + rowH * 0.5;

        if (kind == RowProjectHeader) {
            progressPoints.append(QPointF(todayX, cy));
        } else if (kind == RowSprintGroup && srcIdx >= 0 && srcIdx < static_cast<int>(m_sprints.size())) {
            const Sprint& sp = m_sprints[srcIdx];
            int cnt = 0;
            int sumPct = 0;
            for (const auto& w : m_items) {
                if (w.projectPath == sp.projectPath && (w.sprint == sp.name || w.sprint == sp.id)) {
                    sumPct += std::clamp(w.percentComplete, 0, 100);
                    ++cnt;
                }
            }
            const int spPct = (cnt > 0) ? qRound(static_cast<double>(sumPct) / cnt)
                                        : (sp.status == QLatin1String("Closed") ? 100 : 0);

            const QDate s = QDate::fromString(sp.startDate, Qt::ISODate);
            const QDate e = QDate::fromString(sp.endDate, Qt::ISODate);
            if (s.isValid() && e.isValid() && e >= s) {
                const double x1 = minDate.daysTo(s) * dayW;
                const double x2 = std::max(x1 + 10.0, (minDate.daysTo(e) + 1) * dayW);
                const double progX = x1 + (x2 - x1) * (spPct / 100.0);

                auto* spBar = new ClickableGanttSummaryBar(
                    x1, x2, cy, spPct, false, dark, sp.id, onSelect, onOpen);
                spBar->setToolTip(tr("Sprint %1 (%2 → %3) — %4%")
                                      .arg(sp.name, sp.startDate, sp.endDate)
                                      .arg(spPct));
                m_ganttScene->addItem(spBar);

                if (showLabels) {
                    addRowLabel(QStringLiteral("%1 %2%").arg(sp.name).arg(spPct),
                                x2 + 7.0, y, labelTextCol);
                }

                minimapBars.append({x1, x2, row, QColor(0x2B, 0x30, 0x3A), false});

                const bool spDone = (spPct >= 100 || sp.status == QLatin1String("Closed"));
                if (!spDone && (x1 <= todayX || spPct > 0)) {
                    progressPoints.append(QPointF(progX, cy));
                } else {
                    progressPoints.append(QPointF(todayX, cy));
                }
            } else {
                progressPoints.append(QPointF(todayX, cy));
            }
        } else if (kind == RowMilestone && srcIdx >= 0 && srcIdx < static_cast<int>(m_milestones.size())) {
            const Milestone& ms = m_milestones[srcIdx];
            const QDate d = QDate::fromString(ms.targetDate, Qt::ISODate);
            if (d.isValid()) {
                const double x = minDate.daysTo(d) * dayW + dayW * 0.5;
                auto* dm = new ClickableGanttDiamond(x, cy, 6.0, ms.id, onSelect, onOpen);
                dm->setToolTip(tr("Milestone %1 — %2\nTarget Date: %3 | Status: %4")
                                   .arg(ms.id, ms.title, ms.targetDate, ms.status));
                m_ganttScene->addItem(dm);
                minimapBars.append({x, x, row, QColor(0x1D, 0x3A, 0x8A), true});

                if (showLabels) {
                    addRowLabel(QStringLiteral("%1 — %2").arg(ms.id, ms.title),
                                x + 9.0, y, labelTextCol);
                }
                barStartPoint.insert(ms.id, QPointF(x - 6.0, cy));
                barEndPoint.insert(ms.id, QPointF(x + 6.0, cy));
            }
            progressPoints.append(QPointF(todayX, cy));
        } else if (kind == RowWorkItem && srcIdx >= 0 && srcIdx < static_cast<int>(m_items.size())) {
            const WorkItem& w = m_items[srcIdx];

            QDate s = QDate::fromString(w.startDate, Qt::ISODate);
            QDate e = QDate::fromString(w.dueDate, Qt::ISODate);
            if (!s.isValid() && e.isValid()) s = e.addDays(-5);
            if (s.isValid() && !e.isValid()) e = s.addDays(5);
            if (!s.isValid() && !e.isValid()) {
                s = today;
                e = s.addDays(6);
            }
            if (e < s) e = s.addDays(1);

            const int pct = std::clamp(w.percentComplete, 0, 100);
            const bool done = isDoneStatus(w.status, pct);
            const bool isBlocked = (w.status.compare(QLatin1String("Blocked"), Qt::CaseInsensitive) == 0);
            const QString tip = tItem->toolTip(0);

            const double x1 = minDate.daysTo(s) * dayW;
            const double x2 = std::max(x1 + std::max(6.0, dayW), (minDate.daysTo(e) + 1) * dayW);
            const double wPx = x2 - x1;
            const double progX = x1 + wPx * (pct / 100.0);

            const double barH = std::clamp(rowH - 10.0, 10.0, 16.0);
            const double barY = cy - barH * 0.5;
            auto* taskBar = new ClickableGanttBar(
                QRectF(x1, barY, wPx, barH), pct, isBlocked, dark, w.id, onSelect, onOpen);
            taskBar->setToolTip(tip);
            m_ganttScene->addItem(taskBar);

            const QColor miniCol = (isBlocked && pct < 100)
                                       ? QColor(0xB4, 0x23, 0x23)
                                       : (pct > 0 ? QColor(0x27, 0x9D, 0x55) : QColor(0xB2, 0xB2, 0xB2));
            minimapBars.append({x1, x2, row, miniCol, false});

            if (showLabels) {
                const QString statusTxt = QStringLiteral("%1 %2%").arg(w.status).arg(pct);
                const QColor lblCol = isBlocked
                    ? (dark ? QColor(0xFC, 0xA5, 0xA5) : QColor(0x99, 0x1B, 0x1B))
                    : labelTextCol;
                addRowLabel(statusTxt, x2 + 6.0, y, lblCol);
            }

            if (done) {
                progressPoints.append(QPointF(todayX, cy));
            } else if (x1 <= todayX || pct > 0) {
                progressPoints.append(QPointF(progX, cy));
            } else {
                progressPoints.append(QPointF(todayX, cy));
            }

            barStartPoint.insert(w.id, QPointF(x1, cy));
            barEndPoint.insert(w.id, QPointF(x2, cy));
        } else {
            progressPoints.append(QPointF(todayX, cy));
        }
    }

    // 6. Vertical TODAY line (dotted where progress line detaches, solid elsewhere)
    //    + Solid Opaque Crimson Zig-Zag Progress Line matching TODAY color
    if (showToday) {
        const QPen solidTodayPen(todayCrimson, 1.5, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
        const QPen dottedTodayPen(todayCrimson, 1.5, Qt::DotLine, Qt::FlatCap, Qt::MiterJoin);

        if (showProgressLine && totalRows > 0) {
            progressPoints.append(QPointF(todayX, headerH + totalRows * rowH));

            QPainterPath detachedProgPath;
            for (int i = 1; i < static_cast<int>(progressPoints.size()); ++i) {
                const QPointF& p0 = progressPoints[i - 1];
                const QPointF& p1 = progressPoints[i];
                const bool detached = (std::abs(p0.x() - todayX) > 0.5 || std::abs(p1.x() - todayX) > 0.5);

                auto* seg = m_ganttScene->addLine(todayX, p0.y(), todayX, p1.y(),
                                                  detached ? dottedTodayPen : solidTodayPen);
                seg->setZValue(20.0);

                if (detached) {
                    detachedProgPath.moveTo(p0);
                    detachedProgPath.lineTo(p1);
                }
            }

            const double lastY = progressPoints.last().y();
            if (sceneH > lastY + 0.5) {
                auto* tail = m_ganttScene->addLine(todayX, lastY, todayX, sceneH, solidTodayPen);
                tail->setZValue(20.0);
            }

            if (!detachedProgPath.isEmpty()) {
                auto* progItem = m_ganttScene->addPath(detachedProgPath, solidTodayPen);
                progItem->setZValue(20.5);
            }
        } else {
            auto* todayLine = m_ganttScene->addLine(todayX, headerH, todayX, sceneH, solidTodayPen);
            todayLine->setZValue(20.0);
        }
    }

    // 7. Blocking Dependency Arrows (orthogonal stepped lines: #3A4A7A normal, #B02A2A critical/blocked)
    if (showDeps && m_ws && m_ws->isOpen()) {
        QMap<QString, bool> criticalOrBlockedById;
        for (const auto& w : m_items) {
            const int pct = std::clamp(w.percentComplete, 0, 100);
            const bool done = isDoneStatus(w.status, pct);
            const QDate due = QDate::fromString(w.dueDate, Qt::ISODate);
            const bool overdue = (!done && due.isValid() && due < today);
            const bool isCrit = (w.status.compare(QLatin1String("Blocked"), Qt::CaseInsensitive) == 0)
                || w.priority.startsWith(QLatin1String("P1"))
                || overdue;
            criticalOrBlockedById.insert(w.id, isCrit);
        }

        const QColor normalDepCol = dark ? QColor(0x7A, 0x96, 0xD6) : QColor(0x3A, 0x4A, 0x7A);
        const QColor critDepCol   = dark ? QColor(0xE0, 0x52, 0x52) : QColor(0xB0, 0x2A, 0x2A);

        for (const auto& w : m_items) {
            if (!barEndPoint.contains(w.id)) continue;
            for (const auto& l : m_ws->index().outgoingLinks(w.id)) {
                if (l.relation == QLatin1String("blocks") && barStartPoint.contains(l.targetId)) {
                    const bool isCritDep = criticalOrBlockedById.value(w.id, false)
                        || criticalOrBlockedById.value(l.targetId, false);
                    const QColor depCol = isCritDep ? critDepCol : normalDepCol;
                    const QPen depPen(depCol, 1.2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);

                    const QPointF p1 = barEndPoint[w.id];
                    const QPointF p2 = barStartPoint[l.targetId];
                    const double midX = p1.x() + 8.0;
                    QPainterPath path;
                    path.moveTo(p1);
                    if (p2.x() >= midX + 6.0) {
                        path.lineTo(midX, p1.y());
                        path.lineTo(midX, p2.y());
                        path.lineTo(p2.x() - 5.0, p2.y());
                    } else {
                        const double midY = (p1.y() + p2.y()) * 0.5;
                        path.lineTo(midX, p1.y());
                        path.lineTo(midX, midY);
                        path.lineTo(p2.x() - 10.0, midY);
                        path.lineTo(p2.x() - 10.0, p2.y());
                        path.lineTo(p2.x() - 5.0, p2.y());
                    }
                    auto* depItem = m_ganttScene->addPath(path, depPen);
                    depItem->setZValue(18.0);

                    QPolygonF head;
                    head << p2
                         << QPointF(p2.x() - 6.0, p2.y() - 3.5)
                         << QPointF(p2.x() - 6.0, p2.y() + 3.5);
                    auto* headItem = m_ganttScene->addPolygon(head, QPen(depCol, 1.0), QBrush(depCol));
                    headItem->setZValue(18.0);
                }
            }
        }
    }

    m_ganttScene->setSceneRect(0, 0, sceneW, sceneH);
    if (m_ganttView && m_ganttView->horizontalScrollBar() && prevHScroll > 0) {
        QScrollBar* hbar = m_ganttView->horizontalScrollBar();
        hbar->setValue(std::clamp(prevHScroll, hbar->minimum(), hbar->maximum()));
    }
    if (m_ganttMinimap) {
        m_ganttMinimap->setTimelineData(sceneW, totalRows, todayX, minimapBands, minimapBars);
    }
}

void ScheduleView::setCalendarAnchorDate(const QDate& date) {
    if (!date.isValid()) return;
    const bool dateChanged = (m_calAnchorDate != date);
    m_calAnchorDate = date;

    if (m_calendar && m_calendar->selectedDate() != date) {
        const QSignalBlocker blocker(m_calendar);
        m_calendar->setSelectedDate(date);
    }
    if (m_calGrid) {
        m_calGrid->setAnchorDate(date);
    }
    updateCalendarHeaderLabel();
    if (dateChanged || m_agendaList->count() == 0) {
        populateAgendaForDate(date);
    }
}

void ScheduleView::stepCalendarPeriod(int direction) {
    QDate next = m_calAnchorDate;
    switch (m_calViewMode) {
    case CalendarViewMode::Day:
        next = m_calAnchorDate.addDays(direction);
        break;
    case CalendarViewMode::WorkWeek:
    case CalendarViewMode::Week:
        next = m_calAnchorDate.addDays(direction * 7);
        break;
    case CalendarViewMode::Month:
    case CalendarViewMode::List:
        next = m_calAnchorDate.addMonths(direction);
        break;
    }
    setCalendarAnchorDate(next);
}

void ScheduleView::updateCalendarHeaderLabel() {
    if (!m_calRangeLabel) return;
    const QLocale loc = QLocale::c();
    switch (m_calViewMode) {
    case CalendarViewMode::Month:
        m_calRangeLabel->setText(loc.toString(m_calAnchorDate, QStringLiteral("MMMM yyyy")));
        break;
    case CalendarViewMode::List:
        m_calRangeLabel->setText(tr("All Scheduled Items (%1)")
                                     .arg(m_calListTable ? m_calListTable->rowCount() : 0));
        break;
    case CalendarViewMode::Week:
    case CalendarViewMode::WorkWeek: {
        const QDate ws = m_calAnchorDate.addDays(-(m_calAnchorDate.dayOfWeek() - 1));
        const int span = (m_calViewMode == CalendarViewMode::WorkWeek) ? 4 : 6;
        const QDate we = ws.addDays(span);
        if (ws.year() == we.year()) {
            m_calRangeLabel->setText(QStringLiteral("%1 – %2 %3")
                                         .arg(loc.toString(ws, QStringLiteral("d MMM")),
                                              loc.toString(we, QStringLiteral("d MMM")))
                                         .arg(we.year()));
        } else {
            m_calRangeLabel->setText(QStringLiteral("%1 – %2")
                                         .arg(loc.toString(ws, QStringLiteral("d MMM yyyy")),
                                              loc.toString(we, QStringLiteral("d MMM yyyy"))));
        }
        break;
    }
    case CalendarViewMode::Day:
        m_calRangeLabel->setText(loc.toString(m_calAnchorDate, QStringLiteral("d MMM yyyy")));
        break;
    }
}

void ScheduleView::rebuildCalendar() {
    QList<CalendarEvent> events;

    const bool includeMs = (m_calCategory == CalendarCategory::All || m_calCategory == CalendarCategory::Milestones);
    const bool includeWi = (m_calCategory == CalendarCategory::All || m_calCategory == CalendarCategory::WorkItems);
    const bool includeSp = (m_calCategory == CalendarCategory::All || m_calCategory == CalendarCategory::Sprints);

    const QPalette calPal = palette();
    const QPalette calListPal = m_calListTable ? m_calListTable->palette() : calPal;
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws ? m_ws->collectLinkTagSummary() : LinkTagSummary{};
    const auto applyCalendarTone = [&](CalendarEvent& ev, SemanticTone tone) {
        const SemanticStyle st = semanticStyle(tone, calPal);
        ev.bgColor       = st.bg;
        ev.bgBottomColor = st.bg;
        ev.bevelLight    = st.bevelLight;
        ev.bevelDark     = st.bevelDark;
        ev.borderColor   = st.bevelDark;
        ev.textColor     = st.fg;
    };

    if (includeMs) {
        const QDate today = QDate::currentDate();
        for (const auto& ms : m_milestones) {
            const QDate d = QDate::fromString(ms.targetDate, Qt::ISODate);
            if (!d.isValid()) continue;
            CalendarEvent ev;
            ev.date = d;
            ev.artifactId = ms.id;
            ev.displayId = ms.id;
            ev.title = ms.title;
            ev.category = tr("Milestone");
            ev.icon = IconProvider::lifecycle();
            ev.status = ms.status;
            ev.owner = ms.owner;
            ev.overdue = (ms.status.compare(QLatin1String("Completed"), Qt::CaseInsensitive) != 0 && d < today);
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(
                    AutoTagEngine::evaluateMilestone(ms, tagCfg, today), calListPal)) {
                ev.autoTagTextColor = *tagColor;
            }
            QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, ms.id);
            if (tip.isEmpty()) {
                tip = tr("<b>Milestone %1</b> — %2<br>Target Date: %3 | Status: %4")
                          .arg(ms.id, ms.title, ms.targetDate, ms.status);
            }
            ev.tooltipHtml = tip;
            ev.visualKind = EventVisualKind::Milestone;
            applyCalendarTone(ev, SemanticTone::SteelBlue);
            ev.sortOrder = 0;
            events.append(ev);
        }
    }

    if (includeSp) {
        for (const auto& sp : m_sprints) {
            const QDate s = QDate::fromString(sp.startDate, Qt::ISODate);
            const QDate e = QDate::fromString(sp.endDate, Qt::ISODate);
            auto makeSprintEv = [&](const QDate& d, const QString& kindLabel) {
                CalendarEvent ev;
                ev.date = d;
                ev.displayId = kindLabel;
                ev.title = QStringLiteral("%1: %2").arg(kindLabel, sp.name);
                ev.category = kindLabel;
                ev.icon = IconProvider::sprint();
                ev.status = sp.status;
                ev.tooltipHtml = tr("<b>%1: %2</b><br>%3 → %4 | Status: %5")
                                     .arg(kindLabel, sp.name, sp.startDate, sp.endDate, sp.status);
                ev.visualKind = EventVisualKind::Sprint;
                applyCalendarTone(ev, SemanticTone::Yellow);
                ev.sortOrder = 1;
                events.append(ev);
            };
            if (s.isValid()) makeSprintEv(s, tr("Sprint Start"));
            if (e.isValid() && e != s) makeSprintEv(e, tr("Sprint End"));
        }
    }

    if (includeWi) {
        const QDate today = QDate::currentDate();
        for (const auto& w : m_filteredItems) {
            QDate d = QDate::fromString(w.dueDate, Qt::ISODate);
            if (!d.isValid()) d = QDate::fromString(w.startDate, Qt::ISODate);
            if (!d.isValid()) continue;

            const int pct = std::clamp(w.percentComplete, 0, 100);
            const bool done = pct >= 100
                || w.status.compare(QLatin1String("Done"), Qt::CaseInsensitive) == 0
                || w.status.compare(QLatin1String("Closed"), Qt::CaseInsensitive) == 0
                || w.status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0
                || w.status.compare(QLatin1String("Rejected"), Qt::CaseInsensitive) == 0
                || w.status.compare(QLatin1String("Resolved"), Qt::CaseInsensitive) == 0;
            const QDate due = QDate::fromString(w.dueDate, Qt::ISODate);
            const bool overdue = (!done && due.isValid() && due < today);
            const bool isBlocked = (w.status.compare(QLatin1String("Blocked"), Qt::CaseInsensitive) == 0);
            const bool isCriticalTask = w.priority.startsWith(QLatin1String("P1"))
                || w.workItemType == QLatin1String("Defect")
                || w.workItemType == QLatin1String("Bug")
                || isBlocked
                || overdue;

            CalendarEvent ev;
            ev.date = d;
            ev.artifactId = w.id;
            ev.displayId = w.id;
            ev.title = w.summary;
            ev.category = workItemTypeDisplayName(w.workItemType);
            ev.icon = IconProvider::workItemType(w.workItemType);
            ev.status = w.status;
            ev.owner = w.owner;
            ev.overdue = overdue;
            const auto wiAutoTags = AutoTagEngine::evaluateWorkItem(
                w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id), today);
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(wiAutoTags, calListPal)) {
                ev.autoTagTextColor = *tagColor;
            }
            QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id);
            if (tip.isEmpty()) {
                tip = tr("<b>[%1] %2</b> — %3<br>Due: %4 | Status: %5")
                          .arg(ev.category, w.id, w.summary, d.toString(Qt::ISODate), w.status);
            }
            ev.tooltipHtml = tip;

            if (isCriticalTask) {
                ev.visualKind = EventVisualKind::CriticalTask;
                applyCalendarTone(ev, SemanticTone::Crimson);
            } else if (done) {
                ev.visualKind = EventVisualKind::StandardTask;
                applyCalendarTone(ev, SemanticTone::MintGreen);
            } else {
                ev.visualKind = EventVisualKind::StandardTask;
                applyCalendarTone(ev, SemanticTone::Amber);
            }
            ev.sortOrder = 2;
            events.append(ev);
        }
    }

    std::sort(events.begin(), events.end(), [](const CalendarEvent& a, const CalendarEvent& b) {
        if (a.date != b.date) return a.date < b.date;
        if (a.sortOrder != b.sortOrder) return a.sortOrder < b.sortOrder;
        return a.displayId < b.displayId;
    });

    // Bold font on mini-calendar dates that have events
    m_calendar->setDateTextFormat(QDate(), QTextCharFormat());
    QTextCharFormat boldFmt;
    boldFmt.setFontWeight(QFont::Bold);
    QSet<QDate> markedDates;
    for (const auto& ev : events) {
        if (ev.date.isValid() && !markedDates.contains(ev.date)) {
            markedDates.insert(ev.date);
            m_calendar->setDateTextFormat(ev.date, boldFmt);
        }
    }

    if (m_calGrid) {
        m_calGrid->setEvents(events);
        m_calGrid->setAnchorDate(m_calAnchorDate);
    }

    // Populate List mode QTableWidget
    if (m_calListTable) {
        const bool wasSorting = m_calListTable->isSortingEnabled();
        m_calListTable->setSortingEnabled(false);
        m_calListTable->setRowCount(0);
        m_calListTable->setAlternatingRowColors(AppSettings::alternatingRowColors());
        const int rowH = AppSettings::tableRowHeight();
        m_calListTable->verticalHeader()->setDefaultSectionSize(rowH);

        const bool highlightAutoTags = AppSettings::highlightAutoTagText();
        const bool showTitleIcons = AppSettings::showTitleIcons();

        for (const auto& ev : events) {
            const int r = m_calListTable->rowCount();
            m_calListTable->insertRow(r);

            auto* dateIt = new QTableWidgetItem(ev.date.toString(Qt::ISODate));
            dateIt->setData(kRoleItemId, ev.artifactId);
            dateIt->setData(kRoleEventDate, ev.date);

            auto* catIt = new QTableWidgetItem(ev.icon, ev.category);
            catIt->setBackground(ev.bgColor);
            catIt->setForeground(ev.textColor);

            auto* idIt = new QTableWidgetItem(ev.displayId);
            auto* titleIt = new QTableWidgetItem(ev.title);
            if (showTitleIcons) {
                titleIt->setIcon(ev.icon);
            }
            auto* statusIt = new QTableWidgetItem(ev.status);
            auto* ownerIt = new QTableWidgetItem(ev.owner);

            if (highlightAutoTags && ev.autoTagTextColor.isValid()) {
                const QBrush tagBrush(ev.autoTagTextColor);
                dateIt->setForeground(tagBrush);
                idIt->setForeground(tagBrush);
                titleIt->setForeground(tagBrush);
            }

            const QList<QTableWidgetItem*> cells = {dateIt, catIt, idIt, titleIt, statusIt, ownerIt};
            for (int c = 0; c < cells.size(); ++c) {
                cells[c]->setToolTip(ev.tooltipHtml);
                m_calListTable->setItem(r, c, cells[c]);
            }
        }
        m_calListTable->setSortingEnabled(wasSorting);
        if (wasSorting) {
            m_calListTable->sortByColumn(0, Qt::AscendingOrder);
        }
        applyWrappedColumns(m_calListTable, AppSettings::scheduleCalWrappedColumns(), {});
    }

    updateCalendarHeaderLabel();
    populateAgendaForDate(m_calAnchorDate);
}

void ScheduleView::populateAgendaForDate(const QDate& date) {
    m_agendaTitle->setText(tr("Selected Date: %1").arg(date.toString(Qt::ISODate)));
    m_agendaList->clear();
    m_agendaList->setAlternatingRowColors(AppSettings::alternatingRowColors());

    const QString iso = date.toString(Qt::ISODate);
    const bool includeMs = (m_calCategory == CalendarCategory::All || m_calCategory == CalendarCategory::Milestones);
    const bool includeWi = (m_calCategory == CalendarCategory::All || m_calCategory == CalendarCategory::WorkItems);
    const bool includeSp = (m_calCategory == CalendarCategory::All || m_calCategory == CalendarCategory::Sprints);

    const bool highlightAutoTags = AppSettings::highlightAutoTagText();
    const QDate today = QDate::currentDate();
    const QPalette agendaPal = m_agendaList->palette();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws ? m_ws->collectLinkTagSummary() : LinkTagSummary{};

    auto addEntry = [&](const QIcon& ic, const QString& text, const QString& id,
                        const QString& fallbackTip = {}, const QColor& textColor = QColor()) {
        auto* it = new QListWidgetItem(ic, text, m_agendaList);
        it->setData(kRoleItemId, id);
        if (highlightAutoTags && textColor.isValid()) {
            it->setForeground(QBrush(textColor));
        }
        if (!id.isEmpty()) {
            const QString rich = ArtifactHoverHelper::buildRichHoverHtml(m_ws, id);
            it->setToolTip(rich.isEmpty() ? fallbackTip : rich);
        } else if (!fallbackTip.isEmpty()) {
            it->setToolTip(fallbackTip);
        }
    };

    if (includeMs) {
        for (const auto& ms : m_milestones) {
            if (ms.targetDate == iso) {
                const auto tagColor = TagRenderer::dominantAutoTagTextColor(
                    AutoTagEngine::evaluateMilestone(ms, tagCfg, today), agendaPal);
                addEntry(IconProvider::lifecycle(),
                         tr("[Milestone] %1 — %2 (%3)").arg(ms.id, ms.title, ms.status),
                         ms.id,
                         tr("Milestone %1 — %2").arg(ms.id, ms.title),
                         tagColor.value_or(QColor()));
            }
        }
    }
    if (includeSp) {
        for (const auto& sp : m_sprints) {
            if (sp.startDate == iso) {
                addEntry(IconProvider::sprint(),
                         tr("[Sprint Start] %1 (%2 → %3)").arg(sp.name, sp.startDate, sp.endDate),
                         {},
                         tr("Sprint %1 (%2 → %3)").arg(sp.name, sp.startDate, sp.endDate));
            }
            if (sp.endDate == iso && sp.endDate != sp.startDate) {
                addEntry(IconProvider::sprint(),
                         tr("[Sprint End] %1 (%2 → %3)").arg(sp.name, sp.startDate, sp.endDate),
                         {},
                         tr("Sprint %1 (%2 → %3)").arg(sp.name, sp.startDate, sp.endDate));
            }
        }
    }
    if (includeWi) {
        for (const auto& w : m_filteredItems) {
            QDate d = QDate::fromString(w.dueDate, Qt::ISODate);
            if (!d.isValid()) d = QDate::fromString(w.startDate, Qt::ISODate);
            if (d == date) {
                const auto wiAutoTags = AutoTagEngine::evaluateWorkItem(
                    w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id), today);
                const auto tagColor = TagRenderer::dominantAutoTagTextColor(wiAutoTags, agendaPal);
                addEntry(IconProvider::workItemType(w.workItemType),
                         tr("[%1] %2 — %3 (%4)").arg(workItemTypeDisplayName(w.workItemType), w.id, w.summary, w.status),
                         w.id,
                         {},
                         tagColor.value_or(QColor()));
            }
        }
    }

    if (m_agendaList->count() == 0) {
        auto* emptyIt = new QListWidgetItem(tr("No events scheduled on %1.").arg(iso), m_agendaList);
        emptyIt->setFlags(Qt::NoItemFlags);
    }
}

void ScheduleView::setupMilestonesTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto* btnCreate = new QPushButton(tr("Create"), tab);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(IconProvider::lifecycle(), tr("New Milestone..."), this, [this]() {
        promptMilestoneDialog(nullptr);
    });
    btnCreate->setMenu(createMenu);

    m_msFilterBar = new CustomFilterBar(
        QStringLiteral("milestones"),
        {
            {QStringLiteral("id"),         tr("ID"),          FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("title"),      tr("Title"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),    tr("Project"),     FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("phase"),      tr("Phase"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("gate"),       tr("Gate"),        FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("targetDate"), tr("Target Date"), FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("status"),     tr("Status"),      FilterFieldDef::Kind::Enum,
                {QStringLiteral("Planned"), QStringLiteral("Active"), QStringLiteral("AtRisk"),
                 QStringLiteral("Completed"), QStringLiteral("Missed")}},
            {QStringLiteral("owner"),      tr("Owner"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("progress"),   tr("Progress %"),  FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("items"),      tr("Associated Items"), FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("tags"),       tr("Tags"),        FilterFieldDef::Kind::Text, {}}
        },
        {
            {tr("At Risk / Missed"), true, true,
                {{QStringLiteral("status"), QStringLiteral("in"), QStringLiteral("AtRisk, Missed")}}},
            {tr("Active & Planned"), true, true,
                {{QStringLiteral("status"), QStringLiteral("in"), QStringLiteral("Active, Planned")}}},
            {tr("Completed"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("Completed")}}}
        },
        tab);

    m_msFilterEdit = new QLineEdit(tab);
    m_msFilterEdit->setPlaceholderText(tr("Search..."));

    m_msFilterFieldCombo = new QComboBox(tab);

    m_msIncludeSubsCheck = new QCheckBox(tr("Include Subprojects"), tab);
    m_msIncludeSubsCheck->setChecked(true);

    m_msFlatListCheck = new QCheckBox(tr("Flat List"), tab);
    m_msFlatListCheck->setToolTip(tr("Flatten milestone hierarchy (hide child items for global column sorting)"));
    m_msFlatListCheck->setChecked(AppSettings::milestonesFlatList());

    auto* btnCols = new QPushButton(tr("Columns ▾"), tab);

    auto* msContentLay = new QVBoxLayout();
    msContentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                     kModuleContentMargin, kModuleContentMargin);
    msContentLay->setSpacing(kModuleContentMargin);
    msContentLay->addWidget(m_msFilterBar);

    auto* connTree = new ConnectedTreeWidget(tab);
    m_msTree = connTree;
    m_msTree->setObjectName(QStringLiteral("ScheduleMilestonesTree"));
    m_msTree->setIndentation(16);
    m_msTree->setUniformRowHeights(false);

    m_msExpandBar = createHierarchyExpandBar(
        connTree, 1, QStringLiteral("ScheduleMilestonesExpandLevelBar"), tab);
    m_msExpandBar->setVisible(true);
    m_msExpandBar->setEnabled(true);

    lay->addWidget(buildStandardModuleToolbar(tab, {
        btnCreate,
        m_msFilterBar->viewCombo(),
        m_msFilterBar->toggleButton(),
        nullptr,
        m_msFilterEdit,
        m_msFilterFieldCombo,
        m_msIncludeSubsCheck,
        m_msFlatListCheck,
        btnCols,
        nullptr,
        m_msExpandBar
    }));
    m_msTree->setColumnCount(11);
    m_msTree->setHeaderLabels({
        tr("ID"),
        tr("Title"),
        tr("Project"),
        tr("Phase"),
        tr("Gate"),
        tr("Target Date"),
        tr("Status"),
        tr("Owner"),
        tr("Progress"),
        tr("Type"),
        tr("Tags")
    });
    m_msTree->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, m_msTree));
    m_msTree->setItemDelegateForColumn(10, new TagPillDelegate(m_msTree));
    connTree->setHierarchySettingsKey(QStringLiteral("milestones/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    m_msTree->setSortingEnabled(true);
    m_msTree->header()->setSortIndicatorShown(true);
    m_msTree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    configureInteractiveHeader(m_msTree->header(), 40);
    m_msTree->setContextMenuPolicy(Qt::CustomContextMenu);
    msContentLay->addWidget(m_msTree, 1);
    lay->addLayout(msContentLay, 1);

    m_msColHelper = new ConfigurableColumnsHelper(m_msTree->header(), QStringLiteral("milestones_tree"), {2}, tab);
    syncMsFilterFieldCombo();

    connect(m_msColHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        syncMsFilterFieldCombo();
        rebuildMilestonesTree();
    });
    connect(btnCols, &QPushButton::clicked, this, [this, btnCols]() {
        if (m_msColHelper) m_msColHelper->showColumnsMenuUnder(btnCols);
    });
    connect(m_msIncludeSubsCheck, &QCheckBox::toggled, this, &ScheduleView::refreshMilestones);
    connect(m_msFlatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setMilestonesFlatList(v);
        rebuildMilestonesTree();
    });
    connect(m_msFilterEdit, &QLineEdit::textChanged, this, &ScheduleView::rebuildMilestonesTree);
    connect(m_msFilterFieldCombo, &QComboBox::currentIndexChanged, this, &ScheduleView::rebuildMilestonesTree);
    connect(m_msFilterBar, &CustomFilterBar::filtersChanged, this, &ScheduleView::rebuildMilestonesTree);
    connect(m_msTree, &QTreeWidget::customContextMenuRequested, this, &ScheduleView::showMilestoneContextMenu);

    connect(m_msTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) {
            emit milestoneSelectionChanged(QString());
            return;
        }
        const QString kind = cur->data(0, kRoleMsKind).toString();
        const QString id = cur->data(0, kRoleMsId).toString();
        if (kind == QLatin1String("milestone")) {
            emit milestoneSelectionChanged(id);
        } else {
            const QString parentMsId = cur->data(0, kRoleMsParentId).toString();
            if (!parentMsId.isEmpty()) {
                emit milestoneSelectionChanged(parentMsId);
            }
        }
        if ((kind == QLatin1String("work_item") || kind == QLatin1String("test_plan")) && !id.isEmpty()) {
            emit artifactSelected(id);
        }
    });
    connect(m_msTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString kind = item->data(0, kRoleMsKind).toString();
        const QString id = item->data(0, kRoleMsId).toString();
        if (kind == QLatin1String("milestone")) {
            for (const auto& ms : m_milestones) {
                if (ms.id == id) {
                    promptMilestoneDialog(&ms);
                    break;
                }
            }
        } else if (kind == QLatin1String("work_item") && !id.isEmpty()) {
            emit requestOpenArtifactEditor(id);
        } else if (kind == QLatin1String("test_plan") && !id.isEmpty()) {
            emit navigateToArtifact(id);
        }
    });
}

void ScheduleView::syncMsFilterFieldCombo() {
    if (!m_msFilterFieldCombo || !m_msTree) return;
    QHeaderView* header = m_msTree->header();
    if (!header || !header->model()) return;

    const int prevCol = (m_msFilterFieldCombo->count() > 0) ? m_msFilterFieldCombo->currentData().toInt() : -1;
    const QSignalBlocker blocker(m_msFilterFieldCombo);
    m_msFilterFieldCombo->clear();
    m_msFilterFieldCombo->addItem(tr("All Visible Columns"), -1);
    for (int vis = 0; vis < header->count(); ++vis) {
        const int logicalIdx = header->logicalIndex(vis);
        if (logicalIdx < 0 || header->isSectionHidden(logicalIdx)) continue;
        const QString label = header->model()->headerData(logicalIdx, Qt::Horizontal).toString();
        m_msFilterFieldCombo->addItem(label.isEmpty() ? tr("Column %1").arg(logicalIdx + 1) : label, logicalIdx);
    }
    const int restoreIdx = m_msFilterFieldCombo->findData(prevCol);
    m_msFilterFieldCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
}

void ScheduleView::refreshMilestones() {
    if (!m_ws || !m_ws->isOpen()) return;
    const bool incSubs = m_msIncludeSubsCheck ? m_msIncludeSubsCheck->isChecked() : true;
    m_milestones = m_ws->collectMilestones(m_projectPath, incSubs);
    m_msTestPlans = m_ws->collectTestPlans(m_projectPath, incSubs);
    m_msBaselines = m_ws->repo().loadBaselines(m_projectPath);

    if (m_msFilterBar) {
        QMap<QString, QStringList> suggestions;
        auto& itemSugg = suggestions[QStringLiteral("items")];
        for (const auto& ms : m_milestones) {
            const auto prog = m_ws->index().milestoneProgress(ms.id);
            suggestions[QStringLiteral("id")].append(ms.id);
            suggestions[QStringLiteral("title")].append(ms.title);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(ms.projectPath));
            suggestions[QStringLiteral("phase")].append(ms.phaseId);
            suggestions[QStringLiteral("gate")].append(ms.gateCode);
            suggestions[QStringLiteral("targetDate")].append(ms.targetDate);
            suggestions[QStringLiteral("owner")].append(ms.owner);
            suggestions[QStringLiteral("progress")].append(QString::number(prog.percent()));
        }
        for (const auto& w : m_items) {
            if (!w.milestoneId.isEmpty()) {
                itemSugg.append(w.id);
                itemSugg.append(w.summary);
            }
        }
        for (const auto& tp : m_msTestPlans) {
            if (!tp.milestoneId.isEmpty()) {
                itemSugg.append(tp.id);
                itemSugg.append(tp.title);
            }
        }
        for (const auto& bl : m_msBaselines) {
            if (!bl.milestoneId.isEmpty()) {
                itemSugg.append(bl.id);
                itemSugg.append(bl.name);
            }
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_msFilterBar->setAllFieldSuggestions(suggestions);
    }
    rebuildMilestonesTree();
}

void ScheduleView::rebuildMilestonesTree() {
    if (!m_msTree) return;
    const bool wasSorting = m_msTree->isSortingEnabled();
    m_msTree->setSortingEnabled(false);
    m_msTree->clear();

    if (!m_ws || !m_ws->isOpen()) {
        m_msTree->setSortingEnabled(wasSorting);
        return;
    }

    const QString q = m_msFilterEdit ? m_msFilterEdit->text().trimmed().toLower() : QString();
    const int colIdx = m_msFilterFieldCombo ? m_msFilterFieldCombo->currentData().toInt() : -1;
    const bool flatList = m_msFlatListCheck && m_msFlatListCheck->isChecked();
    const bool useCustomFilter = m_msFilterBar && m_msFilterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    const bool incSubs = m_msIncludeSubsCheck ? m_msIncludeSubsCheck->isChecked() : true;
    const QList<WorkItem> msWorkItems = (m_includeSubsCheck && m_includeSubsCheck->isChecked() == incSubs)
        ? m_items
        : m_ws->collectWorkItems(m_projectPath, incSubs);

    QHash<QString, QList<const WorkItem*>> wiByMs;
    for (const auto& w : msWorkItems) {
        if (!w.milestoneId.isEmpty()) wiByMs[w.milestoneId].append(&w);
    }
    QHash<QString, QList<const TestPlan*>> tpByMs;
    for (const auto& tp : m_msTestPlans) {
        if (!tp.milestoneId.isEmpty()) tpByMs[tp.milestoneId].append(&tp);
    }
    QHash<QString, QList<const Baseline*>> blByMs;
    for (const auto& bl : m_msBaselines) {
        if (!bl.milestoneId.isEmpty()) blByMs[bl.milestoneId].append(&bl);
    }

    m_msTree->setRootIsDecorated(!flatList);
    m_msTree->setUniformRowHeights(flatList);
    if (m_msExpandBar) {
        m_msExpandBar->setVisible(!flatList);
        m_msExpandBar->setEnabled(!flatList);
    }
    const QPalette msPal = m_msTree->palette();
    const QFont msBaseFont = m_msTree->font();
    const bool highlightAutoTags = AppSettings::highlightAutoTagText();
    const bool showTitleIcons = AppSettings::showTitleIcons();

    for (const auto& ms : m_milestones) {
        const auto prog = m_ws->index().milestoneProgress(ms.id);
        const QString projLabel = m_ws->projectDisplayLabel(ms.projectPath);
        const auto& linkedWis = wiByMs.value(ms.id);
        const auto& linkedTps = tpByMs.value(ms.id);
        const auto& linkedBls = blByMs.value(ms.id);

        QString progressText = QStringLiteral("%1% (%2/%3)")
            .arg(prog.percent())
            .arg(prog.completedItems)
            .arg(prog.totalItems);
        const int extraCount = linkedTps.size() + linkedBls.size();
        if (extraCount > 0) {
            progressText += QStringLiteral("  +%1").arg(extraCount);
        }

        QStringList itemTokens;
        for (const auto* w : linkedWis) itemTokens << w->id << w->summary << w->workItemType << w->status << w->owner;
        for (const auto* tp : linkedTps) itemTokens << tp->id << tp->title << tp->owner;
        for (const auto* bl : linkedBls) itemTokens << bl->id << bl->name << bl->phaseId;
        const QString itemsJoined = itemTokens.join(QLatin1Char(' '));

        const QList<TagBadge> msAutoTags = AutoTagEngine::evaluateMilestone(ms, tagCfg);
        const QList<TagBadge> msBadges = AutoTagEngine::mergeTags(ms.tags, msAutoTags);
        const QString msTagsPlain = AutoTagEngine::toPlainText(msBadges);

        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = milestoneColumnText(ms, colIdx, projLabel, progressText, msTagsPlain).toLower().contains(q);
            } else {
                for (int c = 0; c < m_msTree->columnCount(); ++c) {
                    if (m_msTree->isColumnHidden(c)) continue;
                    if (milestoneColumnText(ms, c, projLabel, progressText, msTagsPlain).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
                if (!match && !flatList && itemsJoined.toLower().contains(q)) {
                    match = true;
                }
            }
            if (!match) continue;
        }

        if (useCustomFilter) {
            const bool ok = m_msFilterBar->matches([&](const QString& key) -> QString {
                if (key == QLatin1String("id"))         return ms.id;
                if (key == QLatin1String("title"))      return ms.title;
                if (key == QLatin1String("project"))    return projLabel;
                if (key == QLatin1String("phase"))      return ms.phaseId;
                if (key == QLatin1String("gate"))       return ms.gateCode;
                if (key == QLatin1String("targetDate")) return ms.targetDate;
                if (key == QLatin1String("status"))     return ms.status;
                if (key == QLatin1String("owner"))      return ms.owner;
                if (key == QLatin1String("progress"))   return QString::number(prog.percent());
                if (key == QLatin1String("items"))      return itemsJoined;
                if (key == QLatin1String("tags"))       return AutoTagEngine::toFilterText(msBadges);
                return {};
            });
            if (!ok) continue;
        }

        auto* msNode = new SortableTreeWidgetItem(m_msTree);
        msNode->setData(0, kRoleMsKind, QStringLiteral("milestone"));
        msNode->setData(0, kRoleMsId, ms.id);
        msNode->setText(0, ms.id);
        msNode->setText(1, ms.title);
        if (showTitleIcons) {
            msNode->setIcon(1, IconProvider::lifecycle());
        }
        msNode->setText(2, projLabel);
        msNode->setText(3, ms.phaseId);
        msNode->setText(4, ms.gateCode);
        msNode->setText(5, ms.targetDate);
        msNode->setText(6, ms.status);
        msNode->setText(7, ms.owner);
        msNode->setText(8, progressText);
        msNode->setData(8, kSortKeyRole, prog.percent());
        msNode->setText(9, tr("Milestone"));
        msNode->setIcon(9, IconProvider::lifecycle());
        TagPillDelegate::setBadges(msNode, 10, msBadges);

        if (!flatList) {
            applyHierarchyRowStyle(msNode, m_msTree->columnCount(), 0, msPal, msBaseFont, true);
        }
        if (highlightAutoTags) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(msBadges, msPal)) {
                const QBrush tagBrush(*tagColor);
                msNode->setForeground(0, tagBrush);
                msNode->setForeground(1, tagBrush);
                msNode->setForeground(5, tagBrush);
            }
        }
        if (!ms.description.trimmed().isEmpty()) {
            msNode->setToolTip(1, ms.description.trimmed());
        }
        if (prog.totalItems > 0 && prog.percent() == 100) {
            msNode->setBackground(8, QColor(200, 230, 201));
            msNode->setForeground(8, Qt::black);
        }

        if (!flatList) {
            for (const auto* w : linkedWis) {
                auto* ch = new SortableTreeWidgetItem(msNode);
                ch->setData(0, kRoleMsKind, QStringLiteral("work_item"));
                ch->setData(0, kRoleMsId, w->id);
                ch->setData(0, kRoleMsParentId, ms.id);
                ch->setText(0, w->id);
                ch->setText(1, w->summary);
                if (showTitleIcons) {
                    ch->setIcon(1, IconProvider::workItemType(w->workItemType));
                }
                ch->setText(2, m_ws->projectDisplayLabel(w->projectPath));
                ch->setText(3, QString());
                ch->setText(4, w->priority);
                ch->setText(5, w->dueDate);
                ch->setText(6, w->status);
                ch->setText(7, w->owner);
                const bool done = (w->status == QLatin1String("Resolved") ||
                                   w->status == QLatin1String("Verified") ||
                                   w->status == QLatin1String("Closed"));
                ch->setText(8, done ? tr("Done") : tr("Open"));
                ch->setData(8, kSortKeyRole, done ? 100 : 0);
                ch->setText(9, workItemTypeDisplayName(w->workItemType));
                ch->setIcon(9, IconProvider::workItemType(w->workItemType));
                const auto wAutoTags = AutoTagEngine::evaluateWorkItem(
                    *w, tagCfg, linkSummary.linkedIds.contains(w->id), linkSummary.suspectIds.contains(w->id));
                const QList<TagBadge> wBadges = AutoTagEngine::mergeTags(w->tags, wAutoTags);
                TagPillDelegate::setBadges(ch, 10, wBadges);
                const QString hover = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w->id);
                ch->setToolTip(0, hover);
                ch->setToolTip(1, hover);
                if (highlightAutoTags) {
                    if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(wBadges, msPal)) {
                        const QBrush tagBrush(*tagColor);
                        ch->setForeground(0, tagBrush);
                        ch->setForeground(1, tagBrush);
                        ch->setForeground(5, tagBrush);
                    }
                }
            }

            for (const auto* tp : linkedTps) {
                auto* ch = new SortableTreeWidgetItem(msNode);
                ch->setData(0, kRoleMsKind, QStringLiteral("test_plan"));
                ch->setData(0, kRoleMsId, tp->id);
                ch->setData(0, kRoleMsParentId, ms.id);
                ch->setText(0, tp->id);
                ch->setText(1, tp->title);
                if (showTitleIcons) {
                    ch->setIcon(1, IconProvider::testPlan());
                }
                ch->setText(2, m_ws->projectDisplayLabel(tp->projectPath));
                ch->setText(3, QString());
                ch->setText(4, tr("%1 build(s)").arg(tp->buildIds.size()));
                ch->setText(5, tp->updatedAt.left(10));
                ch->setText(6, QStringLiteral("v%1").arg(tp->version));
                ch->setText(7, tp->owner);
                ch->setText(8, tr("%1 case(s)").arg(tp->testCaseIds.size()));
                ch->setData(8, kSortKeyRole, static_cast<int>(tp->testCaseIds.size()));
                ch->setText(9, tr("Test Plan"));
                ch->setIcon(9, IconProvider::testPlan());
            }

            for (const auto* bl : linkedBls) {
                auto* ch = new SortableTreeWidgetItem(msNode);
                ch->setData(0, kRoleMsKind, QStringLiteral("baseline"));
                ch->setData(0, kRoleMsId, bl->id);
                ch->setData(0, kRoleMsParentId, ms.id);
                ch->setText(0, bl->id);
                ch->setText(1, bl->name);
                if (showTitleIcons) {
                    ch->setIcon(1, IconProvider::artifactType(ArtifactType::Baseline));
                }
                ch->setText(2, projLabel);
                ch->setText(3, bl->phaseId);
                ch->setText(4, QString());
                ch->setText(5, bl->createdAt.left(10));
                ch->setText(6, tr("Frozen"));
                ch->setText(7, bl->createdBy);
                ch->setText(8, tr("%1 item(s)").arg(bl->entries.size()));
                ch->setData(8, kSortKeyRole, static_cast<int>(bl->entries.size()));
                ch->setText(9, tr("Baseline"));
                ch->setIcon(9, IconProvider::artifactType(ArtifactType::Baseline));
            }
        }
    }

    if (!flatList) m_msTree->expandAll();
    m_msTree->setSortingEnabled(wasSorting);

    if (m_msColHelper && m_msColHelper->hasSavedWidths()) {
        m_msColHelper->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTreeColumns(m_msTree, 1, 240);
        };
        if (m_msColHelper) m_msColHelper->runWithoutSaving(doFit);
        else doFit();
    }
}

void ScheduleView::showMilestoneContextMenu(const QPoint& pos) {
    if (!m_msTree) return;
    auto* item = m_msTree->itemAt(pos);
    if (item && m_msTree->currentItem() != item) {
        m_msTree->setCurrentItem(item);
    }
    const QString kind = item ? item->data(0, kRoleMsKind).toString() : QString();
    const QString id = item ? item->data(0, kRoleMsId).toString() : QString();
    const QString parentMsId = item ? item->data(0, kRoleMsParentId).toString() : QString();

    auto findMs = [this](const QString& msId) -> const Milestone* {
        for (const auto& m : m_milestones) {
            if (m.id == msId) return &m;
        }
        return nullptr;
    };

    auto deleteMilestoneById = [this, findMs](const QString& msId) {
        const auto* ms = findMs(msId);
        if (!ms || !m_ws) return;
        const QString projPath = ms->projectPath;
        if (QMessageBox::question(this, tr("Delete Milestone"),
                                  tr("Delete Milestone %1?").arg(msId)) != QMessageBox::Yes) {
            return;
        }
        m_ws->deleteMilestone(projPath, msId);
        refresh();
    };

    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = m_msTree;
    req.globalPos = m_msTree->viewport()->mapToGlobal(pos);
    req.source = ArtifactMenuSource::ScheduleModule;
    if (m_msColHelper) {
        req.onConfigureColumns = [this](const QPoint& gpos) {
            m_msColHelper->showColumnsMenu(gpos);
        };
    }

    auto addEditParentMilestone = [&]() {
        if (!parentMsId.isEmpty()) {
            req.primaryActions.append({
                QStringLiteral("schedule.editParentMilestone"),
                tr("Edit Parent Milestone..."),
                IconProvider::lifecycle(),
                [this, parentMsId, findMs]() {
                    if (const auto* ms = findMs(parentMsId)) promptMilestoneDialog(ms);
                },
                true, false, false, false, false
            });
        }
    };

    if (kind == QLatin1String("work_item") && !id.isEmpty()) {
        req.artifactId = id;
        addEditParentMilestone();
        req.onOpen = [this](const QString& wiId) { emit requestOpenArtifactEditor(wiId); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else if (kind == QLatin1String("test_plan") && !id.isEmpty()) {
        req.artifactId = id;
        addEditParentMilestone();
        req.onOpen = [this](const QString& tpId) { emit navigateToArtifact(tpId); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else if (kind == QLatin1String("baseline") && !id.isEmpty()) {
        req.artifactId = id;
        req.readOnly = true;
        addEditParentMilestone();
        req.onOpen = [this](const QString& blId) { emit navigateToArtifact(blId); };
    } else if (kind == QLatin1String("milestone") && !id.isEmpty() && findMs(id) != nullptr) {
        req.artifactId = id;
        req.showOpen = false;
        req.primaryActions.append({
            QStringLiteral("schedule.editMilestone"),
            tr("Edit Milestone..."),
            IconProvider::editPage(),
            [this, id, findMs]() {
                if (const auto* m = findMs(id)) promptMilestoneDialog(m);
            },
            true, false, false, false, false
        });
        req.secondaryActions.append({
            QStringLiteral("schedule.newMilestone"),
            tr("New Milestone..."),
            IconProvider::add(),
            [this]() { promptMilestoneDialog(nullptr); },
            true, false, false, false, false
        });
        req.onDelete = deleteMilestoneById;
        req.onMutated = [this](const QString&) { refresh(); };
    } else {
        req.primaryActions.append({
            QStringLiteral("schedule.newMilestone"),
            tr("New Milestone..."),
            IconProvider::add(),
            [this]() { promptMilestoneDialog(nullptr); },
            true, false, false, false, false
        });
    }

    ArtifactContextMenuEngine::execMenu(req);
}

void ScheduleView::promptMilestoneDialog(const Milestone* existing) {
    if (!m_ws || !m_ws->isOpen()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(existing ? tr("Edit Milestone — %1").arg(existing->id) : tr("New Milestone"));
    dlg.resize(520, 400);
    auto* form = new QFormLayout(&dlg);

    auto* titleEd = new QLineEdit(existing ? existing->title : QString(), &dlg);
    titleEd->setPlaceholderText(tr("e.g., Prototype EVT Freeze / Critical Design Review"));
    auto* phaseCombo = new QComboBox(&dlg);
    phaseCombo->addItem(QString());
    for (const auto& p : m_phases) phaseCombo->addItem(p.id);
    if (existing) phaseCombo->setCurrentText(existing->phaseId);

    auto* gateEd = new QLineEdit(existing ? existing->gateCode : QString(), &dlg);
    gateEd->setPlaceholderText(tr("e.g., PDR, CDR, EVT, DVT"));
    auto* msTypeCombo = new QComboBox(&dlg);
    msTypeCombo->setObjectName(QStringLiteral("MilestoneTypeCombo"));
    for (const QString& code : milestoneTypes()) {
        msTypeCombo->addItem(milestoneTypeDisplayName(code), code);
    }
    const QString initMsType = (existing && !existing->milestoneType.isEmpty())
        ? existing->milestoneType : QStringLiteral("Gate");
    const int mtIdx = msTypeCombo->findData(initMsType);
    if (mtIdx >= 0) msTypeCombo->setCurrentIndex(mtIdx);
    auto* msTypeDescLbl = new QLabel(milestoneTypeShortDescription(msTypeCombo->currentData().toString()), &dlg);
    msTypeDescLbl->setObjectName(QStringLiteral("MilestoneTypeDescLabel"));
    msTypeDescLbl->setWordWrap(true);
    msTypeDescLbl->setForegroundRole(QPalette::PlaceholderText);
    connect(msTypeCombo, &QComboBox::currentIndexChanged, &dlg, [msTypeCombo, msTypeDescLbl]() {
        msTypeDescLbl->setText(milestoneTypeShortDescription(msTypeCombo->currentData().toString()));
    });
    auto* dateEd = new QLineEdit(existing ? existing->targetDate : QDate::currentDate().addDays(30).toString(Qt::ISODate), &dlg);
    dateEd->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    auto* statusCombo = new QComboBox(&dlg);
    statusCombo->addItems({QStringLiteral("Planned"), QStringLiteral("Active"), QStringLiteral("AtRisk"), QStringLiteral("Completed"), QStringLiteral("Missed")});
    if (existing) statusCombo->setCurrentText(existing->status);
    auto* ownerEd = new QLineEdit(existing ? existing->owner : QString(), &dlg);
    auto* tagEd = new TagEditorWidget(&dlg);
    if (existing) {
        tagEd->setManualTags(existing->tags);
        tagEd->setAutoTags(AutoTagEngine::evaluateMilestone(*existing, AppSettings::autoTagConfig()));
    }
    tagEd->setSuggestions(m_ws->collectAllManualTags());
    auto* descEd = new QTextEdit(&dlg);
    if (existing) descEd->setPlainText(existing->description);

    form->addRow(tr("Title *:"), titleEd);
    form->addRow(tr("Milestone Type:"), msTypeCombo);
    form->addRow(QString(), msTypeDescLbl);
    form->addRow(tr("Associated Phase:"), phaseCombo);
    form->addRow(tr("Gate Code:"), gateEd);
    form->addRow(tr("Target Date *:"), dateEd);
    form->addRow(tr("Status:"), statusCombo);
    form->addRow(tr("Owner:"), ownerEd);
    form->addRow(tr("Tags:"), tagEd);
    form->addRow(tr("Description:"), descEd);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEd->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Milestone Title is required."));
            titleEd->setFocus();
            return;
        }
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    Milestone ms = existing ? *existing : Milestone{};
    const QString ownerProj = existing ? existing->projectPath : m_projectPath;
    if (!existing) {
        const auto* node = m_ws->findProjectNode(m_projectPath);
        const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
        ms.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("MS"), QStringLiteral("milestones"));
    }
    ms.title = titleEd->text().trimmed();
    ms.milestoneType = msTypeCombo->currentData().toString();
    ms.phaseId = phaseCombo->currentText();
    ms.gateCode = gateEd->text().trimmed();
    ms.targetDate = dateEd->text().trimmed();
    ms.status = statusCombo->currentText();
    ms.owner = ownerEd->text().trimmed();
    tagEd->commitPendingInput();
    ms.tags = tagEd->manualTags();
    ms.description = descEd->toPlainText();

    m_ws->saveMilestone(ownerProj, ms);
    scheduleRefresh();
}

void ScheduleView::setupSprintsTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // Primary Sprint Command Bar
    auto spParts = createModuleCommandBar(tab, QStringLiteral("SprintCommandBar"), false);
    auto* spRow = spParts.rowWidget;
    auto* spHeader = spParts.rowLayout;

    auto* btnNewSp = new QPushButton(IconProvider::add(), tr("New Sprint"), spRow);
    btnNewSp->setObjectName(QStringLiteral("SprintNewBtn"));
    styleToolbarButton(btnNewSp);

    m_activeSprintCombo = new QComboBox(spRow);
    m_activeSprintCombo->setObjectName(QStringLiteral("SprintActiveCombo"));
    m_activeSprintCombo->setMinimumWidth(210);
    styleToolbarInput(m_activeSprintCombo);

    auto* btnEditSp = new QPushButton(IconProvider::editPage(), tr("Edit"), spRow);
    btnEditSp->setObjectName(QStringLiteral("SprintEditBtn"));
    styleToolbarButton(btnEditSp);

    m_btnRolloverSprint = new QPushButton(IconProvider::reload(), tr("Rollover Unfinished..."), spRow);
    m_btnRolloverSprint->setObjectName(QStringLiteral("SprintRolloverBtn"));
    styleToolbarButton(m_btnRolloverSprint);

    m_btnDeleteSprint = new QPushButton(IconProvider::del(), tr("Delete"), spRow);
    m_btnDeleteSprint->setObjectName(QStringLiteral("SprintDeleteBtn"));
    styleToolbarButton(m_btnDeleteSprint);

    spHeader->addWidget(btnNewSp);
    spHeader->addWidget(makeToolbarSeparator(spRow));
    spHeader->addWidget(makeToolbarLabel(tr("Sprint:"), spRow));
    spHeader->addWidget(m_activeSprintCombo);
    spHeader->addWidget(btnEditSp);
    spHeader->addWidget(m_btnRolloverSprint);
    spHeader->addWidget(m_btnDeleteSprint);
    spHeader->addStretch(1);
    finalizeModuleCommandBar(spParts);
    lay->addWidget(spParts.container);

    // Main Vertical Splitter (Top: Burndown + Overview; Bottom: Backlog + Sprint Backlog)
    auto* centerSplit = new QSplitter(Qt::Vertical, tab);
    centerSplit->setObjectName(QStringLiteral("SprintCenterSplitter"));
    centerSplit->setChildrenCollapsible(false);

    // Top Pane (Horizontal Splitter, ~205px height)
    auto* topSplit = new QSplitter(Qt::Horizontal, centerSplit);
    topSplit->setChildrenCollapsible(false);

    m_sprintChart = new SprintBurndownWidget(topSplit);
    m_sprintChart->setObjectName(QStringLiteral("SprintBurndownWidget"));

    auto* summaryBox = new QGroupBox(tr("Sprint Overview && Capacity"), topSplit);
    summaryBox->setObjectName(QStringLiteral("SprintSummaryBox"));
    auto* summaryLay = new QVBoxLayout(summaryBox);
    summaryLay->setContentsMargins(8, 8, 8, 8);
    summaryLay->setSpacing(5);

    m_sprintInfoLabel = new QLabel(summaryBox);
    m_sprintInfoLabel->setObjectName(QStringLiteral("SprintInfoLabel"));
    m_sprintInfoLabel->setWordWrap(true);
    summaryLay->addWidget(m_sprintInfoLabel);

    // Governance Links Row (Phase & Milestone)
    auto* govRow = new QHBoxLayout();
    govRow->setContentsMargins(0, 0, 0, 0);
    govRow->setSpacing(4);

    auto* phaseLbl = new QLabel(tr("Phase:"), summaryBox);
    m_sprintPhaseLinkBtn = new QPushButton(QStringLiteral("—"), summaryBox);
    m_sprintPhaseLinkBtn->setObjectName(QStringLiteral("SprintPhaseLinkBtn"));
    m_sprintPhaseLinkBtn->setFlat(true);
    m_sprintPhaseLinkBtn->setEnabled(false);
    m_sprintPhaseLinkBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    auto* sepLbl = new QLabel(QStringLiteral("·"), summaryBox);

    auto* msLbl = new QLabel(tr("Milestone:"), summaryBox);
    m_sprintMilestoneLinkBtn = new QPushButton(QStringLiteral("—"), summaryBox);
    m_sprintMilestoneLinkBtn->setObjectName(QStringLiteral("SprintMilestoneLinkBtn"));
    m_sprintMilestoneLinkBtn->setFlat(true);
    m_sprintMilestoneLinkBtn->setEnabled(false);
    m_sprintMilestoneLinkBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    govRow->addWidget(phaseLbl);
    govRow->addWidget(m_sprintPhaseLinkBtn);
    govRow->addWidget(sepLbl);
    govRow->addWidget(msLbl);
    govRow->addWidget(m_sprintMilestoneLinkBtn);
    govRow->addStretch(1);
    summaryLay->addLayout(govRow);

    m_sprintKpiLabel = new QLabel(summaryBox);
    m_sprintKpiLabel->setObjectName(QStringLiteral("SprintKpiLabel"));
    m_sprintKpiLabel->setWordWrap(true);
    m_sprintKpiLabel->setFont(AppSettings::makeBoldFont(m_sprintKpiLabel->font()));
    summaryLay->addWidget(m_sprintKpiLabel);

    m_sprintHoursLabel = new QLabel(summaryBox);
    m_sprintHoursLabel->setObjectName(QStringLiteral("SprintHoursLabel"));
    m_sprintHoursLabel->setWordWrap(true);
    summaryLay->addWidget(m_sprintHoursLabel);

    m_sprintCapBar = new QProgressBar(summaryBox);
    m_sprintCapBar->setObjectName(QStringLiteral("SprintCapacityBar"));
    m_sprintCapBar->setTextVisible(true);
    m_sprintCapBar->setFormat(tr("%v / %m h (%p%)"));
    summaryLay->addWidget(m_sprintCapBar);
    summaryLay->addStretch(1);

    topSplit->addWidget(m_sprintChart);
    topSplit->addWidget(summaryBox);
    topSplit->setStretchFactor(0, 64);
    topSplit->setStretchFactor(1, 36);
    topSplit->setSizes({640, 360});
    bindPersistentSplitter(topSplit, QStringLiteral("schedule_sprint_top"));

    // Bottom Pane (Horizontal Splitter: Unassigned Backlog vs Sprint Backlog)
    auto* bottomSplit = new QSplitter(Qt::Horizontal, centerSplit);
    bottomSplit->setChildrenCollapsible(false);

    auto* leftBox = new QGroupBox(tr("Product Backlog (Unassigned)"), bottomSplit);
    auto* leftLay = new QVBoxLayout(leftBox);
    leftLay->setContentsMargins(6, 6, 6, 6);
    leftLay->setSpacing(4);
    m_backlogFilterEdit = new QLineEdit(leftBox);
    m_backlogFilterEdit->setObjectName(QStringLiteral("SprintBacklogFilterEdit"));
    m_backlogFilterEdit->setPlaceholderText(tr("Filter backlog..."));
    m_backlogFilterEdit->setClearButtonEnabled(true);
    m_backlogList = new QListWidget(leftBox);
    m_backlogList->setObjectName(QStringLiteral("SprintBacklogList"));
    m_backlogList->setContextMenuPolicy(Qt::CustomContextMenu);
    auto* btnMoveIn = new QPushButton(tr("Assign Selected to Sprint ->"), leftBox);
    btnMoveIn->setObjectName(QStringLiteral("SprintAssignItemBtn"));
    leftLay->addWidget(m_backlogFilterEdit);
    leftLay->addWidget(m_backlogList, 1);
    leftLay->addWidget(btnMoveIn);

    auto* rightBox = new QGroupBox(tr("Selected Sprint Backlog"), bottomSplit);
    auto* rightLay = new QVBoxLayout(rightBox);
    rightLay->setContentsMargins(6, 6, 6, 6);
    rightLay->setSpacing(4);
    m_sprintItemsList = new QListWidget(rightBox);
    m_sprintItemsList->setObjectName(QStringLiteral("SprintItemsList"));
    m_sprintItemsList->setContextMenuPolicy(Qt::CustomContextMenu);
    auto* btnMoveOut = new QPushButton(tr("<- Return Selected to Backlog"), rightBox);
    btnMoveOut->setObjectName(QStringLiteral("SprintUnassignItemBtn"));
    rightLay->addWidget(m_sprintItemsList, 1);
    rightLay->addWidget(btnMoveOut);

    bottomSplit->addWidget(leftBox);
    bottomSplit->addWidget(rightBox);
    bottomSplit->setStretchFactor(0, 1);
    bottomSplit->setStretchFactor(1, 1);
    bindPersistentSplitter(bottomSplit, QStringLiteral("schedule_sprint_bottom"));

    centerSplit->addWidget(topSplit);
    centerSplit->addWidget(bottomSplit);
    centerSplit->setStretchFactor(0, 0);
    centerSplit->setStretchFactor(1, 1);
    centerSplit->setSizes({205, 420});
    bindPersistentSplitter(centerSplit, QStringLiteral("schedule_sprint_center"));

    auto* spContentLay = new QVBoxLayout();
    spContentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                     kModuleContentMargin, kModuleContentMargin);
    spContentLay->setSpacing(kModuleContentMargin);
    spContentLay->addWidget(centerSplit, 1);
    lay->addLayout(spContentLay, 1);

    connect(btnNewSp, &QPushButton::clicked, this, &ScheduleView::promptNewSprint);
    connect(btnEditSp, &QPushButton::clicked, this, &ScheduleView::editSelectedSprint);
    connect(m_btnRolloverSprint, &QPushButton::clicked, this, &ScheduleView::promptRolloverSprint);
    connect(m_btnDeleteSprint, &QPushButton::clicked, this, &ScheduleView::deleteSelectedSprint);
    connect(m_activeSprintCombo, &QComboBox::currentIndexChanged, this, &ScheduleView::rebuildSprintsView);
    connect(m_backlogFilterEdit, &QLineEdit::textChanged, this, &ScheduleView::rebuildSprintsView);

    connect(m_sprintPhaseLinkBtn, &QPushButton::clicked, this, [this]() {
        if (!m_activeSprintPhaseId.isEmpty()) {
            emit requestNavigateToPhase(m_activeSprintPhaseId);
        }
    });
    connect(m_sprintMilestoneLinkBtn, &QPushButton::clicked, this, [this]() {
        if (!m_activeSprintMilestoneId.isEmpty()) {
            emit requestNavigateToMilestone(m_activeSprintMilestoneId);
        }
    });

    connect(btnMoveIn, &QPushButton::clicked, this, [this]() {
        if (!m_backlogList->currentItem() || m_activeSprintCombo->currentData(Qt::UserRole).toString().isEmpty()) return;
        assignItemToSprint(m_backlogList->currentItem()->data(Qt::UserRole).toString(),
                           m_activeSprintCombo->currentData(Qt::UserRole).toString());
    });
    connect(btnMoveOut, &QPushButton::clicked, this, [this]() {
        if (!m_sprintItemsList->currentItem()) return;
        assignItemToSprint(m_sprintItemsList->currentItem()->data(Qt::UserRole).toString(), QString());
    });

    auto wireList = [this](QListWidget* list) {
        connect(list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* cur, QListWidgetItem*) {
            if (cur) {
                const QString id = cur->data(Qt::UserRole).toString();
                if (!id.isEmpty()) emit artifactSelected(id);
            }
        });
        connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
            if (it) emit requestOpenArtifactEditor(it->data(Qt::UserRole).toString());
        });
        connect(list, &QListWidget::customContextMenuRequested, this, [this, list](const QPoint& pos) {
            if (auto* it = list->itemAt(pos)) {
                showSprintItemContextMenu(it->data(Qt::UserRole).toString(), list->viewport()->mapToGlobal(pos));
            } else {
                showSprintItemContextMenu(QString(), list->viewport()->mapToGlobal(pos));
            }
        });
    };
    wireList(m_backlogList);
    wireList(m_sprintItemsList);
}

const Sprint* ScheduleView::currentSelectedSprint() const {
    if (!m_activeSprintCombo) return nullptr;
    const QString spId = m_activeSprintCombo->currentData(Qt::UserRole + 1).toString();
    const QString spName = m_activeSprintCombo->currentData(Qt::UserRole).toString();
    if (!spId.isEmpty()) {
        for (const auto& sp : m_sprints) {
            if (sp.id == spId) return &sp;
        }
    }
    if (!spName.isEmpty()) {
        for (const auto& sp : m_sprints) {
            if (sp.name == spName) return &sp;
        }
    }
    return nullptr;
}

void ScheduleView::rebuildSprintsView() {
    if (!m_backlogList || !m_sprintItemsList || !m_activeSprintCombo) return;
    m_backlogList->clear();
    m_sprintItemsList->clear();

    const QString activeSpName = m_activeSprintCombo->currentData(Qt::UserRole).toString();
    const Sprint* realSprint = currentSelectedSprint();

    Sprint activeSp;
    const bool hasSprint = (realSprint != nullptr) || !activeSpName.isEmpty();
    if (realSprint) {
        activeSp = *realSprint;
    } else if (!activeSpName.isEmpty()) {
        activeSp.name = activeSpName;
        activeSp.status = QStringLiteral("Planned");
        activeSp.capacityHours = 40.0;
    }

    if (m_btnRolloverSprint) m_btnRolloverSprint->setEnabled(hasSprint);
    if (m_btnDeleteSprint) m_btnDeleteSprint->setEnabled(realSprint != nullptr);

    const SprintMetrics metrics = hasSprint
        ? SprintMetricsService::computeSprintMetrics(activeSp, m_items)
        : SprintMetrics{};
    const QMap<QString, int> velocity = SprintMetricsService::computeVelocityBySprint(m_sprints, m_items);

    if (m_sprintChart) {
        if (hasSprint) {
            m_sprintChart->setSprintMetrics(activeSp, metrics);
            m_sprintChart->setVelocityData(m_sprints, velocity, activeSp.name);
        } else {
            m_sprintChart->clear();
        }
    }

    // Update Overview & Governance Links
    m_activeSprintPhaseId = activeSp.phaseId;
    m_activeSprintMilestoneId = activeSp.milestoneId;

    auto configureGovButton = [this](QPushButton* btn, const QString& label, bool linked) {
        if (!btn) return;
        QFont f = btn->font();
        f.setUnderline(linked);
        btn->setFont(f);
        btn->setEnabled(linked);
        if (linked) {
            btn->setText(label);
            btn->setCursor(Qt::PointingHandCursor);
            QPalette pal = palette();
            pal.setColor(QPalette::ButtonText, pal.color(QPalette::Link));
            btn->setPalette(pal);
        } else {
            btn->setText(QStringLiteral("—"));
            btn->unsetCursor();
            btn->setPalette(QPalette());
        }
    };

    QString phaseLabel;
    if (!m_activeSprintPhaseId.isEmpty()) {
        phaseLabel = m_activeSprintPhaseId;
        for (const auto& p : m_phases) {
            if (p.id == m_activeSprintPhaseId) {
                phaseLabel = p.code.isEmpty()
                    ? p.name
                    : QStringLiteral("[%1] %2").arg(p.code, p.name);
                break;
            }
        }
    }
    configureGovButton(m_sprintPhaseLinkBtn, phaseLabel, !m_activeSprintPhaseId.isEmpty());

    QString msLabel;
    if (!m_activeSprintMilestoneId.isEmpty()) {
        msLabel = m_activeSprintMilestoneId;
        for (const auto& ms : m_milestones) {
            if (ms.id == m_activeSprintMilestoneId) {
                msLabel = ms.gateCode.isEmpty()
                    ? ms.title
                    : QStringLiteral("[%1] %2").arg(ms.gateCode, ms.title);
                break;
            }
        }
    }
    configureGovButton(m_sprintMilestoneLinkBtn, msLabel, !m_activeSprintMilestoneId.isEmpty());

    if (m_sprintInfoLabel) {
        if (!hasSprint) {
            m_sprintInfoLabel->setText(tr("No sprint selected. Click 'New Sprint' to create an iteration."));
        } else {
            QStringList headerParts;
            if (!activeSp.startDate.isEmpty() || !activeSp.endDate.isEmpty()) {
                headerParts.append(QStringLiteral("%1 → %2").arg(
                    activeSp.startDate.isEmpty() ? QStringLiteral("?") : activeSp.startDate,
                    activeSp.endDate.isEmpty() ? QStringLiteral("?") : activeSp.endDate));
            }
            if (!activeSp.status.isEmpty()) {
                headerParts.append(QStringLiteral("[%1]").arg(activeSp.status));
            }
            QString infoText = headerParts.join(QStringLiteral("  "));
            if (!activeSp.goal.isEmpty()) {
                if (!infoText.isEmpty()) infoText += QLatin1Char('\n');
                infoText += tr("Goal: %1").arg(activeSp.goal);
            }
            m_sprintInfoLabel->setText(infoText.isEmpty() ? activeSp.name : infoText);
        }
    }

    if (m_sprintKpiLabel) {
        m_sprintKpiLabel->setText(
            tr("Items: %1/%2 (%3%)  ·  Points: %4/%5  ·  Blocked: %6")
                .arg(metrics.completedItems)
                .arg(metrics.totalItems)
                .arg(qRound(metrics.completionPercent))
                .arg(metrics.completedPoints)
                .arg(metrics.totalPoints)
                .arg(metrics.blockedItems));
    }

    const double capacity = activeSp.capacityHours > 0.0 ? activeSp.capacityHours : 40.0;
    if (m_sprintHoursLabel) {
        m_sprintHoursLabel->setText(
            tr("Est: %1h / Cap: %2h  ·  Spent: %3h  ·  Rem: %4h")
                .arg(metrics.estimatedHours, 0, 'f', 1)
                .arg(capacity, 0, 'f', 1)
                .arg(metrics.spentHours, 0, 'f', 1)
                .arg(metrics.remainingHours, 0, 'f', 1));
    }

    if (m_sprintCapBar) {
        if (metrics.estimatedHours > capacity) {
            QPalette pal = palette();
            const SemanticStyle st = semanticStyle(SemanticTone::Crimson, pal);
            pal.setColor(QPalette::Highlight, st.bg);
            pal.setColor(QPalette::HighlightedText, st.fg);
            m_sprintCapBar->setPalette(pal);
            m_sprintCapBar->setRange(0, 100);
            m_sprintCapBar->setValue(100);
            m_sprintCapBar->setFormat(
                tr("OVER CAPACITY: %1h / %2h")
                    .arg(metrics.estimatedHours, 0, 'f', 1)
                    .arg(capacity, 0, 'f', 1));
        } else {
            const int capInt = std::max(1, static_cast<int>(std::round(capacity)));
            const int estInt = std::clamp(static_cast<int>(std::round(metrics.estimatedHours)), 0, capInt);
            m_sprintCapBar->setPalette(QPalette());
            m_sprintCapBar->setRange(0, capInt);
            m_sprintCapBar->setValue(estInt);
            m_sprintCapBar->setFormat(tr("%v / %m h (%p%)"));
        }
    }

    const QString backlogFilter = m_backlogFilterEdit ? m_backlogFilterEdit->text().trimmed() : QString();
    const bool highlightAutoTags = AppSettings::highlightAutoTagText();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws ? m_ws->collectLinkTagSummary() : LinkTagSummary{};
    const QPalette backlogPal = m_backlogList->palette();
    const QPalette sprintItemsPal = m_sprintItemsList->palette();
    auto autoTagColorFor = [&](const WorkItem& w, const QPalette& pal) -> std::optional<QColor> {
        if (!highlightAutoTags) return std::nullopt;
        const auto autoTags = AutoTagEngine::evaluateWorkItem(
            w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id));
        return TagRenderer::dominantAutoTagTextColor(autoTags, pal);
    };
    for (const auto& w : m_items) {
        if (w.sprint.isEmpty()) {
            if (!backlogFilter.isEmpty()) {
                const bool matches = w.id.contains(backlogFilter, Qt::CaseInsensitive) ||
                                     w.summary.contains(backlogFilter, Qt::CaseInsensitive) ||
                                     w.status.contains(backlogFilter, Qt::CaseInsensitive) ||
                                     w.workItemType.contains(backlogFilter, Qt::CaseInsensitive) ||
                                     w.owner.contains(backlogFilter, Qt::CaseInsensitive) ||
                                     w.discipline.contains(backlogFilter, Qt::CaseInsensitive);
                if (!matches) continue;
            }
            const QString text = QStringLiteral("[%1] %2 — %3  |  %4  |  %5pt  |  %6h")
                                     .arg(workItemTypeDisplayName(w.workItemType), w.id, w.summary, w.status)
                                     .arg(w.storyPoints)
                                     .arg(w.estimatedHours, 0, 'f', 1);
            auto* it = new QListWidgetItem(IconProvider::workItemType(w.workItemType), text, m_backlogList);
            it->setData(Qt::UserRole, w.id);
            it->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id));
            if (const auto tagColor = autoTagColorFor(w, backlogPal)) {
                it->setForeground(QBrush(*tagColor));
            }
        } else if (hasSprint &&
                   (w.sprint == activeSpName || (!activeSp.id.isEmpty() && w.sprint == activeSp.id))) {
            const double rem = (w.remainingHours > 0.0)
                ? w.remainingHours
                : (SprintMetricsService::isCompletedStatus(w.status)
                       ? 0.0
                       : std::max(0.0, w.estimatedHours - w.spentHours));
            const QString text = QStringLiteral("[%1] %2  |  %3  |  %4pt  |  %5h/%6h")
                                     .arg(w.id, w.summary, w.status)
                                     .arg(w.storyPoints)
                                     .arg(w.estimatedHours, 0, 'f', 1)
                                     .arg(rem, 0, 'f', 1);
            auto* it = new QListWidgetItem(IconProvider::workItemType(w.workItemType), text, m_sprintItemsList);
            it->setData(Qt::UserRole, w.id);
            it->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id));
            if (const auto tagColor = autoTagColorFor(w, sprintItemsPal)) {
                it->setForeground(QBrush(*tagColor));
            }
        }
    }

    emit sprintSelectionChanged(!activeSp.id.isEmpty() ? activeSp.id : activeSpName);
}

void ScheduleView::assignItemToSprint(const QString& id, const QString& sprintName) {
    if (!m_ws || id.isEmpty()) return;
    if (auto w = m_ws->findWorkItemById(id)) {
        w->sprint = sprintName;
        m_ws->saveWorkItem(w->projectPath, *w);
        refresh();
    }
}

void ScheduleView::changeItemStatus(const QString& id, const QString& status) {
    if (!m_ws || id.isEmpty()) return;
    if (auto w = m_ws->findWorkItemById(id)) {
        w->status = status;
        m_ws->saveWorkItem(w->projectPath, *w);
        refresh();
    }
}

void ScheduleView::showSprintItemContextMenu(const QString& id, const QPoint& globalPos) {
    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = this;
    req.globalPos = globalPos;
    req.source = ArtifactMenuSource::ScheduleModule;

    if (!id.isEmpty()) {
        req.artifactId = id;
        req.onOpen = [this](const QString& wiId) { emit requestOpenArtifactEditor(wiId); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else {
        req.primaryActions.append({
            QStringLiteral("schedule.newSprint"),
            tr("New Sprint..."),
            IconProvider::sprint(),
            [this]() { promptNewSprint(); },
            true, false, false, false, false
        });
    }

    ArtifactContextMenuEngine::execMenu(req);
}

void ScheduleView::promptRolloverSprint() {
    if (!m_ws || !m_ws->isOpen() || !m_activeSprintCombo) return;
    const QString activeSpName = m_activeSprintCombo->currentData(Qt::UserRole).toString().trimmed();
    if (activeSpName.isEmpty()) return;

    int unfinishedCount = 0;
    for (const auto& w : m_items) {
        if (w.sprint != activeSpName) continue;
        if (SprintMetricsService::isCompletedStatus(w.status)) continue;
        if (w.status.compare(QLatin1String("Deferred"), Qt::CaseInsensitive) == 0) continue;
        ++unfinishedCount;
    }

    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("SprintRolloverDialog"));
    dlg.setWindowTitle(tr("Rollover Unfinished Items — %1").arg(activeSpName));
    dlg.setMinimumWidth(380);

    auto* form = new QFormLayout(&dlg);
    auto* summaryLbl = new QLabel(
        tr("Found %1 unfinished (non-deferred) work item(s) in '%2'.\n"
           "Select an existing target sprint or type a new sprint name to create it:")
            .arg(unfinishedCount)
            .arg(activeSpName),
        &dlg);
    summaryLbl->setWordWrap(true);
    form->addRow(summaryLbl);

    auto* targetCombo = new QComboBox(&dlg);
    targetCombo->setObjectName(QStringLiteral("SprintRolloverTargetCombo"));
    targetCombo->setEditable(true);
    for (const auto& sp : m_sprints) {
        if (sp.name != activeSpName) {
            targetCombo->addItem(sp.name);
        }
    }
    if (targetCombo->count() == 0) {
        targetCombo->setEditText(QStringLiteral("Sprint-%1").arg(m_sprints.size() + 1, 2, 10, QLatin1Char('0')));
    }
    form->addRow(tr("Target Sprint *:"), targetCombo);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        const QString t = targetCombo->currentText().trimmed();
        if (t.isEmpty() || t == activeSpName) {
            QMessageBox::warning(&dlg, tr("Invalid Target Sprint"),
                                 tr("Please enter a target sprint name different from '%1'.").arg(activeSpName));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetName = targetCombo->currentText().trimmed();
    bool exists = false;
    for (const auto& sp : m_sprints) {
        if (sp.name == targetName) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        const Sprint* srcSp = currentSelectedSprint();
        const auto* node = m_ws->findProjectNode(m_projectPath);
        const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
        Sprint nextSp;
        nextSp.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("SPRINT"), QStringLiteral("sprints"));
        nextSp.name = targetName;
        QDate nextStart = QDate::currentDate();
        if (srcSp && !srcSp->endDate.isEmpty()) {
            const QDate parsedEnd = QDate::fromString(srcSp->endDate.left(10), Qt::ISODate);
            if (parsedEnd.isValid()) nextStart = parsedEnd.addDays(1);
        }
        nextSp.startDate = nextStart.toString(Qt::ISODate);
        nextSp.endDate = nextStart.addDays(14).toString(Qt::ISODate);
        nextSp.capacityHours = (srcSp && srcSp->capacityHours > 0.0) ? srcSp->capacityHours : 40.0;
        nextSp.status = QStringLiteral("Planned");
        if (srcSp) {
            nextSp.phaseId = srcSp->phaseId;
            nextSp.milestoneId = srcSp->milestoneId;
        }
        m_ws->saveSprint(m_projectPath, nextSp);
    }

    const bool incSubs = m_includeSubsCheck ? m_includeSubsCheck->isChecked() : true;
    const int moved = SprintMetricsService::rolloverUnfinishedItems(
        *m_ws, m_projectPath, activeSpName, targetName, incSubs);
    refresh();
    selectSprint(targetName);
    QMessageBox::information(
        this,
        tr("Sprint Rollover Complete"),
        tr("Rolled over %1 unfinished item(s) from '%2' to '%3'.").arg(moved).arg(activeSpName, targetName));
}

void ScheduleView::deleteSelectedSprint() {
    if (!m_ws || !m_ws->isOpen()) return;
    const Sprint* sp = currentSelectedSprint();
    if (!sp) return;

    const QString spName = sp->name;
    const QString spId = sp->id;
    const QString spProj = sp->projectPath;

    const auto ans = QMessageBox::question(
        this,
        tr("Delete Sprint"),
        tr("Delete sprint '%1' (%2)? Work items assigned to it will remain in the workspace.").arg(spName, spId),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ans != QMessageBox::Yes) return;

    m_ws->deleteSprint(spProj, spId);
    refresh();
}

void ScheduleView::promptNewSprint() {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Create New Sprint"));
    auto* form = new QFormLayout(&dlg);
    auto* nameEdit = new QLineEdit(QStringLiteral("Sprint-%1").arg(m_sprints.size() + 1, 2, 10, QLatin1Char('0')), &dlg);
    auto* goalEdit = new QLineEdit(&dlg);
    goalEdit->setPlaceholderText(tr("Sprint objective / deliverable"));
    auto* startEdit = new QLineEdit(QDate::currentDate().toString(Qt::ISODate), &dlg);
    auto* endEdit = new QLineEdit(QDate::currentDate().addDays(14).toString(Qt::ISODate), &dlg);
    auto* capSpin = new QDoubleSpinBox(&dlg); capSpin->setRange(1, 5000); capSpin->setValue(40.0); capSpin->setSuffix(tr(" h"));
    auto* stCombo = new QComboBox(&dlg); stCombo->addItems({QStringLiteral("Active"), QStringLiteral("Planned"), QStringLiteral("Closed")});

    auto* phaseCombo = new QComboBox(&dlg);
    phaseCombo->addItem(tr("(None)"), QString());
    auto sortedPhases = m_phases;
    std::sort(sortedPhases.begin(), sortedPhases.end(), [](const LifecyclePhase& a, const LifecyclePhase& b) {
        return a.order < b.order;
    });
    for (const auto& p : sortedPhases) {
        const QString lbl = p.code.isEmpty() ? p.name : QStringLiteral("[%1] %2").arg(p.code, p.name);
        phaseCombo->addItem(lbl, p.id);
    }

    auto* msCombo = new QComboBox(&dlg);
    msCombo->addItem(tr("(None)"), QString());
    for (const auto& ms : m_milestones) {
        const QString lbl = ms.gateCode.isEmpty()
            ? QStringLiteral("%1 — %2").arg(ms.id, ms.title)
            : QStringLiteral("%1 [%2] %3").arg(ms.id, ms.gateCode, ms.title);
        msCombo->addItem(lbl, ms.id);
    }

    form->addRow(tr("Sprint Name *:"), nameEdit);
    form->addRow(tr("Goal:"), goalEdit);
    form->addRow(tr("Start Date *:"), startEdit);
    form->addRow(tr("End Date *:"), endEdit);
    form->addRow(tr("Team Capacity:"), capSpin);
    form->addRow(tr("Status:"), stCombo);
    form->addRow(tr("Lifecycle Phase:"), phaseCombo);
    form->addRow(tr("Target Milestone:"), msCombo);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (nameEdit->text().trimmed().isEmpty()) return;
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const auto* node = m_ws->findProjectNode(m_projectPath);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
    Sprint sp;
    sp.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("SPRINT"), QStringLiteral("sprints"));
    sp.name = nameEdit->text().trimmed();
    sp.goal = goalEdit->text().trimmed();
    sp.startDate = startEdit->text().trimmed();
    sp.endDate = endEdit->text().trimmed();
    sp.capacityHours = capSpin->value();
    sp.status = stCombo->currentText();
    sp.phaseId = phaseCombo->currentData().toString();
    sp.milestoneId = msCombo->currentData().toString();
    m_ws->saveSprint(m_projectPath, sp);
    refresh();
    selectSprint(sp.id);
}

void ScheduleView::editSelectedSprint() {
    if (!m_activeSprintCombo) return;
    const Sprint* existing = currentSelectedSprint();
    if (!existing) return;

    Sprint sp = *existing;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Edit Sprint %1").arg(sp.id));
    auto* form = new QFormLayout(&dlg);
    auto* nameEdit = new QLineEdit(sp.name, &dlg);
    auto* goalEdit = new QLineEdit(sp.goal, &dlg);
    auto* startEdit = new QLineEdit(sp.startDate, &dlg);
    auto* endEdit = new QLineEdit(sp.endDate, &dlg);
    auto* capSpin = new QDoubleSpinBox(&dlg); capSpin->setRange(1, 5000); capSpin->setValue(sp.capacityHours); capSpin->setSuffix(tr(" h"));
    auto* stCombo = new QComboBox(&dlg); stCombo->addItems({QStringLiteral("Planned"), QStringLiteral("Active"), QStringLiteral("Closed")});
    stCombo->setCurrentText(sp.status);

    auto* phaseCombo = new QComboBox(&dlg);
    phaseCombo->addItem(tr("(None)"), QString());
    auto sortedPhases = m_phases;
    std::sort(sortedPhases.begin(), sortedPhases.end(), [](const LifecyclePhase& a, const LifecyclePhase& b) {
        return a.order < b.order;
    });
    for (const auto& p : sortedPhases) {
        const QString lbl = p.code.isEmpty() ? p.name : QStringLiteral("[%1] %2").arg(p.code, p.name);
        phaseCombo->addItem(lbl, p.id);
    }
    const int phIdx = phaseCombo->findData(sp.phaseId);
    if (phIdx >= 0) phaseCombo->setCurrentIndex(phIdx);

    auto* msCombo = new QComboBox(&dlg);
    msCombo->addItem(tr("(None)"), QString());
    for (const auto& ms : m_milestones) {
        const QString lbl = ms.gateCode.isEmpty()
            ? QStringLiteral("%1 — %2").arg(ms.id, ms.title)
            : QStringLiteral("%1 [%2] %3").arg(ms.id, ms.gateCode, ms.title);
        msCombo->addItem(lbl, ms.id);
    }
    const int msIdx = msCombo->findData(sp.milestoneId);
    if (msIdx >= 0) msCombo->setCurrentIndex(msIdx);

    form->addRow(tr("Sprint Name *:"), nameEdit);
    form->addRow(tr("Goal:"), goalEdit);
    form->addRow(tr("Start Date:"), startEdit);
    form->addRow(tr("End Date:"), endEdit);
    form->addRow(tr("Capacity:"), capSpin);
    form->addRow(tr("Status:"), stCombo);
    form->addRow(tr("Lifecycle Phase:"), phaseCombo);
    form->addRow(tr("Target Milestone:"), msCombo);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() == QDialog::Accepted) {
        sp.name = nameEdit->text().trimmed();
        sp.goal = goalEdit->text().trimmed();
        sp.startDate = startEdit->text().trimmed();
        sp.endDate = endEdit->text().trimmed();
        sp.capacityHours = capSpin->value();
        sp.status = stCombo->currentText();
        sp.phaseId = phaseCombo->currentData().toString();
        sp.milestoneId = msCombo->currentData().toString();
        m_ws->saveSprint(sp.projectPath, sp);
        refresh();
        selectSprint(sp.id);
    }
}

} // namespace plm
