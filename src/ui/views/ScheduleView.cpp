#include "ui/views/ScheduleView.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/TableStyleHelper.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QEvent>
#include <QFontMetrics>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextCharFormat>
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

enum GanttRowKind {
    RowProjectHeader = 0,
    RowSprintGroup   = 1,
    RowMilestone     = 2,
    RowWorkItem      = 3
};

QColor priorityCellColor(const QString& prio) {
    if (prio.startsWith(QLatin1String("P1"))) return QColor(255, 179, 179); // Critical (#ffb3b3)
    if (prio.startsWith(QLatin1String("P2"))) return QColor(255, 204, 153); // High (#ffcc99)
    if (prio.startsWith(QLatin1String("P3"))) return QColor(255, 224, 130); // Medium (#ffe082)
    if (prio.startsWith(QLatin1String("P4"))) return QColor(200, 230, 201); // Low (#c8e6c9)
    return {};
}

QString formatDateRange(const QString& startDate, const QString& endDate) {
    if (!startDate.isEmpty() && !endDate.isEmpty()) {
        return QStringLiteral("%1 → %2").arg(startDate, endDate);
    }
    return !endDate.isEmpty() ? endDate : startDate;
}

struct CalendarEvent {
    QDate date;
    QString artifactId;
    QString displayId;
    QString title;
    QString category;
    QString status;
    QString owner;
    QString tooltipHtml;
    QColor bgColor;
    QColor borderColor;
    QColor textColor;
    int sortOrder = 0; // 0 = Milestone, 1 = Sprint, 2 = WorkItem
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

// Interactive clickable Gantt bar item (single-click inspects, double-click opens editor)
class ClickableGanttRect : public QGraphicsRectItem {
public:
    ClickableGanttRect(const QRectF& rect,
                       const QString& artifactId,
                       std::function<void(const QString&)> onSelect,
                       std::function<void(const QString&)> onOpen)
        : QGraphicsRectItem(rect),
          m_id(artifactId),
          m_onSelect(std::move(onSelect)),
          m_onOpen(std::move(onOpen)) {
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onSelect && !m_id.isEmpty()) m_onSelect(m_id);
        QGraphicsRectItem::mousePressEvent(ev);
    }
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onOpen && !m_id.isEmpty()) m_onOpen(m_id);
        QGraphicsRectItem::mouseDoubleClickEvent(ev);
    }

private:
    QString m_id;
    std::function<void(const QString&)> m_onSelect;
    std::function<void(const QString&)> m_onOpen;
};

class ClickableGanttDiamond : public QGraphicsPolygonItem {
public:
    ClickableGanttDiamond(const QPolygonF& poly,
                          const QString& artifactId,
                          std::function<void(const QString&)> onSelect)
        : QGraphicsPolygonItem(poly),
          m_id(artifactId),
          m_onSelect(std::move(onSelect)) {
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* ev) override {
        if (m_onSelect && !m_id.isEmpty()) m_onSelect(m_id);
        QGraphicsPolygonItem::mousePressEvent(ev);
    }

private:
    QString m_id;
    std::function<void(const QString&)> m_onSelect;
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
                          QWidget* parent = nullptr)
        : QWidget(parent),
          m_onDateSelected(std::move(onDateSelected)),
          m_onArtifactSelected(std::move(onArtifactSelected)),
          m_onArtifactOpen(std::move(onArtifactOpen)) {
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
        QColor outMonthBg = pal.window().color();
        if (outMonthBg == baseBg) outMonthBg = blendColors(baseBg, pal.mid().color(), 0.14);
        QColor weekendBg = pal.alternateBase().color();
        if (weekendBg == baseBg) weekendBg = blendColors(baseBg, pal.mid().color(), 0.06);
        const QColor gridColor = pal.mid().color();
        const QColor hdrBg = pal.window().color();

        const int w = width();
        const int h = height();
        if (w < 40 || h < 40) return;

        p.fillRect(rect(), baseBg);

        if (m_mode == Mode::Month) {
            paintMonthMode(p, w, h, pal, baseBg, outMonthBg, weekendBg, hdrBg, gridColor);
        } else if (m_mode == Mode::Week || m_mode == Mode::WorkWeek) {
            paintWeekMode(p, w, h, pal, baseBg, weekendBg, hdrBg, gridColor,
                          m_mode == Mode::WorkWeek ? 5 : 7);
        } else {
            paintDayMode(p, w, h, pal, baseBg, hdrBg, gridColor);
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

private:
    void paintMonthMode(QPainter& p, int w, int h, const QPalette& pal,
                        const QColor& baseBg, const QColor& outMonthBg,
                        const QColor& weekendBg, const QColor& hdrBg,
                        const QColor& gridColor) {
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

        // Column header row
        p.fillRect(0, 0, usableW, headerH, hdrBg);
        p.setFont(hdrFont);
        for (int c = 0; c < cols; ++c) {
            const int x0 = (c * usableW) / cols;
            const int x1 = ((c + 1) * usableW) / cols;
            const QRect hRect(x0, 0, x1 - x0, headerH);
            p.setPen(pal.text().color());
            const QString colTitle = (hRect.width() >= 78)
                ? tr(kDayNamesFull[c])
                : tr(kDayNamesShort[c]);
            p.drawText(hRect.adjusted(4, 0, -4, 0), Qt::AlignCenter, colTitle);
        }

        const QDate firstOfMonth(m_anchorDate.year(), m_anchorDate.month(), 1);
        const int offset = firstOfMonth.dayOfWeek() - 1; // Mon=0 .. Sun=6
        const QDate gridStart = firstOfMonth.addDays(-offset);
        const QDate today = QDate::currentDate();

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
                if (!inMonth) {
                    cellBg = outMonthBg;
                } else if (isWeekend) {
                    cellBg = weekendBg;
                }
                p.fillRect(cellRect, cellBg);

                // Day number header strip inside cell
                const QRect dayHdrRect(cellRect.left() + 1, cellRect.top() + 1,
                                       std::max(1, cellRect.width() - 1), dayHdrH);
                if (isToday) {
                    p.fillRect(dayHdrRect, pal.highlight());
                    p.setPen(pal.highlightedText().color());
                    p.setFont(smallBold);
                } else {
                    QColor numColor = inMonth ? pal.text().color() : pal.placeholderText().color();
                    if (!inMonth && numColor == cellBg) {
                        numColor = pal.mid().color().darker(130);
                    }
                    p.setPen(numColor);
                    p.setFont((isSelected || cellDate.day() == 1) ? smallBold : smallFont);
                }

                const QString dayText = (cellDate.day() == 1)
                    ? QLocale::c().toString(cellDate, QStringLiteral("d MMM"))
                    : QString::number(cellDate.day());
                p.drawText(dayHdrRect.adjusted(5, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, dayText);

                // Inline event strips (16px tall, flat 1px border, sharp corners)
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

                    p.setFont(itemFont);
                    for (int i = 0; i < drawCount; ++i) {
                        const CalendarEvent& ev = evs[i];
                        const QRect stripRect(cellRect.left() + 2, ey,
                                              std::max(8, cellRect.width() - 4), stripH);
                        p.fillRect(stripRect, ev.bgColor);

                        const bool evSelected = !ev.artifactId.isEmpty() && ev.artifactId == m_selectedArtifactId;
                        if (evSelected) {
                            p.setPen(QPen(pal.highlight().color(), 2));
                            p.drawRect(stripRect.adjusted(1, 1, -1, -1));
                        }

                        const QString label = ev.title;
                        const QString elided = itemFm.elidedText(label, Qt::ElideRight,
                                                                 std::max(4, stripRect.width() - 8));
                        p.setPen(ev.textColor);
                        p.drawText(stripRect.adjusted(4, 0, -4, 0),
                                   Qt::AlignVCenter | Qt::AlignLeft, elided);

                        m_eventHits.append({stripRect, ev});
                        ey += step;
                    }

                    if (hasOverflow) {
                        const int remaining = static_cast<int>(evs.size()) - drawCount;
                        const QRect moreRect(cellRect.left() + 4, ey,
                                             std::max(8, cellRect.width() - 8),
                                             std::max(10, availBottom - ey));
                        p.setFont(smallBold);
                        p.setPen(pal.mid().color().darker(150));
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
                       const QColor& baseBg, const QColor& weekendBg,
                       const QColor& hdrBg, const QColor& gridColor, int cols) {
        constexpr int headerH = 28;
        const int usableW = w - 1;
        const int usableH = h - 1;
        const QDate weekStart = m_anchorDate.addDays(-(m_anchorDate.dayOfWeek() - 1));
        const QDate today = QDate::currentDate();

        QFont hdrFont = font();
        hdrFont.setBold(true);
        QFont smallFont = font();
        smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
        QFont smallBold = smallFont;
        smallBold.setBold(true);
        const QFontMetrics smallFm(smallFont);
        const QFontMetrics boldFm(smallBold);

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
            const QRect hdrRect(x0, 0, x1 - x0, headerH);
            const QRect bodyRect(x0, headerH, x1 - x0, usableH - headerH);
            m_dayHits.append({colRect, d});

            const bool isToday = (d == today);
            const bool isSelected = (d == m_anchorDate);
            const bool isWeekend = (d.dayOfWeek() >= 6);

            p.fillRect(hdrRect, isToday ? pal.highlight().color() : hdrBg);
            p.setPen(isToday ? pal.highlightedText().color() : pal.text().color());
            p.setFont(hdrFont);
            const QString hdrText = QLocale::c().toString(d, QStringLiteral("ddd d MMM"));
            p.drawText(hdrRect.adjusted(4, 0, -4, 0), Qt::AlignCenter, hdrText);

            p.fillRect(bodyRect, isWeekend ? weekendBg : baseBg);

            // Stacked event cards (28px tall, 2 lines: bold ID + Title)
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
                p.fillRect(cardRect, ev.bgColor);

                const bool evSelected = !ev.artifactId.isEmpty() && ev.artifactId == m_selectedArtifactId;
                if (evSelected) {
                    p.setPen(QPen(pal.highlight().color(), 2));
                    p.drawRect(cardRect.adjusted(1, 1, -1, -1));
                }

                const int textW = std::max(8, cardRect.width() - 8);
                p.setPen(ev.textColor);
                p.setFont(itemFont);
                p.drawText(cardRect.adjusted(4, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           itemFm.elidedText(ev.title, Qt::ElideRight, textW));

                m_eventHits.append({cardRect, ev});
                ey += step;
            }

            if (hasOverflow) {
                const int remaining = static_cast<int>(evs.size()) - drawCount;
                p.setFont(smallBold);
                p.setPen(pal.mid().color().darker(150));
                p.drawText(QRect(bodyRect.left() + 5, ey, std::max(10, bodyRect.width() - 10), 16),
                           Qt::AlignVCenter | Qt::AlignLeft,
                           tr("+%1 more").arg(remaining));
            }

            if (isSelected) {
                selectedColRect = colRect;
                hasSelectedCol = true;
            }
        }

        // Grid lines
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
                      const QColor& baseBg, const QColor& hdrBg,
                      const QColor& gridColor) {
        constexpr int headerH = 28;
        const int usableW = w - 1;
        const int usableH = h - 1;
        const QRect fullRect(0, 0, usableW, usableH);
        const QRect hdrRect(0, 0, usableW, headerH);
        const QRect bodyRect(0, headerH, usableW, usableH - headerH);
        m_dayHits.append({fullRect, m_anchorDate});

        const bool isToday = (m_anchorDate == QDate::currentDate());
        QFont hdrFont = font();
        hdrFont.setBold(true);
        QFont rowBold = font();
        rowBold.setBold(true);
        QFont smallFont = font();
        smallFont.setPointSizeF(std::max(8.0, smallFont.pointSizeF() - 0.5));
        const QFontMetrics boldFm(rowBold);
        const QFontMetrics smallFm(smallFont);

        p.fillRect(hdrRect, isToday ? pal.highlight().color() : hdrBg);
        p.setPen(isToday ? pal.highlightedText().color() : pal.text().color());
        p.setFont(hdrFont);
        const QString hdrText = QLocale::c().toString(m_anchorDate, QStringLiteral("dddd, d MMMM yyyy"));
        p.drawText(hdrRect.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, hdrText);

        p.fillRect(bodyRect, baseBg);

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
                p.fillRect(rowRect, ev.bgColor);

                const bool evSelected = !ev.artifactId.isEmpty() && ev.artifactId == m_selectedArtifactId;
                if (evSelected) {
                    p.setPen(QPen(pal.highlight().color(), 2));
                    p.drawRect(rowRect.adjusted(1, 1, -1, -1));
                }

                const int textW = std::max(20, rowRect.width() - 12);
                p.setPen(ev.textColor);
                p.setFont(itemFont);
                p.drawText(rowRect.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           itemFm.elidedText(ev.title, Qt::ElideRight, textW));

                m_eventHits.append({rowRect, ev});
                ey += rowH + rowGap;
                ++drawCount;
            }

            if (drawCount < evs.size()) {
                p.setFont(rowBold);
                p.setPen(pal.mid().color().darker(150));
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
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("schedule"),
        {
            {QStringLiteral("id"),              tr("ID"),                FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("summary"),         tr("Summary"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("type"),            tr("Type"),              FilterFieldDef::Kind::Enum,
                {QStringLiteral("PortfolioEpic"), QStringLiteral("Epic"), QStringLiteral("Feature"),
                 QStringLiteral("Story"), QStringLiteral("Task"), QStringLiteral("Defect"),
                 QStringLiteral("Bug"), QStringLiteral("ECR"), QStringLiteral("ChangeRequest")}},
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
            {tr("Open Defects & Bugs"), true, true,
                {{QStringLiteral("type"), QStringLiteral("in"), QStringLiteral("Defect, Bug")},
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
    m_flatListCheck->setChecked(AppSettings::store().value(QStringLiteral("schedule/flat_list"), false).toBool());

    auto* btnCols = new QPushButton(tr("Columns ▾"), this);

    root->addWidget(buildStandardModuleToolbar(this, {
        nullptr,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        nullptr,
        m_filterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        btnCols
    }));
    root->addWidget(m_filterBar);

    m_tabs = new QTabWidget(this);
    auto* ganttTab = new QWidget(m_tabs);
    auto* calTab = new QWidget(m_tabs);
    setupGanttTab(ganttTab);
    setupCalendarTab(calTab);

    m_tabs->addTab(ganttTab, IconProvider::gantt(), tr("Gantt Timeline"));
    m_tabs->addTab(calTab, IconProvider::calendar(), tr("Calendar"));
    root->addWidget(m_tabs, 1);

    connect(btnCols, &QPushButton::clicked, this, [this, btnCols]() {
        if (m_colHelper) m_colHelper->showColumnsMenuUnder(btnCols);
    });
    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &ScheduleView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::store().setValue(QStringLiteral("schedule/flat_list"), v);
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
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(4);

    // Top Gantt Bar: < / Today / > + Day | Week | Month | Quarter scale buttons
    auto* ganttBar = new QHBoxLayout();
    ganttBar->setContentsMargins(0, 0, 0, 0);
    ganttBar->setSpacing(4);

    auto* btnPrev = new QPushButton(QStringLiteral("<"), tab);
    btnPrev->setFixedWidth(28);
    btnPrev->setToolTip(tr("Scroll timeline earlier"));
    auto* btnToday = new QPushButton(tr("Today"), tab);
    btnToday->setToolTip(tr("Scroll timeline to Today"));
    auto* btnNext = new QPushButton(QStringLiteral(">"), tab);
    btnNext->setFixedWidth(28);
    btnNext->setToolTip(tr("Scroll timeline later"));

    ganttBar->addWidget(btnPrev);
    ganttBar->addWidget(btnToday);
    ganttBar->addWidget(btnNext);
    ganttBar->addSpacing(10);

    m_ganttProgressLineCheck = new QCheckBox(tr("Progress Line"), tab);
    m_ganttProgressLineCheck->setChecked(true);
    m_ganttProgressLineCheck->setToolTip(tr("Show red progress line relative to Today"));

    m_ganttDepsCheck = new QCheckBox(tr("Dependencies"), tab);
    m_ganttDepsCheck->setChecked(AppSettings::ganttShowDependencies());
    m_ganttDepsCheck->setToolTip(tr("Show blocking dependency arrows between tasks"));

    ganttBar->addWidget(m_ganttProgressLineCheck);
    ganttBar->addWidget(m_ganttDepsCheck);
    ganttBar->addStretch(1);
    ganttBar->addWidget(new QLabel(tr("Scale:"), tab));

    m_ganttScaleGroup = new QButtonGroup(tab);
    m_ganttScaleGroup->setExclusive(true);

    auto addScaleBtn = [&](const QString& text, GanttScaleMode mode, bool checked) {
        auto* b = new QPushButton(text, tab);
        b->setCheckable(true);
        b->setChecked(checked);
        m_ganttScaleGroup->addButton(b, static_cast<int>(mode));
        ganttBar->addWidget(b);
    };
    addScaleBtn(tr("Day"), GanttScaleMode::Day, false);
    addScaleBtn(tr("Week"), GanttScaleMode::Week, true);
    addScaleBtn(tr("Month"), GanttScaleMode::Month, false);
    addScaleBtn(tr("Quarter"), GanttScaleMode::Quarter, false);

    lay->addLayout(ganttBar);

    auto* split = new QSplitter(Qt::Horizontal, tab);

    // Left: Synchronized ConnectedTreeWidget matching TasksView (10 configurable columns)
    auto* connTree = new ConnectedTreeWidget(split);
    m_ganttTree = connTree;
    m_ganttTree->setMinimumWidth(440);
    m_ganttTree->setColumnCount(10);
    m_ganttTree->setHeaderLabels({
        tr("ID"), tr("Title / Summary"), tr("Type"), tr("Status"), tr("Priority"),
        tr("Assignee"), tr("Sprint"), tr("Dates"), tr("%"), tr("Project")
    });
    m_ganttTree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_ganttTree->setIndentation(16);
    m_ganttTree->setUniformRowHeights(true);
    m_ganttTree->header()->setFixedHeight(48);
    configureInteractiveHeader(m_ganttTree->header(), 40);
    m_ganttTree->setColumnWidth(0, 110);
    m_ganttTree->setColumnWidth(1, 260);
    m_ganttTree->setColumnWidth(2, 76);
    m_ganttTree->setColumnWidth(3, 86);
    m_ganttTree->setColumnWidth(4, 76);
    m_ganttTree->setColumnWidth(5, 96);
    m_ganttTree->setColumnWidth(6, 96);
    m_ganttTree->setColumnWidth(7, 138);
    m_ganttTree->setColumnWidth(8, 44);
    m_ganttTree->setColumnWidth(9, 110);

    connTree->setHierarchySettingsKey(QStringLiteral("tasks/hierarchy_column"));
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
    lay->addWidget(split, 1);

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
}

void ScheduleView::setupCalendarTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    // Top Control Bar inside Calendar tab
    auto* ctrlBar = new QHBoxLayout();
    ctrlBar->setContentsMargins(0, 0, 0, 0);
    ctrlBar->setSpacing(4);

    auto* btnPrev = new QPushButton(QStringLiteral("<"), tab);
    btnPrev->setFixedWidth(28);
    btnPrev->setToolTip(tr("Previous period"));
    auto* btnToday = new QPushButton(tr("Today"), tab);
    btnToday->setToolTip(tr("Jump to Today"));
    auto* btnNext = new QPushButton(QStringLiteral(">"), tab);
    btnNext->setFixedWidth(28);
    btnNext->setToolTip(tr("Next period"));

    m_calRangeLabel = new QLabel(tab);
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
        auto* b = new QPushButton(label, tab);
        b->setCheckable(true);
        b->setChecked(checked);
        m_calModeGroup->addButton(b, static_cast<int>(mode));
        ctrlBar->addWidget(b);
    };
    addModeBtn(tr("Day"), CalendarViewMode::Day, false);
    addModeBtn(tr("Work Week"), CalendarViewMode::WorkWeek, false);
    addModeBtn(tr("Week"), CalendarViewMode::Week, false);
    addModeBtn(tr("Month"), CalendarViewMode::Month, true);
    addModeBtn(tr("List"), CalendarViewMode::List, false);

    ctrlBar->addSpacing(8);
    ctrlBar->addWidget(new QLabel(tr("Filter:"), tab));
    m_calCategoryCombo = new QComboBox(tab);
    m_calCategoryCombo->addItem(tr("All Categories"), static_cast<int>(CalendarCategory::All));
    m_calCategoryCombo->addItem(tr("Milestones"), static_cast<int>(CalendarCategory::Milestones));
    m_calCategoryCombo->addItem(tr("Work Items"), static_cast<int>(CalendarCategory::WorkItems));
    m_calCategoryCombo->addItem(tr("Sprints"), static_cast<int>(CalendarCategory::Sprints));
    ctrlBar->addWidget(m_calCategoryCombo);

    lay->addLayout(ctrlBar);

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

    m_calGrid = new EvolutionCalendarGrid(
        [this](const QDate& d) { setCalendarAnchorDate(d); },
        [this](const QString& id) { emit artifactSelected(id); },
        [this](const QString& id) { emit requestOpenArtifactEditor(id); },
        m_calMainStack
    );

    m_calListTable = new QTableWidget(0, 6, m_calMainStack);
    m_calListTable->setHorizontalHeaderLabels({
        tr("Date"), tr("Category"), tr("ID"), tr("Title"), tr("Status"), tr("Owner")
    });
    styleCompactTable(m_calListTable);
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

    lay->addWidget(split, 1);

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

    updateCalendarHeaderLabel();
}

void ScheduleView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void ScheduleView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::store().value(QStringLiteral("schedule/flat_list"), false).toBool());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_items = m_ws->collectWorkItems(m_projectPath, incSubs);
    m_sprints = m_ws->collectSprints(m_projectPath, incSubs);
    m_milestones = m_ws->collectMilestones(m_projectPath, incSubs);

    rebuildFilteredViews();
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
    if (!m_ganttView || !m_ganttView->viewport() || !m_ganttMinDate.isValid()) return;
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
    const QString q = m_filterEdit ? m_filterEdit->text().trimmed().toLower() : QString();
    const int colIdx = m_filterFieldCombo ? m_filterFieldCombo->currentData().toInt() : -1;
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const bool filterActive = (!q.isEmpty() || useCustomFilter);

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
                if (key == QLatin1String("tags"))            return w.tags.join(QStringLiteral(", "));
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
    const bool colorPrio = AppSettings::tasksColorizePriority();
    const bool boldParents = AppSettings::tasksBoldParents();
    const QFont treeBold = AppSettings::makeBoldFont(m_ganttTree->font());
    const QColor redmineBlue(22, 90, 138);

    auto isDoneStatus = [](const QString& status, int pct) {
        return pct >= 100
            || status.compare(QLatin1String("Done"), Qt::CaseInsensitive) == 0
            || status.compare(QLatin1String("Closed"), Qt::CaseInsensitive) == 0
            || status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0
            || status.compare(QLatin1String("Rejected"), Qt::CaseInsensitive) == 0;
    };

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

    auto populateWorkItemNode = [&](QTreeWidgetItem* parentItem, int itemIdx) -> QTreeWidgetItem* {
        const WorkItem& w = m_items[itemIdx];
        auto* tItem = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_ganttTree);
        tItem->setSizeHint(0, QSize(0, rowHInt));

        const int pct = std::clamp(w.percentComplete, 0, 100);
        const bool done = isDoneStatus(w.status, pct);
        const QDate due = QDate::fromString(w.dueDate, Qt::ISODate);
        const bool overdue = (!done && due.isValid() && due < today);
        const bool hasKids = allParentIds.contains(w.id);

        tItem->setIcon(0, IconProvider::workItemType(w.workItemType));
        tItem->setText(0, w.id);
        tItem->setText(1, w.summary);
        tItem->setIcon(2, IconProvider::workItemType(w.workItemType));
        tItem->setText(2, workItemTypeDisplayName(w.workItemType));
        tItem->setText(3, w.status);
        tItem->setText(4, w.priority);
        if (colorPrio) {
            const QColor prioBg = priorityCellColor(w.priority);
            if (prioBg.isValid()) {
                tItem->setBackground(4, prioBg);
                tItem->setForeground(4, Qt::black);
            }
        }
        tItem->setText(5, w.owner);
        tItem->setText(6, w.sprint);
        tItem->setText(7, formatDateRange(w.startDate, w.dueDate));
        tItem->setText(8, QStringLiteral("%1%").arg(pct));
        tItem->setText(9, projLabelFor(w.projectPath));

        if (overdue) {
            tItem->setForeground(0, QBrush(QColor(186, 40, 40)));
            tItem->setForeground(1, QBrush(QColor(186, 40, 40)));
        }
        if (boldParents && (hasKids ||
                            w.workItemType == QLatin1String("Epic") ||
                            w.workItemType == QLatin1String("PortfolioEpic") ||
                            w.workItemType == QLatin1String("Feature") ||
                            w.workItemType == QLatin1String("Capability"))) {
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

        tItem->setIcon(0, IconProvider::lifecycle());
        tItem->setText(0, ms.id);
        tItem->setText(1, ms.title);
        tItem->setText(2, tr("Milestone"));
        tItem->setText(3, ms.status);
        tItem->setText(5, ms.owner);
        tItem->setText(7, ms.targetDate);
        tItem->setText(9, projLabelFor(ms.projectPath));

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
                                    : (sp.status == QLatin1String("Completed") ? 100 : 0);

        auto* tItem = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_ganttTree);
        tItem->setSizeHint(0, QSize(0, rowHInt));

        tItem->setIcon(0, IconProvider::sprint());
        tItem->setText(0, sp.id.isEmpty() ? tr("Sprint") : sp.id);
        tItem->setText(1, sp.name);
        tItem->setText(2, tr("Sprint"));
        tItem->setText(3, sp.status);
        tItem->setText(6, sp.name);
        tItem->setText(7, formatDateRange(sp.startDate, sp.endDate));
        tItem->setText(8, QStringLiteral("%1%").arg(spPct));
        tItem->setText(9, projLabelFor(sp.projectPath));

        tItem->setFont(0, treeBold);
        tItem->setFont(1, treeBold);
        tItem->setForeground(0, QBrush(redmineBlue));
        tItem->setForeground(1, QBrush(redmineBlue));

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
                    projNode->setIcon(0, IconProvider::project());
                    projNode->setText(0, tr("Project"));
                    projNode->setText(1, projLabelFor(proj));
                    projNode->setText(9, projLabelFor(proj));
                    projNode->setFont(0, treeBold);
                    projNode->setFont(1, treeBold);
                    projNode->setForeground(0, QBrush(redmineBlue));
                    projNode->setForeground(1, QBrush(redmineBlue));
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

    const QColor hdrBg(244, 244, 244);
    const QColor hdrBorder(204, 204, 204);
    const QColor redmineBlue(22, 90, 138);
    const QColor altRowBg = pal.alternateBase().color();
    const QColor weekendOverlay(0, 0, 0, 12);
    const QColor gridDayLine(232, 232, 232);
    const QColor gridWeekLine(210, 210, 210);
    const QColor rowDivider(236, 236, 236);

    // 1. Alternating Row Backgrounds & Horizontal Row Dividers (1-to-1 with visible tree rows)
    for (int row = 0; row < totalRows; ++row) {
        const double y = headerH + row * rowH;
        if (altRows && (row % 2 == 1)) {
            m_ganttScene->addRect(0, y, sceneW, rowH, QPen(Qt::NoPen), QBrush(altRowBg));
        }
        m_ganttScene->addLine(0, y + rowH, sceneW, y + rowH, QPen(rowDivider, 1.0));
    }

    // 2. Semi-Transparent Weekend Overlays & Vertical Gridlines
    for (int d = 0; d <= totalDays; ++d) {
        const QDate cur = minDate.addDays(d);
        const double x = d * dayW;
        const int dow = cur.dayOfWeek();
        if (d < totalDays && (dow == 6 || dow == 7) && m_ganttScale != GanttScaleMode::Quarter) {
            m_ganttScene->addRect(x, headerH, dayW, sceneH - headerH, QPen(Qt::NoPen), QBrush(weekendOverlay));
        }
        if (m_ganttScale == GanttScaleMode::Day || m_ganttScale == GanttScaleMode::Week) {
            m_ganttScene->addLine(x, headerH, x, sceneH,
                                  QPen(dow == 1 ? gridWeekLine : gridDayLine, 1.0));
        } else if (m_ganttScale == GanttScaleMode::Month) {
            if (dow == 1) m_ganttScene->addLine(x, headerH, x, sceneH, QPen(gridDayLine, 1.0));
        } else {
            if (cur.day() == 1) m_ganttScene->addLine(x, headerH, x, sceneH, QPen(gridWeekLine, 1.0));
        }
    }

    // 3. Redmine 3-Tier Header (Tier 1: YYYY-M, Tier 2: Week# or Day#, Tier 3: M T W T F S S)
    m_ganttScene->addRect(0, 0, sceneW, headerH, QPen(hdrBorder, 1.0), QBrush(hdrBg));
    m_ganttScene->addLine(0, tierH, sceneW, tierH, QPen(hdrBorder, 1.0));
    m_ganttScene->addLine(0, tierH * 2.0, sceneW, tierH * 2.0, QPen(hdrBorder, 1.0));

    // Tier 1: Year-Month cells
    int dIdx = 0;
    while (dIdx < totalDays) {
        const QDate startM = minDate.addDays(dIdx);
        int spanDays = 1;
        while (dIdx + spanDays < totalDays && minDate.addDays(dIdx + spanDays).month() == startM.month()) {
            ++spanDays;
        }
        const double x = dIdx * dayW;
        const double w = spanDays * dayW;
        m_ganttScene->addLine(x, 0, x, tierH, QPen(hdrBorder, 1.0));
        if (w >= 42.0) {
            const QString ym = QStringLiteral("%1-%2").arg(startM.year()).arg(startM.month());
            auto* lbl = m_ganttScene->addText(ym, smallBold);
            lbl->setDefaultTextColor(redmineBlue);
            const double tw = lbl->boundingRect().width();
            lbl->setPos(x + std::max(2.0, (w - tw) * 0.5), -3.0);
        }
        dIdx += spanDays;
    }

    // Tier 2 & Tier 3
    static const char* kDayLetters[8] = {"", "M", "T", "W", "T", "F", "S", "S"};
    if (m_ganttScale == GanttScaleMode::Day) {
        for (int d = 0; d < totalDays; ++d) {
            const QDate cur = minDate.addDays(d);
            const double x = d * dayW;
            const int dow = cur.dayOfWeek();
            m_ganttScene->addLine(x, tierH, x, headerH, QPen(hdrBorder, 1.0));
            auto* dLbl = m_ganttScene->addText(QString::number(cur.day()), smallFont);
            dLbl->setDefaultTextColor(QColor(40, 40, 40));
            dLbl->setPos(x + std::max(1.0, (dayW - dLbl->boundingRect().width()) * 0.5), tierH - 3.0);

            auto* wLbl = m_ganttScene->addText(QString::fromLatin1(kDayLetters[dow]), smallFont);
            wLbl->setDefaultTextColor(dow == 6 ? QColor(0, 0, 204) : (dow == 7 ? QColor(204, 0, 0) : QColor(68, 68, 68)));
            wLbl->setPos(x + std::max(1.0, (dayW - wLbl->boundingRect().width()) * 0.5), tierH * 2.0 - 3.0);
        }
    } else if (m_ganttScale == GanttScaleMode::Week) {
        for (int d = 0; d < totalDays; ++d) {
            const QDate cur = minDate.addDays(d);
            const double x = d * dayW;
            const int dow = cur.dayOfWeek();
            if (dow == 1) {
                m_ganttScene->addLine(x, tierH, x, tierH * 2.0, QPen(hdrBorder, 1.0));
                const int weekNum = cur.weekNumber();
                auto* wkLbl = m_ganttScene->addText(QString::number(weekNum), smallFont);
                wkLbl->setDefaultTextColor(QColor(40, 40, 40));
                wkLbl->setPos(x + std::max(2.0, (dayW * 7.0 - wkLbl->boundingRect().width()) * 0.5), tierH - 3.0);
            }
            m_ganttScene->addLine(x, tierH * 2.0, x, headerH, QPen(QColor(218, 218, 218), 1.0));
            auto* wLbl = m_ganttScene->addText(QString::fromLatin1(kDayLetters[dow]), tinyFont);
            wLbl->setDefaultTextColor(dow == 6 ? QColor(0, 0, 204) : (dow == 7 ? QColor(204, 0, 0) : QColor(80, 80, 80)));
            wLbl->setPos(x + std::max(0.0, (dayW - wLbl->boundingRect().width()) * 0.5), tierH * 2.0 - 3.0);
        }
    } else if (m_ganttScale == GanttScaleMode::Month) {
        for (int d = 0; d < totalDays; ++d) {
            const QDate cur = minDate.addDays(d);
            const double x = d * dayW;
            if (cur.dayOfWeek() == 1) {
                m_ganttScene->addLine(x, tierH, x, headerH, QPen(hdrBorder, 1.0));
                auto* wkLbl = m_ganttScene->addText(QStringLiteral("W%1").arg(cur.weekNumber()), tinyFont);
                wkLbl->setDefaultTextColor(QColor(60, 60, 60));
                wkLbl->setPos(x + 2.0, tierH - 3.0);

                auto* dtLbl = m_ganttScene->addText(QString::number(cur.day()), tinyFont);
                dtLbl->setDefaultTextColor(QColor(90, 90, 90));
                dtLbl->setPos(x + 2.0, tierH * 2.0 - 3.0);
            }
        }
    } else { // Quarter
        for (int d = 0; d < totalDays; ++d) {
            const QDate cur = minDate.addDays(d);
            const double x = d * dayW;
            if (d == 0 || cur.day() == 1) {
                m_ganttScene->addLine(x, tierH, x, headerH, QPen(hdrBorder, 1.0));
                auto* mLbl = m_ganttScene->addText(QLocale::c().toString(cur, QStringLiteral("MMM")), tinyFont);
                mLbl->setDefaultTextColor(QColor(50, 50, 50));
                mLbl->setPos(x + 2.0, tierH - 3.0);
            }
            if (cur.dayOfWeek() == 1 && (cur.weekNumber() % 2 == 1)) {
                auto* wkLbl = m_ganttScene->addText(QStringLiteral("W%1").arg(cur.weekNumber()), tinyFont);
                wkLbl->setDefaultTextColor(QColor(110, 110, 110));
                wkLbl->setPos(x + 1.0, tierH * 2.0 - 3.0);
            }
        }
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

    // 4. Today Vertical Dashed Red Line
    const double todayX = minDate.daysTo(today) * dayW + dayW * 0.5;
    if (showToday) {
        auto* todayLine = m_ganttScene->addLine(todayX, headerH, todayX, sceneH,
                                                QPen(QColor(211, 47, 47), 1.1, Qt::DashLine));
        todayLine->setZValue(15.0);
    }

    auto onSelect = [this](const QString& id) { emit artifactSelected(id); };
    auto onOpen   = [this](const QString& id) { emit requestOpenArtifactEditor(id); };

    // 5. Render Bars/Diamonds for Visible Rows & Collect Redmine Progress Line Points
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
                                        : (sp.status == QLatin1String("Completed") ? 100 : 0);

            const QDate s = QDate::fromString(sp.startDate, Qt::ISODate);
            const QDate e = QDate::fromString(sp.endDate, Qt::ISODate);
            if (s.isValid() && e.isValid() && e >= s) {
                const double x1 = minDate.daysTo(s) * dayW;
                const double x2 = (minDate.daysTo(e) + 1) * dayW;
                const double progX = x1 + (x2 - x1) * (spPct / 100.0);

                // Redmine Version/Sprint thin line + green progress + black diamonds at ends
                m_ganttScene->addLine(x1, cy, x2, cy, QPen(QColor(150, 150, 150), 1.2));
                if (spPct > 0) {
                    m_ganttScene->addRect(x1, cy - 2.0, std::max(2.0, progX - x1), 4.0,
                                          Qt::NoPen, QBrush(QColor(92, 196, 92)));
                }
                auto addBlackDiamond = [&](double dx) {
                    QPolygonF dm;
                    dm << QPointF(dx, cy - 4.0) << QPointF(dx + 4.0, cy)
                       << QPointF(dx, cy + 4.0) << QPointF(dx - 4.0, cy);
                    m_ganttScene->addPolygon(dm, QPen(QColor(20, 20, 20), 1.0), QBrush(QColor(20, 20, 20)));
                };
                addBlackDiamond(x1);
                addBlackDiamond(x2);

                if (showLabels) {
                    auto* sLbl = m_ganttScene->addText(QStringLiteral("%1 %2%").arg(sp.name).arg(spPct), smallFont);
                    sLbl->setDefaultTextColor(QColor(70, 70, 70));
                    sLbl->setPos(x2 + 7.0, y + 1.0);
                }

                minimapBars.append({x1, x2, row, QColor(92, 196, 92), false});

                const bool spDone = (spPct >= 100 || sp.status == QLatin1String("Completed"));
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
                QPolygonF diamond;
                diamond << QPointF(x, cy - 5.0) << QPointF(x + 5.0, cy)
                        << QPointF(x, cy + 5.0) << QPointF(x - 5.0, cy);
                auto* dm = new ClickableGanttDiamond(diamond, ms.id, onSelect);
                dm->setPen(QPen(QColor(28, 53, 184), 1.2));
                dm->setBrush(QBrush(QColor(56, 92, 240)));
                dm->setToolTip(tr("Milestone %1 — %2\nTarget Date: %3 | Status: %4")
                                   .arg(ms.id, ms.title, ms.targetDate, ms.status));
                m_ganttScene->addItem(dm);
                minimapBars.append({x, x, row, QColor(56, 92, 240), true});

                if (showLabels) {
                    auto* mLbl = m_ganttScene->addText(QStringLiteral("%1 — %2").arg(ms.id, ms.title), smallFont);
                    mLbl->setDefaultTextColor(QColor(60, 60, 60));
                    mLbl->setPos(x + 8.0, y + 1.0);
                }
            }
            progressPoints.append(QPointF(todayX, cy));
        } else if (kind == RowWorkItem && srcIdx >= 0 && srcIdx < static_cast<int>(m_items.size())) {
            const WorkItem& w = m_items[srcIdx];
            const bool hasChildren = tItem->data(0, kRoleHasChildren).toBool();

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
            const QString tip = tItem->toolTip(0);

            const double x1 = minDate.daysTo(s) * dayW;
            const double x2 = std::max(x1 + std::max(6.0, dayW), (minDate.daysTo(e) + 1) * dayW);
            const double wPx = x2 - x1;
            const double progX = x1 + wPx * (pct / 100.0);

            if (hasChildren) {
                // Classic Redmine Parent/Summary bracket bar (grey bar with downward end-caps + green progress)
                const double barY = cy - 3.5;
                const double barH = 6.0;
                auto* hit = new ClickableGanttRect(QRectF(x1, barY, wPx, barH), w.id, onSelect, onOpen);
                hit->setPen(QPen(QColor(110, 110, 110), 1.0));
                hit->setBrush(QBrush(QColor(138, 138, 138)));
                hit->setToolTip(tip);
                m_ganttScene->addItem(hit);

                if (pct > 0) {
                    m_ganttScene->addRect(x1 + 1.0, barY + 1.0, std::max(0.0, progX - x1 - 2.0), barH - 2.0,
                                          Qt::NoPen, QBrush(QColor(78, 194, 78)));
                }
                QPolygonF leftCap;
                leftCap << QPointF(x1, barY + barH) << QPointF(x1 + 5.0, barY + barH) << QPointF(x1, barY + barH + 5.0);
                m_ganttScene->addPolygon(leftCap, Qt::NoPen, QBrush(QColor(120, 120, 120)));

                QPolygonF rightCap;
                rightCap << QPointF(x2, barY + barH) << QPointF(x2 - 5.0, barY + barH) << QPointF(x2, barY + barH + 5.0);
                m_ganttScene->addPolygon(rightCap, Qt::NoPen, QBrush(QColor(120, 120, 120)));

                minimapBars.append({x1, x2, row, QColor(120, 120, 120), false});
            } else {
                // Classic Redmine 3-segment thin flat bar: Green (done) | Salmon (late) | Grey (remaining)
                const double barH = 9.0;
                const double barY = cy - barH * 0.5;

                auto* baseBar = new ClickableGanttRect(QRectF(x1, barY, wPx, barH), w.id, onSelect, onOpen);
                baseBar->setPen(QPen(QColor(170, 170, 170), 1.0));
                baseBar->setBrush(QBrush(QColor(204, 204, 204)));
                baseBar->setToolTip(tip);
                m_ganttScene->addItem(baseBar);

                if (!done && todayX > x1 && todayX > progX) {
                    const double lateStart = std::max(x1, progX);
                    const double lateEnd = std::min(x2, todayX);
                    if (lateEnd > lateStart + 0.5) {
                        m_ganttScene->addRect(lateStart, barY, lateEnd - lateStart, barH,
                                              QPen(QColor(218, 120, 120), 1.0), QBrush(QColor(246, 166, 166)));
                    }
                }

                if (pct > 0) {
                    const double gW = std::max(2.0, progX - x1);
                    m_ganttScene->addRect(x1, barY, gW, barH,
                                          QPen(QColor(78, 174, 78), 1.0), QBrush(QColor(118, 212, 118)));
                }

                const QColor miniCol = (!done && todayX > progX && todayX > x1)
                                           ? QColor(224, 110, 110)
                                           : (pct > 0 ? QColor(102, 196, 102) : QColor(175, 175, 175));
                minimapBars.append({x1, x2, row, miniCol, false});
            }

            if (showLabels) {
                const QString statusTxt = QStringLiteral("%1 %2%").arg(w.status).arg(pct);
                auto* bLbl = m_ganttScene->addText(statusTxt, smallFont);
                bLbl->setDefaultTextColor(QColor(112, 112, 112));
                bLbl->setPos(x2 + 5.0, y + 1.0);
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

    // 6. Iconic Redmine Solid Red Zig-Zag Progress Line
    if (showProgressLine && showToday && totalRows > 0) {
        progressPoints.append(QPointF(todayX, headerH + totalRows * rowH));
        QPainterPath progPath;
        progPath.moveTo(progressPoints.first());
        for (int i = 1; i < static_cast<int>(progressPoints.size()); ++i) {
            progPath.lineTo(progressPoints[i]);
        }
        auto* progItem = m_ganttScene->addPath(progPath, QPen(QColor(210, 32, 32), 1.6));
        progItem->setZValue(25.0);
    }

    // 7. Optional Blocking Dependency Arrows (blue orthogonal connectors)
    if (showDeps && m_ws && m_ws->isOpen()) {
        const QColor depCol(30, 112, 192);
        const QPen depPen(depCol, 1.1);
        for (const auto& w : m_items) {
            if (!barEndPoint.contains(w.id)) continue;
            for (const auto& l : m_ws->index().outgoingLinks(w.id)) {
                if (l.relation == QLatin1String("blocks") && barStartPoint.contains(l.targetId)) {
                    const QPointF p1 = barEndPoint[w.id];
                    const QPointF p2 = barStartPoint[l.targetId];
                    const double midX = p1.x() + 8.0;
                    QPainterPath path;
                    path.moveTo(p1);
                    if (p2.x() >= midX + 6.0) {
                        path.lineTo(midX, p1.y());
                        path.lineTo(midX, p2.y());
                        path.lineTo(p2.x() - 4.0, p2.y());
                    } else {
                        const double midY = (p1.y() + p2.y()) * 0.5;
                        path.lineTo(midX, p1.y());
                        path.lineTo(midX, midY);
                        path.lineTo(p2.x() - 10.0, midY);
                        path.lineTo(p2.x() - 10.0, p2.y());
                        path.lineTo(p2.x() - 4.0, p2.y());
                    }
                    auto* depItem = m_ganttScene->addPath(path, depPen);
                    depItem->setZValue(18.0);

                    QPolygonF head;
                    head << p2
                         << QPointF(p2.x() - 5.0, p2.y() - 3.0)
                         << QPointF(p2.x() - 5.0, p2.y() + 3.0);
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

    if (includeMs) {
        for (const auto& ms : m_milestones) {
            const QDate d = QDate::fromString(ms.targetDate, Qt::ISODate);
            if (!d.isValid()) continue;
            CalendarEvent ev;
            ev.date = d;
            ev.artifactId = ms.id;
            ev.displayId = ms.id;
            ev.title = ms.title;
            ev.category = tr("Milestone");
            ev.status = ms.status;
            ev.owner = ms.owner;
            QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, ms.id);
            if (tip.isEmpty()) {
                tip = tr("<b>Milestone %1</b> — %2<br>Target Date: %3 | Status: %4")
                          .arg(ms.id, ms.title, ms.targetDate, ms.status);
            }
            ev.tooltipHtml = tip;
            ev.bgColor = QColor(187, 222, 251);        // Flat pastel blue (matching table palette)
            ev.borderColor = ev.bgColor;
            ev.textColor = QColor(Qt::black);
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
                ev.status = sp.status;
                ev.tooltipHtml = tr("<b>%1: %2</b><br>%3 → %4 | Status: %5")
                                     .arg(kindLabel, sp.name, sp.startDate, sp.endDate, sp.status);
                ev.bgColor = QColor(255, 224, 130);    // Same soft amber as table cells
                ev.borderColor = ev.bgColor;
                ev.textColor = QColor(Qt::black);
                ev.sortOrder = 1;
                events.append(ev);
            };
            if (s.isValid()) makeSprintEv(s, tr("Sprint Start"));
            if (e.isValid() && e != s) makeSprintEv(e, tr("Sprint End"));
        }
    }

    if (includeWi) {
        for (const auto& w : m_filteredItems) {
            QDate d = QDate::fromString(w.dueDate, Qt::ISODate);
            if (!d.isValid()) d = QDate::fromString(w.startDate, Qt::ISODate);
            if (!d.isValid()) continue;

            CalendarEvent ev;
            ev.date = d;
            ev.artifactId = w.id;
            ev.displayId = w.id;
            ev.title = w.summary;
            ev.category = workItemTypeDisplayName(w.workItemType);
            ev.status = w.status;
            ev.owner = w.owner;
            QString tip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id);
            if (tip.isEmpty()) {
                tip = tr("<b>[%1] %2</b> — %3<br>Due: %4 | Status: %5")
                          .arg(ev.category, w.id, w.summary, d.toString(Qt::ISODate), w.status);
            }
            ev.tooltipHtml = tip;

            if (w.priority.startsWith(QLatin1String("P1")) ||
                w.workItemType == QLatin1String("Defect") ||
                w.workItemType == QLatin1String("Bug")) {
                ev.bgColor = QColor(255, 179, 179);    // Same soft red as P1-Critical
            } else if (w.priority.startsWith(QLatin1String("P2"))) {
                ev.bgColor = QColor(255, 204, 153);    // Same soft orange as P2-High
            } else if (w.priority.startsWith(QLatin1String("P3"))) {
                ev.bgColor = QColor(255, 224, 130);    // Same soft amber as P3-Medium
            } else {
                ev.bgColor = QColor(200, 230, 201);    // Same soft green as P4-Low
            }
            ev.borderColor = ev.bgColor;
            ev.textColor = QColor(Qt::black);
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

        for (const auto& ev : events) {
            const int r = m_calListTable->rowCount();
            m_calListTable->insertRow(r);

            auto* dateIt = new QTableWidgetItem(ev.date.toString(Qt::ISODate));
            dateIt->setData(kRoleItemId, ev.artifactId);
            dateIt->setData(kRoleEventDate, ev.date);

            auto* catIt = new QTableWidgetItem(ev.category);
            catIt->setBackground(ev.bgColor);
            catIt->setForeground(ev.textColor);

            auto* idIt = new QTableWidgetItem(ev.displayId);
            auto* titleIt = new QTableWidgetItem(ev.title);
            auto* statusIt = new QTableWidgetItem(ev.status);
            auto* ownerIt = new QTableWidgetItem(ev.owner);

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

    auto addEntry = [&](const QIcon& ic, const QString& text, const QString& id, const QString& fallbackTip = {}) {
        auto* it = new QListWidgetItem(ic, text, m_agendaList);
        it->setData(kRoleItemId, id);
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
                addEntry(IconProvider::lifecycle(),
                         tr("[Milestone] %1 — %2 (%3)").arg(ms.id, ms.title, ms.status),
                         ms.id,
                         tr("Milestone %1 — %2").arg(ms.id, ms.title));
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
                addEntry(IconProvider::workItemType(w.workItemType),
                         tr("[%1] %2 — %3 (%4)").arg(workItemTypeDisplayName(w.workItemType), w.id, w.summary, w.status),
                         w.id);
            }
        }
    }

    if (m_agendaList->count() == 0) {
        auto* emptyIt = new QListWidgetItem(tr("No events scheduled on %1.").arg(iso), m_agendaList);
        emptyIt->setFlags(Qt::NoItemFlags);
    }
}

} // namespace plm
