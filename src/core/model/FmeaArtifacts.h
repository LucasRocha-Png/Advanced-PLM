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
        QStringLiteral("SFMEA")
    };
}

inline QString fmeaTypeDisplayName(const QString& code) {
    if (code == QLatin1String("DFMEA")) return QCoreApplication::translate("plm::Core", "Design Failure Analysis (DFMEA - Product/Component)");
    if (code == QLatin1String("PFMEA")) return QCoreApplication::translate("plm::Core", "Process Failure Analysis (PFMEA - Manufacturing/Assembly)");
    if (code == QLatin1String("SFMEA")) return QCoreApplication::translate("plm::Core", "System Failure Analysis (SFMEA - Architecture/Integration)");
    return code;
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

inline QStringList fmeaActionStatuses() {
    return {
        QStringLiteral("Open"),
        QStringLiteral("InProgress"),
        QStringLiteral("Completed"),
        QStringLiteral("Verified")
    };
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

    // Optimization / Mitigation
    QString recommendedActions;
    QString actionOwner;
    QString targetDate;
    QString actionStatus = QStringLiteral("Open");
    QString actionsTaken;
    QString completionDate;
    int postSeverity = 0;   // 0 = not yet re-evaluated
    int postOccurrence = 0;
    int postDetection = 0;

    QString createdAt;
    QString updatedAt;
    QStringList tags;
    QMap<QString, QString> typeFields; // DFMEA / PFMEA / SFMEA methodology-specific attributes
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
};

} // namespace plm
