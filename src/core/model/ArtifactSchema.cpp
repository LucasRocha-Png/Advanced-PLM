#include "ArtifactSchema.h"
#include "FmeaArtifacts.h"

#include <QCoreApplication>

namespace plm {

namespace {

QString prettifyKey(const QString& key) {
    QString out = key;
    out.replace(QLatin1Char('_'), QLatin1Char(' '));
    if (!out.isEmpty()) out[0] = out[0].toUpper();
    return out;
}

} // namespace

QString normalizeWorkItemType(const QString& code) {
    if (code == QLatin1String("Epic") || code == QLatin1String("PortfolioEpic"))
        return QStringLiteral("Epic");
    if (code == QLatin1String("Feature") || code == QLatin1String("Capability"))
        return QStringLiteral("Feature");
    if (code == QLatin1String("Story") || code == QLatin1String("Enabler"))
        return QStringLiteral("Story");
    if (code == QLatin1String("Task"))
        return QStringLiteral("Task");
    if (code == QLatin1String("Defect") || code == QLatin1String("Bug"))
        return QStringLiteral("Defect");
    if (code == QLatin1String("ChangeRequest") || code == QLatin1String("ECR") || code == QLatin1String("ECO"))
        return QStringLiteral("ChangeRequest");
    return QStringLiteral("Task");
}

WorkItemTypeProfile workItemProfile(const QString& typeCode) {
    const QString t = normalizeWorkItemType(typeCode);

    if (t == QLatin1String("Epic")) {
        return {
            t,
            QStringLiteral("EPIC"),
            QCoreApplication::translate("plm::Core", "Epic"),
            QCoreApplication::translate("plm::Core", "Strategic multi-cycle engineering initiative. Capture the business case, scope boundaries, WSJF value score, and MVP exit indicators."),
            QCoreApplication::translate("plm::Core", "Overview && Business Case"),
            QCoreApplication::translate("plm::Core", "Epic Title *:"),
            QCoreApplication::translate("plm::Core", "e.g., Next-Gen 600V High-Voltage Battery Architecture"),
            QCoreApplication::translate("plm::Core", "Parent Portfolio Epic:"),
            QCoreApplication::translate("plm::Core", "Strategic Objective && Context"),
            QCoreApplication::translate("plm::Core", "Describe the strategic initiative, architectural vision, and major system capabilities enabled by this epic..."),
            QCoreApplication::translate("plm::Core", "Leading Indicators && MVP Exit Criteria"),
            QCoreApplication::translate("plm::Core", "Define measurable milestones and minimum viable product conditions that prove epic success."),
            QCoreApplication::translate("plm::Core", "Architectural Strategy && Key Program Risks:"),
            QCoreApplication::translate("plm::Core", "Key architectural trade-offs, cross-team dependencies, and risk mitigation strategies..."),
            {QStringLiteral("Epic")},
            {
                QStringLiteral("Funnel"),
                QStringLiteral("Analyzing"),
                QStringLiteral("Ready"),
                QStringLiteral("InProgress"),
                QStringLiteral("Done"),
                QStringLiteral("Closed"),
                QStringLiteral("Deferred")
            }
        };
    }

    if (t == QLatin1String("Feature")) {
        return {
            t,
            QStringLiteral("FEAT"),
            QCoreApplication::translate("plm::Core", "Feature"),
            QCoreApplication::translate("plm::Core", "Deliverable system capability scoped to a development cycle. Define the benefit hypothesis, stakeholders, WSJF rank, and integration acceptance criteria."),
            QCoreApplication::translate("plm::Core", "Overview && Capability"),
            QCoreApplication::translate("plm::Core", "Feature Name *:"),
            QCoreApplication::translate("plm::Core", "e.g., Active Cell Balancing with Thermal Derating"),
            QCoreApplication::translate("plm::Core", "Parent Epic:"),
            QCoreApplication::translate("plm::Core", "Capability Description"),
            QCoreApplication::translate("plm::Core", "Describe the system capability, functional behavior, and interfaces delivered by this feature..."),
            QCoreApplication::translate("plm::Core", "Feature Acceptance Criteria"),
            QCoreApplication::translate("plm::Core", "List verifiable system-level acceptance criteria that confirm the capability is complete."),
            QCoreApplication::translate("plm::Core", "Non-Functional && Integration Constraints:"),
            QCoreApplication::translate("plm::Core", "Power, mass, thermal, timing, or interface constraints across subsystems..."),
            {QStringLiteral("Epic")},
            {
                QStringLiteral("New"),
                QStringLiteral("Ready"),
                QStringLiteral("InProgress"),
                QStringLiteral("InReview"),
                QStringLiteral("Verified"),
                QStringLiteral("Closed"),
                QStringLiteral("Deferred")
            }
        };
    }

    if (t == QLatin1String("Story")) {
        return {
            t,
            QStringLiteral("STORY"),
            QCoreApplication::translate("plm::Core", "Story"),
            QCoreApplication::translate("plm::Core", "Sprint-sized vertical slice of user or engineering value. Frame the persona, expected value, story points, and testable acceptance criteria."),
            QCoreApplication::translate("plm::Core", "User Story && Context"),
            QCoreApplication::translate("plm::Core", "Story Title *:"),
            QCoreApplication::translate("plm::Core", "e.g., Display real-time cell voltage imbalance warning on dashboard"),
            QCoreApplication::translate("plm::Core", "Parent Feature:"),
            QCoreApplication::translate("plm::Core", "Detailed Context && Functional Behavior"),
            QCoreApplication::translate("plm::Core", "Describe user interactions, edge cases, UI/HMI or firmware behavior, and referenced designs..."),
            QCoreApplication::translate("plm::Core", "Acceptance Criteria (Given / When / Then)"),
            QCoreApplication::translate("plm::Core", "Concrete, testable acceptance conditions required before the story is accepted in sprint review."),
            QCoreApplication::translate("plm::Core", "Design && Implementation Notes:"),
            QCoreApplication::translate("plm::Core", "API endpoints, CAN signals, calibration parameters, or implementation hints..."),
            {QStringLiteral("Feature"), QStringLiteral("Epic")},
            {
                QStringLiteral("New"),
                QStringLiteral("Ready"),
                QStringLiteral("InProgress"),
                QStringLiteral("InReview"),
                QStringLiteral("Blocked"),
                QStringLiteral("Resolved"),
                QStringLiteral("Closed"),
                QStringLiteral("Deferred")
            }
        };
    }

    if (t == QLatin1String("Defect")) {
        return {
            t,
            QStringLiteral("DEF"),
            QCoreApplication::translate("plm::Core", "Defect"),
            QCoreApplication::translate("plm::Core", "Hardware, firmware, or test non-conformance. Record detection build, severity, reproducibility, reproduction steps, root cause, and permanent corrective action."),
            QCoreApplication::translate("plm::Core", "Defect Triage && Detection"),
            QCoreApplication::translate("plm::Core", "Defect Summary *:"),
            QCoreApplication::translate("plm::Core", "e.g., Precharge contactor chatters below 18V auxiliary bus"),
            QCoreApplication::translate("plm::Core", "Related Feature / Story:"),
            QCoreApplication::translate("plm::Core", "Observed vs. Expected Behavior"),
            QCoreApplication::translate("plm::Core", "Clearly contrast what actually happened against the expected specification or requirement..."),
            QCoreApplication::translate("plm::Core", "Fix Verification Checklist"),
            QCoreApplication::translate("plm::Core", "Define verification checks or regression tests required to confirm the defect is resolved."),
            QCoreApplication::translate("plm::Core", "Debug Log && Verification Notes:"),
            QCoreApplication::translate("plm::Core", "Oscilloscope captures, firmware commit/tag, unit serial numbers tested, regression evidence..."),
            {QStringLiteral("Story"), QStringLiteral("Feature"), QStringLiteral("Task"), QStringLiteral("ChangeRequest")},
            {
                QStringLiteral("New"),
                QStringLiteral("Triaged"),
                QStringLiteral("InProgress"),
                QStringLiteral("InReview"),
                QStringLiteral("Blocked"),
                QStringLiteral("Resolved"),
                QStringLiteral("Verified"),
                QStringLiteral("Closed"),
                QStringLiteral("Deferred")
            }
        };
    }

    if (t == QLatin1String("ChangeRequest")) {
        return {
            t,
            QStringLiteral("CR"),
            QCoreApplication::translate("plm::Core", "Change Request"),
            QCoreApplication::translate("plm::Core", "Formal Engineering Change Request / Order. Document change class, justification, proposed solution, multi-discipline impact assessment, and CCB disposition."),
            QCoreApplication::translate("plm::Core", "Change Request && Justification"),
            QCoreApplication::translate("plm::Core", "Change Title *:"),
            QCoreApplication::translate("plm::Core", "e.g., ECO-014: Upgrade HV Busbar from 2mm to 3mm Cu-ETP"),
            QCoreApplication::translate("plm::Core", "Parent Epic / Initiative:"),
            QCoreApplication::translate("plm::Core", "Problem Statement / Reason for Change"),
            QCoreApplication::translate("plm::Core", "Explain the engineering, safety, manufacturing, regulatory, or cost driver requiring a controlled baseline change..."),
            QCoreApplication::translate("plm::Core", "Cut-In && Rollout Verification Checklist"),
            QCoreApplication::translate("plm::Core", "Track drawing updates, BOM updates, firmware re-flash, supplier notification, and baseline sign-off."),
            QCoreApplication::translate("plm::Core", "Implementation && Effectivity Notes:"),
            QCoreApplication::translate("plm::Core", "Serial number cut-in, rework instructions for existing inventory, redline references..."),
            {QStringLiteral("Epic"), QStringLiteral("Feature")},
            {
                QStringLiteral("New"),
                QStringLiteral("Submitted"),
                QStringLiteral("ImpactAnalysis"),
                QStringLiteral("CCBReview"),
                QStringLiteral("Approved"),
                QStringLiteral("InProgress"),
                QStringLiteral("Verified"),
                QStringLiteral("Closed"),
                QStringLiteral("Rejected"),
                QStringLiteral("Deferred")
            }
        };
    }

    // Default: Task
    return {
        QStringLiteral("Task"),
        QStringLiteral("TASK"),
        QCoreApplication::translate("plm::Core", "Task"),
        QCoreApplication::translate("plm::Core", "Actionable engineering execution unit. Specify the engineering activity, concrete deliverable, reviewer, effort hours, and completion checklist."),
        QCoreApplication::translate("plm::Core", "Task Scope && Deliverable"),
        QCoreApplication::translate("plm::Core", "Task Summary *:"),
        QCoreApplication::translate("plm::Core", "e.g., Run thermal FEA simulation on inverter coldplate Rev B"),
        QCoreApplication::translate("plm::Core", "Parent Story / Feature / CR:"),
        QCoreApplication::translate("plm::Core", "Execution Scope && Instructions"),
        QCoreApplication::translate("plm::Core", "Describe technical inputs, CAD/schematic references, constraints, and exact steps to complete the task..."),
        QCoreApplication::translate("plm::Core", "Execution Checklist"),
        QCoreApplication::translate("plm::Core", "Break the engineering work into checkable sub-steps required before review."),
        QCoreApplication::translate("plm::Core", "Technical Notes && Calculations:"),
        QCoreApplication::translate("plm::Core", "Engineering assumptions, calculation summaries, tool versions, and design trade-offs..."),
        {QStringLiteral("Story"), QStringLiteral("ChangeRequest"), QStringLiteral("Feature"), QStringLiteral("Defect"), QStringLiteral("Epic")},
        {
            QStringLiteral("New"),
            QStringLiteral("Ready"),
            QStringLiteral("InProgress"),
            QStringLiteral("InReview"),
            QStringLiteral("Blocked"),
            QStringLiteral("Resolved"),
            QStringLiteral("Closed"),
            QStringLiteral("Deferred")
        }
    };
}

// ---------------------------------------------------------------------------
// Requirement Category Schemas (ISO 29148 / INCOSE / Jama / Polarion)
// ---------------------------------------------------------------------------
QString requirementCategoryGuidance(const QString& reqType) {
    if (reqType == QLatin1String("Safety"))
        return QCoreApplication::translate("plm::Core", "Safety Requirement (ISO 26262 / IEC 61508): Define the required safe state, fault tolerance time interval (FTTI), and associated hazard.");
    if (reqType == QLatin1String("Security"))
        return QCoreApplication::translate("plm::Core", "Security / Cybersecurity Requirement (ISO/SAE 21434 / IEC 62443): Define the threat scenario, Cybersecurity Assurance Level (CAL), and protective security control.");
    if (reqType == QLatin1String("Regulatory"))
        return QCoreApplication::translate("plm::Core", "Regulatory / Compliance Requirement: Capture governing standard, jurisdiction, and mandatory compliance evidence format.");
    if (reqType == QLatin1String("Performance"))
        return QCoreApplication::translate("plm::Core", "Performance Requirement: Specify nominal target, worst-case margin, and operating duty cycle under which performance is measured.");
    if (reqType == QLatin1String("Interface"))
        return QCoreApplication::translate("plm::Core", "Interface Requirement (ICD): Specify interface medium/protocol, connected subsystems, and physical/logical signal specification.");
    if (reqType == QLatin1String("Environmental"))
        return QCoreApplication::translate("plm::Core", "Environmental Requirement: Define operating and storage envelopes (temperature, IP ingress, vibration, EMC) and qualification test standard.");
    if (reqType == QLatin1String("Manufacturing"))
        return QCoreApplication::translate("plm::Core", "Manufacturing / DFM Requirement: Specify production process class, quality gate inspection method, and tooling or material constraints.");
    if (reqType == QLatin1String("NonFunctional"))
        return QCoreApplication::translate("plm::Core", "Non-Functional Quality Requirement: Define the quality attribute (reliability, maintainability, security, availability) and target metric.");
    return QCoreApplication::translate("plm::Core", "Functional Requirement: Specify the operational mode, triggering stimulus, and expected deterministic system response.");
}

QList<ArtifactFieldDef> requirementCategoryFields(const QString& reqType) {
    if (reqType == QLatin1String("Safety")) {
        return {
            {QStringLiteral("safe_state"), QCoreApplication::translate("plm::Core", "Safe State:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., Main HV contactors open, torque command = 0 Nm"), {},
             QCoreApplication::translate("plm::Core", "System state that eliminates or mitigates the hazard.")},
            {QStringLiteral("ftti"), QCoreApplication::translate("plm::Core", "Fault Tolerance Time (FTTI):"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., <= 100 ms"), {},
             QCoreApplication::translate("plm::Core", "Maximum elapsed time between fault occurrence and reaching the Safe State.")},
            {QStringLiteral("hazard_ref"), QCoreApplication::translate("plm::Core", "Hazard / Malfunction Ref:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., HAZ-04 Thermal Runaway / Unintended Acceleration"), {},
             QCoreApplication::translate("plm::Core", "Reference to HARA / FMEA hazard mitigated by this requirement.")}
        };
    }
    if (reqType == QLatin1String("Security")) {
        return {
            {QStringLiteral("threat_scenario"), QCoreApplication::translate("plm::Core", "Threat / Attack Scenario:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g. Spoofed CAN-FD frame or unauthorized diagnostic write"), {},
             QCoreApplication::translate("plm::Core", "Cybersecurity threat, attack vector, or misuse scenario mitigated by this requirement.")},
            {QStringLiteral("cal_level"), QCoreApplication::translate("plm::Core", "Cybersecurity Assurance Level (CAL):"), SchemaFieldKind::ComboBox,
             {}, {QStringLiteral("N/A"), QStringLiteral("CAL-1"), QStringLiteral("CAL-2"),
                  QStringLiteral("CAL-3"), QStringLiteral("CAL-4")},
             QCoreApplication::translate("plm::Core", "ISO/SAE 21434 Cybersecurity Assurance Level assigned to this requirement.")},
            {QStringLiteral("security_control"), QCoreApplication::translate("plm::Core", "Security Control / Mechanism:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g. SecOC MAC verification, secure boot, TLS 1.3"), {},
             QCoreApplication::translate("plm::Core", "Cryptographic, authentication, isolation, or access-control mechanism enforcing the requirement.")}
        };
    }
    if (reqType == QLatin1String("Regulatory")) {
        return {
            {QStringLiteral("governing_body"), QCoreApplication::translate("plm::Core", "Governing Body / Jurisdiction:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., SAE / UNECE / FCC / ANATEL / CE / UL"), {},
             QCoreApplication::translate("plm::Core", "Regulatory authority or certification body enforcing this requirement.")},
            {QStringLiteral("compliance_evidence"), QCoreApplication::translate("plm::Core", "Compliance Evidence Type:"), SchemaFieldKind::ComboBox,
             {}, {QStringLiteral("Accredited Lab Report"), QStringLiteral("Type Approval / Certificate"),
                  QStringLiteral("Technical Inspection"), QStringLiteral("Self-Declaration (DoC)"),
                  QStringLiteral("Audit / Design Dossier")},
             QCoreApplication::translate("plm::Core", "Evidence artifact required to prove compliance.")},
            {QStringLiteral("standard_edition"), QCoreApplication::translate("plm::Core", "Standard Revision / Year:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., FSAE Rules 2026 / ISO 26262:2018"), {},
             QCoreApplication::translate("plm::Core", "Exact edition or effective revision of the governing standard.")}
        };
    }
    if (reqType == QLatin1String("Performance")) {
        return {
            {QStringLiteral("nominal_condition"), QCoreApplication::translate("plm::Core", "Nominal Operating Condition:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., 25 °C ambient, 400 V nominal bus, 80% SoC"), {},
             QCoreApplication::translate("plm::Core", "Baseline condition under which nominal performance is evaluated.")},
            {QStringLiteral("worst_case_bound"), QCoreApplication::translate("plm::Core", "Worst-Case Bound / Margin:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., >= 94% efficiency at -10 °C to +55 °C (10% margin)"), {},
             QCoreApplication::translate("plm::Core", "Minimum acceptable bound at extreme operating corners.")},
            {QStringLiteral("duty_cycle"), QCoreApplication::translate("plm::Core", "Duty Cycle / Load Profile:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., Continuous 60 kW, Peak 80 kW for 10 s"), {},
             QCoreApplication::translate("plm::Core", "Temporal load or mission profile associated with the metric.")}
        };
    }
    if (reqType == QLatin1String("Interface")) {
        return {
            {QStringLiteral("interface_medium"), QCoreApplication::translate("plm::Core", "Interface Domain:"), SchemaFieldKind::ComboBox,
             {}, {QStringLiteral("Electrical / Power"), QStringLiteral("Communication Bus (CAN/ETH/SPI)"),
                  QStringLiteral("Mechanical / Mounting"), QStringLiteral("Software / API"),
                  QStringLiteral("Thermal / Fluidic"), QStringLiteral("Human-Machine (HMI)")},
             QCoreApplication::translate("plm::Core", "Physical or logical domain of the interface.")},
            {QStringLiteral("connected_peers"), QCoreApplication::translate("plm::Core", "Source <-> Target Subsystems:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., BMS Master <-> VCU / Inverter"), {},
             QCoreApplication::translate("plm::Core", "Subsystems exchanging power, loads, fluids, or data across this boundary.")},
            {QStringLiteral("signal_protocol_spec"), QCoreApplication::translate("plm::Core", "Connector / Protocol / Signal Spec:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., CAN 2.0B 500 kbps, Deutsch DT04-6P, 24V logic"), {},
             QCoreApplication::translate("plm::Core", "Physical connector, pinout, bus rate, or data schema specification.")}
        };
    }
    if (reqType == QLatin1String("Environmental")) {
        return {
            {QStringLiteral("operating_envelope"), QCoreApplication::translate("plm::Core", "Operating Environment Envelope:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., -20 °C to +70 °C, 95% RH non-condensing, IP67"), {},
             QCoreApplication::translate("plm::Core", "Environmental limits during active operation.")},
            {QStringLiteral("storage_envelope"), QCoreApplication::translate("plm::Core", "Storage / Transport Envelope:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., -40 °C to +85 °C, 15G shock"), {},
             QCoreApplication::translate("plm::Core", "Non-operating survival limits during storage or shipping.")},
            {QStringLiteral("env_test_standard"), QCoreApplication::translate("plm::Core", "Qualification Test Standard:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., ISO 16750-4 / MIL-STD-810H / IEC 60529"), {},
             QCoreApplication::translate("plm::Core", "Environmental stress screening or qualification standard.")}
        };
    }
    if (reqType == QLatin1String("Manufacturing")) {
        return {
            {QStringLiteral("mfg_process"), QCoreApplication::translate("plm::Core", "Manufacturing Process / Class:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., 5-Axis CNC / IPC-A-610 Class 3 / TIG Welding"), {},
             QCoreApplication::translate("plm::Core", "Target fabrication, assembly, or workmanship standard.")},
            {QStringLiteral("quality_gate"), QCoreApplication::translate("plm::Core", "In-Process Inspection / Quality Gate:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., 100% AOI + Hi-Pot 2.5 kV / CMM First Article"), {},
             QCoreApplication::translate("plm::Core", "Production quality gate verifying conformance.")},
            {QStringLiteral("tooling_material"), QCoreApplication::translate("plm::Core", "Material / Tooling Constraint:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., 6061-T6 Al, RoHS Pb-free, standard M6 fasteners"), {},
             QCoreApplication::translate("plm::Core", "Approved materials, finish, or tooling restrictions.")}
        };
    }
    if (reqType == QLatin1String("NonFunctional")) {
        return {
            {QStringLiteral("quality_attribute"), QCoreApplication::translate("plm::Core", "Quality Attribute:"), SchemaFieldKind::ComboBox,
             {}, {QStringLiteral("Reliability / MTBF"), QStringLiteral("Maintainability / Serviceability"),
                  QStringLiteral("Availability / Uptime"), QStringLiteral("Cybersecurity / Access Control"),
                  QStringLiteral("Usability / Ergonomics"), QStringLiteral("Mass / Volume Budget")},
             QCoreApplication::translate("plm::Core", "Primary non-functional quality dimension.")},
            {QStringLiteral("target_metric"), QCoreApplication::translate("plm::Core", "Target Quality Metric:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., MTBF >= 10,000 h; Module swap < 15 min"), {},
             QCoreApplication::translate("plm::Core", "Quantifiable target for the quality attribute.")}
        };
    }

    // Functional (default)
    return {
        {QStringLiteral("operating_mode"), QCoreApplication::translate("plm::Core", "Operating Mode / State:"), SchemaFieldKind::LineEdit,
         QCoreApplication::translate("plm::Core", "e.g., Ready-to-Drive, Charging, Precharge, Fault Recovery"), {},
         QCoreApplication::translate("plm::Core", "System operational state in which this function applies.")},
        {QStringLiteral("trigger_condition"), QCoreApplication::translate("plm::Core", "Trigger / Input Condition:"), SchemaFieldKind::LineEdit,
         QCoreApplication::translate("plm::Core", "e.g., Driver presses start button while brake pressure > 20 bar"), {},
         QCoreApplication::translate("plm::Core", "Stimulus or precondition triggering the required behavior.")},
        {QStringLiteral("expected_response"), QCoreApplication::translate("plm::Core", "Expected System Response:"), SchemaFieldKind::LineEdit,
         QCoreApplication::translate("plm::Core", "e.g., Close AIRs and transition VCU to Ready-to-Drive within 250 ms"), {},
         QCoreApplication::translate("plm::Core", "Observable deterministic output or state transition.")}
    };
}

// ---------------------------------------------------------------------------
// FMEA Type Profiles (DFMEA / PFMEA / SFMEA / UFMEA / SWFMEA)
// ---------------------------------------------------------------------------
FmeaTypeProfile fmeaTypeProfile(const QString& fmeaType) {
    if (fmeaType == QLatin1String("UFMEA")) {
        return {
            QStringLiteral("UFMEA"),
            QCoreApplication::translate("plm::Core", "UFMEA (IEC 62366 / ISO 14971): Analyze use errors, reasonably foreseeable misuse, and HMI/ergonomic failure chains (Perception -> Cognition -> Action)."),
            QCoreApplication::translate("plm::Core", "User Task / Interface *:"),
            QCoreApplication::translate("plm::Core", "e.g. Emergency Stop Activation, Battery Pack Connector Plug-In"),
            QCoreApplication::translate("plm::Core", "Intended Use / User Action *:"),
            QCoreApplication::translate("plm::Core", "e.g. Operator disconnects HV interlock safely within 5 seconds"),
            QCoreApplication::translate("plm::Core", "e.g. Operator presses wrong button, inserts connector reversed, or skips verification step"),
            QCoreApplication::translate("plm::Core", "Immediate Use Error Effect:"),
            QCoreApplication::translate("plm::Core", "Immediate incorrect interaction, delayed action, or operator confusion"),
            QCoreApplication::translate("plm::Core", "System / Safety Hazard:"),
            QCoreApplication::translate("plm::Core", "Hazardous system state, energized circuit exposure, or unintended mode activation"),
            QCoreApplication::translate("plm::Core", "User / Bystander Harm:"),
            QCoreApplication::translate("plm::Core", "Injury, electric shock, burn, delayed rescue, or property damage"),
            QCoreApplication::translate("plm::Core", "e.g. Ambiguous label, poor contrast in low light, non-keyed connector, cognitive overload"),
            QCoreApplication::translate("plm::Core", "e.g. Perception slip, mode confusion, sequence omission, habit intrusion"),
            {
                {QStringLiteral("user_profile"), QCoreApplication::translate("plm::Core", "User / Operator Profile:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g. Pit crew technician, Driver, Maintenance engineer"), {},
                 QCoreApplication::translate("plm::Core", "Intended user group, training level, or operator persona.")},
                {QStringLiteral("use_error_category"), QCoreApplication::translate("plm::Core", "Use Error Category (PCA):"), SchemaFieldKind::ComboBox,
                 {}, {QStringLiteral("Perception"), QStringLiteral("Cognition"), QStringLiteral("Action"),
                      QStringLiteral("Foreseeable Misuse"), QStringLiteral("Omission / Sequence Error")},
                 QCoreApplication::translate("plm::Core", "IEC 62366 / ISO 14971 use-error classification (Perception, Cognition, Action, or misuse).")},
                {QStringLiteral("use_environment"), QCoreApplication::translate("plm::Core", "Use Environment / Stressors:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g. Low light, wet conditions, high noise, emergency stress"), {},
                 QCoreApplication::translate("plm::Core", "Physical environment and situational stressors during task execution.")},
                {QStringLiteral("hmi_control_if"), QCoreApplication::translate("plm::Core", "HMI / Physical Guard / IFU:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g. Keyed connector, status LED, warning label, interlock screen"), {},
                 QCoreApplication::translate("plm::Core", "Human-machine interface cue, mechanical poka-yoke guard, or instructions for use (IFU).")}
            }
        };
    }

    if (fmeaType == QLatin1String("SWFMEA")) {
        return {
            QStringLiteral("SWFMEA"),
            QCoreApplication::translate("plm::Core", "SWFMEA (IEC 61508 / ISO 26262): Analyze software/firmware modules, timing, concurrency, memory, and communication failure modes."),
            QCoreApplication::translate("plm::Core", "Software Module / Task *:"),
            QCoreApplication::translate("plm::Core", "e.g. BMS CAN-FD State Machine, Watchdog ISR, Torque Vectoring Controller"),
            QCoreApplication::translate("plm::Core", "Software Function / Contract *:"),
            QCoreApplication::translate("plm::Core", "e.g. Compute cell over-voltage trip and assert shutdown within 10 ms"),
            QCoreApplication::translate("plm::Core", "e.g. Deadlock, stale CAN frame accepted, integer overflow, missed 10 ms deadline"),
            QCoreApplication::translate("plm::Core", "Module / Task Effect:"),
            QCoreApplication::translate("plm::Core", "Corrupted state, missed deadline, unhandled exception, or hung task"),
            QCoreApplication::translate("plm::Core", "System / Bus Effect:"),
            QCoreApplication::translate("plm::Core", "Stale bus telemetry, erroneous actuator command, or ECU watchdog reset"),
            QCoreApplication::translate("plm::Core", "Vehicle / Operator Effect:"),
            QCoreApplication::translate("plm::Core", "Loss of propulsion, limp-home derating, false warning, or safety hazard"),
            QCoreApplication::translate("plm::Core", "e.g. Unprotected shared buffer, missing bounds check, priority inversion, uninitialized variable"),
            QCoreApplication::translate("plm::Core", "e.g. Race condition, stack overflow, watchdog starvation, bit-flip / CRC bypass"),
            {
                {QStringLiteral("sw_module"), QCoreApplication::translate("plm::Core", "Source File / Binary / ECU:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g. bms_monitor.cpp / BMS_MCU_v2.4"), {},
                 QCoreApplication::translate("plm::Core", "Source file, firmware component, binary, or target ECU hosting this software module.")},
                {QStringLiteral("sw_fault_type"), QCoreApplication::translate("plm::Core", "Software Fault Class:"), SchemaFieldKind::ComboBox,
                 {}, {QStringLiteral("Logic / Algorithm"), QStringLiteral("Timing / Deadline Miss"),
                      QStringLiteral("Concurrency / Race"), QStringLiteral("Memory / Overflow"),
                      QStringLiteral("Communication / Protocol"), QStringLiteral("Configuration / Calibration")},
                 QCoreApplication::translate("plm::Core", "Software/firmware fault taxonomy category.")},
                {QStringLiteral("integrity_level"), QCoreApplication::translate("plm::Core", "Safety Integrity Level:"), SchemaFieldKind::ComboBox,
                 {}, {QStringLiteral("N/A"), QStringLiteral("QM"),
                      QStringLiteral("ASIL-A"), QStringLiteral("ASIL-B"), QStringLiteral("ASIL-C"), QStringLiteral("ASIL-D"),
                      QStringLiteral("SIL-1"), QStringLiteral("SIL-2"), QStringLiteral("SIL-3"), QStringLiteral("SIL-4"),
                      QStringLiteral("DAL-A"), QStringLiteral("DAL-B"), QStringLiteral("DAL-C"), QStringLiteral("DAL-D")},
                 QCoreApplication::translate("plm::Core", "Assigned functional safety integrity level (ISO 26262 ASIL, IEC 61508 SIL, or DO-178C DAL).")}
            }
        };
    }

    if (fmeaType == QLatin1String("PFMEA")) {
        return {
            QStringLiteral("PFMEA"),
            QCoreApplication::translate("plm::Core", "Process FMEA (AIAG-VDA 2019): Analyze manufacturing/assembly step failures, 4M causes (Man, Machine, Material, Method, Measurement, Environment), and in-plant vs. customer effects."),
            QCoreApplication::translate("plm::Core", "Process Step / Operation *:"),
            QCoreApplication::translate("plm::Core", "e.g., Op 30 — Ultrasonic Busbar Welding / Torque HV Terminal"),
            QCoreApplication::translate("plm::Core", "Process Step Requirement *:"),
            QCoreApplication::translate("plm::Core", "e.g., Achieve 12 Nm +/- 5% clamp torque without damaging insulator"),
            QCoreApplication::translate("plm::Core", "e.g., Under-torqued fastener / Cold weld joint / Misaligned harness"),
            QCoreApplication::translate("plm::Core", "In-Plant Effect:"),
            QCoreApplication::translate("plm::Core", "Immediate scrap, rework, line stop, or operator hazard at the station"),
            QCoreApplication::translate("plm::Core", "Ship-to-Plant / Next-Op Effect:"),
            QCoreApplication::translate("plm::Core", "Impact on downstream assembly station, EOL test, or OEM assembly"),
            QCoreApplication::translate("plm::Core", "End-User Effect:"),
            QCoreApplication::translate("plm::Core", "Field failure, safety risk, or performance degradation seen by customer"),
            QCoreApplication::translate("plm::Core", "4M Process Cause (e.g., Uncalibrated torque wrench, worn weld horn)"),
            QCoreApplication::translate("plm::Core", "Process variation mechanism (e.g., Tool wear, fixture play, operator omission)"),
            {
                {QStringLiteral("four_m_category"), QCoreApplication::translate("plm::Core", "4M Cause Category:"), SchemaFieldKind::ComboBox,
                 {}, {QStringLiteral("Machine"), QStringLiteral("Method"), QStringLiteral("Man (Operator)"),
                      QStringLiteral("Material"), QStringLiteral("Measurement"), QStringLiteral("Environment")},
                 QCoreApplication::translate("plm::Core", "AIAG-VDA 4M/6M process cause classification.")},
                {QStringLiteral("workstation_tooling"), QCoreApplication::translate("plm::Core", "Workstation / Tooling / Jig:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g., Station B2 — Atlas Copco DC Nutrunner #04"), {},
                 QCoreApplication::translate("plm::Core", "Machine, fixture, or tooling performing this process step.")},
                {QStringLiteral("process_characteristic"), QCoreApplication::translate("plm::Core", "Product / Process Characteristic:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g., Joint resistance < 0.2 mOhm / Torque 12 Nm"), {},
                 QCoreApplication::translate("plm::Core", "Measurable process parameter or product characteristic controlled at this step.")}
            }
        };
    }

    if (fmeaType == QLatin1String("SFMEA")) {
        return {
            QStringLiteral("SFMEA"),
            QCoreApplication::translate("plm::Core", "System FMEA (Architecture & Integration): Analyze functional failures across subsystem boundaries, mission modes, cascading effects, and system-level redundancy / fail-safe barriers."),
            QCoreApplication::translate("plm::Core", "System / Subsystem Node *:"),
            QCoreApplication::translate("plm::Core", "e.g., HV Power Distribution & BMS Safety Chain"),
            QCoreApplication::translate("plm::Core", "System Function / Mission Mode *:"),
            QCoreApplication::translate("plm::Core", "e.g., Maintain HV isolation and safely interrupt fault current in Drive mode"),
            QCoreApplication::translate("plm::Core", "e.g., Loss of CAN heartbeat / Uncommanded shutdown / Fault propagation"),
            QCoreApplication::translate("plm::Core", "Subsystem-Level Effect:"),
            QCoreApplication::translate("plm::Core", "Immediate effect within the local subsystem boundary"),
            QCoreApplication::translate("plm::Core", "Vehicle / System-Wide Effect:"),
            QCoreApplication::translate("plm::Core", "Cascading impact across interacting subsystems or vehicle dynamics"),
            QCoreApplication::translate("plm::Core", "Mission / Operator Effect:"),
            QCoreApplication::translate("plm::Core", "Impact on operator safety, mission completion, or regulatory compliance"),
            QCoreApplication::translate("plm::Core", "System-level root cause (e.g., Single-point power rail failure, timing race)"),
            QCoreApplication::translate("plm::Core", "Propagation mechanism (e.g., Common-cause failure, bus contention, thermal coupling)"),
            {
                {QStringLiteral("operational_mode"), QCoreApplication::translate("plm::Core", "Operational Mode / Mission Phase:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g., High-Speed Track / Regenerative Braking / Charging"), {},
                 QCoreApplication::translate("plm::Core", "Operational scenario in which this system failure is analyzed.")},
                {QStringLiteral("interacting_subsystems"), QCoreApplication::translate("plm::Core", "Interacting Subsystems / Interfaces:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g., BMS -> VCU -> Inverter -> Shutdown Circuit"), {},
                 QCoreApplication::translate("plm::Core", "Upstream and downstream subsystems coupled to this failure path.")},
                {QStringLiteral("redundancy_failsafe"), QCoreApplication::translate("plm::Core", "Redundancy / Fail-Safe Barrier:"), SchemaFieldKind::LineEdit,
                 QCoreApplication::translate("plm::Core", "e.g., Hardware IMD latch independent of MCU software"), {},
                 QCoreApplication::translate("plm::Core", "Architectural fault-tolerance or fail-safe mechanism.")}
            }
        };
    }

    // DFMEA (default)
    return {
        QStringLiteral("DFMEA"),
        QCoreApplication::translate("plm::Core", "Design FMEA (AIAG-VDA 2019): Analyze physical component or software design element failures, degradation mechanisms, interface boundaries, and design verification controls."),
        QCoreApplication::translate("plm::Core", "Design Element / Component *:"),
        QCoreApplication::translate("plm::Core", "e.g., High-Voltage Precharge Relay / Watchdog Timer"),
        QCoreApplication::translate("plm::Core", "Design Function && Spec *:"),
        QCoreApplication::translate("plm::Core", "e.g., Limit bus inrush current below 15 A during 400 V precharge"),
        QCoreApplication::translate("plm::Core", "e.g., Contacts welded closed / Coil open circuit / Fails to open on command"),
        QCoreApplication::translate("plm::Core", "Local Component Effect:"),
        QCoreApplication::translate("plm::Core", "Immediate effect on the component or assembly itself"),
        QCoreApplication::translate("plm::Core", "Next-Higher Assembly / System Effect:"),
        QCoreApplication::translate("plm::Core", "Effect on the parent subsystem or overall product behavior"),
        QCoreApplication::translate("plm::Core", "End-User / Regulatory Effect:"),
        QCoreApplication::translate("plm::Core", "Effect noticed by the operator, driver, end user, or safety compliance"),
        QCoreApplication::translate("plm::Core", "Design root cause (e.g., Insufficient contact rating, inadequate creepage margin)"),
        QCoreApplication::translate("plm::Core", "Physical / logical mechanism (e.g., Arc welding, thermal fatigue, corrosion, stack overflow)"),
        {
            {QStringLiteral("part_drawing_ref"), QCoreApplication::translate("plm::Core", "Part Number / CAD / Schematic Ref:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., P/N TE-EV200AAANA / Sheet 04-HV-PRECHARGE"), {},
             QCoreApplication::translate("plm::Core", "Part number, CAD assembly ID, or schematic reference designator.")},
            {QStringLiteral("design_interface"), QCoreApplication::translate("plm::Core", "Interface / Boundary Condition:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., 400 V DC bus capacitance 1200 uF, 85 °C enclosure ambient"), {},
             QCoreApplication::translate("plm::Core", "Electrical, mechanical, or thermal boundary loads acting on the component.")},
            {QStringLiteral("design_verification_ref"), QCoreApplication::translate("plm::Core", "Design Verification / Analysis Ref:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., SPICE Precharge Sim v2.1 / DVP&R Thermal Cycling"), {},
             QCoreApplication::translate("plm::Core", "Simulation, FEA/CFD, or DVP&R test validating design margin.")}
        }
    };
}

// ---------------------------------------------------------------------------
// Test Case Execution-Method Schemas (IBM ETM / Polarion QA / NI TestStand)
// ---------------------------------------------------------------------------
QString testCaseExecutionGuidance(const QString& execType) {
    if (execType == QLatin1String("Automated"))
        return QCoreApplication::translate("plm::Core", "Automated Script / CI Verification: Link the exact test script/target, test runner framework, and CI trigger cadence.");
    if (execType == QLatin1String("SIL"))
        return QCoreApplication::translate("plm::Core", "Software-in-the-Loop (SIL) Verification: Specify the compiled target binary/build, host simulation environment, and fault-injection scenarios.");
    if (execType == QLatin1String("MIL"))
        return QCoreApplication::translate("plm::Core", "Model-in-the-Loop (MIL) Verification: Specify the plant/controller model revision, simulation toolchain, and numerical solver/time-step configuration.");
    if (execType == QLatin1String("HIL/Bench"))
        return QCoreApplication::translate("plm::Core", "Laboratory Bench / HIL Verification: Define the test rig profile, calibrated instruments, stimulus limits, and DAQ/telemetry channels.");
    if (execType == QLatin1String("Track/Field"))
        return QCoreApplication::translate("plm::Core", "Track / Field Operational Verification: Document venue/site, mandatory safety briefing/marshal protocol, weather bounds, and data logging setup.");
    return QCoreApplication::translate("plm::Core", "Manual Inspection / Procedure: Define the qualified operator role, inspection/pass criteria, and reference test procedure.");
}

QList<ArtifactFieldDef> testCaseExecutionFields(const QString& execType) {
    if (execType == QLatin1String("Automated")) {
        return {
            {QStringLiteral("script_path"), QCoreApplication::translate("plm::Core", "Automation Script / Test ID:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., tests/hil/test_bms_overtemp.py::test_cutoff_500ms"), {},
             QCoreApplication::translate("plm::Core", "Repository path or test identifier executed by the automation runner.")},
            {QStringLiteral("ci_framework"), QCoreApplication::translate("plm::Core", "Framework / CI Runner:"), SchemaFieldKind::ComboBox,
             {}, {QStringLiteral("pytest / Python"), QStringLiteral("GoogleTest / CTest"),
                  QStringLiteral("NI TestStand / LabVIEW"), QStringLiteral("Vector CANoe / vTESTstudio"),
                  QStringLiteral("MATLAB / Simulink Test"), QStringLiteral("Robot Framework"), QStringLiteral("Custom Script")},
             QCoreApplication::translate("plm::Core", "Automated test execution framework or CI environment.")},
            {QStringLiteral("trigger_cadence"), QCoreApplication::translate("plm::Core", "Execution Trigger:"), SchemaFieldKind::ComboBox,
             {}, {QStringLiteral("Every Pull Request (CI)"), QStringLiteral("Nightly Build"),
                  QStringLiteral("Release Candidate Gate"), QStringLiteral("On-Demand Bench Trigger")},
             QCoreApplication::translate("plm::Core", "When this automated test runs in the engineering pipeline.")}
        };
    }
    if (execType == QLatin1String("SIL")) {
        return {
            {QStringLiteral("sil_binary"), QCoreApplication::translate("plm::Core", "Compiled Binary / Build:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., build/sil/vcu_firmware_v2.4.elf"), {},
             QCoreApplication::translate("plm::Core", "Compiled software binary, shared library, or container build executed in SIL.")},
            {QStringLiteral("sim_environment"), QCoreApplication::translate("plm::Core", "Simulation Environment:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., Linux x86_64 Docker / QEMU ARM Cortex-M7 / FMI 2.0"), {},
             QCoreApplication::translate("plm::Core", "Host runtime, target emulator, or co-simulation environment running the SIL binary.")},
            {QStringLiteral("fault_injection"), QCoreApplication::translate("plm::Core", "Fault Injection / Scenarios:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., CAN bus-off, sensor stuck-high, 50 ms frame drop"), {},
             QCoreApplication::translate("plm::Core", "Fault-injection profiles or corner-case scenarios exercised during SIL testing.")}
        };
    }
    if (execType == QLatin1String("MIL")) {
        return {
            {QStringLiteral("model_ref"), QCoreApplication::translate("plm::Core", "Model / Plant Version:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., models/bms_thermal_plant_v3.2.slx @ git:a1b2c3d"), {},
             QCoreApplication::translate("plm::Core", "Plant and controller model reference, version, or source revision.")},
            {QStringLiteral("sim_tool"), QCoreApplication::translate("plm::Core", "Simulation Tool:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., MATLAB/Simulink R2025a / Modelica / Amesim"), {},
             QCoreApplication::translate("plm::Core", "Modeling and simulation toolchain executing the MIL scenario.")},
            {QStringLiteral("solver_config"), QCoreApplication::translate("plm::Core", "Solver / Time Step:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., Fixed-step ode4 (Runge-Kutta), dt = 1 ms"), {},
             QCoreApplication::translate("plm::Core", "Numerical solver type, step size, and tolerance settings.")}
        };
    }
    if (execType == QLatin1String("HIL/Bench")) {
        return {
            {QStringLiteral("hil_rig_profile"), QCoreApplication::translate("plm::Core", "Bench / HIL Rig Configuration:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., dSPACE SCALEXIO + Chroma 62050H Programmable HV PSU"), {},
             QCoreApplication::translate("plm::Core", "Hardware-in-the-loop simulator or bench rack configuration.")},
            {QStringLiteral("daq_channels"), QCoreApplication::translate("plm::Core", "DAQ / Telemetry Channels:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., CH1: Bus Voltage (10 kHz), CH2: Contactor Cmd, CAN 0x301"), {},
             QCoreApplication::translate("plm::Core", "Signals and sampling rates recorded during execution.")},
            {QStringLiteral("calibration_req"), QCoreApplication::translate("plm::Core", "Calibration / Rig Safety Check:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., HV interlock verified, isolation monitor active, probes cal valid"), {},
             QCoreApplication::translate("plm::Core", "Pre-run bench calibration or electrical safety verification.")}
        };
    }
    if (execType == QLatin1String("Track/Field")) {
        return {
            {QStringLiteral("test_venue"), QCoreApplication::translate("plm::Core", "Test Venue / Track / Site:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., Skidpad / Proving Ground East Straight / Field Site A"), {},
             QCoreApplication::translate("plm::Core", "Physical site or track layout where the test is conducted.")},
            {QStringLiteral("safety_protocol"), QCoreApplication::translate("plm::Core", "Safety Briefing && Marshal Protocol:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., ESO on site, Class 0 HV gloves, fire extinguisher & spotter ready"), {},
             QCoreApplication::translate("plm::Core", "Mandatory field safety controls and personnel roles.")},
            {QStringLiteral("telemetry_setup"), QCoreApplication::translate("plm::Core", "Telemetry / Data Logger Profile:"), SchemaFieldKind::LineEdit,
             QCoreApplication::translate("plm::Core", "e.g., MoTeC C125 100 Hz CAN log + synchronized GoPro video"), {},
             QCoreApplication::translate("plm::Core", "Onboard logging or live telemetry profile required to capture evidence.")}
        };
    }

    // Manual (default)
    return {
        {QStringLiteral("operator_role"), QCoreApplication::translate("plm::Core", "Qualified Operator / Inspector Role:"), SchemaFieldKind::LineEdit,
         QCoreApplication::translate("plm::Core", "e.g., HV Electrical Safety Officer / QA Engineer"), {},
         QCoreApplication::translate("plm::Core", "Role or certification required to execute this manual procedure.")},
        {QStringLiteral("reference_procedure"), QCoreApplication::translate("plm::Core", "Reference Procedure / SOP:"), SchemaFieldKind::LineEdit,
         QCoreApplication::translate("plm::Core", "e.g., SOP-HV-012 Rev C / Tech Inspection Sheet §4.2"), {},
         QCoreApplication::translate("plm::Core", "External standard operating procedure or checklist document.")},
        {QStringLiteral("pass_observation"), QCoreApplication::translate("plm::Core", "Pass / Fail Observation Criteria:"), SchemaFieldKind::LineEdit,
         QCoreApplication::translate("plm::Core", "e.g., Visual LED green, multimeter reads < 0.1 Ohm, zero fault flags"), {},
         QCoreApplication::translate("plm::Core", "Objective observation defining a clean manual pass.")}
    };
}

QString schemaFieldLabel(const QList<ArtifactFieldDef>& defs, const QString& key) {
    for (const auto& d : defs) {
        if (d.key == key) {
            QString lbl = d.label;
            if (lbl.endsWith(QLatin1Char(':'))) lbl.chop(1);
            return lbl;
        }
    }
    return prettifyKey(key);
}

QString requirementTypeFieldLabel(const QString& reqType, const QString& key) {
    const auto defs = requirementCategoryFields(reqType);
    for (const auto& d : defs) {
        if (d.key == key) return schemaFieldLabel(defs, key);
    }
    // Search across all categories in case reqType changed
    const QStringList allCats = {
        QStringLiteral("Functional"), QStringLiteral("NonFunctional"), QStringLiteral("Safety"),
        QStringLiteral("Security"), QStringLiteral("Regulatory"), QStringLiteral("Performance"),
        QStringLiteral("Interface"), QStringLiteral("Environmental"), QStringLiteral("Manufacturing")
    };
    for (const QString& cat : allCats) {
        const auto cDefs = requirementCategoryFields(cat);
        for (const auto& d : cDefs) {
            if (d.key == key) return schemaFieldLabel(cDefs, key);
        }
    }
    return prettifyKey(key);
}

QString fmeaTypeFieldLabel(const QString& key) {
    for (const QString& t : fmeaTypes()) {
        const auto prof = fmeaTypeProfile(t);
        for (const auto& d : prof.extraFields) {
            if (d.key == key) return schemaFieldLabel(prof.extraFields, key);
        }
    }
    return prettifyKey(key);
}

QString testCaseTypeFieldLabel(const QString& execType, const QString& key) {
    const auto defs = testCaseExecutionFields(execType);
    for (const auto& d : defs) {
        if (d.key == key) return schemaFieldLabel(defs, key);
    }
    const QStringList allExec = {
        QStringLiteral("Manual"), QStringLiteral("Automated"),
        QStringLiteral("SIL"), QStringLiteral("MIL"),
        QStringLiteral("HIL/Bench"), QStringLiteral("Track/Field")
    };
    for (const QString& ex : allExec) {
        const auto eDefs = testCaseExecutionFields(ex);
        for (const auto& d : eDefs) {
            if (d.key == key) return schemaFieldLabel(eDefs, key);
        }
    }
    return prettifyKey(key);
}

} // namespace plm
