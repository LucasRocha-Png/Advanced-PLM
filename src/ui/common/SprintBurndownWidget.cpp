#include "ui/common/SprintBurndownWidget.h"
#include "ui/common/AppSettings.h"
#include "ui/common/SemanticPalette.h"

#include <QButtonGroup>
#include <QCoreApplication>
#include <QDate>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPolygonF>
#include <QPushButton>
#include <QRectF>
#include <QToolTip>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace plm {

namespace {

double computeNiceAxisCeiling(double rawMax) {
    if (rawMax <= 0.0) return 1.0;
    const double exp10 = std::pow(10.0, std::floor(std::log10(rawMax)));
    const double norm = rawMax / exp10;
    double mult = 1.0;
    if (norm <= 1.0) {
        mult = 1.0;
    } else if (norm <= 2.0) {
        mult = 2.0;
    } else if (norm <= 2.5) {
        mult = 2.5;
    } else if (norm <= 5.0) {
        mult = 5.0;
    } else {
        mult = 10.0;
    }
    return std::max(1.0, mult * exp10);
}

QString formatHoursCompact(double hours) {
    if (std::abs(hours - std::round(hours)) < 0.05) {
        return QStringLiteral("%1h").arg(static_cast<int>(std::round(hours)));
    }
    return QStringLiteral("%1h").arg(hours, 0, 'f', 1);
}

QString formatPointsCompact(double pts) {
    if (std::abs(pts - std::round(pts)) < 0.05) {
        return QString::number(static_cast<int>(std::round(pts)));
    }
    return QString::number(pts, 'f', 1);
}

struct VelocityEntry {
    QString name;
    QString status;
    QString startDate;
    QString endDate;
    int points = 0;
    bool isActive = false;
};

} // namespace

// ---------------------------------------------------------------------------
// Internal sunken Win95 plot canvas (native QPainter, zero hardcoded themes)
// ---------------------------------------------------------------------------
class SprintBurndownCanvas : public QFrame {
public:
    explicit SprintBurndownCanvas(QWidget* parent = nullptr)
        : QFrame(parent) {
        setFrameStyle(QFrame::Panel | QFrame::Sunken);
        setLineWidth(1);
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(118);
    }

    void setState(SprintBurndownWidget::Mode mode,
                  const Sprint& sprint,
                  const SprintMetrics& metrics,
                  const QList<Sprint>& sprints,
                  const QMap<QString, int>& velocityBySprint,
                  const QString& activeSprintName) {
        m_mode = mode;
        m_sprint = sprint;
        m_metrics = metrics;
        m_activeSprintName = activeSprintName;

        m_velocityEntries.clear();
        if (!sprints.isEmpty()) {
            const qsizetype startIdx = std::max<qsizetype>(0, sprints.size() - 10);
            for (qsizetype i = startIdx; i < sprints.size(); ++i) {
                const Sprint& sp = sprints.at(i);
                VelocityEntry e;
                e.name = sp.name.isEmpty() ? sp.id : sp.name;
                e.status = sp.status;
                e.startDate = sp.startDate;
                e.endDate = sp.endDate;
                e.points = std::max(0, velocityBySprint.value(sp.name, velocityBySprint.value(sp.id, 0)));
                e.isActive = !activeSprintName.isEmpty()
                    ? (sp.name == activeSprintName || sp.id == activeSprintName)
                    : (sp.status == QLatin1String("Active"));
                m_velocityEntries.append(e);
            }
        } else if (!velocityBySprint.isEmpty()) {
            const QStringList keys = velocityBySprint.keys();
            const qsizetype startIdx = std::max<qsizetype>(0, keys.size() - 10);
            for (qsizetype i = startIdx; i < keys.size(); ++i) {
                const QString& k = keys.at(i);
                VelocityEntry e;
                e.name = k;
                e.points = std::max(0, velocityBySprint.value(k, 0));
                e.isActive = (!activeSprintName.isEmpty() && k == activeSprintName);
                m_velocityEntries.append(e);
            }
        }

        m_hoverIndex = -1;
        m_burndownScreenPoints.clear();
        m_velocityBarRects.clear();
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        const QRect inner = contentsRect();
        const QPalette pal = palette();

        {
            QPainter p(this);
            p.setClipRect(inner);
            p.fillRect(inner, pal.color(QPalette::Base));

            if (m_mode == SprintBurndownWidget::Mode::Burndown) {
                paintBurndown(p, inner, pal);
            } else {
                paintVelocity(p, inner, pal);
            }
        }

        // Paint classic sunken panel border cleanly over frame edges
        QFrame::paintEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        const QPointF pos = event->position();

        if (m_mode == SprintBurndownWidget::Mode::Burndown) {
            int nearest = -1;
            if (!m_burndownScreenPoints.isEmpty() && m_plotRect.isValid()) {
                const QRectF hitArea = m_plotRect.adjusted(-12.0, -10.0, 12.0, 10.0);
                if (hitArea.contains(pos)) {
                    double bestDist = 1e18;
                    for (int i = 0; i < m_burndownScreenPoints.size(); ++i) {
                        const double dx = std::abs(pos.x() - m_burndownScreenPoints.at(i).x());
                        if (dx < bestDist) {
                            bestDist = dx;
                            nearest = i;
                        }
                    }
                    if (bestDist > 28.0) {
                        nearest = -1;
                    }
                }
            }

            if (nearest != m_hoverIndex) {
                m_hoverIndex = nearest;
                update();
            }

            if (m_hoverIndex >= 0 && m_hoverIndex < m_metrics.burndown.size()) {
                const SprintBurndownPoint& pt = m_metrics.burndown.at(m_hoverIndex);
                const double delta = pt.actualRemaining - pt.idealRemaining;
                QString deltaText;
                if (std::abs(delta) < 0.05) {
                    deltaText = QCoreApplication::translate("plm::SprintBurndownWidget", "0.0h (On track)");
                } else if (delta > 0.0) {
                    deltaText = QCoreApplication::translate("plm::SprintBurndownWidget", "+%1h (Behind ideal)")
                        .arg(delta, 0, 'f', 1);
                } else {
                    deltaText = QCoreApplication::translate("plm::SprintBurndownWidget", "%1h (Ahead of ideal)")
                        .arg(delta, 0, 'f', 1);
                }

                const QString tip = QCoreApplication::translate(
                    "plm::SprintBurndownWidget",
                    "Date: %1\nIdeal Remaining: %2h\nActual Remaining: %3h\nDelta: %4")
                    .arg(pt.date.toString(QStringLiteral("yyyy-MM-dd")),
                         QString::number(pt.idealRemaining, 'f', 1),
                         QString::number(pt.actualRemaining, 'f', 1),
                         deltaText);
                QToolTip::showText(event->globalPosition().toPoint(), tip, this);
            } else {
                QToolTip::hideText();
            }
            return;
        }

        // Velocity mode hover
        int hitBar = -1;
        for (int i = 0; i < m_velocityBarRects.size(); ++i) {
            if (m_velocityBarRects.at(i).adjusted(-4.0, -14.0, 4.0, 12.0).contains(pos)) {
                hitBar = i;
                break;
            }
        }
        if (hitBar != m_hoverIndex) {
            m_hoverIndex = hitBar;
            update();
        }
        if (m_hoverIndex >= 0 && m_hoverIndex < m_velocityEntries.size()) {
            const VelocityEntry& e = m_velocityEntries.at(m_hoverIndex);
            QString tip = QCoreApplication::translate(
                "plm::SprintBurndownWidget",
                "Sprint: %1\nCompleted Velocity: %2 pt")
                .arg(e.name)
                .arg(e.points);
            if (!e.status.isEmpty()) {
                tip += QCoreApplication::translate("plm::SprintBurndownWidget", "\nStatus: %1").arg(e.status);
            }
            if (!e.startDate.isEmpty() && !e.endDate.isEmpty()) {
                tip += QCoreApplication::translate("plm::SprintBurndownWidget", "\nDates: %1 to %2")
                    .arg(e.startDate, e.endDate);
            }
            QToolTip::showText(event->globalPosition().toPoint(), tip, this);
        } else {
            QToolTip::hideText();
        }
    }

    void leaveEvent(QEvent* event) override {
        if (m_hoverIndex != -1) {
            m_hoverIndex = -1;
            update();
        }
        QToolTip::hideText();
        QFrame::leaveEvent(event);
    }

private:
    void paintBurndown(QPainter& p, const QRect& inner, const QPalette& pal) {
        m_burndownScreenPoints.clear();
        m_plotRect = QRectF();

        const QColor textCol = pal.color(QPalette::Text);
        const QColor mutedCol = pal.color(QPalette::PlaceholderText);
        const QColor axisCol = pal.color(QPalette::Dark);
        QColor gridCol = pal.color(QPalette::Mid);
        gridCol.setAlpha(130);
        const bool dark = pal.color(QPalette::Base).lightness() < 128;

        if (m_metrics.burndown.isEmpty()) {
            p.setPen(mutedCol);
            p.drawText(inner.adjusted(14, 10, -14, -10),
                       Qt::AlignCenter | Qt::TextWordWrap,
                       QCoreApplication::translate(
                           "plm::SprintBurndownWidget",
                           "Select a sprint with start & end dates to display burndown."));
            return;
        }

        QFont axisFont = font();
        axisFont.setPointSizeF(std::max(7.5, axisFont.pointSizeF() - 1.0));
        p.setFont(axisFont);
        const QFontMetrics fm(axisFont);

        double rawMax = 0.0;
        for (const auto& pt : m_metrics.burndown) {
            rawMax = std::max({rawMax, pt.idealRemaining, pt.actualRemaining});
        }
        rawMax = std::max(rawMax, m_metrics.estimatedHours);
        const double maxVal = computeNiceAxisCeiling(rawMax);

        const int maxYLabelW = std::max(fm.horizontalAdvance(formatHoursCompact(maxVal)),
                                        fm.horizontalAdvance(QStringLiteral("0h")));
        const int leftPad = std::max(38, maxYLabelW + 10);
        const int rightPad = 14;
        const int topPad = 24;
        const int bottomPad = std::max(22, fm.height() + 10);

        const double plotW = std::max(40.0, static_cast<double>(inner.width() - leftPad - rightPad));
        const double plotH = std::max(40.0, static_cast<double>(inner.height() - topPad - bottomPad));
        m_plotRect = QRectF(inner.left() + leftPad, inner.top() + topPad, plotW, plotH);

        // Determine semantic tone for Actual Remaining line
        const QDate today = QDate::currentDate();
        int refIdx = static_cast<int>(m_metrics.burndown.size()) - 1;
        for (int i = 0; i < m_metrics.burndown.size(); ++i) {
            if (m_metrics.burndown.at(i).date <= today) {
                refIdx = i;
            }
        }
        const SprintBurndownPoint& refPt = m_metrics.burndown.at(refIdx);
        const bool overCapacity = (m_metrics.capacityHours > 0.0 && m_metrics.estimatedHours > m_metrics.capacityHours);
        const bool behindIdeal = (refPt.actualRemaining > refPt.idealRemaining + 0.05);
        const bool overCapacityOrBehind = overCapacity || behindIdeal;

        const SemanticStyle idealSt = semanticStyle(SemanticTone::SteelBlue, pal);
        const SemanticStyle actualSt = semanticStyle(
            overCapacityOrBehind ? SemanticTone::Crimson : SemanticTone::MintGreen, pal);
        const SemanticStyle todaySt = semanticStyle(SemanticTone::Amber, pal);

        const QColor idealColor = dark ? idealSt.iconFill : idealSt.bg;
        const QColor actualColor = dark ? actualSt.iconFill : actualSt.bg;
        const QColor todayColor = dark ? todaySt.iconFill : todaySt.bg;

        // Horizontal dashed gridlines & Y-axis labels (0h, mid, max)
        p.setRenderHint(QPainter::Antialiasing, false);
        const int gridSteps = (plotH >= 110.0) ? 4 : 2;
        for (int i = 0; i <= gridSteps; ++i) {
            const double frac = static_cast<double>(i) / static_cast<double>(gridSteps);
            const double y = m_plotRect.bottom() - frac * m_plotRect.height();

            if (i > 0) {
                QPen gPen(gridCol, 1.0, Qt::DashLine);
                p.setPen(gPen);
                p.drawLine(QPointF(m_plotRect.left(), y), QPointF(m_plotRect.right(), y));
            }

            // Label 0h, mid, and max (plus quarter ticks if plenty of vertical space)
            const bool isPrimaryTick = (i == 0 || i == gridSteps || (gridSteps == 4 && i == 2));
            if (isPrimaryTick) {
                const QString lbl = formatHoursCompact(maxVal * frac);
                p.setPen(textCol);
                p.drawText(QRectF(inner.left() + 2, y - fm.height() / 2.0, leftPad - 8, fm.height()),
                           Qt::AlignRight | Qt::AlignVCenter, lbl);
            }
        }

        // Crisp axis lines
        p.setPen(QPen(axisCol, 1.0, Qt::SolidLine));
        p.drawLine(m_plotRect.topLeft(), m_plotRect.bottomLeft());
        p.drawLine(m_plotRect.bottomLeft(), m_plotRect.bottomRight());

        auto xForIndex = [&](int idx) -> double {
            if (m_metrics.burndown.size() <= 1) {
                return m_plotRect.center().x();
            }
            const double frac = static_cast<double>(idx) / static_cast<double>(m_metrics.burndown.size() - 1);
            return m_plotRect.left() + frac * m_plotRect.width();
        };
        auto yForVal = [&](double val) -> double {
            const double clamped = std::clamp(val, 0.0, maxVal);
            return m_plotRect.bottom() - (clamped / maxVal) * m_plotRect.height();
        };

        // X-axis date ticks (MM-dd, intelligently decimated to prevent overlap)
        const int nPts = static_cast<int>(m_metrics.burndown.size());
        const int sampleTickW = fm.horizontalAdvance(QStringLiteral("00-00")) + 12;
        const int maxTicks = std::max(2, static_cast<int>(std::floor(m_plotRect.width() / std::max(24, sampleTickW))));
        const int tickStep = std::max(1, static_cast<int>(std::ceil(static_cast<double>(std::max(1, nPts - 1)) /
                                                                    static_cast<double>(std::max(1, maxTicks - 1)))));

        double lastLabelRight = -1e9;
        for (int i = 0; i < nPts; ++i) {
            const bool isFirst = (i == 0);
            const bool isLast = (i == nPts - 1);
            if (!isFirst && !isLast && (i % tickStep != 0)) {
                continue;
            }
            const double x = xForIndex(i);
            const QString dateStr = m_metrics.burndown.at(i).date.toString(QStringLiteral("MM-dd"));
            const int tw = fm.horizontalAdvance(dateStr);
            double drawLeft = x - tw / 2.0;
            if (isFirst) {
                drawLeft = std::max(drawLeft, m_plotRect.left() - 2.0);
            } else if (isLast) {
                drawLeft = std::min(drawLeft, m_plotRect.right() - tw + 2.0);
            }
            if (drawLeft < lastLabelRight + 6.0) {
                continue;
            }

            p.setPen(QPen(axisCol, 1.0));
            p.drawLine(QPointF(x, m_plotRect.bottom()), QPointF(x, m_plotRect.bottom() + 3.0));
            p.setPen(textCol);
            p.drawText(QRectF(drawLeft, m_plotRect.bottom() + 4.0, tw + 2.0, fm.height()),
                       Qt::AlignCenter, dateStr);
            lastLabelRight = drawLeft + tw;
        }

        // Subtle vertical "Today" marker if today falls within [firstDate, lastDate]
        const QDate firstDate = m_metrics.burndown.first().date;
        const QDate lastDate = m_metrics.burndown.last().date;
        if (firstDate.isValid() && lastDate.isValid() && today >= firstDate && today <= lastDate) {
            const qint64 spanDays = std::max<qint64>(1, firstDate.daysTo(lastDate));
            const double frac = (firstDate == lastDate)
                ? 0.5
                : static_cast<double>(firstDate.daysTo(today)) / static_cast<double>(spanDays);
            const double tx = m_plotRect.left() + frac * m_plotRect.width();

            QPen todayPen(todayColor, 1.2, Qt::DotLine);
            p.setPen(todayPen);
            p.drawLine(QPointF(tx, m_plotRect.top()), QPointF(tx, m_plotRect.bottom()));

            const QString todayLbl = QCoreApplication::translate("plm::SprintBurndownWidget", "Today");
            const int tlw = fm.horizontalAdvance(todayLbl);
            const double lblX = std::clamp(tx - tlw / 2.0, m_plotRect.left() + 2.0, m_plotRect.right() - tlw - 2.0);
            p.setPen(todayColor);
            p.drawText(QRectF(lblX, m_plotRect.top() + 1.0, tlw + 4.0, fm.height()),
                       Qt::AlignLeft | Qt::AlignTop, todayLbl);
        }

        // Hover vertical crosshair
        m_burndownScreenPoints.reserve(nPts);
        for (int i = 0; i < nPts; ++i) {
            m_burndownScreenPoints.append(QPointF(xForIndex(i), yForVal(m_metrics.burndown.at(i).actualRemaining)));
        }

        if (m_hoverIndex >= 0 && m_hoverIndex < nPts) {
            const double hx = m_burndownScreenPoints.at(m_hoverIndex).x();
            QColor crossCol = pal.color(QPalette::Highlight);
            crossCol.setAlpha(150);
            p.setPen(QPen(crossCol, 1.0, Qt::DashLine));
            p.drawLine(QPointF(hx, m_plotRect.top()), QPointF(hx, m_plotRect.bottom()));
        }

        // Lines (antialiased)
        p.setRenderHint(QPainter::Antialiasing, true);

        // Ideal Remaining line (2px dashed)
        if (nPts >= 2) {
            QPolygonF idealPoly;
            idealPoly.reserve(nPts);
            for (int i = 0; i < nPts; ++i) {
                idealPoly << QPointF(xForIndex(i), yForVal(m_metrics.burndown.at(i).idealRemaining));
            }
            QPen idealPen(idealColor, 2.0, Qt::DashLine, Qt::FlatCap, Qt::MiterJoin);
            p.setPen(idealPen);
            p.drawPolyline(idealPoly);
        }

        // Actual Remaining line (2.5px solid)
        if (nPts >= 2) {
            QPolygonF actualPoly;
            actualPoly.reserve(nPts);
            for (int i = 0; i < nPts; ++i) {
                actualPoly << m_burndownScreenPoints.at(i);
            }
            QPen actualPen(actualColor, 2.5, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
            p.setPen(actualPen);
            p.drawPolyline(actualPoly);
        }

        // Crisp 5x5 square markers on Actual points (and 7x7 highlight on hovered node)
        p.setRenderHint(QPainter::Antialiasing, false);
        for (int i = 0; i < nPts; ++i) {
            const QPointF pt = m_burndownScreenPoints.at(i);
            const bool isHovered = (i == m_hoverIndex);
            const int half = isHovered ? 3 : 2;
            const QRect markerRect(static_cast<int>(std::round(pt.x())) - half,
                                   static_cast<int>(std::round(pt.y())) - half,
                                   half * 2 + 1,
                                   half * 2 + 1);
            if (isHovered) {
                p.fillRect(markerRect.adjusted(-1, -1, 1, 1), pal.color(QPalette::Highlight));
                p.fillRect(markerRect, actualColor);
                p.setPen(QPen(pal.color(QPalette::Base), 1.0));
                p.drawRect(markerRect);
            } else {
                p.fillRect(markerRect, actualColor);
                p.setPen(QPen(actualSt.bevelDark, 1.0));
                p.drawRect(markerRect);
            }
        }

        // Compact top-right legend inside the chart canvas (-- Ideal, — Actual)
        const QString idealLbl = QCoreApplication::translate("plm::SprintBurndownWidget", "Ideal");
        const QString actualLbl = QCoreApplication::translate("plm::SprintBurndownWidget", "Actual");
        const int idealTextW = fm.horizontalAdvance(idealLbl);
        const int actualTextW = fm.horizontalAdvance(actualLbl);

        const int legY = inner.top() + topPad / 2;
        int rx = inner.right() - rightPad;

        // Actual entry
        rx -= actualTextW;
        p.setPen(textCol);
        p.drawText(rx, legY + fm.ascent() / 2 - 1, actualLbl);
        rx -= 18;
        p.setPen(QPen(actualColor, 2.5, Qt::SolidLine));
        p.drawLine(rx, legY, rx + 14, legY);

        // Spacing between entries
        rx -= 12;

        // Ideal entry
        rx -= idealTextW;
        p.setPen(textCol);
        p.drawText(rx, legY + fm.ascent() / 2 - 1, idealLbl);
        rx -= 18;
        p.setPen(QPen(idealColor, 2.0, Qt::DashLine));
        p.drawLine(rx, legY, rx + 14, legY);
    }

    void paintVelocity(QPainter& p, const QRect& inner, const QPalette& pal) {
        m_velocityBarRects.clear();
        m_plotRect = QRectF();

        const QColor textCol = pal.color(QPalette::Text);
        const QColor mutedCol = pal.color(QPalette::PlaceholderText);
        const QColor axisCol = pal.color(QPalette::Dark);
        QColor gridCol = pal.color(QPalette::Mid);
        gridCol.setAlpha(130);
        const bool dark = pal.color(QPalette::Base).lightness() < 128;

        if (m_velocityEntries.isEmpty()) {
            p.setPen(mutedCol);
            p.drawText(inner.adjusted(14, 10, -14, -10),
                       Qt::AlignCenter | Qt::TextWordWrap,
                       QCoreApplication::translate(
                           "plm::SprintBurndownWidget",
                           "No sprints available to display team velocity."));
            return;
        }

        QFont axisFont = font();
        axisFont.setPointSizeF(std::max(7.5, axisFont.pointSizeF() - 1.0));
        p.setFont(axisFont);
        const QFontMetrics fm(axisFont);

        int maxPts = 0;
        double sumPts = 0.0;
        for (const auto& e : m_velocityEntries) {
            maxPts = std::max(maxPts, e.points);
            sumPts += static_cast<double>(e.points);
        }
        const double avgPts = sumPts / static_cast<double>(m_velocityEntries.size());
        const double axisMax = computeNiceAxisCeiling(std::max(1.0, static_cast<double>(maxPts) * 1.15));

        const int maxYLabelW = std::max(fm.horizontalAdvance(formatPointsCompact(axisMax) + QStringLiteral(" pt")),
                                        fm.horizontalAdvance(QStringLiteral("0")));
        const int leftPad = std::max(38, maxYLabelW + 10);
        const int rightPad = 14;
        const int topPad = 24;

        const int nBars = static_cast<int>(m_velocityEntries.size());
        const double estPlotW = std::max(40.0, static_cast<double>(inner.width() - leftPad - rightPad));
        const double slotW = estPlotW / static_cast<double>(nBars);
        const bool rotateLabels = (slotW < 54.0);
        const int bottomPad = rotateLabels ? std::max(34, fm.height() + 20) : std::max(22, fm.height() + 10);

        const double plotW = std::max(40.0, static_cast<double>(inner.width() - leftPad - rightPad));
        const double plotH = std::max(40.0, static_cast<double>(inner.height() - topPad - bottomPad));
        m_plotRect = QRectF(inner.left() + leftPad, inner.top() + topPad, plotW, plotH);

        // Horizontal dashed gridlines & Y ticks
        p.setRenderHint(QPainter::Antialiasing, false);
        const int gridSteps = (plotH >= 100.0) ? 4 : 2;
        for (int i = 0; i <= gridSteps; ++i) {
            const double frac = static_cast<double>(i) / static_cast<double>(gridSteps);
            const double y = m_plotRect.bottom() - frac * m_plotRect.height();

            if (i > 0) {
                p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
                p.drawLine(QPointF(m_plotRect.left(), y), QPointF(m_plotRect.right(), y));
            }
            const bool isPrimary = (i == 0 || i == gridSteps || (gridSteps == 4 && i == 2));
            if (isPrimary) {
                p.setPen(textCol);
                p.drawText(QRectF(inner.left() + 2, y - fm.height() / 2.0, leftPad - 8, fm.height()),
                           Qt::AlignRight | Qt::AlignVCenter,
                           formatPointsCompact(axisMax * frac));
            }
        }

        // Crisp axes
        p.setPen(QPen(axisCol, 1.0, Qt::SolidLine));
        p.drawLine(m_plotRect.topLeft(), m_plotRect.bottomLeft());
        p.drawLine(m_plotRect.bottomLeft(), m_plotRect.bottomRight());

        // Classic 3D beveled Win95 bars (0px corners!)
        const SemanticStyle activeSt = semanticStyle(SemanticTone::SteelBlue, pal);
        const SemanticStyle normalSt = semanticStyle(SemanticTone::Teal, pal);
        const SemanticStyle avgSt = semanticStyle(SemanticTone::Amber, pal);
        const QColor avgColor = dark ? avgSt.iconFill : avgSt.bg;

        m_velocityBarRects.reserve(nBars);
        const double actualSlotW = m_plotRect.width() / static_cast<double>(nBars);
        const double barW = std::clamp(actualSlotW * 0.62, 10.0, 44.0);

        for (int i = 0; i < nBars; ++i) {
            const VelocityEntry& e = m_velocityEntries.at(i);
            const SemanticStyle& st = e.isActive ? activeSt : normalSt;

            const double cx = m_plotRect.left() + (static_cast<double>(i) + 0.5) * actualSlotW;
            const double barH = (e.points > 0)
                ? std::max(3.0, (static_cast<double>(e.points) / axisMax) * m_plotRect.height())
                : 0.0;
            const QRect barRect(static_cast<int>(std::round(cx - barW / 2.0)),
                                static_cast<int>(std::round(m_plotRect.bottom() - barH)),
                                std::max(4, static_cast<int>(std::round(barW))),
                                static_cast<int>(std::round(barH)));
            m_velocityBarRects.append(QRectF(barRect));

            if (barRect.height() > 0) {
                p.fillRect(barRect, st.bg);

                // Classic Win95 3D raised bevel: top/left light, bottom/right dark
                p.setPen(QPen(st.bevelLight, 1.0));
                p.drawLine(barRect.bottomLeft(), barRect.topLeft());
                p.drawLine(barRect.topLeft(), barRect.topRight());

                p.setPen(QPen(st.bevelDark, 1.0));
                p.drawLine(barRect.topRight(), barRect.bottomRight());
                p.drawLine(barRect.bottomLeft(), barRect.bottomRight());

                if (i == m_hoverIndex) {
                    p.setPen(QPen(pal.color(QPalette::Highlight), 1.0));
                    p.drawRect(barRect.adjusted(-1, -1, 1, 0));
                }
            }

            // Value label on top of bar
            const QString valStr = QString::number(e.points);
            const int valY = std::max(inner.top() + 2, barRect.top() - fm.height() - 2);
            p.setPen(textCol);
            p.drawText(QRectF(cx - actualSlotW / 2.0, valY, actualSlotW, fm.height()),
                       Qt::AlignHCenter | Qt::AlignBottom, valStr);

            // X-axis sprint name label (truncated or angled)
            if (rotateLabels) {
                p.save();
                p.translate(cx, m_plotRect.bottom() + 4.0);
                p.rotate(-25.0);
                const QString shortLbl = fm.elidedText(e.name, Qt::ElideRight, 58);
                p.setPen(textCol);
                p.drawText(QRectF(-56.0, 0.0, 58.0, fm.height()), Qt::AlignRight | Qt::AlignVCenter, shortLbl);
                p.restore();
            } else {
                const QString elided = fm.elidedText(e.name, Qt::ElideRight, std::max(16, static_cast<int>(actualSlotW) - 4));
                p.setPen(textCol);
                p.drawText(QRectF(cx - actualSlotW / 2.0, m_plotRect.bottom() + 3.0, actualSlotW, fm.height()),
                           Qt::AlignHCenter | Qt::AlignTop, elided);
            }
        }

        // Horizontal dashed average velocity line (Amber)
        if (avgPts > 0.0) {
            const double avgY = m_plotRect.bottom() - (std::clamp(avgPts, 0.0, axisMax) / axisMax) * m_plotRect.height();
            p.setPen(QPen(avgColor, 2.0, Qt::DashLine));
            p.drawLine(QPointF(m_plotRect.left(), avgY), QPointF(m_plotRect.right(), avgY));

            const QString avgLbl = QCoreApplication::translate("plm::SprintBurndownWidget", "Avg: %1 pt")
                .arg(avgPts, 0, 'f', 1);
            const int aw = fm.horizontalAdvance(avgLbl);
            p.setPen(avgColor);
            const int legY = inner.top() + topPad / 2;
            p.drawText(inner.right() - rightPad - aw, legY + fm.ascent() / 2 - 1, avgLbl);
            p.setPen(QPen(avgColor, 2.0, Qt::DashLine));
            p.drawLine(inner.right() - rightPad - aw - 18, legY,
                       inner.right() - rightPad - aw - 4, legY);
        }
    }

    SprintBurndownWidget::Mode m_mode = SprintBurndownWidget::Mode::Burndown;
    Sprint m_sprint;
    SprintMetrics m_metrics;
    QString m_activeSprintName;
    QList<VelocityEntry> m_velocityEntries;

    QRectF m_plotRect;
    QList<QPointF> m_burndownScreenPoints;
    QList<QRectF> m_velocityBarRects;
    int m_hoverIndex = -1;
};

// ---------------------------------------------------------------------------
// SprintBurndownWidget
// ---------------------------------------------------------------------------
SprintBurndownWidget::SprintBurndownWidget(QWidget* parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("SprintBurndownWidget"));
    setMinimumHeight(155);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto* rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(4);

    // Compact native top bar: Title on left, exclusive Burndown / Velocity toggles on right
    auto* topBar = new QHBoxLayout();
    topBar->setContentsMargins(0, 0, 0, 0);
    topBar->setSpacing(6);

    m_titleLabel = new QLabel(tr("Sprint Burndown (Hours)"), this);
    m_titleLabel->setFont(AppSettings::makeBoldFont(m_titleLabel->font()));
    topBar->addWidget(m_titleLabel);
    topBar->addStretch(1);

    m_modeGroup = new QButtonGroup(this);
    m_modeGroup->setExclusive(true);

    m_burndownBtn = new QPushButton(tr("Burndown"), this);
    m_burndownBtn->setObjectName(QStringLiteral("SprintChartBurndownBtn"));
    m_burndownBtn->setCheckable(true);
    m_burndownBtn->setChecked(true);
    m_burndownBtn->setAutoDefault(false);
    m_burndownBtn->setDefault(false);

    m_velocityBtn = new QPushButton(tr("Velocity"), this);
    m_velocityBtn->setObjectName(QStringLiteral("SprintChartVelocityBtn"));
    m_velocityBtn->setCheckable(true);
    m_velocityBtn->setAutoDefault(false);
    m_velocityBtn->setDefault(false);

    m_modeGroup->addButton(m_burndownBtn, static_cast<int>(Mode::Burndown));
    m_modeGroup->addButton(m_velocityBtn, static_cast<int>(Mode::Velocity));

    topBar->addWidget(m_burndownBtn);
    topBar->addWidget(m_velocityBtn);
    rootLay->addLayout(topBar);

    m_canvas = new SprintBurndownCanvas(this);
    m_canvas->setObjectName(QStringLiteral("SprintBurndownCanvas"));
    rootLay->addWidget(m_canvas, 1);

    connect(m_modeGroup, &QButtonGroup::idClicked, this, [this](int id) {
        setMode(static_cast<Mode>(id));
    });

    updateHeaderAndCanvas();
}

void SprintBurndownWidget::setSprintMetrics(const Sprint& sprint, const SprintMetrics& metrics) {
    m_sprint = sprint;
    m_metrics = metrics;
    updateHeaderAndCanvas();
}

void SprintBurndownWidget::setVelocityData(const QList<Sprint>& sprints,
                                           const QMap<QString, int>& velocityBySprint,
                                           const QString& activeSprintName) {
    m_sprints = sprints;
    m_velocityBySprint = velocityBySprint;
    m_activeSprintName = activeSprintName;
    updateHeaderAndCanvas();
}

void SprintBurndownWidget::clear() {
    m_sprint = Sprint{};
    m_metrics = SprintMetrics{};
    m_sprints.clear();
    m_velocityBySprint.clear();
    m_activeSprintName.clear();
    updateHeaderAndCanvas();
}

void SprintBurndownWidget::setMode(Mode mode) {
    const bool changed = (m_mode != mode);
    m_mode = mode;

    if (m_burndownBtn) m_burndownBtn->setChecked(m_mode == Mode::Burndown);
    if (m_velocityBtn) m_velocityBtn->setChecked(m_mode == Mode::Velocity);

    updateHeaderAndCanvas();
    if (changed) {
        emit modeChanged(m_mode);
    }
}

void SprintBurndownWidget::updateHeaderAndCanvas() {
    if (m_titleLabel) {
        if (m_mode == Mode::Burndown) {
            const QString spName = !m_sprint.name.isEmpty() ? m_sprint.name : m_metrics.sprintName;
            if (!spName.isEmpty()) {
                m_titleLabel->setText(tr("Sprint Burndown (Hours) — %1").arg(spName));
            } else {
                m_titleLabel->setText(tr("Sprint Burndown (Hours)"));
            }
        } else {
            m_titleLabel->setText(tr("Team Velocity (Story Points)"));
        }
    }

    if (m_canvas) {
        m_canvas->setState(m_mode, m_sprint, m_metrics, m_sprints, m_velocityBySprint, m_activeSprintName);
    }
}

} // namespace plm
