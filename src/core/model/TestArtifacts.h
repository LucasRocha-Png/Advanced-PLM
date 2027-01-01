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

inline QString testLevelDisplayName(const QString& code) {
    if (code == QLatin1String("Unit"))           return QCoreApplication::translate("plm::Core", "Unit");
    if (code == QLatin1String("Integration"))    return QCoreApplication::translate("plm::Core", "Integration");
    if (code == QLatin1String("System"))         return QCoreApplication::translate("plm::Core", "System");
    if (code == QLatin1String("Acceptance"))     return QCoreApplication::translate("plm::Core", "Acceptance");
    if (code == QLatin1String("TechInspection")) return QCoreApplication::translate("plm::Core", "Technical Inspection");
    return code;
}

inline QString testLevelShortDescription(const QString& code) {
    if (code == QLatin1String("Unit"))
        return QCoreApplication::translate("plm::Core", "Isolated verification of a single software module, circuit block, or component.");
    if (code == QLatin1String("Integration"))
        return QCoreApplication::translate("plm::Core", "Verification of interfaces, buses, and interactions between two or more integrated subsystems.");
    if (code == QLatin1String("System"))
        return QCoreApplication::translate("plm::Core", "End-to-end verification of the complete integrated system against system requirements.");
    if (code == QLatin1String("Acceptance"))
        return QCoreApplication::translate("plm::Core", "Formal customer, stakeholder, or operational readiness validation before release or delivery.");
    if (code == QLatin1String("TechInspection"))
        return QCoreApplication::translate("plm::Core", "Compliance scrutineering, safety audit, or physical technical inspection against governing rules.");
    return {};
}

inline QStringList testExecutionTypes() {
    return {
        QStringLiteral("Manual"),
        QStringLiteral("Automated"),
        QStringLiteral("SIL"),
        QStringLiteral("MIL"),
        QStringLiteral("HIL/Bench"),
        QStringLiteral("Track/Field")
    };
}

inline QString testExecutionTypeDisplayName(const QString& code) {
    if (code == QLatin1String("Manual"))      return QCoreApplication::translate("plm::Core", "Manual Procedure");
    if (code == QLatin1String("Automated"))   return QCoreApplication::translate("plm::Core", "Automated Script / CI");
    if (code == QLatin1String("SIL"))         return QCoreApplication::translate("plm::Core", "Software-in-the-Loop (SIL)");
    if (code == QLatin1String("MIL"))         return QCoreApplication::translate("plm::Core", "Model-in-the-Loop (MIL)");
    if (code == QLatin1String("HIL/Bench"))   return QCoreApplication::translate("plm::Core", "Laboratory Bench / Hardware-in-the-Loop");
    if (code == QLatin1String("Track/Field")) return QCoreApplication::translate("plm::Core", "Field / Track / Real Environment");
    return code;
}

inline QString testExecutionTypeShortDescription(const QString& code) {
    if (code == QLatin1String("Manual"))
        return QCoreApplication::translate("plm::Core", "Step-by-step operator procedure, visual inspection, or manual bench measurement.");
    if (code == QLatin1String("Automated"))
        return QCoreApplication::translate("plm::Core", "Scripted test runner or CI/CD pipeline suite with repeatable automated assertions.");
    if (code == QLatin1String("SIL"))
        return QCoreApplication::translate("plm::Core", "Compiled target firmware or software executed in a host simulator with virtualized I/O and fault injection.");
    if (code == QLatin1String("MIL"))
        return QCoreApplication::translate("plm::Core", "Control algorithm and plant model co-simulation (e.g., Simulink / Modelica) prior to code generation.");
    if (code == QLatin1String("HIL/Bench"))
        return QCoreApplication::translate("plm::Core", "Real hardware ECU or assembly tested on a laboratory bench or real-time HIL simulator rig.");
    if (code == QLatin1String("Track/Field"))
        return QCoreApplication::translate("plm::Core", "Operational verification on a proving ground, track, or real-world deployment environment.");
    return {};
}

inline QStringList testBuildStatuses() {
    return {
        QStringLiteral("Planned"),
        QStringLiteral("Active"),
        QStringLiteral("Frozen"),
        QStringLiteral("Archived")
    };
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
    QString hardwareRev;
    QString firmwareRev;
    QString releaseDate;
    QString notes;
    QString status = QStringLiteral("Active"); // Planned, Active, Frozen, Archived
    QString createdAt;
    QString updatedAt;
    QStringList tags;
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata
    QString projectPath;
};

struct TestPlan {
    QString id;
    QString title;
    QString milestoneId;
    QString scope;
    QString entryCriteria;
    QString exitCriteria;
    QStringList buildIds;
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
    QList<AttachmentRef> attachments;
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
