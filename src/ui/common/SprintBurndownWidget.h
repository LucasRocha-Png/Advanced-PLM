#pragma once

#include "core/model/LifecycleArtifacts.h"
#include "core/service/SprintMetricsService.h"

#include <QList>
#include <QMap>
#include <QSize>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QLabel;
class QPushButton;

namespace plm {

class SprintBurndownCanvas;

class SprintBurndownWidget : public QWidget {
    Q_OBJECT

public:
    enum class Mode { Burndown, Velocity };

    explicit SprintBurndownWidget(QWidget* parent = nullptr);

    void setSprintMetrics(const Sprint& sprint, const SprintMetrics& metrics);
    void setVelocityData(const QList<Sprint>& sprints,
                         const QMap<QString, int>& velocityBySprint,
                         const QString& activeSprintName = {});
    void clear();

    void setMode(Mode mode);
    Mode mode() const { return m_mode; }

    QSize sizeHint() const override { return QSize(420, 195); }
    QSize minimumSizeHint() const override { return QSize(260, 155); }

signals:
    void modeChanged(plm::SprintBurndownWidget::Mode mode);

private:
    void updateHeaderAndCanvas();

    Mode m_mode = Mode::Burndown;
    Sprint m_sprint;
    SprintMetrics m_metrics;
    QList<Sprint> m_sprints;
    QMap<QString, int> m_velocityBySprint;
    QString m_activeSprintName;

    QLabel* m_titleLabel = nullptr;
    QButtonGroup* m_modeGroup = nullptr;
    QPushButton* m_burndownBtn = nullptr;
    QPushButton* m_velocityBtn = nullptr;
    SprintBurndownCanvas* m_canvas = nullptr;
};

} // namespace plm
