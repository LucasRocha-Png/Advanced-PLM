#pragma once

#include "CommonTypes.h"

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace plm {

inline QStringList testCaseStatuses() {
    return {
        QStringLiteral("Draft"),
        QStringLiteral("ReadyForReview"),
        QStringLiteral("Approved"),
        QStringLiteral("Deprecated")
    };
}

inline QStringList testLevels() {
    return {
        QStringLiteral("Unit"),
        QStringLiteral("Integration"),
        QStringLiteral("System"),
        QStringLiteral("Acceptance"),
        QStringLiteral("TechInspection")
    };
}

inline QStringList testExecutionTypes() {
    return {
        QStringLiteral("Manual"),
        QStringLiteral("Automated"),
        QStringLiteral("HIL/Bench"),
        QStringLiteral("Track/Field")
    };
}

inline QString testExecutionTypeDisplayName(const QString& code) {
    if (code == QLatin1String("Manual"))      return QCoreApplication::translate("plm::Core", "Manual Procedure");
    if (code == QLatin1String("Automated"))   return QCoreApplication::translate("plm::Core", "Automated Script / CI");
    if (code == QLatin1String("HIL/Bench"))   return QCoreApplication::translate("plm::Core", "Laboratory Bench / Hardware-in-the-Loop");
    if (code == QLatin1String("Track/Field")) return QCoreApplication::translate("plm::Core", "Field / Track / Real Environment");
    return code;
}

inline QStringList testExecutionStatuses() {
    return {
        QStringLiteral("NotRun"),
        QStringLiteral("Pass"),
        QStringLiteral("Fail"),
        QStringLiteral("Blocked"),
        QStringLiteral("ConditionalPass")
    };
}

struct TestSuite {
    QString id;
    QString parentSuiteId;
    QString title;
    QString discipline = QStringLiteral("System");
    QString scope;
    QString owner;
    QString version = QStringLiteral("1.0");
    QString createdAt;
    QString updatedAt;

    // Runtime metadata
    QString projectPath;
};

struct TestStep {
    int stepNumber = 1;
    QString action;
    QString testData;
    QString expectedResult;
};

struct TestCase {
    QString id;
    QString suiteId;
    QString title;
    QString version = QStringLiteral("1.0");
    QString status = QStringLiteral("Draft");
    QString importance = QStringLiteral("Medium"); // High, Medium, Low
    QString testLevel = QStringLiteral("System");
    QString executionType = QStringLiteral("Manual");
    QString discipline = QStringLiteral("System");
    QString subsystem;

    QString preconditions;
    QStringList testEquipment;
    QString environmentalConditions;
    int estimatedDurationMin = 15;
    QString postconditions;
    QList<TestStep> steps;

    QString owner;
    QString createdAt;
    QString updatedAt;
    QStringList tags;
    QMap<QString, QString> typeFields; // Execution-method-specific attributes (Manual, Automated, HIL/Bench, Track/Field)
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata
    QString projectPath;
};

struct TestBuild {
    QString id;
    QString name;
    QString releaseDate;
    QString hardwareRev;
    QString firmwareRev;
    QString notes;
};

struct TestPlan {
    QString id;
    QString title;
    QString milestoneId;
    QString scope;
    QString entryCriteria;
    QString exitCriteria;
    QList<TestBuild> builds;
    QStringList testCaseIds;
    QString owner;
    QString version = QStringLiteral("1.0");
    QString createdAt;
    QString updatedAt;
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata
    QString projectPath;
};

struct TestStepResult {
    int stepNumber = 1;
    QString status = QStringLiteral("NotRun");
    QString actualResult;
    QString measuredValue;
    QString notes;
};

struct TestExecution {
    QString id;
    QString testPlanId;
    QString testCaseId;
    QString testCaseVersion;
    QString buildId;
    QString executedBy;
    QString executedAt;
    int actualDurationMin = 0;
    QString uutId; // Tested Unit / Serial Number
    QString environmentUsed;
    QString overallStatus = QStringLiteral("NotRun");
    QList<TestStepResult> stepResults;
    QString summaryNotes;
    QString version = QStringLiteral("1.0");
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata
    QString projectPath;
};

} // namespace plm
