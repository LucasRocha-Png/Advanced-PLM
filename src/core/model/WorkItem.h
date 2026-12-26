#pragma once

#include "CommonTypes.h"

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace plm {

inline QStringList safeWorkItemTypes() {
    return {
        QStringLiteral("Epic"),
        QStringLiteral("Feature"),
        QStringLiteral("Story"),
        QStringLiteral("Task"),
        QStringLiteral("Defect"),
        QStringLiteral("ChangeRequest")
    };
}

inline QString workItemTypeDisplayName(const QString& code) {
    if (code == QLatin1String("Epic") || code == QLatin1String("PortfolioEpic"))
        return QCoreApplication::translate("plm::Core", "Epic");
    if (code == QLatin1String("Feature") || code == QLatin1String("Capability"))
        return QCoreApplication::translate("plm::Core", "Feature");
    if (code == QLatin1String("Story") || code == QLatin1String("Enabler"))
        return QCoreApplication::translate("plm::Core", "Story");
    if (code == QLatin1String("Task"))
        return QCoreApplication::translate("plm::Core", "Task");
    if (code == QLatin1String("Defect") || code == QLatin1String("Bug"))
        return QCoreApplication::translate("plm::Core", "Defect");
    if (code == QLatin1String("ChangeRequest") || code == QLatin1String("ECR") || code == QLatin1String("ECO"))
        return QCoreApplication::translate("plm::Core", "Change Request");
    return code;
}

inline QStringList workItemPriorities() {
    return {
        QStringLiteral("P1-Critical"),
        QStringLiteral("P2-High"),
        QStringLiteral("P3-Medium"),
        QStringLiteral("P4-Low")
    };
}

inline QStringList workItemSeverities() {
    return {
        QStringLiteral("Blocker"),
        QStringLiteral("Critical"),
        QStringLiteral("Major"),
        QStringLiteral("Minor"),
        QStringLiteral("Trivial")
    };
}

inline QStringList workItemResolutions() {
    return {
        QStringLiteral("Unresolved"),
        QStringLiteral("Fixed"),
        QStringLiteral("WontFix"),
        QStringLiteral("Duplicate"),
        QStringLiteral("WorksAsDesigned"),
        QStringLiteral("Invalid")
    };
}

struct WorkItem {
    // Identification & Hierarchy
    QString id;
    QString workItemType = QStringLiteral("Task");
    QString summary;
    QString parentId;
    QString phaseId;
    QString milestoneId;
    QString version = QStringLiteral("1.0");

    // Engineering classification
    QString discipline = QStringLiteral("System");
    QString subsystem;
    QString filedAgainst;
    QString foundIn;

    // Lifecycle & severity
    QString status = QStringLiteral("New");
    QString resolution = QStringLiteral("Unresolved");
    QString priority = QStringLiteral("P3-Medium");
    QString severity = QStringLiteral("Major");

    // Iteration & Priority Score
    QString pi;
    QString sprint;
    QString targetRelease;
    int storyPoints = 0;
    WsjfScore wsjf;

    // Effort & schedule tracking
    QString owner;
    QString creator;
    QStringList reviewers;
    double estimatedHours = 0.0;
    double spentHours = 0.0;
    double remainingHours = 0.0;
    int percentComplete = 0;
    QString startDate;
    QString dueDate;
    QString createdAt;
    QString updatedAt;

    // Technical content & audit
    QString description;
    QList<AcceptanceCriterion> acceptanceCriteria;
    QString technicalNotes;
    QString stepsToReproduce;
    QString environment;
    QString rootCause;
    QString correctiveAction;
    QStringList tags;
    QMap<QString, QString> customFields;
    QList<CommentEntry> comments;
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata (not persisted in YAML)
    QString projectPath;
};

} // namespace plm
