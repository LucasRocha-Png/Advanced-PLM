#include "core/index/SqliteIndex.h"
#include "core/model/CommonTypes.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WikiPage.h"
#include "core/model/WorkItem.h"
#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/RepositoryManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPen>
#include <QTemporaryDir>
#include <QTextStream>

#include <cstdlib>
#include <iostream>

using namespace plm;

namespace {

void must(bool ok, const QString& what) {
    if (!ok) {
        std::cerr << "ERROR: " << what.toStdString() << std::endl;
        std::exit(1);
    }
}

bool generateSystemBlockDiagramPng(const QString& outPngPath) {
    QImage img(960, 540, QImage::Format_ARGB32);
    img.fill(QColor(248, 250, 252));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Subtle engineering grid
    p.setPen(QPen(QColor(226, 232, 240), 1));
    for (int x = 0; x < 960; x += 40) p.drawLine(x, 0, x, 540);
    for (int y = 0; y < 540; y += 40) p.drawLine(0, y, 960, y);

    // Outer border & title block
    p.setPen(QPen(QColor(30, 41, 59), 2));
    p.drawRect(12, 12, 936, 516);
    p.fillRect(14, 14, 932, 52, QColor(15, 23, 42));
    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 14, QFont::Bold));
    p.drawText(QRect(26, 18, 700, 44), Qt::AlignVCenter | Qt::AlignLeft,
               QStringLiteral("Autonomous Rover MK-IV — 48V Power & CAN-FD Avionics Architecture"));
    p.setFont(QFont(QStringLiteral("Sans"), 10));
    p.drawText(QRect(740, 18, 195, 44), Qt::AlignVCenter | Qt::AlignRight,
               QStringLiteral("DOC: ROV-DIAG-001 Rev B"));

    auto drawBlock = [&](const QRect& r, const QColor& fill, const QColor& border,
                         const QString& title, const QString& subtitle) {
        p.setPen(QPen(border, 2));
        p.setBrush(fill);
        p.drawRoundedRect(r, 8, 8);
        p.setPen(QColor(15, 23, 42));
        p.setFont(QFont(QStringLiteral("Sans"), 11, QFont::Bold));
        p.drawText(r.adjusted(8, 8, -8, -26), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, title);
        p.setPen(QColor(51, 65, 85));
        p.setFont(QFont(QStringLiteral("Sans"), 9));
        p.drawText(r.adjusted(8, 34, -8, -6), Qt::AlignCenter | Qt::TextWordWrap, subtitle);
    };

    // Power path blocks (top row)
    drawBlock(QRect(50, 110, 210, 95), QColor(254, 243, 199), QColor(217, 119, 6),
              QStringLiteral("14S LiFePO4 Pack (BMS)"),
              QStringLiteral("44.8V Nom / 60Ah\nDual NTC + Contactor"));
    drawBlock(QRect(360, 110, 220, 95), QColor(254, 226, 226), QColor(220, 38, 38),
              QStringLiteral("HV PDU & E-Stop Interlock"),
              QStringLiteral("Main Contactor + Precharge\nTrip Latency <= 10 ms"));
    drawBlock(QRect(680, 110, 230, 95), QColor(219, 234, 254), QColor(37, 99, 235),
              QStringLiteral("6x Wheel Hub Inverters"),
              QStringLiteral("48V BLDC FOC Drives\nMax Rover Speed: 4.5 m/s"));

    // Compute & Avionics blocks (bottom row)
    drawBlock(QRect(50, 320, 230, 105), QColor(220, 252, 231), QColor(22, 163, 74),
              QStringLiteral("Flight Computer (AVI)"),
              QStringLiteral("Jetson Orin NX + Safety MCU\nROS2 Nav + Watchdog"));
    drawBlock(QRect(365, 320, 220, 105), QColor(237, 233, 254), QColor(124, 58, 237),
              QStringLiteral("CAN-FD 1 Mbps Backbone"),
              QStringLiteral("120 Ohm Terminated Diff Pair\n24-pin Deutsch ICD Harness"));
    drawBlock(QRect(675, 320, 235, 105), QColor(224, 242, 254), QColor(2, 132, 199),
              QStringLiteral("LiDAR / Stereo / IMU / RF"),
              QStringLiteral("5.8 GHz Digital Telemetry\nIP65 Sealed Payload Bay"));

    // Power arrows (Red)
    p.setPen(QPen(QColor(220, 38, 38), 3));
    p.drawLine(260, 157, 360, 157);
    p.drawLine(580, 157, 680, 157);

    // CAN-FD arrows (Purple)
    p.setPen(QPen(QColor(124, 58, 237), 2.5));
    p.drawLine(155, 205, 155, 265);
    p.drawLine(155, 265, 475, 265);
    p.drawLine(475, 265, 475, 320);
    p.drawLine(280, 372, 365, 372);
    p.drawLine(585, 372, 675, 372);
    p.drawLine(795, 205, 795, 265);
    p.drawLine(795, 265, 475, 265);

    // Labels on links
    p.setFont(QFont(QStringLiteral("Sans"), 8, QFont::Bold));
    p.setPen(QColor(185, 28, 28));
    p.drawText(268, 148, QStringLiteral("48V / 80A"));
    p.drawText(590, 148, QStringLiteral("48V Bus"));
    p.setPen(QColor(109, 40, 217));
    p.drawText(285, 257, QStringLiteral("CAN-FD 1 Mbps (5 ms Cycle)"));

    // Footer legend
    p.setPen(QColor(71, 85, 105));
    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.drawText(28, 505, QStringLiteral("Legend:  Red = 48V High-Current Power Bus   |   Purple = Deterministic CAN-FD & E-Stop Loop   |   Target Mass <= 38.5 kg"));

    p.end();
    return img.save(outPngPath, "PNG");
}

bool generateOscilloscopeEvidencePng(const QString& outPngPath) {
    QImage img(800, 420, QImage::Format_ARGB32);
    img.fill(QColor(15, 23, 42));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Scope graticule
    p.setPen(QPen(QColor(51, 65, 85), 1, Qt::DotLine));
    for (int x = 60; x <= 760; x += 70) p.drawLine(x, 50, x, 360);
    for (int y = 50; y <= 360; y += 31) p.drawLine(60, y, 760, y);

    p.setPen(QPen(QColor(148, 163, 184), 1.5));
    p.drawRect(60, 50, 700, 310);

    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 11, QFont::Bold));
    p.drawText(60, 32, QStringLiteral("ROV-TEX-001 Bench Capture: Emergency Stop & 48V Bus Decay (CH1: Bus V, CH2: E-Stop)"));

    // CH1: 48V Bus decay after t=340
    p.setPen(QPen(QColor(56, 189, 248), 2.5));
    QPolygonF ch1;
    for (int i = 0; i <= 140; ++i) {
        const double x = 60 + i * 5.0;
        double y = 110.0;
        if (x > 340.0) {
            const double t = (x - 340.0) / 80.0;
            y = 330.0 - 220.0 * qExp(-t * 1.8);
        }
        ch1 << QPointF(x, y);
    }
    p.drawPolyline(ch1);

    // CH2: E-Stop digital trigger falling edge at x=310 (6 ms prior to decay)
    p.setPen(QPen(QColor(250, 204, 21), 2.5));
    QPolygonF ch2;
    ch2 << QPointF(60, 220) << QPointF(310, 220) << QPointF(312, 330) << QPointF(760, 330);
    p.drawPolyline(ch2);

    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.setPen(QColor(56, 189, 248));
    p.drawText(70, 390, QStringLiteral("CH1: HV Bus 48.0V -> <5V (10 V/div)"));
    p.setPen(QColor(250, 204, 21));
    p.drawText(340, 390, QStringLiteral("CH2: E-Stop Loop (Measured Trip = 8.4 ms, PASS <= 15 ms)"));

    p.end();
    return img.save(outPngPath, "PNG");
}

bool generateEnvelopeDatasheetPdf(const QString& outPdfPath) {
    QPdfWriter writer(outPdfPath);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(150);
    writer.setTitle(QStringLiteral("Autonomous Rover MK-IV — Structural & Thermal Envelope Datasheet"));

    QPainter p(&writer);
    p.setRenderHint(QPainter::Antialiasing, true);

    const int pageW = writer.width();

    // Header banner
    p.fillRect(0, 0, pageW, 130, QColor(15, 23, 42));
    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 18, QFont::Bold));
    p.drawText(QRect(45, 22, pageW - 90, 50), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("AUTONOMOUS ROVER MK-IV — STRUCTURAL & THERMAL DATASHEET"));
    p.setFont(QFont(QStringLiteral("Sans"), 11));
    p.drawText(QRect(45, 76, pageW - 90, 35), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Document ID: MECH-DS-001 Rev B   |   Reference Requirement: MECH-REQ-001   |   Standard: EN ISO 13849-1 / IP65"));

    int y = 175;
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 13, QFont::Bold));
    p.drawText(45, y, QStringLiteral("1. Mechanical & Environmental Qualification Summary"));
    y += 28;

    // Specification table
    struct Row { QString param; QString spec; QString verified; };
    const QList<Row> rows = {
        {QStringLiteral("Chassis Primary Alloy"), QStringLiteral("Aluminum 6061-T6 (CNC Pocketed)"), QStringLiteral("Cert #AL-2026-441")},
        {QStringLiteral("Structural Safety Factor"), QStringLiteral(">= 2.0 at 4g Shock Load"), QStringLiteral("2.35 (FEA + Static Load)")},
        {QStringLiteral("Ingress Protection Rating"), QStringLiteral("IP65 Dust-Tight & Water-Jet"), QStringLiteral("Pending DVT Fixture")},
        {QStringLiteral("Operating Ambient Temp"), QStringLiteral("-20 C to +55 C Continuous"), QStringLiteral("Chamber Profile Qualified")},
        {QStringLiteral("CNC Pocket Tolerance"), QStringLiteral("+/- 0.10 mm Bearing Bores"), QStringLiteral("100% CMM Cell #2")}
    };

    const int col1 = 45, col2 = 340, col3 = 720, rowH = 44, tblW = pageW - 90;
    p.fillRect(col1, y, tblW, rowH, QColor(226, 232, 240));
    p.setPen(QPen(QColor(100, 116, 139), 1));
    p.drawRect(col1, y, tblW, rowH);
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 10, QFont::Bold));
    p.drawText(col1 + 10, y + 28, QStringLiteral("Parameter"));
    p.drawText(col2 + 10, y + 28, QStringLiteral("Requirement Target"));
    p.drawText(col3 + 10, y + 28, QStringLiteral("Verification Evidence"));
    y += rowH;

    p.setFont(QFont(QStringLiteral("Sans"), 10));
    for (int i = 0; i < rows.size(); ++i) {
        if (i % 2 == 1) p.fillRect(col1, y, tblW, rowH, QColor(248, 250, 252));
        p.setPen(QPen(QColor(148, 163, 184), 1));
        p.drawRect(col1, y, tblW, rowH);
        p.setPen(QColor(30, 41, 59));
        p.drawText(col1 + 10, y + 28, rows[i].param);
        p.drawText(col2 + 10, y + 28, rows[i].spec);
        p.drawText(col3 + 10, y + 28, rows[i].verified);
        y += rowH;
    }

    y += 55;
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 13, QFont::Bold));
    p.drawText(45, y, QStringLiteral("2. Chassis Envelope Cross-Section (mm)"));
    y += 28;

    // Simple dimensioned chassis drawing
    const QRect box(120, y + 20, pageW - 240, 240);
    p.setPen(QPen(QColor(37, 99, 235), 2.5));
    p.setBrush(QColor(239, 246, 255));
    p.drawRect(box);
    p.setBrush(QColor(219, 234, 254));
    p.drawRect(box.adjusted(30, 30, -30, -30));
    p.setPen(QColor(30, 41, 59));
    p.setFont(QFont(QStringLiteral("Sans"), 10));
    p.drawText(box, Qt::AlignCenter, QStringLiteral("Sealed Electronics & 14S Battery Bay\n720 mm (L) x 540 mm (W) x 240 mm (H)\nEPDM O-Ring Seal Groove: 3.0 mm Compression"));

    p.end();
    return QFileInfo(outPdfPath).size() > 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);

    const QString rawTarget = (argc > 1) ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("./validation_project");
    const QString targetDir = QDir::cleanPath(QDir(rawTarget).absolutePath());

    if (QDir(targetDir).exists()) {
        must(QDir(targetDir).removeRecursively(), QStringLiteral("Failed to clean existing directory: %1").arg(targetDir));
    }
    must(QDir().mkpath(targetDir), QStringLiteral("Failed to create target directory: %1").arg(targetDir));

    QTemporaryDir assetTmp;
    must(assetTmp.isValid(), QStringLiteral("Failed to create temporary asset directory"));

    WorkspaceService ws;

    // =========================================================================
    // 1. 3-Level Project Hierarchy & Inheritance
    // =========================================================================
    ProjectConfig rootCfg = makeDefaultProjectConfig(
        QStringLiteral("Autonomous Rover MK-IV"), QStringLiteral("ROV"), QStringLiteral("nasa_se"));
    rootCfg.id = QStringLiteral("autonomous-rover-mk-iv");
    rootCfg.description = QStringLiteral(
        "Field-autonomous 6-wheel rover with 48V LiFePO4 powertrain, CAN-FD avionics, and IP65 chassis.");
    rootCfg.sprints = {
        QStringLiteral("Sprint-01-SRR"),
        QStringLiteral("Sprint-02-CDR-Prep"),
        QStringLiteral("Sprint-03-Integration")
    };
    rootCfg.customDefaults.insert(QStringLiteral("nominal_bus_voltage"), QStringLiteral("48V"));
    rootCfg.customDefaults.insert(QStringLiteral("ambient_temp_range"), QStringLiteral("-20C to +55C"));
    rootCfg.customDefaults.insert(QStringLiteral("telemetry_rate_hz"), QStringLiteral("50"));
    rootCfg.customDefaults.insert(QStringLiteral("max_curb_mass_kg"), QStringLiteral("38.5"));

    QString err;
    must(ws.createWorkspace(targetDir, rootCfg, true, QStringLiteral("nasa_se"), &err), err);

    // Subproject 1: Avionics & Control (inherits: true)
    ProjectConfig aviCfg;
    aviCfg.id = QStringLiteral("avionics");
    aviCfg.name = QStringLiteral("Avionics & Control");
    aviCfg.prefix = QStringLiteral("AVI");
    aviCfg.description = QStringLiteral("Flight computer, ROS2 autonomy stack, CAN-FD backbone, and sensor suite.");
    aviCfg.templateName = QStringLiteral("nasa_se");
    aviCfg.inherits = true;
    aviCfg.customDefaults.insert(QStringLiteral("can_bitrate"), QStringLiteral("1Mbps"));
    must(ws.createSubproject(QString(), QStringLiteral("avionics"), aviCfg, &err), err);

    // Nested Subproject 1.1: Battery Management System (inherits: true + overrides)
    ProjectConfig bmsCfg;
    bmsCfg.id = QStringLiteral("bms");
    bmsCfg.name = QStringLiteral("Battery Management System");
    bmsCfg.prefix = QStringLiteral("BMS");
    bmsCfg.description = QStringLiteral("14S LiFePO4 pack supervision, passive balancing, and safety contactor interlock.");
    bmsCfg.templateName = QStringLiteral("nasa_se");
    bmsCfg.inherits = true;
    bmsCfg.customDefaults.insert(QStringLiteral("nominal_bus_voltage"), QStringLiteral("44.8V Nominal / 51.1V Max (14S LiFePO4)"));
    bmsCfg.customDefaults.insert(QStringLiteral("cell_chemistry"), QStringLiteral("LiFePO4 21700"));
    bmsCfg.fmeaSeverityScale.insert(10, QStringLiteral("10 - Thermal runaway, cell venting, or HV arc WITHOUT warning"));
    bmsCfg.fmeaSeverityScale.insert(9, QStringLiteral("9 - HV isolation fault or BMS trip WITH prior warning"));
    must(ws.createSubproject(QStringLiteral("subprojects/avionics"), QStringLiteral("bms"), bmsCfg, &err), err);

    // Subproject 2: Mechanical & Chassis (inherits: false + custom disciplines/subsystems)
    ProjectConfig mechCfg = makeDefaultProjectConfig(
        QStringLiteral("Mechanical & Chassis"), QStringLiteral("MECH"), QStringLiteral("nasa_se"));
    mechCfg.id = QStringLiteral("mechanical");
    mechCfg.description = QStringLiteral("Rocker-bogie suspension, 6061-T6 chassis, wheel hubs, and thermal shielding.");
    mechCfg.inherits = false;
    mechCfg.disciplines = {
        QStringLiteral("Mechanical"),
        QStringLiteral("Structural"),
        QStringLiteral("Thermal"),
        QStringLiteral("Manufacturing"),
        QStringLiteral("Materials"),
        QStringLiteral("Safety")
    };
    mechCfg.subsystems = {
        QStringLiteral("RockerBogie"),
        QStringLiteral("ChassisFrame"),
        QStringLiteral("WheelHub"),
        QStringLiteral("PayloadBay"),
        QStringLiteral("ThermalShield")
    };
    mechCfg.programIncrements = {QStringLiteral("MECH-PI-1-Frame"), QStringLiteral("MECH-PI-2-Mobility")};
    mechCfg.sprints = rootCfg.sprints;
    mechCfg.customDefaults.insert(QStringLiteral("chassis_alloy"), QStringLiteral("6061-T6"));
    mechCfg.customDefaults.insert(QStringLiteral("safety_factor_min"), QStringLiteral("2.0"));
    must(ws.createSubproject(QString(), QStringLiteral("mechanical"), mechCfg, &err), err);

    const QString pRoot;
    const QString pAvi = QStringLiteral("subprojects/avionics");
    const QString pBms = QStringLiteral("subprojects/avionics/subprojects/bms");
    const QString pMech = QStringLiteral("subprojects/mechanical");

    // =========================================================================
    // 2. Wiki Pages (Root + Subprojects)
    // =========================================================================
    {
        WikiPage idx;
        idx.relativePath = QStringLiteral("index.md");
        idx.title = QStringLiteral("Autonomous Rover MK-IV — Engineering Portal");
        idx.content = QStringLiteral(
            "# Autonomous Rover MK-IV — Engineering Portal\n\n"
            "Welcome to the **Autonomous Rover MK-IV (`ROV`)** validation workspace. "
            "All artifacts are stored as Git-friendly YAML and Markdown files and indexed in SQLite.\n\n"
            "## Key Entry Points (Clickable Traceability)\n\n"
            "- Top-level mobility requirement: [[ROV-REQ-001]]\n"
            "- Primary integration task: [[ROV-TASK-001]]\n"
            "- Field qualification test case: [[ROV-TC-001]]\n"
            "- Unmitigated high-AP safety risk: [[ROV-FM-001]]\n\n"
            "## Project Hierarchy & Inheritance\n\n"
            "| Project | Prefix | Path | Inherits | Notes |\n"
            "| :--- | :--- | :--- | :--- | :--- |\n"
            "| Autonomous Rover MK-IV | `ROV` | `/` | `false` | Root `nasa_se` lifecycle (active: `phase-c`) |\n"
            "| Avionics & Control | `AVI` | `subprojects/avionics` | `true` | Inherits disciplines/scales, adds `can_bitrate` |\n"
            "| Battery Management System | `BMS` | `subprojects/avionics/subprojects/bms` | `true` | Overrides `nominal_bus_voltage` and FMEA S=9/10 |\n"
            "| Mechanical & Chassis | `MECH` | `subprojects/mechanical` | `false` | Custom Mechanical/Structural/Thermal disciplines |\n\n"
            "## CAN-FD Heartbeat Frame Contract\n\n"
            "```cpp\n"
            "struct RoverHeartbeatFrame {\n"
            "    uint32_t timestamp_ms;\n"
            "    uint16_t bus_voltage_mv;   // 44800 mV nominal\n"
            "    int16_t  pack_current_da;  // 0.1 A resolution\n"
            "    uint8_t  estop_state;      // 0xA5 = ARMED, 0x00 = TRIPPED\n"
            "    uint8_t  crc8;\n"
            "};\n"
            "```\n\n"
            "See also: `architecture/system_overview.md`, `reviews/pdr_minutes.md`, and `guides/validation_checklist.md`.\n");
        must(ws.saveWikiPage(pRoot, idx), QStringLiteral("save root wiki index.md"));

        WikiPage arch;
        arch.relativePath = QStringLiteral("architecture/system_overview.md");
        arch.title = QStringLiteral("System Architecture & Power/Data Budgets");
        arch.content = QStringLiteral(
            "# System Architecture & Power/Data Budgets\n\n"
            "## 1. Electrical & Control Partitioning\n\n"
            "The 48V traction bus supplies six BLDC hub actuators through the HV PDU, supervised by the BMS "
            "([[BMS-REQ-001]]). Command and telemetry frames traverse a deterministic 1 Mbps CAN-FD bus "
            "([[AVI-REQ-001]]) enclosed in an IP65 6061-T6 chassis ([[MECH-REQ-001]]).\n\n"
            "## 2. Mass & Power Budget\n\n"
            "| Subsystem | Mass (kg) | Nominal Power (W) | Peak Power (W) |\n"
            "| :--- | ---: | ---: | ---: |\n"
            "| 14S LiFePO4 Battery + BMS | 11.4 | 12 | 3500 (discharge) |\n"
            "| Chassis & Rocker-Bogie | 16.2 | 0 | 0 |\n"
            "| 6x Wheel Hubs & Drives | 7.6 | 420 | 1800 |\n"
            "| Avionics & Perception | 2.1 | 65 | 110 |\n"
            "| **Total** | **37.3** | **497** | **2260** |\n\n"
            "Emergency stop reaction must satisfy [[ROV-REQ-002]] (<= 15 ms).\n");
        must(ws.saveWikiPage(pRoot, arch), QStringLiteral("save architecture/system_overview.md"));

        WikiPage pdr;
        pdr.relativePath = QStringLiteral("reviews/pdr_minutes.md");
        pdr.title = QStringLiteral("SRR & Preliminary Design Review (PDR) Minutes");
        pdr.content = QStringLiteral(
            "# SRR & Preliminary Design Review (PDR) Minutes\n\n"
            "- **Date:** 2026-11-18 (SRR) / 2026-12-10 (PDR)\n"
            "- **Reviewers:** Dr. Elena Vance, Sofia Almeida, Liam Patel, Carlos Mendez\n"
            "- **Outcome:** SRR PassedWithWaivers (`WVR-01`); PDR ReadyForReview\n\n"
            "## Waiver WVR-01\n\n"
            "Thermal chamber margin analysis was deferred from SRR to PDR with interim bench derating.\n\n"
            "## Action Items\n\n"
            "- [[ROV-TASK-002]]: Freeze SRR baseline package (`ROV-BL-001`).\n"
            "- [[AVI-FM-001]]: Complete CAN-FD bus-off auto-recovery watchdog verification.\n"
            "- [[BMS-BUG-001]]: Resolve 14.2 ms contactor trip latency before CDR.\n");
        must(ws.saveWikiPage(pRoot, pdr), QStringLiteral("save reviews/pdr_minutes.md"));

        WikiPage guide;
        guide.relativePath = QStringLiteral("guides/validation_checklist.md");
        guide.title = QStringLiteral("Advanced-PLM Feature Validation Checklist (EN / PT-BR)");
        guide.content = QStringLiteral(
            "# Advanced-PLM Feature Validation Checklist (EN / PT-BR)\n\n"
            "Use this checklist to verify every module and edge case in **Autonomous Rover MK-IV**.\n\n"
            "1. **Project Explorer & Inheritance / Explorador e Herança**\n"
            "   - Expand 3 levels: `ROV` -> `AVI` -> `BMS` and sibling `MECH`.\n"
            "   - Verify `BMS` inherits `AVI` + `ROV` defaults while overriding `nominal_bus_voltage` and FMEA severity 9/10.\n"
            "   - Verify `MECH` (`inherits: false`) uses its own Mechanical/Structural/Thermal disciplines.\n"
            "2. **Dashboard & Warnings / Painel e Alertas**\n"
            "   - Confirm Active Sprint `Sprint-02-CDR-Prep` (2026-12-14 -> 2026-12-31) appears on Dashboard.\n"
            "   - Confirm top-right **Warnings** badge and Dashboard High-AP card flag [[ROV-FM-001]] and Suspect Links.\n"
            "3. **Lifecycle, Gates, Milestones & Baselines / Ciclo de Vida e Baselines**\n"
            "   - Check active phase `Phase C` (mixed entry/exit checklist), `Phase A` waiver (`WVR-01`), `Pre-A` completed.\n"
            "   - Check all 5 Milestone statuses (`Completed`, `Missed`, `Active`, `AtRisk`, `Planned`) + `BMS-MS-001`.\n"
            "   - Compare `ROV-BL-001` vs `ROV-BL-002` and `ROV-BL-002` vs `Current State`.\n"
            "4. **Requirements (DOORS Grid) / Requisitos**\n"
            "   - Check `ROV-SEC-001` / `ROV-SEC-002` Headings and 3-level parent/child hierarchy.\n"
            "   - Verify inline PNG diagram thumbnail on [[ROV-REQ-001]], PDF cover thumbnail on [[MECH-REQ-001]], and reference link `docs/reference_icd.txt` on [[AVI-REQ-002]].\n"
            "5. **Plans, Kanban & Gantt Schedule / Planos, Kanban e Cronograma**\n"
            "   - Inspect Kanban columns (`New`..`Closed`), WBS tree, `Blocks`/`Blocked by` badges, and Gantt dependency arrows.\n"
            "6. **Tests & Executions / Testes e Execuções**\n"
            "   - Check nested suites, EVT/DVT builds in `ROV-TPLAN-001`, all 5 execution statuses, and scope PNG evidence on `ROV-TEX-001`.\n"
            "7. **FMEA & Traceability / FMEA e Rastreabilidade**\n"
            "   - Inspect unmitigated High-AP [[ROV-FM-001]] vs verified post-mitigation [[BMS-FM-001]].\n"
            "   - Inspect **SUSPECT** links pointing to [[BMS-REQ-002]] and **BROKEN** link `ROV-REQ-999` on [[ROV-REQ-003]].\n");
        must(ws.saveWikiPage(pRoot, guide), QStringLiteral("save guides/validation_checklist.md"));

        WikiPage aviIdx;
        aviIdx.relativePath = QStringLiteral("index.md");
        aviIdx.title = QStringLiteral("Avionics & Control (AVI)");
        aviIdx.content = QStringLiteral(
            "# Avionics & Control (`AVI`)\n\n"
            "Inherits root `ROV` engineering scales and adds `can_bitrate = 1Mbps`.\n\n"
            "- Primary requirement: [[AVI-REQ-001]]\n"
            "- ICD reference requirement: [[AVI-REQ-002]]\n"
            "- Scheduled task: [[AVI-TASK-001]]\n");
        must(ws.saveWikiPage(pAvi, aviIdx), QStringLiteral("save avi wiki index.md"));

        WikiPage bmsIdx;
        bmsIdx.relativePath = QStringLiteral("index.md");
        bmsIdx.title = QStringLiteral("Battery Management System (BMS)");
        bmsIdx.content = QStringLiteral(
            "# Battery Management System (`BMS`)\n\n"
            "Nested subproject under `AVI`. Overrides `nominal_bus_voltage` and FMEA severity scale entries 9 & 10.\n\n"
            "- Safety trip requirement: [[BMS-REQ-001]]\n"
            "- Mitigated FMEA item: [[BMS-FM-001]]\n"
            "- HIL verification case: [[BMS-TC-001]]\n");
        must(ws.saveWikiPage(pBms, bmsIdx), QStringLiteral("save bms wiki index.md"));

        WikiPage mechIdx;
        mechIdx.relativePath = QStringLiteral("index.md");
        mechIdx.title = QStringLiteral("Mechanical & Chassis (MECH)");
        mechIdx.content = QStringLiteral(
            "# Mechanical & Chassis (`MECH`)\n\n"
            "Independent configuration (`inherits: false`) with Mechanical, Structural, Thermal, and Manufacturing disciplines.\n\n"
            "- Structural/IP65 rule: [[MECH-REQ-001]]\n"
            "- CNC PFMEA item (CC): [[MECH-FM-001]]\n");
        must(ws.saveWikiPage(pMech, mechIdx), QStringLiteral("save mech wiki index.md"));
    }

    // =========================================================================
    // 3. Milestones (All 5 statuses + all 4 milestone types + subproject BMS-MS-001)
    // =========================================================================
    {
        Milestone m1;
        m1.id = QStringLiteral("ROV-MS-001");
        m1.title = QStringLiteral("SRR Gate Freeze");
        m1.phaseId = QStringLiteral("phase-a");
        m1.gateCode = QStringLiteral("SRR");
        m1.milestoneType = QStringLiteral("Gate");
        m1.targetDate = QStringLiteral("2026-11-18");
        m1.status = QStringLiteral("Completed");
        m1.owner = QStringLiteral("Dr. Elena Vance");
        m1.description = QStringLiteral("System Requirements Review baseline approved with waiver WVR-01.");
        must(ws.saveMilestone(pRoot, m1), QStringLiteral("save ROV-MS-001"));

        Milestone m2;
        m2.id = QStringLiteral("ROV-MS-002");
        m2.title = QStringLiteral("Chassis Proto Delivery");
        m2.phaseId = QStringLiteral("phase-b");
        m2.gateCode = QStringLiteral("PDR");
        m2.milestoneType = QStringLiteral("Delivery");
        m2.targetDate = QStringLiteral("2026-12-05");
        m2.status = QStringLiteral("Missed");
        m2.owner = QStringLiteral("Carlos Mendez");
        m2.description = QStringLiteral("Anodizing vendor delay shifted IP65 fixture verification.");
        must(ws.saveMilestone(pRoot, m2), QStringLiteral("save ROV-MS-002"));

        Milestone m3;
        m3.id = QStringLiteral("ROV-MS-003");
        m3.title = QStringLiteral("Avionics Bench Integration");
        m3.phaseId = QStringLiteral("phase-c");
        m3.gateCode = QStringLiteral("CDR");
        m3.milestoneType = QStringLiteral("Release");
        m3.targetDate = QStringLiteral("2026-12-28");
        m3.status = QStringLiteral("Active");
        m3.owner = QStringLiteral("Sofia Almeida");
        m3.description = QStringLiteral("EVT bench integration with 1 Mbps CAN-FD and E-Stop loop.");
        must(ws.saveMilestone(pRoot, m3), QStringLiteral("save ROV-MS-003"));

        Milestone m4;
        m4.id = QStringLiteral("ROV-MS-004");
        m4.title = QStringLiteral("Critical Design Review (CDR)");
        m4.phaseId = QStringLiteral("phase-c");
        m4.gateCode = QStringLiteral("CDR");
        m4.milestoneType = QStringLiteral("Gate");
        m4.targetDate = QStringLiteral("2027-01-20");
        m4.status = QStringLiteral("AtRisk");
        m4.owner = QStringLiteral("Dr. Elena Vance");
        m4.description = QStringLiteral("At risk due to open blocker defect BMS-BUG-001 and suspect link review.");
        must(ws.saveMilestone(pRoot, m4), QStringLiteral("save ROV-MS-004"));

        Milestone m5;
        m5.id = QStringLiteral("ROV-MS-005");
        m5.title = QStringLiteral("Field Validation Readiness (TRR)");
        m5.phaseId = QStringLiteral("phase-d");
        m5.gateCode = QStringLiteral("TRR");
        m5.milestoneType = QStringLiteral("Compliance");
        m5.targetDate = QStringLiteral("2027-02-18");
        m5.status = QStringLiteral("Planned");
        m5.owner = QStringLiteral("Liam Patel");
        m5.description = QStringLiteral("Full DVT track and environmental qualification readiness.");
        must(ws.saveMilestone(pRoot, m5), QStringLiteral("save ROV-MS-005"));

        Milestone mbms;
        mbms.id = QStringLiteral("BMS-MS-001");
        mbms.title = QStringLiteral("BMS EVT Pack Freeze");
        mbms.phaseId = QStringLiteral("phase-c");
        mbms.gateCode = QStringLiteral("CDR");
        mbms.milestoneType = QStringLiteral("Release");
        mbms.targetDate = QStringLiteral("2026-12-22");
        mbms.status = QStringLiteral("AtRisk");
        mbms.owner = QStringLiteral("Liam Patel");
        mbms.description = QStringLiteral("14S BMS hardware and protection firmware freeze for EVT pack.");
        must(ws.saveMilestone(pBms, mbms), QStringLiteral("save BMS-MS-001"));
    }

    // =========================================================================
    // 4. Phase A / SRR Initial Requirements (for Baseline ROV-BL-001)
    // =========================================================================
    {
        RequirementSpec spec1;
        spec1.id = QStringLiteral("ROV-SPEC-001");
        spec1.title = QStringLiteral("Stakeholder & Mission Needs Specification");
        spec1.docType = QStringLiteral("StRS");
        spec1.owner = QStringLiteral("Dr. Elena Vance");
        spec1.description = QStringLiteral("Top-level operational needs and mission endurance targets for Rover MK-IV.");
        must(ws.saveRequirementSpec(pRoot, spec1), QStringLiteral("save ROV-SPEC-001"));

        RequirementSpec spec2;
        spec2.id = QStringLiteral("ROV-SPEC-002");
        spec2.parentSpecId = QStringLiteral("ROV-SPEC-001");
        spec2.title = QStringLiteral("Rover System Requirements Specification");
        spec2.docType = QStringLiteral("SyRS");
        spec2.owner = QStringLiteral("Dr. Elena Vance");
        spec2.description = QStringLiteral("Allocated system-level functional, safety, performance, and environmental requirements.");
        must(ws.saveRequirementSpec(pRoot, spec2), QStringLiteral("save ROV-SPEC-002"));

        RequirementSpec aviSpec1;
        aviSpec1.id = QStringLiteral("AVI-SPEC-001");
        aviSpec1.title = QStringLiteral("Avionics & Autonomy Software Specification");
        aviSpec1.docType = QStringLiteral("SRS");
        aviSpec1.owner = QStringLiteral("Sofia Almeida");
        aviSpec1.description = QStringLiteral("Flight computer control loops, CAN-FD protocol, and safety watchdog firmware.");
        must(ws.saveRequirementSpec(pAvi, aviSpec1), QStringLiteral("save AVI-SPEC-001"));

        Requirement sec1;
        sec1.id = QStringLiteral("ROV-SEC-001");
        sec1.specId = QStringLiteral("ROV-SPEC-002");
        sec1.specLevel = QStringLiteral("SyRS");
        sec1.itemKind = QStringLiteral("Heading");
        sec1.title = QStringLiteral("System Mobility & Power Architecture");
        sec1.owner = QStringLiteral("Dr. Elena Vance");
        must(ws.saveRequirement(pRoot, sec1), QStringLiteral("save ROV-SEC-001"));

        Requirement sec2;
        sec2.id = QStringLiteral("ROV-SEC-002");
        sec2.specId = QStringLiteral("ROV-SPEC-002");
        sec2.specLevel = QStringLiteral("SyRS");
        sec2.itemKind = QStringLiteral("Heading");
        sec2.title = QStringLiteral("Autonomy, Safety & Environmental Envelope");
        sec2.owner = QStringLiteral("Dr. Elena Vance");
        must(ws.saveRequirement(pRoot, sec2), QStringLiteral("save ROV-SEC-002"));

        Requirement r1;
        r1.id = QStringLiteral("ROV-REQ-001");
        r1.specId = QStringLiteral("ROV-SPEC-002");
        r1.specLevel = QStringLiteral("SyRS");
        r1.parentReqId = QStringLiteral("ROV-SEC-001");
        r1.title = QStringLiteral("Nominal Cruise Speed & Gradeability");
        r1.version = QStringLiteral("1.0");
        r1.baseline = QStringLiteral("ROV-BL-001");
        r1.status = QStringLiteral("Approved");
        r1.reqType = QStringLiteral("Performance");
        r1.discipline = QStringLiteral("System");
        r1.subsystem = QStringLiteral("ControlUnit");
        r1.priority = QStringLiteral("Must");
        r1.riskLevel = QStringLiteral("Medium");
        r1.safetyLevel = QStringLiteral("QM");
        r1.statement = QStringLiteral("The rover SHALL sustain a cruise velocity of 4.5 m/s on compacted soil up to 20 deg grade.");
        r1.rationale = QStringLiteral("Required to complete 12 km survey transects within a single battery cycle.");
        r1.assumptions = QStringLiteral("Rolling resistance coefficient <= 0.08 and tire inflation nominal.");
        r1.sourceReference = QStringLiteral("CONOPS-MK4-v2.1 Sec 3.2");
        r1.acceptanceThreshold = {QStringLiteral("4.5"), QStringLiteral("+/- 0.3"), QStringLiteral("m/s")};
        r1.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Demonstration")};
        r1.owner = QStringLiteral("Dr. Elena Vance");
        r1.approver = QStringLiteral("Marcus Chen");
        r1.approvedAt = QStringLiteral("2026-11-18T14:00:00Z");
        r1.tags = {QStringLiteral("mobility"), QStringLiteral("performance"), QStringLiteral("srr")};
        r1.comments.append({QStringLiteral("Marcus Chen"), QStringLiteral("2026-11-16T10:20:00Z"),
                            QStringLiteral("Approved after traction simulation with 38.5 kg curb mass.")});
        must(ws.saveRequirement(pRoot, r1), QStringLiteral("save ROV-REQ-001"));

        Requirement r2;
        r2.id = QStringLiteral("ROV-REQ-002");
        r2.specId = QStringLiteral("ROV-SPEC-002");
        r2.specLevel = QStringLiteral("SyRS");
        r2.parentReqId = QStringLiteral("ROV-SEC-002");
        r2.title = QStringLiteral("Emergency Stop Disconnect Latency");
        r2.version = QStringLiteral("1.0");
        r2.status = QStringLiteral("Draft");
        r2.reqType = QStringLiteral("Safety");
        r2.discipline = QStringLiteral("Safety");
        r2.subsystem = QStringLiteral("PowerSystem");
        r2.priority = QStringLiteral("Must");
        r2.riskLevel = QStringLiteral("High");
        r2.safetyLevel = QStringLiteral("ASIL-D");
        r2.statement = QStringLiteral("The rover SHALL open the 48V traction contactor within 20 ms of E-Stop assertion.");
        r2.rationale = QStringLiteral("Prevents runaway motion during human proximity or obstacle fault.");
        r2.acceptanceThreshold = {QStringLiteral("20"), QStringLiteral("<= 20"), QStringLiteral("ms")};
        r2.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Analysis")};
        r2.owner = QStringLiteral("Liam Patel");
        r2.tags = {QStringLiteral("safety"), QStringLiteral("estop"), QStringLiteral("asil-d")};
        must(ws.saveRequirement(pRoot, r2), QStringLiteral("save ROV-REQ-002"));

        Requirement r3;
        r3.id = QStringLiteral("ROV-REQ-003");
        r3.specId = QStringLiteral("ROV-SPEC-002");
        r3.specLevel = QStringLiteral("SyRS");
        r3.parentReqId = QStringLiteral("ROV-SEC-002");
        r3.title = QStringLiteral("Dust & Water Ingress Protection");
        r3.version = QStringLiteral("1.0");
        r3.status = QStringLiteral("Draft");
        r3.reqType = QStringLiteral("Environmental");
        r3.discipline = QStringLiteral("Mechanical");
        r3.subsystem = QStringLiteral("Structures");
        r3.priority = QStringLiteral("Could");
        r3.riskLevel = QStringLiteral("Medium");
        r3.safetyLevel = QStringLiteral("QM");
        r3.statement = QStringLiteral("The sealed avionics and battery bay SHALL meet IP65 dust-tight and water-jet ingress limits.");
        r3.rationale = QStringLiteral("Field operations occur in rain and fine silica dust.");
        r3.acceptanceThreshold = {QStringLiteral("IP65"), QStringLiteral("Zero ingress"), QStringLiteral("rating")};
        r3.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Inspection")};
        r3.owner = QStringLiteral("Carlos Mendez");
        r3.tags = {QStringLiteral("environmental"), QStringLiteral("ip65")};
        must(ws.saveRequirement(pRoot, r3), QStringLiteral("save ROV-REQ-003"));

        Requirement r4;
        r4.id = QStringLiteral("ROV-REQ-004");
        r4.specId = QStringLiteral("ROV-SPEC-001");
        r4.specLevel = QStringLiteral("StRS");
        r4.title = QStringLiteral("Mission Operational Endurance");
        r4.version = QStringLiteral("1.0");
        r4.baseline = QStringLiteral("ROV-BL-001");
        r4.status = QStringLiteral("Verified");
        r4.reqType = QStringLiteral("NonFunctional");
        r4.discipline = QStringLiteral("System");
        r4.subsystem = QStringLiteral("PowerSystem");
        r4.priority = QStringLiteral("Should");
        r4.riskLevel = QStringLiteral("Low");
        r4.safetyLevel = QStringLiteral("QM");
        r4.statement = QStringLiteral("The rover SHALL operate autonomously for at least 8.0 hours per full charge cycle.");
        r4.rationale = QStringLiteral("Covers a full daylight agricultural/geological inspection shift.");
        r4.acceptanceThreshold = {QStringLiteral("8.0"), QStringLiteral("+/- 0.5"), QStringLiteral("hours")};
        r4.verificationMethods = {QStringLiteral("Demonstration"), QStringLiteral("Inspection")};
        r4.owner = QStringLiteral("Dr. Elena Vance");
        r4.approver = QStringLiteral("Marcus Chen");
        r4.approvedAt = QStringLiteral("2026-11-18T14:05:00Z");
        r4.tags = {QStringLiteral("endurance"), QStringLiteral("strs")};
        must(ws.saveRequirement(pRoot, r4), QStringLiteral("save ROV-REQ-004"));

        Requirement aviReq1;
        aviReq1.id = QStringLiteral("AVI-REQ-001");
        aviReq1.specId = QStringLiteral("AVI-SPEC-001");
        aviReq1.specLevel = QStringLiteral("SRS");
        aviReq1.parentReqId = QStringLiteral("ROV-REQ-001");
        aviReq1.title = QStringLiteral("Deterministic CAN-FD Traction Control Loop");
        aviReq1.version = QStringLiteral("1.0");
        aviReq1.status = QStringLiteral("Implemented");
        aviReq1.reqType = QStringLiteral("Functional");
        aviReq1.discipline = QStringLiteral("Firmware");
        aviReq1.subsystem = QStringLiteral("Communications");
        aviReq1.priority = QStringLiteral("Must");
        aviReq1.riskLevel = QStringLiteral("Medium");
        aviReq1.safetyLevel = QStringLiteral("ASIL-B");
        aviReq1.statement = QStringLiteral("The flight computer SHALL transmit wheel torque setpoints over 1 Mbps CAN-FD every 5 ms +/- 0.5 ms.");
        aviReq1.rationale = QStringLiteral("Ensures closed-loop slip control on steep inclines.");
        aviReq1.acceptanceThreshold = {QStringLiteral("5.0"), QStringLiteral("+/- 0.5"), QStringLiteral("ms")};
        aviReq1.verificationMethods = {QStringLiteral("Test")};
        aviReq1.owner = QStringLiteral("Sofia Almeida");
        aviReq1.tags = {QStringLiteral("can-fd"), QStringLiteral("control")};
        must(ws.saveRequirement(pAvi, aviReq1), QStringLiteral("save AVI-REQ-001"));
    }

    // Create Baseline 1: ROV-BL-001 ("SRR Baseline v1.0")
    {
        Baseline bl1 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("ROV-BL-001"),
            QStringLiteral("SRR Baseline v1.0"),
            QStringLiteral("Initial System Requirements Review baseline freeze"),
            QStringLiteral("Dr. Elena Vance"),
            QStringLiteral("phase-a"),
            QStringLiteral("ROV-MS-001"),
            ws.index());
        must(ws.saveBaseline(pRoot, bl1), QStringLiteral("save ROV-BL-001"));
    }

    // =========================================================================
    // 5. Post-SRR Expansion (Modify ROV-REQ-002 + Add Specs, Reqs, Attachments,
    //    Sprints, WorkItems, Tests, FMEAs, Links)
    // =========================================================================
    {
        // Modify ROV-REQ-002 (1.0 -> 1.1, Draft -> Approved, tightened 20 ms -> 15 ms)
        auto r2Opt = ws.findRequirementById(QStringLiteral("ROV-REQ-002"));
        must(r2Opt.has_value(), QStringLiteral("find ROV-REQ-002"));
        Requirement r2 = *r2Opt;
        r2.version = QStringLiteral("1.1");
        r2.baseline = QStringLiteral("ROV-BL-002");
        r2.status = QStringLiteral("Approved");
        r2.statement = QStringLiteral("The rover SHALL open the 48V traction contactor within 15 ms of E-Stop assertion.");
        r2.acceptanceThreshold = {QStringLiteral("15"), QStringLiteral("<= 15"), QStringLiteral("ms")};
        r2.approver = QStringLiteral("Dr. Elena Vance");
        r2.approvedAt = QStringLiteral("2026-12-08T16:30:00Z");
        r2.comments.append({QStringLiteral("Liam Patel"), QStringLiteral("2026-12-08T16:15:00Z"),
                            QStringLiteral("Tightened E-Stop budget from 20 ms to 15 ms per PDR braking distance study.")});
        must(ws.saveRequirement(pRoot, r2), QStringLiteral("update ROV-REQ-002"));

        // Additional RequirementSpecs covering ICD, HRS, Rules
        RequirementSpec aviSpec2;
        aviSpec2.id = QStringLiteral("AVI-SPEC-002");
        aviSpec2.parentSpecId = QStringLiteral("ROV-SPEC-002");
        aviSpec2.title = QStringLiteral("Avionics & Payload Interface Control Document");
        aviSpec2.docType = QStringLiteral("ICD");
        aviSpec2.owner = QStringLiteral("Sofia Almeida");
        aviSpec2.description = QStringLiteral("Pinout, CAN-FD frame IDs, and harness impedance constraints.");
        must(ws.saveRequirementSpec(pAvi, aviSpec2), QStringLiteral("save AVI-SPEC-002"));

        RequirementSpec bmsSpec1;
        bmsSpec1.id = QStringLiteral("BMS-SPEC-001");
        bmsSpec1.parentSpecId = QStringLiteral("ROV-SPEC-002");
        bmsSpec1.title = QStringLiteral("BMS Hardware Requirements Specification");
        bmsSpec1.docType = QStringLiteral("HRS");
        bmsSpec1.owner = QStringLiteral("Liam Patel");
        bmsSpec1.description = QStringLiteral("14S LiFePO4 sensing, isolation monitoring, and contactor gate-drive hardware requirements.");
        must(ws.saveRequirementSpec(pBms, bmsSpec1), QStringLiteral("save BMS-SPEC-001"));

        RequirementSpec mechSpec1;
        mechSpec1.id = QStringLiteral("MECH-SPEC-001");
        mechSpec1.title = QStringLiteral("Mechanical Safety & Regulatory Compliance Rules");
        mechSpec1.docType = QStringLiteral("Rules");
        mechSpec1.owner = QStringLiteral("Carlos Mendez");
        mechSpec1.description = QStringLiteral("EN ISO 13849-1 structural safety factors and CNC manufacturing tolerances.");
        must(ws.saveRequirementSpec(pMech, mechSpec1), QStringLiteral("save MECH-SPEC-001"));

        // Additional Requirements covering remaining enums & 3-level hierarchies
        Requirement r1a;
        r1a.id = QStringLiteral("ROV-REQ-001A");
        r1a.specId = QStringLiteral("ROV-SPEC-002");
        r1a.specLevel = QStringLiteral("SyRS");
        r1a.parentReqId = QStringLiteral("ROV-REQ-001");
        r1a.title = QStringLiteral("Wheel Slip Torque Limiting");
        r1a.version = QStringLiteral("1.0");
        r1a.status = QStringLiteral("InReview");
        r1a.reqType = QStringLiteral("Functional");
        r1a.discipline = QStringLiteral("Firmware");
        r1a.subsystem = QStringLiteral("ControlUnit");
        r1a.priority = QStringLiteral("Should");
        r1a.riskLevel = QStringLiteral("Low");
        r1a.safetyLevel = QStringLiteral("N/A");
        r1a.statement = QStringLiteral("The drive controller SHALL cap per-wheel torque when longitudinal slip exceeds 18%.");
        r1a.acceptanceThreshold = {QStringLiteral("18"), QStringLiteral("<= 18"), QStringLiteral("%")};
        r1a.verificationMethods = {QStringLiteral("Analysis"), QStringLiteral("Test")};
        r1a.owner = QStringLiteral("Sofia Almeida");
        r1a.tags = {QStringLiteral("traction"), QStringLiteral("firmware")};
        must(ws.saveRequirement(pRoot, r1a), QStringLiteral("save ROV-REQ-001A"));

        Requirement r5;
        r5.id = QStringLiteral("ROV-REQ-005");
        r5.specId = QStringLiteral("ROV-SPEC-002");
        r5.specLevel = QStringLiteral("SyRS");
        r5.parentReqId = QStringLiteral("ROV-SEC-002");
        r5.title = QStringLiteral("Legacy 2.4 GHz Analog Video Downlink");
        r5.version = QStringLiteral("1.0");
        r5.status = QStringLiteral("Rejected");
        r5.reqType = QStringLiteral("Performance");
        r5.discipline = QStringLiteral("Electrical");
        r5.subsystem = QStringLiteral("Communications");
        r5.priority = QStringLiteral("Wont");
        r5.riskLevel = QStringLiteral("Low");
        r5.safetyLevel = QStringLiteral("N/A");
        r5.statement = QStringLiteral("Legacy analog 2.4 GHz NTSC video downlink (rejected in favor of encrypted 5.8 GHz IP link).");
        r5.verificationMethods = {QStringLiteral("Analysis")};
        r5.owner = QStringLiteral("Marcus Chen");
        must(ws.saveRequirement(pRoot, r5), QStringLiteral("save ROV-REQ-005"));

        Requirement r6;
        r6.id = QStringLiteral("ROV-REQ-006");
        r6.specId = QStringLiteral("ROV-SPEC-002");
        r6.specLevel = QStringLiteral("SyRS");
        r6.parentReqId = QStringLiteral("ROV-SEC-002");
        r6.title = QStringLiteral("Auxiliary 24V NiMH Telemetry Pack");
        r6.version = QStringLiteral("1.0");
        r6.status = QStringLiteral("Obsolete");
        r6.reqType = QStringLiteral("Functional");
        r6.discipline = QStringLiteral("Electrical");
        r6.subsystem = QStringLiteral("PowerSystem");
        r6.priority = QStringLiteral("Wont");
        r6.riskLevel = QStringLiteral("Low");
        r6.safetyLevel = QStringLiteral("N/A");
        r6.statement = QStringLiteral("Deprecated MK-III auxiliary NiMH battery pack interface superseded by 48V->12V isolated DC/DC.");
        r6.verificationMethods = {QStringLiteral("Inspection")};
        r6.owner = QStringLiteral("Liam Patel");
        must(ws.saveRequirement(pRoot, r6), QStringLiteral("save ROV-REQ-006"));

        Requirement aviReq2;
        aviReq2.id = QStringLiteral("AVI-REQ-002");
        aviReq2.specId = QStringLiteral("AVI-SPEC-002");
        aviReq2.specLevel = QStringLiteral("ICD");
        aviReq2.parentReqId = QStringLiteral("AVI-REQ-001");
        aviReq2.title = QStringLiteral("24-Pin Umbilical & CAN-FD Harness Pinout");
        aviReq2.version = QStringLiteral("1.0");
        aviReq2.status = QStringLiteral("Approved");
        aviReq2.reqType = QStringLiteral("Interface");
        aviReq2.discipline = QStringLiteral("Electrical");
        aviReq2.subsystem = QStringLiteral("Communications");
        aviReq2.priority = QStringLiteral("Must");
        aviReq2.riskLevel = QStringLiteral("Medium");
        aviReq2.safetyLevel = QStringLiteral("QM");
        aviReq2.statement = QStringLiteral("The avionics-to-chassis umbilical SHALL conform to the 24-pin Deutsch ICD with 120 Ohm +/- 5% differential impedance.");
        aviReq2.acceptanceThreshold = {QStringLiteral("120"), QStringLiteral("+/- 6"), QStringLiteral("Ohm")};
        aviReq2.verificationMethods = {QStringLiteral("Inspection"), QStringLiteral("Test")};
        aviReq2.owner = QStringLiteral("Sofia Almeida");
        aviReq2.approver = QStringLiteral("Dr. Elena Vance");
        aviReq2.approvedAt = QStringLiteral("2026-12-09T11:00:00Z");
        aviReq2.tags = {QStringLiteral("icd"), QStringLiteral("harness")};
        must(ws.saveRequirement(pAvi, aviReq2), QStringLiteral("save AVI-REQ-002"));

        // Cybersecurity / Security requirement (ISO/SAE 21434)
        Requirement aviReq3;
        aviReq3.id = QStringLiteral("AVI-REQ-003");
        aviReq3.specId = QStringLiteral("AVI-SPEC-001");
        aviReq3.specLevel = QStringLiteral("SRS");
        aviReq3.parentReqId = QStringLiteral("AVI-REQ-001");
        aviReq3.title = QStringLiteral("Authenticated CAN-FD Command Frames & Secure Boot Verification");
        aviReq3.version = QStringLiteral("1.0");
        aviReq3.status = QStringLiteral("Approved");
        aviReq3.reqType = QStringLiteral("Security");
        aviReq3.discipline = QStringLiteral("Firmware");
        aviReq3.subsystem = QStringLiteral("Communications");
        aviReq3.priority = QStringLiteral("Must");
        aviReq3.riskLevel = QStringLiteral("High");
        aviReq3.safetyLevel = QStringLiteral("ASIL-B");
        aviReq3.statement = QStringLiteral("The flight computer SHALL verify SecOC AES-128-CMAC authentication tags on traction command frames and reject unsigned firmware images at boot.");
        aviReq3.rationale = QStringLiteral("Prevents spoofed CAN-FD torque injection or unauthorized diagnostic flashing over 5.8 GHz telemetry links.");
        aviReq3.acceptanceThreshold = {QStringLiteral("128"), QStringLiteral("== 128"), QStringLiteral("bit MAC")};
        aviReq3.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Analysis")};
        aviReq3.owner = QStringLiteral("Sofia Almeida");
        aviReq3.approver = QStringLiteral("Dr. Elena Vance");
        aviReq3.approvedAt = QStringLiteral("2026-12-09T11:30:00Z");
        aviReq3.tags = {QStringLiteral("security"), QStringLiteral("secoc"), QStringLiteral("iso21434")};
        aviReq3.typeFields.insert(QStringLiteral("threat_scenario"),
                                  QStringLiteral("Spoofed CAN-FD traction command injection or unauthorized OTA firmware write"));
        aviReq3.typeFields.insert(QStringLiteral("cal_level"), QStringLiteral("CAL-3"));
        aviReq3.typeFields.insert(QStringLiteral("security_control"),
                                  QStringLiteral("SecOC AES-128-CMAC frame authentication + ECDSA-P256 hardware secure boot"));
        must(ws.saveRequirement(pAvi, aviReq3), QStringLiteral("save AVI-REQ-003"));

        // 3rd-level child in BMS: ROV-REQ-001 -> AVI-REQ-001 -> BMS-REQ-001
        Requirement bmsReq1;
        bmsReq1.id = QStringLiteral("BMS-REQ-001");
        bmsReq1.specId = QStringLiteral("BMS-SPEC-001");
        bmsReq1.specLevel = QStringLiteral("HRS");
        bmsReq1.parentReqId = QStringLiteral("AVI-REQ-001");
        bmsReq1.title = QStringLiteral("14S Cell Over-Voltage & Over-Temp Contactor Trip");
        bmsReq1.version = QStringLiteral("1.0");
        bmsReq1.status = QStringLiteral("Approved");
        bmsReq1.reqType = QStringLiteral("Safety");
        bmsReq1.discipline = QStringLiteral("Electrical");
        bmsReq1.subsystem = QStringLiteral("PowerSystem");
        bmsReq1.priority = QStringLiteral("Must");
        bmsReq1.riskLevel = QStringLiteral("High");
        bmsReq1.safetyLevel = QStringLiteral("SIL-3");
        bmsReq1.statement = QStringLiteral("The BMS hardware safety path SHALL open the main HV contactor within 10 ms if any cell exceeds 3.70 V or 60 C.");
        bmsReq1.rationale = QStringLiteral("Independent hardware trip prevents thermal runaway even if MCU firmware hangs.");
        bmsReq1.acceptanceThreshold = {QStringLiteral("10.0"), QStringLiteral("<= 10.0"), QStringLiteral("ms")};
        bmsReq1.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Analysis")};
        bmsReq1.owner = QStringLiteral("Liam Patel");
        bmsReq1.approver = QStringLiteral("Dr. Elena Vance");
        bmsReq1.approvedAt = QStringLiteral("2026-12-09T15:00:00Z");
        bmsReq1.tags = {QStringLiteral("bms"), QStringLiteral("sil-3"), QStringLiteral("safety")};
        must(ws.saveRequirement(pBms, bmsReq1), QStringLiteral("save BMS-REQ-001"));

        // BMS-REQ-002 (will be modified AFTER BL-002 to trigger real SUSPECT links!)
        Requirement bmsReq2;
        bmsReq2.id = QStringLiteral("BMS-REQ-002");
        bmsReq2.specId = QStringLiteral("BMS-SPEC-001");
        bmsReq2.specLevel = QStringLiteral("HRS");
        bmsReq2.parentReqId = QStringLiteral("BMS-REQ-001");
        bmsReq2.title = QStringLiteral("Passive Cell Balancing Bleed Current");
        bmsReq2.version = QStringLiteral("1.0");
        bmsReq2.status = QStringLiteral("InReview");
        bmsReq2.reqType = QStringLiteral("Performance");
        bmsReq2.discipline = QStringLiteral("Electrical");
        bmsReq2.subsystem = QStringLiteral("PowerSystem");
        bmsReq2.priority = QStringLiteral("Should");
        bmsReq2.riskLevel = QStringLiteral("Medium");
        bmsReq2.safetyLevel = QStringLiteral("ASIL-B");
        bmsReq2.statement = QStringLiteral("Each BMS cell channel SHALL support >= 150 mA passive bleed balancing current at 3.45 V.");
        bmsReq2.acceptanceThreshold = {QStringLiteral("150"), QStringLiteral(">= 150"), QStringLiteral("mA")};
        bmsReq2.verificationMethods = {QStringLiteral("Test")};
        bmsReq2.owner = QStringLiteral("Liam Patel");
        bmsReq2.tags = {QStringLiteral("balancing"), QStringLiteral("bms")};
        must(ws.saveRequirement(pBms, bmsReq2), QStringLiteral("save BMS-REQ-002"));

        // Mechanical requirements (Regulatory + Manufacturing)
        Requirement mechReq1;
        mechReq1.id = QStringLiteral("MECH-REQ-001");
        mechReq1.specId = QStringLiteral("MECH-SPEC-001");
        mechReq1.specLevel = QStringLiteral("Rules");
        mechReq1.parentReqId = QStringLiteral("ROV-REQ-003");
        mechReq1.title = QStringLiteral("EN ISO 13849-1 Chassis Structural Safety Factor");
        mechReq1.version = QStringLiteral("1.0");
        mechReq1.status = QStringLiteral("Approved");
        mechReq1.reqType = QStringLiteral("Regulatory");
        mechReq1.discipline = QStringLiteral("Structural");
        mechReq1.subsystem = QStringLiteral("ChassisFrame");
        mechReq1.priority = QStringLiteral("Must");
        mechReq1.riskLevel = QStringLiteral("High");
        mechReq1.safetyLevel = QStringLiteral("SIL-3");
        mechReq1.statement = QStringLiteral("The 6061-T6 chassis frame SHALL maintain a structural safety factor >= 2.0 under 4g drop/shock loads.");
        mechReq1.acceptanceThreshold = {QStringLiteral("2.0"), QStringLiteral(">= 2.0"), QStringLiteral("FoS")};
        mechReq1.verificationMethods = {QStringLiteral("Analysis"), QStringLiteral("Inspection")};
        mechReq1.owner = QStringLiteral("Carlos Mendez");
        mechReq1.approver = QStringLiteral("Dr. Elena Vance");
        mechReq1.approvedAt = QStringLiteral("2026-12-09T17:00:00Z");
        mechReq1.tags = {QStringLiteral("iso13849"), QStringLiteral("structural")};
        must(ws.saveRequirement(pMech, mechReq1), QStringLiteral("save MECH-REQ-001"));

        Requirement mechReq2;
        mechReq2.id = QStringLiteral("MECH-REQ-002");
        mechReq2.specId = QStringLiteral("MECH-SPEC-001");
        mechReq2.specLevel = QStringLiteral("Rules");
        mechReq2.parentReqId = QStringLiteral("MECH-REQ-001");
        mechReq2.title = QStringLiteral("CNC Bearing Bore Tolerance & Type III Anodizing");
        mechReq2.version = QStringLiteral("1.0");
        mechReq2.status = QStringLiteral("Implemented");
        mechReq2.reqType = QStringLiteral("Manufacturing");
        mechReq2.discipline = QStringLiteral("Manufacturing");
        mechReq2.subsystem = QStringLiteral("WheelHub");
        mechReq2.priority = QStringLiteral("Should");
        mechReq2.riskLevel = QStringLiteral("Medium");
        mechReq2.safetyLevel = QStringLiteral("QM");
        mechReq2.statement = QStringLiteral("Wheel hub bearing bores SHALL be CNC-machined within +/- 0.10 mm and hard-anodized MIL-A-8625 Type III.");
        mechReq2.acceptanceThreshold = {QStringLiteral("0.10"), QStringLiteral("+/- 0.10"), QStringLiteral("mm")};
        mechReq2.verificationMethods = {QStringLiteral("Inspection")};
        mechReq2.owner = QStringLiteral("Carlos Mendez");
        mechReq2.tags = {QStringLiteral("cnc"), QStringLiteral("dfm")};
        must(ws.saveRequirement(pMech, mechReq2), QStringLiteral("save MECH-REQ-002"));

        // Attach real generated PNG diagram (managed) to ROV-REQ-001
        const QString diagramPng = assetTmp.filePath(QStringLiteral("rover_power_canfd_diagram.png"));
        must(generateSystemBlockDiagramPng(diagramPng), QStringLiteral("generate PNG diagram"));
        must(ws.attachFileToArtifact(QStringLiteral("ROV-REQ-001"), diagramPng, true,
                                     QStringLiteral("48V Power & CAN-FD System Block Diagram")),
             QStringLiteral("attach PNG diagram to ROV-REQ-001"));

        // Attach real generated PDF datasheet (managed) to MECH-REQ-001
        const QString datasheetPdf = assetTmp.filePath(QStringLiteral("mech_structural_thermal_datasheet.pdf"));
        must(generateEnvelopeDatasheetPdf(datasheetPdf), QStringLiteral("generate PDF datasheet"));
        must(ws.attachFileToArtifact(QStringLiteral("MECH-REQ-001"), datasheetPdf, true,
                                     QStringLiteral("Structural & Thermal Envelope Datasheet (PDF)")),
             QStringLiteral("attach PDF datasheet to MECH-REQ-001"));

        // Create docs/reference_icd.txt inside validation_project/ and attach as reference (managedCopy=false)
        const QString refDocPath = QDir(targetDir).filePath(QStringLiteral("docs/reference_icd.txt"));
        must(RepositoryManager::writeTextFileAtomic(
                 refDocPath,
                 QStringLiteral(
                     "AUTONOMOUS ROVER MK-IV — INTERFACE CONTROL REFERENCE (AVI-SPEC-002)\n"
                     "==================================================================\n"
                     "Connector: Deutsch DT04-12PA / Molex MX150\n"
                     "Bus: CAN-FD 1 Mbps Nominal / 5 Mbps Data Phase, 120 Ohm Termination\n\n"
                     "Pin  Signal        Direction   Spec\n"
                     "---  ------------  ----------  -------------------------\n"
                     "1    VBAT_48V_SW   PWR OUT     44.8V Nominal, 15A Fused\n"
                     "2    GND_PWR       RETURN      Chassis Star Ground\n"
                     "3    CANFD_H       BIDIR       ISO 11898-2 Differential +\n"
                     "4    CANFD_L       BIDIR       ISO 11898-2 Differential -\n"
                     "5    ESTOP_LOOP+   SAFETY      24V Fail-Safe Interlock\n"
                     "6    ESTOP_LOOP-   SAFETY      Return to Contactor Coil\n")),
             QStringLiteral("write docs/reference_icd.txt"));
        must(ws.attachFileToArtifact(QStringLiteral("AVI-REQ-002"), refDocPath, false,
                                     QStringLiteral("Referenced ICD Pinout Specification (docs/reference_icd.txt)")),
             QStringLiteral("attach reference_icd.txt to AVI-REQ-002"));
    }

    // =========================================================================
    // 6. Sprints (Closed, Active spanning Dec 24 2026, Planned)
    // =========================================================================
    {
        Sprint sp1;
        sp1.id = QStringLiteral("ROV-SP-001");
        sp1.name = QStringLiteral("Sprint-01-SRR");
        sp1.goal = QStringLiteral("Freeze SRR requirements, architecture overview, and initial chassis CAD.");
        sp1.startDate = QStringLiteral("2026-11-16");
        sp1.endDate = QStringLiteral("2026-12-06");
        sp1.status = QStringLiteral("Closed");
        sp1.capacityHours = 120.0;
        must(ws.saveSprint(pRoot, sp1), QStringLiteral("save ROV-SP-001"));

        Sprint sp2;
        sp2.id = QStringLiteral("ROV-SP-002");
        sp2.name = QStringLiteral("Sprint-02-CDR-Prep");
        sp2.goal = QStringLiteral("Complete avionics HIL bring-up, BMS trip latency fix, and FMEA mitigations.");
        sp2.startDate = QStringLiteral("2026-12-14");
        sp2.endDate = QStringLiteral("2026-12-31");
        sp2.status = QStringLiteral("Active");
        sp2.capacityHours = 160.0;
        must(ws.saveSprint(pRoot, sp2), QStringLiteral("save ROV-SP-002"));

        Sprint sp3;
        sp3.id = QStringLiteral("ROV-SP-003");
        sp3.name = QStringLiteral("Sprint-03-Integration");
        sp3.goal = QStringLiteral("Full rover assembly, DVT qualification execution, and CDR sign-off.");
        sp3.startDate = QStringLiteral("2027-01-04");
        sp3.endDate = QStringLiteral("2027-01-24");
        sp3.status = QStringLiteral("Planned");
        sp3.capacityHours = 180.0;
        must(ws.saveSprint(pRoot, sp3), QStringLiteral("save ROV-SP-003"));
    }

    // =========================================================================
    // 7. Work Items (All 6 types, all 10 statuses, WBS hierarchy, WSJF, Gantt)
    // =========================================================================
    {
        WorkItem epic;
        epic.id = QStringLiteral("ROV-EPIC-001");
        epic.workItemType = QStringLiteral("Epic");
        epic.summary = QStringLiteral("Autonomous Rover MK-IV CDR & Prototype Integration");
        epic.phaseId = QStringLiteral("phase-c");
        epic.milestoneId = QStringLiteral("ROV-MS-004");
        epic.discipline = QStringLiteral("System");
        epic.subsystem = QStringLiteral("ControlUnit");
        epic.status = QStringLiteral("InProgress");
        epic.priority = QStringLiteral("P1-Critical");
        epic.severity = QStringLiteral("Critical");
        epic.pi = QStringLiteral("Cycle-2");
        epic.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        epic.targetRelease = QStringLiteral("MK4-EVT");
        epic.storyPoints = 21;
        epic.wsjf = {8, 8, 8, 5};
        epic.owner = QStringLiteral("Dr. Elena Vance");
        epic.creator = QStringLiteral("Dr. Elena Vance");
        epic.reviewers = {QStringLiteral("Sofia Almeida"), QStringLiteral("Carlos Mendez")};
        epic.estimatedHours = 120.0;
        epic.spentHours = 66.0;
        epic.remainingHours = 54.0;
        epic.percentComplete = 55;
        epic.startDate = QStringLiteral("2026-11-18");
        epic.dueDate = QStringLiteral("2027-01-20");
        epic.description = QStringLiteral("End-to-end delivery of avionics, BMS, and IP65 chassis to pass CDR.");
        epic.acceptanceCriteria = {
            {QStringLiteral("All safety requirements verified on HIL bench"), true},
            {QStringLiteral("Zero open Blocker defects prior to CDR"), false}
        };
        epic.tags = {QStringLiteral("cdr"), QStringLiteral("program")};
        epic.customFields.insert(QStringLiteral("cost_center"), QStringLiteral("ENG-ROB-04"));
        must(ws.saveWorkItem(pRoot, epic), QStringLiteral("save ROV-EPIC-001"));

        WorkItem feat;
        feat.id = QStringLiteral("AVI-FEAT-001");
        feat.workItemType = QStringLiteral("Feature");
        feat.parentId = QStringLiteral("ROV-EPIC-001");
        feat.summary = QStringLiteral("Deterministic CAN-FD Motor Control & Safety Watchdog");
        feat.phaseId = QStringLiteral("phase-c");
        feat.milestoneId = QStringLiteral("ROV-MS-003");
        feat.discipline = QStringLiteral("Firmware");
        feat.subsystem = QStringLiteral("Communications");
        feat.status = QStringLiteral("InReview");
        feat.priority = QStringLiteral("P1-Critical");
        feat.severity = QStringLiteral("Major");
        feat.pi = QStringLiteral("Cycle-2");
        feat.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        feat.targetRelease = QStringLiteral("MK4-EVT");
        feat.storyPoints = 13;
        feat.wsjf = {8, 5, 5, 3};
        feat.owner = QStringLiteral("Sofia Almeida");
        feat.creator = QStringLiteral("Sofia Almeida");
        feat.estimatedHours = 48.0;
        feat.spentHours = 38.0;
        feat.remainingHours = 10.0;
        feat.percentComplete = 80;
        feat.startDate = QStringLiteral("2026-12-01");
        feat.dueDate = QStringLiteral("2026-12-28");
        feat.description = QStringLiteral("Implement 5 ms CAN-FD torque control loop and bus-off recovery.");
        feat.acceptanceCriteria = {
            {QStringLiteral("Cycle jitter < 0.5 ms over 10,000 frames"), true},
            {QStringLiteral("Watchdog hardware pin test signed off"), false}
        };
        feat.tags = {QStringLiteral("can-fd"), QStringLiteral("hil")};
        must(ws.saveWorkItem(pAvi, feat), QStringLiteral("save AVI-FEAT-001"));

        WorkItem story;
        story.id = QStringLiteral("AVI-STORY-001");
        story.workItemType = QStringLiteral("Story");
        story.parentId = QStringLiteral("AVI-FEAT-001");
        story.summary = QStringLiteral("Dual-NTC Plausibility & Hardware Window Comparator");
        story.phaseId = QStringLiteral("phase-b");
        story.milestoneId = QStringLiteral("ROV-MS-001");
        story.discipline = QStringLiteral("Firmware");
        story.subsystem = QStringLiteral("PowerSystem");
        story.status = QStringLiteral("Closed");
        story.resolution = QStringLiteral("Fixed");
        story.priority = QStringLiteral("P2-High");
        story.severity = QStringLiteral("Major");
        story.pi = QStringLiteral("Cycle-1");
        story.sprint = QStringLiteral("Sprint-01-SRR");
        story.storyPoints = 5;
        story.wsjf = {5, 5, 3, 2};
        story.owner = QStringLiteral("Liam Patel");
        story.creator = QStringLiteral("Sofia Almeida");
        story.estimatedHours = 16.0;
        story.spentHours = 15.0;
        story.remainingHours = 0.0;
        story.percentComplete = 100;
        story.startDate = QStringLiteral("2026-11-18");
        story.dueDate = QStringLiteral("2026-12-05");
        story.description = QStringLiteral("Mitigation story for BMS-FM-001 adding hardware latch and dual NTC voting.");
        story.acceptanceCriteria = {{QStringLiteral("Comparator trips at 3.70 V +/- 15 mV"), true}};
        story.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("bms")};
        must(ws.saveWorkItem(pAvi, story), QStringLiteral("save AVI-STORY-001"));

        WorkItem t1;
        t1.id = QStringLiteral("ROV-TASK-001");
        t1.workItemType = QStringLiteral("Task");
        t1.parentId = QStringLiteral("ROV-EPIC-001");
        t1.summary = QStringLiteral("Integrate 48V Bus & CAN-FD Harness on Bench Rig");
        t1.phaseId = QStringLiteral("phase-c");
        t1.milestoneId = QStringLiteral("ROV-MS-003");
        t1.discipline = QStringLiteral("System");
        t1.subsystem = QStringLiteral("ControlUnit");
        t1.status = QStringLiteral("Ready");
        t1.priority = QStringLiteral("P2-High");
        t1.severity = QStringLiteral("Minor");
        t1.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        t1.storyPoints = 5;
        t1.wsjf = {5, 5, 5, 3};
        t1.owner = QStringLiteral("Marcus Chen");
        t1.creator = QStringLiteral("Dr. Elena Vance");
        t1.estimatedHours = 20.0;
        t1.spentHours = 4.0;
        t1.remainingHours = 16.0;
        t1.percentComplete = 20;
        t1.startDate = QStringLiteral("2026-12-15");
        t1.dueDate = QStringLiteral("2026-12-29");
        t1.description = QStringLiteral("Assemble full bench test harness connecting Flight Computer, BMS, and 2 hub motors.");
        t1.acceptanceCriteria = {
            {QStringLiteral("Harness continuity & hipots verified"), true},
            {QStringLiteral("End-to-end 4.5 m/s unloaded spin test passed"), false}
        };
        t1.tags = {QStringLiteral("bench"), QStringLiteral("integration")};
        must(ws.saveWorkItem(pRoot, t1), QStringLiteral("save ROV-TASK-001"));

        WorkItem t2;
        t2.id = QStringLiteral("ROV-TASK-002");
        t2.workItemType = QStringLiteral("Task");
        t2.parentId = QStringLiteral("ROV-EPIC-001");
        t2.summary = QStringLiteral("Freeze SRR Baseline Package (ROV-BL-001)");
        t2.phaseId = QStringLiteral("phase-a");
        t2.milestoneId = QStringLiteral("ROV-MS-001");
        t2.discipline = QStringLiteral("Quality");
        t2.subsystem = QStringLiteral("ControlUnit");
        t2.status = QStringLiteral("Resolved");
        t2.resolution = QStringLiteral("Fixed");
        t2.priority = QStringLiteral("P3-Medium");
        t2.severity = QStringLiteral("Minor");
        t2.sprint = QStringLiteral("Sprint-01-SRR");
        t2.storyPoints = 3;
        t2.wsjf = {3, 3, 2, 2};
        t2.owner = QStringLiteral("Dr. Elena Vance");
        t2.estimatedHours = 8.0;
        t2.spentHours = 8.0;
        t2.remainingHours = 0.0;
        t2.percentComplete = 100;
        t2.startDate = QStringLiteral("2026-11-17");
        t2.dueDate = QStringLiteral("2026-12-02");
        t2.tags = {QStringLiteral("baseline"), QStringLiteral("srr")};
        must(ws.saveWorkItem(pRoot, t2), QStringLiteral("save ROV-TASK-002"));

        WorkItem bmsTask;
        bmsTask.id = QStringLiteral("BMS-TASK-001");
        bmsTask.workItemType = QStringLiteral("Task");
        bmsTask.parentId = QStringLiteral("AVI-FEAT-001");
        bmsTask.summary = QStringLiteral("Calibrate 14S Balancing & Contactor Precharge Sequence");
        bmsTask.phaseId = QStringLiteral("phase-c");
        bmsTask.milestoneId = QStringLiteral("BMS-MS-001");
        bmsTask.discipline = QStringLiteral("Electrical");
        bmsTask.subsystem = QStringLiteral("PowerSystem");
        bmsTask.status = QStringLiteral("Blocked");
        bmsTask.priority = QStringLiteral("P1-Critical");
        bmsTask.severity = QStringLiteral("Critical");
        bmsTask.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        bmsTask.storyPoints = 8;
        bmsTask.wsjf = {8, 8, 8, 3};
        bmsTask.owner = QStringLiteral("Liam Patel");
        bmsTask.estimatedHours = 24.0;
        bmsTask.spentHours = 10.0;
        bmsTask.remainingHours = 14.0;
        bmsTask.percentComplete = 40;
        bmsTask.startDate = QStringLiteral("2026-12-16");
        bmsTask.dueDate = QStringLiteral("2026-12-30");
        bmsTask.description = QStringLiteral("Blocked by BMS-BUG-001 contactor flyback clamp delay.");
        bmsTask.tags = {QStringLiteral("bms"), QStringLiteral("blocked")};
        must(ws.saveWorkItem(pBms, bmsTask), QStringLiteral("save BMS-TASK-001"));

        // Open Blocker Defect!
        WorkItem bug1;
        bug1.id = QStringLiteral("BMS-BUG-001");
        bug1.workItemType = QStringLiteral("Defect");
        bug1.parentId = QStringLiteral("AVI-FEAT-001");
        bug1.summary = QStringLiteral("HV Contactor Trip Latency Exceeds 10 ms (14.2 ms Measured)");
        bug1.phaseId = QStringLiteral("phase-c");
        bug1.milestoneId = QStringLiteral("BMS-MS-001");
        bug1.discipline = QStringLiteral("Electrical");
        bug1.subsystem = QStringLiteral("PowerSystem");
        bug1.filedAgainst = QStringLiteral("BMS Rev A Hardware");
        bug1.foundIn = QStringLiteral("BMS-BLD-001");
        bug1.detectionPhase = QStringLiteral("Bench / HIL");
        bug1.reproducibility = QStringLiteral("Always (100%)");
        bug1.status = QStringLiteral("InProgress");
        bug1.resolution = QStringLiteral("Unresolved");
        bug1.priority = QStringLiteral("P1-Critical");
        bug1.severity = QStringLiteral("Blocker");
        bug1.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        bug1.storyPoints = 5;
        bug1.wsjf = {13, 13, 13, 2};
        bug1.owner = QStringLiteral("Liam Patel");
        bug1.creator = QStringLiteral("Sofia Almeida");
        bug1.estimatedHours = 12.0;
        bug1.spentHours = 4.5;
        bug1.remainingHours = 7.5;
        bug1.percentComplete = 35;
        bug1.startDate = QStringLiteral("2026-12-20");
        bug1.dueDate = QStringLiteral("2026-12-27");
        bug1.stepsToReproduce = QStringLiteral("1. Run BMS-TC-001 Step 2.\n2. Inject 3.75 V simulated fault on Cell 7.\n3. Measure coil drop-out to <5V bus on scope.");
        bug1.environment = QStringLiteral("HIL Bench Rig #2, BMS-EVT-01 (HW Rev A, FW 0.8.2)");
        bug1.rootCause = QStringLiteral("Freewheeling diode D14 across main contactor coil slows magnetic flux decay by ~5.8 ms.");
        bug1.correctiveAction = QStringLiteral("Replace D14 with 36V bidirectional TVS clamp to drop opening latency below 6.5 ms.");
        bug1.tags = {QStringLiteral("blocker"), QStringLiteral("safety"), QStringLiteral("bms")};
        bug1.customFields.insert(QStringLiteral("affected_pcb_rev"), QStringLiteral("BMS-PCA-RevA"));
        bug1.comments.append({QStringLiteral("Sofia Almeida"), QStringLiteral("2026-12-21T09:40:00Z"),
                              QStringLiteral("Confirmed on scope capture; blocks BMS-TASK-001 and CDR sign-off.")});
        must(ws.saveWorkItem(pBms, bug1), QStringLiteral("save BMS-BUG-001"));

        WorkItem mechTask;
        mechTask.id = QStringLiteral("MECH-TASK-001");
        mechTask.workItemType = QStringLiteral("Task");
        mechTask.parentId = QStringLiteral("ROV-EPIC-001");
        mechTask.summary = QStringLiteral("CNC Machine 6061-T6 Wheel Hub Bearing Housings");
        mechTask.phaseId = QStringLiteral("phase-c");
        mechTask.milestoneId = QStringLiteral("ROV-MS-002");
        mechTask.discipline = QStringLiteral("Manufacturing");
        mechTask.subsystem = QStringLiteral("WheelHub");
        mechTask.status = QStringLiteral("Verified");
        mechTask.resolution = QStringLiteral("Fixed");
        mechTask.priority = QStringLiteral("P2-High");
        mechTask.severity = QStringLiteral("Major");
        mechTask.sprint = QStringLiteral("Sprint-01-SRR");
        mechTask.storyPoints = 5;
        mechTask.wsjf = {5, 5, 3, 3};
        mechTask.owner = QStringLiteral("Carlos Mendez");
        mechTask.estimatedHours = 18.0;
        mechTask.spentHours = 17.5;
        mechTask.remainingHours = 0.0;
        mechTask.percentComplete = 100;
        mechTask.startDate = QStringLiteral("2026-11-20");
        mechTask.dueDate = QStringLiteral("2026-12-04");
        mechTask.tags = {QStringLiteral("cnc"), QStringLiteral("verified")};
        must(ws.saveWorkItem(pMech, mechTask), QStringLiteral("save MECH-TASK-001"));

        WorkItem ecr;
        ecr.id = QStringLiteral("MECH-ECR-001");
        ecr.workItemType = QStringLiteral("ChangeRequest");
        ecr.changeOrderKind = QStringLiteral("ECR");
        ecr.changeClass = QStringLiteral("Class I - Major (Form/Fit/Function/Safety)");
        ecr.changeUrgency = QStringLiteral("Urgent (Next Build)");
        ecr.affectedBaseline = QStringLiteral("ROV-BL-002");
        ecr.affectedItems = QStringLiteral("MECH-REQ-001, ROV-REQ-003, ROV-BLD-002");
        ecr.proposedSolution = QStringLiteral("Replace single-lip groove seal with dual-lip EPDM profile across payload bay lid.");
        ecr.ccbDecision = QStringLiteral("Pending Review");
        ecr.parentId = QStringLiteral("ROV-EPIC-001");
        ecr.summary = QStringLiteral("ECR-014: Upgrade Payload Bay Seal to Dual-Lip EPDM Gasket");
        ecr.phaseId = QStringLiteral("phase-c");
        ecr.milestoneId = QStringLiteral("ROV-MS-004");
        ecr.discipline = QStringLiteral("Mechanical");
        ecr.subsystem = QStringLiteral("PayloadBay");
        ecr.status = QStringLiteral("New");
        ecr.priority = QStringLiteral("P2-High");
        ecr.severity = QStringLiteral("Major");
        ecr.sprint = QStringLiteral("Sprint-03-Integration");
        ecr.storyPoints = 5;
        ecr.wsjf = {5, 8, 5, 3};
        ecr.owner = QStringLiteral("Carlos Mendez");
        ecr.estimatedHours = 14.0;
        ecr.remainingHours = 14.0;
        ecr.startDate = QStringLiteral("2027-01-04");
        ecr.dueDate = QStringLiteral("2027-01-15");
        ecr.description = QStringLiteral("Engineering Change Request to improve IP65 seal compression uniformity across corner radii.");
        ecr.tags = {QStringLiteral("ecr"), QStringLiteral("ip65")};
        must(ws.saveWorkItem(pMech, ecr), QStringLiteral("save MECH-ECR-001"));

        WorkItem eco;
        eco.id = QStringLiteral("BMS-ECO-001");
        eco.workItemType = QStringLiteral("ChangeRequest");
        eco.changeOrderKind = QStringLiteral("ECO");
        eco.changeClass = QStringLiteral("Class I - Major (Form/Fit/Function/Safety)");
        eco.changeUrgency = QStringLiteral("Emergency (Stop-Ship)");
        eco.affectedBaseline = QStringLiteral("ROV-BL-002");
        eco.affectedItems = QStringLiteral("BMS-REQ-001, ROV-FM-001, BMS-BLD-002");
        eco.proposedSolution = QStringLiteral("Replace freewheeling diode D14 with 36V bidirectional TVS clamp on BMS Rev B PCB.");
        eco.ccbDecision = QStringLiteral("Approved");
        eco.ccbDecisionDate = QStringLiteral("2026-12-22");
        eco.parentId = QStringLiteral("ROV-EPIC-001");
        eco.summary = QStringLiteral("ECO-009: Replace Freewheeling Diode D14 with 36V Bidirectional TVS Clamp");
        eco.phaseId = QStringLiteral("phase-c");
        eco.milestoneId = QStringLiteral("BMS-MS-001");
        eco.discipline = QStringLiteral("Electrical");
        eco.subsystem = QStringLiteral("PowerSystem");
        eco.status = QStringLiteral("Approved");
        eco.priority = QStringLiteral("P1-Critical");
        eco.severity = QStringLiteral("Blocker");
        eco.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        eco.storyPoints = 3;
        eco.wsjf = {13, 13, 13, 2};
        eco.owner = QStringLiteral("Liam Patel");
        eco.estimatedHours = 8.0;
        eco.spentHours = 3.0;
        eco.remainingHours = 5.0;
        eco.percentComplete = 40;
        eco.startDate = QStringLiteral("2026-12-21");
        eco.dueDate = QStringLiteral("2026-12-29");
        eco.description = QStringLiteral("Approved Engineering Change Order authorizing BMS-PCA-RevB coil clamp rework to close BMS-BUG-001.");
        eco.tags = {QStringLiteral("eco"), QStringLiteral("safety"), QStringLiteral("bms")};
        must(ws.saveWorkItem(pBms, eco), QStringLiteral("save BMS-ECO-001"));

        WorkItem bmsCapa;
        bmsCapa.id = QStringLiteral("BMS-TASK-002");
        bmsCapa.workItemType = QStringLiteral("Task");
        bmsCapa.parentId = QStringLiteral("BMS-BUG-001");
        bmsCapa.summary = QStringLiteral("CAPA: Rework BMS Contactor Clamp (36V TVS) & Verify <= 6.5 ms Trip");
        bmsCapa.phaseId = QStringLiteral("phase-c");
        bmsCapa.milestoneId = QStringLiteral("BMS-MS-001");
        bmsCapa.discipline = QStringLiteral("Electrical");
        bmsCapa.subsystem = QStringLiteral("PowerSystem");
        bmsCapa.activityType = QStringLiteral("Prototyping");
        bmsCapa.deliverable = QStringLiteral("Scope trace proving contactor trip <= 6.5 ms on BMS-BLD-002");
        bmsCapa.status = QStringLiteral("InProgress");
        bmsCapa.priority = QStringLiteral("P1-Critical");
        bmsCapa.severity = QStringLiteral("Blocker");
        bmsCapa.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        bmsCapa.storyPoints = 3;
        bmsCapa.wsjf = {13, 13, 13, 1};
        bmsCapa.owner = QStringLiteral("Liam Patel");
        bmsCapa.estimatedHours = 6.0;
        bmsCapa.spentHours = 2.0;
        bmsCapa.remainingHours = 4.0;
        bmsCapa.percentComplete = 35;
        bmsCapa.startDate = QStringLiteral("2026-12-22");
        bmsCapa.dueDate = QStringLiteral("2026-12-28");
        bmsCapa.description = QStringLiteral("Corrective action task resolving blocker defect BMS-BUG-001 per BMS-ECO-001.");
        bmsCapa.tags = {QStringLiteral("capa"), QStringLiteral("bms")};
        must(ws.saveWorkItem(pBms, bmsCapa), QStringLiteral("save BMS-TASK-002"));

        WorkItem aviTask;
        aviTask.id = QStringLiteral("AVI-TASK-001");
        aviTask.workItemType = QStringLiteral("Task");
        aviTask.parentId = QStringLiteral("AVI-FEAT-001");
        aviTask.summary = QStringLiteral("Run Automated CI Regression on CAN-FD Frame Parser");
        aviTask.phaseId = QStringLiteral("phase-d");
        aviTask.milestoneId = QStringLiteral("ROV-MS-005");
        aviTask.discipline = QStringLiteral("Software");
        aviTask.subsystem = QStringLiteral("Communications");
        aviTask.status = QStringLiteral("Triaged");
        aviTask.priority = QStringLiteral("P3-Medium");
        aviTask.severity = QStringLiteral("Minor");
        aviTask.sprint = QStringLiteral("Sprint-03-Integration");
        aviTask.storyPoints = 3;
        aviTask.wsjf = {3, 3, 2, 2};
        aviTask.owner = QStringLiteral("Sofia Almeida");
        aviTask.estimatedHours = 10.0;
        aviTask.spentHours = 1.0;
        aviTask.remainingHours = 9.0;
        aviTask.percentComplete = 10;
        aviTask.startDate = QStringLiteral("2027-01-06");
        aviTask.dueDate = QStringLiteral("2027-01-18");
        aviTask.tags = {QStringLiteral("ci"), QStringLiteral("automated")};
        must(ws.saveWorkItem(pAvi, aviTask), QStringLiteral("save AVI-TASK-001"));

        WorkItem deferredTask;
        deferredTask.id = QStringLiteral("ROV-TASK-003");
        deferredTask.workItemType = QStringLiteral("Task");
        deferredTask.parentId = QStringLiteral("ROV-EPIC-001");
        deferredTask.summary = QStringLiteral("Evaluate Auxiliary Solar Trickle Charger Option");
        deferredTask.phaseId = QStringLiteral("phase-e");
        deferredTask.discipline = QStringLiteral("Electrical");
        deferredTask.subsystem = QStringLiteral("SupportEquipment");
        deferredTask.status = QStringLiteral("Deferred");
        deferredTask.priority = QStringLiteral("P4-Low");
        deferredTask.severity = QStringLiteral("Trivial");
        deferredTask.sprint = QStringLiteral("Sprint-03-Integration");
        deferredTask.storyPoints = 2;
        deferredTask.wsjf = {1, 1, 1, 2};
        deferredTask.owner = QStringLiteral("Marcus Chen");
        deferredTask.estimatedHours = 6.0;
        deferredTask.remainingHours = 6.0;
        deferredTask.startDate = QStringLiteral("2027-01-12");
        deferredTask.dueDate = QStringLiteral("2027-01-22");
        deferredTask.tags = {QStringLiteral("deferred"), QStringLiteral("future")};
        must(ws.saveWorkItem(pRoot, deferredTask), QStringLiteral("save ROV-TASK-003"));
    }

    // =========================================================================
    // 8. Tests: Nested Suites, Cases (all enums), Plans with Builds, Executions
    // =========================================================================
    {
        TestSuite ts1;
        ts1.id = QStringLiteral("ROV-TSUITE-001");
        ts1.title = QStringLiteral("Rover System Qualification Suite");
        ts1.discipline = QStringLiteral("System");
        ts1.scope = QStringLiteral("End-to-end vehicle mobility, E-Stop safety, and environmental tests.");
        ts1.owner = QStringLiteral("Dr. Elena Vance");
        must(ws.saveTestSuite(pRoot, ts1), QStringLiteral("save ROV-TSUITE-001"));

        TestSuite ts2;
        ts2.id = QStringLiteral("ROV-TSUITE-002");
        ts2.parentSuiteId = QStringLiteral("ROV-TSUITE-001");
        ts2.title = QStringLiteral("Autonomy & HIL Bench Suite");
        ts2.discipline = QStringLiteral("Firmware");
        ts2.scope = QStringLiteral("Hardware-in-the-loop safety interlock and CAN-FD protocol verification.");
        ts2.owner = QStringLiteral("Sofia Almeida");
        must(ws.saveTestSuite(pRoot, ts2), QStringLiteral("save ROV-TSUITE-002"));

        TestSuite tsBms;
        tsBms.id = QStringLiteral("BMS-TSUITE-001");
        tsBms.title = QStringLiteral("BMS Protection & Balancing Suite");
        tsBms.discipline = QStringLiteral("Electrical");
        tsBms.scope = QStringLiteral("Over-voltage, over-temperature, and cell balancing verification.");
        tsBms.owner = QStringLiteral("Liam Patel");
        must(ws.saveTestSuite(pBms, tsBms), QStringLiteral("save BMS-TSUITE-001"));

        TestSuite tsMech;
        tsMech.id = QStringLiteral("MECH-TSUITE-001");
        tsMech.title = QStringLiteral("Mechanical & Environmental Qualification Suite");
        tsMech.discipline = QStringLiteral("Structural");
        tsMech.scope = QStringLiteral("IP65 ingress, static load, and CNC dimensional inspection.");
        tsMech.owner = QStringLiteral("Carlos Mendez");
        must(ws.saveTestSuite(pMech, tsMech), QStringLiteral("save MECH-TSUITE-001"));

        // TestCases covering all statuses, importances, testLevels, executionTypes
        TestCase tc1;
        tc1.id = QStringLiteral("ROV-TC-001");
        tc1.suiteId = QStringLiteral("ROV-TSUITE-001");
        tc1.title = QStringLiteral("Verify 4.5 m/s Sustained Cruise & 20 deg Grade");
        tc1.status = QStringLiteral("Approved");
        tc1.importance = QStringLiteral("High");
        tc1.testLevel = QStringLiteral("System");
        tc1.executionType = QStringLiteral("Track/Field");
        tc1.discipline = QStringLiteral("System");
        tc1.subsystem = QStringLiteral("ControlUnit");
        tc1.preconditions = QStringLiteral("Pack SoC >= 80%, payload ballasted to 38.5 kg.");
        tc1.testEquipment = {QStringLiteral("RTK-GPS Logger"), QStringLiteral("20-deg Test Ramp"), QStringLiteral("CAN-FD Sniffer")};
        tc1.environmentalConditions = QStringLiteral("Dry compacted gravel, ambient 22 C.");
        tc1.estimatedDurationMin = 35;
        tc1.postconditions = QStringLiteral("Download RTK velocity trace and motor temperatures.");
        tc1.steps = {
            {1, QStringLiteral("Command 4.5 m/s cruise on flat 100 m track."), QStringLiteral("V_cmd = 4.5 m/s"), QStringLiteral("Measured RTK speed 4.2..4.8 m/s")},
            {2, QStringLiteral("Ascend 20 deg compacted grade for 30 m."), QStringLiteral("Slope = 20 deg"), QStringLiteral("Zero thermal derating; speed >= 4.2 m/s")},
            {3, QStringLiteral("Execute controlled stop and inspect hub seals."), QStringLiteral("Brake command"), QStringLiteral("Stops cleanly within 2.5 m")}
        };
        tc1.owner = QStringLiteral("Marcus Chen");
        tc1.tags = {QStringLiteral("mobility"), QStringLiteral("track")};
        must(ws.saveTestCase(pRoot, tc1), QStringLiteral("save ROV-TC-001"));

        TestCase tc2;
        tc2.id = QStringLiteral("ROV-TC-002");
        tc2.suiteId = QStringLiteral("ROV-TSUITE-002");
        tc2.title = QStringLiteral("Verify E-Stop 48V Bus Disconnect <= 15 ms");
        tc2.status = QStringLiteral("Approved");
        tc2.importance = QStringLiteral("High");
        tc2.testLevel = QStringLiteral("Integration");
        tc2.executionType = QStringLiteral("HIL/Bench");
        tc2.discipline = QStringLiteral("Safety");
        tc2.subsystem = QStringLiteral("PowerSystem");
        tc2.preconditions = QStringLiteral("Bench rig energized at 48.0 V with 10 A dummy load.");
        tc2.testEquipment = {QStringLiteral("4-Ch Digital Oscilloscope"), QStringLiteral("Current Probe"), QStringLiteral("E-Stop Actuator")};
        tc2.environmentalConditions = QStringLiteral("Lab bench 23 C.");
        tc2.estimatedDurationMin = 20;
        tc2.postconditions = QStringLiteral("Save scope CSV & PNG waveform.");
        tc2.steps = {
            {1, QStringLiteral("Arm HV contactor and verify 48.0 V bus."), QStringLiteral("V_bus = 48.0 V"), QStringLiteral("Bus stable at 48.0 V +/- 0.5 V")},
            {2, QStringLiteral("Trigger physical E-Stop and capture CH1/CH2."), QStringLiteral("Falling edge trigger"), QStringLiteral("Bus drops < 5 V within <= 15.0 ms")},
            {3, QStringLiteral("Verify CAN-FD broadcasts E-Stop fault flag."), QStringLiteral("CAN ID 0x101"), QStringLiteral("estop_state == 0x00 within 5 ms")}
        };
        tc2.owner = QStringLiteral("Sofia Almeida");
        tc2.tags = {QStringLiteral("safety"), QStringLiteral("estop")};
        must(ws.saveTestCase(pRoot, tc2), QStringLiteral("save ROV-TC-002"));

        TestCase aviTc1;
        aviTc1.id = QStringLiteral("AVI-TC-001");
        aviTc1.suiteId = QStringLiteral("ROV-TSUITE-002");
        aviTc1.title = QStringLiteral("CAN-FD CRC8 & Watchdog Unit Test Suite");
        aviTc1.status = QStringLiteral("ReadyForReview");
        aviTc1.importance = QStringLiteral("Medium");
        aviTc1.testLevel = QStringLiteral("Unit");
        aviTc1.executionType = QStringLiteral("Automated");
        aviTc1.discipline = QStringLiteral("Software");
        aviTc1.subsystem = QStringLiteral("Communications");
        aviTc1.preconditions = QStringLiteral("Build firmware unit-test target on CI runner.");
        aviTc1.testEquipment = {QStringLiteral("CTest / Unity Runner"), QStringLiteral("SocketCAN vcan0")};
        aviTc1.estimatedDurationMin = 5;
        aviTc1.steps = {
            {1, QStringLiteral("Inject bit-flip into CAN-FD payload."), QStringLiteral("Corrupted CRC8"), QStringLiteral("Frame rejected & error counter incremented")},
            {2, QStringLiteral("Starve balancing telemetry frame for 50 ms."), QStringLiteral("Timeout = 50 ms"), QStringLiteral("Safe fallback state latched")}
        };
        aviTc1.owner = QStringLiteral("Sofia Almeida");
        aviTc1.tags = {QStringLiteral("ci"), QStringLiteral("unit")};
        must(ws.saveTestCase(pAvi, aviTc1), QStringLiteral("save AVI-TC-001"));

        TestCase bmsTc1;
        bmsTc1.id = QStringLiteral("BMS-TC-001");
        bmsTc1.suiteId = QStringLiteral("BMS-TSUITE-001");
        bmsTc1.title = QStringLiteral("Verify 14S OV/OT Hardware Trip <= 10 ms");
        bmsTc1.status = QStringLiteral("Approved");
        bmsTc1.importance = QStringLiteral("High");
        bmsTc1.testLevel = QStringLiteral("Integration");
        bmsTc1.executionType = QStringLiteral("HIL/Bench");
        bmsTc1.discipline = QStringLiteral("Electrical");
        bmsTc1.subsystem = QStringLiteral("PowerSystem");
        bmsTc1.preconditions = QStringLiteral("14S battery simulator connected to BMS-EVT-01.");
        bmsTc1.testEquipment = {QStringLiteral("14S Cell Simulator"), QStringLiteral("Oscilloscope"), QStringLiteral("Decade Resistor Box")};
        bmsTc1.estimatedDurationMin = 25;
        bmsTc1.steps = {
            {1, QStringLiteral("Verify nominal 3.30 V across all 14 channels."), QStringLiteral("V_cell = 3.30 V"), QStringLiteral("Contactor closed; zero fault flags")},
            {2, QStringLiteral("Step Cell 7 to 3.75 V and measure trip time."), QStringLiteral("V_cell7 = 3.75 V"), QStringLiteral("Contactor opens <= 10.0 ms")},
            {3, QStringLiteral("Set NTC2 decade box to 62 C equivalent."), QStringLiteral("T_ntc = 62 C"), QStringLiteral("Hardware OT latch trips <= 10.0 ms")}
        };
        bmsTc1.owner = QStringLiteral("Liam Patel");
        bmsTc1.tags = {QStringLiteral("bms"), QStringLiteral("sil-3")};
        must(ws.saveTestCase(pBms, bmsTc1), QStringLiteral("save BMS-TC-001"));

        TestCase mechTc1;
        mechTc1.id = QStringLiteral("MECH-TC-001");
        mechTc1.suiteId = QStringLiteral("MECH-TSUITE-001");
        mechTc1.title = QStringLiteral("IP65 Spray Nozzle & Chassis Torque Acceptance");
        mechTc1.status = QStringLiteral("Draft");
        mechTc1.importance = QStringLiteral("Medium");
        mechTc1.testLevel = QStringLiteral("Acceptance");
        mechTc1.executionType = QStringLiteral("Manual");
        mechTc1.discipline = QStringLiteral("Mechanical");
        mechTc1.subsystem = QStringLiteral("ChassisFrame");
        mechTc1.preconditions = QStringLiteral("Chassis assembled with EPDM perimeter gasket and moisture indicator paper.");
        mechTc1.testEquipment = {QStringLiteral("6.3 mm IP65 Nozzle"), QStringLiteral("Calibrated Torque Wrench"), QStringLiteral("Water-Sensitive Strips")};
        mechTc1.estimatedDurationMin = 45;
        mechTc1.steps = {
            {1, QStringLiteral("Torque M5 lid fasteners to 5.2 N-m in cross pattern."), QStringLiteral("5.2 N-m"), QStringLiteral("All 16 fasteners verified")},
            {2, QStringLiteral("Spray enclosure at 12.5 L/min from 3 m for 3 min."), QStringLiteral("30 kPa nozzle"), QStringLiteral("Zero indicator discoloration inside bay")}
        };
        mechTc1.owner = QStringLiteral("Carlos Mendez");
        mechTc1.tags = {QStringLiteral("ip65"), QStringLiteral("acceptance")};
        must(ws.saveTestCase(pMech, mechTc1), QStringLiteral("save MECH-TC-001"));

        TestCase tc3;
        tc3.id = QStringLiteral("ROV-TC-003");
        tc3.suiteId = QStringLiteral("ROV-TSUITE-001");
        tc3.title = QStringLiteral("Legacy NiMH Auxiliary Pack Bench Check");
        tc3.status = QStringLiteral("Deprecated");
        tc3.importance = QStringLiteral("Low");
        tc3.testLevel = QStringLiteral("TechInspection");
        tc3.executionType = QStringLiteral("Manual");
        tc3.discipline = QStringLiteral("Quality");
        tc3.subsystem = QStringLiteral("SupportEquipment");
        tc3.preconditions = QStringLiteral("Deprecated test kept for MK-III traceability archive.");
        tc3.estimatedDurationMin = 10;
        tc3.steps = {{1, QStringLiteral("Inspect 24V NiMH connector."), QStringLiteral("N/A"), QStringLiteral("Superseded by ROV-REQ-006")}};
        tc3.owner = QStringLiteral("Marcus Chen");
        must(ws.saveTestCase(pRoot, tc3), QStringLiteral("save ROV-TC-003"));

        // SIL TestCase (Software-in-the-Loop) with methodology typeFields
        TestCase aviTcSil;
        aviTcSil.id = QStringLiteral("AVI-TC-002");
        aviTcSil.suiteId = QStringLiteral("ROV-TSUITE-002");
        aviTcSil.title = QStringLiteral("SIL SecOC Frame Auth & Watchdog Fault-Injection Suite");
        aviTcSil.status = QStringLiteral("Approved");
        aviTcSil.importance = QStringLiteral("High");
        aviTcSil.testLevel = QStringLiteral("Integration");
        aviTcSil.executionType = QStringLiteral("SIL");
        aviTcSil.discipline = QStringLiteral("Firmware");
        aviTcSil.subsystem = QStringLiteral("Communications");
        aviTcSil.preconditions = QStringLiteral("Compiled SIL target binary mounted inside QEMU/SocketCAN container.");
        aviTcSil.testEquipment = {QStringLiteral("QEMU ARM Cortex-M7"), QStringLiteral("Virtual SocketCAN Bus")};
        aviTcSil.estimatedDurationMin = 15;
        aviTcSil.steps = {
            {1, QStringLiteral("Inject spoofed CAN-FD torque frame with invalid AES-128-CMAC."), QStringLiteral("Invalid MAC"), QStringLiteral("Frame dropped; security alert counter incremented")},
            {2, QStringLiteral("Inject 50 ms frame drop + bus-off fault burst."), QStringLiteral("Bus-off 50 ms"), QStringLiteral("Safe-stop latched within <= 15 ms")}
        };
        aviTcSil.owner = QStringLiteral("Sofia Almeida");
        aviTcSil.tags = {QStringLiteral("sil"), QStringLiteral("security"), QStringLiteral("secoc")};
        aviTcSil.typeFields.insert(QStringLiteral("sil_binary"), QStringLiteral("build/sil/rover_flight_fw_v1.0.0-rc1.elf"));
        aviTcSil.typeFields.insert(QStringLiteral("sim_environment"), QStringLiteral("Linux x86_64 Docker / QEMU ARM Cortex-M7 / Virtual SocketCAN"));
        aviTcSil.typeFields.insert(QStringLiteral("fault_injection"), QStringLiteral("CAN bus-off, spoofed SecOC MAC tag, 50 ms frame drop"));
        must(ws.saveTestCase(pAvi, aviTcSil), QStringLiteral("save AVI-TC-002"));

        // MIL TestCase (Model-in-the-Loop) with methodology typeFields
        TestCase bmsTcMil;
        bmsTcMil.id = QStringLiteral("BMS-TC-002");
        bmsTcMil.suiteId = QStringLiteral("BMS-TSUITE-001");
        bmsTcMil.title = QStringLiteral("MIL 14S Thermal Runaway & Passive Balancing Plant Co-Simulation");
        bmsTcMil.status = QStringLiteral("Approved");
        bmsTcMil.importance = QStringLiteral("High");
        bmsTcMil.testLevel = QStringLiteral("Unit");
        bmsTcMil.executionType = QStringLiteral("MIL");
        bmsTcMil.discipline = QStringLiteral("Electrical");
        bmsTcMil.subsystem = QStringLiteral("PowerSystem");
        bmsTcMil.preconditions = QStringLiteral("14S LiFePO4 electro-thermal Simulink plant model checked out at clean baseline.");
        bmsTcMil.testEquipment = {QStringLiteral("MATLAB/Simulink R2025a"), QStringLiteral("Simscape Battery")};
        bmsTcMil.estimatedDurationMin = 20;
        bmsTcMil.steps = {
            {1, QStringLiteral("Simulate 200 mA passive bleed on imbalanced Cell 4 at 55 C ambient."), QStringLiteral("I_bleed = 200 mA"), QStringLiteral("Bleed resistor junction <= 105 C; convergence < 90 min")},
            {2, QStringLiteral("Inject cell-7 thermal spike to 62 C into plant model."), QStringLiteral("T_cell7 = 62 C"), QStringLiteral("Contactor trip command asserted in <= 10 ms")}
        };
        bmsTcMil.owner = QStringLiteral("Liam Patel");
        bmsTcMil.tags = {QStringLiteral("mil"), QStringLiteral("thermal"), QStringLiteral("bms")};
        bmsTcMil.typeFields.insert(QStringLiteral("model_ref"), QStringLiteral("models/bms_14s_thermal_plant_v2.1.slx @ git:7f3c91a"));
        bmsTcMil.typeFields.insert(QStringLiteral("sim_tool"), QStringLiteral("MATLAB/Simulink R2025a / Simscape Battery"));
        bmsTcMil.typeFields.insert(QStringLiteral("solver_config"), QStringLiteral("Fixed-step ode4 (Runge-Kutta), dt = 1 ms"));
        must(ws.saveTestCase(pBms, bmsTcMil), QStringLiteral("save BMS-TC-002"));

        // First-class TestBuild artifacts (shared across TestPlans and TestExecutions)
        TestBuild rovBld1;
        rovBld1.id = QStringLiteral("ROV-BLD-001");
        rovBld1.name = QStringLiteral("EVT Prototype v0.8");
        rovBld1.hardwareRev = QStringLiteral("PCA Rev A");
        rovBld1.firmwareRev = QStringLiteral("FW 0.8.2");
        rovBld1.releaseDate = QStringLiteral("2026-12-15");
        rovBld1.status = QStringLiteral("Active");
        rovBld1.notes = QStringLiteral("Initial bench and ramp validation");
        rovBld1.tags = {QStringLiteral("evt"), QStringLiteral("bench")};
        must(ws.saveTestBuild(pRoot, rovBld1), QStringLiteral("save ROV-BLD-001"));

        TestBuild rovBld2;
        rovBld2.id = QStringLiteral("ROV-BLD-002");
        rovBld2.name = QStringLiteral("DVT Pre-Prod v1.0-rc1");
        rovBld2.hardwareRev = QStringLiteral("PCA Rev B");
        rovBld2.firmwareRev = QStringLiteral("FW 1.0.0-rc1");
        rovBld2.releaseDate = QStringLiteral("2027-01-10");
        rovBld2.status = QStringLiteral("Planned");
        rovBld2.notes = QStringLiteral("TVS clamp fix & dual-lip EPDM seal (shared across Rover & BMS DVT plans)");
        rovBld2.tags = {QStringLiteral("dvt"), QStringLiteral("rc1")};
        must(ws.saveTestBuild(pRoot, rovBld2), QStringLiteral("save ROV-BLD-002"));

        TestBuild bmsBld1;
        bmsBld1.id = QStringLiteral("BMS-BLD-001");
        bmsBld1.name = QStringLiteral("BMS EVT Rev A");
        bmsBld1.hardwareRev = QStringLiteral("BMS-PCA-RevA");
        bmsBld1.firmwareRev = QStringLiteral("BMS-FW-0.8.2");
        bmsBld1.releaseDate = QStringLiteral("2026-12-16");
        bmsBld1.status = QStringLiteral("Active");
        bmsBld1.notes = QStringLiteral("Initial EVT pack");
        bmsBld1.tags = {QStringLiteral("bms"), QStringLiteral("evt")};
        must(ws.saveTestBuild(pBms, bmsBld1), QStringLiteral("save BMS-BLD-001"));

        TestBuild bmsBld2;
        bmsBld2.id = QStringLiteral("BMS-BLD-002");
        bmsBld2.name = QStringLiteral("BMS DVT Rev B");
        bmsBld2.hardwareRev = QStringLiteral("BMS-PCA-RevB");
        bmsBld2.firmwareRev = QStringLiteral("BMS-FW-1.0.0");
        bmsBld2.releaseDate = QStringLiteral("2027-01-08");
        bmsBld2.status = QStringLiteral("Planned");
        bmsBld2.notes = QStringLiteral("TVS clamp rework per BMS-ECO-001");
        bmsBld2.tags = {QStringLiteral("bms"), QStringLiteral("dvt")};
        must(ws.saveTestBuild(pBms, bmsBld2), QStringLiteral("save BMS-BLD-002"));

        // TestPlans referencing first-class TestBuild IDs (ROV-BLD-002 shared across plans!)
        TestPlan tp1;
        tp1.id = QStringLiteral("ROV-TPLAN-001");
        tp1.title = QStringLiteral("Rover MK-IV EVT/DVT Qualification Plan");
        tp1.milestoneId = QStringLiteral("ROV-MS-003");
        tp1.scope = QStringLiteral("System mobility, E-Stop safety, CAN-FD protocol, SIL security, and IP65 mechanical verification.");
        tp1.entryCriteria = QStringLiteral("Bench harness bring-up complete; firmware >= v0.8.2.");
        tp1.exitCriteria = QStringLiteral("100% safety tests Pass; zero open Blocker defects.");
        tp1.buildIds = {
            QStringLiteral("ROV-BLD-001"),
            QStringLiteral("ROV-BLD-002")
        };
        tp1.testCaseIds = {
            QStringLiteral("ROV-TC-001"),
            QStringLiteral("ROV-TC-002"),
            QStringLiteral("AVI-TC-001"),
            QStringLiteral("AVI-TC-002"),
            QStringLiteral("MECH-TC-001")
        };
        tp1.owner = QStringLiteral("Sofia Almeida");
        must(ws.saveTestPlan(pRoot, tp1), QStringLiteral("save ROV-TPLAN-001"));

        TestPlan tpBms;
        tpBms.id = QStringLiteral("BMS-TPLAN-001");
        tpBms.title = QStringLiteral("BMS 14S Protection & Balancing Plan");
        tpBms.milestoneId = QStringLiteral("BMS-MS-001");
        tpBms.scope = QStringLiteral("OV/OT hardware safety trip and passive balancing thermal verification.");
        tpBms.entryCriteria = QStringLiteral("BMS-BLD-001 board populated and calibrated.");
        tpBms.exitCriteria = QStringLiteral("Trip latency <= 10.0 ms verified across all 14 channels.");
        tpBms.buildIds = {
            QStringLiteral("BMS-BLD-001"),
            QStringLiteral("BMS-BLD-002"),
            QStringLiteral("ROV-BLD-002") // Shared vehicle DVT build across plans
        };
        tpBms.testCaseIds = {QStringLiteral("BMS-TC-001"), QStringLiteral("BMS-TC-002")};
        tpBms.owner = QStringLiteral("Liam Patel");
        must(ws.saveTestPlan(pBms, tpBms), QStringLiteral("save BMS-TPLAN-001"));

        // TestExecutions covering ALL 5 overall_status values: Pass, Fail, Blocked, ConditionalPass, NotRun
        TestExecution ex1;
        ex1.id = QStringLiteral("ROV-TEX-001");
        ex1.testPlanId = QStringLiteral("ROV-TPLAN-001");
        ex1.testCaseId = QStringLiteral("ROV-TC-001");
        ex1.testCaseVersion = QStringLiteral("1.0");
        ex1.buildId = QStringLiteral("ROV-BLD-001");
        ex1.executedBy = QStringLiteral("Marcus Chen");
        ex1.executedAt = QStringLiteral("2026-12-18T15:30:00Z");
        ex1.actualDurationMin = 32;
        ex1.uutId = QStringLiteral("ROV-MK4-EVT-001");
        ex1.environmentUsed = QStringLiteral("Outdoor Gravel Track, 21 C, Dry");
        ex1.overallStatus = QStringLiteral("Pass");
        ex1.stepResults = {
            {1, QStringLiteral("Pass"), QStringLiteral("Sustained cruise logged via RTK-GPS"), QStringLiteral("4.52 m/s"), QStringLiteral("Nominal"), {}},
            {2, QStringLiteral("Pass"), QStringLiteral("Climbed 20 deg ramp cleanly"), QStringLiteral("4.31 m/s"), QStringLiteral("Peak motor temp 49 C"), {}},
            {3, QStringLiteral("Pass"), QStringLiteral("Braked smoothly with zero wheel lockup"), QStringLiteral("2.15 m"), QStringLiteral("Hub seals intact"), {}}
        };
        ex1.summaryNotes = QStringLiteral("All mobility targets met on EVT unit #1.");
        must(ws.saveTestExecution(pRoot, ex1), QStringLiteral("save ROV-TEX-001"));

        // Attach oscilloscope/evidence PNG to ROV-TEX-001
        const QString scopePng = assetTmp.filePath(QStringLiteral("rov_tex_001_scope_capture.png"));
        must(generateOscilloscopeEvidencePng(scopePng), QStringLiteral("generate oscilloscope PNG"));
        must(ws.attachFileToArtifact(QStringLiteral("ROV-TEX-001"), scopePng, true,
                                     QStringLiteral("Bench/Track Verification Oscilloscope Evidence")),
             QStringLiteral("attach evidence PNG to ROV-TEX-001"));

        TestExecution ex2;
        ex2.id = QStringLiteral("ROV-TEX-002");
        ex2.testPlanId = QStringLiteral("ROV-TPLAN-001");
        ex2.testCaseId = QStringLiteral("ROV-TC-002");
        ex2.testCaseVersion = QStringLiteral("1.0");
        ex2.buildId = QStringLiteral("ROV-BLD-001");
        ex2.executedBy = QStringLiteral("Sofia Almeida");
        ex2.executedAt = QStringLiteral("2026-12-19T11:20:00Z");
        ex2.actualDurationMin = 22;
        ex2.uutId = QStringLiteral("ROV-MK4-EVT-001");
        ex2.environmentUsed = QStringLiteral("HIL Bench Rig #1, 23 C");
        ex2.overallStatus = QStringLiteral("ConditionalPass");
        ex2.stepResults = {
            {1, QStringLiteral("Pass"), QStringLiteral("48.0 V bus energized"), QStringLiteral("48.02 V"), QStringLiteral("Within tolerance"), {}},
            {2, QStringLiteral("ConditionalPass"), QStringLiteral("E-Stop tripped within 15 ms margin"), QStringLiteral("13.8 ms"), QStringLiteral("Passes 15 ms spec but tight margin before TVS rework"), {}},
            {3, QStringLiteral("Pass"), QStringLiteral("CAN-FD fault frame observed"), QStringLiteral("3.2 ms"), QStringLiteral("OK"), {}}
        };
        ex2.summaryNotes = QStringLiteral("ConditionalPass: 13.8 ms satisfies <=15 ms spec; re-verify after TVS clamp rework.");
        must(ws.saveTestExecution(pRoot, ex2), QStringLiteral("save ROV-TEX-002"));

        TestExecution exFail;
        exFail.id = QStringLiteral("BMS-TEX-001");
        exFail.testPlanId = QStringLiteral("BMS-TPLAN-001");
        exFail.testCaseId = QStringLiteral("BMS-TC-001");
        exFail.testCaseVersion = QStringLiteral("1.0");
        exFail.buildId = QStringLiteral("BMS-BLD-001");
        exFail.executedBy = QStringLiteral("Liam Patel");
        exFail.executedAt = QStringLiteral("2026-12-20T14:10:00Z");
        exFail.actualDurationMin = 18;
        exFail.uutId = QStringLiteral("BMS-PACK-EVT-02");
        exFail.environmentUsed = QStringLiteral("HIL Bench Rig #2, 23 C");
        exFail.overallStatus = QStringLiteral("Fail");
        exFail.stepResults = {
            {1, QStringLiteral("Pass"), QStringLiteral("All 14 channels nominal at 3.30 V"), QStringLiteral("3.301 V"), QStringLiteral("Nominal"), {}},
            {2, QStringLiteral("Fail"), QStringLiteral("Contactor drop-out exceeded 10.0 ms limit"), QStringLiteral("14.2 ms"), QStringLiteral("Logged blocker BMS-BUG-001"), {}},
            {3, QStringLiteral("Blocked"), QStringLiteral("Skipped OT timing re-test pending TVS clamp rework"), QStringLiteral("N/A"), QStringLiteral("Blocked by Step 2 failure"), {}}
        };
        exFail.summaryNotes = QStringLiteral("FAILED Step 2 (14.2 ms > 10.0 ms). Linked to blocker defect BMS-BUG-001.");
        must(ws.saveTestExecution(pBms, exFail), QStringLiteral("save BMS-TEX-001"));

        TestExecution exBlocked;
        exBlocked.id = QStringLiteral("MECH-TEX-001");
        exBlocked.testPlanId = QStringLiteral("ROV-TPLAN-001");
        exBlocked.testCaseId = QStringLiteral("MECH-TC-001");
        exBlocked.testCaseVersion = QStringLiteral("1.0");
        exBlocked.buildId = QStringLiteral("ROV-BLD-001");
        exBlocked.executedBy = QStringLiteral("Carlos Mendez");
        exBlocked.executedAt = QStringLiteral("2026-12-21T10:00:00Z");
        exBlocked.actualDurationMin = 10;
        exBlocked.uutId = QStringLiteral("CHASSIS-EVT-01");
        exBlocked.environmentUsed = QStringLiteral("Environmental Bay #1");
        exBlocked.overallStatus = QStringLiteral("Blocked");
        exBlocked.stepResults = {
            {1, QStringLiteral("Pass"), QStringLiteral("16 fasteners torqued"), QStringLiteral("5.2 N-m"), QStringLiteral("OK"), {}},
            {2, QStringLiteral("Blocked"), QStringLiteral("IP65 spray fixture calibration overdue"), QStringLiteral("N/A"), QStringLiteral("Rescheduled for DVT"), {}}
        };
        exBlocked.summaryNotes = QStringLiteral("Blocked pending IP65 spray rig calibration and ECR-014 dual-lip gasket.");
        must(ws.saveTestExecution(pMech, exBlocked), QStringLiteral("save MECH-TEX-001"));

        TestExecution exNotRun;
        exNotRun.id = QStringLiteral("AVI-TEX-001");
        exNotRun.testPlanId = QStringLiteral("ROV-TPLAN-001");
        exNotRun.testCaseId = QStringLiteral("AVI-TC-001");
        exNotRun.testCaseVersion = QStringLiteral("1.0");
        exNotRun.buildId = QStringLiteral("ROV-BLD-002");
        exNotRun.executedBy = QStringLiteral("Sofia Almeida");
        exNotRun.executedAt = QStringLiteral("2026-12-24T09:00:00Z");
        exNotRun.uutId = QStringLiteral("CI-RUNNER-01");
        exNotRun.environmentUsed = QStringLiteral("Linux CI SocketCAN");
        exNotRun.overallStatus = QStringLiteral("NotRun");
        exNotRun.stepResults = {
            {1, QStringLiteral("NotRun"), QString(), QString(), QStringLiteral("Queued for ROV-BLD-002"), {}},
            {2, QStringLiteral("NotRun"), QString(), QString(), QStringLiteral("Queued for ROV-BLD-002"), {}}
        };
        exNotRun.summaryNotes = QStringLiteral("Scheduled for DVT build ROV-BLD-002 sign-off.");
        must(ws.saveTestExecution(pAvi, exNotRun), QStringLiteral("save AVI-TEX-001"));
    }

    // =========================================================================
    // 9. FMEA Suites (DFMEA, SFMEA, PFMEA) & Failure Modes (All 5 FMEA Types:
    //    DFMEA, PFMEA, SFMEA, UFMEA, SWFMEA; All APs, CC/SC/Safety)
    // =========================================================================
    {
        FmeaAnalysis faRoot;
        faRoot.id = QStringLiteral("ROV-FMEA-001");
        faRoot.title = QStringLiteral("Rover MK-IV System & E-Stop DFMEA");
        faRoot.fmeaType = QStringLiteral("DFMEA");
        faRoot.discipline = QStringLiteral("System");
        faRoot.subsystem = QStringLiteral("ControlUnit");
        faRoot.platformOrYear = QStringLiteral("MK-IV 2026");
        faRoot.status = QStringLiteral("InReview");
        faRoot.teamMembers = {QStringLiteral("Dr. Elena Vance"), QStringLiteral("Sofia Almeida"), QStringLiteral("Liam Patel")};
        faRoot.scopeBoundaries = QStringLiteral("Emergency stop safety chain, traction command watchdog, and payload attachment.");
        must(ws.saveFmeaAnalysis(pRoot, faRoot), QStringLiteral("save ROV-FMEA-001"));

        FmeaAnalysis faAvi;
        faAvi.id = QStringLiteral("AVI-FMEA-001");
        faAvi.title = QStringLiteral("Avionics CAN-FD & Flight Computer SFMEA");
        faAvi.fmeaType = QStringLiteral("SFMEA");
        faAvi.discipline = QStringLiteral("Electrical");
        faAvi.subsystem = QStringLiteral("Communications");
        faAvi.platformOrYear = QStringLiteral("MK-IV 2026");
        faAvi.status = QStringLiteral("InProgress");
        faAvi.teamMembers = {QStringLiteral("Sofia Almeida"), QStringLiteral("Marcus Chen")};
        faAvi.scopeBoundaries = QStringLiteral("Inter-subsystem CAN-FD bus arbitration, EMI, and watchdog recovery.");
        must(ws.saveFmeaAnalysis(pAvi, faAvi), QStringLiteral("save AVI-FMEA-001"));

        FmeaAnalysis faMech;
        faMech.id = QStringLiteral("MECH-FMEA-001");
        faMech.title = QStringLiteral("6061-T6 Chassis & Wheel Hub Machining PFMEA");
        faMech.fmeaType = QStringLiteral("PFMEA");
        faMech.discipline = QStringLiteral("Manufacturing");
        faMech.subsystem = QStringLiteral("ChassisFrame");
        faMech.platformOrYear = QStringLiteral("MK-IV 2026");
        faMech.status = QStringLiteral("Approved");
        faMech.teamMembers = {QStringLiteral("Carlos Mendez")};
        faMech.scopeBoundaries = QStringLiteral("CNC pocket milling, bearing bore reaming, and Type III anodizing.");
        must(ws.saveFmeaAnalysis(pMech, faMech), QStringLiteral("save MECH-FMEA-001"));

        FmeaAnalysis faBms;
        faBms.id = QStringLiteral("BMS-FMEA-001");
        faBms.title = QStringLiteral("14S LiFePO4 Battery Pack DFMEA");
        faBms.fmeaType = QStringLiteral("DFMEA");
        faBms.discipline = QStringLiteral("Electrical");
        faBms.subsystem = QStringLiteral("PowerSystem");
        faBms.platformOrYear = QStringLiteral("MK-IV 2026");
        faBms.status = QStringLiteral("Approved");
        faBms.teamMembers = {QStringLiteral("Liam Patel"), QStringLiteral("Dr. Elena Vance")};
        faBms.scopeBoundaries = QStringLiteral("Cell voltage/temperature sensing, passive balancing, and HV contactor trip.");
        must(ws.saveFmeaAnalysis(pBms, faBms), QStringLiteral("save BMS-FMEA-001"));

        // 1) High AP UNMITIGATED (DFMEA, S=9, O=6, D=7 -> RPN=378, AP=High, Open, Safety, no linked mitigations)
        FmeaItem fm1;
        fm1.id = QStringLiteral("ROV-FM-001");
        fm1.analysisId = QStringLiteral("ROV-FMEA-001");
        fm1.fmeaType = QStringLiteral("DFMEA");
        fm1.itemComponent = QStringLiteral("E-Stop Hardwire Relay Chain");
        fm1.functionDesc = QStringLiteral("De-energize 48V traction bus within 15 ms on E-Stop press");
        fm1.requirementRef = QStringLiteral("ROV-REQ-002");
        fm1.failureMode = QStringLiteral("Contactor contacts weld closed under capacitive inrush");
        fm1.effectLocal = QStringLiteral("48V bus remains live after E-Stop");
        fm1.effectSystem = QStringLiteral("Wheel hub inverters remain powered");
        fm1.effectEndUser = QStringLiteral("Inability to halt rover immediately (safety hazard)");
        fm1.severity = 9;
        fm1.classification = QStringLiteral("Safety");
        fm1.failureCause = QStringLiteral("Insufficient precharge dwell before main contactor closure");
        fm1.failureMechanism = QStringLiteral("Contact arc welding");
        fm1.preventionControls = QStringLiteral("Manual precharge timer in firmware");
        fm1.occurrence = 6;
        fm1.detectionControls = QStringLiteral("Auxiliary weld-detect contact polled at boot");
        fm1.detection = 7;
        fm1.riskStatus = QStringLiteral("Open"); // Intentionally unmitigated -> triggers High-AP warning
        fm1.typeFields.insert(QStringLiteral("part_drawing_ref"), QStringLiteral("P/N TE-EV200AAANA / Sheet 02-HV-ESTOP"));
        fm1.typeFields.insert(QStringLiteral("design_interface"), QStringLiteral("48V DC traction bus, 1200 uF inverter bank, -20 C to +55 C"));
        fm1.typeFields.insert(QStringLiteral("design_verification_ref"), QStringLiteral("Bench Inrush & Contactor Endurance DVP&R v1.2"));
        fm1.comments.append({QStringLiteral("Dr. Elena Vance"), QStringLiteral("2026-12-22T10:00:00Z"),
                             QStringLiteral("HIGH-AP UNMITIGATED: Define precharge interlock & secondary pyro/MOSFET disconnect before CDR.")});
        must(ws.saveFmeaItem(pRoot, fm1), QStringLiteral("save ROV-FM-001"));

        // 2) High AP MITIGATED & VERIFIED (DFMEA, pre S=9, O=5, D=6 -> post S=9, O=2, D=2)
        FmeaItem fmBms;
        fmBms.id = QStringLiteral("BMS-FM-001");
        fmBms.analysisId = QStringLiteral("BMS-FMEA-001");
        fmBms.fmeaType = QStringLiteral("DFMEA");
        fmBms.itemComponent = QStringLiteral("14S Cell Voltage & NTC Supervisor");
        fmBms.functionDesc = QStringLiteral("Detect cell over-voltage (>3.70 V) or over-temp (>60 C) and open HV contactor");
        fmBms.requirementRef = QStringLiteral("BMS-REQ-001");
        fmBms.failureMode = QStringLiteral("MCU firmware hang masks over-temperature event");
        fmBms.effectLocal = QStringLiteral("Contactor stays closed while cell overheats");
        fmBms.effectSystem = QStringLiteral("Pack thermal runaway risk");
        fmBms.effectEndUser = QStringLiteral("Fire/venting hazard");
        fmBms.severity = 9;
        fmBms.classification = QStringLiteral("Safety");
        fmBms.failureCause = QStringLiteral("Single-point reliance on MCU SPI polling loop");
        fmBms.failureMechanism = QStringLiteral("Firmware deadlock / SPI bus lockup");
        fmBms.preventionControls = QStringLiteral("Hardware watchdog timer");
        fmBms.occurrence = 5;
        fmBms.detectionControls = QStringLiteral("Periodic CRC check on AFE registers");
        fmBms.detection = 6;
        fmBms.riskStatus = QStringLiteral("Mitigated");
        fmBms.residualRiskNotes = QStringLiteral("Hardware window comparator latch U12 (BMS-MIT-001) and dual-channel NTC plausibility voting (BMS-MIT-002) eliminate single-point MCU deadlock risk; verified via BMS-TC-001.");
        fmBms.postSeverity = 9;
        fmBms.postOccurrence = 2;
        fmBms.postDetection = 2;
        fmBms.typeFields.insert(QStringLiteral("part_drawing_ref"), QStringLiteral("BMS-PCB-REV-C / LTC6813 + Comparator U12"));
        fmBms.typeFields.insert(QStringLiteral("design_interface"), QStringLiteral("14S LiFePO4 pack (44.8V nom / 51.1V max), dual NTC sense rails"));
        fmBms.typeFields.insert(QStringLiteral("design_verification_ref"), QStringLiteral("HIL Fault Injection BMS-TC-001"));
        must(ws.saveFmeaItem(pBms, fmBms), QStringLiteral("save BMS-FM-001"));

        // 3) Medium AP (SFMEA, Mitigating, classification = SC)
        FmeaItem fmAvi;
        fmAvi.id = QStringLiteral("AVI-FM-001");
        fmAvi.analysisId = QStringLiteral("AVI-FMEA-001");
        fmAvi.fmeaType = QStringLiteral("SFMEA");
        fmAvi.itemComponent = QStringLiteral("CAN-FD 1 Mbps Transceiver");
        fmAvi.functionDesc = QStringLiteral("Deliver wheel torque setpoints every 5 ms");
        fmAvi.requirementRef = QStringLiteral("AVI-REQ-001");
        fmAvi.failureMode = QStringLiteral("Bus-off state due to EMI burst near hub inverters");
        fmAvi.effectLocal = QStringLiteral("CAN controller halts frame transmission");
        fmAvi.effectSystem = QStringLiteral("Traction drives enter limp-home coast");
        fmAvi.effectEndUser = QStringLiteral("Mission abort on slope");
        fmAvi.severity = 7;
        fmAvi.classification = QStringLiteral("SC");
        fmAvi.failureCause = QStringLiteral("Common-mode noise coupling onto unshielded stub");
        fmAvi.failureMechanism = QStringLiteral("Error passive -> Bus-off transition");
        fmAvi.preventionControls = QStringLiteral("Shielded twisted pair + common-mode choke");
        fmAvi.occurrence = 3;
        fmAvi.detectionControls = QStringLiteral("50 ms heartbeat timeout monitor");
        fmAvi.detection = 6;
        fmAvi.riskStatus = QStringLiteral("Mitigating");
        fmAvi.residualRiskNotes = QStringLiteral("Bounded CAN-FD bus-off auto-recovery (AVI-MIT-001) in progress; field containment limp-home alert (AVI-MIT-002) planned prior to DVT sign-off.");
        fmAvi.typeFields.insert(QStringLiteral("operational_mode"), QStringLiteral("Autonomous Slope Traverse / High-Torque Traction"));
        fmAvi.typeFields.insert(QStringLiteral("interacting_subsystems"), QStringLiteral("Flight Computer (AVI) -> CAN-FD 1 Mbps Backbone -> 6x Wheel Hub Inverters"));
        fmAvi.typeFields.insert(QStringLiteral("redundancy_failsafe"), QStringLiteral("50 ms heartbeat timeout triggers safe-coast limp-home mode"));
        must(ws.saveFmeaItem(pAvi, fmAvi), QStringLiteral("save AVI-FM-001"));

        // 4) Critical Characteristic (PFMEA, classification = CC)
        FmeaItem fmMech;
        fmMech.id = QStringLiteral("MECH-FM-001");
        fmMech.analysisId = QStringLiteral("MECH-FMEA-001");
        fmMech.fmeaType = QStringLiteral("PFMEA");
        fmMech.itemComponent = QStringLiteral("Wheel Hub Bearing Bore");
        fmMech.functionDesc = QStringLiteral("Maintain +/- 0.10 mm concentricity for dual angular contact bearings");
        fmMech.requirementRef = QStringLiteral("MECH-REQ-002");
        fmMech.failureMode = QStringLiteral("Oversized bore causes bearing outer-race slip");
        fmMech.effectLocal = QStringLiteral("Bearing fretting and radial play");
        fmMech.effectSystem = QStringLiteral("Wheel hub wobble & seal breach");
        fmMech.effectEndUser = QStringLiteral("Loss of steering accuracy");
        fmMech.severity = 8;
        fmMech.classification = QStringLiteral("CC");
        fmMech.failureCause = QStringLiteral("Tool wear on finishing boring bar");
        fmMech.failureMechanism = QStringLiteral("Tool deflection");
        fmMech.preventionControls = QStringLiteral("Automated tool-life counter every 25 hubs");
        fmMech.occurrence = 4;
        fmMech.detectionControls = QStringLiteral("Go/No-Go plug gauge sampling");
        fmMech.detection = 5;
        fmMech.riskStatus = QStringLiteral("Mitigated");
        fmMech.residualRiskNotes = QStringLiteral("100% CMM bore inspection routine (MECH-MIT-001) deployed and signed off on CNC cell #2; residual AP reduced to Low.");
        fmMech.postSeverity = 8;
        fmMech.postOccurrence = 2;
        fmMech.postDetection = 2;
        fmMech.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Machine"));
        fmMech.typeFields.insert(QStringLiteral("workstation_tooling"), QStringLiteral("CNC Cell #2 — 5-Axis Mill + Finishing Boring Bar #07"));
        fmMech.typeFields.insert(QStringLiteral("process_characteristic"), QStringLiteral("Bearing bore diameter & concentricity +/- 0.10 mm"));
        must(ws.saveFmeaItem(pMech, fmMech), QStringLiteral("save MECH-FM-001"));

        // 5) Low AP (DFMEA, Accepted ALARP, classification = None)
        FmeaItem fmLow;
        fmLow.id = QStringLiteral("ROV-FM-002");
        fmLow.analysisId = QStringLiteral("ROV-FMEA-001");
        fmLow.fmeaType = QStringLiteral("DFMEA");
        fmLow.itemComponent = QStringLiteral("Payload Rail M4 Mounting Bolts");
        fmLow.functionDesc = QStringLiteral("Retain auxiliary sensor mast under vibration");
        fmLow.failureMode = QStringLiteral("Fastener vibration back-out");
        fmLow.effectLocal = QStringLiteral("Minor mast rattle");
        fmLow.effectSystem = QStringLiteral("Slight LiDAR pitch offset");
        fmLow.effectEndUser = QStringLiteral("Increased point-cloud noise");
        fmLow.severity = 4;
        fmLow.classification = QStringLiteral("None");
        fmLow.failureCause = QStringLiteral("Dry assembly without threadlocker");
        fmLow.failureMechanism = QStringLiteral("Transverse micro-slip");
        fmLow.preventionControls = QStringLiteral("Torque wrench callout on assembly drawing");
        fmLow.occurrence = 2;
        fmLow.detectionControls = QStringLiteral("Visual torque-stripe inspection");
        fmLow.detection = 3;
        fmLow.riskStatus = QStringLiteral("Accepted");
        fmLow.residualRiskNotes = QStringLiteral("Residual risk ALARP accepted after Loctite 243 threadlocker and torque-stripe verification (ROV-MIT-001) were mandated in SOP-04.");
        fmLow.typeFields.insert(QStringLiteral("part_drawing_ref"), QStringLiteral("MECH-CAD-044 / M4x12 ISO 4762 A4-80"));
        fmLow.typeFields.insert(QStringLiteral("design_interface"), QStringLiteral("6061-T6 Payload Rail under 4g random field vibration"));
        fmLow.typeFields.insert(QStringLiteral("design_verification_ref"), QStringLiteral("Random Vibration Sweep Test ROV-VIB-01"));
        must(ws.saveFmeaItem(pRoot, fmLow), QStringLiteral("save ROV-FM-002"));

        // 6) Use / Human Factors FMEA (UFMEA, Medium AP -> Mitigated Low AP, Safety)
        FmeaItem fmUse;
        fmUse.id = QStringLiteral("ROV-FM-003");
        fmUse.analysisId = QStringLiteral("ROV-FMEA-001");
        fmUse.fmeaType = QStringLiteral("UFMEA");
        fmUse.itemComponent = QStringLiteral("Emergency-Stop Switch & 48V Maintenance Connector");
        fmUse.functionDesc = QStringLiteral("Allow field operator to halt rover or disconnect 48V service plug safely without error");
        fmUse.requirementRef = QStringLiteral("ROV-REQ-002");
        fmUse.failureMode = QStringLiteral("Operator presses adjacent power toggle or forces service plug reversed under emergency stress");
        fmUse.effectLocal = QStringLiteral("Delayed emergency halt or partial maintenance connector seating");
        fmUse.effectSystem = QStringLiteral("48V traction bus remains energized during maintenance approach");
        fmUse.effectEndUser = QStringLiteral("Operator crush or 48V arc-flash burn hazard");
        fmUse.severity = 8;
        fmUse.classification = QStringLiteral("Safety");
        fmUse.failureCause = QStringLiteral("Tight switch spacing, low-contrast legend in dusk light, and insulated-glove operation");
        fmUse.failureMechanism = QStringLiteral("Perception slip and action error under emergency cognitive load");
        fmUse.preventionControls = QStringLiteral("Recessed yellow guard around red E-Stop mushroom + keyed Deutsch HV plug");
        fmUse.occurrence = 3;
        fmUse.detectionControls = QStringLiteral("Pre-deployment usability drill and HVIL continuity check");
        fmUse.detection = 5;
        fmUse.riskStatus = QStringLiteral("Mitigated");
        fmUse.residualRiskNotes = QStringLiteral("High-contrast backlit E-Stop placard, mechanical keyed HV service plug, and tactile guard verified in field usability walkthrough (ROV-MIT-002).");
        fmUse.postSeverity = 8;
        fmUse.postOccurrence = 1;
        fmUse.postDetection = 2;
        fmUse.typeFields.insert(QStringLiteral("user_profile"), QStringLiteral("Field operator & maintenance technician (gloved hands)"));
        fmUse.typeFields.insert(QStringLiteral("use_error_category"), QStringLiteral("Action"));
        fmUse.typeFields.insert(QStringLiteral("use_environment"), QStringLiteral("Low light, rain, fine dust, emergency stop stress"));
        fmUse.typeFields.insert(QStringLiteral("hmi_control_if"), QStringLiteral("Keyed Deutsch HV connector, red-on-yellow recessed E-Stop mushroom, high-contrast IFU placard"));
        must(ws.saveFmeaItem(pRoot, fmUse), QStringLiteral("save ROV-FM-003"));

        // 7) Software / Firmware FMEA (SWFMEA, Medium AP, Mitigating, SC)
        FmeaItem fmSw;
        fmSw.id = QStringLiteral("AVI-FM-002");
        fmSw.analysisId = QStringLiteral("AVI-FMEA-001");
        fmSw.fmeaType = QStringLiteral("SWFMEA");
        fmSw.itemComponent = QStringLiteral("CAN-FD Watchdog & Autonomy State Machine");
        fmSw.functionDesc = QStringLiteral("Monitor 5 ms torque-loop heartbeat and command Safe-Stop within 15 ms on fault");
        fmSw.requirementRef = QStringLiteral("AVI-REQ-001");
        fmSw.failureMode = QStringLiteral("Priority inversion delays watchdog service task past 15 ms safety deadline");
        fmSw.effectLocal = QStringLiteral("Missed safety-supervisor deadline and stalled state transition");
        fmSw.effectSystem = QStringLiteral("Stale wheel torque setpoint held on CAN-FD bus until hardware watchdog trips");
        fmSw.effectEndUser = QStringLiteral("Delayed autonomous halt near obstacle");
        fmSw.severity = 8;
        fmSw.classification = QStringLiteral("SC");
        fmSw.failureCause = QStringLiteral("Unbounded LiDAR point-cloud callback contends for mutex shared with CAN-FD safety supervisor");
        fmSw.failureMechanism = QStringLiteral("Priority inversion / lock contention");
        fmSw.preventionControls = QStringLiteral("Static RTOS priority ceiling and MISRA-C static analysis");
        fmSw.occurrence = 3;
        fmSw.detectionControls = QStringLiteral("CI deterministic jitter test and external hardware window watchdog");
        fmSw.detection = 5;
        fmSw.riskStatus = QStringLiteral("Mitigating");
        fmSw.residualRiskNotes = QStringLiteral("Lock-free ring buffer and dedicated high-priority CAN-FD watchdog supervisor task implemented under AVI-MIT-001; pending final DVT jitter sign-off.");
        fmSw.typeFields.insert(QStringLiteral("sw_module"), QStringLiteral("can_watchdog_fsm.cpp / AVI_SAFETY_MCU_v1.4"));
        fmSw.typeFields.insert(QStringLiteral("sw_fault_type"), QStringLiteral("Timing / Deadline Miss"));
        fmSw.typeFields.insert(QStringLiteral("integrity_level"), QStringLiteral("ASIL-B"));
        must(ws.saveFmeaItem(pAvi, fmSw), QStringLiteral("save AVI-FM-002"));

        // First-class FmeaMitigation Register (showcases M:N: BMS-FM-001 & AVI-FM-001 each have 2 mitigations)
        FmeaMitigation mitBms1;
        mitBms1.id = QStringLiteral("BMS-MIT-001");
        mitBms1.title = QStringLiteral("Add Independent Hardware Window Comparator Latch (U12)");
        mitBms1.mitigationType = QStringLiteral("Prevention");
        mitBms1.controlStrategy = QStringLiteral("ProtectiveMeasure");
        mitBms1.recommendedAction = QStringLiteral("Add independent hardware window comparator latch U12 driving the HV contactor interlock independent of MCU firmware.");
        mitBms1.owner = QStringLiteral("Liam Patel");
        mitBms1.targetDate = QStringLiteral("2026-12-12");
        mitBms1.status = QStringLiteral("Verified");
        mitBms1.actionsTaken = QStringLiteral("Implemented hardware window comparator U12 in AVI-STORY-001; trips contactor directly without MCU involvement.");
        mitBms1.completionDate = QStringLiteral("2026-12-12");
        mitBms1.verificationNotes = QStringLiteral("Verified on HIL bench via BMS-TC-001 (cell OV/OT trips hardware latch reliably).");
        mitBms1.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("bms"), QStringLiteral("safety")};
        must(ws.saveFmeaMitigation(pBms, mitBms1), QStringLiteral("save BMS-MIT-001"));

        FmeaMitigation mitBms2;
        mitBms2.id = QStringLiteral("BMS-MIT-002");
        mitBms2.title = QStringLiteral("Dual-Channel NTC Temperature Plausibility Voting");
        mitBms2.mitigationType = QStringLiteral("Detection");
        mitBms2.controlStrategy = QStringLiteral("InspectionTest");
        mitBms2.recommendedAction = QStringLiteral("Implement dual-channel NTC sensor cross-check and plausibility voting across pack modules to detect sensor drift or SPI lockup.");
        mitBms2.owner = QStringLiteral("Liam Patel");
        mitBms2.targetDate = QStringLiteral("2026-12-12");
        mitBms2.status = QStringLiteral("Verified");
        mitBms2.actionsTaken = QStringLiteral("Added dual-channel NTC plausibility monitor and hardware comparator voting in AVI-STORY-001.");
        mitBms2.completionDate = QStringLiteral("2026-12-12");
        mitBms2.verificationNotes = QStringLiteral("Confirmed hardware OT latch trip at 62 C equivalent in BMS-TC-001 Step 3.");
        mitBms2.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("bms"), QStringLiteral("ntc")};
        must(ws.saveFmeaMitigation(pBms, mitBms2), QStringLiteral("save BMS-MIT-002"));

        FmeaMitigation mitAvi1;
        mitAvi1.id = QStringLiteral("AVI-MIT-001");
        mitAvi1.title = QStringLiteral("Enable CAN-FD Bus-Off Auto-Recovery with 20 ms Bounded Retry");
        mitAvi1.mitigationType = QStringLiteral("SeverityReduction");
        mitAvi1.controlStrategy = QStringLiteral("ProtectiveMeasure");
        mitAvi1.recommendedAction = QStringLiteral("Enable CAN-FD bus-off auto-recovery with 20 ms bounded retry and error-passive telemetry counters.");
        mitAvi1.owner = QStringLiteral("Sofia Almeida");
        mitAvi1.targetDate = QStringLiteral("2026-12-29");
        mitAvi1.status = QStringLiteral("InProgress");
        mitAvi1.actionsTaken = QStringLiteral("Auto-recovery state machine drafted in AVI-FEAT-001; pending SocketCAN EMI burst test.");
        mitAvi1.verificationNotes = QStringLiteral("Scheduled for automated CI verification in AVI-TC-001 on ROV-BLD-002.");
        mitAvi1.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("can-fd"), QStringLiteral("avionics")};
        must(ws.saveFmeaMitigation(pAvi, mitAvi1), QStringLiteral("save AVI-MIT-001"));

        FmeaMitigation mitAvi2;
        mitAvi2.id = QStringLiteral("AVI-MIT-002");
        mitAvi2.title = QStringLiteral("Limp-Home Torque Derate & Operator CAN Fault Alert");
        mitAvi2.mitigationType = QStringLiteral("Containment");
        mitAvi2.controlStrategy = QStringLiteral("InformationForSafety");
        mitAvi2.recommendedAction = QStringLiteral("Latch controlled 30% limp-home torque derate and emit operator alert banner upon repeated CAN-FD bus-off events.");
        mitAvi2.owner = QStringLiteral("Sofia Almeida");
        mitAvi2.targetDate = QStringLiteral("2027-01-12");
        mitAvi2.status = QStringLiteral("Open");
        mitAvi2.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("containment"), QStringLiteral("can-fd")};
        must(ws.saveFmeaMitigation(pAvi, mitAvi2), QStringLiteral("save AVI-MIT-002"));

        FmeaMitigation mitMech1;
        mitMech1.id = QStringLiteral("MECH-MIT-001");
        mitMech1.title = QStringLiteral("Deploy 100% CMM Bore Inspection on CNC Cell #2");
        mitMech1.mitigationType = QStringLiteral("Detection");
        mitMech1.controlStrategy = QStringLiteral("ProcessControl");
        mitMech1.recommendedAction = QStringLiteral("Deploy 100% CMM bore concentricity and diameter inspection on CNC cell #2 with automatic tool-offset alert.");
        mitMech1.owner = QStringLiteral("Carlos Mendez");
        mitMech1.targetDate = QStringLiteral("2026-12-10");
        mitMech1.status = QStringLiteral("Completed");
        mitMech1.actionsTaken = QStringLiteral("CMM bore inspection routine deployed and signed off on all EVT wheel hubs in MECH-TASK-001.");
        mitMech1.completionDate = QStringLiteral("2026-12-10");
        mitMech1.verificationNotes = QStringLiteral("100% of EVT hub bores measured within +/- 0.04 mm (spec +/- 0.10 mm).");
        mitMech1.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("cmm"), QStringLiteral("pfmea")};
        must(ws.saveFmeaMitigation(pMech, mitMech1), QStringLiteral("save MECH-MIT-001"));

        FmeaMitigation mitRov1;
        mitRov1.id = QStringLiteral("ROV-MIT-001");
        mitRov1.title = QStringLiteral("Apply Loctite 243 Threadlocker & Torque-Stripe SOP-04");
        mitRov1.mitigationType = QStringLiteral("Prevention");
        mitRov1.controlStrategy = QStringLiteral("InherentlySafeDesign");
        mitRov1.recommendedAction = QStringLiteral("Mandate Loctite 243 medium-strength threadlocker and visual torque-stripe callout on payload rail M4 fasteners in SOP-04.");
        mitRov1.owner = QStringLiteral("Carlos Mendez");
        mitRov1.targetDate = QStringLiteral("2026-12-01");
        mitRov1.status = QStringLiteral("Completed");
        mitRov1.actionsTaken = QStringLiteral("SOP-04 updated with Loctite 243 threadlocker and torque-stripe QA inspection sign-off.");
        mitRov1.completionDate = QStringLiteral("2026-12-01");
        mitRov1.verificationNotes = QStringLiteral("Verified on EVT-001 assembly checklist prior to track vibration run.");
        mitRov1.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("fasteners"), QStringLiteral("sop")};
        must(ws.saveFmeaMitigation(pRoot, mitRov1), QStringLiteral("save ROV-MIT-001"));

        FmeaMitigation mitRov2;
        mitRov2.id = QStringLiteral("ROV-MIT-002");
        mitRov2.title = QStringLiteral("Keyed 48V Maintenance Plug & High-Contrast Backlit E-Stop Guard");
        mitRov2.mitigationType = QStringLiteral("Prevention");
        mitRov2.controlStrategy = QStringLiteral("InherentlySafeDesign");
        mitRov2.recommendedAction = QStringLiteral("Install mechanically keyed Deutsch HV service connector, recessed yellow E-Stop shroud, and backlit bilingual safety placard.");
        mitRov2.owner = QStringLiteral("Dr. Elena Vance");
        mitRov2.targetDate = QStringLiteral("2026-12-14");
        mitRov2.status = QStringLiteral("Verified");
        mitRov2.actionsTaken = QStringLiteral("Keyed service plug and backlit E-Stop guard mounted on EVT-001 chassis; operator usability walkthrough completed in low light with gloves.");
        mitRov2.completionDate = QStringLiteral("2026-12-14");
        mitRov2.verificationNotes = QStringLiteral("Zero use errors across 10/10 gloved low-light emergency-stop and service-disconnect trials.");
        mitRov2.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("ufmea"), QStringLiteral("hmi")};
        must(ws.saveFmeaMitigation(pRoot, mitRov2), QStringLiteral("save ROV-MIT-002"));
    }

    // =========================================================================
    // 10. Traceability Matrix Links (All 13 relations + V-Model FMEA Mitigation
    //     chains + pre-modification links that will become SUSPECT after BL-002)
    // =========================================================================
    {
        // Requirement outgoing links
        must(ws.addLink(QStringLiteral("ROV-REQ-001"), QStringLiteral("ROV-REQ-004"), QStringLiteral("derives_from")), QStringLiteral("link derives_from"));
        must(ws.addLink(QStringLiteral("AVI-REQ-001"), QStringLiteral("ROV-REQ-001"), QStringLiteral("refines")), QStringLiteral("link refines"));
        must(ws.addLink(QStringLiteral("ROV-REQ-001"), QStringLiteral("ROV-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link verified_by 1"));
        must(ws.addLink(QStringLiteral("ROV-REQ-002"), QStringLiteral("ROV-TC-002"), QStringLiteral("verified_by")), QStringLiteral("link verified_by 2"));
        must(ws.addLink(QStringLiteral("BMS-REQ-001"), QStringLiteral("BMS-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link verified_by 3"));
        must(ws.addLink(QStringLiteral("MECH-REQ-001"), QStringLiteral("MECH-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link verified_by 4"));
        must(ws.addLink(QStringLiteral("ROV-REQ-001"), QStringLiteral("ROV-TASK-001"), QStringLiteral("implemented_by")), QStringLiteral("link implemented_by 1"));
        must(ws.addLink(QStringLiteral("AVI-REQ-001"), QStringLiteral("AVI-FEAT-001"), QStringLiteral("implemented_by")), QStringLiteral("link implemented_by 2"));
        must(ws.addLink(QStringLiteral("ROV-REQ-002"), QStringLiteral("ROV-FM-001"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 1"));

        // WorkItem outgoing links (including implements -> FmeaMitigation & blocks/depends_on for Kanban/Gantt)
        must(ws.addLink(QStringLiteral("ROV-TASK-001"), QStringLiteral("ROV-REQ-001"), QStringLiteral("implements")), QStringLiteral("link implements 1"));
        must(ws.addLink(QStringLiteral("AVI-FEAT-001"), QStringLiteral("AVI-REQ-001"), QStringLiteral("implements")), QStringLiteral("link implements 2"));
        must(ws.addLink(QStringLiteral("MECH-TASK-001"), QStringLiteral("MECH-REQ-002"), QStringLiteral("implements")), QStringLiteral("link implements 3"));
        must(ws.addLink(QStringLiteral("AVI-STORY-001"), QStringLiteral("BMS-MIT-001"), QStringLiteral("implements")), QStringLiteral("link implements mit 1"));
        must(ws.addLink(QStringLiteral("AVI-STORY-001"), QStringLiteral("BMS-MIT-002"), QStringLiteral("implements")), QStringLiteral("link implements mit 2"));
        must(ws.addLink(QStringLiteral("AVI-FEAT-001"), QStringLiteral("AVI-MIT-001"), QStringLiteral("implements")), QStringLiteral("link implements mit 3"));
        must(ws.addLink(QStringLiteral("BMS-TASK-001"), QStringLiteral("AVI-MIT-001"), QStringLiteral("implements")), QStringLiteral("link implements mit 4"));
        must(ws.addLink(QStringLiteral("MECH-TASK-001"), QStringLiteral("MECH-MIT-001"), QStringLiteral("implements")), QStringLiteral("link implements mit 5"));
        must(ws.addLink(QStringLiteral("BMS-BUG-001"), QStringLiteral("BMS-TASK-001"), QStringLiteral("blocks")), QStringLiteral("link blocks 1"));
        must(ws.addLink(QStringLiteral("BMS-TASK-001"), QStringLiteral("BMS-BUG-001"), QStringLiteral("depends_on")), QStringLiteral("link depends_on 1"));
        must(ws.addLink(QStringLiteral("AVI-FEAT-001"), QStringLiteral("ROV-TASK-001"), QStringLiteral("blocks")), QStringLiteral("link blocks 2"));
        must(ws.addLink(QStringLiteral("ROV-TASK-001"), QStringLiteral("AVI-FEAT-001"), QStringLiteral("depends_on")), QStringLiteral("link depends_on 2"));
        must(ws.addLink(QStringLiteral("BMS-BUG-001"), QStringLiteral("BMS-TC-001"), QStringLiteral("relates_to")), QStringLiteral("link relates_to 1"));
        must(ws.addLink(QStringLiteral("MECH-ECR-001"), QStringLiteral("MECH-REQ-001"), QStringLiteral("affects")), QStringLiteral("link affects ecr 1"));
        must(ws.addLink(QStringLiteral("MECH-ECR-001"), QStringLiteral("ROV-REQ-003"), QStringLiteral("affects")), QStringLiteral("link affects ecr 2"));
        must(ws.addLink(QStringLiteral("MECH-ECR-001"), QStringLiteral("ROV-BLD-002"), QStringLiteral("affects")), QStringLiteral("link affects ecr 3"));
        must(ws.addLink(QStringLiteral("BMS-ECO-001"), QStringLiteral("BMS-REQ-001"), QStringLiteral("affects")), QStringLiteral("link affects eco 1"));
        must(ws.addLink(QStringLiteral("BMS-ECO-001"), QStringLiteral("ROV-FM-001"), QStringLiteral("affects")), QStringLiteral("link affects eco 2"));
        must(ws.addLink(QStringLiteral("BMS-ECO-001"), QStringLiteral("BMS-BLD-002"), QStringLiteral("affects")), QStringLiteral("link affects eco 3"));
        must(ws.addLink(QStringLiteral("BMS-TASK-002"), QStringLiteral("BMS-BUG-001"), QStringLiteral("resolves")), QStringLiteral("link resolves capa 1"));
        must(ws.addLink(QStringLiteral("ROV-BLD-001"), QStringLiteral("ROV-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link build verified_by 1"));
        must(ws.addLink(QStringLiteral("ROV-BLD-001"), QStringLiteral("BMS-BLD-001"), QStringLiteral("relates_to")), QStringLiteral("link build relates_to 1"));
        must(ws.addLink(QStringLiteral("AVI-REQ-003"), QStringLiteral("AVI-TC-002"), QStringLiteral("verified_by")), QStringLiteral("link verified_by sec"));
        must(ws.addLink(QStringLiteral("AVI-TC-002"), QStringLiteral("AVI-REQ-003"), QStringLiteral("verifies")), QStringLiteral("link verifies sil"));
        must(ws.addLink(QStringLiteral("BMS-TC-002"), QStringLiteral("BMS-REQ-001"), QStringLiteral("verifies")), QStringLiteral("link verifies mil 1"));
        must(ws.addLink(QStringLiteral("BMS-TC-002"), QStringLiteral("BMS-REQ-002"), QStringLiteral("verifies")), QStringLiteral("link verifies mil 2"));

        // TestCase & TestExecution outgoing links (including verifies -> FmeaMitigation)
        must(ws.addLink(QStringLiteral("ROV-TC-001"), QStringLiteral("ROV-REQ-001"), QStringLiteral("verifies")), QStringLiteral("link verifies 1"));
        must(ws.addLink(QStringLiteral("ROV-TC-002"), QStringLiteral("ROV-REQ-002"), QStringLiteral("verifies")), QStringLiteral("link verifies 2"));
        must(ws.addLink(QStringLiteral("BMS-TC-001"), QStringLiteral("BMS-REQ-001"), QStringLiteral("verifies")), QStringLiteral("link verifies 3"));
        must(ws.addLink(QStringLiteral("MECH-TC-001"), QStringLiteral("MECH-REQ-001"), QStringLiteral("verifies")), QStringLiteral("link verifies 4"));
        must(ws.addLink(QStringLiteral("BMS-TC-001"), QStringLiteral("BMS-MIT-001"), QStringLiteral("verifies")), QStringLiteral("link verifies mit 1"));
        must(ws.addLink(QStringLiteral("BMS-TC-001"), QStringLiteral("BMS-MIT-002"), QStringLiteral("verifies")), QStringLiteral("link verifies mit 2"));
        must(ws.addLink(QStringLiteral("AVI-TC-001"), QStringLiteral("AVI-MIT-001"), QStringLiteral("verifies")), QStringLiteral("link verifies mit 3"));
        must(ws.addLink(QStringLiteral("BMS-TC-001"), QStringLiteral("BMS-FM-001"), QStringLiteral("tests")), QStringLiteral("link tests 1"));
        must(ws.addLink(QStringLiteral("AVI-TC-001"), QStringLiteral("AVI-FEAT-001"), QStringLiteral("tests")), QStringLiteral("link tests 2"));
        must(ws.addLink(QStringLiteral("BMS-TEX-001"), QStringLiteral("BMS-BUG-001"), QStringLiteral("relates_to")), QStringLiteral("link relates_to 3"));

        // FmeaItem outgoing links
        must(ws.addLink(QStringLiteral("ROV-FM-001"), QStringLiteral("ROV-REQ-002"), QStringLiteral("analyzes")), QStringLiteral("link analyzes 1"));
        must(ws.addLink(QStringLiteral("BMS-FM-001"), QStringLiteral("BMS-REQ-001"), QStringLiteral("analyzes")), QStringLiteral("link analyzes 2"));
        must(ws.addLink(QStringLiteral("AVI-FM-001"), QStringLiteral("AVI-REQ-001"), QStringLiteral("analyzes")), QStringLiteral("link analyzes 3"));
        must(ws.addLink(QStringLiteral("MECH-FM-001"), QStringLiteral("MECH-REQ-002"), QStringLiteral("analyzes")), QStringLiteral("link analyzes 4"));
        must(ws.addLink(QStringLiteral("ROV-FM-003"), QStringLiteral("ROV-REQ-002"), QStringLiteral("analyzes")), QStringLiteral("link analyzes 5"));
        must(ws.addLink(QStringLiteral("AVI-FM-002"), QStringLiteral("AVI-REQ-001"), QStringLiteral("analyzes")), QStringLiteral("link analyzes 6"));
        must(ws.addLink(QStringLiteral("BMS-FM-001"), QStringLiteral("BMS-MIT-001"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 2"));
        must(ws.addLink(QStringLiteral("BMS-FM-001"), QStringLiteral("BMS-MIT-002"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 3"));
        must(ws.addLink(QStringLiteral("AVI-FM-001"), QStringLiteral("AVI-MIT-001"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 4"));
        must(ws.addLink(QStringLiteral("AVI-FM-001"), QStringLiteral("AVI-MIT-002"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 5"));
        must(ws.addLink(QStringLiteral("MECH-FM-001"), QStringLiteral("MECH-MIT-001"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 6"));
        must(ws.addLink(QStringLiteral("ROV-FM-002"), QStringLiteral("ROV-MIT-001"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 7"));
        must(ws.addLink(QStringLiteral("ROV-FM-003"), QStringLiteral("ROV-MIT-002"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 8"));
        must(ws.addLink(QStringLiteral("AVI-FM-002"), QStringLiteral("AVI-MIT-001"), QStringLiteral("mitigated_by")), QStringLiteral("link mitigated_by 9"));
        must(ws.addLink(QStringLiteral("BMS-FM-001"), QStringLiteral("BMS-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link verified_by 5"));

        // FmeaMitigation outgoing links (mitigates -> FmeaItem, implemented_by -> WorkItem, verified_by -> TestCase)
        must(ws.addLink(QStringLiteral("BMS-MIT-001"), QStringLiteral("BMS-FM-001"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 1"));
        must(ws.addLink(QStringLiteral("BMS-MIT-002"), QStringLiteral("BMS-FM-001"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 2"));
        must(ws.addLink(QStringLiteral("AVI-MIT-001"), QStringLiteral("AVI-FM-001"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 3"));
        must(ws.addLink(QStringLiteral("AVI-MIT-001"), QStringLiteral("AVI-FM-002"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 3b"));
        must(ws.addLink(QStringLiteral("AVI-MIT-002"), QStringLiteral("AVI-FM-001"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 4"));
        must(ws.addLink(QStringLiteral("MECH-MIT-001"), QStringLiteral("MECH-FM-001"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 5"));
        must(ws.addLink(QStringLiteral("ROV-MIT-001"), QStringLiteral("ROV-FM-002"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 6"));
        must(ws.addLink(QStringLiteral("ROV-MIT-002"), QStringLiteral("ROV-FM-003"), QStringLiteral("mitigates")), QStringLiteral("link mit mitigates 7"));
        must(ws.addLink(QStringLiteral("BMS-MIT-001"), QStringLiteral("AVI-STORY-001"), QStringLiteral("implemented_by")), QStringLiteral("link mit implemented_by 1"));
        must(ws.addLink(QStringLiteral("BMS-MIT-002"), QStringLiteral("AVI-STORY-001"), QStringLiteral("implemented_by")), QStringLiteral("link mit implemented_by 2"));
        must(ws.addLink(QStringLiteral("AVI-MIT-001"), QStringLiteral("AVI-FEAT-001"), QStringLiteral("implemented_by")), QStringLiteral("link mit implemented_by 3"));
        must(ws.addLink(QStringLiteral("MECH-MIT-001"), QStringLiteral("MECH-TASK-001"), QStringLiteral("implemented_by")), QStringLiteral("link mit implemented_by 4"));
        must(ws.addLink(QStringLiteral("BMS-MIT-001"), QStringLiteral("BMS-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link mit verified_by 1"));
        must(ws.addLink(QStringLiteral("BMS-MIT-002"), QStringLiteral("BMS-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link mit verified_by 2"));
        must(ws.addLink(QStringLiteral("AVI-MIT-001"), QStringLiteral("AVI-TC-001"), QStringLiteral("verified_by")), QStringLiteral("link mit verified_by 3"));

        // Links to BMS-REQ-002 (created BEFORE BMS-REQ-002 is modified -> will become SUSPECT!)
        must(ws.addLink(QStringLiteral("AVI-TC-001"), QStringLiteral("BMS-REQ-002"), QStringLiteral("verifies")), QStringLiteral("suspect-seed link 1"));
        must(ws.addLink(QStringLiteral("BMS-TASK-001"), QStringLiteral("BMS-REQ-002"), QStringLiteral("implements")), QStringLiteral("suspect-seed link 2"));
    }

    // =========================================================================
    // 11. Create Baseline 2: ROV-BL-002 ("PDR Baseline v1.1")
    // =========================================================================
    {
        Baseline bl2 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("ROV-BL-002"),
            QStringLiteral("PDR Baseline v1.1"),
            QStringLiteral("Preliminary Design Review baseline with full subsystem breakdown"),
            QStringLiteral("Dr. Elena Vance"),
            QStringLiteral("phase-b"),
            QStringLiteral("ROV-MS-002"),
            ws.index());
        must(ws.saveBaseline(pRoot, bl2), QStringLiteral("save ROV-BL-002"));
    }

    // =========================================================================
    // 12. Post-BL-002 Edits: Trigger SUSPECT links + BROKEN link + BL-002 vs Live diff
    // =========================================================================
    {
        // Modify BMS-REQ-002 (bumps v1.0 -> v1.1 and statement) -> turns 2 incoming links SUSPECT!
        auto bms2Opt = ws.findRequirementById(QStringLiteral("BMS-REQ-002"));
        must(bms2Opt.has_value(), QStringLiteral("find BMS-REQ-002"));
        Requirement bms2 = *bms2Opt;
        bms2.version = QStringLiteral("1.1");
        bms2.statement = QStringLiteral("Each BMS cell channel SHALL support >= 200 mA passive bleed balancing current at 3.45 V.");
        bms2.acceptanceThreshold = {QStringLiteral("200"), QStringLiteral(">= 200"), QStringLiteral("mA")};
        bms2.comments.append({QStringLiteral("Liam Patel"), QStringLiteral("2026-12-23T14:00:00Z"),
                              QStringLiteral("Increased balancing current from 150 mA to 200 mA after EVT pack drift measurement.")});
        must(ws.saveRequirement(pBms, bms2), QStringLiteral("update BMS-REQ-002"));

        // Add 1 BROKEN link directly on ROV-REQ-003 pointing to non-existent ROV-REQ-999
        auto r3Opt = ws.findRequirementById(QStringLiteral("ROV-REQ-003"));
        must(r3Opt.has_value(), QStringLiteral("find ROV-REQ-003"));
        Requirement r3 = *r3Opt;
        ArtifactLink brokenLink;
        brokenLink.targetId = QStringLiteral("ROV-REQ-999");
        brokenLink.relation = QStringLiteral("relates_to");
        brokenLink.targetVersion = QStringLiteral("1.0");
        r3.links.append(brokenLink);
        must(ws.saveRequirement(pRoot, r3), QStringLiteral("save ROV-REQ-003 with broken link"));

        // Add 1 new post-BL-002 Task so BL-002 vs Live also shows an Added item
        WorkItem postTask;
        postTask.id = QStringLiteral("ROV-TASK-004");
        postTask.workItemType = QStringLiteral("Task");
        postTask.parentId = QStringLiteral("ROV-EPIC-001");
        postTask.summary = QStringLiteral("Audit Post-PDR Suspect Links & Missing Reference ROV-REQ-999");
        postTask.phaseId = QStringLiteral("phase-c");
        postTask.milestoneId = QStringLiteral("ROV-MS-004");
        postTask.discipline = QStringLiteral("Quality");
        postTask.subsystem = QStringLiteral("ControlUnit");
        postTask.status = QStringLiteral("New");
        postTask.priority = QStringLiteral("P2-High");
        postTask.severity = QStringLiteral("Major");
        postTask.sprint = QStringLiteral("Sprint-02-CDR-Prep");
        postTask.storyPoints = 2;
        postTask.wsjf = {5, 8, 5, 1};
        postTask.owner = QStringLiteral("Dr. Elena Vance");
        postTask.estimatedHours = 4.0;
        postTask.remainingHours = 4.0;
        postTask.startDate = QStringLiteral("2026-12-24");
        postTask.dueDate = QStringLiteral("2026-12-30");
        postTask.tags = {QStringLiteral("traceability"), QStringLiteral("audit")};
        must(ws.saveWorkItem(pRoot, postTask), QStringLiteral("save ROV-TASK-004"));
    }

    // =========================================================================
    // 13. Update Lifecycle Phases (pre-a, phase-a, phase-b, phase-c active)
    // =========================================================================
    {
        auto lcOpt = ws.repo().loadLifecycleConfig(pRoot);
        must(lcOpt.has_value(), QStringLiteral("load lifecycle config"));
        LifecycleConfig lc = *lcOpt;
        lc.enabled = true;
        lc.templateName = QStringLiteral("nasa_se");
        lc.currentPhaseId = QStringLiteral("phase-c");
        must(ws.saveLifecycleConfig(pRoot, lc), QStringLiteral("save lifecycle config phase-c"));

        auto phases = ws.repo().loadLifecyclePhases(pRoot);
        must(phases.size() == 7, QStringLiteral("expected 7 nasa_se lifecycle phases"));

        for (auto& ph : phases) {
            if (ph.id == QLatin1String("phase-pre-a")) {
                ph.gateReview.status = QStringLiteral("Completed");
                ph.gateReview.reviewDate = QStringLiteral("2026-10-15");
                ph.gateReview.reviewers = {QStringLiteral("Dr. Elena Vance"), QStringLiteral("Marcus Chen")};
                ph.gateReview.minutesWikiRef = QStringLiteral("index.md");
                for (auto& chk : ph.checklist) {
                    chk.checked = true;
                    chk.owner = QStringLiteral("Dr. Elena Vance");
                    chk.evidenceArtifactId = QStringLiteral("WIKI:architecture/system_overview.md");
                }
                must(ws.saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-pre-a"));
            } else if (ph.id == QLatin1String("phase-a")) {
                ph.gateReview.status = QStringLiteral("PassedWithWaivers");
                ph.gateReview.reviewDate = QStringLiteral("2026-11-18");
                ph.gateReview.reviewers = {QStringLiteral("Dr. Elena Vance"), QStringLiteral("Sofia Almeida"), QStringLiteral("Liam Patel")};
                ph.gateReview.waiverNotes = QStringLiteral("Waiver WVR-01: Thermal chamber margin verification deferred to PDR with interim bench derating.");
                ph.gateReview.minutesWikiRef = QStringLiteral("reviews/pdr_minutes.md");
                for (auto& chk : ph.checklist) {
                    chk.checked = true;
                    chk.owner = QStringLiteral("Sofia Almeida");
                    chk.evidenceArtifactId = QStringLiteral("ROV-BL-001");
                }
                must(ws.saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-a"));
            } else if (ph.id == QLatin1String("phase-b")) {
                ph.gateReview.status = QStringLiteral("ReadyForReview");
                ph.gateReview.reviewDate = QStringLiteral("2026-12-10");
                ph.gateReview.reviewers = {QStringLiteral("Sofia Almeida"), QStringLiteral("Liam Patel"), QStringLiteral("Carlos Mendez")};
                ph.gateReview.minutesWikiRef = QStringLiteral("reviews/pdr_minutes.md");
                for (auto& chk : ph.checklist) {
                    chk.checked = true;
                    chk.owner = QStringLiteral("Liam Patel");
                    chk.evidenceArtifactId = QStringLiteral("ROV-BL-002");
                }
                must(ws.saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-b"));
            } else if (ph.id == QLatin1String("phase-c")) {
                ph.gateReview.status = QStringLiteral("InPreparation");
                ph.gateReview.reviewDate = QStringLiteral("2027-01-20");
                ph.gateReview.reviewers = {QStringLiteral("Dr. Elena Vance"), QStringLiteral("Carlos Mendez")};
                ph.gateReview.minutesWikiRef = QStringLiteral("reviews/pdr_minutes.md");

                QList<PhaseChecklistItem> mixedChecklist;
                mixedChecklist.append({
                    QStringLiteral("CHK-ENT-1"), QStringLiteral("entry"),
                    QStringLiteral("PDR baseline (ROV-BL-002) and interface specs frozen"),
                    true, QStringLiteral("Dr. Elena Vance"), QStringLiteral("Verified at PDR handoff"),
                    QStringLiteral("ROV-BL-002")
                });
                mixedChecklist.append({
                    QStringLiteral("CHK-ENT-2"), QStringLiteral("entry"),
                    QStringLiteral("All Phase B chassis prototype actions closed"),
                    false, QStringLiteral("Carlos Mendez"), QStringLiteral("Pending ECR-014 EPDM gasket"),
                    QStringLiteral("MECH-ECR-001")
                });
                if (!ph.checklist.isEmpty()) {
                    ph.checklist[0].checked = true;
                    ph.checklist[0].owner = QStringLiteral("Sofia Almeida");
                    ph.checklist[0].evidenceArtifactId = QStringLiteral("AVI-SPEC-002");
                    mixedChecklist.append(ph.checklist[0]);
                }
                for (int i = 1; i < ph.checklist.size(); ++i) {
                    ph.checklist[i].checked = false;
                    ph.checklist[i].owner = QStringLiteral("Liam Patel");
                    mixedChecklist.append(ph.checklist[i]);
                }
                ph.checklist = mixedChecklist;
                must(ws.saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-c"));
            }
        }
    }

    // =========================================================================
    // 14. Re-open with a fresh WorkspaceService and verify & print stats
    // =========================================================================
    WorkspaceService verifyWs;
    must(verifyWs.openWorkspace(targetDir, &err), QStringLiteral("Re-open verification failed: %1").arg(err));

    const auto allArtifacts = verifyWs.index().allArtifacts();
    const auto suspectLinks = verifyWs.index().allSuspectLinks();
    int totalLinks = 0;
    int brokenLinks = 0;
    for (const auto& a : allArtifacts) {
        for (const auto& l : verifyWs.index().outgoingLinks(a.id)) {
            ++totalLinks;
            if (l.broken) ++brokenLinks;
        }
    }

    const auto fmeaItems = verifyWs.collectFmeaItems(pRoot, true);
    const auto fmeaMitigations = verifyWs.collectFmeaMitigations(pRoot, true);
    int highApTotal = 0;
    QMap<QString, int> fmeaTypeCounts;
    for (const auto& fi : fmeaItems) {
        if (fi.actionPriority() == QLatin1String("High")) ++highApTotal;
        fmeaTypeCounts[fi.fmeaType] += 1;
    }
    const int unmitigatedHighAp = verifyWs.index().countUnmitigatedHighApFmea(pRoot);

    int totalAttachments = 0;
    for (const auto& a : allArtifacts) {
        totalAttachments += verifyWs.attachmentsForArtifact(a.id).size();
    }

    const auto baselines = verifyWs.repo().loadBaselines(pRoot);
    Baseline bl1, bl2;
    for (const auto& b : baselines) {
        if (b.id == QLatin1String("ROV-BL-001")) bl1 = b;
        if (b.id == QLatin1String("ROV-BL-002")) bl2 = b;
    }
    const auto diff12 = LifecycleService::diffBaselines(bl1, bl2);
    const auto diff2Live = LifecycleService::diffBaselineAgainstCurrent(bl2, verifyWs.index());

    const auto testBuilds = verifyWs.collectTestBuilds(pRoot, true);
    const auto sprintsOut = verifyWs.collectSprints(pRoot, true);
    int indexedTestBuilds = 0;
    int indexedSprints = 0;
    for (const auto& a : allArtifacts) {
        if (a.type == ArtifactType::TestBuild) ++indexedTestBuilds;
        if (a.type == ArtifactType::Sprint) ++indexedSprints;
    }

    // Sanity assertions to guarantee zero silent gaps
    must(testBuilds.size() >= 4 && indexedTestBuilds > 0, QStringLiteral("Expected >= 4 TestBuilds and > 0 in index"));
    must(sprintsOut.size() >= 3 && indexedSprints > 0, QStringLiteral("Expected >= 3 Sprints and > 0 in index"));
    must(suspectLinks.size() >= 2, QStringLiteral("Expected >= 2 suspect links"));
    must(brokenLinks >= 1, QStringLiteral("Expected >= 1 broken link"));
    must(unmitigatedHighAp >= 1, QStringLiteral("Expected >= 1 unmitigated High-AP FMEA item"));
    must(fmeaItems.size() >= 7, QStringLiteral("Expected >= 7 FMEA items across all 5 FMEA types"));
    for (const QString& ft : fmeaTypes()) {
        must(fmeaTypeCounts.value(ft, 0) >= 1,
             QStringLiteral("Expected >= 1 FMEA item of type %1").arg(ft));
    }
    must(fmeaMitigations.size() >= 7, QStringLiteral("Expected >= 7 FMEA mitigations"));
    must(baselines.size() == 2, QStringLiteral("Expected 2 baselines"));
    must(!diff12.items.isEmpty() && !diff2Live.items.isEmpty(), QStringLiteral("Expected non-empty baseline diffs"));

    std::cout << "=== Validation Workspace Seeded Successfully ===\n"
              << "Target Dir:            " << targetDir.toStdString() << "\n"
              << "Subprojects:           " << verifyWs.collectProjectAndSubprojectPaths(pRoot, true).size() << " (including root)\n"
              << "Indexed Artifacts:     " << allArtifacts.size() << "\n"
              << "  RequirementSpecs:    " << verifyWs.collectRequirementSpecs(pRoot, true).size() << "\n"
              << "  Requirements/Heads:  " << verifyWs.collectRequirements(pRoot, true).size() << "\n"
              << "  WorkItems:           " << verifyWs.collectWorkItems(pRoot, true).size() << "\n"
              << "  Sprints:             " << sprintsOut.size() << " (indexed: " << indexedSprints << ")\n"
              << "  Milestones:          " << verifyWs.collectMilestones(pRoot, true).size() << "\n"
              << "  TestSuites:          " << verifyWs.collectTestSuites(pRoot, true).size() << "\n"
              << "  TestCases:           " << verifyWs.collectTestCases(pRoot, true).size() << "\n"
              << "  TestPlans:           " << verifyWs.collectTestPlans(pRoot, true).size() << "\n"
              << "  TestBuilds:          " << testBuilds.size() << " (indexed: " << indexedTestBuilds << ")\n"
              << "  TestExecutions:      " << verifyWs.collectTestExecutions(pRoot, true).size() << "\n"
              << "  FmeaAnalyses:        " << verifyWs.collectFmeaAnalyses(pRoot, true).size() << "\n"
              << "  FmeaItems:           " << fmeaItems.size()
              << " (High AP: " << highApTotal << ", Unmitigated High AP: " << unmitigatedHighAp
              << "; DFMEA=" << fmeaTypeCounts.value(QStringLiteral("DFMEA"))
              << ", PFMEA=" << fmeaTypeCounts.value(QStringLiteral("PFMEA"))
              << ", SFMEA=" << fmeaTypeCounts.value(QStringLiteral("SFMEA"))
              << ", UFMEA=" << fmeaTypeCounts.value(QStringLiteral("UFMEA"))
              << ", SWFMEA=" << fmeaTypeCounts.value(QStringLiteral("SWFMEA")) << ")\n"
              << "  FmeaMitigations:     " << fmeaMitigations.size() << "\n"
              << "  Baselines:           " << baselines.size() << "\n"
              << "Indexed Links:         " << totalLinks << "\n"
              << "  Suspect Links:       " << suspectLinks.size() << "\n"
              << "  Broken Links:        " << brokenLinks << "\n"
              << "Attachments:           " << totalAttachments << "\n"
              << "BL-001 vs BL-002 Diff: " << diff12.items.size() << " changed, " << diff12.unchangedCount << " unchanged\n"
              << "BL-002 vs Live Diff:   " << diff2Live.items.size() << " changed, " << diff2Live.unchangedCount << " unchanged\n";

    return 0;
}
