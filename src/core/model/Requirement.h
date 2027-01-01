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

inline QString requirementSpecDocTypeShortDescription(const QString& code) {
    if (code == QLatin1String("StRS"))
        return QCoreApplication::translate("plm::Core", "High-level operational needs, mission objectives, and stakeholder expectations (ISO 29148 StRS).");
    if (code == QLatin1String("SyRS"))
        return QCoreApplication::translate("plm::Core", "End-to-end system-level functional, performance, safety, and architectural requirements (SyRS).");
    if (code == QLatin1String("HRS"))
        return QCoreApplication::translate("plm::Core", "Electrical, mechanical, thermal, PCB, and physical component hardware requirements (HRS).");
    if (code == QLatin1String("SRS"))
        return QCoreApplication::translate("plm::Core", "Embedded firmware, control algorithms, state machines, and application software requirements (SRS).");
    if (code == QLatin1String("Rules"))
        return QCoreApplication::translate("plm::Core", "Mandatory legal, regulatory, certification, or competition rulebook compliance clauses.");
    if (code == QLatin1String("ICD"))
        return QCoreApplication::translate("plm::Core", "Mechanical, electrical, thermal, communication bus, and API boundary definitions between subsystems (ICD).");
    return {};
}

inline QStringList requirementTypes() {
    return {
        QStringLiteral("Functional"),
        QStringLiteral("NonFunctional"),
        QStringLiteral("Safety"),
        QStringLiteral("Security"),
        QStringLiteral("Regulatory"),
        QStringLiteral("Performance"),
        QStringLiteral("Interface"),
        QStringLiteral("Environmental"),
        QStringLiteral("Manufacturing")
    };
}

inline QString requirementTypeDisplayName(const QString& code) {
    if (code == QLatin1String("Functional"))    return QCoreApplication::translate("plm::Core", "Functional");
    if (code == QLatin1String("NonFunctional")) return QCoreApplication::translate("plm::Core", "Non-Functional / Quality");
    if (code == QLatin1String("Safety"))        return QCoreApplication::translate("plm::Core", "Functional Safety");
    if (code == QLatin1String("Security"))      return QCoreApplication::translate("plm::Core", "Cybersecurity / Security");
    if (code == QLatin1String("Regulatory"))    return QCoreApplication::translate("plm::Core", "Regulatory / Compliance");
    if (code == QLatin1String("Performance"))   return QCoreApplication::translate("plm::Core", "Performance");
    if (code == QLatin1String("Interface"))     return QCoreApplication::translate("plm::Core", "Interface (ICD)");
    if (code == QLatin1String("Environmental")) return QCoreApplication::translate("plm::Core", "Environmental");
    if (code == QLatin1String("Manufacturing")) return QCoreApplication::translate("plm::Core", "Manufacturing / DFM");
    return code;
}

inline QString requirementTypeShortDescription(const QString& code) {
    if (code == QLatin1String("Functional"))
        return QCoreApplication::translate("plm::Core", "Deterministic system behavior, operational mode, trigger condition, and required response.");
    if (code == QLatin1String("NonFunctional"))
        return QCoreApplication::translate("plm::Core", "System quality attributes such as reliability (MTBF), maintainability, availability, ergonomics, or mass/volume.");
    if (code == QLatin1String("Safety"))
        return QCoreApplication::translate("plm::Core", "Functional safety constraints (ISO 26262 / IEC 61508 / DO-178C): safe state, FTTI, and hazard mitigation.");
    if (code == QLatin1String("Security"))
        return QCoreApplication::translate("plm::Core", "Cybersecurity protections (ISO/SAE 21434 / IEC 62443): threat scenarios, CAL level, authentication, and integrity controls.");
    if (code == QLatin1String("Regulatory"))
        return QCoreApplication::translate("plm::Core", "Mandatory legal, certification, or industry standard obligations and required compliance evidence.");
    if (code == QLatin1String("Performance"))
        return QCoreApplication::translate("plm::Core", "Quantitative speed, latency, accuracy, efficiency, throughput, or power targets with worst-case margins.");
    if (code == QLatin1String("Interface"))
        return QCoreApplication::translate("plm::Core", "Physical, electrical, protocol, or software API contract across subsystem boundaries.");
    if (code == QLatin1String("Environmental"))
        return QCoreApplication::translate("plm::Core", "Operating and storage temperature, ingress (IP), vibration, shock, humidity, and EMC envelopes.");
    if (code == QLatin1String("Manufacturing"))
        return QCoreApplication::translate("plm::Core", "Production process class, DFM/DFA tolerances, tooling/material restrictions, and in-process quality gates.");
    return {};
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
        QStringLiteral("SIL-4"),
        QStringLiteral("DAL-A"),
        QStringLiteral("DAL-B"),
        QStringLiteral("DAL-C"),
        QStringLiteral("DAL-D")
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
    if (code == QLatin1String("DAL-A"))  return QCoreApplication::translate("plm::Core", "Design Assurance Level A (Catastrophic)");
    if (code == QLatin1String("DAL-B"))  return QCoreApplication::translate("plm::Core", "Design Assurance Level B (Hazardous)");
    if (code == QLatin1String("DAL-C"))  return QCoreApplication::translate("plm::Core", "Design Assurance Level C (Major)");
    if (code == QLatin1String("DAL-D"))  return QCoreApplication::translate("plm::Core", "Design Assurance Level D (Minor)");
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
    QString specLevel; // e.g., StRS, SyRS, HRS, SRS, Rules, ICD (empty if unspecified)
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
