#pragma once

#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"

#include <QDate>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

namespace plm {

struct AutoTagConfig {
    bool enabled = true;
    bool overdue = true;
    bool dueSoon = true;
    int dueSoonDays = 3;
    bool blocked = true;
    bool highRisk = true;
    bool suspectLink = true;
    bool untraced = true;
    bool unassigned = true;
    bool stale = true;
    int staleDays = 14;
};

struct TagBadge {
    QString id;        // canonical key e.g. "overdue", "due_soon", "blocked", "high_risk", "suspect_link", "untraced", "unassigned", "stale", or manual tag text
    QString label;     // localized display label (QCoreApplication::translate("plm::AutoTagEngine", ...))
    QString tooltip;   // localized reason why auto-tag was applied
    bool isAuto = false;
    QString category;  // "danger", "warning", "blocked", "risk", "suspect", "untraced", "muted", "manual"
};

class AutoTagEngine {
public:
    static QList<TagBadge> evaluateWorkItem(const WorkItem& w,
                                            const AutoTagConfig& cfg,
                                            bool hasAnyLink = true,
                                            bool hasSuspectLink = false,
                                            const QDate& today = QDate::currentDate());

    static QList<TagBadge> evaluateRequirement(const Requirement& r,
                                               const AutoTagConfig& cfg,
                                               bool hasAnyLink = true,
                                               bool hasSuspectLink = false,
                                               const QDate& today = QDate::currentDate());

    static QList<TagBadge> evaluateTestCase(const TestCase& tc,
                                            const AutoTagConfig& cfg,
                                            bool hasAnyLink = true,
                                            bool hasSuspectLink = false,
                                            const QDate& today = QDate::currentDate());

    static QList<TagBadge> evaluateFmeaItem(const FmeaItem& f,
                                            const AutoTagConfig& cfg,
                                            bool hasAnyLink = true,
                                            bool hasSuspectLink = false,
                                            const QDate& today = QDate::currentDate());

    static QList<TagBadge> evaluateFmeaMitigation(const FmeaMitigation& m,
                                                  const AutoTagConfig& cfg,
                                                  bool hasAnyLink = true,
                                                  bool hasSuspectLink = false,
                                                  const QDate& today = QDate::currentDate());

    static QList<TagBadge> evaluateMilestone(const Milestone& m,
                                             const AutoTagConfig& cfg,
                                             const QDate& today = QDate::currentDate());

    static QList<TagBadge> mergeTags(const QStringList& manualTags,
                                     const QList<TagBadge>& autoTags);

    static QString toPlainText(const QList<TagBadge>& badges);
    static QString toFilterText(const QList<TagBadge>& badges);
    static QStringList allAutoTagLabels(const AutoTagConfig& cfg);
};

} // namespace plm

Q_DECLARE_METATYPE(plm::TagBadge)
