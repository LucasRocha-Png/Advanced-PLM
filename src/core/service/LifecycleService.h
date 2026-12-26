#pragma once

#include "core/model/LifecycleArtifacts.h"

#include <QList>
#include <QString>

namespace plm {

class SqliteIndex;

class LifecycleService {
public:
    static QStringList availableTemplates();
    static QList<LifecyclePhase> createTemplatePhases(const QString& templateName);

    // Non-blocking advisory evaluation of readiness rules against live SqliteIndex
    static QList<ReadinessResult> evaluateReadiness(const LifecyclePhase& phase,
                                                    const SqliteIndex& index,
                                                    const QString& projectPath = {});

    // Baselines: create snapshot from current index & compute diff between two snapshots
    static Baseline createBaselineSnapshot(const QString& id,
                                           const QString& name,
                                           const QString& description,
                                           const QString& createdBy,
                                           const QString& phaseId,
                                           const QString& milestoneId,
                                           const SqliteIndex& index,
                                           const QString& projectPathFilter = {});

    static BaselineDiff diffBaselines(const Baseline& base, const Baseline& target);
    static BaselineDiff diffBaselineAgainstCurrent(const Baseline& base,
                                                   const SqliteIndex& index,
                                                   const QString& projectPathFilter = {});
};

} // namespace plm
