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

    // Rich Markdown Gate Review Minutes generator with live index metrics & [[ID]] links
    static QString generateGateMinutesMarkdown(const LifecyclePhase& phase,
                                               const QList<ReadinessResult>& readiness,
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
                                           const QString& projectPathFilter = {},
                                           bool includeSubprojects = true);

    static BaselineDiff diffBaselines(const Baseline& base, const Baseline& target);
    static BaselineDiff diffBaselineAgainstCurrent(const Baseline& base,
                                                   const SqliteIndex& index,
                                                   const QString& projectPathFilter = {},
                                                   bool includeSubprojects = true);
};

} // namespace plm
