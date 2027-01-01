#include "core/service/SprintMetricsService.h"
#include "core/service/WorkspaceService.h"

#include <algorithm>
#include <cmath>

namespace plm {
namespace {

bool itemMatchesSprint(const WorkItem& item, const Sprint& sprint) {
    if (item.sprint.isEmpty()) return false;
    if (!sprint.name.isEmpty() && item.sprint == sprint.name) return true;
    if (!sprint.id.isEmpty() && item.sprint == sprint.id) return true;
    return false;
}

QDate parseIsoDatePrefix(const QString& iso) {
    const QString trimmed = iso.trimmed();
    if (trimmed.size() < 10) return {};
    return QDate::fromString(trimmed.left(10), Qt::ISODate);
}

} // namespace

bool SprintMetricsService::isCompletedStatus(const QString& status) {
    return status.compare(QLatin1String("Resolved"), Qt::CaseInsensitive) == 0 ||
           status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0 ||
           status.compare(QLatin1String("Closed"), Qt::CaseInsensitive) == 0 ||
           status.compare(QLatin1String("Done"), Qt::CaseInsensitive) == 0;
}

bool SprintMetricsService::isBlockedStatus(const QString& status) {
    return status.compare(QLatin1String("Blocked"), Qt::CaseInsensitive) == 0;
}

SprintMetrics SprintMetricsService::computeSprintMetrics(const Sprint& sprint,
                                                         const QList<WorkItem>& items) {
    SprintMetrics m;
    m.sprintId = sprint.id;
    m.sprintName = sprint.name;
    m.capacityHours = std::max(0.0, sprint.capacityHours);

    QList<const WorkItem*> sprintItems;
    for (const auto& w : items) {
        if (!itemMatchesSprint(w, sprint)) continue;
        sprintItems.append(&w);

        ++m.totalItems;
        const int pts = std::max(0, w.storyPoints);
        m.totalPoints += pts;

        const double est = std::max(0.0, w.estimatedHours);
        const double spent = std::max(0.0, w.spentHours);
        m.estimatedHours += est;
        m.spentHours += spent;

        const bool completed = isCompletedStatus(w.status);
        if (completed) {
            ++m.completedItems;
            m.completedPoints += pts;
        } else {
            if (isBlockedStatus(w.status)) {
                ++m.blockedItems;
            }
            const double rem = (w.remainingHours > 0.0)
                ? w.remainingHours
                : std::max(0.0, est - spent);
            m.remainingHours += rem;
        }
    }

    if (m.totalPoints > 0) {
        m.completionPercent = (100.0 * static_cast<double>(m.completedPoints)) /
                              static_cast<double>(m.totalPoints);
    } else if (m.totalItems > 0) {
        m.completionPercent = (100.0 * static_cast<double>(m.completedItems)) /
                              static_cast<double>(m.totalItems);
    } else {
        m.completionPercent = 0.0;
    }

    // Build daily burndown series when sprint dates are valid
    const QDate startDate = parseIsoDatePrefix(sprint.startDate);
    const QDate endDate = parseIsoDatePrefix(sprint.endDate);
    if (startDate.isValid() && endDate.isValid() && startDate <= endDate) {
        const qint64 rawDays = startDate.daysTo(endDate);
        const int totalDays = static_cast<int>(std::min<qint64>(rawDays, 366));

        const bool usePoints = m.totalPoints > 0;
        const bool useHours = !usePoints && m.estimatedHours > 0.0;
        const double totalScope = usePoints
            ? static_cast<double>(m.totalPoints)
            : (useHours ? m.estimatedHours : static_cast<double>(m.totalItems));

        struct CompletedSlice {
            QDate doneDate;
            double weight = 0.0;
        };
        QList<CompletedSlice> completedSlices;
        for (const WorkItem* w : sprintItems) {
            if (!isCompletedStatus(w->status)) continue;
            const double weight = usePoints
                ? static_cast<double>(std::max(0, w->storyPoints))
                : (useHours ? std::max(0.0, w->estimatedHours) : 1.0);
            if (weight <= 0.0) continue;

            QDate doneDate = parseIsoDatePrefix(w->updatedAt);
            if (!doneDate.isValid()) {
                doneDate = parseIsoDatePrefix(w->dueDate);
            }
            if (!doneDate.isValid() || doneDate > endDate) {
                doneDate = endDate;
            }
            completedSlices.append({doneDate, weight});
        }

        m.burndown.reserve(totalDays + 1);
        for (int day = 0; day <= totalDays; ++day) {
            const QDate d = startDate.addDays(day);
            const double progress = (totalDays > 0)
                ? (static_cast<double>(day) / static_cast<double>(totalDays))
                : 1.0;

            double burned = 0.0;
            for (const auto& s : completedSlices) {
                if (s.doneDate <= d) {
                    burned += s.weight;
                }
            }

            SprintBurndownPoint pt;
            pt.date = d;
            pt.idealRemaining = std::max(0.0, totalScope * (1.0 - progress));
            pt.actualRemaining = std::max(0.0, totalScope - burned);
            m.burndown.append(pt);
        }
    }

    return m;
}

QMap<QString, int> SprintMetricsService::computeVelocityBySprint(const QList<Sprint>& sprints,
                                                                 const QList<WorkItem>& items) {
    QMap<QString, int> velocity;
    for (const auto& sp : sprints) {
        const QString key = !sp.name.isEmpty() ? sp.name : sp.id;
        if (key.isEmpty()) continue;
        const SprintMetrics metrics = computeSprintMetrics(sp, items);
        velocity.insert(key, metrics.completedPoints);
    }
    return velocity;
}

int SprintMetricsService::rolloverUnfinishedItems(WorkspaceService& ws,
                                                  const QString& projectPath,
                                                  const QString& fromSprintName,
                                                  const QString& toSprintName,
                                                  bool includeSubprojects) {
    const QString fromName = fromSprintName.trimmed();
    const QString toName = toSprintName.trimmed();
    if (fromName.isEmpty() || toName.isEmpty() || fromName == toName) {
        return 0;
    }

    int moved = 0;
    const QList<WorkItem> items = ws.collectWorkItems(projectPath, includeSubprojects);
    for (WorkItem w : items) {
        if (w.sprint != fromName) continue;
        if (isCompletedStatus(w.status)) continue;
        if (w.status.compare(QLatin1String("Deferred"), Qt::CaseInsensitive) == 0) continue;

        w.sprint = toName;
        if (ws.saveWorkItem(w.projectPath, w)) {
            ++moved;
        }
    }
    return moved;
}

} // namespace plm
