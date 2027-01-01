#include "ui/dashboard/DashboardChartWidgets.h"
#include "ui/common/SemanticPalette.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace plm {

// ===========================================================================
// 1. LineAreaChartWidget (Sprint Burndown)
// ===========================================================================
LineAreaChartWidget::LineAreaChartWidget(QWidget* parent)
    : QWidget(parent) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void LineAreaChartWidget::setSeries(const QList<LineChartPoint>& points,
                                    const QString& yUnit,
                                    const QString& idealLegend,
                                    const QString& actualLegend) {
    m_points = points;
    m_yUnit = yUnit;
    m_idealLegend = idealLegend.isEmpty() ? tr("Ideal") : idealLegend;
    m_actualLegend = actualLegend.isEmpty() ? tr("Actual") : actualLegend;
    m_hoverIndex = -1;
    update();
}

void LineAreaChartWidget::setEmptyMessage(const QString& msg) {
    m_emptyMessage = msg;
    update();
}

void LineAreaChartWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    const QColor textCol = pal.color(QPalette::WindowText);
    const QColor mutedCol = pal.color(QPalette::PlaceholderText);
    QColor gridCol = pal.color(QPalette::Mid);
    gridCol.setAlpha(95);

    if (m_points.isEmpty()) {
        p.setPen(mutedCol);
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                   m_emptyMessage.isEmpty() ? tr("No data available.") : m_emptyMessage);
        return;
    }

    const int leftPad = 42;
    const int rightPad = 14;
    const int topPad = 26;
    const int bottomPad = 28;
    m_plotRect = QRectF(leftPad, topPad,
                        std::max(40, width() - leftPad - rightPad),
                        std::max(40, height() - topPad - bottomPad));

    double maxVal = 1.0;
    for (const auto& pt : m_points) {
        maxVal = std::max({maxVal, pt.idealValue, pt.actualValue});
    }
    // Nice rounded ceiling
    const double step = std::pow(10.0, std::floor(std::log10(maxVal)));
    maxVal = std::ceil(maxVal / step) * step;
    if (maxVal < 1.0) maxVal = 1.0;

    // Legend at top-right
    const SemanticStyle actualStyle = semanticStyle(SemanticTone::SteelBlue, pal);
    const QColor actualCol = actualStyle.iconFill;
    QColor idealCol = mutedCol;
    idealCol.setAlpha(200);

    QFont smallFont = font();
    smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
    p.setFont(smallFont);

    const int legY = 12;
    int legX = width() - rightPad;
    const QFontMetrics fm(smallFont);
    const int actW = fm.horizontalAdvance(m_actualLegend);
    legX -= actW;
    p.setPen(textCol);
    p.drawText(legX, legY + 3, m_actualLegend);
    legX -= 18;
    p.setPen(QPen(actualCol, 2.2));
    p.drawLine(legX, legY, legX + 14, legY);

    legX -= 14;
    const int idealW = fm.horizontalAdvance(m_idealLegend);
    legX -= idealW;
    p.setPen(textCol);
    p.drawText(legX, legY + 3, m_idealLegend);
    legX -= 18;
    p.setPen(QPen(idealCol, 1.6, Qt::DashLine));
    p.drawLine(legX, legY, legX + 14, legY);

    // Horizontal gridlines & Y ticks
    const int ticks = 4;
    for (int i = 0; i <= ticks; ++i) {
        const double frac = static_cast<double>(i) / ticks;
        const double y = m_plotRect.bottom() - frac * m_plotRect.height();
        p.setPen(QPen(gridCol, 1.0));
        p.drawLine(QPointF(m_plotRect.left(), y), QPointF(m_plotRect.right(), y));

        const double v = maxVal * frac;
        const QString lbl = (std::abs(v - std::round(v)) < 0.05)
            ? QString::number(static_cast<int>(std::round(v)))
            : QString::number(v, 'f', 1);
        p.setPen(mutedCol);
        p.drawText(QRectF(2, y - 8, leftPad - 6, 16), Qt::AlignRight | Qt::AlignVCenter, lbl);
    }

    auto pointPos = [&](int idx, double val) -> QPointF {
        const double xFrac = (m_points.size() > 1)
            ? static_cast<double>(idx) / static_cast<double>(m_points.size() - 1)
            : 0.5;
        const double x = m_plotRect.left() + xFrac * m_plotRect.width();
        const double y = m_plotRect.bottom() - (std::clamp(val, 0.0, maxVal) / maxVal) * m_plotRect.height();
        return QPointF(x, y);
    };

    // Actual filled area
    if (m_points.size() >= 2) {
        QPainterPath area;
        area.moveTo(pointPos(0, 0.0));
        for (int i = 0; i < m_points.size(); ++i) {
            area.lineTo(pointPos(i, m_points[i].actualValue));
        }
        area.lineTo(pointPos(static_cast<int>(m_points.size()) - 1, 0.0));
        area.closeSubpath();
        QColor fill = actualCol;
        fill.setAlpha(45);
        p.fillPath(area, fill);
    }

    // Ideal dashed polyline
    QPainterPath idealPath;
    for (int i = 0; i < m_points.size(); ++i) {
        const QPointF pt = pointPos(i, m_points[i].idealValue);
        if (i == 0) idealPath.moveTo(pt);
        else idealPath.lineTo(pt);
    }
    p.setPen(QPen(idealCol, 1.6, Qt::DashLine));
    p.drawPath(idealPath);

    // Actual solid polyline
    QPainterPath actualPath;
    for (int i = 0; i < m_points.size(); ++i) {
        const QPointF pt = pointPos(i, m_points[i].actualValue);
        if (i == 0) actualPath.moveTo(pt);
        else actualPath.lineTo(pt);
    }
    p.setPen(QPen(actualCol, 2.2));
    p.drawPath(actualPath);

    // Points & X-axis labels (stride to prevent overlap)
    const int maxLabels = std::max(2, static_cast<int>(m_plotRect.width() / 62.0));
    const int stride = std::max(1, static_cast<int>(std::ceil(static_cast<double>(m_points.size()) / maxLabels)));
    for (int i = 0; i < m_points.size(); ++i) {
        const QPointF pt = pointPos(i, m_points[i].actualValue);
        const bool hovered = (i == m_hoverIndex);
        if (hovered) {
            p.setPen(QPen(pal.color(QPalette::Highlight), 1.0, Qt::DotLine));
            p.drawLine(QPointF(pt.x(), m_plotRect.top()), QPointF(pt.x(), m_plotRect.bottom()));
        }
        if (m_points.size() <= 20 || hovered) {
            p.setPen(QPen(pal.color(QPalette::Base), 1.2));
            p.setBrush(hovered ? pal.color(QPalette::Highlight) : actualCol);
            p.drawEllipse(pt, hovered ? 4.5 : 3.0, hovered ? 4.5 : 3.0);
        }
        if (i % stride == 0 || i == m_points.size() - 1) {
            p.setPen(mutedCol);
            p.drawText(QRectF(pt.x() - 30, m_plotRect.bottom() + 4, 60, 18),
                       Qt::AlignCenter, m_points[i].label);
        }
    }
}

void LineAreaChartWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_points.isEmpty() || !m_plotRect.contains(event->position())) {
        if (m_hoverIndex != -1) {
            m_hoverIndex = -1;
            update();
        }
        return;
    }
    const double frac = (event->position().x() - m_plotRect.left()) / std::max(1.0, m_plotRect.width());
    const int idx = std::clamp(static_cast<int>(std::round(frac * (m_points.size() - 1))),
                               0, static_cast<int>(m_points.size()) - 1);
    if (idx != m_hoverIndex) {
        m_hoverIndex = idx;
        update();
    }
    const auto& pt = m_points[idx];
    const QString tip = pt.tooltip.isEmpty()
        ? QStringLiteral("%1\n%2: %3 %5\n%4: %6 %5")
              .arg(pt.label, m_idealLegend, QString::number(pt.idealValue, 'f', 1),
                   m_actualLegend, m_yUnit, QString::number(pt.actualValue, 'f', 1))
        : pt.tooltip;
    QToolTip::showText(event->globalPosition().toPoint(), tip, this);
}

void LineAreaChartWidget::leaveEvent(QEvent*) {
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        update();
    }
}

// ===========================================================================
// 2. BarChartWidget (Vertical / Horizontal)
// ===========================================================================
BarChartWidget::BarChartWidget(Orientation orient, QWidget* parent)
    : QWidget(parent)
    , m_orient(orient) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void BarChartWidget::setOrientation(Orientation orient) {
    m_orient = orient;
    update();
}

void BarChartWidget::setItems(const QList<BarChartItem>& items, bool showAverageLine, const QString& unitSuffix) {
    m_items = items;
    m_showAverage = showAverageLine;
    m_unitSuffix = unitSuffix;
    m_hoverIndex = -1;
    update();
}

void BarChartWidget::setEmptyMessage(const QString& msg) {
    m_emptyMessage = msg;
    update();
}

void BarChartWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    const QColor textCol = pal.color(QPalette::WindowText);
    const QColor mutedCol = pal.color(QPalette::PlaceholderText);
    QColor gridCol = pal.color(QPalette::Mid);
    gridCol.setAlpha(90);

    m_barRects.clear();
    if (m_items.isEmpty()) {
        p.setPen(mutedCol);
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                   m_emptyMessage.isEmpty() ? tr("No data available.") : m_emptyMessage);
        return;
    }

    QFont smallFont = font();
    smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
    p.setFont(smallFont);
    const QFontMetrics fm(smallFont);

    double maxVal = 1.0;
    double sumVal = 0.0;
    for (const auto& it : m_items) {
        maxVal = std::max(maxVal, it.value);
        sumVal += it.value;
    }
    const double avgVal = sumVal / std::max(1, static_cast<int>(m_items.size()));

    if (m_orient == Orientation::Vertical) {
        const int leftPad = 38;
        const int rightPad = 14;
        const int topPad = 20;
        const int bottomPad = 28;
        const QRectF plot(leftPad, topPad,
                          std::max(40, width() - leftPad - rightPad),
                          std::max(40, height() - topPad - bottomPad));

        for (int i = 0; i <= 4; ++i) {
            const double frac = i / 4.0;
            const double y = plot.bottom() - frac * plot.height();
            p.setPen(QPen(gridCol, 1.0));
            p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            p.setPen(mutedCol);
            p.drawText(QRectF(2, y - 8, leftPad - 6, 16), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(static_cast<int>(std::round(maxVal * frac))));
        }

        const double slotW = plot.width() / m_items.size();
        const double barW = std::clamp(slotW * 0.62, 10.0, 56.0);
        const QColor fallbackCol = semanticStyle(SemanticTone::Teal, pal).iconFill;

        for (int i = 0; i < m_items.size(); ++i) {
            const auto& it = m_items[i];
            const double cx = plot.left() + (i + 0.5) * slotW;
            const double h = (it.value / maxVal) * plot.height();
            const QRectF r(cx - barW / 2.0, plot.bottom() - h, barW, std::max(2.0, h));
            m_barRects.append(r);

            QColor col = it.color.isValid() ? it.color : fallbackCol;
            if (i == m_hoverIndex) col = col.lighter(115);
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawRoundedRect(r, 3.0, 3.0);

            p.setPen(textCol);
            const QString valTxt = QString::number(static_cast<int>(std::round(it.value)));
            p.drawText(QRectF(cx - 24, r.top() - 16, 48, 15), Qt::AlignCenter, valTxt);

            p.setPen(mutedCol);
            const QString elided = fm.elidedText(it.label, Qt::ElideRight, std::max(24, static_cast<int>(slotW - 4)));
            p.drawText(QRectF(cx - slotW / 2.0, plot.bottom() + 4, slotW, 18), Qt::AlignCenter, elided);
        }

        if (m_showAverage && m_items.size() > 1) {
            const double avgY = plot.bottom() - (avgVal / maxVal) * plot.height();
            const QColor avgCol = semanticStyle(SemanticTone::Amber, pal).bg;
            p.setPen(QPen(avgCol, 1.6, Qt::DashLine));
            p.drawLine(QPointF(plot.left(), avgY), QPointF(plot.right(), avgY));
            p.setPen(avgCol);
            p.drawText(QRectF(plot.right() - 80, avgY - 16, 78, 15), Qt::AlignRight | Qt::AlignVCenter,
                       tr("Avg: %1").arg(QString::number(avgVal, 'f', 1)));
        }
    } else {
        // Horizontal bars
        const int labelColW = std::clamp(width() / 3, 78, 145);
        const int valColW = 46;
        const int topPad = 8;
        const int bottomPad = 8;
        const int rowH = std::clamp((height() - topPad - bottomPad) / std::max(1, static_cast<int>(m_items.size())), 18, 30);
        const double maxBarW = std::max(30, width() - labelColW - valColW - 18);
        const QColor fallbackCol = semanticStyle(SemanticTone::SteelBlue, pal).iconFill;

        for (int i = 0; i < m_items.size(); ++i) {
            const auto& it = m_items[i];
            const double y = topPad + i * rowH;
            if (y + rowH > height()) break;

            const QString elided = fm.elidedText(it.label, Qt::ElideRight, labelColW - 8);
            p.setPen(textCol);
            p.drawText(QRectF(4, y, labelColW - 8, rowH), Qt::AlignRight | Qt::AlignVCenter, elided);

            const double bw = std::max(3.0, (it.value / maxVal) * maxBarW);
            const QRectF trackRect(labelColW + 4, y + 4, maxBarW, rowH - 8);
            QColor trackCol = pal.color(QPalette::AlternateBase);
            p.setPen(Qt::NoPen);
            p.setBrush(trackCol);
            p.drawRoundedRect(trackRect, 3.0, 3.0);

            const QRectF barRect(labelColW + 4, y + 4, bw, rowH - 8);
            m_barRects.append(QRectF(4, y, width() - 8, rowH));
            QColor col = it.color.isValid() ? it.color : fallbackCol;
            if (i == m_hoverIndex) col = col.lighter(115);
            p.setBrush(col);
            p.drawRoundedRect(barRect, 3.0, 3.0);

            p.setPen(mutedCol);
            const QString valTxt = QString::number(static_cast<int>(std::round(it.value))) + m_unitSuffix;
            p.drawText(QRectF(labelColW + maxBarW + 8, y, valColW, rowH), Qt::AlignLeft | Qt::AlignVCenter, valTxt);
        }
    }
}

void BarChartWidget::mouseMoveEvent(QMouseEvent* event) {
    int hit = -1;
    for (int i = 0; i < m_barRects.size(); ++i) {
        if (m_barRects[i].contains(event->position())) {
            hit = i;
            break;
        }
    }
    if (hit != m_hoverIndex) {
        m_hoverIndex = hit;
        setCursor(hit >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    if (hit >= 0 && hit < m_items.size()) {
        const auto& it = m_items[hit];
        const QString tip = it.tooltip.isEmpty()
            ? QStringLiteral("%1: %2%3").arg(it.label, QString::number(it.value, 'g', 4), m_unitSuffix)
            : it.tooltip;
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    }
}

void BarChartWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && m_hoverIndex >= 0 && m_hoverIndex < m_items.size()) {
        emit barClicked(m_items[m_hoverIndex].key);
    }
    QWidget::mouseReleaseEvent(event);
}

void BarChartWidget::leaveEvent(QEvent*) {
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        setCursor(Qt::ArrowCursor);
        update();
    }
}

// ===========================================================================
// 3. DonutChartWidget
// ===========================================================================
DonutChartWidget::DonutChartWidget(QWidget* parent)
    : QWidget(parent) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void DonutChartWidget::setSlices(const QList<DonutSlice>& slices,
                                 const QString& centerBigText,
                                 const QString& centerSubText) {
    m_slices = slices;
    m_centerBig = centerBigText;
    m_centerSub = centerSubText;
    m_hoverIndex = -1;
    update();
}

void DonutChartWidget::setEmptyMessage(const QString& msg) {
    m_emptyMessage = msg;
    update();
}

void DonutChartWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    const QColor textCol = pal.color(QPalette::WindowText);
    const QColor mutedCol = pal.color(QPalette::PlaceholderText);

    double total = 0.0;
    for (const auto& s : m_slices) total += std::max(0.0, s.value);

    m_legendRects.clear();
    if (m_slices.isEmpty() || total <= 0.0) {
        p.setPen(mutedCol);
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                   m_emptyMessage.isEmpty() ? tr("No data available.") : m_emptyMessage);
        return;
    }

    const bool sideLegend = width() >= 250;
    const int legendW = sideLegend ? std::clamp(width() * 44 / 100, 110, 185) : 0;
    const int availW = width() - legendW - 16;
    const int availH = height() - 16;
    const double dia = std::max(60.0, static_cast<double>(std::min(availW, availH)));
    m_donutRect = QRectF(8 + (availW - dia) / 2.0, 8 + (availH - dia) / 2.0, dia, dia);

    const double ringThickness = std::clamp(dia * 0.24, 14.0, 30.0);
    QRectF arcRect = m_donutRect.adjusted(ringThickness / 2.0, ringThickness / 2.0,
                                          -ringThickness / 2.0, -ringThickness / 2.0);

    double startAngle = 90.0;
    for (int i = 0; i < m_slices.size(); ++i) {
        const auto& s = m_slices[i];
        if (s.value <= 0.0) continue;
        const double span = -(s.value / total) * 360.0;
        QColor col = s.color.isValid() ? s.color : semanticStyle(SemanticTone::SteelBlue, pal).bg;
        if (i == m_hoverIndex) col = col.lighter(118);

        QPen pen(col, i == m_hoverIndex ? ringThickness + 3.0 : ringThickness, Qt::SolidLine, Qt::FlatCap);
        p.setPen(pen);
        p.drawArc(arcRect, static_cast<int>(std::round(startAngle * 16.0)),
                  static_cast<int>(std::round(span * 16.0)));
        startAngle += span;
    }

    // Center KPI text
    QFont bigFont = font();
    bigFont.setBold(true);
    bigFont.setPointSizeF(std::clamp(dia * 0.14, 10.0, 18.0));
    p.setFont(bigFont);
    p.setPen(textCol);
    const QString bigTxt = m_centerBig.isEmpty() ? QString::number(static_cast<int>(std::round(total))) : m_centerBig;
    p.drawText(m_donutRect.adjusted(0, -8, 0, -4), Qt::AlignCenter, bigTxt);

    if (!m_centerSub.isEmpty()) {
        QFont subFont = font();
        subFont.setPointSizeF(std::max(7.5, font().pointSizeF() - 1.0));
        p.setFont(subFont);
        p.setPen(mutedCol);
        p.drawText(m_donutRect.adjusted(4, 16, -4, 0), Qt::AlignCenter, m_centerSub);
    }

    // Side legend
    if (sideLegend) {
        QFont legFont = font();
        legFont.setPointSizeF(std::max(7.5, legFont.pointSizeF() - 0.5));
        p.setFont(legFont);
        const QFontMetrics fm(legFont);

        const int lx = width() - legendW - 4;
        const int rowH = 20;
        const int startY = std::max(8, (height() - static_cast<int>(m_slices.size()) * rowH) / 2);
        for (int i = 0; i < m_slices.size(); ++i) {
            const auto& s = m_slices[i];
            const int y = startY + i * rowH;
            QRectF rowRect(lx, y, legendW, rowH);
            m_legendRects.append(rowRect);
            if (i == m_hoverIndex) {
                QColor hl = pal.color(QPalette::Highlight);
                hl.setAlpha(45);
                p.fillRect(rowRect, hl);
            }
            p.setPen(Qt::NoPen);
            p.setBrush(s.color);
            p.drawRoundedRect(QRectF(lx + 2, y + 5, 10, 10), 2.0, 2.0);

            const int pct = static_cast<int>(std::round((s.value * 100.0) / total));
            const QString rightTxt = QStringLiteral("%1 (%2%)").arg(static_cast<int>(std::round(s.value))).arg(pct);
            const int rightW = fm.horizontalAdvance(rightTxt) + 4;
            p.setPen(textCol);
            const QString nameTxt = fm.elidedText(s.label, Qt::ElideRight, std::max(24, legendW - rightW - 18));
            p.drawText(QRectF(lx + 16, y, legendW - rightW - 18, rowH), Qt::AlignLeft | Qt::AlignVCenter, nameTxt);
            p.setPen(mutedCol);
            p.drawText(QRectF(lx + legendW - rightW, y, rightW, rowH), Qt::AlignRight | Qt::AlignVCenter, rightTxt);
        }
    }
}

int DonutChartWidget::hitTest(const QPoint& pos) const {
    for (int i = 0; i < m_legendRects.size(); ++i) {
        if (m_legendRects[i].contains(pos)) return i;
    }
    const QPointF c = m_donutRect.center();
    const double dx = pos.x() - c.x();
    const double dy = pos.y() - c.y();
    const double r = std::hypot(dx, dy);
    const double outerR = m_donutRect.width() / 2.0;
    const double innerR = outerR * 0.5;
    if (r < innerR || r > outerR) return -1;

    double total = 0.0;
    for (const auto& s : m_slices) total += std::max(0.0, s.value);
    if (total <= 0.0) return -1;

    // Angle clockwise starting from 12 o'clock (0..360)
    double deg = std::atan2(dx, -dy) * 180.0 / M_PI;
    if (deg < 0.0) deg += 360.0;

    double acc = 0.0;
    for (int i = 0; i < m_slices.size(); ++i) {
        const double span = (std::max(0.0, m_slices[i].value) / total) * 360.0;
        if (deg >= acc && deg <= acc + span) return i;
        acc += span;
    }
    return -1;
}

void DonutChartWidget::mouseMoveEvent(QMouseEvent* event) {
    const int hit = hitTest(event->position().toPoint());
    if (hit != m_hoverIndex) {
        m_hoverIndex = hit;
        setCursor(hit >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    if (hit >= 0 && hit < m_slices.size()) {
        double total = 0.0;
        for (const auto& s : m_slices) total += std::max(0.0, s.value);
        const int pct = total > 0 ? static_cast<int>(std::round((m_slices[hit].value * 100.0) / total)) : 0;
        QToolTip::showText(event->globalPosition().toPoint(),
                           QStringLiteral("%1: %2 (%3%)").arg(m_slices[hit].label)
                               .arg(static_cast<int>(std::round(m_slices[hit].value)))
                               .arg(pct),
                           this);
    }
}

void DonutChartWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && m_hoverIndex >= 0 && m_hoverIndex < m_slices.size()) {
        emit sliceClicked(m_slices[m_hoverIndex].key);
    }
    QWidget::mouseReleaseEvent(event);
}

void DonutChartWidget::leaveEvent(QEvent*) {
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        setCursor(Qt::ArrowCursor);
        update();
    }
}

// ===========================================================================
// 4. RiskMatrixHeatmapWidget (FMEA 10x10 Severity x Occurrence)
// ===========================================================================
RiskMatrixHeatmapWidget::RiskMatrixHeatmapWidget(QWidget* parent)
    : QWidget(parent) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void RiskMatrixHeatmapWidget::setCellCounts(const int counts[11][11], const QString tooltips[11][11]) {
    for (int s = 0; s <= 10; ++s) {
        for (int o = 0; o <= 10; ++o) {
            m_counts[s][o] = counts[s][o];
            m_tooltips[s][o] = tooltips ? tooltips[s][o] : QString();
        }
    }
    update();
}

void RiskMatrixHeatmapWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    const bool dark = pal.color(QPalette::Base).lightness() < 128;
    const QColor textCol = pal.color(QPalette::WindowText);
    const QColor mutedCol = pal.color(QPalette::PlaceholderText);

    const int leftPad = 34;
    const int topPad = 8;
    const int rightPad = 8;
    const int bottomPad = 28;
    m_gridRect = QRectF(leftPad, topPad,
                        std::max(100, width() - leftPad - rightPad),
                        std::max(100, height() - topPad - bottomPad));

    const double cw = m_gridRect.width() / 10.0;
    const double ch = m_gridRect.height() / 10.0;

    QFont smallFont = font();
    smallFont.setPointSizeF(std::max(7.0, smallFont.pointSizeF() - 1.5));
    p.setFont(smallFont);

    auto zoneColor = [dark](int sev, int occ) -> QColor {
        const int prod = sev * occ;
        if (sev >= 9 || prod >= 56) {
            return dark ? QColor(145, 38, 38) : QColor(244, 154, 154);
        }
        if ((sev >= 7 && occ >= 4) || prod >= 30) {
            return dark ? QColor(158, 92, 24) : QColor(255, 204, 140);
        }
        if (prod >= 14) {
            return dark ? QColor(140, 122, 32) : QColor(255, 238, 158);
        }
        return dark ? QColor(36, 98, 56) : QColor(186, 232, 194);
    };

    for (int sev = 10; sev >= 1; --sev) {
        const int row = 10 - sev;
        const double y = m_gridRect.top() + row * ch;

        p.setPen(mutedCol);
        p.drawText(QRectF(14, y, leftPad - 18, ch), Qt::AlignRight | Qt::AlignVCenter, QString::number(sev));

        for (int occ = 1; occ <= 10; ++occ) {
            const int col = occ - 1;
            const double x = m_gridRect.left() + col * cw;
            const QRectF cell(x + 0.5, y + 0.5, cw - 1.0, ch - 1.0);

            QColor bg = zoneColor(sev, occ);
            if (sev == m_hoverSev && occ == m_hoverOcc) {
                bg = bg.lighter(dark ? 130 : 108);
            }
            p.setPen(QPen(pal.color(QPalette::Base), 1.0));
            p.setBrush(bg);
            p.drawRect(cell);

            const int cnt = m_counts[sev][occ];
            if (cnt > 0) {
                QFont bf = smallFont;
                bf.setBold(true);
                p.setFont(bf);
                p.setPen(contrastingTextColor(bg));
                p.drawText(cell, Qt::AlignCenter, QString::number(cnt));
                p.setFont(smallFont);
            }
        }
    }

    // X-axis occurrence labels
    p.setPen(mutedCol);
    for (int occ = 1; occ <= 10; ++occ) {
        const double x = m_gridRect.left() + (occ - 1) * cw;
        p.drawText(QRectF(x, m_gridRect.bottom() + 2, cw, 13), Qt::AlignCenter, QString::number(occ));
    }
    p.setPen(textCol);
    p.drawText(QRectF(m_gridRect.left(), m_gridRect.bottom() + 14, m_gridRect.width(), 14),
               Qt::AlignCenter, tr("Occurrence (1-10)"));

    // Rotated Y-axis label
    p.save();
    p.translate(10, m_gridRect.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-50, -8, 100, 16), Qt::AlignCenter, tr("Severity"));
    p.restore();
}

QPair<int, int> RiskMatrixHeatmapWidget::hitCell(const QPoint& pos) const {
    if (!m_gridRect.contains(pos)) return {0, 0};
    const int col = std::clamp(static_cast<int>((pos.x() - m_gridRect.left()) / (m_gridRect.width() / 10.0)), 0, 9);
    const int row = std::clamp(static_cast<int>((pos.y() - m_gridRect.top()) / (m_gridRect.height() / 10.0)), 0, 9);
    return {10 - row, col + 1};
}

void RiskMatrixHeatmapWidget::mouseMoveEvent(QMouseEvent* event) {
    const auto [sev, occ] = hitCell(event->position().toPoint());
    if (sev != m_hoverSev || occ != m_hoverOcc) {
        m_hoverSev = sev;
        m_hoverOcc = occ;
        setCursor((sev > 0 && m_counts[sev][occ] > 0) ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    if (sev > 0 && occ > 0) {
        const QString extra = m_tooltips[sev][occ];
        const QString tip = extra.isEmpty()
            ? tr("Severity %1 × Occurrence %2 — %3 item(s)").arg(sev).arg(occ).arg(m_counts[sev][occ])
            : tr("Severity %1 × Occurrence %2 (%3 item(s)):\n%4").arg(sev).arg(occ).arg(m_counts[sev][occ]).arg(extra);
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    }
}

void RiskMatrixHeatmapWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && m_hoverSev > 0 && m_hoverOcc > 0 && m_counts[m_hoverSev][m_hoverOcc] > 0) {
        emit cellClicked(m_hoverSev, m_hoverOcc);
    }
    QWidget::mouseReleaseEvent(event);
}

void RiskMatrixHeatmapWidget::leaveEvent(QEvent*) {
    if (m_hoverSev != 0 || m_hoverOcc != 0) {
        m_hoverSev = 0;
        m_hoverOcc = 0;
        setCursor(Qt::ArrowCursor);
        update();
    }
}

} // namespace plm
