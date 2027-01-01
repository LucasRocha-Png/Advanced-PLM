#pragma once

#include "CommonTypes.h"

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace plm {

inline QStringList milestoneTypes() {
    return {
        QStringLiteral("Gate"),
        QStringLiteral("Release"),
        QStringLiteral("Delivery"),
        QStringLiteral("Compliance")
    };
}

inline QString milestoneTypeDisplayName(const QString& code) {
    if (code == QLatin1String("Gate"))       return QCoreApplication::translate("plm::Core", "Stage Gate / Review");
    if (code == QLatin1String("Release"))    return QCoreApplication::translate("plm::Core", "Product / Baseline Release");
    if (code == QLatin1String("Delivery"))   return QCoreApplication::translate("plm::Core", "Customer / Hardware Delivery");
    if (code == QLatin1String("Compliance")) return QCoreApplication::translate("plm::Core", "Regulatory / Certification Audit");
    return code;
}

inline QString milestoneTypeShortDescription(const QString& code) {
    if (code == QLatin1String("Gate"))
        return QCoreApplication::translate("plm::Core", "Formal engineering stage-gate review (e.g., SRR, PDR, CDR, TRR) authorizing transition to the next phase.");
    if (code == QLatin1String("Release"))
        return QCoreApplication::translate("plm::Core", "Controlled hardware, firmware, or documentation baseline release milestone.");
    if (code == QLatin1String("Delivery"))
        return QCoreApplication::translate("plm::Core", "Scheduled shipment or handover of prototypes, assemblies, or deliverables to stakeholders or customers.");
    if (code == QLatin1String("Compliance"))
        return QCoreApplication::translate("plm::Core", "External audit, scrutineering, type approval, or regulatory certification deadline.");
    return {};
}

struct PhaseChecklistItem {
    QString id;
    QString category = QStringLiteral("exit"); // "entry" or "exit"
    QString text;
    bool checked = false;
    QString owner;
    QString notes;
    QString evidenceArtifactId;
};

struct ReadinessRule {
    QString id;
    QString metric;
    QString label;
    int threshold = 1;
};

struct ReadinessResult {
    QString ruleId;
    QString label;
    QString metric;
    int actualValue = 0;
    int threshold = 0;
    bool met = false;
    QString detail;
};

struct GateReview {
    QString gateCode;
    QString title;
    QString status = QStringLiteral("NotStarted"); // NotStarted, InPreparation, ReadyForReview, PassedWithWaivers, Completed
    QString reviewDate;
    QStringList reviewers;
    QString waiverNotes;
    QString minutesWikiRef;
};

struct LifecyclePhase {
    QString id;
    QString code;
    QString name;
    int order = 0;
    QString objective;
    QString guidanceNotes;
    QStringList recommendedActions;
    GateReview gateReview;
    QList<PhaseChecklistItem> checklist;
    QList<ReadinessRule> readinessRules;
};

struct LifecycleConfig {
    bool enabled = true;
    QString templateName = QStringLiteral("nasa_se");
    QString currentPhaseId;
    QString enforcementMode = QStringLiteral("advisory"); // "advisory" or "strict_gate"
};

struct Milestone {
    QString id;
    QString title;
    QString phaseId;
    QString gateCode;
    QString milestoneType = QStringLiteral("Gate"); // Gate, Release, Delivery, Compliance
    QString targetDate; // YYYY-MM-DD
    QString status = QStringLiteral("Planned"); // Planned, Active, AtRisk, Completed, Missed
    QString owner;
    QString description;
    QStringList tags;
    QString createdAt;
    QString updatedAt;

    // Runtime metadata
    QString projectPath;
};

struct Sprint {
    QString id;
    QString name;
    QString goal;
    QString startDate; // YYYY-MM-DD
    QString endDate;   // YYYY-MM-DD
    QString status = QStringLiteral("Planned"); // Planned, Active, Closed
    double capacityHours = 40.0;
    QString phaseId;
    QString milestoneId;
    QString createdAt;
    QString updatedAt;
    QStringList tags;
    QList<ArtifactLink> links;

    // Runtime metadata
    QString projectPath;
};

struct BaselineEntry {
    QString artifactId;
    QString projectPath;
    QString artifactType;
    QString title;
    QString version;
    QString status;
    QString contentSha256;
    QString priority;
    QString owner;
    int linkCount = 0;
};

struct Baseline {
    QString id;
    QString name;
    QString description;
    QString createdAt;
    QString createdBy;
    QString phaseId;
    QString milestoneId;
    QList<BaselineEntry> entries;

    // Runtime metadata
    QString projectPath;
};

struct BaselineDiffItem {
    QString artifactId;
    QString artifactType;
    QString title;
    QString changeType; // "Added", "Removed", "Modified"
    QString oldVersion;
    QString newVersion;
    QString oldStatus;
    QString newStatus;
    QStringList changedFields;
};

struct BaselineDiff {
    QString baseLabel;
    QString targetLabel;
    QList<BaselineDiffItem> items;
    int unchangedCount = 0;
};

} // namespace plm
