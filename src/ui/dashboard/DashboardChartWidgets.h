#pragma once

#include <QColor>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>

namespace plm {

// ---------------------------------------------------------------------------
// 1. Line / Area Chart (Sprint Burndown: Ideal dashed vs. Actual solid+area)
// ---------------------------------------------------------------------------
struct LineChartPoint {
    QString label;
    double idealValue = 0.0;
    double actualValue = 0.0;
    QString tooltip;
};

class LineAreaChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit LineAreaChartWidget(QWidget* parent = nullptr);

    void setSeries(const QList<LineChartPoint>& points,
                   const QString& yUnit = {},
                   const QString& idealLegend = {},
                   const QString& actualLegend = {});
    void setEmptyMessage(const QString& msg);

    QSize minimumSizeHint() const override { return QSize(80, 140); }
    QSize sizeHint() const override { return QSize(360, 210); }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QList<LineChartPoint> m_points;
    QString m_yUnit;
    QString m_idealLegend;
    QString m_actualLegend;
    QString m_emptyMessage;
    int m_hoverIndex = -1;
    QRectF m_plotRect;
};

// ---------------------------------------------------------------------------
// 2. Bar Chart (Vertical with optional average line, OR Horizontal labeled bars)
// ---------------------------------------------------------------------------
struct BarChartItem {
    QString key;
    QString label;
    double value = 0.0;
    QColor color;
    QString tooltip;
};

class BarChartWidget : public QWidget {
    Q_OBJECT
public:
    enum class Orientation { Vertical, Horizontal };

    explicit BarChartWidget(Orientation orient = Orientation::Vertical, QWidget* parent = nullptr);

    void setOrientation(Orientation orient);
    void setItems(const QList<BarChartItem>& items, bool showAverageLine = false, const QString& unitSuffix = {});
    void setEmptyMessage(const QString& msg);

    QSize minimumSizeHint() const override { return QSize(80, 130); }
    QSize sizeHint() const override { return QSize(340, 200); }

signals:
    void barClicked(const QString& key);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    Orientation m_orient = Orientation::Vertical;
    QList<BarChartItem> m_items;
    bool m_showAverage = false;
    QString m_unitSuffix;
    QString m_emptyMessage;
    int m_hoverIndex = -1;
    QList<QRectF> m_barRects;
};

// ---------------------------------------------------------------------------
// 3. Donut Chart (Test Execution Status, Work Distribution, Req Coverage)
// ---------------------------------------------------------------------------
struct DonutSlice {
    QString key;
    QString label;
    double value = 0.0;
    QColor color;
};

class DonutChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit DonutChartWidget(QWidget* parent = nullptr);

    void setSlices(const QList<DonutSlice>& slices,
                   const QString& centerBigText = {},
                   const QString& centerSubText = {});
    void setEmptyMessage(const QString& msg);

    QSize minimumSizeHint() const override { return QSize(80, 140); }
    QSize sizeHint() const override { return QSize(340, 200); }

signals:
    void sliceClicked(const QString& key);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    int hitTest(const QPoint& pos) const;

    QList<DonutSlice> m_slices;
    QString m_centerBig;
    QString m_centerSub;
    QString m_emptyMessage;
    int m_hoverIndex = -1;
    QRectF m_donutRect;
    QList<QRectF> m_legendRects;
};

// ---------------------------------------------------------------------------
// 4. FMEA 10x10 Risk Matrix Heatmap (Severity 1..10 x Occurrence 1..10)
// ---------------------------------------------------------------------------
class RiskMatrixHeatmapWidget : public QWidget {
    Q_OBJECT
public:
    explicit RiskMatrixHeatmapWidget(QWidget* parent = nullptr);

    // counts[sev][occ] for sev in [1..10], occ in [1..10]
    void setCellCounts(const int counts[11][11], const QString tooltips[11][11] = nullptr);

    QSize minimumSizeHint() const override { return QSize(100, 180); }
    QSize sizeHint() const override { return QSize(320, 270); }

signals:
    void cellClicked(int severity, int occurrence);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QPair<int, int> hitCell(const QPoint& pos) const;

    int m_counts[11][11] = {};
    QString m_tooltips[11][11];
    QRectF m_gridRect;
    int m_hoverSev = 0;
    int m_hoverOcc = 0;
};

} // namespace plm
