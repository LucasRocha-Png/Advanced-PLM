#pragma once

#include "CommonTypes.h"

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace plm {

inline QStringList requirementSpecDocTypes() {
    return {
        QStringLiteral("StRS"),
        QStringLiteral("SyRS"),
        QStringLiteral("HRS"),
        QStringLiteral("SRS"),
        QStringLiteral("Rules"),
        QStringLiteral("ICD")
    };
}

inline QString requirementSpecDocTypeDisplayName(const QString& code) {
    if (code == QLatin1String("StRS"))  return QCoreApplication::translate("plm::Core", "Stakeholder & User Needs");
    if (code == QLatin1String("SyRS"))  return QCoreApplication::translate("plm::Core", "System Requirements");
    if (code == QLatin1String("HRS"))   return QCoreApplication::translate("plm::Core", "Hardware Specification");
    if (code == QLatin1String("SRS"))   return QCoreApplication::translate("plm::Core", "Software / Firmware Specification");
    if (code == QLatin1String("Rules")) return QCoreApplication::translate("plm::Core", "Regulations & Standards Compliance");
    if (code == QLatin1String("ICD"))   return QCoreApplication::translate("plm::Core", "Interfaces Between Subsystems");
    return code;
}

inline QStringList requirementTypes() {
    return {
        QStringLiteral("Functional"),
        QStringLiteral("NonFunctional"),
        QStringLiteral("Safety"),
        QStringLiteral("Regulatory"),
        QStringLiteral("Performance"),
        QStringLiteral("Interface"),
        QStringLiteral("Environmental"),
        QStringLiteral("Manufacturing")
    };
}

inline QStringList requirementStatuses() {
    return {
        QStringLiteral("Draft"),
        QStringLiteral("InReview"),
        QStringLiteral("Approved"),
        QStringLiteral("Implemented"),
        QStringLiteral("Verified"),
        QStringLiteral("Rejected"),
        QStringLiteral("Obsolete")
    };
}

inline QStringList requirementPriorities() {
    return {
        QStringLiteral("Must"),
        QStringLiteral("Should"),
        QStringLiteral("Could"),
        QStringLiteral("Wont")
    };
}

inline QString requirementPriorityDisplayName(const QString& code) {
    if (code == QLatin1String("Must"))   return QCoreApplication::translate("plm::Core", "Mandatory (Must Have)");
    if (code == QLatin1String("Should")) return QCoreApplication::translate("plm::Core", "Important (Should Have)");
    if (code == QLatin1String("Could"))  return QCoreApplication::translate("plm::Core", "Desirable (Could Have)");
    if (code == QLatin1String("Wont"))   return QCoreApplication::translate("plm::Core", "Deferred (Not in Current Scope)");
    return code;
}

inline QStringList safetyIntegrityLevels() {
    return {
        QStringLiteral("N/A"),
        QStringLiteral("QM"),
        QStringLiteral("ASIL-A"),
        QStringLiteral("ASIL-B"),
        QStringLiteral("ASIL-C"),
        QStringLiteral("ASIL-D"),
        QStringLiteral("SIL-1"),
        QStringLiteral("SIL-2"),
        QStringLiteral("SIL-3"),
        QStringLiteral("SIL-4")
    };
}

inline QString safetyLevelDisplayName(const QString& code) {
    if (code == QLatin1String("N/A"))    return QCoreApplication::translate("plm::Core", "Not Safety-Related");
    if (code == QLatin1String("QM"))     return QCoreApplication::translate("plm::Core", "Standard Quality Managed");
    if (code == QLatin1String("ASIL-A")) return QCoreApplication::translate("plm::Core", "Automotive Safety Level A (Low)");
    if (code == QLatin1String("ASIL-B")) return QCoreApplication::translate("plm::Core", "Automotive Safety Level B (Medium)");
    if (code == QLatin1String("ASIL-C")) return QCoreApplication::translate("plm::Core", "Automotive Safety Level C (High)");
    if (code == QLatin1String("ASIL-D")) return QCoreApplication::translate("plm::Core", "Automotive Safety Level D (Highest)");
    if (code == QLatin1String("SIL-1"))  return QCoreApplication::translate("plm::Core", "Industrial Safety Level 1 (Low)");
    if (code == QLatin1String("SIL-2"))  return QCoreApplication::translate("plm::Core", "Industrial Safety Level 2 (Medium)");
    if (code == QLatin1String("SIL-3"))  return QCoreApplication::translate("plm::Core", "Industrial Safety Level 3 (High)");
    if (code == QLatin1String("SIL-4"))  return QCoreApplication::translate("plm::Core", "Industrial Safety Level 4 (Highest)");
    return code;
}

inline QStringList verificationMethodOptions() {
    return {
        QStringLiteral("Test"),
        QStringLiteral("Analysis"),
        QStringLiteral("Inspection"),
        QStringLiteral("Demonstration")
    };
}

struct RequirementSpec {
    QString id;
    QString parentSpecId;
    QString title;
    QString docType = QStringLiteral("SyRS");
    QString owner;
    QString description;
    QString version = QStringLiteral("1.0");
    QString createdAt;
    QString updatedAt;

    // Runtime metadata (not persisted in YAML)
    QString projectPath;
};

struct AcceptanceThreshold {
    QString target;
    QString tolerance;
    QString unit;
};

struct Requirement {
    QString id;
    QString specId;
    QString parentReqId; // Enables hierarchical tree & numbered document structure (1.0 -> 1.1 -> 1.1.1)
    QString itemKind = QStringLiteral("Requirement"); // "Heading" (section title) or "Requirement"
    QString title;
    QString version = QStringLiteral("1.0");
    QString baseline;
    QString status = QStringLiteral("Draft");

    QString reqType = QStringLiteral("Functional");
    QString discipline = QStringLiteral("System");
    QString subsystem;
    QString priority = QStringLiteral("Must");
    QString riskLevel = QStringLiteral("Medium"); // Low, Medium, High
    QString safetyLevel = QStringLiteral("N/A");

    // Detailed engineering content
    QString statement;
    QString rationale;
    QString assumptions;
    QString sourceReference;
    AcceptanceThreshold acceptanceThreshold;
    QStringList verificationMethods = {QStringLiteral("Test")};

    // Governance
    QString owner;
    QString approver;
    QString approvedAt;
    QString createdAt;
    QString updatedAt;
    QStringList tags;
    QMap<QString, QString> typeFields; // Category-specific engineering attributes (Safety, Interface, Regulatory, etc.)
    QList<CommentEntry> comments;
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata (not persisted in YAML)
    QString projectPath;
};

} // namespace plm
