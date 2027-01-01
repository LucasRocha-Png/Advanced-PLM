#pragma once

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace plm {

struct ProjectConfig {
    QString id;           // e.g. "vehicle-2026" or "powertrain"
    QString name;         // Human-readable name
    QString prefix;       // ID prefix, e.g. "SYS", "PT", "EL", "CH"
    QString description;
    QString templateName = QStringLiteral("generic"); // "generic", "nasa_se", "fsae"
    bool inherits = true; // Subprojects inherit parent settings by default

    // Inheritable engineering configuration (empty => inherit from parent if inherits==true)
    QStringList disciplines;
    QStringList subsystems;
    QStringList sprints;
    QStringList programIncrements;
    QStringList workItemStatuses;
    QMap<int, QString> fmeaSeverityScale;
    QMap<int, QString> fmeaOccurrenceScale;
    QMap<int, QString> fmeaDetectionScale;
    QMap<QString, QString> customDefaults;

    // Runtime metadata (not persisted in YAML)
    QString relativePath; // "" for root, "subprojects/powertrain", etc.
    QString absoluteDir;
};

struct ProjectNode {
    ProjectConfig rawConfig;       // Exactly what is written in this project's project.yaml
    ProjectConfig effectiveConfig; // Resolved after inheriting from parent chain
    QList<ProjectNode> subprojects;
};

inline QString projectTemplateDisplayName(const QString& key) {
    if (key == QLatin1String("nasa_se")) {
        return QCoreApplication::translate("plm::Core", "Complex Systems Engineering (7 Phases: Concept to Closeout)");
    }
    if (key == QLatin1String("fsae")) {
        return QCoreApplication::translate("plm::Core", "Vehicle & Competition Engineering (Concept, Design Freeze, Build & Track Validation)");
    }
    if (key == QLatin1String("v_model")) {
        return QCoreApplication::translate("plm::Core", "V-Model Systems & Safety Engineering (ISO 26262 / ARP4754 — 7 Phases)");
    }
    if (key == QLatin1String("custom")) {
        return QCoreApplication::translate("plm::Core", "Custom Lifecycle (Editable 3-Stage Starter)");
    }
    return QCoreApplication::translate("plm::Core", "Hardware & Software Product Development (Concept, Prototype, Validation & Production)");
}

inline QString projectTemplateExplanation(const QString& key) {
    if (key == QLatin1String("nasa_se")) {
        return QCoreApplication::translate(
            "plm::Core",
            "Recommended for complex multidisciplinary systems. Guides your team through 7 structured stages: "
            "Concept Study -> System Requirements -> Preliminary Design -> Detailed Design -> Integration & Testing -> Operations -> Closeout, "
            "with optional readiness reviews at each milestone.");
    }
    if (key == QLatin1String("fsae")) {
        return QCoreApplication::translate(
            "plm::Core",
            "Recommended for vehicle, robotics, and competition engineering teams. Pre-configures subsystems "
            "(Chassis, Powertrain, Electronics, Controls, Aerodynamics) and guides the season from Rules & Concept "
            "through Design Freeze, Manufacturing, Bench/Track Testing, Inspection, and Post-Season Review.");
    }
    if (key == QLatin1String("v_model")) {
        return QCoreApplication::translate(
            "plm::Core",
            "Recommended for safety-critical automotive, aerospace, and medical systems (ISO 26262 / ARP4754). "
            "Pairs decomposition phases on the left leg (Concept -> System Req -> Detailed Design) with matching "
            "verification and validation stages on the right leg (Unit Verification -> System Integration -> Safety Validation).");
    }
    if (key == QLatin1String("custom")) {
        return QCoreApplication::translate(
            "plm::Core",
            "Minimal 3-phase starter lifecycle (Initiation -> Execution -> Release) designed to be tailored "
            "to your organization's custom phases, checklists, and gate criteria.");
    }
    return QCoreApplication::translate(
        "plm::Core",
        "Recommended for commercial or industrial hardware/software products. Organizes development into 4 clear stages: "
        "Product Definition -> Engineering Prototype -> Design Validation -> Production Release.");
}

inline ProjectConfig makeDefaultProjectConfig(const QString& name,
                                              const QString& prefix,
                                              const QString& templateName) {
    ProjectConfig cfg;
    cfg.id = name.toLower().simplified().replace(QLatin1Char(' '), QLatin1Char('-'));
    cfg.name = name;
    cfg.prefix = prefix.toUpper();
    cfg.templateName = templateName;
    cfg.inherits = false;

    cfg.workItemStatuses = {
        QStringLiteral("New"),
        QStringLiteral("Triaged"),
        QStringLiteral("Ready"),
        QStringLiteral("InProgress"),
        QStringLiteral("InReview"),
        QStringLiteral("Blocked"),
        QStringLiteral("Resolved"),
        QStringLiteral("Verified"),
        QStringLiteral("Closed"),
        QStringLiteral("Deferred")
    };

    if (templateName == QLatin1String("fsae")) {
        cfg.description = QCoreApplication::translate("plm::Core", "Multidisciplinary Vehicle & Hardware/Software Engineering Project");
        cfg.disciplines = {
            QStringLiteral("System"),
            QStringLiteral("Mechanical"),
            QStringLiteral("Electrical"),
            QStringLiteral("Firmware"),
            QStringLiteral("Software"),
            QStringLiteral("Aero"),
            QStringLiteral("Manufacturing"),
            QStringLiteral("Safety")
        };
        cfg.subsystems = {
            QStringLiteral("Chassis"),
            QStringLiteral("Suspension"),
            QStringLiteral("Powertrain"),
            QStringLiteral("HV-Accumulator"),
            QStringLiteral("BMS"),
            QStringLiteral("LV-Electronics"),
            QStringLiteral("VCU-Telemetry"),
            QStringLiteral("Brakes"),
            QStringLiteral("Aerodynamics"),
            QStringLiteral("Ergonomics")
        };
        cfg.programIncrements = {
            QStringLiteral("Cycle-1-Concept"),
            QStringLiteral("Cycle-2-Design"),
            QStringLiteral("Cycle-3-Manufacturing"),
            QStringLiteral("Cycle-4-Validation")
        };
        cfg.sprints = {
            QStringLiteral("Sprint-01"),
            QStringLiteral("Sprint-02"),
            QStringLiteral("Sprint-03"),
            QStringLiteral("Sprint-04")
        };
    } else if (templateName == QLatin1String("nasa_se")) {
        cfg.description = QCoreApplication::translate("plm::Core", "Systems Engineering Project (Hardware, Firmware & Software)");
        cfg.disciplines = {
            QStringLiteral("System"),
            QStringLiteral("Mechanical"),
            QStringLiteral("Electrical"),
            QStringLiteral("Firmware"),
            QStringLiteral("Software"),
            QStringLiteral("Thermal"),
            QStringLiteral("Safety"),
            QStringLiteral("Quality")
        };
        cfg.subsystems = {
            QStringLiteral("ControlUnit"),
            QStringLiteral("PowerSystem"),
            QStringLiteral("Structures"),
            QStringLiteral("SensorsPayload"),
            QStringLiteral("Communications"),
            QStringLiteral("SupportEquipment")
        };
        cfg.programIncrements = {
            QStringLiteral("Cycle-1"),
            QStringLiteral("Cycle-2"),
            QStringLiteral("Cycle-3")
        };
        cfg.sprints = {
            QStringLiteral("Sprint-01"),
            QStringLiteral("Sprint-02"),
            QStringLiteral("Sprint-03")
        };
    } else {
        cfg.description = QCoreApplication::translate("plm::Core", "Hardware & Software Product Engineering Project");
        cfg.disciplines = {
            QStringLiteral("System"),
            QStringLiteral("Hardware"),
            QStringLiteral("Firmware"),
            QStringLiteral("Software"),
            QStringLiteral("Mechanical"),
            QStringLiteral("Safety")
        };
        cfg.subsystems = {
            QStringLiteral("Core"),
            QStringLiteral("Power"),
            QStringLiteral("Control"),
            QStringLiteral("Enclosure"),
            QStringLiteral("Interface")
        };
        cfg.programIncrements = {
            QStringLiteral("Cycle-1"),
            QStringLiteral("Cycle-2")
        };
        cfg.sprints = {
            QStringLiteral("Sprint-01"),
            QStringLiteral("Sprint-02")
        };
    }

    // Complete 1-10 human-readable FMEA rating scales
    cfg.fmeaSeverityScale = {
        {1, QCoreApplication::translate("plm::Core", "1 - No noticeable effect on performance")},
        {2, QCoreApplication::translate("plm::Core", "2 - Very minor cosmetic or convenience issue")},
        {3, QCoreApplication::translate("plm::Core", "3 - Minor degradation noticeable by user")},
        {4, QCoreApplication::translate("plm::Core", "4 - Moderate annoyance; secondary comfort/feature reduced")},
        {5, QCoreApplication::translate("plm::Core", "5 - Partial loss of secondary function")},
        {6, QCoreApplication::translate("plm::Core", "6 - Complete loss of secondary function")},
        {7, QCoreApplication::translate("plm::Core", "7 - Severe degradation of primary function")},
        {8, QCoreApplication::translate("plm::Core", "8 - Complete loss of primary function (system inoperable)")},
        {9, QCoreApplication::translate("plm::Core", "9 - Safety or regulatory hazard WITH prior warning")},
        {10, QCoreApplication::translate("plm::Core", "10 - Catastrophic safety hazard WITHOUT warning")}
    };
    cfg.fmeaOccurrenceScale = {
        {1, QCoreApplication::translate("plm::Core", "1 - Virtually impossible (prevented by physical design)")},
        {2, QCoreApplication::translate("plm::Core", "2 - Remote (proven design with zero past failures)")},
        {3, QCoreApplication::translate("plm::Core", "3 - Very low (isolated failures in similar designs)")},
        {4, QCoreApplication::translate("plm::Core", "4 - Low (occasional minor occurrences)")},
        {5, QCoreApplication::translate("plm::Core", "5 - Moderate (sporadic failures expected without changes)")},
        {6, QCoreApplication::translate("plm::Core", "6 - Moderately high (recurrent issue in new designs)")},
        {7, QCoreApplication::translate("plm::Core", "7 - High (frequent failures under stress conditions)")},
        {8, QCoreApplication::translate("plm::Core", "8 - Very high (repeated failures likely in normal use)")},
        {9, QCoreApplication::translate("plm::Core", "9 - Extremely high (failure almost certain)")},
        {10, QCoreApplication::translate("plm::Core", "10 - Inevitable (failure occurs consistently)")}
    };
    cfg.fmeaDetectionScale = {
        {1, QCoreApplication::translate("plm::Core", "1 - Certain prevention/detection by automated interlock")},
        {2, QCoreApplication::translate("plm::Core", "2 - Automated test catches defect 100% before release")},
        {3, QCoreApplication::translate("plm::Core", "3 - High probability of detection in bench/automated test")},
        {4, QCoreApplication::translate("plm::Core", "4 - Good detection via structured integration testing")},
        {5, QCoreApplication::translate("plm::Core", "5 - Moderate detection via manual test or inspection")},
        {6, QCoreApplication::translate("plm::Core", "6 - Pass/fail manual check with possible human error")},
        {7, QCoreApplication::translate("plm::Core", "7 - Low detection (only caught in late field/track trials)")},
        {8, QCoreApplication::translate("plm::Core", "8 - Very low (visual inspection only)")},
        {9, QCoreApplication::translate("plm::Core", "9 - Remote (random spot-check only)")},
        {10, QCoreApplication::translate("plm::Core", "10 - Undetectable (no verification control exists)")}
    };

    return cfg;
}

} // namespace plm
