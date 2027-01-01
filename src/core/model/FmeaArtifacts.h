#pragma once

#include "CommonTypes.h"

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <algorithm>

namespace plm {

inline QStringList fmeaTypes() {
    return {
        QStringLiteral("DFMEA"),
        QStringLiteral("PFMEA"),
        QStringLiteral("SFMEA"),
        QStringLiteral("UFMEA"),
        QStringLiteral("SWFMEA")
    };
}

inline QString fmeaTypeDisplayName(const QString& code) {
    if (code == QLatin1String("DFMEA"))  return QCoreApplication::translate("plm::Core", "DFMEA — Design (Product / Component)");
    if (code == QLatin1String("PFMEA"))  return QCoreApplication::translate("plm::Core", "PFMEA — Process (Manufacturing / Assembly)");
    if (code == QLatin1String("SFMEA"))  return QCoreApplication::translate("plm::Core", "SFMEA — System (Architecture / Integration)");
    if (code == QLatin1String("UFMEA"))  return QCoreApplication::translate("plm::Core", "UFMEA — Use / Usability (Human Factors)");
    if (code == QLatin1String("SWFMEA")) return QCoreApplication::translate("plm::Core", "SWFMEA — Software / Firmware");
    return code;
}

inline QString fmeaTypeShortDescription(const QString& code) {
    if (code == QLatin1String("DFMEA"))
        return QCoreApplication::translate("plm::Core", "Design defects in physical components, materials, electronics, or mechanical/electrical interfaces.");
    if (code == QLatin1String("PFMEA"))
        return QCoreApplication::translate("plm::Core", "Manufacturing, assembly, or operational process defects (4M, tooling, workstation, tolerances).");
    if (code == QLatin1String("SFMEA"))
        return QCoreApplication::translate("plm::Core", "System architecture, subsystem interaction, operational modes, redundancy, and fail-safe faults.");
    if (code == QLatin1String("UFMEA"))
        return QCoreApplication::translate("plm::Core", "Use errors, reasonably foreseeable misuse, HMI/ergonomics confusion, or operator procedure mistakes (IEC 62366 / ISO 14971).");
    if (code == QLatin1String("SWFMEA"))
        return QCoreApplication::translate("plm::Core", "Software or firmware faults: logic/algorithm bugs, timing/deadline misses, concurrency races, memory or protocol errors.");
    return {};
}

inline QStringList fmeaClassifications() {
    return {
        QStringLiteral("None"),
        QStringLiteral("SC"),
        QStringLiteral("CC"),
        QStringLiteral("Safety")
    };
}

inline QString fmeaClassificationDisplayName(const QString& code) {
    if (code == QLatin1String("None"))   return QCoreApplication::translate("plm::Core", "Standard Characteristic");
    if (code == QLatin1String("SC"))     return QCoreApplication::translate("plm::Core", "Significant Characteristic (Impacts Function/Quality)");
    if (code == QLatin1String("CC"))     return QCoreApplication::translate("plm::Core", "Critical Characteristic (Impacts Primary Operation)");
    if (code == QLatin1String("Safety")) return QCoreApplication::translate("plm::Core", "Safety / Regulatory Critical");
    return code;
}

inline QStringList fmeaRiskStatuses() {
    return {
        QStringLiteral("Open"),
        QStringLiteral("Mitigating"),
        QStringLiteral("Mitigated"),
        QStringLiteral("Accepted")
    };
}

inline QString fmeaRiskStatusDisplayName(const QString& code) {
    if (code == QLatin1String("Open"))       return QCoreApplication::translate("plm::Core", "Open (Unmitigated)");
    if (code == QLatin1String("Mitigating")) return QCoreApplication::translate("plm::Core", "Mitigating (Actions In Progress)");
    if (code == QLatin1String("Mitigated"))  return QCoreApplication::translate("plm::Core", "Mitigated (Risk Reduced)");
    if (code == QLatin1String("Accepted"))   return QCoreApplication::translate("plm::Core", "Accepted (Residual Risk ALARP)");
    return code;
}

inline QStringList fmeaMitigationStatuses() {
    return {
        QStringLiteral("Open"),
        QStringLiteral("InProgress"),
        QStringLiteral("Completed"),
        QStringLiteral("Verified"),
        QStringLiteral("Rejected")
    };
}

inline QString fmeaMitigationStatusDisplayName(const QString& code) {
    if (code == QLatin1String("Open"))       return QCoreApplication::translate("plm::Core", "Open");
    if (code == QLatin1String("InProgress")) return QCoreApplication::translate("plm::Core", "In Progress");
    if (code == QLatin1String("Completed"))  return QCoreApplication::translate("plm::Core", "Completed");
    if (code == QLatin1String("Verified"))   return QCoreApplication::translate("plm::Core", "Verified");
    if (code == QLatin1String("Rejected"))   return QCoreApplication::translate("plm::Core", "Rejected");
    return code;
}

inline QStringList fmeaMitigationTypes() {
    return {
        QStringLiteral("Prevention"),
        QStringLiteral("Detection"),
        QStringLiteral("SeverityReduction"),
        QStringLiteral("Containment")
    };
}

inline QString fmeaMitigationTypeDisplayName(const QString& code) {
    if (code == QLatin1String("Prevention"))        return QCoreApplication::translate("plm::Core", "Prevention (Reduces Occurrence)");
    if (code == QLatin1String("Detection"))         return QCoreApplication::translate("plm::Core", "Detection (Improves Detectability)");
    if (code == QLatin1String("SeverityReduction")) return QCoreApplication::translate("plm::Core", "Severity Reduction (Limits Effect)");
    if (code == QLatin1String("Containment"))       return QCoreApplication::translate("plm::Core", "Containment (Short-Term Barrier)");
    return code;
}

inline QStringList fmeaControlStrategies() {
    return {
        QStringLiteral("InherentlySafeDesign"),
        QStringLiteral("ProtectiveMeasure"),
        QStringLiteral("ProcessControl"),
        QStringLiteral("InspectionTest"),
        QStringLiteral("InformationForSafety")
    };
}

inline QString fmeaControlStrategyDisplayName(const QString& code) {
    if (code == QLatin1String("InherentlySafeDesign")) return QCoreApplication::translate("plm::Core", "Inherently Safe Design");
    if (code == QLatin1String("ProtectiveMeasure"))    return QCoreApplication::translate("plm::Core", "Protective Measure / Safeguard");
    if (code == QLatin1String("ProcessControl"))       return QCoreApplication::translate("plm::Core", "Process Control / Poka-Yoke");
    if (code == QLatin1String("InspectionTest"))       return QCoreApplication::translate("plm::Core", "Inspection / Verification Test");
    if (code == QLatin1String("InformationForSafety")) return QCoreApplication::translate("plm::Core", "Information for Safety / Warning");
    return code;
}

class FmeaCalculator {
public:
    static int computeRpn(int severity, int occurrence, int detection) {
        const int s = std::clamp(severity, 1, 10);
        const int o = std::clamp(occurrence, 1, 10);
        const int d = std::clamp(detection, 1, 10);
        return s * o * d;
    }

    // Standard Action Priority (AP) lookup table: "High", "Medium", "Low"
    static QString computeActionPriority(int severity, int occurrence, int detection) {
        const int s = std::clamp(severity, 1, 10);
        const int o = std::clamp(occurrence, 1, 10);
        const int d = std::clamp(detection, 1, 10);

        if (s >= 9) {
            if (o >= 6) return QStringLiteral("High");
            if (o >= 4) {
                if (d >= 2) return QStringLiteral("High");
                return QStringLiteral("Medium");
            }
            if (o >= 2) {
                if (d >= 5) return QStringLiteral("High");
                return QStringLiteral("Medium");
            }
            return QStringLiteral("Low");
        }

        if (s >= 7) {
            if (o >= 8) return QStringLiteral("High");
            if (o >= 6) {
                if (d >= 2) return QStringLiteral("High");
                return QStringLiteral("Medium");
            }
            if (o >= 4) {
                if (d >= 7) return QStringLiteral("High");
                return QStringLiteral("Medium");
            }
            if (o >= 2) {
                if (d >= 5) return QStringLiteral("Medium");
                return QStringLiteral("Low");
            }
            return QStringLiteral("Low");
        }

        if (s >= 4) {
            if (o >= 8) {
                if (d >= 5) return QStringLiteral("High");
                return QStringLiteral("Medium");
            }
            if (o >= 6) {
                if (d >= 2) return QStringLiteral("Medium");
                return QStringLiteral("Low");
            }
            if (o >= 4) {
                if (d >= 7) return QStringLiteral("Medium");
                return QStringLiteral("Low");
            }
            return QStringLiteral("Low");
        }

        if (s >= 2) {
            if (o >= 8 && d >= 5) return QStringLiteral("Medium");
            return QStringLiteral("Low");
        }

        return QStringLiteral("Low");
    }
};

struct FmeaAnalysis {
    QString id;
    QString title;
    QString fmeaType = QStringLiteral("DFMEA");
    QString standard = QStringLiteral("AIAG-VDA-2019");
    QString discipline = QStringLiteral("System");
    QString subsystem;
    QString platformOrYear;
    QString revision = QStringLiteral("1.0");
    QString status = QStringLiteral("Draft");
    QStringList teamMembers;
    QString scopeBoundaries;
    QString createdAt;
    QString updatedAt;
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata
    QString projectPath;
};

struct FmeaItem {
    QString id;
    QString analysisId;
    QString fmeaType = QStringLiteral("DFMEA");
    QString version = QStringLiteral("1.0");
    QString itemComponent;
    QString functionDesc;
    QString requirementRef;

    // Failure analysis
    QString failureMode;
    QString effectLocal;
    QString effectSystem;
    QString effectEndUser;
    int severity = 5;
    QString classification = QStringLiteral("None");
    QString failureCause;
    QString failureMechanism;

    // Risk analysis
    QString preventionControls;
    int occurrence = 3;
    QString detectionControls;
    int detection = 5;

    // Risk Evaluation & Residual Risk Disposition (AIAG-VDA Step 6 / ISO 14971)
    QString riskStatus = QStringLiteral("Open"); // Open | Mitigating | Mitigated | Accepted
    QString residualRiskNotes;                   // Residual risk evaluation / ALARP acceptance rationale
    int postSeverity = 0;   // 0 = not yet re-evaluated
    int postOccurrence = 0;
    int postDetection = 0;

    QString createdAt;
    QString updatedAt;
    QStringList tags;
    QMap<QString, QString> typeFields; // DFMEA / PFMEA / SFMEA / UFMEA / SWFMEA methodology-specific attributes
    QList<CommentEntry> comments;
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata
    QString projectPath;

    int rpn() const { return FmeaCalculator::computeRpn(severity, occurrence, detection); }
    QString actionPriority() const {
        return FmeaCalculator::computeActionPriority(severity, occurrence, detection);
    }
    bool hasPostEvaluation() const {
        return postSeverity > 0 && postOccurrence > 0 && postDetection > 0;
    }
    int postRpn() const {
        return hasPostEvaluation()
            ? FmeaCalculator::computeRpn(postSeverity, postOccurrence, postDetection)
            : 0;
    }
    QString postActionPriority() const {
        return hasPostEvaluation()
            ? FmeaCalculator::computeActionPriority(postSeverity, postOccurrence, postDetection)
            : QString();
    }
    QString effectiveActionPriority() const {
        return hasPostEvaluation() ? postActionPriority() : actionPriority();
    }
    bool isHighRiskOpen() const {
        return effectiveActionPriority() == QLatin1String("High") &&
               riskStatus.compare(QLatin1String("Mitigated"), Qt::CaseInsensitive) != 0 &&
               riskStatus.compare(QLatin1String("Accepted"), Qt::CaseInsensitive) != 0;
    }
};

struct FmeaMitigation {
    QString id;                                                   // e.g. SYS-MIT-001
    QString version = QStringLiteral("1.0");
    QString title;
    QString mitigationType = QStringLiteral("Prevention");        // Prevention | Detection | SeverityReduction | Containment
    QString controlStrategy = QStringLiteral("InherentlySafeDesign");
    QString recommendedAction;
    QString owner;
    QString targetDate;                                           // YYYY-MM-DD
    QString status = QStringLiteral("Open");                      // Open | InProgress | Completed | Verified | Rejected
    QString actionsTaken;
    QString completionDate;                                       // YYYY-MM-DD
    QString verificationNotes;
    QString createdAt;
    QString updatedAt;
    QStringList tags;
    QList<CommentEntry> comments;
    QList<ArtifactLink> links;
    QList<AttachmentRef> attachments;

    // Runtime metadata
    QString projectPath;

    bool isClosed() const {
        return status.compare(QLatin1String("Completed"), Qt::CaseInsensitive) == 0 ||
               status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0 ||
               status.compare(QLatin1String("Rejected"), Qt::CaseInsensitive) == 0;
    }
    bool isVerified() const {
        return status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0;
    }
};

} // namespace plm
