#pragma once

#include "core/model/LifecycleArtifacts.h"
#include "core/model/WorkItem.h"

#include <QDate>
#include <QList>
#include <QMap>
#include <QString>

namespace plm {

class WorkspaceService;

struct SprintBurndownPoint {
    QDate date;
    double idealRemaining = 0.0;
    double actualRemaining = 0.0;
};

struct SprintMetrics {
    QString sprintId;
    QString sprintName;
    int totalItems = 0;
    int completedItems = 0;
    int blockedItems = 0;
    int totalPoints = 0;
    int completedPoints = 0;
    double capacityHours = 0.0;
    double estimatedHours = 0.0;
    double spentHours = 0.0;
    double remainingHours = 0.0;
    double completionPercent = 0.0;
    QList<SprintBurndownPoint> burndown;
};

class SprintMetricsService {
public:
    static bool isCompletedStatus(const QString& status);
    static bool isBlockedStatus(const QString& status);

    static SprintMetrics computeSprintMetrics(const Sprint& sprint,
                                              const QList<WorkItem>& items);

    static QMap<QString, int> computeVelocityBySprint(const QList<Sprint>& sprints,
                                                      const QList<WorkItem>& items);

    static int rolloverUnfinishedItems(WorkspaceService& ws,
                                       const QString& projectPath,
                                       const QString& fromSprintName,
                                       const QString& toSprintName,
                                       bool includeSubprojects = true);
};

} // namespace plm
