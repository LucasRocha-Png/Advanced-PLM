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
#include <QLinearGradient>
#include <QMap>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPen>
#include <QPolygonF>
#include <QSet>
#include <QTemporaryDir>
#include <QtMath>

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

// =============================================================================
// Visual Engineering Attachment Generators (7 PNGs + 1 PDF — 100% English)
// =============================================================================

void drawTitleBanner(QPainter& p, int w, const QString& title, const QString& docId) {
    p.setPen(QPen(QColor(30, 41, 59), 2));
    p.drawRect(10, 10, w - 20, p.device()->height() - 20);
    p.fillRect(12, 12, w - 24, 52, QColor(15, 23, 42));
    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 13, QFont::Bold));
    p.drawText(QRect(24, 16, w - 260, 44), Qt::AlignVCenter | Qt::AlignLeft, title);
    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.drawText(QRect(w - 230, 16, 206, 44), Qt::AlignVCenter | Qt::AlignRight, docId);
}

void drawBox(QPainter& p, const QRect& r, const QColor& fill, const QColor& border,
             const QString& title, const QString& sub) {
    p.setPen(QPen(border, 2));
    p.setBrush(fill);
    p.drawRoundedRect(r, 7, 7);
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 10, QFont::Bold));
    p.drawText(r.adjusted(6, 6, -6, -28), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, title);
    p.setPen(QColor(51, 65, 85));
    p.setFont(QFont(QStringLiteral("Sans"), 8));
    p.drawText(r.adjusted(6, 30, -6, -4), Qt::AlignCenter | Qt::TextWordWrap, sub);
}

bool generateHvLvArchitecturePng(const QString& outPath) {
    QImage img(1040, 580, QImage::Format_ARGB32);
    img.fill(QColor(248, 250, 252));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.setPen(QPen(QColor(226, 232, 240), 1));
    for (int x = 0; x < 1040; x += 40) p.drawLine(x, 0, x, 580);
    for (int y = 0; y < 580; y += 40) p.drawLine(0, y, 1040, y);

    drawTitleBanner(p, 1040,
                    QStringLiteral("FSAE-EV 2027 — 400V HV Tractive & 24V LV / CAN-FD System Architecture"),
                    QStringLiteral("DOC: FSAE-ARCH-001 Rev C"));

    p.setPen(QPen(QColor(234, 88, 12), 2, Qt::DashLine));
    p.setBrush(QColor(255, 247, 237, 175));
    p.drawRoundedRect(32, 82, 976, 180, 10, 10);
    p.setPen(QColor(194, 65, 12));
    p.setFont(QFont(QStringLiteral("Sans"), 9, QFont::Bold));
    p.drawText(48, 102, QStringLiteral("HV TRACTIVE SYSTEM ZONE (400 V DC / 80 kW MAX — ORANGE SHIELDED CABLE + HVIL)"));

    drawBox(p, QRect(50, 118, 255, 120), QColor(254, 243, 199), QColor(217, 119, 6),
            QStringLiteral("400V HV Accumulator (ACC)"),
            QStringLiteral("96S4P / 6 Segments <= 120V\nEnergy <= 6.0 MJ / CFRP-Al Box\nHVD + Fuses + BMS Slaves"));
    drawBox(p, QRect(385, 118, 260, 120), QColor(254, 226, 226), QColor(220, 38, 38),
            QStringLiteral("AIR+ / AIR- & Precharge (PRC)"),
            QStringLiteral("Precharge >= 90% Vbus\nDischarge < 60V in <= 5 s\nBender IR155 IMD (>= 500 Ohm/V)"));
    drawBox(p, QRect(725, 118, 260, 120), QColor(255, 237, 213), QColor(234, 88, 12),
            QStringLiteral("Motors & SiC Inverters (MOT)"),
            QStringLiteral("Dual SiC Inverter 400V / 80 kW\nDistilled Water Liquid Cooling\nRadlok / HVP800 HVIL Plugs"));

    p.setPen(QPen(QColor(37, 99, 235), 2, Qt::DashLine));
    p.setBrush(QColor(239, 246, 255, 175));
    p.drawRoundedRect(32, 300, 976, 210, 10, 10);
    p.setPen(QColor(29, 78, 216));
    p.setFont(QFont(QStringLiteral("Sans"), 9, QFont::Bold));
    p.drawText(48, 320, QStringLiteral("LOW-VOLTAGE SYSTEM ZONE (24 V DC GALVANICALLY ISOLATED — DEUTSCH/MOLEX HARNESS)"));

    drawBox(p, QRect(50, 340, 265, 145), QColor(220, 252, 231), QColor(22, 163, 74),
            QStringLiteral("EV Safety & 24V SDC (SAF)"),
            QStringLiteral("24V LiFePO4 LV Battery\nBOTS + Inertia + 3x E-Stop\nAnalog BSPD + TSAL + RTDS\nBMS Master + IMD Latch"));
    drawBox(p, QRect(385, 340, 260, 145), QColor(219, 234, 254), QColor(37, 99, 235),
            QStringLiteral("STM32H7 VCU & Controls (ECU)"),
            QStringLiteral("FreeRTOS 1 kHz / CAN-FD 1 Mbps\nTorque Vectoring + TC + Regen\nAPPS/BSE EV.4.7 + 4x Wheel\nDRS Flap & Steering Angle"));
    drawBox(p, QRect(725, 340, 260, 145), QColor(237, 233, 254), QColor(124, 58, 237),
            QStringLiteral("DAQ & Telemetry (DAQ)"),
            QStringLiteral("1 kHz CAN-FD SD Datalogger\n20 Hz GPS + 6-DoF IMU\nStrain Gauges + Susp. Pots\nRF/4G Telemetry + OLED Dash"));

    p.setPen(QPen(QColor(234, 88, 12), 4));
    p.drawLine(305, 178, 385, 178);
    p.drawLine(645, 178, 725, 178);

    p.setPen(QPen(QColor(220, 38, 38), 2.5));
    p.drawLine(182, 340, 182, 282);
    p.drawLine(182, 282, 515, 282);
    p.drawLine(515, 282, 515, 238);

    p.setPen(QPen(QColor(124, 58, 237), 2.5));
    p.drawLine(315, 412, 385, 412);
    p.drawLine(645, 412, 725, 412);
    p.drawLine(515, 340, 515, 290);
    p.drawLine(515, 290, 855, 290);
    p.drawLine(855, 290, 855, 238);

    p.setFont(QFont(QStringLiteral("Sans"), 8, QFont::Bold));
    p.setPen(QColor(194, 65, 12));
    p.drawText(312, 168, QStringLiteral("400V DC"));
    p.drawText(652, 168, QStringLiteral("400V/220A"));
    p.setPen(QColor(185, 28, 28));
    p.drawText(215, 276, QStringLiteral("24V SDC -> AIR+ / AIR- Coils"));
    p.setPen(QColor(109, 40, 217));
    p.drawText(575, 284, QStringLiteral("Isolated 1 Mbps CAN-FD (isoSPI / Inv-CAN)"));

    p.setPen(QColor(71, 85, 105));
    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.drawText(32, 548, QStringLiteral("FSAE Electric 2027 | Galvanic Isolation >= 2.5 kVrms | Target Curb Mass <= 215 kg | Max Power EV.2.2 <= 80 kW"));
    p.end();
    return img.save(outPath, "PNG");
}

bool generateShutdownCircuitPng(const QString& outPath) {
    QImage img(1040, 520, QImage::Format_ARGB32);
    img.fill(QColor(248, 250, 252));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    drawTitleBanner(p, 1040,
                    QStringLiteral("FSAE-EV 2027 — Shutdown Circuit (SDC EV.6 / T.7) — 24V Series Fail-Safe Chain"),
                    QStringLiteral("DOC: SDC-SCH-001 Rev C"));

    const QStringList topNodes = {
        QStringLiteral("24V LV\n5A Fuse"),
        QStringLiteral("BOTS\n(T.7.3)"),
        QStringLiteral("Inertia\nSwitch"),
        QStringLiteral("Left\nE-Stop"),
        QStringLiteral("Right\nE-Stop"),
        QStringLiteral("Cockpit\nE-Stop"),
        QStringLiteral("Accum.\nHVIL")
    };
    const QStringList botNodes = {
        QStringLiteral("AIR+ / AIR-\nCoils & GND"),
        QStringLiteral("Precharge\nRelay"),
        QStringLiteral("TSMS\n(EV.6.1)"),
        QStringLiteral("BSPD\nLatch"),
        QStringLiteral("IMD IR155\nLatch"),
        QStringLiteral("BMS/AMS\nLatch"),
        QStringLiteral("Inverter\nHVIL")
    };

    const int startX = 46, boxW = 114, boxH = 68, gap = 24;
    for (int i = 0; i < topNodes.size(); ++i) {
        const int x = startX + i * (boxW + gap);
        drawBox(p, QRect(x, 120, boxW, boxH),
                (i == 0) ? QColor(220, 252, 231) : QColor(254, 226, 226),
                (i == 0) ? QColor(22, 163, 74) : QColor(220, 38, 38),
                topNodes[i], QStringLiteral("NC Series"));
        if (i + 1 < topNodes.size()) {
            p.setPen(QPen(QColor(185, 28, 28), 3));
            p.drawLine(x + boxW, 154, x + boxW + gap, 154);
        }
    }

    const int rightX = startX + 6 * (boxW + gap) + boxW / 2;
    p.setPen(QPen(QColor(185, 28, 28), 3));
    p.drawLine(rightX, 188, rightX, 265);

    for (int i = 0; i < botNodes.size(); ++i) {
        const int x = startX + i * (boxW + gap);
        drawBox(p, QRect(x, 265, boxW, boxH),
                (i == 0 || i == 1) ? QColor(254, 243, 199) : QColor(219, 234, 254),
                (i == 0 || i == 1) ? QColor(217, 119, 6) : QColor(37, 99, 235),
                botNodes[i], (i == 0) ? QStringLiteral("Open <= 15ms") : QStringLiteral("Non-Prog."));
        if (i + 1 < botNodes.size()) {
            p.setPen(QPen(QColor(185, 28, 28), 3));
            p.drawLine(x + boxW, 299, x + boxW + gap, 299);
        }
    }

    drawBox(p, QRect(46, 378, 948, 96), QColor(241, 245, 249), QColor(71, 85, 105),
            QStringLiteral("Hardware TSAL Logic (EV.4.10) & Active Discharge (EV.6.6)"),
            QStringLiteral("TSAL Steady Green: HV Bus < 60V DC and all AIRs open  |  TSAL Flashing Red (2-5 Hz): HV Bus >= 60V DC\n"
                           "BMS, IMD, and BSPD latches are 100% non-programmable hardware (manual protected reset only after ESO inspection)."));
    p.end();
    return img.save(outPath, "PNG");
}

bool generateFormboardHarnessPng(const QString& outPath) {
    QImage img(1040, 560, QImage::Format_ARGB32);
    img.fill(QColor(254, 252, 232));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.setPen(QPen(QColor(217, 119, 6, 60), 1));
    for (int x = 0; x < 1040; x += 40) p.drawLine(x, 0, x, 560);
    for (int y = 0; y < 560; y += 40) p.drawLine(0, y, 1040, y);

    drawTitleBanner(p, 1040,
                    QStringLiteral("LV Wiring Harness — 1:1 Formboard (Nailboard) & Deutsch / Molex Connectors"),
                    QStringLiteral("DOC: FRB-LAY-001 Rev B"));

    p.setPen(QPen(QColor(30, 41, 59), 10, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(140, 290, 900, 290);
    p.setPen(QPen(QColor(37, 99, 235), 6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(210, 290, 210, 140);
    p.drawLine(210, 290, 210, 430);
    p.drawLine(450, 290, 450, 145);
    p.drawLine(450, 290, 450, 435);
    p.drawLine(720, 290, 720, 140);
    p.drawLine(720, 290, 720, 430);

    p.setBrush(QColor(100, 116, 139));
    p.setPen(Qt::black);
    for (int x : {160, 210, 330, 450, 585, 720, 860}) {
        p.drawEllipse(QPoint(x, 276), 4, 4);
        p.drawEllipse(QPoint(x, 304), 4, 4);
    }

    drawBox(p, QRect(44, 248, 125, 84), Qt::white, QColor(37, 99, 235),
            QStringLiteral("J3-PEDAL"), QStringLiteral("Deutsch DT12\nAPPS1/2 + BSE\nBOTS + FL/FR Whl"));
    drawBox(p, QRect(140, 92, 160, 72), Qt::white, QColor(22, 163, 74),
            QStringLiteral("J7-SUSP-F"), QStringLiteral("DTM04-6P\nFL/FR Lin. Pot + SG"));
    drawBox(p, QRect(140, 418, 165, 76), Qt::white, QColor(22, 163, 74),
            QStringLiteral("J2-DASH / STEER"), QStringLiteral("Deutsch AS16\nOLED + Steer Angle"));
    drawBox(p, QRect(365, 92, 185, 76), Qt::white, QColor(124, 58, 237),
            QStringLiteral("J1-VCU (STM32H7)"), QStringLiteral("Molex MX150 2x20\nCAN1/2 + IO + PWM"));
    drawBox(p, QRect(365, 418, 185, 76), Qt::white, QColor(220, 38, 38),
            QStringLiteral("J8-SDC / BSPD"), QStringLiteral("Deutsch DT06-12S\nE-Stops + RTDS + TSMS"));
    drawBox(p, QRect(635, 92, 185, 76), Qt::white, QColor(2, 132, 199),
            QStringLiteral("J6-DAQ / TELEM"), QStringLiteral("DTM04-12P\n20Hz GPS + IMU + 4G"));
    drawBox(p, QRect(635, 418, 185, 76), Qt::white, QColor(217, 119, 6),
            QStringLiteral("J4-BMS / IMD"), QStringLiteral("DT04-8P + isoSPI\nBMS/IMD Latch + TSAL"));
    drawBox(p, QRect(855, 248, 150, 84), Qt::white, QColor(234, 88, 12),
            QStringLiteral("J5-INV / REAR"), QStringLiteral("Molex MX150 16p\nInverter LV + DRS\nRL/RR Whl + Pump"));

    p.setPen(QColor(71, 85, 105));
    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.drawText(34, 532, QStringLiteral("1:1 Scale (Main Trunk Length: 2,380 mm) | MIL-W-22759/32 Tefzel AWG16-22 | Raychem DR-25 + Continuity <= 0.15 Ohm"));
    p.end();
    return img.save(outPath, "PNG");
}

bool generateAeroCfdMapPng(const QString& outPath) {
    QImage img(1040, 520, QImage::Format_ARGB32);
    img.fill(QColor(15, 23, 42));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    drawTitleBanner(p, 1040,
                    QStringLiteral("FSAE-EV 2027 Aerodynamics — CFD Cp / Downforce Map @ 20 m/s (STAR-CCM+)"),
                    QStringLiteral("DOC: CFD-MAP-027 Rev C"));

    const QRect domain(40, 84, 830, 350);
    p.fillRect(domain, QColor(30, 41, 59));
    p.setPen(QPen(QColor(100, 116, 139), 1.5));
    p.drawRect(domain);

    QLinearGradient underGrad(120, 380, 740, 380);
    underGrad.setColorAt(0.0, QColor(56, 189, 248, 190));
    underGrad.setColorAt(0.5, QColor(37, 99, 235, 220));
    underGrad.setColorAt(1.0, QColor(99, 102, 241, 180));
    p.setPen(Qt::NoPen);
    p.setBrush(underGrad);
    p.drawRoundedRect(100, 370, 670, 34, 10, 10);

    p.setBrush(QColor(239, 68, 68, 175));
    p.drawEllipse(QRect(95, 310, 120, 65));
    p.drawEllipse(QRect(650, 130, 155, 85));

    p.setPen(QPen(QColor(148, 163, 184, 150), 1.5));
    for (int y = 120; y <= 360; y += 35) {
        QPolygonF line;
        for (int x = 50; x <= 860; x += 20) {
            const double lift = (x > 220 && x < 700) ? -22.0 * qSin((x - 220) * M_PI / 480.0) : 0.0;
            line << QPointF(x, y + lift);
        }
        p.drawPolyline(line);
    }

    p.setPen(QPen(Qt::white, 2.5));
    p.setBrush(QColor(51, 65, 85));
    QPolygonF body;
    body << QPointF(165, 350) << QPointF(340, 295) << QPointF(425, 235)
         << QPointF(540, 235) << QPointF(680, 285) << QPointF(715, 365) << QPointF(165, 365);
    p.drawPolygon(body);

    p.setBrush(QColor(245, 158, 11));
    p.drawRoundedRect(95, 348, 80, 16, 4, 4);
    p.drawRoundedRect(120, 326, 62, 14, 4, 4);
    p.drawRoundedRect(665, 190, 110, 18, 4, 4);
    p.setBrush(QColor(34, 197, 94));
    p.drawRoundedRect(700, 152, 85, 16, 4, 4);

    p.setPen(QPen(QColor(56, 189, 248), 3));
    p.drawLine(610, 365, 760, 325);

    p.setBrush(QColor(15, 23, 42));
    p.setPen(QPen(QColor(203, 213, 225), 3));
    p.drawEllipse(QPoint(255, 372), 42, 42);
    p.drawEllipse(QPoint(635, 372), 42, 42);

    QLinearGradient cpBar(900, 100, 900, 410);
    cpBar.setColorAt(0.0, QColor(239, 68, 68));
    cpBar.setColorAt(0.35, QColor(250, 204, 21));
    cpBar.setColorAt(0.65, QColor(34, 197, 94));
    cpBar.setColorAt(1.0, QColor(37, 99, 235));
    p.setPen(QPen(Qt::white, 1));
    p.setBrush(cpBar);
    p.drawRect(900, 100, 28, 310);

    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 9, QFont::Bold));
    p.drawText(936, 110, QStringLiteral("+1.0 Cp"));
    p.drawText(936, 258, QStringLiteral(" 0.0 Cp"));
    p.drawText(936, 410, QStringLiteral("-3.2 Cp"));

    p.setFont(QFont(QStringLiteral("Sans"), 10, QFont::Bold));
    p.setPen(QColor(56, 189, 248));
    p.drawText(42, 466, QStringLiteral("Downforce @ 20 m/s: 965 N (CL*A = 3.94 m^2)  |  Drag: 314 N (CD*A = 1.28 m^2)  |  L/D = 3.07"));
    p.setPen(QColor(74, 222, 128));
    p.drawText(42, 492, QStringLiteral("Aero Balance: 46.2% Front / 53.8% Rear  |  DRS Open: -24.5% Drag  |  Radiator Sidepods: 0.49 kg/s"));
    p.end();
    return img.save(outPath, "PNG");
}

bool generateSuspensionKinematicsPng(const QString& outPath) {
    QImage img(1040, 520, QImage::Format_ARGB32);
    img.fill(QColor(248, 250, 252));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    drawTitleBanner(p, 1040,
                    QStringLiteral("Vehicle Dynamics — Front Double Wishbone + Pushrod Kinematics & Camber Curve"),
                    QStringLiteral("DOC: KIN-GEO-001 Rev B"));

    // Left panel: Front View Double Wishbone + Pushrod / Bellcrank
    const QRect leftBox(32, 82, 500, 390);
    p.setPen(QPen(QColor(148, 163, 184), 1.5));
    p.setBrush(Qt::white);
    p.drawRect(leftBox);

    // Ground plane
    p.setPen(QPen(QColor(71, 85, 105), 2));
    p.drawLine(52, 420, 512, 420);

    // Chassis bulkhead
    p.setBrush(QColor(226, 232, 240));
    p.setPen(QPen(QColor(30, 41, 59), 2));
    p.drawRect(220, 195, 125, 175);
    p.setFont(QFont(QStringLiteral("Sans"), 8, QFont::Bold));
    p.drawText(QRect(220, 255, 125, 40), Qt::AlignCenter, QStringLiteral("4130 Front\nBulkhead"));

    // Left & right tires
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(64, 225, 58, 195, 8, 8);
    p.drawRoundedRect(442, 225, 58, 195, 8, 8);

    // Wishbones (blue)
    p.setPen(QPen(QColor(37, 99, 235), 3.5));
    p.drawLine(122, 260, 220, 238); // Upper L
    p.drawLine(122, 378, 220, 365); // Lower L
    p.drawLine(442, 260, 345, 238); // Upper R
    p.drawLine(442, 378, 345, 365); // Lower R

    // Pushrods & bellcranks (orange)
    p.setPen(QPen(QColor(234, 88, 12), 3));
    p.drawLine(132, 374, 242, 192);
    p.drawLine(432, 374, 323, 192);
    p.setPen(QPen(QColor(22, 163, 74), 3));
    p.drawLine(242, 192, 323, 192); // Coilover/ARB

    // Roll Center marker
    p.setBrush(QColor(220, 38, 38));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPoint(282, 392), 6, 6);
    p.setPen(QColor(185, 28, 28));
    p.setFont(QFont(QStringLiteral("Sans"), 8, QFont::Bold));
    p.drawText(294, 396, QStringLiteral("RC Height = 28 mm"));

    // Right panel: Camber Gain vs Wheel Travel Graph
    const QRect rightBox(556, 82, 452, 390);
    p.setPen(QPen(QColor(148, 163, 184), 1.5));
    p.setBrush(Qt::white);
    p.drawRect(rightBox);

    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 10, QFont::Bold));
    p.drawText(576, 110, QStringLiteral("Camber Angle (deg) vs Bump/Rebound Travel (mm)"));

    p.setPen(QPen(QColor(226, 232, 240), 1));
    for (int x = 606; x <= 976; x += 60) p.drawLine(x, 130, x, 410);
    for (int y = 130; y <= 410; y += 56) p.drawLine(606, y, 976, y);

    p.setPen(QPen(QColor(71, 85, 105), 1.5));
    p.drawLine(606, 270, 976, 270);
    p.drawLine(791, 130, 791, 410);

    // Camber curve (front = blue, rear = green)
    p.setPen(QPen(QColor(37, 99, 235), 3));
    QPolygonF frontCurve;
    for (int i = -30; i <= 30; i += 3) {
        const double x = 791.0 + i * 5.8;
        const double camber = -1.5 - 0.048 * i - 0.0004 * i * i;
        const double y = 270.0 - camber * 34.0;
        frontCurve << QPointF(x, y);
    }
    p.drawPolyline(frontCurve);

    p.setPen(QPen(QColor(22, 163, 74), 2.5, Qt::DashLine));
    QPolygonF rearCurve;
    for (int i = -30; i <= 30; i += 3) {
        const double x = 791.0 + i * 5.8;
        const double camber = -1.2 - 0.036 * i;
        const double y = 270.0 - camber * 34.0;
        rearCurve << QPointF(x, y);
    }
    p.drawPolyline(rearCurve);

    p.setFont(QFont(QStringLiteral("Sans"), 8));
    p.setPen(QColor(37, 99, 235));
    p.drawText(616, 442, QStringLiteral("Front: -1.5 deg static | Camber Gain -0.82 deg/deg | Bump Steer 0.06 deg"));
    p.setPen(QColor(22, 163, 74));
    p.drawText(616, 460, QStringLiteral("Rear: -1.2 deg static | Motion Ratio 1.05 | Ackermann 75% (STRG-REQ-001)"));

    p.setPen(QColor(71, 85, 105));
    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.drawText(32, 498, QStringLiteral("Track: 1,220 mm Front / 1,190 mm Rear | Wheelbase: 1,550 mm | Tires: Hoosier 16x7.5-10 R20 (TTC MF6.1)"));
    p.end();
    return img.save(outPath, "PNG");
}

bool generateTrackReconstructionPng(const QString& outPath) {
    QImage img(1040, 520, QImage::Format_ARGB32);
    img.fill(QColor(15, 23, 42));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    drawTitleBanner(p, 1040,
                    QStringLiteral("DAQ Track Reconstruction — 20 Hz GPS + 6-DoF IMU Autocross Map & G-G Diagram"),
                    QStringLiteral("DOC: TRK-EKF-001 Rev A"));

    // Left: Track map colored by speed
    const QRect mapBox(34, 82, 560, 385);
    p.fillRect(mapBox, QColor(30, 41, 59));
    p.setPen(QPen(QColor(100, 116, 139), 1.5));
    p.drawRect(mapBox);

    QPolygonF track;
    for (int i = 0; i <= 120; ++i) {
        const double t = (i / 120.0) * 2.0 * M_PI;
        const double x = 314.0 + 210.0 * qCos(t) + 45.0 * qSin(3.0 * t);
        const double y = 274.0 + 130.0 * qSin(t) + 32.0 * qCos(2.0 * t);
        track << QPointF(x, y);
    }
    for (int i = 0; i + 1 < track.size(); ++i) {
        const double spdNorm = 0.5 + 0.5 * qSin(i * 0.16);
        const QColor col = QColor::fromHsv(static_cast<int>(130.0 * spdNorm), 220, 245);
        p.setPen(QPen(col, 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(track[i], track[i + 1]);
    }
    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 9, QFont::Bold));
    p.drawText(50, 106, QStringLiteral("Autocross 1.18 km Lap (Simulated 52.4 s | Max Speed 108 km/h | 20 Hz EKF)"));

    // Right: G-G Friction Circle
    const QRect ggBox(616, 82, 390, 385);
    p.fillRect(ggBox, QColor(30, 41, 59));
    p.setPen(QPen(QColor(100, 116, 139), 1.5));
    p.drawRect(ggBox);

    const QPoint center(811, 278);
    p.setPen(QPen(QColor(71, 85, 105), 1, Qt::DashLine));
    p.drawEllipse(center, 65, 65);
    p.drawEllipse(center, 130, 130);
    p.drawLine(646, 278, 976, 278);
    p.drawLine(811, 128, 811, 428);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(56, 189, 248, 190));
    for (int i = 0; i < 180; ++i) {
        const double a = i * 0.21;
        const double r = 45.0 + 82.0 * qAbs(qSin(i * 0.37));
        const int px = center.x() + static_cast<int>(r * qCos(a));
        const int py = center.y() + static_cast<int>(r * 0.92 * qSin(a));
        p.drawEllipse(QPoint(px, py), 3, 3);
    }

    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 9, QFont::Bold));
    p.drawText(632, 106, QStringLiteral("G-G Friction Circle (2.05g Lat / 1.92g Brake)"));
    p.setPen(QColor(148, 163, 184));
    p.setFont(QFont(QStringLiteral("Sans"), 8));
    p.drawText(820, 144, QStringLiteral("+2.0g Accel"));
    p.drawText(820, 424, QStringLiteral("-2.0g Brake"));

    p.setPen(QColor(74, 222, 128));
    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.drawText(34, 496, QStringLiteral("Sensor Fusion: u-blox M10 20 Hz GNSS + ICM-42688-P 200 Hz IMU | Logged to Industrial SD @ 1 kHz (LOG-REQ-001)"));
    p.end();
    return img.save(outPath, "PNG");
}

bool generateSdcOscilloscopePng(const QString& outPath) {
    QImage img(920, 460, QImage::Format_ARGB32);
    img.fill(QColor(15, 23, 42));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.setPen(QPen(QColor(51, 65, 85), 1, Qt::DotLine));
    for (int x = 64; x <= 864; x += 80) p.drawLine(x, 54, x, 384);
    for (int y = 54; y <= 384; y += 33) p.drawLine(64, y, 864, y);
    p.setPen(QPen(QColor(148, 163, 184), 1.5));
    p.drawRect(64, 54, 800, 330);

    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 11, QFont::Bold));
    p.drawText(64, 34, QStringLiteral("SDC-TEX-001 Scope Capture: 24V SDC Trip + 400V HV Bus Discharge (<60V in 1.82 s)"));

    p.setPen(QPen(QColor(251, 146, 60), 2.5));
    QPolygonF ch1;
    for (int i = 0; i <= 160; ++i) {
        const double x = 64 + i * 5.0;
        double y = 84.0;
        if (x > 224.0) {
            const double t = (x - 224.0) / 145.0;
            y = 364.0 - 280.0 * qExp(-t * 1.15);
        }
        ch1 << QPointF(x, y);
    }
    p.drawPolyline(ch1);

    p.setPen(QPen(QColor(239, 68, 68), 1.5, Qt::DashLine));
    p.drawLine(64, 322, 864, 322);
    p.setFont(QFont(QStringLiteral("Sans"), 8));
    p.drawText(760, 316, QStringLiteral("60 V DC (EV.6.6)"));

    p.setPen(QPen(QColor(250, 204, 21), 2.5));
    QPolygonF ch2;
    ch2 << QPointF(64, 220) << QPointF(216, 220) << QPointF(218, 364) << QPointF(864, 364);
    p.drawPolyline(ch2);

    p.setPen(QPen(QColor(74, 222, 128), 2.2));
    QPolygonF ch3;
    ch3 << QPointF(64, 364) << QPointF(465, 364) << QPointF(467, 290) << QPointF(864, 290);
    p.drawPolyline(ch3);

    p.setFont(QFont(QStringLiteral("Sans"), 9));
    p.setPen(QColor(251, 146, 60));
    p.drawText(64, 412, QStringLiteral("CH1: HV Bus 398V -> 58V in 1.82 s (PASS <= 5.0 s)"));
    p.setPen(QColor(250, 204, 21));
    p.drawText(410, 412, QStringLiteral("CH2: 24V SDC -> 0V (AIR Open = 22.4 ms FAIL > 15 ms)"));
    p.setPen(QColor(74, 222, 128));
    p.drawText(64, 438, QStringLiteral("CH3: TSAL Steady Green active below 60V (Zero Re-bounce | Build: Bench-EVT-v1)"));
    p.end();
    return img.save(outPath, "PNG");
}

bool generateSesDatasheetPdf(const QString& outPath) {
    QPdfWriter writer(outPath);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(150);
    writer.setTitle(QStringLiteral("FSAE-EV 2027 — Structural Equivalency Spreadsheet (SES) & 4130 Spaceframe Summary"));

    QPainter p(&writer);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int pageW = writer.width();

    p.fillRect(0, 0, pageW, 130, QColor(15, 23, 42));
    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Sans"), 16, QFont::Bold));
    p.drawText(QRect(45, 20, pageW - 90, 48), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("FSAE-EV 2027 — SES & SAE 4130 TUBULAR SPACEFRAME SUMMARY"));
    p.setFont(QFont(QStringLiteral("Sans"), 10));
    p.drawText(QRect(45, 74, pageW - 90, 36), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Doc: CHS-SES-2027 Rev C  |  Ref: CHS-REQ-001 / IAT-REQ-001  |  Standard: FSAE Rules T.3 / EV.5.5"));

    int y = 175;
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 13, QFont::Bold));
    p.drawText(45, y, QStringLiteral("1. SES Structural Qualification, Impact Attenuator & Accumulator Mounts"));
    y += 28;

    struct Row { QString param; QString spec; QString status; };
    const QList<Row> rows = {
        {QStringLiteral("Main & Front Hoop"), QStringLiteral("SAE 4130 25.4 x 2.41 mm (T.3.2)"), QStringLiteral("Mill Cert #4130-US88")},
        {QStringLiteral("Impact Attenuator (IA/AIP)"), QStringLiteral("Al 5052 Honeycomb, <=20g avg / <=40g peak, >=7300 J"), QStringLiteral("Drop Test: 16.8g avg / 31.2g peak")},
        {QStringLiteral("FEA Torsional Rigidity"), QStringLiteral(">= 2,800 N*m/deg (Frame Mass <= 31 kg)"), QStringLiteral("3,140 N*m/deg (29.4 kg CAD)")},
        {QStringLiteral("HV Accumulator Mounts"), QStringLiteral("20g Long / 20g Lat / 40g Vert (EV.5.5)"), QStringLiteral("8x M8 Grade 10.9 — FoS 2.18")},
        {QStringLiteral("Firewall & TIG Welding"), QStringLiteral("Al 6061 1.5 mm + Nomex UL94-V0 / AWS D17.1"), QStringLiteral("In Progress on TIG Jig")}
    };

    const int col1 = 45, col2 = 340, col3 = 740, rowH = 44, tblW = pageW - 90;
    p.fillRect(col1, y, tblW, rowH, QColor(226, 232, 240));
    p.setPen(QPen(QColor(100, 116, 139), 1));
    p.drawRect(col1, y, tblW, rowH);
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 10, QFont::Bold));
    p.drawText(col1 + 10, y + 28, QStringLiteral("Structural Element"));
    p.drawText(col2 + 10, y + 28, QStringLiteral("FSAE 2027 Requirement"));
    p.drawText(col3 + 10, y + 28, QStringLiteral("Verification Evidence"));
    y += rowH;

    p.setFont(QFont(QStringLiteral("Sans"), 9));
    for (int i = 0; i < rows.size(); ++i) {
        if (i % 2 == 1) p.fillRect(col1, y, tblW, rowH, QColor(248, 250, 252));
        p.setPen(QPen(QColor(148, 163, 184), 1));
        p.drawRect(col1, y, tblW, rowH);
        p.setPen(QColor(30, 41, 59));
        p.drawText(col1 + 10, y + 28, rows[i].param);
        p.drawText(col2 + 10, y + 28, rows[i].spec);
        p.drawText(col3 + 10, y + 28, rows[i].status);
        y += rowH;
    }

    y += 55;
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 13, QFont::Bold));
    p.drawText(45, y, QStringLiteral("2. SAE 4130 Tubular Spaceframe & 400V Accumulator Bay Envelope"));
    y += 30;

    const QRect frameBox(110, y + 20, pageW - 220, 240);
    p.setPen(QPen(QColor(37, 99, 235), 3));
    p.setBrush(QColor(239, 246, 255));
    p.drawRect(frameBox);
    p.setPen(QPen(QColor(37, 99, 235), 2));
    p.drawLine(frameBox.topLeft(), frameBox.bottomRight());
    p.drawLine(frameBox.bottomLeft(), frameBox.topRight());
    const QRect accBay(frameBox.right() - 280, frameBox.top() + 35, 240, 170);
    p.setPen(QPen(QColor(234, 88, 12), 2.5));
    p.setBrush(QColor(255, 237, 213, 210));
    p.drawRect(accBay);
    p.setPen(QColor(15, 23, 42));
    p.setFont(QFont(QStringLiteral("Sans"), 10, QFont::Bold));
    p.drawText(accBay, Qt::AlignCenter, QStringLiteral("HV Accumulator Bay\n20g/20g/40g Mounts\nAl + UL94-V0 Firewall"));

    p.end();
    return QFileInfo(outPath).size() > 0;
}

// =============================================================================
// Fast Batch Helpers (writes directly to RepositoryManager, zero O(N^2) rebuild)
// =============================================================================

bool addLinkFast(WorkspaceService& ws, const QString& sourceId, const QString& targetId, const QString& relation) {
    const auto src = ws.index().findArtifact(sourceId);
    if (!src) {
        std::cerr << "Missing sourceId for link: " << sourceId.toStdString() << std::endl;
        return false;
    }
    const auto tgt = ws.index().findArtifact(targetId);
    if (!tgt) {
        std::cerr << "Missing targetId for link: " << targetId.toStdString() << std::endl;
        return false;
    }
    const auto allowedRels = allowedLinkRelationsFor(src->type);
    if (!allowedRels.contains(relation)) {
        std::cerr << "Invalid relation '" << relation.toStdString() << "' for source "
                  << sourceId.toStdString() << std::endl;
        return false;
    }
    const auto allowedTargets = allowedTargetTypesFor(src->type, relation);
    if (!allowedTargets.contains(tgt->type)) {
        std::cerr << "Invalid target type for " << sourceId.toStdString() << " -["
                  << relation.toStdString() << "]-> " << targetId.toStdString() << std::endl;
        return false;
    }

    auto appendUnique = [&](QList<ArtifactLink>& links) {
        for (const auto& l : links) {
            if (l.targetId == targetId && l.relation == relation) return true;
        }
        ArtifactLink link;
        link.targetId = targetId;
        link.relation = relation;
        link.targetVersion = tgt->version;
        link.targetHash = tgt->contentHash;
        links.append(link);
        return true;
    };

    const QString proj = src->projectPath;
    switch (src->type) {
    case ArtifactType::WorkItem: {
        auto obj = ws.repo().loadWorkItem(proj, sourceId);
        if (!obj) return false;
        appendUnique(obj->links);
        return ws.repo().saveWorkItem(proj, *obj);
    }
    case ArtifactType::Requirement: {
        auto obj = ws.repo().loadRequirement(proj, sourceId);
        if (!obj) return false;
        appendUnique(obj->links);
        return ws.repo().saveRequirement(proj, *obj);
    }
    case ArtifactType::TestCase: {
        auto obj = ws.repo().loadTestCase(proj, sourceId);
        if (!obj) return false;
        appendUnique(obj->links);
        return ws.repo().saveTestCase(proj, *obj);
    }
    case ArtifactType::TestBuild: {
        auto obj = ws.repo().loadTestBuild(proj, sourceId);
        if (!obj) return false;
        appendUnique(obj->links);
        return ws.repo().saveTestBuild(proj, *obj);
    }
    case ArtifactType::Sprint: {
        for (auto sp : ws.repo().loadSprints(proj)) {
            if (sp.id == sourceId) {
                appendUnique(sp.links);
                return ws.repo().saveSprint(proj, sp);
            }
        }
        return false;
    }
    case ArtifactType::TestExecution: {
        for (auto ex : ws.repo().loadTestExecutions(proj)) {
            if (ex.id == sourceId) {
                appendUnique(ex.links);
                return ws.repo().saveTestExecution(proj, ex);
            }
        }
        return false;
    }
    case ArtifactType::FmeaItem: {
        auto obj = ws.repo().loadFmeaItem(proj, sourceId);
        if (!obj) return false;
        appendUnique(obj->links);
        return ws.repo().saveFmeaItem(proj, *obj);
    }
    case ArtifactType::FmeaMitigation: {
        auto obj = ws.repo().loadFmeaMitigation(proj, sourceId);
        if (!obj) return false;
        appendUnique(obj->links);
        return ws.repo().saveFmeaMitigation(proj, *obj);
    }
    default:
        return false;
    }
}

bool attachFileFast(WorkspaceService& ws, const QString& proj, ArtifactType type,
                    const QString& artifactId, const QString& absFilePath,
                    bool managedCopy, const QString& desc) {
    auto att = managedCopy
        ? ws.repo().attachManagedFile(proj, artifactId, absFilePath, desc)
        : ws.repo().attachReferencedFile(proj, absFilePath, desc);
    if (!att) return false;
    if (type == ArtifactType::Requirement) {
        auto obj = ws.repo().loadRequirement(proj, artifactId);
        if (!obj) return false;
        obj->attachments.append(*att);
        return ws.repo().saveRequirement(proj, *obj);
    }
    if (type == ArtifactType::TestExecution) {
        for (auto ex : ws.repo().loadTestExecutions(proj)) {
            if (ex.id == artifactId) {
                ex.attachments.append(*att);
                return ws.repo().saveTestExecution(proj, ex);
            }
        }
    }
    return false;
}

struct LeafProjectDef {
    QString parentPath;
    QString slug;
    QString name;
    QString prefix;
    QString owner;
    QString discipline;
    QString subsystem;
    QString specDocType;
    QString parentSpecId;
    QString parentReqId;
    QString parentWorkId;
    QString milestoneId;
    QString sprint;
    QString safety;
    QString summary;
    // Domain-specific requirements (3 per leaf project)
    QString r1Title, r1Stmt, r1Target, r1Tol, r1Unit, r1Type, r1Status;
    QString r2Title, r2Stmt, r2Target, r2Tol, r2Unit, r2Type, r2Status;
    QString r3Title, r3Stmt, r3Target, r3Tol, r3Unit, r3Type, r3Status;
    // Domain-specific work items (Feature + 2 tasks/stories)
    QString w1Summary, w1Status, w1Start, w1Due;
    int w1Pct;
    QString w2Summary, w2Status, w2Start, w2Due;
    int w2Pct;
    // Wiki table key specs & interface partner IDs
    QString param1Name, param1Val, param2Name, param2Val, param3Name, param3Val;
    QString interfacePartnerReq;
    QString path() const { return parentPath + QStringLiteral("/subprojects/") + slug; }
};

struct ReqInput {
    QString proj, id, specId, parentId, kind, title, status, reqType, discipline, subsystem, priority, risk, safety;
    QString statement, target, tol, unit, owner;
    QStringList tags;
};

struct WorkInput {
    QString proj, id, type, parentId, summary, phaseId, milestoneId, discipline, subsystem, status, priority, severity, sprint;
    int points;
    WsjfScore wsjf;
    QString owner;
    double estH, spentH;
    int pct;
    QString startDate, dueDate, desc;
};

struct FmeaInput {
    QString proj, id, analysisId, fmeaType, comp, func, reqRef, mode, effLocal, effSys, effUser;
    int sev;
    QString cls, cause, mech, prevCtrl;
    int occ;
    QString detCtrl;
    int det;
    QString mitPlan, mitOwner, mitTargetDate, mitStatus, mitActionsTaken, mitCompDate;
    int postS, postO, postD;
    QMap<QString, QString> typeFields = {};
};

} // namespace

int main(int argc, char* argv[]) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);

    const QString rawTarget = (argc > 1) ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("./fsae_validation_project");
    const QString targetDir = QDir::cleanPath(QDir(rawTarget).absolutePath());

    if (QDir(targetDir).exists()) {
        must(QDir(targetDir).removeRecursively(), QStringLiteral("Failed to clean existing directory: %1").arg(targetDir));
    }
    must(QDir().mkpath(targetDir), QStringLiteral("Failed to create target directory: %1").arg(targetDir));

    QTemporaryDir assetTmp;
    must(assetTmp.isValid(), QStringLiteral("Failed to create temporary asset directory"));

    WorkspaceService ws;
    QString err;

    const QStringList allSprints = {
        QStringLiteral("Sprint-01-Concept-Rules"),
        QStringLiteral("Sprint-02-Architecture-SRR"),
        QStringLiteral("Sprint-03-PDR-Freeze"),
        QStringLiteral("Sprint-04-CDR-Freeze"),
        QStringLiteral("Sprint-05-Manufacturing"),
        QStringLiteral("Sprint-06-Track-Testing")
    };

    // =========================================================================
    // 1. 4-Level, 61-Project FSAE Electric Hierarchy (template: "fsae")
    // =========================================================================
    ProjectConfig rootCfg = makeDefaultProjectConfig(
        QStringLiteral("FSAE-EV 2027 — Formula Electric Team"), QStringLiteral("FSAE"), QStringLiteral("fsae"));
    rootCfg.id = QStringLiteral("fsae-ev-2027");
    rootCfg.description = QStringLiteral(
        "Formula SAE Electric 2027 racecar program: 400V 80 kW HV powertrain, SAE 4130 tubular spaceframe, "
        "CFRP aerodynamics package with DRS, STM32H7 VCU with Torque Vectoring, and full 4-level subsystem management.");
    rootCfg.sprints = allSprints;
    rootCfg.customDefaults.insert(QStringLiteral("hv_nominal_voltage"), QStringLiteral("400V DC (Max 403.2V)"));
    rootCfg.customDefaults.insert(QStringLiteral("lv_nominal_voltage"), QStringLiteral("24V DC LiFePO4"));
    rootCfg.customDefaults.insert(QStringLiteral("max_tractive_power_kw"), QStringLiteral("80"));
    rootCfg.customDefaults.insert(QStringLiteral("target_curb_mass_kg"), QStringLiteral("215"));
    rootCfg.customDefaults.insert(QStringLiteral("rules_edition"), QStringLiteral("FSAE Electric Rules 2027"));
    must(ws.createWorkspace(targetDir, rootCfg, true, QStringLiteral("fsae"), &err), err);

    // Direct repo creation for 60 subprojects so we avoid 60 redundant SQLite rebuilds
    RepositoryManager rawRepo(targetDir);
    auto createSubFast = [&](const QString& parentPath, const QString& slug,
                             const QString& name, const QString& prefix,
                             const QString& desc,
                             const QMap<QString, QString>& defaults = {},
                             const QMap<int, QString>& sevOverrides = {}) {
        ProjectConfig c;
        c.id = slug;
        c.name = name;
        c.prefix = prefix;
        c.description = desc;
        c.templateName = QStringLiteral("fsae");
        c.inherits = true;
        c.customDefaults = defaults;
        c.fmeaSeverityScale = sevOverrides;
        must(rawRepo.createSubproject(parentPath, slug, c, &err),
             QStringLiteral("createSubproject %1/%2: %3").arg(parentPath, slug, err));
    };

    const QString pRoot;
    const QString pEle = QStringLiteral("subprojects/electrical");
    const QString pHar = QStringLiteral("subprojects/electrical/subprojects/harness");
    const QString pDaq = QStringLiteral("subprojects/electrical/subprojects/daq");
    const QString pCtr = QStringLiteral("subprojects/electrical/subprojects/controls");
    const QString pSaf = QStringLiteral("subprojects/electrical/subprojects/safety");
    const QString pTrv = QStringLiteral("subprojects/electrical/subprojects/tractive");

    const QString pMec = QStringLiteral("subprojects/mechanical");
    const QString pStr = QStringLiteral("subprojects/mechanical/subprojects/structures");
    const QString pVdy = QStringLiteral("subprojects/mechanical/subprojects/dynamics");
    const QString pAer = QStringLiteral("subprojects/mechanical/subprojects/aerodynamics");

    const QString pAdm = QStringLiteral("subprojects/administration");
    const QString pHr  = QStringLiteral("subprojects/administration/subprojects/people_hr");
    const QString pFin = QStringLiteral("subprojects/administration/subprojects/finance");
    const QString pMkt = QStringLiteral("subprojects/administration/subprojects/marketing");

    // Level 1 (3 Systems)
    createSubFast(QString(), QStringLiteral("electrical"),
                  QStringLiteral("Electrical System"), QStringLiteral("ELE"),
                  QStringLiteral("Integrated 400V HV/24V LV electrical architecture, wiring harnesses, DAQ, controls, EV safety, and tractive powertrain."),
                  {{QStringLiteral("can_fd_bitrate"), QStringLiteral("1 Mbps / 500 kbps")}});
    {
        ProjectConfig mecCfg = makeDefaultProjectConfig(
            QStringLiteral("Mechanical System"), QStringLiteral("MEC"), QStringLiteral("fsae"));
        mecCfg.id = QStringLiteral("mechanical");
        mecCfg.description = QStringLiteral("SAE 4130 structures and chassis, vehicle dynamics, suspension, brakes, steering, and CFRP aerodynamics package.");
        mecCfg.inherits = false;
        mecCfg.disciplines = {
            QStringLiteral("Mechanical"), QStringLiteral("Structural"), QStringLiteral("Thermal"),
            QStringLiteral("Aerodynamics"), QStringLiteral("VehicleDynamics"),
            QStringLiteral("Manufacturing"), QStringLiteral("Materials"), QStringLiteral("Safety")
        };
        mecCfg.subsystems = {
            QStringLiteral("Chassis4130"), QStringLiteral("ImpactAttenuator"), QStringLiteral("Firewall"),
            QStringLiteral("Suspension"), QStringLiteral("Uprights"), QStringLiteral("Steering"),
            QStringLiteral("Brakes"), QStringLiteral("FrontWing"), QStringLiteral("RearWingDRS"),
            QStringLiteral("UndertrayDiffuser"), QStringLiteral("SidepodsCooling")
        };
        mecCfg.sprints = allSprints;
        mecCfg.customDefaults.insert(QStringLiteral("chassis_alloy"), QStringLiteral("SAE 4130 Chromoly"));
        mecCfg.customDefaults.insert(QStringLiteral("upright_alloy"), QStringLiteral("Al 7075-T6 CNC"));
        must(rawRepo.createSubproject(QString(), QStringLiteral("mechanical"), mecCfg, &err), err);
    }
    {
        ProjectConfig admCfg = makeDefaultProjectConfig(
            QStringLiteral("Administration & Management"), QStringLiteral("ADM"), QStringLiteral("fsae"));
        admCfg.id = QStringLiteral("administration");
        admCfg.description = QStringLiteral("People & HR, ESO HV certification, season finance, FSAE Cost Report & eBOM, critical HV imports, sponsorships, and BPP.");
        admCfg.inherits = false;
        admCfg.disciplines = {
            QStringLiteral("Management"), QStringLiteral("Finance"), QStringLiteral("HR"),
            QStringLiteral("Marketing"), QStringLiteral("Procurement"), QStringLiteral("Compliance")
        };
        admCfg.subsystems = {
            QStringLiteral("PeopleESO"), QStringLiteral("BudgetCashflow"), QStringLiteral("CostReportBOM"),
            QStringLiteral("CriticalImport"), QStringLiteral("Sponsorships"), QStringLiteral("BPP"), QStringLiteral("RolloutLivery")
        };
        admCfg.sprints = allSprints;
        admCfg.customDefaults.insert(QStringLiteral("annual_budget_usd"), QStringLiteral("95000"));
        admCfg.customDefaults.insert(QStringLiteral("cost_report_cap_usd"), QStringLiteral("28000"));
        must(rawRepo.createSubproject(QString(), QStringLiteral("administration"), admCfg, &err), err);
    }

    // Level 2 (11 Subsystems)
    createSubFast(pEle, QStringLiteral("harness"), QStringLiteral("LV Wiring Harness"), QStringLiteral("HAR"),
                  QStringLiteral("Electrobuild 2D/3D schematics, Connector ICD spreadsheet, 1:1 Formboard nailboard, and LV crimping & continuity."),
                  {{QStringLiteral("wire_spec"), QStringLiteral("MIL-W-22759/32 Tefzel")}});
    createSubFast(pEle, QStringLiteral("daq"), QStringLiteral("Data Acquisition (DAQ)"), QStringLiteral("DAQ"),
                  QStringLiteral("Real-time RF/4G telemetry, GPS/IMU track reconstruction, CAN-FD datalogger, strain gauges, linear travel pots, and dash."),
                  {{QStringLiteral("log_rate_hz"), QStringLiteral("1000")}});
    createSubFast(pEle, QStringLiteral("controls"), QStringLiteral("Control & Embedded"), QStringLiteral("CTR"),
                  QStringLiteral("STM32H7 VCU + FreeRTOS, wheel speed & steering sensors, Torque Vectoring/TC/Regen control loop, and APPS/BSE plausibility."),
                  {{QStringLiteral("vcu_mcu"), QStringLiteral("STM32H743 + FreeRTOS")}});
    createSubFast(pEle, QStringLiteral("safety"), QStringLiteral("Electrical Safety"), QStringLiteral("SAF"),
                  QStringLiteral("BMS Master/Slaves, Shutdown Circuit (SDC), Bender IR155 IMD & latch, analog BSPD, TSAL/RTDS, and Precharge/Discharge AIRs."),
                  {{QStringLiteral("imd_threshold_ohm_per_v"), QStringLiteral("500")}},
                  {
                      {9, QStringLiteral("9 - HV isolation fault or SDC/BMS trip WITH prior warning (TSAL/IMD)")},
                      {10, QStringLiteral("10 - 400V HV arc flash, lethal shock, or thermal runaway WITHOUT warning")}
                  });
    createSubFast(pEle, QStringLiteral("tractive"), QStringLiteral("Tractive System (HV)"), QStringLiteral("TRV"),
                  QStringLiteral("400V HV accumulator pack, orange shielded HV harness & HVIL, and motors, SiC inverters & liquid cooling."),
                  {{QStringLiteral("pack_config"), QStringLiteral("96S4P Molicel P45B (6x 16S4P segments)")}});

    createSubFast(pMec, QStringLiteral("structures"), QStringLiteral("Structures & Chassis"), QStringLiteral("STR"),
                  QStringLiteral("SAE 4130 tubular spaceframe & SES, Impact Attenuator (IA & AIP), TIG welding jig, and firewall & 20g/40g accumulator mounts."));
    createSubFast(pMec, QStringLiteral("dynamics"), QStringLiteral("Vehicle Dynamics"), QStringLiteral("VDY"),
                  QStringLiteral("Double wishbone kinematics & pushrods, CNC 7075-T6 uprights & hubs, Ackermann steering, dual-circuit brakes, and tire modeling."));
    createSubFast(pMec, QStringLiteral("aerodynamics"), QStringLiteral("Aerodynamics"), QStringLiteral("AER"),
                  QStringLiteral("Multi-element CFRP front wing, rear wing & active DRS, ground-effect undertray/diffuser, sidepods, and CFD/track validation."));

    createSubFast(pAdm, QStringLiteral("people_hr"), QStringLiteral("People & HR"), QStringLiteral("HR"),
                  QStringLiteral("Recruitment & trainee onboarding, ESO HV safety certification, and member hours & 360-degree performance reviews."));
    createSubFast(pAdm, QStringLiteral("finance"), QStringLiteral("Finance & Procurement"), QStringLiteral("FIN"),
                  QStringLiteral("Season budget & cash flow, official FSAE Cost Report & eBOM, and critical HV component imports & customs."));
    createSubFast(pAdm, QStringLiteral("marketing"), QStringLiteral("Marketing & Business"), QStringLiteral("MKT"),
                  QStringLiteral("Sponsor acquisition & tier management, Business Plan Presentation (BPP), and prototype rollout event & car livery."));

    // Level 3 (46 Leaf Engineering & Management Projects — Complete 4-Level Tree!)
    const QList<LeafProjectDef> leaves = {
        // ---- Under HAR (4) ----
        {pHar, QStringLiteral("electrobuild"), QStringLiteral("Electrobuild 2D/3D Schematics"), QStringLiteral("ELB"),
         QStringLiteral("Nathan Brooks"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("HRS"),
         QStringLiteral("HAR-SPEC-001"), QStringLiteral("HAR-REQ-001"), QStringLiteral("HAR-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("2D logical wiring schematics and 3D CAD harness spline routing with exact cut-lengths and service loops."),
         QStringLiteral("Full 2D Schematic Netlist & Wire Gauge Sizing"), QStringLiteral("The Electrobuild 2D schematic SHALL define 100% of LV nets, fuse ratings, and MIL-W-22759/32 wire gauges with <= 3% voltage drop."), QStringLiteral("3.0"), QStringLiteral("<= 3.0"), QStringLiteral("% drop"), QStringLiteral("Functional"), QStringLiteral("Approved"),
         QStringLiteral("3D CAD Spline Routing & Minimum Bend Radius >= 6x OD"), QStringLiteral("3D harness bundles SHALL maintain >= 6x bundle outer diameter bend radius and >= 50 mm clearance from moving suspension arms."), QStringLiteral("50"), QStringLiteral(">= 50"), QStringLiteral("mm"), QStringLiteral("Interface"), QStringLiteral("Implemented"),
         QStringLiteral("Automated Wire Cut-List & Harness Mass <= 2.4 kg"), QStringLiteral("Electrobuild BOM export SHALL generate exact cut-lengths keeping total LV harness mass <= 2.4 kg."), QStringLiteral("2.4"), QStringLiteral("<= 2.4"), QStringLiteral("kg"), QStringLiteral("Manufacturing"), QStringLiteral("Verified"),
         QStringLiteral("Author 2D Multi-Sheet Logical LV Schematics & Netlist"), QStringLiteral("Closed"), QStringLiteral("2026-11-10"), QStringLiteral("2026-11-28"), 100,
         QStringLiteral("Route 3D CAD Harness Trunk & Export Cut-Length Table"), QStringLiteral("Verified"), QStringLiteral("2026-11-29"), QStringLiteral("2026-12-10"), 100,
         QStringLiteral("Wire Standard"), QStringLiteral("MIL-W-22759/32 Tefzel"), QStringLiteral("Total Circuits"), QStringLiteral("118 LV Nets"), QStringLiteral("Harness Mass"), QStringLiteral("2.28 kg CAD"), QStringLiteral("CON-REQ-001")},

        {pHar, QStringLiteral("connectors_icd"), QStringLiteral("Connector & Pinout ICD Spreadsheet"), QStringLiteral("CON"),
         QStringLiteral("Nathan Brooks"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("ICD"),
         QStringLiteral("HAR-SPEC-001"), QStringLiteral("HAR-REQ-001"), QStringLiteral("HAR-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-B"),
         QStringLiteral("Master Interface Control Document defining Deutsch DT/DTM, Molex MX150, and Autosport pinouts across all ECUs and sensors."),
         QStringLiteral("Standardized Sealed Deutsch DT/DTM & Molex MX150 Pinout ICD"), QStringLiteral("All external LV connectors SHALL conform to the master ICD spreadsheet using IP67-rated Deutsch DT/DTM or Molex MX150 housings with keying."), QStringLiteral("IP67"), QStringLiteral(">= IP67"), QStringLiteral("rating"), QStringLiteral("Interface"), QStringLiteral("Approved"),
         QStringLiteral("Minimum 15% Spare Cavity Allocation on Trunk Connectors"), QStringLiteral("Primary bulkhead connectors SHALL reserve >= 15% plugged spare cavities for trackside instrumentation expansion."), QStringLiteral("15"), QStringLiteral(">= 15"), QStringLiteral("% spare"), QStringLiteral("NonFunctional"), QStringLiteral("Approved"),
         QStringLiteral("Color-Coded Wire & Heat-Shrink Label Traceability"), QStringLiteral("Every connector pin SHALL carry a Brady oil-resistant heat-shrink sleeve matching the ICD net ID."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% labeled"), QStringLiteral("Manufacturing"), QStringLiteral("Implemented"),
         QStringLiteral("Freeze Master Connector & Pinout ICD CSV Across All Subsystems"), QStringLiteral("InReview"), QStringLiteral("2026-12-08"), QStringLiteral("2026-12-27"), 85,
         QStringLiteral("Cross-Check VCU, BMS, DAQ & DRS Connector Keying Against CAD"), QStringLiteral("InProgress"), QStringLiteral("2026-12-16"), QStringLiteral("2027-01-02"), 60,
         QStringLiteral("Connector Families"), QStringLiteral("Deutsch DT/DTM/AS16, Molex MX150"), QStringLiteral("Total Plugs"), QStringLiteral("24 Sealed Bulkhead/Node"), QStringLiteral("ICD File"), QStringLiteral("docs/connector_pinout_icd.csv"), QStringLiteral("ECU-REQ-001")},

        {pHar, QStringLiteral("formboard"), QStringLiteral("1:1 Formboard (Nailboard)"), QStringLiteral("FRB"),
         QStringLiteral("Nathan Brooks"), QStringLiteral("Manufacturing"), QStringLiteral("LV-Electronics"), QStringLiteral("HRS"),
         QStringLiteral("HAR-SPEC-001"), QStringLiteral("HAR-REQ-001"), QStringLiteral("HAR-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("Full-scale 1:1 plywood nailboard jig translating 3D harness routing into repeatable branch lengths and breakouts."),
         QStringLiteral("1:1 Full-Scale Plywood Nailboard Dimensional Tolerance +/- 10 mm"), QStringLiteral("The 1:1 formboard plot and guide pegs SHALL reproduce every Electrobuild branch length and breakout angle within +/- 10 mm."), QStringLiteral("10"), QStringLiteral("+/- 10"), QStringLiteral("mm"), QStringLiteral("Manufacturing"), QStringLiteral("Approved"),
         QStringLiteral("Integrated Connector Holder Brackets & Breakout Markers"), QStringLiteral("Each branch termination on the nailboard SHALL mount a labeled connector holder matching the ICD pinout orientation."), QStringLiteral("24"), QStringLiteral("== 24"), QStringLiteral("holders"), QStringLiteral("Manufacturing"), QStringLiteral("InReview"),
         QStringLiteral("Modular Hinged Formboard Storage Footprint <= 2.5 x 1.2 m"), QStringLiteral("The hinged plywood formboard SHALL fold cleanly for shop storage without disturbing peg geometry."), QStringLiteral("2.5"), QStringLiteral("<= 2.5"), QStringLiteral("m"), QStringLiteral("NonFunctional"), QStringLiteral("Approved"),
         QStringLiteral("Plot 1:1 Formboard Drawing & Install Breakout Routing Pegs"), QStringLiteral("InProgress"), QStringLiteral("2026-12-10"), QStringLiteral("2026-12-22"), 40,
         QStringLiteral("3D-Print 24 Connector Mounting Fixtures for Nailboard"), QStringLiteral("Ready"), QStringLiteral("2026-12-26"), QStringLiteral("2027-01-03"), 15,
         QStringLiteral("Main Trunk Length"), QStringLiteral("2,380 mm"), QStringLiteral("Board Scale"), QStringLiteral("1:1 Full Scale"), QStringLiteral("Branch Tolerance"), QStringLiteral("+/- 10 mm"), QStringLiteral("ELB-REQ-001")},

        {pHar, QStringLiteral("crimping_assembly"), QStringLiteral("Harness Crimping & Assembly"), QStringLiteral("ASM"),
         QStringLiteral("Nathan Brooks"), QStringLiteral("Manufacturing"), QStringLiteral("LV-Electronics"), QStringLiteral("HRS"),
         QStringLiteral("HAR-SPEC-001"), QStringLiteral("HAR-REQ-001"), QStringLiteral("HAR-FEAT-001"), QStringLiteral("VDY-MS-001"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("ASIL-B"),
         QStringLiteral("IPC/WHMA-A-620 concentric twisting, calibrated DMC crimping, Raychem DR-25 jacketing, and 100% continuity testing."),
         QStringLiteral("Calibrated Crimp Pull-Test Force >= 45 N (IPC/WHMA-A-620)"), QStringLiteral("All AWG 16–22 machined Deutsch/Molex crimps SHALL pass calibrated DMC tool verification and >= 45 N pull-test sampling."), QStringLiteral("45"), QStringLiteral(">= 45"), QStringLiteral("N"), QStringLiteral("Manufacturing"), QStringLiteral("Approved"),
         QStringLiteral("100% Pin-to-Pin Continuity <= 0.15 Ohm & Insulation >= 10 MOhm"), QStringLiteral("Every assembled LV circuit SHALL verify <= 0.15 Ohm end-to-end resistance and >= 10 MOhm pin-to-pin isolation."), QStringLiteral("0.15"), QStringLiteral("<= 0.15"), QStringLiteral("Ohm"), QStringLiteral("Functional"), QStringLiteral("Approved"),
         QStringLiteral("Shielded CAN-FD Differential Impedance 120 Ohm +/- 5%"), QStringLiteral("Twisted shielded CAN-FD segments SHALL hold 120 Ohm +/- 5% differential impedance with zero error frames under inverter EMI."), QStringLiteral("120"), QStringLiteral("+/- 6"), QStringLiteral("Ohm"), QStringLiteral("Interface"), QStringLiteral("Verified"),
         QStringLiteral("Lay Up Concentric Loom, Crimp Contacts & Apply DR-25 Boots"), QStringLiteral("Ready"), QStringLiteral("2027-01-05"), QStringLiteral("2027-01-19"), 0,
         QStringLiteral("Execute 100% Automated Continuity & Hipot Acceptance Report"), QStringLiteral("New"), QStringLiteral("2027-01-20"), QStringLiteral("2027-01-25"), 0,
         QStringLiteral("Workmanship Std"), QStringLiteral("IPC/WHMA-A-620 Class 3"), QStringLiteral("Jacketing"), QStringLiteral("Raychem DR-25 + RT125"), QStringLiteral("Max Resistance"), QStringLiteral("<= 0.15 Ohm"), QStringLiteral("FRB-REQ-001")},

        // ---- Under DAQ (6) ----
        {pDaq, QStringLiteral("telemetry"), QStringLiteral("Real-Time Telemetry (RF/4G)"), QStringLiteral("TEL"),
         QStringLiteral("Maya Lin"), QStringLiteral("Software"), QStringLiteral("VCU-Telemetry"), QStringLiteral("SRS"),
         QStringLiteral("DAQ-SPEC-001"), QStringLiteral("DAQ-REQ-001"), QStringLiteral("DAQ-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("Dual-path 915 MHz LoRa/RF + 4G LTE live telemetry streaming 60+ vehicle health channels to pit wall dashboards."),
         QStringLiteral("Pit-Wall Live Streaming Latency <= 150 ms Over 1.5 km"), QStringLiteral("The dual RF/4G telemetry transceiver SHALL stream >= 60 channels at 20 Hz with P95 latency <= 150 ms across 1.5 km."), QStringLiteral("150"), QStringLiteral("<= 150"), QStringLiteral("ms"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Automatic Ring-Buffer Retransmission on Signal Dropout"), QStringLiteral("Telemetry firmware SHALL buffer >= 30 s of compressed frames in PSRAM and backfill upon cellular/RF reconnect."), QStringLiteral("30"), QStringLiteral(">= 30"), QStringLiteral("s"), QStringLiteral("Functional"), QStringLiteral("Implemented"),
         QStringLiteral("Live Pit-Wall Web Dashboard with BMS/IMD Threshold Alarms"), QStringLiteral("The pit-wall Grafana/WebSocket UI SHALL trigger audio-visual alerts whenever cell temp > 55 C or bus voltage < 310 V."), QStringLiteral("55"), QStringLiteral("<= 55"), QStringLiteral("C alarm"), QStringLiteral("Functional"), QStringLiteral("InReview"),
         QStringLiteral("Implement Dual RF 915 MHz + 4G MQTT Telemetry Bridge Firmware"), QStringLiteral("InProgress"), QStringLiteral("2026-12-08"), QStringLiteral("2027-01-03"), 55,
         QStringLiteral("Deploy Live Pit-Wall Dashboard & Elevated 5 dBi Antenna Mast"), QStringLiteral("Ready"), QStringLiteral("2027-01-05"), QStringLiteral("2027-01-16"), 0,
         QStringLiteral("Radio Links"), QStringLiteral("915 MHz RF + 4G LTE"), QStringLiteral("Stream Rate"), QStringLiteral("60 Channels @ 20 Hz"), QStringLiteral("Target Latency"), QStringLiteral("<= 150 ms P95"), QStringLiteral("LOG-REQ-001")},

        {pDaq, QStringLiteral("track_recon"), QStringLiteral("Track Reconstruction (GPS + IMU)"), QStringLiteral("TRK"),
         QStringLiteral("Maya Lin"), QStringLiteral("Software"), QStringLiteral("VCU-Telemetry"), QStringLiteral("SRS"),
         QStringLiteral("DAQ-SPEC-001"), QStringLiteral("DAQ-REQ-001"), QStringLiteral("DAQ-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("20 Hz multi-constellation GNSS fused with 200 Hz 6-DoF IMU for lap split timing, racing line overlay, and G-G diagrams."),
         QStringLiteral("20 Hz GNSS + 200 Hz 6-DoF IMU EKF Sensor Fusion"), QStringLiteral("The localization node SHALL fuse 20 Hz u-blox M10 GNSS with 200 Hz ICM-42688-P IMU data via EKF achieving <= 0.4 m path accuracy."), QStringLiteral("20"), QStringLiteral(">= 20"), QStringLiteral("Hz"), QStringLiteral("Performance"), QStringLiteral("Verified"),
         QStringLiteral("Automated Lap-Trigger & Sector Split Export"), QStringLiteral("Post-processing scripts SHALL detect GPS start/finish crossings and export sector deltas and G-G friction circles automatically."), QStringLiteral("0.05"), QStringLiteral("+/- 0.05"), QStringLiteral("s"), QStringLiteral("Functional"), QStringLiteral("Implemented"),
         QStringLiteral("Vibration-Isolated CG Mounting Bracket (Natural Freq < 25 Hz)"), QStringLiteral("The IMU enclosure SHALL mount near vehicle CG on elastomer isolators attenuating chassis vibration above 40 Hz."), QStringLiteral("40"), QStringLiteral("<= 40"), QStringLiteral("Hz"), QStringLiteral("Mechanical"), QStringLiteral("Approved"),
         QStringLiteral("Validate 20 Hz GNSS + 6-DoF IMU EKF Track Reconstruction Pipeline"), QStringLiteral("Closed"), QStringLiteral("2026-11-12"), QStringLiteral("2026-12-02"), 100,
         QStringLiteral("Integrate Automated Autocross Sector & G-G Plotting Tool"), QStringLiteral("Verified"), QStringLiteral("2026-12-03"), QStringLiteral("2026-12-14"), 100,
         QStringLiteral("GNSS Receiver"), QStringLiteral("u-blox M10 (20 Hz)"), QStringLiteral("IMU Sensor"), QStringLiteral("ICM-42688-P (6-DoF 200 Hz)"), QStringLiteral("Position Error"), QStringLiteral("<= 0.4 m EKF"), QStringLiteral("TIR-REQ-001")},

        {pDaq, QStringLiteral("datalogger"), QStringLiteral("CAN-FD Datalogger"), QStringLiteral("LOG"),
         QStringLiteral("Maya Lin"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("SRS"),
         QStringLiteral("DAQ-SPEC-001"), QStringLiteral("DAQ-REQ-001"), QStringLiteral("DAQ-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("High-reliability dual-channel CAN-FD datalogger writing 1 kHz lossless MDF4/CSV sessions to industrial microSD."),
         QStringLiteral("Lossless Dual CAN-FD Logging at 1 kHz to Industrial microSD"), QStringLiteral("The datalogger SHALL record 100% of frames on both CAN-FD buses up to 60% bus load with zero dropped frames at 1 kHz."), QStringLiteral("1000"), QStringLiteral(">= 1000"), QStringLiteral("Hz"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Supercapacitor Hold-Up Safe File Flush on 24V Power Cut"), QStringLiteral("On sudden 24V power loss, an onboard 2.7V/5F supercapacitor SHALL sustain safe FAT32/MDF4 file closure for >= 1.5 s."), QStringLiteral("1.5"), QStringLiteral(">= 1.5"), QStringLiteral("s"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Automatic Wi-Fi Pit Offload Upon Entering Paddock"), QStringLiteral("When stationary in paddock, the logger SHALL upload new MDF4 sessions to the team server automatically via 5 GHz Wi-Fi."), QStringLiteral("10"), QStringLiteral(">= 10"), QStringLiteral("MB/s"), QStringLiteral("NonFunctional"), QStringLiteral("Draft"),
         QStringLiteral("Finalize 1 kHz MDF4 CAN-FD Logger Firmware & Supercap Flush"), QStringLiteral("InReview"), QStringLiteral("2026-12-06"), QStringLiteral("2026-12-28"), 82,
         QStringLiteral("Run 24-Hour Soak Test & Abrupt Power-Cut File Integrity Verification"), QStringLiteral("Ready"), QStringLiteral("2026-12-29"), QStringLiteral("2027-01-04"), 20,
         QStringLiteral("Log Format"), QStringLiteral("ASAM MDF4 / CSV"), QStringLiteral("Storage Media"), QStringLiteral("64 GB Industrial SLC microSD"), QStringLiteral("Power-Fail Hold"), QStringLiteral("2.7V/5F Supercap"), QStringLiteral("ECU-REQ-001")},

        {pDaq, QStringLiteral("strain_gauges"), QStringLiteral("Strain Gauges (Suspension Loads)"), QStringLiteral("STG"),
         QStringLiteral("Maya Lin"), QStringLiteral("Electrical"), QStringLiteral("Suspension"), QStringLiteral("HRS"),
         QStringLiteral("DAQ-SPEC-001"), QStringLiteral("DAQ-REQ-001"), QStringLiteral("DAQ-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("QM"),
         QStringLiteral("8-channel temperature-compensated full-bridge strain gauges bonded to pushrods and A-arms for aero downforce and load validation."),
         QStringLiteral("8x Full-Bridge Pushrod Strain Channels at 500 Hz (<= 15 N)"), QStringLiteral("The 24-bit ADC strain conditioner SHALL sample 8 Wheatstone bridges at 500 Hz with <= 15 N force resolution."), QStringLiteral("15"), QStringLiteral("<= 15"), QStringLiteral("N"), QStringLiteral("Performance"), QStringLiteral("InReview"),
         QStringLiteral("Environmental Silicone Coating & Zero-Drift < 0.5% FS"), QStringLiteral("Bonded strain gauges SHALL be sealed against rain/oil with zero-drift <= 0.5% full-scale from 10 C to 50 C."), QStringLiteral("0.5"), QStringLiteral("<= 0.5"), QStringLiteral("% FS"), QStringLiteral("Environmental"), QStringLiteral("Approved"),
         QStringLiteral("Universal Testing Machine Calibration Curve R^2 >= 0.998"), QStringLiteral("Each instrumented pushrod SHALL be calibrated from 0 to 3,000 N achieving linear fit R^2 >= 0.998."), QStringLiteral("0.998"), QStringLiteral(">= 0.998"), QStringLiteral("R^2"), QStringLiteral("Functional"), QStringLiteral("Approved"),
         QStringLiteral("Bond 8x Full-Bridge Strain Gauges to Carbon Pushrods & Coat"), QStringLiteral("Triaged"), QStringLiteral("2027-01-16"), QStringLiteral("2027-01-26"), 0,
         QStringLiteral("Calibrate Instrumented Pushrods on Instron Load Frame (0-3 kN)"), QStringLiteral("New"), QStringLiteral("2027-01-27"), QStringLiteral("2027-02-02"), 0,
         QStringLiteral("Bridge Config"), QStringLiteral("350 Ohm Full-Bridge"), QStringLiteral("Sample Rate"), QStringLiteral("500 Hz / 24-bit ADC"), QStringLiteral("Primary Use"), QStringLiteral("Aero Downforce & FEA Val"), QStringLiteral("CFD-REQ-001")},

        {pDaq, QStringLiteral("susp_travel"), QStringLiteral("Linear Suspension Travel Sensors"), QStringLiteral("SUS"),
         QStringLiteral("Maya Lin"), QStringLiteral("Electrical"), QStringLiteral("Suspension"), QStringLiteral("HRS"),
         QStringLiteral("DAQ-SPEC-001"), QStringLiteral("DAQ-REQ-001"), QStringLiteral("DAQ-FEAT-001"), QStringLiteral("VDY-MS-001"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("QM"),
         QStringLiteral("Four 75 mm IP67 linear potentiometers mounted parallel to coilover dampers measuring ride height, pitch, and roll."),
         QStringLiteral("4x 75 mm Linear Damper Potentiometers (<= 0.1 mm Resolution)"), QStringLiteral("Four linear potentiometers SHALL measure damper travel across full 60 mm stroke at 200 Hz with <= 0.1 mm resolution."), QStringLiteral("0.1"), QStringLiteral("<= 0.1"), QStringLiteral("mm"), QStringLiteral("Interface"), QStringLiteral("Implemented"),
         QStringLiteral("Spherical Rod-End Mounting Free of Side-Loading"), QStringLiteral("Sensor mounts SHALL use M4 spherical rod ends preventing shaft binding across +/- 30 mm wheel jounce/rebound."), QStringLiteral("0"), QStringLiteral("== 0"), QStringLiteral("bind"), QStringLiteral("Mechanical"), QStringLiteral("Approved"),
         QStringLiteral("Real-Time Dynamic Ride Height & Rake Computation"), QStringLiteral("DAQ software SHALL convert 4 damper channels into front/rear ride height and aero rake angle within +/- 0.5 mm."), QStringLiteral("0.5"), QStringLiteral("+/- 0.5"), QStringLiteral("mm"), QStringLiteral("Functional"), QStringLiteral("Approved"),
         QStringLiteral("Machine Linear Potentiometer Mounting Clevises & Install"), QStringLiteral("Ready"), QStringLiteral("2027-01-15"), QStringLiteral("2027-01-24"), 0,
         QStringLiteral("Map ADC Calibration Tables to Wheel Motion Ratio"), QStringLiteral("New"), QStringLiteral("2027-01-25"), QStringLiteral("2027-01-30"), 0,
         QStringLiteral("Sensor Stroke"), QStringLiteral("75 mm IP67 Linear Pot"), QStringLiteral("Sample Rate"), QStringLiteral("200 Hz (12-bit ADC)"), QStringLiteral("Resolution"), QStringLiteral("<= 0.1 mm"), QStringLiteral("KIN-REQ-001")},

        {pDaq, QStringLiteral("steering_dash"), QStringLiteral("Steering Wheel Display & Dash"), QStringLiteral("DSP"),
         QStringLiteral("Maya Lin"), QStringLiteral("Firmware"), QStringLiteral("Ergonomics"), QStringLiteral("SRS"),
         QStringLiteral("DAQ-SPEC-001"), QStringLiteral("DAQ-REQ-001"), QStringLiteral("DAQ-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("Sunlight-readable 4.3-inch OLED/TFT steering wheel display with shift/regen LEDs, rotary drive-mode dials, and BMS/IMD alerts."),
         QStringLiteral("Sunlight-Readable Steering Display (>= 800 nits) & Fault LEDs"), QStringLiteral("The steering wheel dash SHALL render speed, SoC, peak cell temp, DRS state, and dedicated BMS/IMD fault LEDs at >= 800 nits."), QStringLiteral("800"), QStringLiteral(">= 800"), QStringLiteral("nits"), QStringLiteral("Functional"), QStringLiteral("Draft"),
         QStringLiteral("CAN-FD Driver Mode & Regen Map Rotary Selectors"), QStringLiteral("Two 12-position rotary encoders on the wheel SHALL transmit torque map and regen level over CAN-FD with tactile detents."), QStringLiteral("20"), QStringLiteral("<= 20"), QStringLiteral("ms"), QStringLiteral("Interface"), QStringLiteral("InReview"),
         QStringLiteral("Carbon Faceplate & Detachable Deutsch AS16 Coiled Umbilical"), QStringLiteral("The dash enclosure SHALL integrate into the CFRP steering wheel with single-hand Deutsch AS16 quick-disconnect."), QStringLiteral("0.65"), QStringLiteral("<= 0.65"), QStringLiteral("kg"), QStringLiteral("Mechanical"), QStringLiteral("Approved"),
         QStringLiteral("Develop LVGL Steering Wheel Display UI & Warning Overlay"), QStringLiteral("InProgress"), QStringLiteral("2026-12-12"), QStringLiteral("2026-12-23"), 32,
         QStringLiteral("Assemble Carbon Wheel Faceplate, Paddles & Coiled AS16 Cable"), QStringLiteral("Ready"), QStringLiteral("2027-01-05"), QStringLiteral("2027-01-16"), 0,
         QStringLiteral("Display Panel"), QStringLiteral("4.3 in 800-nit IPS/OLED"), QStringLiteral("UI Framework"), QStringLiteral("LVGL 9 @ 60 FPS"), QStringLiteral("Connector"), QStringLiteral("Deutsch AS16 Quick-Rel"), QStringLiteral("STRG-REQ-001")},

        // ---- Under CTR (4) ----
        {pCtr, QStringLiteral("main_vcu"), QStringLiteral("Main ECU / VCU (STM32H7)"), QStringLiteral("ECU"),
         QStringLiteral("Owen Miller"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("SRS"),
         QStringLiteral("CTR-SPEC-001"), QStringLiteral("CTR-REQ-001"), QStringLiteral("CTR-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("ASIL-C"),
         QStringLiteral("Custom 6-layer STM32H743 Vehicle Control Unit running FreeRTOS with dual CAN-FD, hardware watchdog, and IP65 billet housing."),
         QStringLiteral("1 ms Deterministic FreeRTOS Control Loop (Jitter <= 100 us)"), QStringLiteral("The STM32H743 VCU SHALL execute torque control and safety state machines at 1 kHz with <= 100 us jitter."), QStringLiteral("1.0"), QStringLiteral("+/- 0.1"), QStringLiteral("ms"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("External Window Watchdog (TLF35584) Safe-State Cutoff"), QStringLiteral("An external hardware window watchdog SHALL cut inverter enable within <= 25 ms if VCU firmware stalls."), QStringLiteral("25"), QStringLiteral("<= 25"), QStringLiteral("ms"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("IP65 Anodized Enclosure & Reverse-Polarity Protected 24V Supply"), QStringLiteral("The VCU PCB SHALL withstand 9–32 V input transients and reside in an IP65 CNC aluminum enclosure with Molex MX150 headers."), QStringLiteral("IP65"), QStringLiteral(">= IP65"), QStringLiteral("rating"), QStringLiteral("Environmental"), QStringLiteral("Implemented"),
         QStringLiteral("Bring Up STM32H743 Rev B PCB, Dual CAN-FD & TLF35584 Watchdog"), QStringLiteral("Closed"), QStringLiteral("2026-11-10"), QStringLiteral("2026-12-03"), 100,
         QStringLiteral("Run Automated CI Regression & Stack-Usage Static Analysis"), QStringLiteral("Verified"), QStringLiteral("2026-12-04"), QStringLiteral("2026-12-16"), 100,
         QStringLiteral("Microcontroller"), QStringLiteral("STM32H743 480 MHz"), QStringLiteral("RTOS / Rate"), QStringLiteral("FreeRTOS @ 1 kHz"), QStringLiteral("Safety Supervisor"), QStringLiteral("Infineon TLF35584"), QStringLiteral("CON-REQ-001")},

        {pCtr, QStringLiteral("wheel_steering_sensors"), QStringLiteral("Wheel Speed & Steering Angle Sensors"), QStringLiteral("WSS"),
         QStringLiteral("Owen Miller"), QStringLiteral("Firmware"), QStringLiteral("Suspension"), QStringLiteral("HRS"),
         QStringLiteral("CTR-SPEC-001"), QStringLiteral("CTR-REQ-001"), QStringLiteral("CTR-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-B"),
         QStringLiteral("Four 24-tooth Hall-effect wheel speed sensors plus absolute magnetic steering column angle encoder feeding slip and yaw estimation."),
         QStringLiteral("4x Hall Wheel Speed Sensors (<= 0.5% Error from 2 to 130 km/h)"), QStringLiteral("The VCU timer-capture inputs SHALL measure all 4 wheels via 24-tooth tone rings with <= 0.5% velocity error."), QStringLiteral("0.5"), QStringLiteral("<= 0.5"), QStringLiteral("% err"), QStringLiteral("Interface"), QStringLiteral("Implemented"),
         QStringLiteral("Absolute Magnetic Steering Angle Encoder (+/- 0.5 deg)"), QStringLiteral("The steering column absolute encoder SHALL transmit handwheel angle from -150 to +150 deg within +/- 0.5 deg."), QStringLiteral("0.5"), QStringLiteral("+/- 0.5"), QStringLiteral("deg"), QStringLiteral("Interface"), QStringLiteral("Implemented"),
         QStringLiteral("Graceful Sensor-Fault Detection & 50/50 Torque Fallback"), QStringLiteral("Loss of any wheel speed channel SHALL be flagged in <= 20 ms and smoothly disable Torque Vectoring without torque step."), QStringLiteral("20"), QStringLiteral("<= 20"), QStringLiteral("ms"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Integrate 4x Hall Wheel Speed Tone Rings & Steering Encoder Drivers"), QStringLiteral("InReview"), QStringLiteral("2026-12-05"), QStringLiteral("2026-12-27"), 85,
         QStringLiteral("Execute HIL Wheel-Sensor Dropout & Graceful Fallback Test"), QStringLiteral("Ready"), QStringLiteral("2027-01-12"), QStringLiteral("2027-01-22"), 0,
         QStringLiteral("Wheel Sensors"), QStringLiteral("4x ZF GS100502 Hall"), QStringLiteral("Tone Ring"), QStringLiteral("24-Tooth 4140 Steel"), QStringLiteral("Steer Encoder"), QStringLiteral("AS5048A 14-Bit Mag"), QStringLiteral("UPR-REQ-001")},

        {pCtr, QStringLiteral("control_loop"), QStringLiteral("Vehicle Control Loop (TV / TC / Regen)"), QStringLiteral("VCL"),
         QStringLiteral("Owen Miller"), QStringLiteral("Software"), QStringLiteral("Powertrain"), QStringLiteral("SRS"),
         QStringLiteral("CTR-SPEC-001"), QStringLiteral("CTR-REQ-001"), QStringLiteral("CTR-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-B"),
         QStringLiteral("Model-based Yaw-Rate Torque Vectoring, slip-ratio Traction Control, blended Regenerative Braking, and automatic DRS actuation."),
         QStringLiteral("Yaw-Rate Torque Vectoring & Slip-Ratio Traction Control (<= 12%)"), QStringLiteral("The control loop SHALL track reference yaw rate and cap longitudinal tire slip <= 12% across Acceleration and Autocross."), QStringLiteral("12"), QStringLiteral("<= 12"), QStringLiteral("% slip"), QStringLiteral("Performance"), QStringLiteral("InReview"),
         QStringLiteral("Blended Regenerative Braking & 80 kW Power Limiter (EV.2.2)"), QStringLiteral("VCU software SHALL enforce <= 79.5 kW closed-loop battery power cap and ramp regen down smoothly above 50 C cell temp."), QStringLiteral("79.5"), QStringLiteral("<= 79.5"), QStringLiteral("kW"), QStringLiteral("Regulatory"), QStringLiteral("Approved"),
         QStringLiteral("Automatic DRS Flap Control (Closes on Brake or |Steer| > 15 deg)"), QStringLiteral("VCU SHALL open DRS only on driver request above 40 km/h and close immediately upon braking or |steering| > 15 deg."), QStringLiteral("15"), QStringLiteral("<= 15"), QStringLiteral("deg"), QStringLiteral("Functional"), QStringLiteral("Approved"),
         QStringLiteral("Generate Embedded C++ Code from Simulink TV / TC / Regen Model"), QStringLiteral("InProgress"), QStringLiteral("2026-12-14"), QStringLiteral("2027-01-18"), 48,
         QStringLiteral("Tune Yaw-Rate PID Gains & Slip Maps During Skidpad Track Sessions"), QStringLiteral("New"), QStringLiteral("2027-02-04"), QStringLiteral("2027-02-18"), 0,
         QStringLiteral("Modeling Tool"), QStringLiteral("Simulink Embedded Coder"), QStringLiteral("Power Limiter"), QStringLiteral("79.5 kW Closed-Loop"), QStringLiteral("Regen Target"), QStringLiteral("14% Endurance Recovery"), QStringLiteral("RWN-REQ-001")},

        {pCtr, QStringLiteral("apps_bse"), QStringLiteral("APPS & BSE Plausibility"), QStringLiteral("APP"),
         QStringLiteral("Owen Miller"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Rules"),
         QStringLiteral("CTR-SPEC-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("CTR-FEAT-001"), QStringLiteral("SAF-MS-001"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("FSAE EV.4.7 / T.4.2 dual redundant Accelerator Pedal Position Sensors, Brake System Encoder plausibility, and RTD sequence."),
         QStringLiteral("APPS1/APPS2 Redundancy & Torque Cutoff <= 100 ms (T.4.2)"), QStringLiteral("The VCU SHALL command zero torque within <= 100 ms if APPS1 and APPS2 diverge by > 10% or short to rail/ground."), QStringLiteral("100"), QStringLiteral("<= 100"), QStringLiteral("ms"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("EV.4.7 Brake + Accelerator Plausibility Latch Until APPS < 5%"), QStringLiteral("If brake pressure > 15 bar and APPS > 25% occur together, torque SHALL latch at 0 Nm until pedal returns below 5%."), QStringLiteral("5"), QStringLiteral("< 5"), QStringLiteral("% APPS"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Ready-to-Drive Entry Interlock (Brake >= 15 bar + RTD Switch)"), QStringLiteral("Entering RTD mode SHALL require active TS, brake pressure >= 15 bar, and deliberate RTD button press triggering RTDS."), QStringLiteral("15"), QStringLiteral(">= 15"), QStringLiteral("bar"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Implement & HIL-Verify APPS/BSE Plausibility State Machine (EV.4.7)"), QStringLiteral("Verified"), QStringLiteral("2026-11-22"), QStringLiteral("2026-12-06"), 100,
         QStringLiteral("Install RC Anti-Aliasing EMI Filters on APPS1/APPS2 Harness Inputs"), QStringLiteral("Ready"), QStringLiteral("2026-12-20"), QStringLiteral("2027-01-02"), 20,
         QStringLiteral("Pedal Sensors"), QStringLiteral("2x Dual-Slope Hall APPS"), QStringLiteral("Measured Cutoff"), QStringLiteral("18.2 ms (<= 100 ms)"), QStringLiteral("Rule Ref"), QStringLiteral("FSAE T.4.2 & EV.4.7"), QStringLiteral("BRK-REQ-001")},

        // ---- Under SAF (6) ----
        {pSaf, QStringLiteral("bms"), QStringLiteral("Battery Management System (BMS)"), QStringLiteral("BMS"),
         QStringLiteral("Ethan Cole"), QStringLiteral("Electrical"), QStringLiteral("BMS"), QStringLiteral("Rules"),
         QStringLiteral("SAF-SPEC-001"), QStringLiteral("SAF-REQ-001"), QStringLiteral("SAF-FEAT-001"), QStringLiteral("SAF-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("Master STM32 + 6 daisy-chained LTC6813 isoSPI slaves monitoring 96S cell voltages, 48 NTCs, balancing, and hardware SDC latch."),
         QStringLiteral("100% Cell Voltage (2.5–4.25 V) & >= 30% Temp (<= 60 C) Monitoring"), QStringLiteral("The BMS SHALL monitor all 96 series cell groups and 48 NTCs, latching open the SDC within <= 500 ms on OV/UV/OT fault (EV.5.8)."), QStringLiteral("60"), QStringLiteral("<= 60"), QStringLiteral("C max"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Isolated isoSPI Daisy-Chain & Non-Programmable Fault Latch"), QStringLiteral("BMS slave communication SHALL use transformer-isolated isoSPI driving an independent hardware SDC latch."), QStringLiteral("500"), QStringLiteral("<= 500"), QStringLiteral("ms trip"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("120 mA Passive Balancing & Thermal Derating Above 55 C"), QStringLiteral("BMS slaves SHALL provide >= 120 mA passive bleed balancing and request linear current derating above 55 C."), QStringLiteral("120"), QStringLiteral(">= 120"), QStringLiteral("mA"), QStringLiteral("Functional"), QStringLiteral("InReview"),
         QStringLiteral("Assemble & Calibrate BMS Master + 6 LTC6813 Slave Boards (Rev B)"), QStringLiteral("InReview"), QStringLiteral("2026-11-18"), QStringLiteral("2026-12-28"), 84,
         QStringLiteral("Complete 96-Channel Cell Simulator OV/UV/OT Fault Injection"), QStringLiteral("Verified"), QStringLiteral("2026-12-10"), QStringLiteral("2026-12-19"), 100,
         QStringLiteral("AFE Chipset"), QStringLiteral("6x LTC6813-1 (isoSPI)"), QStringLiteral("Temp Coverage"), QStringLiteral("48 NTCs (50% Cells)"), QStringLiteral("Measured Trip"), QStringLiteral("142 ms OV / 185 ms OT"), QStringLiteral("ACC-REQ-001")},

        {pSaf, QStringLiteral("shutdown_circuit"), QStringLiteral("Shutdown Circuit (SDC & E-Stops)"), QStringLiteral("SDC"),
         QStringLiteral("Ethan Cole"), QStringLiteral("Safety"), QStringLiteral("LV-Electronics"), QStringLiteral("Rules"),
         QStringLiteral("SAF-SPEC-001"), QStringLiteral("SAF-REQ-001"), QStringLiteral("SAF-FEAT-001"), QStringLiteral("SAF-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("Hardwired 24V series fail-safe shutdown loop uniting BOTS, Inertia Switch, 3x E-Stops, HVILs, BMS, IMD, BSPD, and TSMS."),
         QStringLiteral("24V Series Fail-Safe Shutdown Chain Opening AIRs <= 15 ms"), QStringLiteral("Opening any switch in the 24V series SDC (BOTS, Inertia, 3x E-Stop, HVIL, BMS, IMD, BSPD, TSMS) SHALL open both AIRs in <= 15 ms."), QStringLiteral("15"), QStringLiteral("<= 15"), QStringLiteral("ms"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Cockpit & Dual External E-Stop Push-Pull Mushroom Switches"), QStringLiteral("Three lockable red mushroom E-Stops (left, right, cockpit) SHALL be accessible within T.7.2 reach envelopes."), QStringLiteral("3"), QStringLiteral("== 3"), QStringLiteral("E-Stops"), QStringLiteral("Regulatory"), QStringLiteral("Verified"),
         QStringLiteral("Reset-Only-Via-Protected-Switch Hardware Latch Architecture"), QStringLiteral("No software command or momentary power glitch SHALL be able to bypass or auto-reset an opened safety latch."), QStringLiteral("0"), QStringLiteral("== 0"), QStringLiteral("SW bypass"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Build & Bench-Qualify Full 24V Series SDC Harness & Relay Panel"), QStringLiteral("Blocked"), QStringLiteral("2026-12-10"), QStringLiteral("2026-12-24"), 44,
         QStringLiteral("Re-Test SDC Scope Trip Timing After 36V TVS Clamp Rework"), QStringLiteral("Ready"), QStringLiteral("2026-12-27"), QStringLiteral("2026-12-29"), 0,
         QStringLiteral("Loop Voltage"), QStringLiteral("24 V DC / 5 A Fused"), QStringLiteral("Series Interlocks"), QStringLiteral("12 Hardwired NC Nodes"), QStringLiteral("Open Defect"), QStringLiteral("SAF-DEF-001 (22.4 ms)"), QStringLiteral("HVH-REQ-001")},

        {pSaf, QStringLiteral("imd_latch"), QStringLiteral("IMD & Latching Circuit"), QStringLiteral("IMD"),
         QStringLiteral("Ethan Cole"), QStringLiteral("Safety"), QStringLiteral("BMS"), QStringLiteral("Rules"),
         QStringLiteral("SAF-SPEC-001"), QStringLiteral("SAF-REQ-001"), QStringLiteral("SAF-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("Bender A-ISOMETER IR155-3204 insulation monitoring device with >= 500 Ohm/V threshold and non-programmable latching PCB."),
         QStringLiteral("Bender IR155-3204 Isolation Fault Trip >= 500 Ohm/V (200 kOhm)"), QStringLiteral("The Bender IR155-3204 SHALL open its OKHS output whenever HV-to-chassis isolation drops below 200 kOhm (500 Ohm/V)."), QStringLiteral("500"), QStringLiteral(">= 500"), QStringLiteral("Ohm/V"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Non-Programmable Hardware Latch & Red Cockpit IMD Indicator"), QStringLiteral("An analog latching relay SHALL hold SDC open upon IMD fault and illuminate the cockpit IMD LED until manual reset."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% HW"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("PWM Isolation Resistance Diagnostics Telemetry Output"), QStringLiteral("The IMD M_LS PWM channel SHALL be optically isolated and read by VCU/DAQ for live MegOhm trend monitoring."), QStringLiteral("2.5"), QStringLiteral(">= 2.5"), QStringLiteral("kV iso"), QStringLiteral("Interface"), QStringLiteral("Implemented"),
         QStringLiteral("Integrate Bender IR155-3204 & Non-Programmable Hardware Latch PCB"), QStringLiteral("Verified"), QStringLiteral("2026-11-18"), QStringLiteral("2026-12-03"), 100,
         QStringLiteral("Verify 180 kOhm Fault Resistor Injection & Cockpit Reset Lockout"), QStringLiteral("Closed"), QStringLiteral("2026-12-04"), QStringLiteral("2026-12-10"), 100,
         QStringLiteral("IMD Model"), QStringLiteral("Bender IR155-3204"), QStringLiteral("Trip Threshold"), QStringLiteral("200 kOhm (500 Ohm/V)"), QStringLiteral("Measured Trip"), QStringLiteral("2.1 s @ 180 kOhm"), QStringLiteral("SDC-REQ-001")},

        {pSaf, QStringLiteral("bspd"), QStringLiteral("BSPD (Analog Plausibility)"), QStringLiteral("BSPD"),
         QStringLiteral("Ethan Cole"), QStringLiteral("Safety"), QStringLiteral("LV-Electronics"), QStringLiteral("Rules"),
         QStringLiteral("SAF-SPEC-001"), QStringLiteral("SAF-REQ-001"), QStringLiteral("SAF-FEAT-001"), QStringLiteral("SAF-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("SIL-3"),
         QStringLiteral("100% non-programmable analog Brake System Plausibility Device detecting simultaneous hard braking and > 5 kW tractive power."),
         QStringLiteral("Analog Hard-Brake + >5 kW Fault Detection <= 500 ms (EV.4.8)"), QStringLiteral("The standalone analog BSPD SHALL latch open the SDC within <= 500 ms when brake pressure > 25 bar and HV power > 5 kW coincide."), QStringLiteral("500"), QStringLiteral("<= 500"), QStringLiteral("ms"), QStringLiteral("Safety"), QStringLiteral("Implemented"),
         QStringLiteral("Open-Circuit & Short-Circuit Sensor Out-of-Range Fault Trip"), QStringLiteral("Window comparators SHALL trip the BSPD latch if either brake pressure or HV Hall current sensor goes out of 0.5–4.5 V range."), QStringLiteral("0.5"), QStringLiteral("0.5-4.5"), QStringLiteral("V"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Temperature-Stable C0G RC Delay Timer (<= +/- 2% Drift)"), QStringLiteral("The 500 ms RC delay network SHALL use NP0/C0G capacitors keeping trip timing between 400 ms and 480 ms from 0 C to 60 C."), QStringLiteral("450"), QStringLiteral("+/- 30"), QStringLiteral("ms"), QStringLiteral("Environmental"), QStringLiteral("InReview"),
         QStringLiteral("Populate & Bench-Calibrate Analog BSPD Rev B PCB (LM393 / C0G)"), QStringLiteral("InProgress"), QStringLiteral("2026-12-12"), QStringLiteral("2026-12-29"), 65,
         QStringLiteral("Re-Tune RC Timer Trimpot from 512 ms to 430 ms Nominal"), QStringLiteral("Ready"), QStringLiteral("2026-12-26"), QStringLiteral("2026-12-30"), 10,
         QStringLiteral("Circuit Type"), QStringLiteral("100% Analog LM393"), QStringLiteral("Current Sensor"), QStringLiteral("LEM DHAB S/124 Hall"), QStringLiteral("Rule Ref"), QStringLiteral("FSAE EV.4.8"), QStringLiteral("BRK-REQ-001")},

        {pSaf, QStringLiteral("tsal_rtds"), QStringLiteral("TSAL & RTDS Indicators"), QStringLiteral("TSAL"),
         QStringLiteral("Ethan Cole"), QStringLiteral("Safety"), QStringLiteral("LV-Electronics"), QStringLiteral("Rules"),
         QStringLiteral("SAF-SPEC-001"), QStringLiteral("SAF-REQ-001"), QStringLiteral("SAF-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("SIL-3"),
         QStringLiteral("Hardwired Tractive System Active Light (steady green / flashing red) and >= 80 dBA Ready-to-Drive acoustic sounder."),
         QStringLiteral("TSAL Steady Green (<60V + AIRs Open) / Flashing Red (2–5 Hz >=60V)"), QStringLiteral("Hardware TSAL logic SHALL show steady green ONLY when HV bus < 60 V DC and all AIRs are open, and flash red at 2–5 Hz otherwise (EV.4.10)."), QStringLiteral("60"), QStringLiteral("< 60"), QStringLiteral("V DC"), QStringLiteral("Regulatory"), QStringLiteral("Verified"),
         QStringLiteral("RTDS Acoustic Emission >= 80 dBA at 2 m for 1.5–2.5 s (EV.4.12)"), QStringLiteral("The weatherproof RTDS sounder SHALL emit >= 80 dBA measured 2 m away for 1.5–2.5 s upon RTD entry."), QStringLiteral("80"), QStringLiteral(">= 80"), QStringLiteral("dBA"), QStringLiteral("Regulatory"), QStringLiteral("Verified"),
         QStringLiteral("360-Degree Roll-Hoop Visibility & IP65 Sealed Lens Housing"), QStringLiteral("The TSAL beacon SHALL be clearly visible from 3 m in direct sunlight across all horizontal azimuth angles."), QStringLiteral("360"), QStringLiteral("== 360"), QStringLiteral("deg"), QStringLiteral("Environmental"), QStringLiteral("Verified"),
         QStringLiteral("Fabricate Roll-Hoop TSAL Beacon PCB & Calibrate 58V Threshold"), QStringLiteral("Closed"), QStringLiteral("2026-11-20"), QStringLiteral("2026-12-05"), 100,
         QStringLiteral("Verify RTDS 86.4 dBA Sound Pressure Level in Acoustic Test"), QStringLiteral("Verified"), QStringLiteral("2026-12-06"), QStringLiteral("2026-12-17"), 100,
         QStringLiteral("Flash Rate"), QStringLiteral("3.2 Hz (Spec 2-5 Hz)"), QStringLiteral("RTDS SPL"), QStringLiteral("86.4 dBA @ 2 m"), QStringLiteral("Rule Ref"), QStringLiteral("FSAE EV.4.10 & EV.4.12"), QStringLiteral("PRC-REQ-001")},

        {pSaf, QStringLiteral("precharge_discharge"), QStringLiteral("Precharge & Discharge (AIRs)"), QStringLiteral("PRC"),
         QStringLiteral("Ethan Cole"), QStringLiteral("Electrical"), QStringLiteral("HV-Accumulator"), QStringLiteral("Rules"),
         QStringLiteral("SAF-SPEC-001"), QStringLiteral("SAF-REQ-001"), QStringLiteral("SAF-FEAT-001"), QStringLiteral("SAF-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("Dual Kilovac EV200 AIRs, >= 90% DC-link precharge relay/resistor, and fail-safe NC active discharge bleeding HV < 60V in <= 5 s."),
         QStringLiteral("DC-Link Precharge >= 90% Vbus Before AIR+ Closure"), QStringLiteral("The precharge circuit SHALL charge inverter DC-link capacitors to >= 90% accumulator voltage prior to closing AIR+."), QStringLiteral("90"), QStringLiteral(">= 90"), QStringLiteral("% Vbus"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Active HV Bus Discharge to < 60 V DC in <= 5.0 s (EV.6.6)"), QStringLiteral("A normally-closed fail-safe discharge relay and 100W wirewound bank SHALL discharge V_bus < 60 V within <= 5.0 s."), QStringLiteral("5.0"), QStringLiteral("<= 5.0"), QStringLiteral("s"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("AIR Mechanical Aux-Contact Weld Detection Interlock"), QStringLiteral("Auxiliary mirror contacts on both AIR+ and AIR- SHALL be monitored by TSAL/BMS to detect welded contacts."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% detect"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Assemble AIR Box (2x Kilovac EV200), Precharge & 100W Discharge Bank"), QStringLiteral("InReview"), QStringLiteral("2026-12-14"), QStringLiteral("2026-12-28"), 85,
         QStringLiteral("Replace Freewheeling Diode with 36V Bidirectional TVS Clamp on AIR Coils"), QStringLiteral("InProgress"), QStringLiteral("2026-12-20"), QStringLiteral("2026-12-27"), 50,
         QStringLiteral("Main Contactors"), QStringLiteral("2x TE Kilovac EV200"), QStringLiteral("Discharge Time"), QStringLiteral("1.82 s (<= 5.0 s)"), QStringLiteral("Precharge Resistor"), QStringLiteral("470 Ohm 100W Pulse"), QStringLiteral("ACC-REQ-001")},

        // ---- Under TRV (3) ----
        {pTrv, QStringLiteral("hv_accumulator"), QStringLiteral("HV Accumulator Pack (400V)"), QStringLiteral("ACC"),
         QStringLiteral("Ryan Foster"), QStringLiteral("Electrical"), QStringLiteral("HV-Accumulator"), QStringLiteral("HRS"),
         QStringLiteral("TRV-SPEC-001"), QStringLiteral("FSAE-REQ-001"), QStringLiteral("TRV-FEAT-001"), QStringLiteral("TRV-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("96S4P Molicel P45B 400V pack (6.8 kWh) in 6 removable <= 120V / <= 6 MJ segments, Al/CFRP fire-retardant container, HVD, and fuses."),
         QStringLiteral("6 Removable HV Segments <= 120 V / <= 6.0 MJ & Toolless HVD"), QStringLiteral("The 96S4P accumulator SHALL divide into 6 removable segments <= 120 V / <= 6.0 MJ with toolless HVD and per-segment fuses (EV.5.3)."), QStringLiteral("120"), QStringLiteral("<= 120"), QStringLiteral("V/seg"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Laser-Welded Copper Busbars <= 4.0 mV Drop @ 100 A & UL94-V0"), QStringLiteral("Internal cell carriers SHALL meet UL94-V0 and busbar joints SHALL exhibit <= 4.0 mV drop and <= 65 C under 140 A continuous."), QStringLiteral("4.0"), QStringLiteral("<= 4.0"), QStringLiteral("mV"), QStringLiteral("Manufacturing"), QStringLiteral("Implemented"),
         QStringLiteral("Fire-Retardant Al 6061 / CFRP Container & Hand Cart (EV.5.7)"), QStringLiteral("The accumulator container SHALL pass 20g/20g/40g structural checks and transport on a dead-man-braked hand cart."), QStringLiteral("47.5"), QStringLiteral("<= 47.5"), QStringLiteral("kg pack"), QStringLiteral("Structural"), QStringLiteral("Approved"),
         QStringLiteral("Assemble 6x 16S4P Molicel P45B Segments, HVD & CFRP/Al Container"), QStringLiteral("Blocked"), QStringLiteral("2026-12-02"), QStringLiteral("2026-12-23"), 44,
         QStringLiteral("Fabricate Dead-Man-Braked Accumulator Hand Cart & External Charger"), QStringLiteral("Ready"), QStringLiteral("2027-01-08"), QStringLiteral("2027-01-22"), 0,
         QStringLiteral("Pack Topology"), QStringLiteral("96S4P (6.8 kWh / 403.2V Max)"), QStringLiteral("Cell Chemistry"), QStringLiteral("Molicel INR21700-P45B"), QStringLiteral("Segment Energy"), QStringLiteral("4.05 MJ (<= 6.0 MJ)"), QStringLiteral("FWL-REQ-001")},

        {pTrv, QStringLiteral("hv_harness"), QStringLiteral("High-Voltage Harness & HVIL"), QStringLiteral("HVH"),
         QStringLiteral("Ryan Foster"), QStringLiteral("Electrical"), QStringLiteral("Powertrain"), QStringLiteral("ICD"),
         QStringLiteral("TRV-SPEC-001"), QStringLiteral("ACC-REQ-001"), QStringLiteral("TRV-FEAT-001"), QStringLiteral("TRV-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("600V orange shielded 35 mm^2 HV power cabling with Amphenol Radlok / HVP800 touch-proof connectors and series HVIL loop."),
         QStringLiteral("600V Orange Shielded 35 mm^2 Cable & Radlok / HVP800 Connectors"), QStringLiteral("All HV power runs SHALL use 600V orange shielded 35 mm^2 cable with IP2X touch-proof Amphenol Radlok/HVP800 plugs."), QStringLiteral("600"), QStringLiteral(">= 600"), QStringLiteral("V rating"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("First-Break / Last-Make HVIL Interlock Wired in Series with SDC"), QStringLiteral("Disconnecting any HV connector SHALL open the HVIL pilot loop at least 3 mm before power contacts separate."), QStringLiteral("3.0"), QStringLiteral(">= 3.0"), QStringLiteral("mm lead"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("HV Braid Shield Ground Continuity <= 0.10 Ohm to Chassis"), QStringLiteral("All orange HV cable shields SHALL bond to chassis ground with <= 0.10 Ohm resistance per EV.4.4."), QStringLiteral("0.10"), QStringLiteral("<= 0.10"), QStringLiteral("Ohm"), QStringLiteral("Regulatory"), QStringLiteral("Verified"),
         QStringLiteral("Hydraulic-Crimp 35 mm^2 Orange Shielded HV Cables & HVIL Loop"), QStringLiteral("InProgress"), QStringLiteral("2026-12-14"), QStringLiteral("2027-01-03"), 62,
         QStringLiteral("Perform 500V Megger Insulation & Shield Continuity Sign-Off"), QStringLiteral("Ready"), QStringLiteral("2027-01-04"), QStringLiteral("2027-01-09"), 0,
         QStringLiteral("HV Cable"), QStringLiteral("Huber+Suhner RADOX 35 mm^2"), QStringLiteral("Connectors"), QStringLiteral("Amphenol HVP800 / Radlok"), QStringLiteral("Shield Bond"), QStringLiteral("0.04 Ohm Measured"), QStringLiteral("SDC-REQ-001")},

        {pTrv, QStringLiteral("motors_inverters"), QStringLiteral("Motors, Inverters & Liquid Cooling"), QStringLiteral("MOT"),
         QStringLiteral("Ryan Foster"), QStringLiteral("Thermal"), QStringLiteral("Powertrain"), QStringLiteral("HRS"),
         QStringLiteral("TRV-SPEC-001"), QStringLiteral("FSAE-REQ-001"), QStringLiteral("TRV-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("ASIL-C"),
         QStringLiteral("Dual 400V SiC inverters driving rear PMSM motors (80 kW / 240 N*m) with distilled-water coldplates and sidepod radiators."),
         QStringLiteral("80 kW Continuous Dual SiC Inverter & Motor Efficiency >= 94%"), QStringLiteral("The 400V SiC inverter and dual rear PMSM drive SHALL deliver 80 kW continuous with >= 94% peak conversion efficiency."), QStringLiteral("94"), QStringLiteral(">= 94"), QStringLiteral("% eff"), QStringLiteral("Performance"), QStringLiteral("Implemented"),
         QStringLiteral("Distilled-Water Liquid Cooling Loop (T_inv <= 65 C / T_mot <= 95 C)"), QStringLiteral("The pure distilled-water cooling system (T.7.4) SHALL hold T_inverter <= 65 C and T_motor <= 95 C in 35 C Endurance."), QStringLiteral("65"), QStringLiteral("<= 65"), QStringLiteral("C inv"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("1.5 Bar Hydrostatic Leak-Proof Cooling Circuit & High-Point Bleed"), QStringLiteral("All AN fittings, Pierburg CWA50 pump, and aluminum radiators SHALL pass a 1.5 bar hydrostatic test with zero leaks."), QStringLiteral("1.5"), QStringLiteral(">= 1.5"), QStringLiteral("bar"), QStringLiteral("Environmental"), QStringLiteral("Approved"),
         QStringLiteral("Commission Dual SiC Inverters & FOC Torque Maps on Dynamometer"), QStringLiteral("Ready"), QStringLiteral("2027-01-08"), QStringLiteral("2027-01-22"), 0,
         QStringLiteral("Assemble & 1.5-Bar Pressure-Test Distilled-Water Cooling Circuit"), QStringLiteral("Triaged"), QStringLiteral("2027-01-12"), QStringLiteral("2027-01-24"), 0,
         QStringLiteral("Inverter / Motor"), QStringLiteral("400V Dual SiC + 2x PMSM"), QStringLiteral("Coolant Pump"), QStringLiteral("Pierburg CWA50 (14 L/min)"), QStringLiteral("Coolant Fluid"), QStringLiteral("100% Distilled Water (T.7.4)"), QStringLiteral("SDP-REQ-001")},

        // ---- Under STR (4) ----
        {pStr, QStringLiteral("spaceframe_ses"), QStringLiteral("Tubular Spaceframe & SES"), QStringLiteral("CHS"),
         QStringLiteral("Daniel Carter"), QStringLiteral("Structural"), QStringLiteral("Chassis4130"), QStringLiteral("Rules"),
         QStringLiteral("STR-SPEC-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("STR-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("SIL-3"),
         QStringLiteral("SAE 4130 chromoly tubular spaceframe complying with FSAE T.3.2, SES approval, 95th-percentile Percy clearance, and FEA rigidity."),
         QStringLiteral("SAE 4130 Tubular Spaceframe & Approved SES (FSAE T.3.2)"), QStringLiteral("Main and Front Hoops SHALL use continuous SAE 4130 25.4x2.41 mm tubing with mill certificates and zero-comment SES approval."), QStringLiteral("2.41"), QStringLiteral(">= 2.41"), QStringLiteral("mm wall"), QStringLiteral("Regulatory"), QStringLiteral("Approved"),
         QStringLiteral("Torsional Rigidity >= 2,800 N*m/deg at Frame Mass <= 31 kg"), QStringLiteral("Complete spaceframe FEA and bench torsion test SHALL achieve >= 2,800 N*m/deg while holding frame mass <= 31 kg."), QStringLiteral("2800"), QStringLiteral(">= 2800"), QStringLiteral("N*m/deg"), QStringLiteral("Performance"), QStringLiteral("Verified"),
         QStringLiteral("95th-Percentile Percy Template Clearance >= 50 mm & 13 kN Belt Tabs"), QStringLiteral("Cockpit geometry SHALL clear the Percy template by >= 50 mm with 6-point harness anchors validated to 13 kN."), QStringLiteral("50"), QStringLiteral(">= 50"), QStringLiteral("mm"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Complete & Submit Structural Equivalency Spreadsheet (SES) Package"), QStringLiteral("Verified"), QStringLiteral("2026-11-08"), QStringLiteral("2026-12-02"), 100,
         QStringLiteral("Run ANSYS Torsional Stiffness FEA & Bench Correlation Rig"), QStringLiteral("Verified"), QStringLiteral("2026-11-10"), QStringLiteral("2026-11-26"), 100,
         QStringLiteral("Tubing Spec"), QStringLiteral("SAE 4130 Chromoly Normalized"), QStringLiteral("Torsional FEA"), QStringLiteral("3,140 N*m/deg (29.4 kg)"), QStringLiteral("Rule Ref"), QStringLiteral("FSAE T.3 / SES"), QStringLiteral("KIN-REQ-001")},

        {pStr, QStringLiteral("impact_attenuator"), QStringLiteral("Impact Attenuator (IA & AIP)"), QStringLiteral("IAT"),
         QStringLiteral("Daniel Carter"), QStringLiteral("Safety"), QStringLiteral("ImpactAttenuator"), QStringLiteral("Rules"),
         QStringLiteral("STR-SPEC-001"), QStringLiteral("CHS-REQ-001"), QStringLiteral("STR-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("Aluminum 5052 honeycomb crash structure and 4130 Anti-Intrusion Plate qualified via 300 kg @ 7 m/s Drop Test (T.3.19)."),
         QStringLiteral("Drop Test Absorption >= 7,300 J (<= 20g Avg / <= 40g Peak)"), QStringLiteral("The Al 5052 honeycomb IA and 1.5 mm 4130 AIP SHALL absorb >= 7,300 J at 7 m/s keeping avg <= 20g and peak <= 40g."), QStringLiteral("7300"), QStringLiteral(">= 7300"), QStringLiteral("J"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Structural Epoxy DP420 Bond + 4x Shear Pins on AIP"), QStringLiteral("The IA-to-AIP attachment SHALL survive 20 kN transverse load using 3M DP420 structural epoxy and 4 positive shear pins."), QStringLiteral("20"), QStringLiteral(">= 20"), QStringLiteral("kN"), QStringLiteral("Structural"), QStringLiteral("Verified"),
         QStringLiteral("Official IAD Report Submission with CFC 60 Filtered Trace"), QStringLiteral("The Impact Attenuator Data (IAD) report SHALL include 10 kHz accelerometer data filtered per SAE J211 CFC 60."), QStringLiteral("10"), QStringLiteral(">= 10"), QStringLiteral("kHz"), QStringLiteral("Regulatory"), QStringLiteral("Verified"),
         QStringLiteral("Execute 300 kg @ 7 m/s Official Impact Attenuator Drop Test"), QStringLiteral("Closed"), QStringLiteral("2026-11-16"), QStringLiteral("2026-12-04"), 100,
         QStringLiteral("Compile & Submit Impact Attenuator Data (IAD) Compliance Report"), QStringLiteral("Closed"), QStringLiteral("2026-12-05"), QStringLiteral("2026-12-10"), 100,
         QStringLiteral("Core Material"), QStringLiteral("Al 5052 Honeycomb 8.1 pcf"), QStringLiteral("Drop Test Result"), QStringLiteral("16.8g Avg / 31.2g Peak"), QStringLiteral("Energy Absorbed"), QStringLiteral("7,620 J (>= 7,300 J)"), QStringLiteral("CHS-REQ-001")},

        {pStr, QStringLiteral("tig_welding_jig"), QStringLiteral("TIG Welding Jig & Manufacturing"), QStringLiteral("JIG"),
         QStringLiteral("Daniel Carter"), QStringLiteral("Manufacturing"), QStringLiteral("Chassis4130"), QStringLiteral("HRS"),
         QStringLiteral("STR-SPEC-001"), QStringLiteral("CHS-REQ-001"), QStringLiteral("STR-FEAT-001"), QStringLiteral("STR-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("Laser-cut interlocked steel welding fixture, CNC tube notching, AWS D17.1 TIG welding, and 100% dye-penetrant weld NDT."),
         QStringLiteral("Suspension Pickup Dimensional Tolerance <= +/- 0.5 mm on Jig"), QStringLiteral("The laser-cut steel welding jig SHALL locate all 32 suspension and accumulator brackets within +/- 0.5 mm of master CAD."), QStringLiteral("0.5"), QStringLiteral("+/- 0.5"), QStringLiteral("mm"), QStringLiteral("Manufacturing"), QStringLiteral("Implemented"),
         QStringLiteral("AWS D17.1 Qualified TIG Welds & 100% Dye-Penetrant NDT"), QStringLiteral("All primary structural 4130 joints SHALL be TIG-welded with ER70S-2 filler and pass 100% liquid dye-penetrant inspection."), QStringLiteral("0"), QStringLiteral("== 0"), QStringLiteral("cracks"), QStringLiteral("Manufacturing"), QStringLiteral("Approved"),
         QStringLiteral("Controlled Weld Sequence Limiting Frame Distortion <= 1.2 mm"), QStringLiteral("Symmetric tack-and-weld staging SHALL hold overall frame twist distortion <= 1.2 mm after un-clamping."), QStringLiteral("1.2"), QStringLiteral("<= 1.2"), QStringLiteral("mm"), QStringLiteral("Manufacturing"), QStringLiteral("InReview"),
         QStringLiteral("Assemble CNC Laser Welding Jig & TIG-Weld 4130 Spaceframe"), QStringLiteral("InProgress"), QStringLiteral("2026-12-01"), QStringLiteral("2026-12-18"), 48,
         QStringLiteral("Perform 100% Dye-Penetrant Weld Inspection & Powder Coating"), QStringLiteral("New"), QStringLiteral("2027-01-06"), QStringLiteral("2027-01-15"), 0,
         QStringLiteral("Filler Rod"), QStringLiteral("ER70S-2 (AWS D17.1)"), QStringLiteral("NDT Method"), QStringLiteral("100% Dye Penetrant"), QStringLiteral("Pickup Accuracy"), QStringLiteral("+/- 0.5 mm"), QStringLiteral("CHS-REQ-001")},

        {pStr, QStringLiteral("firewall_mounts"), QStringLiteral("Firewall & Accumulator Mounts"), QStringLiteral("FWL"),
         QStringLiteral("Daniel Carter"), QStringLiteral("Structural"), QStringLiteral("Firewall"), QStringLiteral("Rules"),
         QStringLiteral("STR-SPEC-001"), QStringLiteral("CHS-REQ-001"), QStringLiteral("STR-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("20g/20g/40g EV.5.5 accumulator mounting hardpoints, dual-layer Al 6061 + Nomex UL94-V0 firewall, and 1.5 kN aero chassis mounts."),
         QStringLiteral("EV.5.5 Accumulator Mounting Load Case (20g / 20g / 40g)"), QStringLiteral("Eight M8 Grade 10.9 mounts SHALL retain the 48 kg HV accumulator under 20g long, 20g lat, and 40g vertical loads with FoS >= 1.5."), QStringLiteral("40"), QStringLiteral(">= 40"), QStringLiteral("g vert"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Dual-Layer Al 6061 1.5 mm + Nomex UL94-V0 Sealed Firewall"), QStringLiteral("The firewall SHALL completely seal the driver cockpit from HV and fluids with fire-retardant EPDM pass-through grommets (EV.4.5)."), QStringLiteral("1.5"), QStringLiteral(">= 1.5"), QStringLiteral("mm Al"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Chassis Aero Hardpoints Supporting 1.5 kN Front & Rear Loads"), QStringLiteral("Welded chassis wing mounts SHALL carry 1.5 kN combined downforce and drag with <= 1.0 mm local deflection."), QStringLiteral("1.5"), QStringLiteral(">= 1.5"), QStringLiteral("kN"), QStringLiteral("Structural"), QStringLiteral("Approved"),
         QStringLiteral("Fabricate Al/Nomex Firewall & 20g/40g Accumulator Mounts"), QStringLiteral("Blocked"), QStringLiteral("2026-12-16"), QStringLiteral("2027-01-02"), 30,
         QStringLiteral("Re-Cut Firewall HVIL Clearance Window & Install UL94-V0 Grommet"), QStringLiteral("InProgress"), QStringLiteral("2026-12-21"), QStringLiteral("2026-12-29"), 55,
         QStringLiteral("Mount Fasteners"), QStringLiteral("8x M8 Grade 10.9 (FoS 2.18)"), QStringLiteral("Firewall Layers"), QStringLiteral("1.5 mm 6061-T6 + Nomex"), QStringLiteral("Open Defect"), QStringLiteral("FWL-DEF-001 (6 mm Clash)"), QStringLiteral("ACC-REQ-001")},

        // ---- Under VDY (5) ----
        {pVdy, QStringLiteral("suspension_kinematics"), QStringLiteral("Suspension Kinematics & Pushrods"), QStringLiteral("KIN"),
         QStringLiteral("Chloe Bennett"), QStringLiteral("VehicleDynamics"), QStringLiteral("Suspension"), QStringLiteral("HRS"),
         QStringLiteral("VDY-SPEC-001"), QStringLiteral("MEC-REQ-001"), QStringLiteral("VDY-FEAT-001"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Sprint-03-PDR-Freeze"), QStringLiteral("ASIL-C"),
         QStringLiteral("Front/rear unequal-length double wishbone geometry with pull/pushrod bellcranks, Penske 7800 dampers, and positive bearing capture."),
         QStringLiteral("Double Wishbone Kinematics: Camber Gain -0.8 deg/deg & Bump Steer <= 0.1 deg"), QStringLiteral("Front and rear double wishbones SHALL deliver +/- 30 mm wheel travel, -0.8 deg/deg roll camber gain, and <= 0.1 deg bump steer."), QStringLiteral("0.1"), QStringLiteral("<= 0.1"), QStringLiteral("deg"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Carbon/4130 Control Arms with T.6.2 Positive Bearing Retention"), QStringLiteral("All control arms and pushrods SHALL include spherical bearing capture washers and achieve buckling FoS >= 2.0."), QStringLiteral("2.0"), QStringLiteral(">= 2.0"), QStringLiteral("FoS"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Tunable Anti-Roll Bar & Corner-Weight Balance 46% Front / 54% Rear"), QStringLiteral("Blade-adjustable ARBs and threaded pushrods SHALL set 46/54 static weight distribution within +/- 0.5%."), QStringLiteral("46"), QStringLiteral("+/- 0.5"), QStringLiteral("% F"), QStringLiteral("Performance"), QStringLiteral("Implemented"),
         QStringLiteral("Freeze OptimumK Double Wishbone Pickup Points & Bellcrank Ratios"), QStringLiteral("Closed"), QStringLiteral("2026-11-06"), QStringLiteral("2026-11-26"), 100,
         QStringLiteral("Bond Carbon Control Arms & Perform Corner-Weight Laser Alignment"), QStringLiteral("Ready"), QStringLiteral("2027-01-12"), QStringLiteral("2027-02-05"), 0,
         QStringLiteral("Wheel Travel"), QStringLiteral("+/- 30 mm (MR 1.05)"), QStringLiteral("Roll Center"), QStringLiteral("28 mm F / 42 mm R"), QStringLiteral("Dampers"), QStringLiteral("4x Penske 7800 2-Way"), QStringLiteral("SUS-REQ-001")},

        {pVdy, QStringLiteral("uprights_hubs"), QStringLiteral("CNC Uprights, Hubs & Half-Shafts"), QStringLiteral("UPR"),
         QStringLiteral("Chloe Bennett"), QStringLiteral("Manufacturing"), QStringLiteral("Uprights"), QStringLiteral("HRS"),
         QStringLiteral("VDY-SPEC-001"), QStringLiteral("KIN-REQ-001"), QStringLiteral("VDY-FEAT-001"), QStringLiteral("VDY-MS-001"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("ASIL-C"),
         QStringLiteral("Topology-optimized 5-axis CNC Al 7075-T6 uprights, titanium wheel studs, angular-contact bearings, and tripod half-shafts."),
         QStringLiteral("5-Axis CNC Al 7075-T6 Uprights — Combined 2.5g/2.0g FoS >= 1.8"), QStringLiteral("All four 7075-T6 uprights SHALL withstand 2.5g braking + 2.0g lateral cornering with fatigue FoS >= 1.8 and mass <= 540 g each."), QStringLiteral("1.8"), QStringLiteral(">= 1.8"), QStringLiteral("FoS"), QStringLiteral("Structural"), QStringLiteral("Approved"),
         QStringLiteral("ISO H7 Bearing Bore Tolerance (+0.025 / -0.000 mm) CMM Verified"), QStringLiteral("Every upright bearing housing bore SHALL be 100% CMM-inspected to ISO H7 concentricity preventing outer-race slip."), QStringLiteral("0.025"), QStringLiteral("+0.025/-0"), QStringLiteral("mm"), QStringLiteral("Manufacturing"), QStringLiteral("Approved"),
         QStringLiteral("4340 Splined Half-Shafts Rated for 480 N*m Peak Wheel Torque"), QStringLiteral("Heat-treated 4340 rear half-shafts and CV tripods SHALL survive 480 N*m peak launch torque with >= 10^6 cycle life."), QStringLiteral("480"), QStringLiteral(">= 480"), QStringLiteral("N*m"), QStringLiteral("Structural"), QStringLiteral("Implemented"),
         QStringLiteral("5-Axis CNC Machine 4x Al 7075-T6 Uprights & Hubs"), QStringLiteral("Ready"), QStringLiteral("2026-12-22"), QStringLiteral("2027-01-20"), 15,
         QStringLiteral("Run 100% CMM Bearing Bore Qualification & Press Angular Bearings"), QStringLiteral("New"), QStringLiteral("2027-01-21"), QStringLiteral("2027-01-26"), 0,
         QStringLiteral("Upright Alloy"), QStringLiteral("Al 7075-T6 (518 g CAD)"), QStringLiteral("Bore Tolerance"), QStringLiteral("ISO H7 (+0.025/-0.000)"), QStringLiteral("Half-Shafts"), QStringLiteral("4340 Chromoly Splined"), QStringLiteral("WSS-REQ-001")},

        {pVdy, QStringLiteral("steering_system"), QStringLiteral("Steering Rack & Collapsible Column"), QStringLiteral("STRG"),
         QStringLiteral("Chloe Bennett"), QStringLiteral("VehicleDynamics"), QStringLiteral("Steering"), QStringLiteral("Rules"),
         QStringLiteral("VDY-SPEC-001"), QStringLiteral("KIN-REQ-001"), QStringLiteral("VDY-FEAT-001"), QStringLiteral("VDY-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("Custom 7075-T6 rack-and-pinion delivering 75% Ackermann, <= 3 deg freeplay, SFI quick-release, and collapsible column (T.6.1)."),
         QStringLiteral("75% Ackermann Geometry & Total Steering Freeplay <= 3.0 deg (T.6.1)"), QStringLiteral("The steering system SHALL deliver 75% Ackermann, <= 4.5 m turning radius, and <= 3.0 deg total freeplay at the handwheel."), QStringLiteral("3.0"), QStringLiteral("<= 3.0"), QStringLiteral("deg"), QStringLiteral("Safety"), QStringLiteral("Implemented"),
         QStringLiteral("Collapsible Steering Shaft & SFI 42.1 Quick-Release Hub"), QStringLiteral("The steering column SHALL incorporate two U-joints with positive spline retention and single-action SFI quick-release."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% SFI"), QStringLiteral("Regulatory"), QStringLiteral("Approved"),
         QStringLiteral("Peak Steering Effort <= 14 N*m Under 2.0g Cornering"), QStringLiteral("Scrub radius (12 mm) and pneumatic trail SHALL keep peak driver steering torque <= 14 N*m at 2.0g lateral acceleration."), QStringLiteral("14"), QStringLiteral("<= 14"), QStringLiteral("N*m"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Machine Custom Rack Housing & Assemble Collapsible Steering Column"), QStringLiteral("InProgress"), QStringLiteral("2026-12-14"), QStringLiteral("2027-01-12"), 52,
         QStringLiteral("Verify <= 3 deg Freeplay & Turning Radius on Alignment Plate"), QStringLiteral("New"), QStringLiteral("2027-01-24"), QStringLiteral("2027-01-28"), 0,
         QStringLiteral("Ackermann"), QStringLiteral("75% Anti-Parallel"), QStringLiteral("Lock-to-Lock"), QStringLiteral("240 deg (+/- 120 deg)"), QStringLiteral("Rule Ref"), QStringLiteral("FSAE T.6.1"), QStringLiteral("DSP-REQ-001")},

        {pVdy, QStringLiteral("brakes_system"), QStringLiteral("Dual-Circuit Brakes & Balance Bar"), QStringLiteral("BRK"),
         QStringLiteral("Chloe Bennett"), QStringLiteral("Safety"), QStringLiteral("Brakes"), QStringLiteral("Rules"),
         QStringLiteral("VDY-SPEC-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("VDY-FEAT-001"), QStringLiteral("VDY-MS-001"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("ASIL-D"),
         QStringLiteral("Independent front/rear hydraulic brake circuits with adjustable balance bar, AP Racing calipers, floating 410 SS rotors, and 2000 N pedal."),
         QStringLiteral("Simultaneous 4-Wheel Lockup at <= 650 N Pedal Force (T.7.1)"), QStringLiteral("Dual independent hydraulic circuits SHALL lock all 4 wheels simultaneously on dry asphalt at <= 650 N driver pedal force."), QStringLiteral("650"), QStringLiteral("<= 650"), QStringLiteral("N pedal"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Pedal Assembly Structural Proof Load >= 2,000 N (T.7.2)"), QStringLiteral("The 7075-T6 pedal box and balance bar SHALL withstand 2,000 N foot force without yielding (FoS >= 1.5)."), QStringLiteral("2000"), QStringLiteral(">= 2000"), QStringLiteral("N"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Brake-Over-Travel Switch (BOTS) & Dual Pressure Transducers"), QStringLiteral("Failure of either hydraulic circuit SHALL actuate the mechanical BOTS wired into the SDC and log pressure drop via DAQ."), QStringLiteral("150"), QStringLiteral("0-150"), QStringLiteral("bar"), QStringLiteral("Safety"), QStringLiteral("Approved"),
         QStringLiteral("Integrate Dual-Circuit Brake Lines, Balance Bar & Floating Rotors"), QStringLiteral("Triaged"), QStringLiteral("2027-01-10"), QStringLiteral("2027-01-26"), 0,
         QStringLiteral("Pressure-Bleed DOT 5.1 Circuits & Validate 4-Wheel Lockup on Track"), QStringLiteral("New"), QStringLiteral("2027-02-01"), QStringLiteral("2027-02-08"), 0,
         QStringLiteral("Calipers"), QStringLiteral("4x AP Racing CP4226"), QStringLiteral("Rotors"), QStringLiteral("220 mm Floating 410 SS"), QStringLiteral("Fluid"), QStringLiteral("DOT 5.1 (270 C Dry)"), QStringLiteral("BSPD-REQ-001")},

        {pVdy, QStringLiteral("tire_lap_sim"), QStringLiteral("Tire Modeling (TTC) & Lap Sim"), QStringLiteral("TIR"),
         QStringLiteral("Chloe Bennett"), QStringLiteral("VehicleDynamics"), QStringLiteral("Suspension"), QStringLiteral("SRS"),
         QStringLiteral("VDY-SPEC-001"), QStringLiteral("FSAE-REQ-005"), QStringLiteral("VDY-FEAT-001"), QStringLiteral("FSAE-MS-002"), QStringLiteral("Sprint-01-Concept-Rules"), QStringLiteral("QM"),
         QStringLiteral("FSAE Tire Test Consortium (TTC) Pacejka Magic Formula 6.1 fitting and quasi-steady-state / transient Lap Time Simulation."),
         QStringLiteral("Pacejka MF6.1 Fit to Hoosier 16x7.5-10 R20 TTC Data (RMSE < 4%)"), QStringLiteral("MF6.1 lateral and longitudinal coefficients fitted to TTC Round 9 data SHALL match raw force data within < 4% RMSE."), QStringLiteral("4.0"), QStringLiteral("< 4.0"), QStringLiteral("% RMSE"), QStringLiteral("Performance"), QStringLiteral("Verified"),
         QStringLiteral("Lap Time Simulator Autocross Prediction Accuracy <= 2.5%"), QStringLiteral("The MATLAB/OptimumLap simulator SHALL predict Autocross lap time and energy consumption within <= 2.5% of track logs."), QStringLiteral("2.5"), QStringLiteral("<= 2.5"), QStringLiteral("% err"), QStringLiteral("Performance"), QStringLiteral("Verified"),
         QStringLiteral("Points-Sensitivity Trade Study (Mass vs Aero CL*A vs Power)"), QStringLiteral("Sensitivity curves SHALL quantify competition points per kg, per 0.1 CL*A, and per kWh to guide CDR design trade-offs."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% traced"), QStringLiteral("Functional"), QStringLiteral("Verified"),
         QStringLiteral("Fit Pacejka MF6.1 Tire Model to TTC Round 9 Hoosier R20 Data"), QStringLiteral("Closed"), QStringLiteral("2026-10-20"), QStringLiteral("2026-11-05"), 100,
         QStringLiteral("Publish Mass/Downforce/Energy Competition Points Sensitivity Study"), QStringLiteral("Closed"), QStringLiteral("2026-11-06"), QStringLiteral("2026-11-18"), 100,
         QStringLiteral("Tire Compound"), QStringLiteral("Hoosier 16x7.5-10 R20"), QStringLiteral("Peak Mu (Lat)"), QStringLiteral("2.18 @ 800 N / 12 psi"), QStringLiteral("Sim Tool"), QStringLiteral("MATLAB + OptimumLap"), QStringLiteral("FWN-REQ-001")},

        // ---- Under AER (5) ----
        {pAer, QStringLiteral("front_wing"), QStringLiteral("CFRP Multi-Element Front Wing"), QStringLiteral("FWN"),
         QStringLiteral("Sofia Alvarez"), QStringLiteral("Aerodynamics"), QStringLiteral("FrontWing"), QStringLiteral("HRS"),
         QStringLiteral("AER-SPEC-001"), QStringLiteral("AER-REQ-001"), QStringLiteral("AER-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("3-element prepreg CFRP front wing with footplates, outwash endplates, quick-release swan-neck mounts, and sacrificial skid blocks."),
         QStringLiteral("Front Wing Downforce >= 440 N @ 20 m/s (46% Aero Balance)"), QStringLiteral("The 3-element CFRP front wing SHALL produce >= 440 N at 20 m/s maintaining 46% +/- 2% vehicle front aero balance."), QStringLiteral("440"), QStringLiteral(">= 440"), QStringLiteral("N"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Static Tip Deflection <= 10 mm Under 200 N & T.8 Edge Radii"), QStringLiteral("Wing elements SHALL maintain >= 1.5 mm leading-edge radius (T.8.3) and deflect <= 10 mm under 200 N tip test load."), QStringLiteral("10"), QStringLiteral("<= 10"), QStringLiteral("mm"), QStringLiteral("Structural"), QStringLiteral("Approved"),
         QStringLiteral("Quick-Release Front Wing Assembly Mass <= 4.6 kg"), QStringLiteral("Complete front wing, endplates, and swan-neck mounts SHALL weigh <= 4.6 kg and detach in <= 60 s."), QStringLiteral("4.6"), QStringLiteral("<= 4.6"), QStringLiteral("kg"), QStringLiteral("Manufacturing"), QStringLiteral("InReview"),
         QStringLiteral("CNC-Mill Front Wing PU Molds & Vacuum-Infuse 3 CFRP Elements"), QStringLiteral("InProgress"), QStringLiteral("2026-12-15"), QStringLiteral("2027-01-16"), 44,
         QStringLiteral("Execute 200 N Static Deflection & Delrin Skid Block Fit Check"), QStringLiteral("Ready"), QStringLiteral("2027-01-22"), QStringLiteral("2027-01-29"), 0,
         QStringLiteral("Airfoil Profile"), QStringLiteral("S1223 Main + Dual Flaps"), QStringLiteral("Wing Span"), QStringLiteral("1,420 mm (T.8 Legal)"), QStringLiteral("Target Mass"), QStringLiteral("4.45 kg Prepreg CFRP"), QStringLiteral("FWL-REQ-003")},

        {pAer, QStringLiteral("rear_wing_drs"), QStringLiteral("Rear Wing & Active DRS"), QStringLiteral("RWN"),
         QStringLiteral("Sofia Alvarez"), QStringLiteral("Aerodynamics"), QStringLiteral("RearWingDRS"), QStringLiteral("HRS"),
         QStringLiteral("AER-SPEC-001"), QStringLiteral("AER-REQ-001"), QStringLiteral("AER-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("QM"),
         QStringLiteral("High-camber 3-element CFRP rear wing with VCU-controlled active DRS flap and spring-return fail-safe closure."),
         QStringLiteral("Active DRS Drag Reduction >= 22% & Fail-Safe Closure <= 180 ms"), QStringLiteral("Opening the upper rear wing DRS flaps SHALL reduce vehicle drag by >= 22% with spring-return fail-safe closure in <= 180 ms."), QStringLiteral("22"), QStringLiteral(">= 22"), QStringLiteral("% drag"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Rear Wing Downforce >= 330 N @ 20 m/s (DRS Closed)"), QStringLiteral("With DRS closed, the rear wing assembly SHALL generate >= 330 N downforce at 20 m/s inside the T.8.2 bounding box."), QStringLiteral("330"), QStringLiteral(">= 330"), QStringLiteral("N"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Zero Aeroelastic Flutter Up to 35 m/s Straight-Line Speed"), QStringLiteral("Aluminum swan-neck uprights and carbon ribs SHALL prevent flap flutter up to 35 m/s."), QStringLiteral("35"), QStringLiteral(">= 35"), QStringLiteral("m/s"), QStringLiteral("Structural"), QStringLiteral("Approved"),
         QStringLiteral("Lay Up Rear Wing CFRP Elements & Assemble Fail-Safe DRS Linkage"), QStringLiteral("Ready"), QStringLiteral("2027-01-05"), QStringLiteral("2027-01-24"), 12,
         QStringLiteral("Bench-Verify DRS Power-Loss Spring Closure <= 150 ms"), QStringLiteral("Verified"), QStringLiteral("2026-12-12"), QStringLiteral("2026-12-18"), 100,
         QStringLiteral("DRS Actuator"), QStringLiteral("24V Brushless Servo + Spring"), QStringLiteral("Measured Closure"), QStringLiteral("135 ms Fail-Safe"), QStringLiteral("Drag Drop"), QStringLiteral("-24.5% CFD"), QStringLiteral("VCL-REQ-003")},

        {pAer, QStringLiteral("undertray_diffuser"), QStringLiteral("Ground-Effect Undertray & Diffuser"), QStringLiteral("UND"),
         QStringLiteral("Sofia Alvarez"), QStringLiteral("Aerodynamics"), QStringLiteral("UndertrayDiffuser"), QStringLiteral("HRS"),
         QStringLiteral("AER-SPEC-001"), QStringLiteral("AER-REQ-001"), QStringLiteral("AER-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("QM"),
         QStringLiteral("CFRP/Divinycell H80 sandwich floor with dual Venturi tunnels, vortex strakes, and 180 N ground-effect downforce."),
         QStringLiteral("Undertray & Venturi Diffuser Downforce >= 195 N @ 20 m/s"), QStringLiteral("Dual Venturi tunnels and rear diffuser strakes SHALL produce >= 195 N low-drag downforce at 35 mm ride height."), QStringLiteral("195"), QStringLiteral(">= 195"), QStringLiteral("N"), QStringLiteral("Performance"), QStringLiteral("Implemented"),
         QStringLiteral("400 N Static Floor Load Deflection <= 10 mm"), QStringLiteral("The CFRP/Divinycell H80 sandwich floor SHALL deflect <= 10 mm under 400 N load with zero core crushing."), QStringLiteral("10"), QStringLiteral("<= 10"), QStringLiteral("mm"), QStringLiteral("Structural"), QStringLiteral("Approved"),
         QStringLiteral("Minimum Ground Clearance >= 35 mm Under Full Aero Compression"), QStringLiteral("Floor strakes SHALL remain >= 25 mm off asphalt under peak 965 N downforce + 1.5g braking pitch."), QStringLiteral("25"), QStringLiteral(">= 25"), QStringLiteral("mm dyn"), QStringLiteral("Mechanical"), QStringLiteral("Approved"),
         QStringLiteral("Vacuum-Bag CFRP/Divinycell Undertray & Venturi Diffuser Strakes"), QStringLiteral("New"), QStringLiteral("2027-01-08"), QStringLiteral("2027-01-26"), 0,
         QStringLiteral("Install Quick-Release Dzus Floor Fasteners & Static 400 N Proof Test"), QStringLiteral("New"), QStringLiteral("2027-01-27"), QStringLiteral("2027-02-02"), 0,
         QStringLiteral("Core Material"), QStringLiteral("Divinycell H80 10 mm"), QStringLiteral("Skin Layup"), QStringLiteral("2x 200 gsm 2x2 Twill CFRP"), QStringLiteral("L/D Contribution"), QStringLiteral("6.4 Tunnel Efficiency"), QStringLiteral("SUS-REQ-003")},

        {pAer, QStringLiteral("sidepods_cooling"), QStringLiteral("Sidepods & Radiator Cooling Ducts"), QStringLiteral("SDP"),
         QStringLiteral("Sofia Alvarez"), QStringLiteral("Thermal"), QStringLiteral("SidepodsCooling"), QStringLiteral("HRS"),
         QStringLiteral("AER-SPEC-001"), QStringLiteral("MOT-REQ-002"), QStringLiteral("AER-FEAT-001"), QStringLiteral("VDY-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("QM"),
         QStringLiteral("Convergent CFRP sidepod ducts sealing airflow into dual angled aluminum radiators while energizing rear diffuser flow."),
         QStringLiteral("Radiator Core Mass Airflow >= 0.45 kg/s at 15 m/s"), QStringLiteral("Sidepod inlet diffusers SHALL deliver >= 0.45 kg/s airflow through radiator cores at 15 m/s with <= 18% cooling drag penalty."), QStringLiteral("0.45"), QStringLiteral(">= 0.45"), QStringLiteral("kg/s"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("EPDM Perimeter Sealing Eliminating Core Bypass Air"), QStringLiteral("Closed-cell EPDM foam gaskets SHALL seal 100% of radiator perimeters against sidepod shrouds."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% seal"), QStringLiteral("Manufacturing"), QStringLiteral("Implemented"),
         QStringLiteral("Tool-Free Sidepod Removal in <= 2 min for Trackside Inspection"), QStringLiteral("Quarter-turn fasteners SHALL allow full sidepod removal in <= 2 min for radiator and HV harness access."), QStringLiteral("2"), QStringLiteral("<= 2"), QStringLiteral("min"), QStringLiteral("NonFunctional"), QStringLiteral("Approved"),
         QStringLiteral("Laminate Left & Right CFRP Sidepods & Seal Radiator Shrouds"), QStringLiteral("InProgress"), QStringLiteral("2026-12-10"), QStringLiteral("2026-12-22"), 28,
         QStringLiteral("Flow-Test Radiator Exit Louvers with Anemometer & Smoke Wand"), QStringLiteral("Ready"), QStringLiteral("2027-01-14"), QStringLiteral("2027-01-22"), 0,
         QStringLiteral("Core Airflow"), QStringLiteral("0.49 kg/s CFD @ 15 m/s"), QStringLiteral("Radiator Area"), QStringLiteral("2x 240 x 190 mm Al Core"), QStringLiteral("Sealing"), QStringLiteral("Closed-Cell EPDM Trim"), QStringLiteral("MOT-REQ-002")},

        {pAer, QStringLiteral("cfd_validation"), QStringLiteral("CFD Simulation & Track Validation"), QStringLiteral("CFD"),
         QStringLiteral("Sofia Alvarez"), QStringLiteral("Aerodynamics"), QStringLiteral("FrontWing"), QStringLiteral("SRS"),
         QStringLiteral("AER-SPEC-001"), QStringLiteral("AER-REQ-001"), QStringLiteral("AER-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-06-Track-Testing"), QStringLiteral("QM"),
         QStringLiteral("28M-cell STAR-CCM+ RANS k-omega SST full-car CFD with rotating wheels correlated against track Pitot rakes, tufts, and strain gauges."),
         QStringLiteral("Full-Car CFD Downforce >= 950 N @ 20 m/s (CL*A >= 3.85 m^2)"), QStringLiteral("Converged STAR-CCM+ simulations (y+ < 1, 28M cells) SHALL verify >= 950 N downforce and L/D >= 3.0 at 20 m/s."), QStringLiteral("950"), QStringLiteral(">= 950"), QStringLiteral("N"), QStringLiteral("Performance"), QStringLiteral("Verified"),
         QStringLiteral("CFD-to-Track Downforce Correlation Within +/- 12%"), QStringLiteral("Constant-speed coastdown and pushrod strain-gauge track runs SHALL match CFD predictions within +/- 12%."), QStringLiteral("12"), QStringLiteral("+/- 12"), QStringLiteral("% err"), QStringLiteral("Performance"), QStringLiteral("InReview"),
         QStringLiteral("Flow-Visualization Tuft & 16-Probe Pitot Wake Survey"), QStringLiteral("Track testing SHALL document front-wing wake and diffuser attachment via wool tufts and 16-channel Kiel/Pitot rake."), QStringLiteral("16"), QStringLiteral("== 16"), QStringLiteral("probes"), QStringLiteral("Functional"), QStringLiteral("Approved"),
         QStringLiteral("Run 28M-Cell STAR-CCM+ Yaw, Pitch & Ride-Height Aero Map"), QStringLiteral("Verified"), QStringLiteral("2026-11-06"), QStringLiteral("2026-12-04"), 100,
         QStringLiteral("Execute Constant-Speed Track Validation (Pitot Rake, Tufts & Strain)"), QStringLiteral("New"), QStringLiteral("2027-02-08"), QStringLiteral("2027-02-20"), 0,
         QStringLiteral("CFD Solver"), QStringLiteral("STAR-CCM+ k-omega SST"), QStringLiteral("Mesh Size"), QStringLiteral("28M Polyhedral Cells"), QStringLiteral("Aero Result"), QStringLiteral("CL*A 3.94 / CD*A 1.28"), QStringLiteral("STG-REQ-001")},

        // ---- Under HR (3) ----
        {pHr, QStringLiteral("recruitment_trainee"), QStringLiteral("Recruitment & Technical Trainee Program"), QStringLiteral("REC"),
         QStringLiteral("Olivia Grant"), QStringLiteral("HR"), QStringLiteral("PeopleESO"), QStringLiteral("StRS"),
         QStringLiteral("HR-SPEC-001"), QStringLiteral("ADM-REQ-001"), QStringLiteral("HR-FEAT-001"), QStringLiteral("FSAE-MS-002"), QStringLiteral("Sprint-01-Concept-Rules"), QStringLiteral("N/A"),
         QStringLiteral("Annual university recruitment drive and 8-week hands-on trainee curriculum covering CAD, electronics, composites, and safety."),
         QStringLiteral("Onboard >= 18 Technical Trainees Through 8-Week Curriculum"), QStringLiteral("Annual recruitment SHALL graduate >= 18 trainees into Electrical, Mechanical, and Admin subteams with >= 80% retention."), QStringLiteral("18"), QStringLiteral(">= 18"), QStringLiteral("trainees"), QStringLiteral("Functional"), QStringLiteral("Verified"),
         QStringLiteral("Mandatory Machine Shop & Composites Safety Sign-Off"), QStringLiteral("100% of trainees SHALL complete mill/lathe/epoxy safety certification prior to independent workshop access."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("%"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Hands-On Capstone Mini-Project Evaluated by Subsystem Leads"), QStringLiteral("Every trainee SHALL deliver a graded CAD/PCB/business capstone before full team member promotion."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% graded"), QStringLiteral("Functional"), QStringLiteral("Verified"),
         QStringLiteral("Run Fall Recruitment Drive & Graduate 22 Technical Trainees"), QStringLiteral("Closed"), QStringLiteral("2026-10-20"), QStringLiteral("2026-11-18"), 100,
         QStringLiteral("Archive 2027 Trainee Curriculum & Onboarding Playbook in Wiki"), QStringLiteral("Closed"), QStringLiteral("2026-11-19"), QStringLiteral("2026-11-28"), 100,
         QStringLiteral("Cohort Size"), QStringLiteral("22 Graduated Trainees"), QStringLiteral("Curriculum"), QStringLiteral("8 Weeks Multi-Discipline"), QStringLiteral("Retention"), QStringLiteral("91% Active"), QStringLiteral("ESO-REQ-001")},

        {pHr, QStringLiteral("eso_certification"), QStringLiteral("ESO High-Voltage Safety Certification"), QStringLiteral("ESO"),
         QStringLiteral("Olivia Grant"), QStringLiteral("Compliance"), QStringLiteral("PeopleESO"), QStringLiteral("Rules"),
         QStringLiteral("HR-SPEC-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("HR-FEAT-001"), QStringLiteral("SAF-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("ASIL-D"),
         QStringLiteral("FSAE EV.1.2 Electrical Safety Officer certification, NFPA 70E arc-flash training, live HV rescue drills, and Class 0 PPE audits."),
         QStringLiteral("Minimum 3 Certified ESOs (NFPA 70E + FSAE EV.1.2 Qualified)"), QStringLiteral("The team SHALL maintain >= 3 certified Electrical Safety Officers authorized to supervise energized 400V HV work."), QStringLiteral("3"), QStringLiteral(">= 3"), QStringLiteral("ESOs"), QStringLiteral("Regulatory"), QStringLiteral("Approved"),
         QStringLiteral("Calibrated Class 0 (1000V) Insulated Gloves & Rescue Hook Audit"), QStringLiteral("All Class 0 rubber gloves, dielectric mats, and fiberglass rescue hooks SHALL hold valid 6-month dielectric test certs."), QStringLiteral("1000"), QStringLiteral(">= 1000"), QStringLiteral("V PPE"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Timed HV Emergency Rescue Drill <= 30 s Response"), QStringLiteral("ESOs SHALL complete quarterly emergency shutdown and rescue simulations in <= 30 s."), QStringLiteral("30"), QStringLiteral("<= 30"), QStringLiteral("s"), QStringLiteral("Safety"), QStringLiteral("Verified"),
         QStringLiteral("Certify 4 Team Members as ESO (NFPA 70E + Live Rescue Drill)"), QStringLiteral("InReview"), QStringLiteral("2026-12-01"), QStringLiteral("2026-12-27"), 88,
         QStringLiteral("Audit Class 0 HV Gloves, Dielectric Mat & Lockout-Tagout Kit"), QStringLiteral("Verified"), QStringLiteral("2026-11-24"), QStringLiteral("2026-12-04"), 100,
         QStringLiteral("Certified ESOs"), QStringLiteral("4 Active Officers"), QStringLiteral("PPE Rating"), QStringLiteral("ASTM Class 0 (1,000 V)"), QStringLiteral("Drill Result"), QStringLiteral("22 s (<= 30 s)"), QStringLiteral("SDC-REQ-001")},

        {pHr, QStringLiteral("hours_performance"), QStringLiteral("Member Hours & 360 Performance"), QStringLiteral("ENG"),
         QStringLiteral("Olivia Grant"), QStringLiteral("HR"), QStringLiteral("PeopleESO"), QStringLiteral("StRS"),
         QStringLiteral("HR-SPEC-001"), QStringLiteral("ADM-REQ-001"), QStringLiteral("HR-FEAT-001"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("N/A"),
         QStringLiteral("Weekly shop-hour tracking, bi-annual 360-degree peer evaluations, burnout monitoring, and 60-day leadership succession shadowing."),
         QStringLiteral("100% Weekly Hours Logging & Bi-Annual 360-Degree Reviews"), QStringLiteral("All active members SHALL submit weekly effort logs and complete bi-annual 360-degree peer development reviews."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("%"), QStringLiteral("Functional"), QStringLiteral("Implemented"),
         QStringLiteral("60-Day Leadership Succession Shadowing Program"), QStringLiteral("Every director and subsystem lead SHALL onboard a named successor >= 60 days prior to season handover."), QStringLiteral("60"), QStringLiteral(">= 60"), QStringLiteral("days"), QStringLiteral("NonFunctional"), QStringLiteral("Draft"),
         QStringLiteral("Weekly Shop Workload Cap Monitoring (<= 22 hrs/wk Academic Term)"), QStringLiteral("HR SHALL flag sustained overload > 22 hrs/week during midterms to prevent member burnout and attrition."), QStringLiteral("22"), QStringLiteral("<= 22"), QStringLiteral("hrs/wk"), QStringLiteral("NonFunctional"), QStringLiteral("Approved"),
         QStringLiteral("Run Semester 360-Degree Feedback Cycle & Workload Heatmap"), QStringLiteral("InProgress"), QStringLiteral("2026-12-14"), QStringLiteral("2027-01-04"), 64,
         QStringLiteral("Launch 2028 Leadership Succession Shadowing Pairs"), QStringLiteral("New"), QStringLiteral("2027-02-02"), QStringLiteral("2027-02-20"), 0,
         QStringLiteral("Active Roster"), QStringLiteral("54 Active Members"), QStringLiteral("Review Cadence"), QStringLiteral("Bi-Annual 360-Degree"), QStringLiteral("Succession"), QStringLiteral("60-Day Shadow Plan"), QStringLiteral("ADM-REQ-001")},

        // ---- Under FIN (3) ----
        {pFin, QStringLiteral("season_budget"), QStringLiteral("Season Budget & Cash Flow"), QStringLiteral("BDG"),
         QStringLiteral("Noah Kim"), QStringLiteral("Finance"), QStringLiteral("BudgetCashflow"), QStringLiteral("StRS"),
         QStringLiteral("FIN-SPEC-001"), QStringLiteral("ADM-REQ-001"), QStringLiteral("FIN-FEAT-001"), QStringLiteral("FSAE-MS-002"), QStringLiteral("Sprint-01-Concept-Rules"), QStringLiteral("N/A"),
         QStringLiteral("Annual $95,000 season budget allocation across Electrical/Mechanical/Admin, weekly cash-flow forecasting, and 100% receipt auditing."),
         QStringLiteral("Annual Season Spend <= $95,000 & Cash Reserve >= $8,000"), QStringLiteral("Total season spend SHALL stay <= $95,000 USD while maintaining >= $8,000 USD liquid contingency reserve."), QStringLiteral("95000"), QStringLiteral("<= 95000"), QStringLiteral("USD"), QStringLiteral("NonFunctional"), QStringLiteral("Approved"),
         QStringLiteral("100% Monthly Invoice & Grant Reconciliation by Day 5"), QStringLiteral("Every purchase order and reimbursement SHALL reconcile with itemized invoices by the 5th business day of each month."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("%"), QStringLiteral("Compliance"), QStringLiteral("Implemented"),
         QStringLiteral("Dual-Signoff Purchase Approval Threshold > $500"), QStringLiteral("All subsystem purchases exceeding $500 SHALL require Finance Director and Team Captain digital sign-off."), QStringLiteral("500"), QStringLiteral("<= 500"), QStringLiteral("USD auto"), QStringLiteral("Compliance"), QStringLiteral("Verified"),
         QStringLiteral("Establish 2027 Season Cost-Center Budget & Weekly Cash Forecast"), QStringLiteral("Closed"), QStringLiteral("2026-10-20"), QStringLiteral("2026-11-06"), 100,
         QStringLiteral("Complete Nov–Dec Financial Closeout & University Grant Audit"), QStringLiteral("Resolved"), QStringLiteral("2026-12-14"), QStringLiteral("2026-12-22"), 100,
         QStringLiteral("Season Budget"), QStringLiteral("$95,000 USD"), QStringLiteral("Allocation"), QStringLiteral("48% ELE / 37% MEC / 15% ADM"), QStringLiteral("Reserve Floor"), QStringLiteral("$8,000 USD"), QStringLiteral("SPN-REQ-001")},

        {pFin, QStringLiteral("cost_report_ebom"), QStringLiteral("Official FSAE Cost Report & eBOM"), QStringLiteral("CST"),
         QStringLiteral("Noah Kim"), QStringLiteral("Finance"), QStringLiteral("CostReportBOM"), QStringLiteral("Rules"),
         QStringLiteral("FIN-SPEC-001"), QStringLiteral("ADM-REQ-002"), QStringLiteral("FIN-FEAT-001"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("N/A"),
         QStringLiteral("Official FSAE Cost & Manufacturing Event eBOM, manufacturing process tables, and Real Case Scenario preparation."),
         QStringLiteral("Official FSAE Cost Report Manufactured Total <= $28,000 USD"), QStringLiteral("The official FSAE eBOM and Cost Report SHALL capture 100% of installed assemblies at <= $28,000 manufactured cost."), QStringLiteral("28000"), QStringLiteral("<= 28000"), QStringLiteral("USD"), QStringLiteral("Regulatory"), QStringLiteral("InReview"),
         QStringLiteral("100% Physical-to-eBOM Part Audit Before Competition"), QStringLiteral("A 25-part random physical vehicle audit SHALL confirm zero missing fasteners, brackets, or harnesses in the Cost Report."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% match"), QStringLiteral("Compliance"), QStringLiteral("Approved"),
         QStringLiteral("Cost Event Real Case Scenario Trade Study & Defense Deck"), QStringLiteral("The Cost team SHALL prepare a quantitative make-vs-buy trade study for the 2027 Real Case Scenario judging session."), QStringLiteral("85"), QStringLiteral(">= 85"), QStringLiteral("pts"), QStringLiteral("Functional"), QStringLiteral("Draft"),
         QStringLiteral("Compile Official FSAE Cost Report & Master eBOM CSV ($26,420)"), QStringLiteral("InProgress"), QStringLiteral("2026-12-10"), QStringLiteral("2027-01-28"), 44,
         QStringLiteral("Conduct Mock Cost Event Real Case Defense with Alumni Judges"), QStringLiteral("New"), QStringLiteral("2027-02-12"), QStringLiteral("2027-02-22"), 0,
         QStringLiteral("eBOM Total"), QStringLiteral("$26,420 USD (Cap $28k)"), QStringLiteral("Line Items"), QStringLiteral("412 Costed Assemblies"), QStringLiteral("CSV File"), QStringLiteral("docs/fsae_cost_ebom_summary.csv"), QStringLiteral("CON-REQ-001")},

        {pFin, QStringLiteral("critical_imports"), QStringLiteral("Critical Component Imports & Customs"), QStringLiteral("IMP"),
         QStringLiteral("Noah Kim"), QStringLiteral("Procurement"), QStringLiteral("CriticalImport"), QStringLiteral("StRS"),
         QStringLiteral("FIN-SPEC-001"), QStringLiteral("BDG-REQ-001"), QStringLiteral("FIN-FEAT-001"), QStringLiteral("TRV-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("N/A"),
         QStringLiteral("International procurement and customs clearance of long-lead HV components: Molicel cells, Bender IMD, SiC inverter, and HV connectors."),
         QStringLiteral("90-Day Advance PO Issuance for Critical HV International Orders"), QStringLiteral("Orders for Molicel P45B cells, Bender IR155 IMD, dual SiC inverter, and Amphenol HV plugs SHALL be placed >= 90 days ahead."), QStringLiteral("90"), QStringLiteral(">= 90"), QStringLiteral("days"), QStringLiteral("Procurement"), QStringLiteral("Approved"),
         QStringLiteral("UN38.3 Lithium-Ion Hazmat Air/Sea Freight Compliance"), QStringLiteral("All lithium-ion cell shipments SHALL carry UN38.3 test summaries and pre-verified HS/HTS customs tariff codes."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% UN38.3"), QStringLiteral("Compliance"), QStringLiteral("Approved"),
         QStringLiteral("10% Spares Buffer for High-Attrition Cells & HV Connectors"), QStringLiteral("Procurement SHALL stock >= 10% spare Molicel cells and 2 spare HVP800 connector sets for trackside recovery."), QStringLiteral("10"), QStringLiteral(">= 10"), QStringLiteral("% spares"), QStringLiteral("Procurement"), QStringLiteral("InReview"),
         QStringLiteral("Track & Clear Critical HV Shipments (Cells, IMD, Inverter, HVP800)"), QStringLiteral("InProgress"), QStringLiteral("2026-11-01"), QStringLiteral("2026-12-21"), 68,
         QStringLiteral("Procure 2 Sets Hoosier R20 Tires & 200 gsm Carbon Prepreg Rolls"), QStringLiteral("Ready"), QStringLiteral("2027-01-05"), QStringLiteral("2027-01-16"), 0,
         QStringLiteral("Long-Lead Items"), QStringLiteral("Molicel P45B, IR155, HVP800"), QStringLiteral("Customs Status"), QStringLiteral("HVP800 Lot #3 In Clearance"), QStringLiteral("Spares Policy"), QStringLiteral("10% Critical Buffer"), QStringLiteral("ACC-REQ-001")},

        // ---- Under MKT (3) ----
        {pMkt, QStringLiteral("sponsorships"), QStringLiteral("Sponsor Acquisition & Tier Management"), QStringLiteral("SPN"),
         QStringLiteral("Rachel Torres"), QStringLiteral("Marketing"), QStringLiteral("Sponsorships"), QStringLiteral("StRS"),
         QStringLiteral("MKT-SPEC-001"), QStringLiteral("BDG-REQ-001"), QStringLiteral("MKT-FEAT-001"), QStringLiteral("MKT-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("N/A"),
         QStringLiteral("Corporate sponsor CRM pipeline, Bronze/Silver/Gold/Title tier deliverables, in-kind machining/CFRP partnerships, and ROI reports."),
         QStringLiteral("Secure >= $110,000 USD Combined Cash & In-Kind Sponsorships"), QStringLiteral("The sponsorship team SHALL secure >= $110,000 USD across cash grants and in-kind CNC/composites/electronics partners."), QStringLiteral("110000"), QStringLiteral(">= 110000"), QStringLiteral("USD"), QStringLiteral("Performance"), QStringLiteral("InReview"),
         QStringLiteral("Quarterly Partner ROI & Technical Milestone Update Reports"), QStringLiteral("100% of Silver+ sponsors SHALL receive quarterly progress newsletters and recruitment resume books."), QStringLiteral("4"), QStringLiteral("== 4"), QStringLiteral("reports/yr"), QStringLiteral("Functional"), QStringLiteral("Implemented"),
         QStringLiteral("Bilingual Sponsorship Prospectus & Media Kit Publication"), QStringLiteral("The 2027 sponsor prospectus SHALL define clear tier benefits, logo placement maps, and tax-deductible donation workflows."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% live"), QStringLiteral("Functional"), QStringLiteral("Verified"),
         QStringLiteral("Manage Sponsor CRM Pipeline ($86,500 Committed of $110k Goal)"), QStringLiteral("InProgress"), QStringLiteral("2026-10-25"), QStringLiteral("2027-01-20"), 76,
         QStringLiteral("Publish 2027 Corporate Sponsor Prospectus & Media Kit"), QStringLiteral("Closed"), QStringLiteral("2026-11-10"), QStringLiteral("2026-11-25"), 100,
         QStringLiteral("Funding Target"), QStringLiteral("$110,000 (78.6% Secured)"), QStringLiteral("Active Partners"), QStringLiteral("14 Corporate Sponsors"), QStringLiteral("In-Kind Value"), QStringLiteral("$34,000 CNC + CFRP"), QStringLiteral("BDG-REQ-001")},

        {pMkt, QStringLiteral("business_plan"), QStringLiteral("Business Plan Presentation (BPP)"), QStringLiteral("BPP"),
         QStringLiteral("Rachel Torres"), QStringLiteral("Marketing"), QStringLiteral("BPP"), QStringLiteral("StRS"),
         QStringLiteral("MKT-SPEC-001"), QStringLiteral("ADM-REQ-002"), QStringLiteral("MKT-FEAT-001"), QStringLiteral("MKT-MS-001"), QStringLiteral("Sprint-04-CDR-Freeze"), QStringLiteral("N/A"),
         QStringLiteral("FSAE Business Plan Presentation executive pitch, 5-year pro-forma P&L/IRR financial model, go-to-market plan, and Q&A defense."),
         QStringLiteral("Business Plan Presentation Score >= 68/75 (Top-3 Target)"), QStringLiteral("The BPP executive pitch and financial model SHALL score >= 68/75 in alumni mock judging covering TAM, unit economics, and ROI."), QStringLiteral("68"), QStringLiteral(">= 68"), QStringLiteral("pts"), QStringLiteral("Performance"), QStringLiteral("Approved"),
         QStringLiteral("Validated 5-Year Financial Model (IRR >= 28% / Payback <= 2.5 yr)"), QStringLiteral("Pro-forma financial sheets SHALL tie vehicle BOM cost directly to CST-REQ-001 achieving >= 28% IRR."), QStringLiteral("28"), QStringLiteral(">= 28"), QStringLiteral("% IRR"), QStringLiteral("Functional"), QStringLiteral("InReview"),
         QStringLiteral("Deep-Dive Concept Summary Submitted Ahead of FSAE Deadline"), QStringLiteral("The 1-page Executive Summary and Deep-Dive slide deck SHALL submit with zero formatting or deadline penalties."), QStringLiteral("0"), QStringLiteral("== 0"), QStringLiteral("penalties"), QStringLiteral("Regulatory"), QStringLiteral("Approved"),
         QStringLiteral("Build 5-Year B2B Electric Track-Day Financial Model & Pitch Deck"), QStringLiteral("InReview"), QStringLiteral("2026-12-01"), QStringLiteral("2027-01-15"), 70,
         QStringLiteral("Rehearse 10-Min Executive Pitch & 5-Min Investor Q&A with Alumni"), QStringLiteral("Ready"), QStringLiteral("2027-02-01"), QStringLiteral("2027-02-18"), 0,
         QStringLiteral("Business Case"), QStringLiteral("B2B Electric Track-Day Fleet"), QStringLiteral("Unit Payback"), QStringLiteral("2.4 Years (31% IRR)"), QStringLiteral("Mock Score Goal"), QStringLiteral(">= 68 / 75 pts"), QStringLiteral("CST-REQ-001")},

        {pMkt, QStringLiteral("rollout_livery"), QStringLiteral("Prototype Rollout Event & Car Livery"), QStringLiteral("RLO"),
         QStringLiteral("Rachel Torres"), QStringLiteral("Marketing"), QStringLiteral("RolloutLivery"), QStringLiteral("StRS"),
         QStringLiteral("MKT-SPEC-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("MKT-FEAT-001"), QStringLiteral("MKT-MS-001"), QStringLiteral("Sprint-05-Manufacturing"), QStringLiteral("N/A"),
         QStringLiteral("Official 2027 prototype unveiling event for 250+ guests, vinyl wrap car livery, sponsor logo placement, and FSAE T.12 numbering."),
         QStringLiteral("FSAE T.12 Official Car Numbering (>= 152.4 mm) & HV Decals"), QStringLiteral("Car livery vinyl wrap SHALL display >= 152.4 mm high-contrast race numbers (T.12.1), lightning-bolt HV decals, and sponsor logos."), QStringLiteral("152.4"), QStringLiteral(">= 152.4"), QStringLiteral("mm"), QStringLiteral("Regulatory"), QStringLiteral("Approved"),
         QStringLiteral("Prototype Rollout Event Hosting >= 250 Guests & Live Demo"), QStringLiteral("The 2027 Rollout unveiling SHALL host >= 250 sponsors, faculty, and alumni with live prototype showcase and press kit."), QStringLiteral("250"), QStringLiteral(">= 250"), QStringLiteral("guests"), QStringLiteral("Functional"), QStringLiteral("Draft"),
         QStringLiteral("3M Cast Vinyl Wrap Weight Budget <= 0.9 kg"), QStringLiteral("Full-car livery wrap and protective clear film SHALL add <= 0.9 kg across nosecone, sidepods, and wing endplates."), QStringLiteral("0.9"), QStringLiteral("<= 0.9"), QStringLiteral("kg"), QStringLiteral("NonFunctional"), QStringLiteral("Approved"),
         QStringLiteral("Finalize 2027 Car Livery Vector Artwork & Sponsor Logo Map"), QStringLiteral("Ready"), QStringLiteral("2027-01-08"), QStringLiteral("2027-01-26"), 20,
         QStringLiteral("Produce 2027 Prototype Rollout Event, AV & Media Press Kit"), QStringLiteral("Triaged"), QStringLiteral("2027-02-01"), QStringLiteral("2027-02-26"), 0,
         QStringLiteral("Number Height"), QStringLiteral("160 mm (Rule >= 152.4 mm)"), QStringLiteral("Event Date"), QStringLiteral("2027-02-26 (250+ Guests)"), QStringLiteral("Wrap Material"), QStringLiteral("3M 2080 Cast Vinyl"), QStringLiteral("SPN-REQ-001")}
    };

    // Create all 46 Level-3 leaf subprojects!
    for (const auto& lf : leaves) {
        createSubFast(lf.parentPath, lf.slug, lf.name, lf.prefix, lf.summary);
    }

    // Reload WorkspaceService once to load the full 61-project tree
    must(ws.reloadFromDisk(&err), err);

    const QString kTsEarly = QStringLiteral("2026-11-05T14:00:00Z");
    const QString kTsMid   = QStringLiteral("2026-12-10T16:00:00Z");
    const QString kTsNow   = QStringLiteral("2026-12-24T11:30:00Z");

    // =========================================================================
    // 2. Sprints (6 Sprints: 3 Closed, 1 Active crossing 2026-12-25, 2 Planned)
    // =========================================================================
    {
        struct SpRow { QString id, name, goal, start, end, status; double cap; };
        const QList<SpRow> sprints = {
            {QStringLiteral("FSAE-SP-001"), QStringLiteral("Sprint-01-Concept-Rules"),
             QStringLiteral("FSAE Electric 2027 rules review, vehicle mass/power budgets, and TTC tire sensitivity trade study."),
             QStringLiteral("2026-10-19"), QStringLiteral("2026-11-01"), QStringLiteral("Closed"), 200.0},
            {QStringLiteral("FSAE-SP-002"), QStringLiteral("Sprint-02-Architecture-SRR"),
             QStringLiteral("System Requirements Review, HV/LV architecture freeze, and preliminary CAD packaging."),
             QStringLiteral("2026-11-02"), QStringLiteral("2026-11-22"), QStringLiteral("Closed"), 260.0},
            {QStringLiteral("FSAE-SP-003"), QStringLiteral("Sprint-03-PDR-Freeze"),
             QStringLiteral("Preliminary Design Review, ANSYS/STAR-CCM+ simulation sign-off, SES/IAD prep, and subsystem FMEAs."),
             QStringLiteral("2026-11-23"), QStringLiteral("2026-12-13"), QStringLiteral("Closed"), 300.0},
            {QStringLiteral("FSAE-SP-004"), QStringLiteral("Sprint-04-CDR-Freeze"),
             QStringLiteral("Critical Design Review freeze, SDC/BMS/IMD bench validation, 400V accumulator build, and manufacturing release."),
             QStringLiteral("2026-12-14"), QStringLiteral("2027-01-04"), QStringLiteral("Active"), 340.0},
            {QStringLiteral("FSAE-SP-005"), QStringLiteral("Sprint-05-Manufacturing"),
             QStringLiteral("5-axis CNC upright machining, CFRP aero layups, 1:1 formboard harness build, and Rolling Chassis integration."),
             QStringLiteral("2027-01-05"), QStringLiteral("2027-01-31"), QStringLiteral("Planned"), 380.0},
            {QStringLiteral("FSAE-SP-006"), QStringLiteral("Sprint-06-Track-Testing"),
             QStringLiteral("First Drive shakedown, track validation (Pitot/Strain/TV), mock Tech Inspection, and Rollout unveiling."),
             QStringLiteral("2027-02-01"), QStringLiteral("2027-02-28"), QStringLiteral("Planned"), 360.0}
        };
        for (const auto& r : sprints) {
            Sprint s;
            s.id = r.id; s.name = r.name; s.goal = r.goal;
            s.startDate = r.start; s.endDate = r.end; s.status = r.status; s.capacityHours = r.cap;
            s.createdAt = kTsEarly; s.updatedAt = kTsNow;
            must(ws.repo().saveSprint(pRoot, s), QStringLiteral("save sprint %1").arg(r.id));
        }
    }

    // =========================================================================
    // 3. Milestones (15 Milestones across root & subprojects, ALL 5 statuses & 4 types)
    // =========================================================================
    {
        struct MsRow { QString proj, id, title, phaseId, gate, msType, date, status, owner, desc; };
        const QList<MsRow> milestones = {
            {pRoot, QStringLiteral("FSAE-MS-001"), QStringLiteral("Gate 1 — Concept & Rules Freeze"), QStringLiteral("phase-pre-a"), QStringLiteral("Gate 1"), QStringLiteral("Gate"), QStringLiteral("2026-11-05"), QStringLiteral("Completed"), QStringLiteral("Alex Mercer"), QStringLiteral("215 kg mass target, 80 kW power cap, and 400V architecture locked.")},
            {pRoot, QStringLiteral("FSAE-MS-002"), QStringLiteral("Gate 2 — Requirements & Architecture Freeze (SRR)"), QStringLiteral("phase-a"), QStringLiteral("Gate 2"), QStringLiteral("Gate"), QStringLiteral("2026-11-22"), QStringLiteral("Completed"), QStringLiteral("Alex Mercer"), QStringLiteral("System and Rules specifications frozen with waiver WVR-FSAE-01.")},
            {pRoot, QStringLiteral("FSAE-MS-003"), QStringLiteral("Gate 3 — Preliminary Design Review (PDR) & SES/ESF Draft"), QStringLiteral("phase-b"), QStringLiteral("Gate 3"), QStringLiteral("Gate"), QStringLiteral("2026-12-10"), QStringLiteral("Completed"), QStringLiteral("Hannah Brooks"), QStringLiteral("PDR sign-off across 61 projects with Baseline FSAE-BL-002.")},
            {pStr,  QStringLiteral("STR-MS-001"),  QStringLiteral("SAE 4130 Tubular Chassis TIG Welding Complete"), QStringLiteral("phase-c"), QStringLiteral("Gate 4"), QStringLiteral("Delivery"), QStringLiteral("2026-12-15"), QStringLiteral("Missed"), QStringLiteral("Daniel Carter"), QStringLiteral("Missed by 8 days due to customs delay on 25.4x2.41 mm 4130 tubes.")},
            {pFin,  QStringLiteral("FIN-MS-001"),  QStringLiteral("Critical HV Component Imports Cleared Customs"), QStringLiteral("phase-c"), QStringLiteral("Gate 4"), QStringLiteral("Delivery"), QStringLiteral("2026-12-20"), QStringLiteral("Missed"), QStringLiteral("Noah Kim"), QStringLiteral("Amphenol HVP800 connector Lot #3 held in customs inspection.")},
            {pSaf,  QStringLiteral("SAF-MS-001"),  QStringLiteral("SDC + BMS + IMD + BSPD + TSAL Bench Qualification"), QStringLiteral("phase-c"), QStringLiteral("Gate 4"), QStringLiteral("Compliance"), QStringLiteral("2026-12-29"), QStringLiteral("Active"), QStringLiteral("Ethan Cole"), QStringLiteral("Full 24V fail-safe shutdown chain and <60V active discharge verified.")},
            {pHar,  QStringLiteral("HAR-MS-001"),  QStringLiteral("Connector ICD Freeze & 1:1 Formboard Ready"), QStringLiteral("phase-c"), QStringLiteral("Gate 4"), QStringLiteral("Release"), QStringLiteral("2026-12-30"), QStringLiteral("Active"), QStringLiteral("Nathan Brooks"), QStringLiteral("Master CSV pinout locked and plywood nailboard fixture ready.")},
            {pTrv,  QStringLiteral("TRV-MS-001"),  QStringLiteral("400V HV Accumulator Closure (6 Segments / 6 MJ)"), QStringLiteral("phase-c"), QStringLiteral("Gate 4"), QStringLiteral("Delivery"), QStringLiteral("2027-01-03"), QStringLiteral("AtRisk"), QStringLiteral("Ryan Foster"), QStringLiteral("At risk due to inter-segment busbar thermal hotspot TRV-BUG-001.")},
            {pRoot, QStringLiteral("FSAE-MS-004"), QStringLiteral("Gate 4 — Critical Design Review (CDR Design Freeze)"), QStringLiteral("phase-c"), QStringLiteral("Gate 4"), QStringLiteral("Gate"), QStringLiteral("2027-01-04"), QStringLiteral("AtRisk"), QStringLiteral("Alex Mercer"), QStringLiteral("At risk due to open Blocker defects and post-BL-003 suspect links.")},
            {pCtr,  QStringLiteral("CTR-MS-001"),  QStringLiteral("VCU HIL Regression & Torque Vectoring Code Freeze"), QStringLiteral("phase-d"), QStringLiteral("Gate 5"), QStringLiteral("Release"), QStringLiteral("2027-01-22"), QStringLiteral("Planned"), QStringLiteral("Owen Miller"), QStringLiteral("STM32H7 FreeRTOS VCU firmware ready for vehicle integration.")},
            {pVdy,  QStringLiteral("VDY-MS-001"),  QStringLiteral("Rolling Chassis on Four Wheels"), QStringLiteral("phase-d"), QStringLiteral("Gate 5"), QStringLiteral("Delivery"), QStringLiteral("2027-01-28"), QStringLiteral("Planned"), QStringLiteral("Chloe Bennett"), QStringLiteral("Suspension, CNC 7075-T6 uprights, steering, and brakes mounted.")},
            {pAer,  QStringLiteral("AER-MS-001"),  QStringLiteral("Full CFRP Aero Package Mounted & Static Proof-Tested"), QStringLiteral("phase-d"), QStringLiteral("Gate 5"), QStringLiteral("Delivery"), QStringLiteral("2027-02-04"), QStringLiteral("Planned"), QStringLiteral("Sofia Alvarez"), QStringLiteral("Front wing, rear wing + DRS, undertray, and sidepods installed.")},
            {pRoot, QStringLiteral("FSAE-MS-005"), QStringLiteral("Gate 5 — First Drive & Track Shakedown"), QStringLiteral("phase-d"), QStringLiteral("Gate 5"), QStringLiteral("Gate"), QStringLiteral("2027-02-14"), QStringLiteral("Planned"), QStringLiteral("Alex Mercer"), QStringLiteral("First energized track shakedown with live telemetry and TV.")},
            {pFin,  QStringLiteral("FIN-MS-002"),  QStringLiteral("Official FSAE Cost Report & eBOM Final Submission"), QStringLiteral("phase-e"), QStringLiteral("Gate 6"), QStringLiteral("Compliance"), QStringLiteral("2027-02-22"), QStringLiteral("Planned"), QStringLiteral("Noah Kim"), QStringLiteral("Final eBOM verified against physical car at <= $28,000.")},
            {pMkt,  QStringLiteral("MKT-MS-001"),  QStringLiteral("2027 Prototype Rollout Event & Mock BPP Review"), QStringLiteral("phase-e"), QStringLiteral("Gate 6"), QStringLiteral("Release"), QStringLiteral("2027-02-26"), QStringLiteral("Planned"), QStringLiteral("Rachel Torres"), QStringLiteral("Public unveiling for 250+ sponsors and static event dress rehearsal.")}
        };
        for (const auto& m : milestones) {
            Milestone ms;
            ms.id = m.id; ms.title = m.title; ms.phaseId = m.phaseId; ms.gateCode = m.gate;
            ms.milestoneType = m.msType;
            ms.targetDate = m.date; ms.status = m.status; ms.owner = m.owner; ms.description = m.desc;
            ms.createdAt = kTsEarly; ms.updatedAt = kTsNow;
            must(ws.repo().saveMilestone(m.proj, ms), QStringLiteral("save milestone %1").arg(m.id));
        }
    }

    // =========================================================================
    // 4. Requirements & Specs Across ALL 61 Projects (63 Specs, ~195 Reqs/Heads)
    //    + Baseline 1 (FSAE-BL-001) & Baseline 2 (FSAE-BL-002) + 9 Req Attachments
    // =========================================================================
    QMap<QString, QString> specDocTypes;
    auto saveSpec = [&](const QString& proj, const QString& id, const QString& parentId,
                        const QString& title, const QString& docType, const QString& owner, const QString& desc) {
        specDocTypes.insert(id, docType);
        RequirementSpec s;
        s.id = id; s.parentSpecId = parentId; s.title = title; s.docType = docType;
        s.owner = owner; s.description = desc; s.createdAt = kTsEarly; s.updatedAt = kTsMid;
        must(ws.repo().saveRequirementSpec(proj, s), QStringLiteral("save spec %1").arg(id));
    };

    auto saveReq = [&](const ReqInput& in, const QString& baseline = QString(), const QString& version = QStringLiteral("1.0")) {
        Requirement r;
        r.id = in.id; r.specId = in.specId; r.specLevel = specDocTypes.value(in.specId);
        r.parentReqId = in.parentId; r.itemKind = in.kind;
        r.title = in.title; r.version = version; r.baseline = baseline; r.status = in.status;
        r.reqType = in.reqType; r.discipline = in.discipline; r.subsystem = in.subsystem;
        r.priority = in.priority; r.riskLevel = in.risk; r.safetyLevel = in.safety;
        r.statement = in.statement; r.owner = in.owner; r.tags = in.tags;
        if (!in.target.isEmpty()) r.acceptanceThreshold = {in.target, in.tol, in.unit};
        if (in.kind == QLatin1String("Requirement")) {
            r.rationale = QStringLiteral("Required for FSAE Electric 2027 rules compliance, safety margin, and competitive track performance.");
            r.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Inspection")};
            if (in.status == QLatin1String("Approved") || in.status == QLatin1String("Implemented") || in.status == QLatin1String("Verified")) {
                r.approver = QStringLiteral("Alex Mercer");
                r.approvedAt = kTsMid;
            }
        }
        r.createdAt = kTsEarly; r.updatedAt = kTsMid;
        must(ws.repo().saveRequirement(in.proj, r), QStringLiteral("save req %1").arg(in.id));
    };

    // Root Specs (3) & Initial Concept/Rules Requirements (10) -> Baseline 1
    saveSpec(pRoot, QStringLiteral("FSAE-SPEC-001"), {}, QStringLiteral("Season Goals & Competition Stakeholder Needs"),
             QStringLiteral("StRS"), QStringLiteral("Alex Mercer"), QStringLiteral("Dynamic event targets, static event scores, curb mass, and season budget goals."));
    saveSpec(pRoot, QStringLiteral("FSAE-SPEC-002"), QStringLiteral("FSAE-SPEC-001"), QStringLiteral("FSAE-EV 2027 Vehicle System Requirements Specification"),
             QStringLiteral("SyRS"), QStringLiteral("Alex Mercer"), QStringLiteral("Allocated system requirements for HV/LV architecture, dynamics, structures, and aero."));
    saveSpec(pRoot, QStringLiteral("FSAE-SPEC-003"), {}, QStringLiteral("FSAE Electric 2027 Rules Compliance (T & EV Sections)"),
             QStringLiteral("Rules"), QStringLiteral("Ethan Cole"), QStringLiteral("Mandatory EV electrical safety and mechanical technical inspection rules."));

    const QList<ReqInput> bl1Reqs = {
        {pRoot, QStringLiteral("FSAE-SEC-001"), QStringLiteral("FSAE-SPEC-002"), {}, QStringLiteral("Heading"),
         QStringLiteral("1. Electrical Architecture, HV Powertrain & EV Safety"), QStringLiteral("Approved"), QStringLiteral("Functional"),
         QStringLiteral("System"), QStringLiteral("HV-Accumulator"), QStringLiteral("Must"), QStringLiteral("Low"), QStringLiteral("N/A"),
         {}, {}, {}, {}, QStringLiteral("Alex Mercer"), {}},
        {pRoot, QStringLiteral("FSAE-SEC-002"), QStringLiteral("FSAE-SPEC-002"), {}, QStringLiteral("Heading"),
         QStringLiteral("2. Vehicle Performance, Structures & Aerodynamics"), QStringLiteral("Approved"), QStringLiteral("Performance"),
         QStringLiteral("System"), QStringLiteral("Chassis"), QStringLiteral("Must"), QStringLiteral("Low"), QStringLiteral("N/A"),
         {}, {}, {}, {}, QStringLiteral("Hannah Brooks"), {}},
        {pRoot, QStringLiteral("FSAE-SEC-003"), QStringLiteral("FSAE-SPEC-001"), {}, QStringLiteral("Heading"),
         QStringLiteral("3. Team Governance, Static Events & Compliance"), QStringLiteral("Approved"), QStringLiteral("NonFunctional"),
         QStringLiteral("System"), QStringLiteral("Ergonomics"), QStringLiteral("Must"), QStringLiteral("Low"), QStringLiteral("N/A"),
         {}, {}, {}, {}, QStringLiteral("Claire Hughes"), {}},

        {pRoot, QStringLiteral("FSAE-REQ-001"), QStringLiteral("FSAE-SPEC-002"), QStringLiteral("FSAE-SEC-001"), QStringLiteral("Requirement"),
         QStringLiteral("400V HV / 24V LV Architecture & 80 kW Tractive Power Limit"), QStringLiteral("Approved"), QStringLiteral("Performance"),
         QStringLiteral("System"), QStringLiteral("Powertrain"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"),
         QStringLiteral("The vehicle SHALL operate on a 400V DC tractive bus galvanically isolated from 24V LV with peak power limited to <= 80 kW per EV.2.2."),
         QStringLiteral("80.0"), QStringLiteral("<= 80.0"), QStringLiteral("kW"), QStringLiteral("Alex Mercer"), {QStringLiteral("hv"), QStringLiteral("ev2.2")}},
        {pRoot, QStringLiteral("FSAE-REQ-002"), QStringLiteral("FSAE-SPEC-002"), QStringLiteral("FSAE-SEC-002"), QStringLiteral("Requirement"),
         QStringLiteral("Total Curb Mass <= 215 kg & 46/54 Weight Distribution"), QStringLiteral("Draft"), QStringLiteral("Performance"),
         QStringLiteral("System"), QStringLiteral("Chassis"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("QM"),
         QStringLiteral("Total dry vehicle mass without driver SHALL NOT exceed 225 kg (initial concept target) with 46/54 front-to-rear weight balance."),
         QStringLiteral("225"), QStringLiteral("<= 225"), QStringLiteral("kg"), QStringLiteral("Hannah Brooks"), {QStringLiteral("mass"), QStringLiteral("targets")}},
        {pRoot, QStringLiteral("FSAE-REQ-003"), QStringLiteral("FSAE-SPEC-001"), QStringLiteral("FSAE-SEC-002"), QStringLiteral("Requirement"),
         QStringLiteral("22 km Endurance Range with Regenerative Braking"), QStringLiteral("Approved"), QStringLiteral("Performance"),
         QStringLiteral("System"), QStringLiteral("HV-Accumulator"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("QM"),
         QStringLiteral("The vehicle SHALL complete the full 22 km Endurance event finishing with >= 10% State of Charge with regenerative braking enabled."),
         QStringLiteral("22.0"), QStringLiteral(">= 22.0"), QStringLiteral("km"), QStringLiteral("Alex Mercer"), {QStringLiteral("endurance"), QStringLiteral("regen")}},
        {pRoot, QStringLiteral("FSAE-REQ-004"), QStringLiteral("FSAE-SPEC-003"), QStringLiteral("FSAE-SEC-001"), QStringLiteral("Requirement"),
         QStringLiteral("First-Pass EV & Mechanical Technical Inspection Approval"), QStringLiteral("Approved"), QStringLiteral("Regulatory"),
         QStringLiteral("Safety"), QStringLiteral("HV-Accumulator"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"),
         QStringLiteral("The vehicle SHALL pass 100% of Accumulator, Electrical, Mechanical, Tilt, Rain, and Brake Tech Inspection gates on first pass."),
         QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("%"), QStringLiteral("Ethan Cole"), {QStringLiteral("tech-inspection"), QStringLiteral("rules")}},
        {pRoot, QStringLiteral("FSAE-REQ-005"), QStringLiteral("FSAE-SPEC-002"), QStringLiteral("FSAE-SEC-002"), QStringLiteral("Requirement"),
         QStringLiteral("0–75 m Acceleration Time <= 3.70 s"), QStringLiteral("InReview"), QStringLiteral("Performance"),
         QStringLiteral("System"), QStringLiteral("Powertrain"), QStringLiteral("Should"), QStringLiteral("Medium"), QStringLiteral("QM"),
         QStringLiteral("The vehicle SHALL complete the 75 m Acceleration event from a standing start in <= 3.70 s."),
         QStringLiteral("3.70"), QStringLiteral("<= 3.70"), QStringLiteral("s"), QStringLiteral("Chloe Bennett"), {QStringLiteral("acceleration"), QStringLiteral("lap-sim")}},
        {pRoot, QStringLiteral("FSAE-REQ-006"), QStringLiteral("FSAE-SPEC-002"), QStringLiteral("FSAE-SEC-001"), QStringLiteral("Requirement"),
         QStringLiteral("Legacy 433 MHz Analog Telemetry Link (Rejected)"), QStringLiteral("Rejected"), QStringLiteral("Interface"),
         QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Wont"), QStringLiteral("Low"), QStringLiteral("N/A"),
         QStringLiteral("Legacy 433 MHz analog downlink rejected in favor of buffered digital 915 MHz RF + 4G LTE telemetry."),
         QStringLiteral("0"), QStringLiteral("N/A"), QStringLiteral("bps"), QStringLiteral("Maya Lin"), {QStringLiteral("rejected"), QStringLiteral("legacy")}},
        {pRoot, QStringLiteral("FSAE-REQ-007"), QStringLiteral("FSAE-SPEC-002"), QStringLiteral("FSAE-SEC-002"), QStringLiteral("Requirement"),
         QStringLiteral("2025 Full-CFRP Monocoque Tub Concept (Obsolete)"), QStringLiteral("Obsolete"), QStringLiteral("Manufacturing"),
         QStringLiteral("Mechanical"), QStringLiteral("Chassis"), QStringLiteral("Wont"), QStringLiteral("Low"), QStringLiteral("N/A"),
         QStringLiteral("Full-CFRP monocoque concept retired for 2027 in favor of SAE 4130 tubular spaceframe for lower cost and schedule risk."),
         QStringLiteral("0"), QStringLiteral("N/A"), QStringLiteral("kg"), QStringLiteral("Daniel Carter"), {QStringLiteral("obsolete")}}
    };
    for (const auto& r : bl1Reqs) saveReq(r, QStringLiteral("FSAE-BL-001"));

    // Freeze Baseline 1 (FSAE-BL-001: Concept & Rules Freeze)
    must(ws.reloadFromDisk(&err), err);
    {
        Baseline bl1 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("FSAE-BL-001"),
            QStringLiteral("Rules & Concept Freeze v1.0"),
            QStringLiteral("Initial concept freeze capturing season targets, FSAE Electric 2027 rules, and top-level system requirements."),
            QStringLiteral("Alex Mercer"),
            QStringLiteral("phase-pre-a"),
            QStringLiteral("FSAE-MS-001"),
            ws.index());
        must(ws.repo().saveBaseline(pRoot, bl1), QStringLiteral("save FSAE-BL-001"));
    }

    // Update FSAE-REQ-002 post-BL-001 (225 kg -> 215 kg, Draft -> Approved, v1.1)
    {
        auto rOpt = ws.repo().loadRequirement(pRoot, QStringLiteral("FSAE-REQ-002"));
        must(rOpt.has_value(), QStringLiteral("load FSAE-REQ-002"));
        Requirement r = *rOpt;
        r.version = QStringLiteral("1.1");
        r.baseline = QStringLiteral("FSAE-BL-002");
        r.status = QStringLiteral("Approved");
        r.statement = QStringLiteral("Total dry vehicle mass without driver SHALL NOT exceed 215 kg with 46% front / 54% rear static weight distribution.");
        r.acceptanceThreshold = {QStringLiteral("215"), QStringLiteral("<= 215"), QStringLiteral("kg")};
        r.approver = QStringLiteral("Alex Mercer");
        r.approvedAt = kTsMid;
        r.comments.append({QStringLiteral("Hannah Brooks"), kTsMid,
                           QStringLiteral("Tightened curb mass target from 225 kg to 215 kg after 4130 frame and CFRP container optimization.")});
        must(ws.repo().saveRequirement(pRoot, r), QStringLiteral("update FSAE-REQ-002"));
    }

    // Level-1 (3) & Level-2 (11) RequirementSpecs
    saveSpec(pEle, QStringLiteral("ELE-SPEC-001"), QStringLiteral("FSAE-SPEC-002"), QStringLiteral("Integrated HV/LV Electrical & CAN-FD Architecture"), QStringLiteral("SyRS"), QStringLiteral("Ethan Cole"), QStringLiteral("Electrical integration across harness, DAQ, controls, EV safety, and HV powertrain."));
    saveSpec(pMec, QStringLiteral("MEC-SPEC-001"), QStringLiteral("FSAE-SPEC-002"), QStringLiteral("Integrated Mechanical System & Packaging Specification"), QStringLiteral("SyRS"), QStringLiteral("Hannah Brooks"), QStringLiteral("Vehicle packaging envelope, ground clearance, and trackside serviceability."));
    saveSpec(pAdm, QStringLiteral("ADM-SPEC-001"), QStringLiteral("FSAE-SPEC-001"), QStringLiteral("Season Governance, Schedule & Static Events Specification"), QStringLiteral("StRS"), QStringLiteral("Claire Hughes"), QStringLiteral("Program milestones, regulatory deadlines, and cross-team governance."));

    saveSpec(pHar, QStringLiteral("HAR-SPEC-001"), QStringLiteral("ELE-SPEC-001"), QStringLiteral("LV Wiring Harness Subsystem Specification"), QStringLiteral("HRS"), QStringLiteral("Nathan Brooks"), QStringLiteral("Electrobuild schematics, Connector ICD, 1:1 Formboard, and crimping/continuity."));
    saveSpec(pDaq, QStringLiteral("DAQ-SPEC-001"), QStringLiteral("ELE-SPEC-001"), QStringLiteral("Data Acquisition & Telemetry Subsystem Specification"), QStringLiteral("SRS"), QStringLiteral("Maya Lin"), QStringLiteral("RF/4G telemetry, GPS/IMU, CAN-FD datalogger, strain gauges, suspension pots, and dash."));
    saveSpec(pCtr, QStringLiteral("CTR-SPEC-001"), QStringLiteral("ELE-SPEC-001"), QStringLiteral("Control & Embedded Subsystem Specification"), QStringLiteral("SRS"), QStringLiteral("Owen Miller"), QStringLiteral("STM32H7 VCU, wheel speed & steering sensors, Torque Vectoring/TC/Regen, and APPS/BSE."));
    saveSpec(pSaf, QStringLiteral("SAF-SPEC-001"), QStringLiteral("FSAE-SPEC-003"), QStringLiteral("Electrical Safety Subsystem Rules (FSAE EV.4–EV.8)"), QStringLiteral("Rules"), QStringLiteral("Ethan Cole"), QStringLiteral("BMS, SDC, IMD, BSPD, TSAL, RTDS, and Precharge/Discharge AIR circuits."));
    saveSpec(pTrv, QStringLiteral("TRV-SPEC-001"), QStringLiteral("ELE-SPEC-001"), QStringLiteral("Tractive System (400V HV Powertrain) Specification"), QStringLiteral("HRS"), QStringLiteral("Ryan Foster"), QStringLiteral("400V HV accumulator, orange shielded HV harness/HVIL, motors, inverters, and cooling."));
    saveSpec(pStr, QStringLiteral("STR-SPEC-001"), QStringLiteral("FSAE-SPEC-003"), QStringLiteral("Structures & Chassis Subsystem Specification"), QStringLiteral("Rules"), QStringLiteral("Daniel Carter"), QStringLiteral("SAE 4130 spaceframe, SES, Impact Attenuator, TIG jig, and firewall/accumulator mounts."));
    saveSpec(pVdy, QStringLiteral("VDY-SPEC-001"), QStringLiteral("MEC-SPEC-001"), QStringLiteral("Vehicle Dynamics Subsystem Specification"), QStringLiteral("HRS"), QStringLiteral("Chloe Bennett"), QStringLiteral("Suspension kinematics, CNC uprights, steering, dual-circuit brakes, and tire modeling."));
    saveSpec(pAer, QStringLiteral("AER-SPEC-001"), QStringLiteral("MEC-SPEC-001"), QStringLiteral("Aerodynamics Subsystem Specification"), QStringLiteral("HRS"), QStringLiteral("Sofia Alvarez"), QStringLiteral("CFRP front/rear wings, DRS, undertray/diffuser, sidepods, and CFD/track correlation."));
    saveSpec(pHr,  QStringLiteral("HR-SPEC-001"),  QStringLiteral("ADM-SPEC-001"), QStringLiteral("People & HR Subsystem Specification"), QStringLiteral("Rules"), QStringLiteral("Olivia Grant"), QStringLiteral("Recruitment & trainee onboarding, ESO HV certification, and hours/360 reviews."));
    saveSpec(pFin, QStringLiteral("FIN-SPEC-001"), QStringLiteral("ADM-SPEC-001"), QStringLiteral("Finance & Procurement Subsystem Specification"), QStringLiteral("StRS"), QStringLiteral("Noah Kim"), QStringLiteral("Season budget, official FSAE Cost Report & eBOM, and critical HV imports."));
    saveSpec(pMkt, QStringLiteral("MKT-SPEC-001"), QStringLiteral("ADM-SPEC-001"), QStringLiteral("Marketing & Business Subsystem Specification"), QStringLiteral("StRS"), QStringLiteral("Rachel Torres"), QStringLiteral("Sponsor acquisition, Business Plan Presentation (BPP), rollout event, and car livery."));

    // Level-1 & Level-2 Summary Requirements & Headings (31 items)
    const QList<ReqInput> midReqs = {
        {pEle, QStringLiteral("ELE-SEC-001"), QStringLiteral("ELE-SPEC-001"), {}, QStringLiteral("Heading"), QStringLiteral("1. HV/LV Electrical Integration & Data Buses"), QStringLiteral("Approved"), QStringLiteral("Functional"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("Must"), QStringLiteral("Low"), QStringLiteral("N/A"), {}, {}, {}, {}, QStringLiteral("Ethan Cole"), {}},
        {pEle, QStringLiteral("ELE-REQ-001"), QStringLiteral("ELE-SPEC-001"), QStringLiteral("FSAE-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("HV/LV Galvanic Isolation >= 2.5 kVrms & Dedicated Routing"), QStringLiteral("Approved"), QStringLiteral("Safety"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"), QStringLiteral("All HV and LV circuits SHALL maintain >= 2.5 kVrms galvanic isolation and creepage spacing per EV.4.3."), QStringLiteral("2.5"), QStringLiteral(">= 2.5"), QStringLiteral("kVrms"), QStringLiteral("Ethan Cole"), {QStringLiteral("ev4.3")}},
        {pEle, QStringLiteral("ELE-REQ-002"), QStringLiteral("ELE-SPEC-001"), QStringLiteral("ELE-SEC-001"), QStringLiteral("Requirement"), QStringLiteral("Dual CAN-FD Backbone (1 Mbps Powertrain + 500 kbps DAQ)"), QStringLiteral("Implemented"), QStringLiteral("Interface"), QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("ASIL-B"), QStringLiteral("The electrical system SHALL provide two independent 120 Ohm terminated CAN-FD buses with peak bus load <= 60%."), QStringLiteral("60"), QStringLiteral("<= 60"), QStringLiteral("% bus"), QStringLiteral("Owen Miller"), {QStringLiteral("can-fd")}},
        {pEle, QStringLiteral("ELE-REQ-003"), QStringLiteral("ELE-SPEC-001"), QStringLiteral("ELE-SEC-001"), QStringLiteral("Requirement"), QStringLiteral("24V LiFePO4 LV Battery Pack >= 45 min Endurance Runtime"), QStringLiteral("Verified"), QStringLiteral("Performance"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("QM"), QStringLiteral("The 8S LiFePO4 24V LV pack SHALL sustain VCU, BMS, AIRs, cooling pumps, and DAQ for >= 45 min continuously."), QStringLiteral("45"), QStringLiteral(">= 45"), QStringLiteral("min"), QStringLiteral("Ethan Cole"), {QStringLiteral("lv-battery")}},

        {pMec, QStringLiteral("MEC-SEC-001"), QStringLiteral("MEC-SPEC-001"), {}, QStringLiteral("Heading"), QStringLiteral("1. Mechanical Packaging, Clearance & Serviceability"), QStringLiteral("Approved"), QStringLiteral("Functional"), QStringLiteral("Mechanical"), QStringLiteral("Chassis4130"), QStringLiteral("Must"), QStringLiteral("Low"), QStringLiteral("N/A"), {}, {}, {}, {}, QStringLiteral("Hannah Brooks"), {}},
        {pMec, QStringLiteral("MEC-REQ-001"), QStringLiteral("MEC-SPEC-001"), QStringLiteral("FSAE-REQ-002"), QStringLiteral("Requirement"), QStringLiteral("Packaging Envelope & Static Ground Clearance >= 35 mm"), QStringLiteral("Approved"), QStringLiteral("Functional"), QStringLiteral("Mechanical"), QStringLiteral("Chassis4130"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("QM"), QStringLiteral("All mechanical and aerodynamic structures SHALL maintain >= 35 mm static ground clearance with a 75 kg driver."), QStringLiteral("35"), QStringLiteral(">= 35"), QStringLiteral("mm"), QStringLiteral("Hannah Brooks"), {QStringLiteral("packaging")}},
        {pMec, QStringLiteral("MEC-REQ-002"), QStringLiteral("MEC-SPEC-001"), QStringLiteral("MEC-SEC-001"), QStringLiteral("Requirement"), QStringLiteral("Trackside HV Accumulator Removal Time <= 10 min"), QStringLiteral("InReview"), QStringLiteral("NonFunctional"), QStringLiteral("Mechanical"), QStringLiteral("Chassis4130"), QStringLiteral("Should"), QStringLiteral("Low"), QStringLiteral("QM"), QStringLiteral("Chassis and bodywork fasteners SHALL allow two ESOs to remove the HV accumulator completely in <= 10 min."), QStringLiteral("10"), QStringLiteral("<= 10"), QStringLiteral("min"), QStringLiteral("Hannah Brooks"), {QStringLiteral("serviceability")}},

        {pAdm, QStringLiteral("ADM-SEC-001"), QStringLiteral("ADM-SPEC-001"), {}, QStringLiteral("Heading"), QStringLiteral("1. Season Governance & Regulatory Submissions"), QStringLiteral("Approved"), QStringLiteral("NonFunctional"), QStringLiteral("Management"), QStringLiteral("BudgetCashflow"), QStringLiteral("Must"), QStringLiteral("Low"), QStringLiteral("N/A"), {}, {}, {}, {}, QStringLiteral("Claire Hughes"), {}},
        {pAdm, QStringLiteral("ADM-REQ-001"), QStringLiteral("ADM-SPEC-001"), QStringLiteral("FSAE-SEC-003"), QStringLiteral("Requirement"), QStringLiteral("Critical Path Milestone On-Time Completion >= 85%"), QStringLiteral("Approved"), QStringLiteral("NonFunctional"), QStringLiteral("Management"), QStringLiteral("BudgetCashflow"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("N/A"), QStringLiteral("The team SHALL achieve >= 85% on-time milestone delivery across all 61 projects via weekly critical-path tracking."), QStringLiteral("85"), QStringLiteral(">= 85"), QStringLiteral("%"), QStringLiteral("Claire Hughes"), {QStringLiteral("pmo")}},
        {pAdm, QStringLiteral("ADM-REQ-002"), QStringLiteral("ADM-SPEC-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("Requirement"), QStringLiteral("Zero-Penalty Submission of SES, ESF, IAD, Cost & BPP"), QStringLiteral("Approved"), QStringLiteral("Regulatory"), QStringLiteral("Compliance"), QStringLiteral("CostReportBOM"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("N/A"), QStringLiteral("100% of mandatory FSAE regulatory submissions SHALL upload on schedule with zero late penalties."), QStringLiteral("0"), QStringLiteral("== 0"), QStringLiteral("penalties"), QStringLiteral("Claire Hughes"), {QStringLiteral("deadlines")}},

        // Level-2 Parent Requirements (11 subsystems x 2 = 22)
        {pHar, QStringLiteral("HAR-REQ-001"), QStringLiteral("HAR-SPEC-001"), QStringLiteral("ELE-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("LV Harness End-to-End Traceability & IPC-A-620 Quality"), QStringLiteral("Approved"), QStringLiteral("Manufacturing"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("ASIL-B"), QStringLiteral("The LV harness subsystem SHALL unify Electrobuild schematics, Connector ICD, 1:1 Formboard, and 100% continuity testing."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% tested"), QStringLiteral("Nathan Brooks"), {QStringLiteral("harness")}},
        {pHar, QStringLiteral("HAR-REQ-002"), QStringLiteral("HAR-SPEC-001"), QStringLiteral("HAR-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("LV Power Distribution Fuse & Solid-State PDM Protection"), QStringLiteral("Implemented"), QStringLiteral("Safety"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("QM"), QStringLiteral("Every 24V and 12V branch SHALL be overcurrent-protected via automotive fuses or solid-state PDM channels."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% fused"), QStringLiteral("Nathan Brooks"), {QStringLiteral("pdm")}},

        {pDaq, QStringLiteral("DAQ-REQ-001"), QStringLiteral("DAQ-SPEC-001"), QStringLiteral("ELE-REQ-002"), QStringLiteral("Requirement"), QStringLiteral("Synchronized Multi-Sensor Vehicle Data Acquisition (<= 1 ms Skew)"), QStringLiteral("Approved"), QStringLiteral("Performance"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("QM"), QStringLiteral("All DAQ nodes (telemetry, GPS/IMU, datalogger, strain gauges, linear pots, dash) SHALL synchronize to a common CAN-FD clock within <= 1 ms."), QStringLiteral("1.0"), QStringLiteral("<= 1.0"), QStringLiteral("ms skew"), QStringLiteral("Maya Lin"), {QStringLiteral("daq")}},
        {pDaq, QStringLiteral("DAQ-REQ-002"), QStringLiteral("DAQ-SPEC-001"), QStringLiteral("DAQ-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("DAQ Power Budget <= 18 W Continuous on 24V LV Rail"), QStringLiteral("Verified"), QStringLiteral("NonFunctional"), QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Should"), QStringLiteral("Low"), QStringLiteral("QM"), QStringLiteral("Combined DAQ instrumentation and telemetry draw SHALL NOT exceed 18 W continuous."), QStringLiteral("18"), QStringLiteral("<= 18"), QStringLiteral("W"), QStringLiteral("Maya Lin"), {QStringLiteral("power-budget")}},

        {pCtr, QStringLiteral("CTR-REQ-001"), QStringLiteral("CTR-SPEC-001"), QStringLiteral("ELE-REQ-002"), QStringLiteral("Requirement"), QStringLiteral("Deterministic Real-Time Vehicle Control & Safety Architecture"), QStringLiteral("Approved"), QStringLiteral("Safety"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-C"), QStringLiteral("The embedded control subsystem SHALL execute deterministic torque allocation, sensor diagnostics, and EV.4.7 plausibility."), QStringLiteral("1.0"), QStringLiteral("<= 1.0"), QStringLiteral("ms cycle"), QStringLiteral("Owen Miller"), {QStringLiteral("controls")}},
        {pCtr, QStringLiteral("CTR-REQ-002"), QStringLiteral("CTR-SPEC-001"), QStringLiteral("CTR-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Unified DBC 2.0 CAN-FD Message Contract & CRC-8 Protection"), QStringLiteral("Verified"), QStringLiteral("Interface"), QStringLiteral("Software"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("ASIL-B"), QStringLiteral("All safety-critical CAN-FD control messages SHALL include a rolling 4-bit counter and CRC-8 J1850 checksum."), QStringLiteral("8"), QStringLiteral("== 8"), QStringLiteral("bit CRC"), QStringLiteral("Owen Miller"), {QStringLiteral("dbc")}},

        {pSaf, QStringLiteral("SAF-REQ-001"), QStringLiteral("SAF-SPEC-001"), QStringLiteral("ELE-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Fail-Safe Non-Programmable HV Electrical Safety Chain (EV.4–EV.6)"), QStringLiteral("Approved"), QStringLiteral("Safety"), QStringLiteral("Safety"), QStringLiteral("BMS"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"), QStringLiteral("All mandatory FSAE EV safety interlocks (BMS, SDC, IMD, BSPD, TSAL, RTDS, Precharge/Discharge) SHALL fail safe on power loss."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% fail-safe"), QStringLiteral("Ethan Cole"), {QStringLiteral("ev-safety")}},
        {pSaf, QStringLiteral("SAF-REQ-002"), QStringLiteral("SAF-SPEC-001"), QStringLiteral("SAF-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Electrical System Form (ESF) Complete Documentation Alignment"), QStringLiteral("InReview"), QStringLiteral("Regulatory"), QStringLiteral("Safety"), QStringLiteral("BMS"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"), QStringLiteral("The official FSAE ESF submission SHALL match 100% of physical safety schematics, wire ratings, and datasheet limits."), QStringLiteral("100"), QStringLiteral("== 100"), QStringLiteral("% ESF"), QStringLiteral("Ethan Cole"), {QStringLiteral("esf")}},

        {pTrv, QStringLiteral("TRV-REQ-001"), QStringLiteral("TRV-SPEC-001"), QStringLiteral("FSAE-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Integrated 400V Tractive System Delivering 80 kW Across 22 km"), QStringLiteral("Approved"), QStringLiteral("Performance"), QStringLiteral("Electrical"), QStringLiteral("Powertrain"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"), QStringLiteral("The 400V accumulator, shielded HV harness, dual SiC inverters, motors, and liquid cooling SHALL sustain full Endurance duty."), QStringLiteral("80"), QStringLiteral("<= 80"), QStringLiteral("kW"), QStringLiteral("Ryan Foster"), {QStringLiteral("tractive")}},
        {pTrv, QStringLiteral("TRV-REQ-002"), QStringLiteral("TRV-SPEC-001"), QStringLiteral("TRV-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Rain Test IP65 Enclosure Qualification for All HV Boxes (EV.4.5)"), QStringLiteral("Approved"), QStringLiteral("Environmental"), QStringLiteral("Safety"), QStringLiteral("HV-Accumulator"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"), QStringLiteral("Accumulator, inverter, and motor enclosures SHALL pass the FSAE Rain Test maintaining > 500 Ohm/V isolation."), QStringLiteral("IP65"), QStringLiteral(">= IP65"), QStringLiteral("rating"), QStringLiteral("Ryan Foster"), {QStringLiteral("rain-test")}},

        {pStr, QStringLiteral("STR-REQ-001"), QStringLiteral("STR-SPEC-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("Requirement"), QStringLiteral("Integrated Primary Structure, Crashworthiness & HV Retention"), QStringLiteral("Approved"), QStringLiteral("Safety"), QStringLiteral("Structural"), QStringLiteral("Chassis4130"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("ASIL-D"), QStringLiteral("Spaceframe, IA/AIP, TIG welds, firewall, and 20g/40g accumulator mounts SHALL meet all FSAE T.3 and EV.5.5 rules."), QStringLiteral("1.5"), QStringLiteral(">= 1.5"), QStringLiteral("FoS min"), QStringLiteral("Daniel Carter"), {QStringLiteral("structures")}},
        {pVdy, QStringLiteral("VDY-REQ-001"), QStringLiteral("VDY-SPEC-001"), QStringLiteral("MEC-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Integrated Corner Assembly & >= 1.95g Peak Lateral Grip"), QStringLiteral("Approved"), QStringLiteral("Performance"), QStringLiteral("VehicleDynamics"), QStringLiteral("Suspension"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("ASIL-C"), QStringLiteral("Suspension kinematics, CNC uprights, steering, brakes, and Hoosier R20 tires SHALL achieve >= 1.95g peak lateral grip."), QStringLiteral("1.95"), QStringLiteral(">= 1.95"), QStringLiteral("g lat"), QStringLiteral("Chloe Bennett"), {QStringLiteral("dynamics")}},
        {pAer, QStringLiteral("AER-REQ-001"), QStringLiteral("AER-SPEC-001"), QStringLiteral("MEC-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Integrated CFRP Aerodynamics Package >= 950 N @ 20 m/s"), QStringLiteral("Approved"), QStringLiteral("Performance"), QStringLiteral("Aerodynamics"), QStringLiteral("FrontWing"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("QM"), QStringLiteral("Front wing, rear wing/DRS, undertray/diffuser, and sidepods SHALL deliver >= 950 N at 20 m/s within T.8 envelopes."), QStringLiteral("950"), QStringLiteral(">= 950"), QStringLiteral("N"), QStringLiteral("Sofia Alvarez"), {QStringLiteral("aero")}},
        {pHr,  QStringLiteral("HR-REQ-001"),  QStringLiteral("HR-SPEC-001"),  QStringLiteral("ADM-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Safety-First Team Readiness, ESO Coverage & Talent Continuity"), QStringLiteral("Approved"), QStringLiteral("Compliance"), QStringLiteral("HR"), QStringLiteral("PeopleESO"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("ASIL-D"), QStringLiteral("People & HR SHALL sustain >= 50 active members, >= 3 certified ESOs, and documented leadership succession."), QStringLiteral("50"), QStringLiteral(">= 50"), QStringLiteral("members"), QStringLiteral("Olivia Grant"), {QStringLiteral("hr")}},
        {pFin, QStringLiteral("FIN-REQ-001"), QStringLiteral("FIN-SPEC-001"), QStringLiteral("ADM-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Financial Solvency, Cost Report Accuracy & On-Time Imports"), QStringLiteral("Approved"), QStringLiteral("Finance"), QStringLiteral("Finance"), QStringLiteral("BudgetCashflow"), QStringLiteral("Must"), QStringLiteral("High"), QStringLiteral("N/A"), QStringLiteral("Finance & Procurement SHALL keep season spend <= $95,000, Cost Report <= $28,000, and zero import stockouts."), QStringLiteral("95000"), QStringLiteral("<= 95000"), QStringLiteral("USD"), QStringLiteral("Noah Kim"), {QStringLiteral("finance")}},
        {pMkt, QStringLiteral("MKT-REQ-001"), QStringLiteral("MKT-SPEC-001"), QStringLiteral("ADM-REQ-001"), QStringLiteral("Requirement"), QStringLiteral("Commercial Sponsorship Growth, Top-3 BPP & Brand Rollout"), QStringLiteral("Approved"), QStringLiteral("Performance"), QStringLiteral("Marketing"), QStringLiteral("Sponsorships"), QStringLiteral("Must"), QStringLiteral("Medium"), QStringLiteral("N/A"), QStringLiteral("Marketing & Business SHALL deliver >= $110k funding, Top-3 BPP readiness, and 250-guest Rollout execution."), QStringLiteral("110000"), QStringLiteral(">= 110000"), QStringLiteral("USD"), QStringLiteral("Rachel Torres"), {QStringLiteral("marketing")}}
    };
    for (const auto& r : midReqs) saveReq(r, QStringLiteral("FSAE-BL-002"));

    // Level-3 Leaf Project Specs (46) + 3 Requirements per Leaf Project (138) = 179 total reqs/headings!
    for (const auto& lf : leaves) {
        const QString lp = lf.path();
        const QString specId = lf.prefix + QStringLiteral("-SPEC-001");
        saveSpec(lp, specId, lf.parentSpecId,
                 lf.name + QStringLiteral(" Specification"),
                 lf.specDocType, lf.owner, lf.summary);

        const QString r1Id = lf.prefix + QStringLiteral("-REQ-001");
        const QString r2Id = lf.prefix + QStringLiteral("-REQ-002");
        const QString r3Id = lf.prefix + QStringLiteral("-REQ-003");
        const QString risk = (lf.safety == QLatin1String("ASIL-D") || lf.safety == QLatin1String("SIL-3"))
            ? QStringLiteral("High") : QStringLiteral("Medium");

        saveReq({lp, r1Id, specId, lf.parentReqId, QStringLiteral("Requirement"),
                 lf.r1Title, lf.r1Status, lf.r1Type, lf.discipline, lf.subsystem,
                 QStringLiteral("Must"), risk, lf.safety, lf.r1Stmt, lf.r1Target, lf.r1Tol, lf.r1Unit,
                 lf.owner, {lf.slug, lf.prefix.toLower()}}, QStringLiteral("FSAE-BL-002"));
        saveReq({lp, r2Id, specId, r1Id, QStringLiteral("Requirement"),
                 lf.r2Title, lf.r2Status, lf.r2Type, lf.discipline, lf.subsystem,
                 QStringLiteral("Must"), risk, lf.safety, lf.r2Stmt, lf.r2Target, lf.r2Tol, lf.r2Unit,
                 lf.owner, {lf.slug}}, QStringLiteral("FSAE-BL-002"));
        saveReq({lp, r3Id, specId, r1Id, QStringLiteral("Requirement"),
                 lf.r3Title, lf.r3Status, lf.r3Type, lf.discipline, lf.subsystem,
                 QStringLiteral("Should"), QStringLiteral("Low"),
                 (lf.safety == QLatin1String("N/A") ? QStringLiteral("N/A") : QStringLiteral("QM")),
                 lf.r3Stmt, lf.r3Target, lf.r3Tol, lf.r3Unit,
                 lf.owner, {lf.slug}}, QStringLiteral("FSAE-BL-002"));
    }

    // Cybersecurity / Security Requirement (ISO/SAE 21434) in Main VCU leaf project
    {
        const QString pEcuEarly = pCtr + QStringLiteral("/subprojects/main_vcu");
        Requirement secReq;
        secReq.id = QStringLiteral("ECU-REQ-004");
        secReq.specId = QStringLiteral("ECU-SPEC-001");
        secReq.specLevel = specDocTypes.value(secReq.specId, QStringLiteral("SRS"));
        secReq.parentReqId = QStringLiteral("ECU-REQ-001");
        secReq.itemKind = QStringLiteral("Requirement");
        secReq.title = QStringLiteral("Authenticated CAN-FD Torque Commands & Signed VCU Bootloader (ISO/SAE 21434)");
        secReq.version = QStringLiteral("1.0");
        secReq.baseline = QStringLiteral("FSAE-BL-002");
        secReq.status = QStringLiteral("Approved");
        secReq.reqType = QStringLiteral("Security");
        secReq.discipline = QStringLiteral("Firmware");
        secReq.subsystem = QStringLiteral("VCU-Telemetry");
        secReq.priority = QStringLiteral("Must");
        secReq.riskLevel = QStringLiteral("High");
        secReq.safetyLevel = QStringLiteral("ASIL-C");
        secReq.statement = QStringLiteral("The STM32H7 VCU SHALL authenticate safety-critical CAN-FD torque command frames via SecOC AES-128-CMAC and verify ECDSA firmware signatures before bootloader jump.");
        secReq.rationale = QStringLiteral("Prevents spoofed torque commands or unauthorized paddock reflashing over exposed diagnostic ports.");
        secReq.acceptanceThreshold = {QStringLiteral("128"), QStringLiteral("== 128"), QStringLiteral("bit CMAC")};
        secReq.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Analysis")};
        secReq.owner = QStringLiteral("Owen Miller");
        secReq.approver = QStringLiteral("Alex Mercer");
        secReq.approvedAt = kTsMid;
        secReq.tags = {QStringLiteral("security"), QStringLiteral("secoc"), QStringLiteral("iso21434")};
        secReq.typeFields.insert(QStringLiteral("threat_scenario"),
                                 QStringLiteral("Spoofed CAN-FD torque command injection or unauthorized diagnostic firmware flash"));
        secReq.typeFields.insert(QStringLiteral("cal_level"), QStringLiteral("CAL-3"));
        secReq.typeFields.insert(QStringLiteral("security_control"),
                                 QStringLiteral("SecOC AES-128-CMAC frame MAC + freshness counter + ECDSA-P256 secure boot"));
        secReq.createdAt = kTsEarly;
        secReq.updatedAt = kTsMid;
        must(ws.repo().saveRequirement(pEcuEarly, secReq), QStringLiteral("save ECU-REQ-004"));
    }

    // Generate & attach 9 Requirement technical attachments (6 PNGs + 1 PDF + 2 reference CSVs)
    const QString pSdc = pSaf + QStringLiteral("/subprojects/shutdown_circuit");
    const QString pFrb = pHar + QStringLiteral("/subprojects/formboard");
    const QString pCon = pHar + QStringLiteral("/subprojects/connectors_icd");
    const QString pCfd = pAer + QStringLiteral("/subprojects/cfd_validation");
    const QString pKin = pVdy + QStringLiteral("/subprojects/suspension_kinematics");
    const QString pTrk = pDaq + QStringLiteral("/subprojects/track_recon");
    const QString pChs = pStr + QStringLiteral("/subprojects/spaceframe_ses");
    const QString pCst = pFin + QStringLiteral("/subprojects/cost_report_ebom");

    const QString archPng = assetTmp.filePath(QStringLiteral("fsae_hv_lv_architecture.png"));
    must(generateHvLvArchitecturePng(archPng), QStringLiteral("generate fsae_hv_lv_architecture.png"));
    must(attachFileFast(ws, pRoot, ArtifactType::Requirement, QStringLiteral("FSAE-REQ-001"), archPng, true,
                        QStringLiteral("400V HV Tractive & 24V LV / CAN-FD System Architecture Diagram")),
         QStringLiteral("attach fsae_hv_lv_architecture.png"));

    const QString sdcPng = assetTmp.filePath(QStringLiteral("fsae_shutdown_circuit.png"));
    must(generateShutdownCircuitPng(sdcPng), QStringLiteral("generate fsae_shutdown_circuit.png"));
    must(attachFileFast(ws, pSdc, ArtifactType::Requirement, QStringLiteral("SDC-REQ-001"), sdcPng, true,
                        QStringLiteral("24V Series Fail-Safe Shutdown Circuit Schematic (SDC EV.6)")),
         QStringLiteral("attach fsae_shutdown_circuit.png"));

    const QString formboardPng = assetTmp.filePath(QStringLiteral("fsae_formboard_harness.png"));
    must(generateFormboardHarnessPng(formboardPng), QStringLiteral("generate fsae_formboard_harness.png"));
    must(attachFileFast(ws, pFrb, ArtifactType::Requirement, QStringLiteral("FRB-REQ-001"), formboardPng, true,
                        QStringLiteral("1:1 LV Wiring Harness Formboard (Nailboard) Layout")),
         QStringLiteral("attach fsae_formboard_harness.png"));

    const QString aeroPng = assetTmp.filePath(QStringLiteral("fsae_aero_cfd_map.png"));
    must(generateAeroCfdMapPng(aeroPng), QStringLiteral("generate fsae_aero_cfd_map.png"));
    must(attachFileFast(ws, pCfd, ArtifactType::Requirement, QStringLiteral("CFD-REQ-001"), aeroPng, true,
                        QStringLiteral("STAR-CCM+ Full-Car CFD Cp / Downforce Map @ 20 m/s")),
         QStringLiteral("attach fsae_aero_cfd_map.png"));

    const QString kinPng = assetTmp.filePath(QStringLiteral("fsae_suspension_kinematics.png"));
    must(generateSuspensionKinematicsPng(kinPng), QStringLiteral("generate fsae_suspension_kinematics.png"));
    must(attachFileFast(ws, pKin, ArtifactType::Requirement, QStringLiteral("KIN-REQ-001"), kinPng, true,
                        QStringLiteral("Front Double Wishbone + Pushrod Kinematics & Camber Gain Curve")),
         QStringLiteral("attach fsae_suspension_kinematics.png"));

    const QString trkPng = assetTmp.filePath(QStringLiteral("fsae_track_reconstruction.png"));
    must(generateTrackReconstructionPng(trkPng), QStringLiteral("generate fsae_track_reconstruction.png"));
    must(attachFileFast(ws, pTrk, ArtifactType::Requirement, QStringLiteral("TRK-REQ-001"), trkPng, true,
                        QStringLiteral("20 Hz GPS + 6-DoF IMU Autocross Track Map & G-G Friction Circle")),
         QStringLiteral("attach fsae_track_reconstruction.png"));

    const QString sesPdf = assetTmp.filePath(QStringLiteral("fsae_ses_datasheet.pdf"));
    must(generateSesDatasheetPdf(sesPdf), QStringLiteral("generate fsae_ses_datasheet.pdf"));
    must(attachFileFast(ws, pChs, ArtifactType::Requirement, QStringLiteral("CHS-REQ-001"), sesPdf, true,
                        QStringLiteral("SES & SAE 4130 Tubular Spaceframe Summary Datasheet (PDF)")),
         QStringLiteral("attach fsae_ses_datasheet.pdf"));

    // Reference CSV #1: docs/connector_pinout_icd.csv -> CON-REQ-001
    const QString icdCsvPath = QDir(targetDir).filePath(QStringLiteral("docs/connector_pinout_icd.csv"));
    must(RepositoryManager::writeTextFileAtomic(
             icdCsvPath,
             QStringLiteral(
                 "ConnectorID,Location,Series,PartNumber,Pin,SignalName,WireAWG,WireColor,MaxCurrentA,Subsystem,Notes\n"
                 "J1-VCU,Central Trunk,Molex MX150,33472-4001,1,VBAT_24V_SW,16,RD,10.0,ECU,Fused 10A Main VCU\n"
                 "J1-VCU,Central Trunk,Molex MX150,33472-4001,2,GND_VCU,16,BK,10.0,ECU,Star Ground Chassis\n"
                 "J1-VCU,Central Trunk,Molex MX150,33472-4001,3,CAN1_PT_H,22,YE,0.5,ECU,1 Mbps Twisted Shielded\n"
                 "J1-VCU,Central Trunk,Molex MX150,33472-4001,4,CAN1_PT_L,22,GN,0.5,ECU,120 Ohm Terminated\n"
                 "J1-VCU,Central Trunk,Molex MX150,33472-4001,5,DRS_PWM_OUT,20,BU,2.5,RWN,Fail-Safe Closed Relay\n"
                 "J2-DASH,Steering Wheel,Deutsch AS16,AS616-35PN,1,CAN2_DAQ_H,22,WH,0.5,DSP,500 kbps Dash Bus\n"
                 "J2-DASH,Steering Wheel,Deutsch AS16,AS616-35PN,2,CAN2_DAQ_L,22,GY,0.5,DSP,500 kbps Dash Bus\n"
                 "J3-PEDAL,Front Bulkhead,Deutsch DT,DT04-12PA,1,APPS1_SIG,22,OG,0.1,APP,0.5-4.5V Redundant 1\n"
                 "J3-PEDAL,Front Bulkhead,Deutsch DT,DT04-12PA,2,APPS2_SIG,22,VT,0.1,APP,0.25-2.25V Redundant 2\n"
                 "J3-PEDAL,Front Bulkhead,Deutsch DT,DT04-12PA,3,BSE_PRESS_F,22,BN,0.1,BRK,0-150 bar Front Line\n"
                 "J3-PEDAL,Front Bulkhead,Deutsch DT,DT04-12PA,4,SDC_BOTS_OUT,18,RD/YE,3.0,SDC,24V Fail-Safe Series\n"
                 "J4-BMS,Rear Bulkhead,Deutsch DT,DT04-8PA,1,SDC_BMS_OK,18,RD/WH,3.0,BMS,Hardware Latch Output\n"
                 "J4-BMS,Rear Bulkhead,Deutsch DT,DT04-8PA,2,SDC_IMD_OK,18,RD/BK,3.0,IMD,Bender IR155 Latch\n"
                 "J5-INV,Rear Powertrain,Molex MX150,33482-1601,1,HVIL_RET,20,OG/BK,1.0,HVH,Radlok/HVP800 Loop\n"
                 "J6-DAQ,Sidepod Bay,Deutsch DTM,DTM04-12PA,1,SG_PUSHROD_FL,24,PK,0.05,STG,Full-Bridge 350 Ohm\n")),
         QStringLiteral("write docs/connector_pinout_icd.csv"));
    must(attachFileFast(ws, pCon, ArtifactType::Requirement, QStringLiteral("CON-REQ-001"), icdCsvPath, false,
                        QStringLiteral("Master Deutsch/Molex Connector & Pinout ICD Spreadsheet (docs/connector_pinout_icd.csv)")),
         QStringLiteral("attach connector_pinout_icd.csv"));

    // Reference CSV #2: docs/fsae_cost_ebom_summary.csv -> CST-REQ-001
    const QString ebomCsvPath = QDir(targetDir).filePath(QStringLiteral("docs/fsae_cost_ebom_summary.csv"));
    must(RepositoryManager::writeTextFileAtomic(
             ebomCsvPath,
             QStringLiteral(
                 "AssemblyCode,Subsystem,ProjectPrefix,PartCount,MaterialCostUSD,ProcessCostUSD,FastenersUSD,TotalCostUSD,MakeOrBuy\n"
                 "EL-01,HV Accumulator 96S4P,ACC,74,4820.00,640.00,190.00,5650.00,Make/Buy\n"
                 "EL-02,Motors Dual SiC Inverter & Cooling,MOT,46,5120.00,480.00,120.00,5720.00,Buy\n"
                 "EL-03,EV Safety (BMS/SDC/IMD/BSPD/AIRs),SAF,58,1940.00,310.00,85.00,2335.00,Make/Buy\n"
                 "EL-04,LV & HV Wiring Harnesses,HAR,42,890.00,460.00,65.00,1415.00,Make\n"
                 "EL-05,VCU Controls & DAQ Suite,DAQ,38,1420.00,290.00,55.00,1765.00,Make/Buy\n"
                 "ME-01,SAE 4130 Spaceframe IA & Firewall,CHS,52,1380.00,1150.00,160.00,2690.00,Make\n"
                 "ME-02,Suspension Uprights Steering & Brakes,VDY,68,2640.00,1420.00,210.00,4270.00,Make/Buy\n"
                 "ME-03,CFRP Aero Package & Active DRS,AER,34,1620.00,840.00,115.00,2575.00,Make\n"
                 "TOTAL,FSAE-EV 2027 Complete Vehicle,FSAE,412,19830.00,5590.00,1000.00,26420.00,Under $28k Cap\n")),
         QStringLiteral("write docs/fsae_cost_ebom_summary.csv"));
    must(attachFileFast(ws, pCst, ArtifactType::Requirement, QStringLiteral("CST-REQ-001"), ebomCsvPath, false,
                        QStringLiteral("Official FSAE Cost Report & eBOM Roll-Up Summary (docs/fsae_cost_ebom_summary.csv)")),
         QStringLiteral("attach fsae_cost_ebom_summary.csv"));

    // Freeze Baseline 2 (FSAE-BL-002: PDR 61-Project Allocation Freeze)
    must(ws.reloadFromDisk(&err), err);
    {
        Baseline bl2 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("FSAE-BL-002"),
            QStringLiteral("PDR Subsystem Freeze v1.1"),
            QStringLiteral("PDR baseline freeze after allocating 63 specs and 184 requirements across all 61 projects with technical attachments."),
            QStringLiteral("Hannah Brooks"),
            QStringLiteral("phase-b"),
            QStringLiteral("FSAE-MS-003"),
            ws.index());
        must(ws.repo().saveBaseline(pRoot, bl2), QStringLiteral("save FSAE-BL-002"));
    }

    // =========================================================================
    // 5. Rich, Complete Wiki Documentation (66 Wiki Pages — Zero Stubs!)
    // =========================================================================
    auto saveWiki = [&](const QString& proj, const QString& relPath, const QString& title, const QString& content) {
        WikiPage w;
        w.relativePath = relPath; w.title = title; w.content = content;
        must(ws.repo().saveWikiPage(proj, w), QStringLiteral("save wiki %1/%2").arg(proj, relPath));
    };

    // 6 Comprehensive Root Wiki Pages
    saveWiki(pRoot, QStringLiteral("index.md"), QStringLiteral("FSAE-EV 2027 — Formula Electric Engineering Portal"),
             QStringLiteral(
                 "# FSAE-EV 2027 — Formula Electric Engineering & Management Portal\n\n"
                 "Welcome to the official **FSAE-EV 2027 (`FSAE`)** validation workspace spanning **4 hierarchy levels and 61 projects** "
                 "(Root -> 3 Systems -> 11 Subsystems -> 46 Leaf Engineering & Management Projects).\n\n"
                 "## Quick Navigation (Clickable Traceability)\n\n"
                 "- 400V HV / 24V LV System Architecture: [[FSAE-REQ-001]]\n"
                 "- Shutdown Circuit (SDC EV.6): [[SDC-REQ-001]]\n"
                 "- 400V HV Accumulator Pack (6 MJ): [[ACC-REQ-001]]\n"
                 "- SAE 4130 Tubular Spaceframe & SES: [[CHS-REQ-001]]\n"
                 "- Suspension Kinematics & Pushrods: [[KIN-REQ-001]]\n"
                 "- Full-Car CFD & Aero Package: [[CFD-REQ-001]]\n"
                 "- Season Portfolio Epic: [[FSAE-EPIC-001]]\n"
                 "- Critical Open Blocker Defects: [[SDC-DEF-001]], [[ACC-BUG-001]], [[FWL-DEF-001]]\n"
                 "- Unmitigated High-AP FMEA Risks: [[PRC-FM-001]], [[ACC-FM-001]], [[FWL-FM-001]], [[IMP-FM-001]]\n\n"
                 "## 4-Level Program Architecture Summary\n\n"
                 "| System (Level 1) | Prefix | Inherits | Subsystems (Level 2) | Leaf Projects (Level 3) | Lead |\n"
                 "| :--- | :--- | :--- | ---: | ---: | :--- |\n"
                 "| Electrical System | `ELE` | `true` | 5 (`HAR`, `DAQ`, `CTR`, `SAF`, `TRV`) | 23 | Ethan Cole |\n"
                 "| Mechanical System | `MEC` | `false` | 3 (`STR`, `VDY`, `AER`) | 14 | Hannah Brooks |\n"
                 "| Administration & Management | `ADM` | `false` | 3 (`HR`, `FIN`, `MKT`) | 9 | Claire Hughes |\n"
                 "| **Total Workspace** | `FSAE` | — | **11 Subsystems** | **46 Leaf Projects (61 Total)** | **Alex Mercer** |\n\n"
                 "## VCU CAN-FD Telemetry Frame Contract (ID `0x110` — 100 Hz)\n\n"
                 "```cpp\n"
                 "struct FsaeVcuTelemetryFrame {\n"
                 "    uint32_t timestamp_ms;\n"
                 "    uint16_t hv_bus_volts_x10;   // 4000 = 400.0 V DC\n"
                 "    int16_t  tractive_curr_x10;  // 0.1 A (+ discharge / - regen)\n"
                 "    uint8_t  sdc_flags;          // bit0=BMS bit1=IMD bit2=BSPD bit3=HVIL\n"
                 "    uint8_t  drs_active;         // 0=Closed, 1=Open\n"
                 "    int16_t  torque_nm_x10;\n"
                 "    uint8_t  rolling_counter;    // 0..15\n"
                 "    uint8_t  crc8_j1850;\n"
                 "};\n"
                 "```\n\n"
                 "## Root Documentation Library\n\n"
                 "- `architecture/electrical_hv_lv_architecture.md` — 400V HV Power, LV Rail & CAN-FD ID Matrix\n"
                 "- `architecture/mechanical_aero_overview.md` — Mass Budget, Structural Load Cases & Aero Map\n"
                 "- `rules/fsae_ev_compliance_matrix.md` — FSAE Electric 2027 Technical Rules Traceability Matrix\n"
                 "- `reviews/design_review_minutes.md` — Gate 1/2/3 Minutes, Waiver `WVR-FSAE-01`, and CDR Action Items\n"
                 "- `guides/validation_checklist.md` — Complete Feature Stress-Test & CDR Sign-Off Checklist\n"));

    saveWiki(pRoot, QStringLiteral("architecture/electrical_hv_lv_architecture.md"), QStringLiteral("Electrical Architecture: 400V HV, 24V LV & CAN-FD ID Matrix"),
             QStringLiteral(
                 "# Electrical Architecture: 400V HV, 24V LV & CAN-FD Bus\n\n"
                 "## 1. High-Voltage Tractive System (400V DC / 80 kW Cap)\n\n"
                 "Six removable 16S4P Molicel P45B segments ([[ACC-REQ-001]]) supply 403.2 V max (6.8 kWh total, 4.05 MJ per segment) through "
                 "dual Kilovac EV200 AIRs ([[PRC-REQ-001]]) and 35 mm^2 orange shielded HV cabling with series HVIL ([[HVH-REQ-001]]) to the dual SiC inverter ([[MOT-REQ-001]]).\n\n"
                 "## 2. HV & LV Power Budget\n\n"
                 "| Domain | Rail | Nominal Power | Peak Power | Governing Requirement |\n"
                 "| :--- | :--- | ---: | ---: | :--- |\n"
                 "| Tractive Drive (Dual SiC + PMSM) | 400V HV | 28.0 kW | 79.5 kW (EV.2.2) | [[FSAE-REQ-001]] / [[MOT-REQ-001]] |\n"
                 "| Cooling Pump & Radiator Fans | 24V LV | 78 W | 145 W | [[MOT-REQ-002]] |\n"
                 "| AIR Coils + SDC + BMS + IMD + BSPD | 24V LV | 34 W | 62 W | [[SDC-REQ-001]] / [[BMS-REQ-001]] |\n"
                 "| VCU STM32H7 + Sensors + DRS Servo | 24V LV | 22 W | 54 W | [[ECU-REQ-001]] / [[RWN-REQ-001]] |\n"
                 "| DAQ Logger + Telemetry + Strain + Dash | 24V LV | 14 W | 18 W | [[DAQ-REQ-002]] |\n\n"
                 "## 3. Master CAN-FD Message Allocation\n\n"
                 "| CAN ID | Bus | Rate | Publisher | Payload Summary | Requirement |\n"
                 "| :--- | :--- | ---: | :--- | :--- | :--- |\n"
                 "| `0x100` | CAN1-PT (1 Mbps) | 1000 Hz | VCU (`ECU`) | Left/Right Motor Torque Commands + CRC8 | [[ECU-REQ-001]] |\n"
                 "| `0x110` | CAN1-PT (1 Mbps) | 100 Hz | VCU (`ECU`) | HV Bus V/I, SDC Flags, DRS State | [[VCL-REQ-002]] |\n"
                 "| `0x120` | CAN1-PT (1 Mbps) | 50 Hz | BMS (`BMS`) | Min/Max Cell V, Peak Temp, Derating % | [[BMS-REQ-001]] |\n"
                 "| `0x210` | CAN2-DAQ (500 kbps) | 500 Hz | Strain (`STG`) | 8x Pushrod & Wishbone Load Channels | [[STG-REQ-001]] |\n"
                 "| `0x220` | CAN2-DAQ (500 kbps) | 200 Hz | Track (`TRK`) | 20 Hz GNSS + 6-DoF IMU + Susp. Travel | [[TRK-REQ-001]] |\n"));

    saveWiki(pRoot, QStringLiteral("architecture/mechanical_aero_overview.md"), QStringLiteral("Mechanical, Structural & Aerodynamics Engineering Overview"),
             QStringLiteral(
                 "# Mechanical, Structural & Aerodynamics Engineering Overview\n\n"
                 "## 1. Vehicle Curb Mass Budget (Target <= 215.0 kg — [[FSAE-REQ-002]])\n\n"
                 "| Subsystem | Target (kg) | Current CAD (kg) | Margin (kg) | Key Requirement |\n"
                 "| :--- | ---: | ---: | ---: | :--- |\n"
                 "| 400V HV Accumulator & BMS | 48.0 | 47.4 | +0.6 | [[ACC-REQ-003]] |\n"
                 "| Motors, SiC Inverters & Cooling | 31.0 | 30.2 | +0.8 | [[MOT-REQ-001]] |\n"
                 "| SAE 4130 Frame, IA/AIP & Firewall | 36.5 | 35.8 | +0.7 | [[CHS-REQ-002]] |\n"
                 "| Suspension, Uprights, Brakes & Steering | 56.0 | 55.4 | +0.6 | [[UPR-REQ-001]] |\n"
                 "| CFRP Aero Package & Active DRS | 18.5 | 18.1 | +0.4 | [[FWN-REQ-003]] |\n"
                 "| HV/LV Harnesses, VCU & DAQ | 13.0 | 12.6 | +0.4 | [[ELB-REQ-003]] |\n"
                 "| Seat, Belts, Bodywork & Livery | 12.0 | 11.7 | +0.3 | [[RLO-REQ-003]] |\n"
                 "| **Total Dry Vehicle** | **215.0** | **211.2** | **+3.8** | **46.1% F / 53.9% R** |\n\n"
                 "## 2. Structural & Aerodynamic Targets\n\n"
                 "- **Spaceframe Torsional Rigidity**: `3,140 N*m/deg` FEA vs `>= 2,800 N*m/deg` target ([[CHS-REQ-002]]).\n"
                 "- **Impact Attenuator Drop Test**: `16.8g` avg, `31.2g` peak, `7,620 J` absorbed ([[IAT-REQ-001]]).\n"
                 "- **Full-Car Aero Map @ 20 m/s**: `965 N` downforce (`CL*A = 3.94 m^2`), `314 N` drag (`CD*A = 1.28 m^2`), `-24.5%` DRS drag drop ([[CFD-REQ-001]], [[RWN-REQ-001]]).\n"));

    saveWiki(pRoot, QStringLiteral("rules/fsae_ev_compliance_matrix.md"), QStringLiteral("FSAE Electric 2027 Rules Compliance Matrix"),
             QStringLiteral(
                 "# FSAE Electric 2027 Rules Compliance Matrix\n\n"
                 "| Rule | Technical Mandate | Requirement | Verification | Status |\n"
                 "| :--- | :--- | :--- | :--- | :--- |\n"
                 "| EV.1.2 | Certified Electrical Safety Officers (ESO) | [[ESO-REQ-001]] | [[ESO-TC-001]] | Approved |\n"
                 "| EV.2.2 | Maximum Tractive Power <= 80 kW | [[FSAE-REQ-001]] | [[MOT-TC-001]] | Approved |\n"
                 "| EV.4.7 / T.4.2 | APPS/BSE Plausibility <= 100 ms Cutoff | [[APP-REQ-001]] | [[APP-TC-001]] | Verified |\n"
                 "| EV.4.8 | Non-Programmable Analog BSPD | [[BSPD-REQ-001]] | [[BSPD-TC-001]] | Bench Tuning |\n"
                 "| EV.4.10 / EV.4.12 | TSAL Steady Green/Flashing Red & RTDS >= 80 dBA | [[TSAL-REQ-001]] | [[TSAL-TC-001]] | Verified |\n"
                 "| EV.5.3 / EV.5.5 | Segments <= 120V/6 MJ & 20g/40g Mounts | [[ACC-REQ-001]] / [[FWL-REQ-001]] | [[ACC-TC-001]] | Suspect (v1.1) |\n"
                 "| EV.6.1 / EV.6.6 | Series SDC & Discharge < 60V in <= 5 s | [[SDC-REQ-001]] / [[PRC-REQ-002]] | [[SDC-TC-001]] | Blocker [[SDC-DEF-001]] |\n"
                 "| T.3.2 / T.3.19 | SAE 4130 SES & IA Drop Test (>= 7,300 J) | [[CHS-REQ-001]] / [[IAT-REQ-001]] | [[IAT-TC-001]] | Verified |\n"
                 "| T.6.1 / T.7.1 | Steering <= 3 deg Freeplay & 4-Wheel Brake Lockup | [[STRG-REQ-001]] / [[BRK-REQ-001]] | [[BRK-TC-001]] | Planned Track |\n"));

    saveWiki(pRoot, QStringLiteral("reviews/design_review_minutes.md"), QStringLiteral("Gate 1/2/3 Design Review Minutes & CDR Action Items"),
             QStringLiteral(
                 "# Gate 1/2/3 Design Review Minutes & CDR Readiness\n\n"
                 "- **Gate 1 (Concept)**: Completed `2026-11-05` — Baseline `FSAE-BL-001` frozen.\n"
                 "- **Gate 2 (SRR)**: PassedWithWaivers `2026-11-22` — Waiver `WVR-FSAE-01` deferred HVIL environmental pull-test report to Gate 3.\n"
                 "- **Gate 3 (PDR)**: ReadyForReview `2026-12-10` — Baseline `FSAE-BL-002` frozen across all 61 projects.\n"
                 "- **Gate 4 (CDR — Active)**: Scheduled `2027-01-04` (`FSAE-MS-004`). Baseline `FSAE-BL-003` captured pre-CDR.\n\n"
                 "## Open CDR Blockers & Action Items\n\n"
                 "1. Close [[SDC-DEF-001]]: Replace AIR coil freewheeling diode with 36V bidirectional TVS clamp (`22.4 ms -> < 10 ms`).\n"
                 "2. Close [[ACC-BUG-001]]: Upgrade Segment 3 copper busbar thickness from 1.0 mm to 2.0 mm (`78.4 C -> < 58 C`).\n"
                 "3. Close [[FWL-DEF-001]]: Modify firewall flange cutout for 6 mm Radlok HVIL clearance.\n"
                 "4. Audit post-BL-003 suspect links triggered by v1.1 updates to [[ACC-REQ-001]], [[RWN-REQ-001]], [[CON-REQ-001]], [[ECU-REQ-001]], [[BRK-REQ-001]], and [[IMP-REQ-001]].\n"
                 "5. Mitigate all 7 unmitigated High-AP FMEA items ([[PRC-FM-001]], [[ACC-FM-001]], [[FWL-FM-001]], [[IMP-FM-001]], [[BRK-FM-001]], [[ASM-FM-001]], [[ECU-FM-001]]).\n"));

    saveWiki(pRoot, QStringLiteral("guides/validation_checklist.md"), QStringLiteral("Advanced-PLM Feature Validation & CDR Checklist"),
             QStringLiteral(
                 "# Advanced-PLM Feature Validation & CDR Sign-Off Checklist\n\n"
                 "1. **4-Level Project Explorer (61 Projects)**: Expand `FSAE` -> `ELE`/`MEC`/`ADM` -> 11 Subsystems -> 46 Leaf Projects; verify `SAF` FMEA S=9/10 override and `MEC`/`ADM` custom discipline sets (`inherits: false`).\n"
                 "2. **Dashboard & Warnings**: Confirm Active Sprint `Sprint-04-CDR-Freeze` (`2026-12-14` to `2027-01-04`), open Blocker defects, 7 Unmitigated High-AP FMEAs, 15+ Suspect links, and 4 Broken links.\n"
                 "3. **Requirements & Attachments**: Inspect 10 real attachments across `FSAE-REQ-001`, `SDC-REQ-001`, `FRB-REQ-001`, `CFD-REQ-001`, `KIN-REQ-001`, `TRK-REQ-001`, `CHS-REQ-001`, `CON-REQ-001`, `CST-REQ-001`, and `SDC-TEX-001`.\n"
                 "4. **Baselines & Diffs**: Compare `FSAE-BL-001` -> `FSAE-BL-002` -> `FSAE-BL-003` -> Live State.\n"
                 "5. **Gantt, Kanban & FMEA Matrix**: Verify WBS summary brackets, dependency arrows, red Progress Line zig-zag across `2026-12-25`, and FMEA 10x10 Pre-Mitigation vs Residual risk shift.\n"));

    // 3 Level-1 + 11 Level-2 Rich Index Wiki Pages
    saveWiki(pEle, QStringLiteral("index.md"), QStringLiteral("Electrical System (ELE) — Architecture & Subsystems"),
             QStringLiteral("# Electrical System (`ELE`)\n\n"
                            "Integrates 5 subsystems and 23 leaf projects spanning 400V HV powertrain, EV safety, embedded controls, DAQ, and LV wiring harnesses.\n\n"
                            "| Subsystem | Prefix | Leaf Projects | Key Requirement | Epic / Feature |\n"
                            "| :--- | :--- | ---: | :--- | :--- |\n"
                            "| LV Wiring Harness | `HAR` | 4 (`ELB`, `CON`, `FRB`, `ASM`) | [[HAR-REQ-001]] | [[HAR-FEAT-001]] |\n"
                            "| Data Acquisition | `DAQ` | 6 (`TEL`, `TRK`, `LOG`, `STG`, `SUS`, `DSP`) | [[DAQ-REQ-001]] | [[DAQ-FEAT-001]] |\n"
                            "| Control & Embedded | `CTR` | 4 (`ECU`, `WSS`, `VCL`, `APP`) | [[CTR-REQ-001]] | [[CTR-FEAT-001]] |\n"
                            "| Electrical Safety | `SAF` | 6 (`BMS`, `SDC`, `IMD`, `BSPD`, `TSAL`, `PRC`) | [[SAF-REQ-001]] | [[SAF-FEAT-001]] |\n"
                            "| Tractive System (HV) | `TRV` | 3 (`ACC`, `HVH`, `MOT`) | [[TRV-REQ-001]] | [[TRV-FEAT-001]] |\n"));
    saveWiki(pMec, QStringLiteral("index.md"), QStringLiteral("Mechanical System (MEC) — Architecture & Subsystems"),
             QStringLiteral("# Mechanical System (`MEC`)\n\n"
                            "Independent mechanical discipline workspace (`inherits: false`) spanning 3 subsystems and 14 leaf projects.\n\n"
                            "| Subsystem | Prefix | Leaf Projects | Key Requirement | Feature |\n"
                            "| :--- | :--- | ---: | :--- | :--- |\n"
                            "| Structures & Chassis | `STR` | 4 (`CHS`, `IAT`, `JIG`, `FWL`) | [[STR-REQ-001]] | [[STR-FEAT-001]] |\n"
                            "| Vehicle Dynamics | `VDY` | 5 (`KIN`, `UPR`, `STRG`, `BRK`, `TIR`) | [[VDY-REQ-001]] | [[VDY-FEAT-001]] |\n"
                            "| Aerodynamics | `AER` | 5 (`FWN`, `RWN`, `UND`, `SDP`, `CFD`) | [[AER-REQ-001]] | [[AER-FEAT-001]] |\n"));
    saveWiki(pAdm, QStringLiteral("index.md"), QStringLiteral("Administration & Management (ADM) — Operations & Static Events"),
             QStringLiteral("# Administration & Management (`ADM`)\n\n"
                            "Independent management workspace (`inherits: false`) coordinating HR/ESO compliance, season finance/Cost Report, and sponsorship/BPP across 9 leaf projects.\n\n"
                            "| Subsystem | Prefix | Leaf Projects | Key Requirement | Feature |\n"
                            "| :--- | :--- | ---: | :--- | :--- |\n"
                            "| People & HR | `HR` | 3 (`REC`, `ESO`, `ENG`) | [[HR-REQ-001]] | [[HR-FEAT-001]] |\n"
                            "| Finance & Procurement | `FIN` | 3 (`BDG`, `CST`, `IMP`) | [[FIN-REQ-001]] | [[FIN-FEAT-001]] |\n"
                            "| Marketing & Business | `MKT` | 3 (`SPN`, `BPP`, `RLO`) | [[MKT-REQ-001]] | [[MKT-FEAT-001]] |\n"));

    struct SubWikiRow { QString path, title, prefix, lead, scope, links; };
    const QList<SubWikiRow> l2Wikis = {
        {pHar, QStringLiteral("LV Wiring Harness (HAR)"), QStringLiteral("HAR"), QStringLiteral("Nathan Brooks"), QStringLiteral("2D/3D Electrobuild schematics, Deutsch/Molex ICD, 1:1 Formboard nailboard, and IPC-A-620 crimping."), QStringLiteral("- [[ELB-REQ-001]] / [[CON-REQ-001]] / [[FRB-REQ-001]] / [[ASM-REQ-001]]\n- Feature: [[HAR-FEAT-001]]")},
        {pDaq, QStringLiteral("Data Acquisition — DAQ"), QStringLiteral("DAQ"), QStringLiteral("Maya Lin"), QStringLiteral("Real-time RF/4G telemetry, 20 Hz GPS + IMU track reconstruction, 1 kHz SD datalogger, strain gauges, linear pots, and OLED dash."), QStringLiteral("- [[TEL-REQ-001]] / [[TRK-REQ-001]] / [[LOG-REQ-001]] / [[STG-REQ-001]] / [[SUS-REQ-001]] / [[DSP-REQ-001]]\n- Feature: [[DAQ-FEAT-001]]")},
        {pCtr, QStringLiteral("Control & Embedded (CTR)"), QStringLiteral("CTR"), QStringLiteral("Owen Miller"), QStringLiteral("STM32H7 FreeRTOS VCU, 4x wheel speed & steering angle sensors, Torque Vectoring/TC/Regen/DRS, and EV.4.7 APPS/BSE."), QStringLiteral("- [[ECU-REQ-001]] / [[WSS-REQ-001]] / [[VCL-REQ-001]] / [[APP-REQ-001]]\n- Feature: [[CTR-FEAT-001]]")},
        {pSaf, QStringLiteral("Electrical Safety (SAF)"), QStringLiteral("SAF"), QStringLiteral("Ethan Cole"), QStringLiteral("Overrides FMEA S=9/10 for HV arc/thermal runaway. Covers BMS, SDC, Bender IR155 IMD, analog BSPD, TSAL/RTDS, and Precharge/AIRs."), QStringLiteral("- [[BMS-REQ-001]] / [[SDC-REQ-001]] / [[IMD-REQ-001]] / [[BSPD-REQ-001]] / [[TSAL-REQ-001]] / [[PRC-REQ-001]]\n- Blocker: [[SDC-DEF-001]]")},
        {pTrv, QStringLiteral("Tractive System — HV (TRV)"), QStringLiteral("TRV"), QStringLiteral("Ryan Foster"), QStringLiteral("400V 96S4P HV accumulator (<=120V/6 MJ per segment), orange shielded HV harness/HVIL, dual SiC inverters, motors, and liquid cooling."), QStringLiteral("- [[ACC-REQ-001]] / [[HVH-REQ-001]] / [[MOT-REQ-001]]\n- Blocker: [[ACC-BUG-001]]")},
        {pStr, QStringLiteral("Structures & Chassis (STR)"), QStringLiteral("STR"), QStringLiteral("Daniel Carter"), QStringLiteral("SAE 4130 spaceframe + SES, Al 5052 honeycomb IA/AIP + Drop Test, TIG welding jig, and Al/Nomex firewall + 20g/40g mounts."), QStringLiteral("- [[CHS-REQ-001]] / [[IAT-REQ-001]] / [[JIG-REQ-001]] / [[FWL-REQ-001]]\n- Blocker: [[FWL-DEF-001]]")},
        {pVdy, QStringLiteral("Vehicle Dynamics (VDY)"), QStringLiteral("VDY"), QStringLiteral("Chloe Bennett"), QStringLiteral("Double wishbone pushrod kinematics, 5-axis CNC 7075-T6 uprights, Ackermann steering, dual-circuit brakes, and TTC/Pacejka Lap Sim."), QStringLiteral("- [[KIN-REQ-001]] / [[UPR-REQ-001]] / [[STRG-REQ-001]] / [[BRK-REQ-001]] / [[TIR-REQ-001]]\n- Feature: [[VDY-FEAT-001]]")},
        {pAer, QStringLiteral("Aerodynamics (AER)"), QStringLiteral("AER"), QStringLiteral("Sofia Alvarez"), QStringLiteral("Multi-element CFRP front wing, rear wing + active DRS, Venturi undertray/diffuser, radiator sidepods, and 28M-cell STAR-CCM+ CFD."), QStringLiteral("- [[FWN-REQ-001]] / [[RWN-REQ-001]] / [[UND-REQ-001]] / [[SDP-REQ-001]] / [[CFD-REQ-001]]\n- Feature: [[AER-FEAT-001]]")},
        {pHr,  QStringLiteral("People & HR (HR)"), QStringLiteral("HR"), QStringLiteral("Olivia Grant"), QStringLiteral("Annual recruitment & 8-week technical trainee onboarding, ESO HV safety certification (EV.1.2), and 360-degree performance reviews."), QStringLiteral("- [[REC-REQ-001]] / [[ESO-REQ-001]] / [[ENG-REQ-001]]\n- Feature: [[HR-FEAT-001]]")},
        {pFin, QStringLiteral("Finance & Procurement (FIN)"), QStringLiteral("FIN"), QStringLiteral("Noah Kim"), QStringLiteral("$95,000 season budget & cash flow, official FSAE Cost Report & eBOM (<= $28k), and critical international HV imports."), QStringLiteral("- [[BDG-REQ-001]] / [[CST-REQ-001]] / [[IMP-REQ-001]]\n- Feature: [[FIN-FEAT-001]]")},
        {pMkt, QStringLiteral("Marketing & Business (MKT)"), QStringLiteral("MKT"), QStringLiteral("Rachel Torres"), QStringLiteral("$110k corporate sponsor acquisition, Business Plan Presentation (BPP), 250-guest Rollout event, and T.12 car livery."), QStringLiteral("- [[SPN-REQ-001]] / [[BPP-REQ-001]] / [[RLO-REQ-001]]\n- Feature: [[MKT-FEAT-001]]")}
    };
    for (const auto& sw : l2Wikis) {
        saveWiki(sw.path, QStringLiteral("index.md"), sw.title,
                 QStringLiteral("# %1 (`%2`)\n\n**Subsystem Lead:** %3\n\n## Purpose & Scope\n\n%4\n\n## Key Traceable Artifacts\n\n%5\n")
                     .arg(sw.title, sw.prefix, sw.lead, sw.scope, sw.links));
    }

    // 46 Detailed Level-3 Leaf Project Index Wiki Pages (Purpose & Scope + Tech Params Table + Clickable Artifacts + Interface Notes)
    for (const auto& lf : leaves) {
        const QString content = QStringLiteral(
            "# %1 (`%2`)\n\n"
            "**Project Owner:** %3  |  **Discipline:** `%4`  |  **Target Milestone:** `%5`  |  **Active Sprint:** `%6`\n\n"
            "## 1. Purpose & Engineering Scope\n\n"
            "%7\n\n"
            "## 2. Key Technical Parameters\n\n"
            "| Parameter | Target / Current Specification |\n"
            "| :--- | :--- |\n"
            "| %8 | %9 |\n"
            "| %10 | %11 |\n"
            "| %12 | %13 |\n\n"
            "## 3. Core Requirements & Execution Artifacts\n\n"
            "- Primary Requirement: [[%2-REQ-001]] — %14\n"
            "- Secondary Requirement: [[%2-REQ-002]] — %15\n"
            "- Supporting Requirement: [[%2-REQ-003]] — %16\n"
            "- Work Package Feature: [[%2-FEAT-001]]\n"
            "- Primary Implementation Task: [[%2-TASK-001]]\n"
            "- Verification / Follow-Up Task: [[%2-TASK-002]]\n\n"
            "## 4. Cross-Subsystem Interface Notes\n\n"
            "Upstream allocation derives from [[%17]]. Primary cross-subsystem engineering interface coordinates directly with [[%18]] "
            "to guarantee mechanical clearance, electrical pinout consistency, and schedule alignment prior to CDR (`FSAE-MS-004`).\n")
            .arg(lf.name, lf.prefix, lf.owner, lf.discipline, lf.milestoneId, lf.sprint, lf.summary)
            .arg(lf.param1Name, lf.param1Val, lf.param2Name, lf.param2Val, lf.param3Name, lf.param3Val)
            .arg(lf.r1Title, lf.r2Title, lf.r3Title, lf.parentReqId, lf.interfacePartnerReq);
        saveWiki(lf.path(), QStringLiteral("index.md"), lf.name + QStringLiteral(" — Engineering Overview"), content);
    }

    // =========================================================================
    // 6. Work Items (~215 Work Items across ALL 61 Projects, ALL types & 10 statuses,
    //    deep 4-level WBS, Redmine Gantt green/late/future/progress-line coverage)
    // =========================================================================
    auto saveWi = [&](const WorkInput& in) {
        WorkItem w;
        w.id = in.id; w.workItemType = in.type; w.parentId = in.parentId;
        w.summary = in.summary; w.phaseId = in.phaseId; w.milestoneId = in.milestoneId;
        w.discipline = in.discipline; w.subsystem = in.subsystem;
        w.status = in.status; w.priority = in.priority; w.severity = in.severity;
        w.sprint = in.sprint; w.storyPoints = in.points; w.wsjf = in.wsjf;
        w.owner = in.owner; w.creator = QStringLiteral("Alex Mercer");
        w.estimatedHours = in.estH; w.spentHours = in.spentH;
        w.remainingHours = qMax(0.0, in.estH - in.spentH);
        w.percentComplete = in.pct; w.startDate = in.startDate; w.dueDate = in.dueDate;
        w.description = in.desc;
        if (in.status == QLatin1String("Closed") || in.status == QLatin1String("Verified") || in.status == QLatin1String("Resolved")) {
            w.resolution = QStringLiteral("Fixed");
        }
        w.targetRelease = QStringLiteral("FSAE-EV-2027");
        w.pi = (in.sprint.startsWith(QLatin1String("Sprint-01")) || in.sprint.startsWith(QLatin1String("Sprint-02")))
            ? QStringLiteral("Cycle-1-Concept")
            : (in.sprint.startsWith(QLatin1String("Sprint-03")) || in.sprint.startsWith(QLatin1String("Sprint-04")))
                ? QStringLiteral("Cycle-2-Design")
                : (in.sprint.startsWith(QLatin1String("Sprint-05")) ? QStringLiteral("Cycle-3-Manufacturing") : QStringLiteral("Cycle-4-Validation"));
        w.createdAt = kTsEarly; w.updatedAt = kTsNow;
        if (in.type == QLatin1String("Defect") || in.type == QLatin1String("Bug")) {
            w.foundIn = QStringLiteral("FSAE-BLD-001");
            w.detectionPhase = QStringLiteral("Bench / HIL");
            w.reproducibility = QStringLiteral("Always (100%)");
            w.environment = QStringLiteral("FSAE-BLD-001 (Bench-EVT-v1) / FSAE-EV Lab");
            w.stepsToReproduce = QStringLiteral("Reproduced during 400V HV / 24V LV bench validation under nominal load.");
            w.rootCause = QStringLiteral("Root cause verified by engineering lead with corrective design action linked.");
        }
        if (in.type == QLatin1String("ChangeRequest") || in.type == QLatin1String("ECR")) {
            w.workItemType = QStringLiteral("ChangeRequest");
            w.affectedBaseline = QStringLiteral("FSAE-BL-002");
            if (in.id == QLatin1String("APP-ECR-001")) {
                w.changeOrderKind = QStringLiteral("ECR");
                w.changeClass = QStringLiteral("Class I - Major (Form/Fit/Function/Safety)");
                w.changeUrgency = QStringLiteral("Urgent (Next Build)");
                w.ccbDecision = QStringLiteral("Pending Review");
            } else if (in.id == QLatin1String("BRK-CR-001")) {
                w.changeOrderKind = QStringLiteral("ECO");
                w.changeClass = QStringLiteral("Cost Reduction");
                w.changeUrgency = QStringLiteral("Standard (Planned Release)");
                w.ccbDecision = QStringLiteral("Approved");
                w.ccbDecisionDate = QStringLiteral("2026-12-20");
            } else if (in.id == QLatin1String("CON-ECR-001")) {
                w.changeOrderKind = QStringLiteral("ECO");
                w.changeClass = QStringLiteral("Regulatory Compliance");
                w.changeUrgency = QStringLiteral("Urgent (Next Build)");
                w.ccbDecision = QStringLiteral("Approved with Conditions");
                w.ccbDecisionDate = QStringLiteral("2026-12-21");
            } else if (in.id == QLatin1String("RWN-CR-001")) {
                w.changeOrderKind = QStringLiteral("ECN");
                w.changeClass = QStringLiteral("Class II - Minor (Docs/Non-Functional)");
                w.changeUrgency = QStringLiteral("Standard (Planned Release)");
                w.ccbDecision = QStringLiteral("Approved");
                w.ccbDecisionDate = QStringLiteral("2026-12-22");
            }
        }
        must(ws.repo().saveWorkItem(in.proj, w), QStringLiteral("save workitem %1").arg(in.id));
    };

    // Level 0 (PortfolioEpic) + Level 1 (3 Epics) + Level 2 (11 Subsystem Features) = 15 parent WBS containers
    const QList<WorkInput> hierarchyItems = {
        {pRoot, QStringLiteral("FSAE-EPIC-001"), QStringLiteral("PortfolioEpic"), {}, QStringLiteral("FSAE-EV 2027 Season — Design, Manufacturing & Track Validation"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("System"), QStringLiteral("Chassis"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 55, {13, 13, 13, 8}, QStringLiteral("Alex Mercer"), 640, 340, 53, QStringLiteral("2026-10-19"), QStringLiteral("2027-02-28"), QStringLiteral("Master program epic covering all 61 projects across Electrical, Mechanical, and Administration.")},

        {pEle, QStringLiteral("ELE-EPIC-001"), QStringLiteral("Epic"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Electrical System — 400V HV, EV Safety, Controls, DAQ & Harness"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Electrical"), QStringLiteral("HV-Accumulator"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 34, {13, 13, 13, 5}, QStringLiteral("Ethan Cole"), 280, 152, 54, QStringLiteral("2026-10-22"), QStringLiteral("2027-02-20"), QStringLiteral("End-to-end electrical architecture and EV Tech Inspection readiness.")},
        {pMec, QStringLiteral("MEC-EPIC-001"), QStringLiteral("Epic"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Mechanical System — 4130 Chassis, Vehicle Dynamics & CFRP Aero"), QStringLiteral("phase-c"), QStringLiteral("VDY-MS-001"), QStringLiteral("Mechanical"), QStringLiteral("Chassis4130"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 34, {13, 8, 8, 5}, QStringLiteral("Hannah Brooks"), 240, 126, 52, QStringLiteral("2026-10-22"), QStringLiteral("2027-02-22"), QStringLiteral("Integrated chassis, suspension, brakes, steering, and aerodynamics delivery.")},
        {pAdm, QStringLiteral("ADM-EPIC-001"), QStringLiteral("Epic"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Administration — HR/ESO, Season Finance, Cost Report, Imports & BPP"), QStringLiteral("phase-c"), QStringLiteral("MKT-MS-001"), QStringLiteral("Management"), QStringLiteral("BudgetCashflow"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {8, 8, 5, 3}, QStringLiteral("Claire Hughes"), 140, 82, 58, QStringLiteral("2026-10-19"), QStringLiteral("2027-02-26"), QStringLiteral("Governance, ESO certification, procurement, sponsorship, and static events.")},

        {pHar, QStringLiteral("HAR-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("ELE-EPIC-001"), QStringLiteral("LV Wiring Harness — Electrobuild, ICD, Formboard & Continuity"), QStringLiteral("phase-c"), QStringLiteral("HAR-MS-001"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 13, {8, 8, 5, 3}, QStringLiteral("Nathan Brooks"), 72, 42, 58, QStringLiteral("2026-11-10"), QStringLiteral("2027-01-25"), QStringLiteral("Complete LV harness delivery across 4 leaf projects.")},
        {pDaq, QStringLiteral("DAQ-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("ELE-EPIC-001"), QStringLiteral("Data Acquisition — Telemetry, GPS/IMU, Logger, Strain, Pots & Dash"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {8, 5, 5, 5}, QStringLiteral("Maya Lin"), 92, 50, 54, QStringLiteral("2026-11-12"), QStringLiteral("2027-02-12"), QStringLiteral("Complete vehicle instrumentation suite across 6 leaf projects.")},
        {pCtr, QStringLiteral("CTR-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("ELE-EPIC-001"), QStringLiteral("Control & Embedded — STM32H7 VCU, Sensors, TV/TC/Regen & APPS/BSE"), QStringLiteral("phase-c"), QStringLiteral("CTR-MS-001"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {13, 8, 8, 5}, QStringLiteral("Owen Miller"), 88, 54, 61, QStringLiteral("2026-11-10"), QStringLiteral("2027-02-18"), QStringLiteral("Deterministic embedded control firmware across 4 leaf projects.")},
        {pSaf, QStringLiteral("SAF-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("ELE-EPIC-001"), QStringLiteral("Electrical Safety — BMS, SDC, IMD, BSPD, TSAL/RTDS & AIRs"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Safety"), QStringLiteral("BMS"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Blocker"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {13, 13, 13, 5}, QStringLiteral("Ethan Cole"), 104, 64, 62, QStringLiteral("2026-11-08"), QStringLiteral("2027-01-08"), QStringLiteral("All mandatory non-programmable EV safety chains across 6 leaf projects.")},
        {pTrv, QStringLiteral("TRV-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("ELE-EPIC-001"), QStringLiteral("Tractive System (HV) — 400V Accumulator, HV Harness & Motors/Cooling"), QStringLiteral("phase-c"), QStringLiteral("TRV-MS-001"), QStringLiteral("Electrical"), QStringLiteral("HV-Accumulator"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {13, 13, 13, 5}, QStringLiteral("Ryan Foster"), 110, 58, 53, QStringLiteral("2026-11-08"), QStringLiteral("2027-01-26"), QStringLiteral("Complete 400V tractive system across 3 leaf projects.")},
        {pStr, QStringLiteral("STR-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("MEC-EPIC-001"), QStringLiteral("Structures & Chassis — 4130 Spaceframe, IA/AIP, TIG Jig & Firewall"), QStringLiteral("phase-c"), QStringLiteral("STR-MS-001"), QStringLiteral("Structural"), QStringLiteral("Chassis4130"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {13, 13, 8, 5}, QStringLiteral("Daniel Carter"), 102, 66, 65, QStringLiteral("2026-11-05"), QStringLiteral("2027-01-15"), QStringLiteral("Primary chassis structure and crashworthiness across 4 leaf projects.")},
        {pVdy, QStringLiteral("VDY-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("MEC-EPIC-001"), QStringLiteral("Vehicle Dynamics — Kinematics, CNC Uprights, Steering, Brakes & Tires"), QStringLiteral("phase-c"), QStringLiteral("VDY-MS-001"), QStringLiteral("VehicleDynamics"), QStringLiteral("Suspension"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {8, 8, 8, 5}, QStringLiteral("Chloe Bennett"), 96, 48, 50, QStringLiteral("2026-10-20"), QStringLiteral("2027-02-08"), QStringLiteral("Complete suspension, corners, steering, and brakes across 5 leaf projects.")},
        {pAer, QStringLiteral("AER-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("MEC-EPIC-001"), QStringLiteral("Aerodynamics — Front Wing, Rear Wing/DRS, Undertray, Sidepods & CFD"), QStringLiteral("phase-c"), QStringLiteral("AER-MS-001"), QStringLiteral("Aerodynamics"), QStringLiteral("FrontWing"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 21, {8, 8, 5, 5}, QStringLiteral("Sofia Alvarez"), 104, 52, 50, QStringLiteral("2026-11-06"), QStringLiteral("2027-02-20"), QStringLiteral("Full CFRP aerodynamics package and track validation across 5 leaf projects.")},
        {pHr,  QStringLiteral("HR-FEAT-001"),  QStringLiteral("Feature"), QStringLiteral("ADM-EPIC-001"), QStringLiteral("People & HR — Recruitment, ESO HV Certification & 360 Reviews"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("HR"), QStringLiteral("PeopleESO"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 13, {8, 5, 8, 3}, QStringLiteral("Olivia Grant"), 48, 32, 67, QStringLiteral("2026-10-20"), QStringLiteral("2027-02-20"), QStringLiteral("Team capability, ESO readiness, and leadership succession across 3 leaf projects.")},
        {pFin, QStringLiteral("FIN-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("ADM-EPIC-001"), QStringLiteral("Finance & Procurement — Season Budget, Cost Report & HV Imports"), QStringLiteral("phase-c"), QStringLiteral("FIN-MS-002"), QStringLiteral("Finance"), QStringLiteral("BudgetCashflow"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 13, {13, 8, 8, 3}, QStringLiteral("Noah Kim"), 62, 36, 58, QStringLiteral("2026-10-20"), QStringLiteral("2027-02-22"), QStringLiteral("Budget solvency, FSAE eBOM accuracy, and customs clearance across 3 leaf projects.")},
        {pMkt, QStringLiteral("MKT-FEAT-001"), QStringLiteral("Feature"), QStringLiteral("ADM-EPIC-001"), QStringLiteral("Marketing & Business — Sponsorships, BPP & 2027 Rollout/Livery"), QStringLiteral("phase-c"), QStringLiteral("MKT-MS-001"), QStringLiteral("Marketing"), QStringLiteral("Sponsorships"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 13, {8, 5, 5, 3}, QStringLiteral("Rachel Torres"), 56, 28, 50, QStringLiteral("2026-10-25"), QStringLiteral("2027-02-26"), QStringLiteral("Corporate partnerships, Top-3 BPP defense, and unveiling event across 3 leaf projects.")}
    };
    for (const auto& wi : hierarchyItems) saveWi(wi);

    // Every one of the 46 Leaf Projects gets a Feature + 2 Tasks/Stories (46 * 3 = 138 Work Items!)
    for (const auto& lf : leaves) {
        const QString lp = lf.path();
        const QString featId = lf.prefix + QStringLiteral("-FEAT-001");
        const QString t1Id   = lf.prefix + QStringLiteral("-TASK-001");
        const QString t2Id   = lf.prefix + QStringLiteral("-TASK-002");
        const int avgPct = (lf.w1Pct + lf.w2Pct) / 2;
        const QString featStatus = (avgPct == 100) ? QStringLiteral("Verified")
            : (lf.w1Status == QLatin1String("Blocked") ? QStringLiteral("Blocked")
            : (avgPct > 0 ? QStringLiteral("InProgress") : QStringLiteral("Ready")));
        const QString phase = (lf.sprint.startsWith(QLatin1String("Sprint-01")) || lf.sprint.startsWith(QLatin1String("Sprint-02")))
            ? QStringLiteral("phase-a")
            : (lf.sprint.startsWith(QLatin1String("Sprint-03")) ? QStringLiteral("phase-b")
            : (lf.sprint.startsWith(QLatin1String("Sprint-04")) ? QStringLiteral("phase-c") : QStringLiteral("phase-d")));
        const QString prio = (lf.safety == QLatin1String("ASIL-D") || lf.safety == QLatin1String("SIL-3"))
            ? QStringLiteral("P1-Critical") : QStringLiteral("P2-High");

        saveWi({lp, featId, QStringLiteral("Story"), lf.parentWorkId, lf.name + QStringLiteral(" — End-to-End Delivery"),
                phase, lf.milestoneId, lf.discipline, lf.subsystem, featStatus, prio, QStringLiteral("Major"),
                lf.sprint, 8, {8, 8, 5, 3}, lf.owner, 28.0, 28.0 * avgPct / 100.0, avgPct,
                lf.w1Start, lf.w2Due, lf.summary});
        saveWi({lp, t1Id, QStringLiteral("Task"), featId, lf.w1Summary,
                phase, lf.milestoneId, lf.discipline, lf.subsystem, lf.w1Status, prio, QStringLiteral("Major"),
                lf.sprint, 5, {8, 8, 5, 2}, lf.owner, 16.0, 16.0 * lf.w1Pct / 100.0, lf.w1Pct,
                lf.w1Start, lf.w1Due, lf.r1Stmt});
        saveWi({lp, t2Id, QStringLiteral("Task"), featId, lf.w2Summary,
                phase, lf.milestoneId, lf.discipline, lf.subsystem, lf.w2Status, QStringLiteral("P2-High"), QStringLiteral("Minor"),
                lf.sprint, 3, {5, 5, 3, 2}, lf.owner, 12.0, 12.0 * lf.w2Pct / 100.0, lf.w2Pct,
                lf.w2Start, lf.w2Due, lf.r2Stmt});
    }

    // Dedicated Cross-Cutting Tasks, Open Blocker Defects, Bugs, ECRs, ChangeRequests & Deferred items (55 more => ~208 total!)
    const QString pAcc = pTrv + QStringLiteral("/subprojects/hv_accumulator");
    const QString pHvh = pTrv + QStringLiteral("/subprojects/hv_harness");
    const QString pMot = pTrv + QStringLiteral("/subprojects/motors_inverters");
    const QString pBms = pSaf + QStringLiteral("/subprojects/bms");
    const QString pBspd = pSaf + QStringLiteral("/subprojects/bspd");
    const QString pPrc = pSaf + QStringLiteral("/subprojects/precharge_discharge");
    const QString pApp = pCtr + QStringLiteral("/subprojects/apps_bse");
    const QString pEcu = pCtr + QStringLiteral("/subprojects/main_vcu");
    const QString pFwl = pStr + QStringLiteral("/subprojects/firewall_mounts");
    const QString pJig = pStr + QStringLiteral("/subprojects/tig_welding_jig");
    const QString pBrk = pVdy + QStringLiteral("/subprojects/brakes_system");
    const QString pUpr = pVdy + QStringLiteral("/subprojects/uprights_hubs");
    const QString pFwn = pAer + QStringLiteral("/subprojects/front_wing");
    const QString pRwn = pAer + QStringLiteral("/subprojects/rear_wing_drs");
    const QString pSdp = pAer + QStringLiteral("/subprojects/sidepods_cooling");
    const QString pImp = pFin + QStringLiteral("/subprojects/critical_imports");
    const QString pAsm = pHar + QStringLiteral("/subprojects/crimping_assembly");
    const QString pLog = pDaq + QStringLiteral("/subprojects/datalogger");
    const QString pTel = pDaq + QStringLiteral("/subprojects/telemetry");

    const QList<WorkInput> specialItems = {
        // Open BLOCKER & Critical Defects/Bugs
        {pSdc, QStringLiteral("SDC-DEF-001"), QStringLiteral("Defect"), QStringLiteral("SDC-FEAT-001"), QStringLiteral("AIR Opening Latency 22.4 ms (> 15 ms Spec) Due to Flyback Diode"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Safety"), QStringLiteral("HV-Accumulator"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Blocker"), QStringLiteral("Sprint-04-CDR-Freeze"), 5, {13, 13, 13, 1}, QStringLiteral("Ethan Cole"), 10, 4, 40, QStringLiteral("2026-12-19"), QStringLiteral("2026-12-27"), QStringLiteral("BLOCKER: Replace 1N4007 freewheeling diode across AIR coils with 36V bidirectional TVS clamp to drop opening latency below 10 ms.")},
        {pAcc, QStringLiteral("ACC-BUG-001"), QStringLiteral("Bug"), QStringLiteral("ACC-FEAT-001"), QStringLiteral("Segment 3 Inter-Cell Copper Busbar Reaches 78.4 C Under 140 A"), QStringLiteral("phase-c"), QStringLiteral("TRV-MS-001"), QStringLiteral("Thermal"), QStringLiteral("HV-Accumulator"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Blocker"), QStringLiteral("Sprint-04-CDR-Freeze"), 5, {13, 13, 13, 2}, QStringLiteral("Ryan Foster"), 14, 5, 36, QStringLiteral("2026-12-18"), QStringLiteral("2026-12-28"), QStringLiteral("BLOCKER: Increase copper busbar thickness from 1.0 mm to 2.0 mm tin-plated C11000 and re-qualify laser weld resistance.")},
        {pFwl, QStringLiteral("FWL-DEF-001"), QStringLiteral("Defect"), QStringLiteral("FWL-FEAT-001"), QStringLiteral("6 mm Mechanical Interference Between Firewall Flange & Radlok HVIL"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Structural"), QStringLiteral("Firewall"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {8, 13, 8, 1}, QStringLiteral("Daniel Carter"), 6, 3, 50, QStringLiteral("2026-12-21"), QStringLiteral("2026-12-29"), QStringLiteral("Re-cut firewall pass-through window with fire-retardant UL94-V0 EPDM grommet.")},
        {pBspd, QStringLiteral("BSPD-BUG-001"), QStringLiteral("Bug"), QStringLiteral("BSPD-FEAT-001"), QStringLiteral("Analog BSPD RC Timer Trips at 512 ms (+12 ms Over 500 ms EV.4.8 Limit)"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Safety"), QStringLiteral("LV-Electronics"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {13, 8, 8, 1}, QStringLiteral("Ethan Cole"), 5, 3, 60, QStringLiteral("2026-12-20"), QStringLiteral("2026-12-28"), QStringLiteral("Swap electrolytic timing cap for 1% NP0/C0G and trim trip threshold to 430 ms nominal.")},
        {pTel, QStringLiteral("TEL-DEF-001"), QStringLiteral("Defect"), QStringLiteral("TEL-FEAT-001"), QStringLiteral("915 MHz RF Packet Loss Reaches 1.4% Behind Carbon Roll Hoop"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Ready"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {5, 5, 3, 1}, QStringLiteral("Maya Lin"), 4, 1, 25, QStringLiteral("2026-12-22"), QStringLiteral("2027-01-02"), QStringLiteral("Elevate antenna mast 120 mm above CFRP bodywork using fiberglass standoff and 5 dBi dipole.")},
        {pFwn, QStringLiteral("FWN-DEF-001"), QStringLiteral("Defect"), QStringLiteral("FWN-FEAT-001"), QStringLiteral("Front Wing Tip Deflection 9.4 mm @ 200 N (Tight 0.6 mm Margin)"), QStringLiteral("phase-c"), QStringLiteral("AER-MS-001"), QStringLiteral("Structural"), QStringLiteral("FrontWing"), QStringLiteral("Triaged"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-05-Manufacturing"), 3, {5, 5, 5, 2}, QStringLiteral("Sofia Alvarez"), 6, 0, 0, QStringLiteral("2027-01-06"), QStringLiteral("2027-01-14"), QStringLiteral("Add 1 ply 300 gsm unidirectional carbon spar cap to reduce tip deflection below 6.0 mm.")},
        {pBms, QStringLiteral("BMS-DEF-001"), QStringLiteral("Defect"), QStringLiteral("BMS-FEAT-001"), QStringLiteral("isoSPI Common-Mode Spike During 20 kHz Inverter Switching Bench Test"), QStringLiteral("phase-b"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Electrical"), QStringLiteral("BMS"), QStringLiteral("Closed"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-03-PDR-Freeze"), 5, {13, 8, 13, 2}, QStringLiteral("Ethan Cole"), 8, 8, 100, QStringLiteral("2026-11-28"), QStringLiteral("2026-12-09"), QStringLiteral("Resolved by adding Wurth common-mode chokes on all 6 LTC6813 isoSPI ports.")},

        // Engineering Change Requests (ECR & ChangeRequest)
        {pApp, QStringLiteral("APP-ECR-001"), QStringLiteral("ECR"), QStringLiteral("APP-FEAT-001"), QStringLiteral("ECR-008: Add Hardware RC Low-Pass Filter on APPS1/APPS2 Channels"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Ready"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {8, 8, 8, 2}, QStringLiteral("Owen Miller"), 6, 1, 15, QStringLiteral("2026-12-20"), QStringLiteral("2027-01-02"), QStringLiteral("Suppresses high-frequency SiC inverter EMI on analog pedal sensor lines.")},
        {pBrk, QStringLiteral("BRK-CR-001"), QStringLiteral("ChangeRequest"), QStringLiteral("BRK-FEAT-001"), QStringLiteral("CR-011: Reduce Rear Floating Brake Rotor Thickness 4.0 mm -> 3.5 mm"), QStringLiteral("phase-c"), QStringLiteral("VDY-MS-001"), QStringLiteral("Mechanical"), QStringLiteral("Brakes"), QStringLiteral("InReview"), QStringLiteral("P3-Medium"), QStringLiteral("Minor"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {5, 3, 3, 1}, QStringLiteral("Chloe Bennett"), 6, 4, 65, QStringLiteral("2026-12-16"), QStringLiteral("2026-12-30"), QStringLiteral("Saves 380 g unsprung rotational mass with regen thermal margin verified.")},
        {pCon, QStringLiteral("CON-ECR-001"), QStringLiteral("ECR"), QStringLiteral("CON-FEAT-001"), QStringLiteral("ECR-014: Upgrade External LV Connectors from IP67 to IP68 with CPA Locks"), QStringLiteral("phase-c"), QStringLiteral("HAR-MS-001"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("InReview"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {8, 5, 8, 2}, QStringLiteral("Nathan Brooks"), 5, 3, 60, QStringLiteral("2026-12-19"), QStringLiteral("2026-12-30"), QStringLiteral("Ensures zero moisture ingress during FSAE Rain Test.")},
        {pRwn, QStringLiteral("RWN-CR-001"), QStringLiteral("ChangeRequest"), QStringLiteral("RWN-FEAT-001"), QStringLiteral("CR-019: Increase DRS Flap Chord Opening Angle +4 deg (-24% Drag Target)"), QStringLiteral("phase-c"), QStringLiteral("AER-MS-001"), QStringLiteral("Aerodynamics"), QStringLiteral("RearWingDRS"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {5, 5, 3, 2}, QStringLiteral("Sofia Alvarez"), 8, 5, 62, QStringLiteral("2026-12-18"), QStringLiteral("2027-01-03"), QStringLiteral("Tightens straight-line drag target from -22% to -24% with 150 ms spring closure.")},

        // Cross-cutting Root, Level-1 & Level-2 Governance/Integration Tasks (covering Closed, Verified, Resolved, Deferred, New, Ready, InProgress)
        {pRoot, QStringLiteral("FSAE-TASK-001"), QStringLiteral("Task"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Complete 2027 FSAE Electric Rules Audit & Gate 1 Freeze"), QStringLiteral("phase-pre-a"), QStringLiteral("FSAE-MS-001"), QStringLiteral("System"), QStringLiteral("HV-Accumulator"), QStringLiteral("Closed"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-01-Concept-Rules"), 5, {8, 8, 5, 2}, QStringLiteral("Alex Mercer"), 16, 16, 100, QStringLiteral("2026-10-20"), QStringLiteral("2026-11-05"), QStringLiteral("Full T & EV rules review completed and frozen in FSAE-BL-001.")},
        {pRoot, QStringLiteral("FSAE-TASK-002"), QStringLiteral("Task"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Submit Preliminary ESF & SES Packages (Gate 3 PDR)"), QStringLiteral("phase-b"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Safety"), QStringLiteral("HV-Accumulator"), QStringLiteral("Verified"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-03-PDR-Freeze"), 8, {13, 8, 8, 3}, QStringLiteral("Alex Mercer"), 24, 24, 100, QStringLiteral("2026-11-23"), QStringLiteral("2026-12-10"), QStringLiteral("Cross-subsystem ESF and SES alignment verified prior to PDR.")},
        {pRoot, QStringLiteral("FSAE-TASK-003"), QStringLiteral("Task"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Full-Vehicle Final Integration & Mock EV/Mechanical Tech Inspection"), QStringLiteral("phase-d"), QStringLiteral("FSAE-MS-005"), QStringLiteral("System"), QStringLiteral("Powertrain"), QStringLiteral("Ready"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-06-Track-Testing"), 13, {13, 13, 8, 5}, QStringLiteral("Alex Mercer"), 40, 0, 0, QStringLiteral("2027-02-01"), QStringLiteral("2027-02-14"), QStringLiteral("Integrate accumulator, chassis, harnesses, and aero for First Drive.")},
        {pRoot, QStringLiteral("FSAE-TASK-004"), QStringLiteral("Task"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Evaluate Satellite Telemetry Backup Module for Endurance (Deferred)"), QStringLiteral("phase-e"), {}, QStringLiteral("System"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Deferred"), QStringLiteral("P4-Low"), QStringLiteral("Trivial"), QStringLiteral("Sprint-06-Track-Testing"), 2, {1, 1, 1, 3}, QStringLiteral("Maya Lin"), 8, 0, 0, QStringLiteral("2027-02-16"), QStringLiteral("2027-02-24"), QStringLiteral("Deferred to 2028 season to focus on RF/4G link reliability.")},
        {pEle, QStringLiteral("ELE-TASK-001"), QStringLiteral("Task"), QStringLiteral("ELE-EPIC-001"), QStringLiteral("Publish Master CAN-FD DBC 2.0 File Across VCU, BMS, Inverter & DAQ"), QStringLiteral("phase-b"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Closed"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-02-Architecture-SRR"), 5, {8, 5, 5, 2}, QStringLiteral("Ethan Cole"), 14, 14, 100, QStringLiteral("2026-11-05"), QStringLiteral("2026-11-20"), QStringLiteral("Single source-of-truth .dbc matrix committed to Git.")},
        {pEle, QStringLiteral("ELE-TASK-002"), QStringLiteral("Task"), QStringLiteral("ELE-EPIC-001"), QStringLiteral("Assemble & Discharge-Test 24V 8S LiFePO4 LV Battery Pack"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("Resolved"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 5, {5, 5, 5, 2}, QStringLiteral("Ethan Cole"), 12, 12, 100, QStringLiteral("2026-12-08"), QStringLiteral("2026-12-20"), QStringLiteral("Sustained 52 min continuous LV bench load (>= 45 min spec).")},
        {pMec, QStringLiteral("MEC-TASK-001"), QStringLiteral("Task"), QStringLiteral("MEC-EPIC-001"), QStringLiteral("Run Master CAD Clash Check, Ground Clearance & 46/54 CG Audit"), QStringLiteral("phase-b"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Mechanical"), QStringLiteral("Chassis4130"), QStringLiteral("Closed"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-03-PDR-Freeze"), 8, {8, 8, 5, 3}, QStringLiteral("Hannah Brooks"), 20, 20, 100, QStringLiteral("2026-11-23"), QStringLiteral("2026-12-08"), QStringLiteral("Verified 35 mm minimum clearance and 46.1/53.9 weight balance.")},
        {pMec, QStringLiteral("MEC-TASK-002"), QStringLiteral("Task"), QStringLiteral("MEC-EPIC-001"), QStringLiteral("Time-Trial Two-Person HV Accumulator Extraction Drill (<= 10 min)"), QStringLiteral("phase-d"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Mechanical"), QStringLiteral("Chassis4130"), QStringLiteral("New"), QStringLiteral("P3-Medium"), QStringLiteral("Minor"), QStringLiteral("Sprint-06-Track-Testing"), 3, {3, 3, 2, 2}, QStringLiteral("Hannah Brooks"), 6, 0, 0, QStringLiteral("2027-02-06"), QStringLiteral("2027-02-12"), QStringLiteral("Verify quick-release accumulator tray extraction time.")},
        {pAdm, QStringLiteral("ADM-TASK-001"), QStringLiteral("Task"), QStringLiteral("ADM-EPIC-001"), QStringLiteral("Conduct Weekly Critical Path Review & FSAE Submission Tracker"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Management"), QStringLiteral("BudgetCashflow"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {5, 8, 5, 1}, QStringLiteral("Claire Hughes"), 12, 8, 67, QStringLiteral("2026-12-01"), QStringLiteral("2027-01-04"), QStringLiteral("Tracks chassis weld recovery and customs clearance actions.")},
        {pSaf, QStringLiteral("SAF-TASK-001"), QStringLiteral("Task"), QStringLiteral("SAF-FEAT-001"), QStringLiteral("Finalize Official Electrical System Form (ESF) & Bench Photo Evidence"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Safety"), QStringLiteral("BMS"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 5, {8, 8, 8, 2}, QStringLiteral("Ethan Cole"), 14, 9, 64, QStringLiteral("2026-12-14"), QStringLiteral("2027-01-03"), QStringLiteral("Complete ESF upload pack with datasheets and bench test photos.")},
        {pImp, QStringLiteral("IMP-TASK-003"), QStringLiteral("Task"), QStringLiteral("IMP-FEAT-001"), QStringLiteral("Expedite Customs Broker Release for Amphenol HVP800 Connector Lot #3"), QStringLiteral("phase-c"), QStringLiteral("FIN-MS-001"), QStringLiteral("Procurement"), QStringLiteral("CriticalImport"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {13, 13, 8, 1}, QStringLiteral("Noah Kim"), 8, 4, 50, QStringLiteral("2026-12-16"), QStringLiteral("2026-12-23"), QStringLiteral("OVERDUE: Submitting corrected HTS commercial invoice to clear yellow-channel hold.")},
        {pPrc, QStringLiteral("PRC-TASK-003"), QStringLiteral("Task"), QStringLiteral("PRC-FEAT-001"), QStringLiteral("Qualify AIR Aux-Contact Weld Detection Logic with TSAL Hardware"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Safety"), QStringLiteral("HV-Accumulator"), QStringLiteral("Ready"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {8, 8, 8, 2}, QStringLiteral("Ethan Cole"), 6, 0, 0, QStringLiteral("2026-12-27"), QStringLiteral("2027-01-02"), QStringLiteral("Verify TSAL locks out green state if either AIR auxiliary contact reads welded.")},
        {pJig, QStringLiteral("JIG-TASK-003"), QStringLiteral("Task"), QStringLiteral("JIG-FEAT-001"), QStringLiteral("Laser-Scan Completed 4130 Frame Against Master CAD (+/- 0.5 mm)"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("Chassis4130"), QStringLiteral("New"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-05-Manufacturing"), 3, {8, 5, 5, 2}, QStringLiteral("Daniel Carter"), 8, 0, 0, QStringLiteral("2027-01-06"), QStringLiteral("2027-01-10"), QStringLiteral("3D Faro-arm scan of all 32 suspension and accumulator brackets.")},
        {pUpr, QStringLiteral("UPR-TASK-003"), QStringLiteral("Task"), QStringLiteral("UPR-FEAT-001"), QStringLiteral("Heat-Treat & Spline-Grind 4340 Rear Half-Shafts (480 N*m Proof)"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("Uprights"), QStringLiteral("Ready"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-05-Manufacturing"), 5, {8, 5, 5, 2}, QStringLiteral("Chloe Bennett"), 12, 0, 0, QStringLiteral("2027-01-05"), QStringLiteral("2027-01-18"), QStringLiteral("Through-harden to 42 HRC and verify CV tripod spline fit.")},
        {pSdp, QStringLiteral("SDP-TASK-003"), QStringLiteral("Task"), QStringLiteral("SDP-FEAT-001"), QStringLiteral("Install Quarter-Turn Quick-Release Sidepod Dzus Fasteners"), QStringLiteral("phase-d"), QStringLiteral("AER-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("SidepodsCooling"), QStringLiteral("New"), QStringLiteral("P3-Medium"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 2, {3, 3, 2, 1}, QStringLiteral("Sofia Alvarez"), 6, 0, 0, QStringLiteral("2027-01-20"), QStringLiteral("2027-01-26"), QStringLiteral("Enables <= 2 min sidepod removal during EV Tech Inspection.")},
        {pAsm, QStringLiteral("ASM-TASK-003"), QStringLiteral("Task"), QStringLiteral("ASM-FEAT-001"), QStringLiteral("Print & Apply Brady Oil-Resistant Heat-Shrink Labels on All 24 Plugs"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("LV-Electronics"), QStringLiteral("New"), QStringLiteral("P3-Medium"), QStringLiteral("Trivial"), QStringLiteral("Sprint-05-Manufacturing"), 2, {3, 2, 2, 1}, QStringLiteral("Nathan Brooks"), 6, 0, 0, QStringLiteral("2027-01-18"), QStringLiteral("2027-01-23"), QStringLiteral("100% net-ID traceability matching docs/connector_pinout_icd.csv.")},
        {pLog, QStringLiteral("LOG-TASK-003"), QStringLiteral("Task"), QStringLiteral("LOG-FEAT-001"), QStringLiteral("Configure Automated 5 GHz Wi-Fi Paddock MDF4 Session Sync"), QStringLiteral("phase-d"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Software"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Triaged"), QStringLiteral("P3-Medium"), QStringLiteral("Trivial"), QStringLiteral("Sprint-06-Track-Testing"), 3, {3, 3, 2, 2}, QStringLiteral("Maya Lin"), 8, 0, 0, QStringLiteral("2027-02-02"), QStringLiteral("2027-02-10"), QStringLiteral("Automatic paddock upload into team Grafana/MATLAB database.")},
        {pEcu, QStringLiteral("ECU-TASK-003"), QStringLiteral("Task"), QStringLiteral("ECU-FEAT-001"), QStringLiteral("Machine IP65 Anodized Billet Aluminum VCU Enclosure"), QStringLiteral("phase-d"), QStringLiteral("CTR-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Resolved"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {5, 5, 3, 2}, QStringLiteral("Owen Miller"), 8, 8, 100, QStringLiteral("2026-12-06"), QStringLiteral("2026-12-18"), QStringLiteral("Hard-anodized enclosure with EPDM O-ring groove delivered.")},
        {pHvh, QStringLiteral("HVH-TASK-003"), QStringLiteral("Task"), QStringLiteral("HVH-FEAT-001"), QStringLiteral("Install Orange Corrugated Conduit & Clamp HV Runs >= 100 mm from LV"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Safety"), QStringLiteral("Powertrain"), QStringLiteral("Ready"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-05-Manufacturing"), 3, {8, 8, 8, 2}, QStringLiteral("Ryan Foster"), 8, 0, 0, QStringLiteral("2027-01-14"), QStringLiteral("2027-01-22"), QStringLiteral("Prevents inverter EMI coupling onto CAN-FD LV harness.")},
        {pMot, QStringLiteral("MOT-TASK-003"), QStringLiteral("Task"), QStringLiteral("MOT-FEAT-001"), QStringLiteral("Verify 80 kW Software/Hardware Power Cap on Energy Meter Bench"), QStringLiteral("phase-d"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Safety"), QStringLiteral("Powertrain"), QStringLiteral("New"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-05-Manufacturing"), 5, {13, 8, 8, 2}, QStringLiteral("Ryan Foster"), 10, 0, 0, QStringLiteral("2027-01-20"), QStringLiteral("2027-01-28"), QStringLiteral("Confirms zero EV.2.2 >80 kW penalty trips on official FSAE Energy Meter.")}
    };
    for (const auto& wi : specialItems) saveWi(wi);

    // Additional targeted subsystem Work Items across remaining leaf projects (24 items -> 212+ total WorkItems!)
    const QList<WorkInput> moreWorkItems = {
        {pHar + QStringLiteral("/subprojects/electrobuild"), QStringLiteral("ELB-TASK-003"), QStringLiteral("Task"), QStringLiteral("ELB-FEAT-001"), QStringLiteral("Validate Fuse Selectivity Curves Across All 18 PDM Branches"), QStringLiteral("phase-c"), QStringLiteral("HAR-MS-001"), QStringLiteral("Electrical"), QStringLiteral("LV-Electronics"), QStringLiteral("Verified"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-03-PDR-Freeze"), 3, {5, 5, 5, 2}, QStringLiteral("Nathan Brooks"), 8, 8, 100, QStringLiteral("2026-12-01"), QStringLiteral("2026-12-09"), QStringLiteral("Verified trip curves prevent upstream 24V main fuse nuisance trips.")},
        {pFrb, QStringLiteral("FRB-TASK-003"), QStringLiteral("Task"), QStringLiteral("FRB-FEAT-001"), QStringLiteral("Add Hinged Plywood Storage Frame & Quick-Lock Latches to Formboard"), QStringLiteral("phase-c"), QStringLiteral("HAR-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("LV-Electronics"), QStringLiteral("Ready"), QStringLiteral("P3-Medium"), QStringLiteral("Trivial"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {3, 3, 2, 1}, QStringLiteral("Nathan Brooks"), 6, 0, 0, QStringLiteral("2026-12-28"), QStringLiteral("2027-01-03"), QStringLiteral("Folds formboard cleanly into 2.5 x 1.2 m wall rack.")},
        {pDaq + QStringLiteral("/subprojects/strain_gauges"), QStringLiteral("STG-TASK-003"), QStringLiteral("Task"), QStringLiteral("STG-FEAT-001"), QStringLiteral("Design 8-Channel 24-Bit Wheatstone Amplifier PCB (ADS1256)"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Electrical"), QStringLiteral("Suspension"), QStringLiteral("InReview"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-04-CDR-Freeze"), 5, {5, 5, 3, 2}, QStringLiteral("Maya Lin"), 14, 11, 80, QStringLiteral("2026-12-08"), QStringLiteral("2026-12-29"), QStringLiteral("500 Hz CAN-FD bridge conditioner board ready for fab.")},
        {pDaq + QStringLiteral("/subprojects/susp_travel"), QStringLiteral("SUS-TASK-003"), QStringLiteral("Task"), QStringLiteral("SUS-FEAT-001"), QStringLiteral("Verify Spherical Rod-End Clearance Across Full +/- 30 mm Travel"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Mechanical"), QStringLiteral("Suspension"), QStringLiteral("New"), QStringLiteral("P3-Medium"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 2, {3, 3, 2, 1}, QStringLiteral("Maya Lin"), 6, 0, 0, QStringLiteral("2027-01-22"), QStringLiteral("2027-01-27"), QStringLiteral("Zero shaft side-loading through full jounce and rebound.")},
        {pDaq + QStringLiteral("/subprojects/steering_dash"), QStringLiteral("DSP-TASK-003"), QStringLiteral("Task"), QStringLiteral("DSP-FEAT-001"), QStringLiteral("Bench-Test Direct-Sunlight Readability & BMS/IMD High-Intensity LEDs"), QStringLiteral("phase-d"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Firmware"), QStringLiteral("Ergonomics"), QStringLiteral("New"), QStringLiteral("P3-Medium"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 2, {3, 3, 2, 1}, QStringLiteral("Maya Lin"), 4, 0, 0, QStringLiteral("2027-01-18"), QStringLiteral("2027-01-24"), QStringLiteral("Verify >= 800 nits contrast ratio outdoors.")},
        {pCtr + QStringLiteral("/subprojects/wheel_steering_sensors"), QStringLiteral("WSS-TASK-003"), QStringLiteral("Task"), QStringLiteral("WSS-FEAT-001"), QStringLiteral("Laser-Cut 4x 24-Tooth 4140 Wheel Speed Tone Rings & Calibrate Air Gap"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("Suspension"), QStringLiteral("Ready"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 3, {5, 5, 3, 2}, QStringLiteral("Owen Miller"), 8, 0, 0, QStringLiteral("2027-01-08"), QStringLiteral("2027-01-16"), QStringLiteral("Set 1.0 +/- 0.2 mm sensor air gap on all 4 hubs.")},
        {pCtr + QStringLiteral("/subprojects/control_loop"), QStringLiteral("VCL-TASK-003"), QStringLiteral("Task"), QStringLiteral("VCL-FEAT-001"), QStringLiteral("Validate 79.5 kW Closed-Loop Energy Meter Power Limiter in HIL"), QStringLiteral("phase-c"), QStringLiteral("CTR-MS-001"), QStringLiteral("Software"), QStringLiteral("Powertrain"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 5, {8, 8, 8, 2}, QStringLiteral("Owen Miller"), 12, 6, 50, QStringLiteral("2026-12-16"), QStringLiteral("2027-01-04"), QStringLiteral("Guarantees zero EV.2.2 >80 kW power violation penalties.")},
        {pBms, QStringLiteral("BMS-TASK-003"), QStringLiteral("Task"), QStringLiteral("BMS-FEAT-001"), QStringLiteral("Thermal-Cycle 6x LTC6813 Slave PCBs (-10 C to +65 C Burn-In)"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Electrical"), QStringLiteral("BMS"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {8, 8, 8, 2}, QStringLiteral("Ethan Cole"), 10, 6, 60, QStringLiteral("2026-12-16"), QStringLiteral("2026-12-29"), QStringLiteral("12-hour burn-in verifying zero isoSPI CRC errors.")},
        {pSaf + QStringLiteral("/subprojects/imd_latch"), QStringLiteral("IMD-TASK-003"), QStringLiteral("Task"), QStringLiteral("IMD-FEAT-001"), QStringLiteral("Verify Opto-Isolated IMD PWM Diagnostics Feed to VCU/DAQ"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Electrical"), QStringLiteral("BMS"), QStringLiteral("Verified"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-03-PDR-Freeze"), 2, {5, 5, 5, 1}, QStringLiteral("Ethan Cole"), 6, 6, 100, QStringLiteral("2026-12-01"), QStringLiteral("2026-12-08"), QStringLiteral("Live MegOhm trend confirmed accurate within +/- 5%.")},
        {pSaf + QStringLiteral("/subprojects/tsal_rtds"), QStringLiteral("TSAL-TASK-003"), QStringLiteral("Task"), QStringLiteral("TSAL-FEAT-001"), QStringLiteral("360-Degree Roll-Hoop Visibility & IP65 Spray Verification of TSAL"), QStringLiteral("phase-d"), QStringLiteral("FSAE-MS-005"), QStringLiteral("Safety"), QStringLiteral("LV-Electronics"), QStringLiteral("Ready"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 2, {5, 5, 5, 1}, QStringLiteral("Ethan Cole"), 4, 0, 0, QStringLiteral("2027-01-24"), QStringLiteral("2027-01-30"), QStringLiteral("Confirm EV.4.10 bright-sunlight visibility at 3 m.")},
        {pAcc, QStringLiteral("ACC-TASK-003"), QStringLiteral("Task"), QStringLiteral("ACC-FEAT-001"), QStringLiteral("Perform Ultrasonic Spot/Laser Weld Peel Tests on 2.0 mm Copper Busbars"), QStringLiteral("phase-c"), QStringLiteral("TRV-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("HV-Accumulator"), QStringLiteral("InProgress"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 5, {13, 13, 13, 2}, QStringLiteral("Ryan Foster"), 12, 4, 33, QStringLiteral("2026-12-20"), QStringLiteral("2026-12-30"), QStringLiteral("Corrective verification closing ACC-BUG-001.")},
        {pChs, QStringLiteral("CHS-TASK-003"), QStringLiteral("Task"), QStringLiteral("CHS-FEAT-001"), QStringLiteral("Verify 95th-Percentile Percy Template Clearance & 6-Point Belt Tabs"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Safety"), QStringLiteral("Chassis4130"), QStringLiteral("New"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-05-Manufacturing"), 3, {8, 8, 8, 2}, QStringLiteral("Daniel Carter"), 6, 0, 0, QStringLiteral("2027-01-14"), QStringLiteral("2027-01-20"), QStringLiteral("Physical template check after frame powder coating.")},
        {pStr + QStringLiteral("/subprojects/impact_attenuator"), QStringLiteral("IAT-TASK-003"), QStringLiteral("Task"), QStringLiteral("IAT-FEAT-001"), QStringLiteral("Bond Competition Honeycomb IA to 4130 AIP Using 3M DP420 & 4 Shear Pins"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("ImpactAttenuator"), QStringLiteral("Ready"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-05-Manufacturing"), 3, {8, 5, 8, 2}, QStringLiteral("Daniel Carter"), 6, 0, 0, QStringLiteral("2027-01-16"), QStringLiteral("2027-01-22"), QStringLiteral("Production IA assembly matching qualified Drop Test coupon.")},
        {pKin, QStringLiteral("KIN-TASK-003"), QStringLiteral("Task"), QStringLiteral("KIN-FEAT-001"), QStringLiteral("Machine Blade-Adjustable Front/Rear Anti-Roll Bars & Bellcranks"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Manufacturing"), QStringLiteral("Suspension"), QStringLiteral("Ready"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 5, {5, 5, 3, 2}, QStringLiteral("Chloe Bennett"), 14, 0, 0, QStringLiteral("2027-01-06"), QStringLiteral("2027-01-18"), QStringLiteral("4130 torsion blades and 7075-T6 needle-bearing bellcranks.")},
        {pVdy + QStringLiteral("/subprojects/steering_system"), QStringLiteral("STRG-TASK-003"), QStringLiteral("Task"), QStringLiteral("STRG-FEAT-001"), QStringLiteral("Proof-Load SFI Quick-Release Steering Hub & U-Joint Splines"), QStringLiteral("phase-d"), QStringLiteral("VDY-MS-001"), QStringLiteral("Safety"), QStringLiteral("Steering"), QStringLiteral("New"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-05-Manufacturing"), 2, {5, 5, 5, 1}, QStringLiteral("Chloe Bennett"), 4, 0, 0, QStringLiteral("2027-01-18"), QStringLiteral("2027-01-23"), QStringLiteral("Verify zero radial lash and positive spline retention.")},
        {pBrk, QStringLiteral("BRK-TASK-003"), QStringLiteral("Task"), QStringLiteral("BRK-FEAT-001"), QStringLiteral("Run 2,000 N Static Brake Pedal Proof-Load & BOTS Actuation Check"), QStringLiteral("phase-c"), QStringLiteral("VDY-MS-001"), QStringLiteral("Safety"), QStringLiteral("Brakes"), QStringLiteral("Verified"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-03-PDR-Freeze"), 3, {13, 8, 13, 2}, QStringLiteral("Chloe Bennett"), 6, 6, 100, QStringLiteral("2026-12-02"), QStringLiteral("2026-12-09"), QStringLiteral("Pedal box sustained 2,200 N with zero permanent deformation.")},
        {pVdy + QStringLiteral("/subprojects/tire_lap_sim"), QStringLiteral("TIR-TASK-003"), QStringLiteral("Task"), QStringLiteral("TIR-FEAT-001"), QStringLiteral("Correlate Lap Sim Against Shakedown Track Telemetry (<= 2.5% Error)"), QStringLiteral("phase-d"), QStringLiteral("FSAE-MS-005"), QStringLiteral("VehicleDynamics"), QStringLiteral("Suspension"), QStringLiteral("New"), QStringLiteral("P3-Medium"), QStringLiteral("Minor"), QStringLiteral("Sprint-06-Track-Testing"), 3, {5, 3, 2, 2}, QStringLiteral("Chloe Bennett"), 10, 0, 0, QStringLiteral("2027-02-14"), QStringLiteral("2027-02-22"), QStringLiteral("Refine tire warm-up and aero drag scaling factors from real logs.")},
        {pAer + QStringLiteral("/subprojects/undertray_diffuser"), QStringLiteral("UND-TASK-003"), QStringLiteral("Task"), QStringLiteral("UND-FEAT-001"), QStringLiteral("Verify >= 1.5 mm Minimum Edge Radii Across Floor & Diffuser Strakes"), QStringLiteral("phase-d"), QStringLiteral("AER-MS-001"), QStringLiteral("Safety"), QStringLiteral("UndertrayDiffuser"), QStringLiteral("New"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 2, {5, 5, 3, 1}, QStringLiteral("Sofia Alvarez"), 4, 0, 0, QStringLiteral("2027-01-27"), QStringLiteral("2027-01-31"), QStringLiteral("T.8.3 mechanical tech inspection compliance check.")},
        {pCfd, QStringLiteral("CFD-TASK-003"), QStringLiteral("Task"), QStringLiteral("CFD-FEAT-001"), QStringLiteral("Build 16-Probe Kiel/Pitot Wake Survey Rake & Calibration Rig"), QStringLiteral("phase-d"), QStringLiteral("AER-MS-001"), QStringLiteral("Aerodynamics"), QStringLiteral("FrontWing"), QStringLiteral("Ready"), QStringLiteral("P3-Medium"), QStringLiteral("Minor"), QStringLiteral("Sprint-05-Manufacturing"), 3, {3, 3, 2, 2}, QStringLiteral("Sofia Alvarez"), 10, 0, 0, QStringLiteral("2027-01-18"), QStringLiteral("2027-01-30"), QStringLiteral("CAN-FD differential pressure scanner for front-wing wake mapping.")},
        {pHr + QStringLiteral("/subprojects/recruitment_trainee"), QStringLiteral("REC-TASK-003"), QStringLiteral("Task"), QStringLiteral("REC-FEAT-001"), QStringLiteral("Verify 100% Trainee Machine-Shop & Epoxy Safety Certifications"), QStringLiteral("phase-b"), QStringLiteral("FSAE-MS-003"), QStringLiteral("Compliance"), QStringLiteral("PeopleESO"), QStringLiteral("Verified"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-02-Architecture-SRR"), 3, {8, 8, 8, 1}, QStringLiteral("Olivia Grant"), 6, 6, 100, QStringLiteral("2026-11-10"), QStringLiteral("2026-11-20"), QStringLiteral("All 22 trainees signed off for workshop access.")},
        {pHr + QStringLiteral("/subprojects/eso_certification"), QStringLiteral("ESO-TASK-003"), QStringLiteral("Task"), QStringLiteral("ESO-FEAT-001"), QStringLiteral("Post HV Safety Boundary Signage & Emergency Lockout Procedures in Bay"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Compliance"), QStringLiteral("PeopleESO"), QStringLiteral("Resolved"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {8, 5, 8, 1}, QStringLiteral("Olivia Grant"), 4, 4, 100, QStringLiteral("2026-12-05"), QStringLiteral("2026-12-12"), QStringLiteral("HV work zone demarcated with chain barrier and rescue hook.")},
        {pFin + QStringLiteral("/subprojects/season_budget"), QStringLiteral("BDG-TASK-003"), QStringLiteral("Task"), QStringLiteral("BDG-FEAT-001"), QStringLiteral("Publish Q1 2027 Cash-Flow Forecast & Contingency Burn-Down"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Finance"), QStringLiteral("BudgetCashflow"), QStringLiteral("InProgress"), QStringLiteral("P2-High"), QStringLiteral("Minor"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {5, 5, 3, 1}, QStringLiteral("Noah Kim"), 6, 4, 65, QStringLiteral("2026-12-16"), QStringLiteral("2027-01-03"), QStringLiteral("Maintains >= $8,000 liquidity buffer through competition travel.")},
        {pCst, QStringLiteral("CST-TASK-003"), QStringLiteral("Task"), QStringLiteral("CST-FEAT-001"), QStringLiteral("Execute 25-Part Random Physical-to-eBOM Audit on Rolling Chassis"), QStringLiteral("phase-e"), QStringLiteral("FIN-MS-002"), QStringLiteral("Compliance"), QStringLiteral("CostReportBOM"), QStringLiteral("New"), QStringLiteral("P2-High"), QStringLiteral("Major"), QStringLiteral("Sprint-06-Track-Testing"), 3, {5, 5, 5, 2}, QStringLiteral("Noah Kim"), 8, 0, 0, QStringLiteral("2027-02-08"), QStringLiteral("2027-02-16"), QStringLiteral("Guarantees zero missing parts during FSAE Cost judging.")},
        {pMkt + QStringLiteral("/subprojects/sponsorships"), QStringLiteral("SPN-TASK-003"), QStringLiteral("Task"), QStringLiteral("SPN-FEAT-001"), QStringLiteral("Deliver Q4 2026 Sponsor Technical Newsletter & Resume Book"), QStringLiteral("phase-c"), QStringLiteral("MKT-MS-001"), QStringLiteral("Marketing"), QStringLiteral("Sponsorships"), QStringLiteral("Resolved"), QStringLiteral("P3-Medium"), QStringLiteral("Trivial"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {3, 3, 2, 1}, QStringLiteral("Rachel Torres"), 6, 6, 100, QStringLiteral("2026-12-10"), QStringLiteral("2026-12-20"), QStringLiteral("Distributed to all 14 Silver+ corporate sponsors.")}
    };
    for (const auto& wi : moreWorkItems) saveWi(wi);

    // =========================================================================
    // 7. Tests: 14 Nested Test Suites, 60 Multi-Step Test Cases (covering all 46
    //    leaf projects!), 4 Test Plans (4 Builds), 48 Test Executions (All 5 statuses)
    //    + Oscilloscope PNG on SDC-TEX-001
    // =========================================================================
    auto saveSuite = [&](const QString& proj, const QString& id, const QString& parentId,
                         const QString& title, const QString& disc, const QString& scope, const QString& owner) {
        TestSuite s;
        s.id = id; s.parentSuiteId = parentId; s.title = title;
        s.discipline = disc; s.scope = scope; s.owner = owner;
        s.createdAt = kTsMid; s.updatedAt = kTsNow;
        must(ws.repo().saveTestSuite(proj, s), QStringLiteral("save suite %1").arg(id));
    };

    saveSuite(pRoot, QStringLiteral("FSAE-TSUITE-001"), {}, QStringLiteral("FSAE-EV 2027 Master Verification Suite"), QStringLiteral("System"), QStringLiteral("Top-level vehicle verification, Tech Inspection, and track validation."), QStringLiteral("Alex Mercer"));
    saveSuite(pEle,  QStringLiteral("ELE-TSUITE-001"), QStringLiteral("FSAE-TSUITE-001"), QStringLiteral("Electrical System Verification Suite"), QStringLiteral("Electrical"), QStringLiteral("Integrated HV/LV electrical verification across 5 subsystems."), QStringLiteral("Ethan Cole"));
    saveSuite(pSaf,  QStringLiteral("SAF-TSUITE-001"), QStringLiteral("ELE-TSUITE-001"), QStringLiteral("EV Safety & Tech Inspection Suite (BMS/SDC/IMD/BSPD/TSAL/AIRs)"), QStringLiteral("Safety"), QStringLiteral("Mandatory FSAE EV.4–EV.6 non-programmable safety verification."), QStringLiteral("Ethan Cole"));
    saveSuite(pTrv,  QStringLiteral("TRV-TSUITE-001"), QStringLiteral("ELE-TSUITE-001"), QStringLiteral("400V HV Powertrain, Accumulator & Cooling Suite"), QStringLiteral("Electrical"), QStringLiteral("Accumulator segments, thermal busbars, HVIL, and 80 kW dyno."), QStringLiteral("Ryan Foster"));
    saveSuite(pHar,  QStringLiteral("HAR-TSUITE-001"), QStringLiteral("ELE-TSUITE-001"), QStringLiteral("LV Harness, Formboard & CAN-FD EMI Suite"), QStringLiteral("Electrical"), QStringLiteral("Electrobuild cut-list, ICD pinout, crimp pull-tests, and continuity."), QStringLiteral("Nathan Brooks"));
    saveSuite(pDaq,  QStringLiteral("DAQ-TSUITE-001"), QStringLiteral("ELE-TSUITE-001"), QStringLiteral("DAQ, Telemetry, GPS/IMU & Instrumentation Suite"), QStringLiteral("Firmware"), QStringLiteral("RF/4G range, 1 kHz SD logger, strain gauge calibration, and dash."), QStringLiteral("Maya Lin"));
    saveSuite(pCtr,  QStringLiteral("CTR-TSUITE-001"), QStringLiteral("ELE-TSUITE-001"), QStringLiteral("VCU Firmware, HIL & APPS/BSE Plausibility Suite"), QStringLiteral("Firmware"), QStringLiteral("STM32H7 determinism, EV.4.7 plausibility, and TV/TC track validation."), QStringLiteral("Owen Miller"));
    saveSuite(pMec,  QStringLiteral("MEC-TSUITE-001"), QStringLiteral("FSAE-TSUITE-001"), QStringLiteral("Mechanical System Verification Suite"), QStringLiteral("Mechanical"), QStringLiteral("Structures, vehicle dynamics, and aerodynamics qualification."), QStringLiteral("Hannah Brooks"));
    saveSuite(pStr,  QStringLiteral("STR-TSUITE-001"), QStringLiteral("MEC-TSUITE-001"), QStringLiteral("Structures, Spaceframe 4130 & Drop Test Suite"), QStringLiteral("Structural"), QStringLiteral("IA Drop Test, torsional stiffness, jig CMM, and firewall clearance."), QStringLiteral("Daniel Carter"));
    saveSuite(pVdy,  QStringLiteral("VDY-TSUITE-001"), QStringLiteral("MEC-TSUITE-001"), QStringLiteral("Vehicle Dynamics, Uprights, Steering & Brakes Suite"), QStringLiteral("VehicleDynamics"), QStringLiteral("Kinematics, CMM upright bores, steering freeplay, and 4-wheel brake lockup."), QStringLiteral("Chloe Bennett"));
    saveSuite(pAer,  QStringLiteral("AER-TSUITE-001"), QStringLiteral("MEC-TSUITE-001"), QStringLiteral("Aerodynamics CFRP, DRS & Track Correlation Suite"), QStringLiteral("Aerodynamics"), QStringLiteral("400 N static proof loads, DRS fail-safe, and Pitot/Strain correlation."), QStringLiteral("Sofia Alvarez"));
    saveSuite(pAdm,  QStringLiteral("ADM-TSUITE-001"), QStringLiteral("FSAE-TSUITE-001"), QStringLiteral("Administration, ESO & Static Events Readiness Suite"), QStringLiteral("Compliance"), QStringLiteral("ESO rescue drills, physical Cost audit, and mock BPP judging."), QStringLiteral("Claire Hughes"));
    saveSuite(pHr,   QStringLiteral("HR-TSUITE-001"),  QStringLiteral("ADM-TSUITE-001"), QStringLiteral("ESO HV Rescue & Workshop Safety Suite"), QStringLiteral("Compliance"), QStringLiteral("Timed ESO rescue drills, PPE dielectric audits, and trainee sign-off."), QStringLiteral("Olivia Grant"));
    saveSuite(pFin,  QStringLiteral("FIN-TSUITE-001"), QStringLiteral("ADM-TSUITE-001"), QStringLiteral("Cost Report Audit, Procurement & BPP Mock Suite"), QStringLiteral("Finance"), QStringLiteral("Physical eBOM verification, customs compliance, and BPP judging."), QStringLiteral("Noah Kim"));

    auto suiteForParent = [&](const QString& parentPath) -> QString {
        if (parentPath == pSaf) return QStringLiteral("SAF-TSUITE-001");
        if (parentPath == pTrv) return QStringLiteral("TRV-TSUITE-001");
        if (parentPath == pHar) return QStringLiteral("HAR-TSUITE-001");
        if (parentPath == pDaq) return QStringLiteral("DAQ-TSUITE-001");
        if (parentPath == pCtr) return QStringLiteral("CTR-TSUITE-001");
        if (parentPath == pStr) return QStringLiteral("STR-TSUITE-001");
        if (parentPath == pVdy) return QStringLiteral("VDY-TSUITE-001");
        if (parentPath == pAer) return QStringLiteral("AER-TSUITE-001");
        if (parentPath == pHr)  return QStringLiteral("HR-TSUITE-001");
        return QStringLiteral("FIN-TSUITE-001");
    };

    // 1 Primary Multi-Step Test Case per Leaf Project (46 Test Cases!) + 14 Deep Secondary Test Cases = 60 Test Cases!
    QStringList plan1Cases, plan2Cases, plan3Cases, plan4Cases;
    for (int i = 0; i < leaves.size(); ++i) {
        const auto& lf = leaves[i];
        TestCase tc;
        tc.id = lf.prefix + QStringLiteral("-TC-001");
        tc.suiteId = suiteForParent(lf.parentPath);
        tc.title = QStringLiteral("Verify %1: %2").arg(lf.name, lf.r1Title);
        tc.status = (i % 7 == 0) ? QStringLiteral("ReadyForReview")
            : ((i % 11 == 0) ? QStringLiteral("Draft") : QStringLiteral("Approved"));
        tc.importance = (lf.safety == QLatin1String("ASIL-D") || lf.safety == QLatin1String("SIL-3"))
            ? QStringLiteral("High") : QStringLiteral("Medium");
        tc.testLevel = (lf.specDocType == QLatin1String("Rules")) ? QStringLiteral("TechInspection")
            : ((i % 3 == 0) ? QStringLiteral("System") : QStringLiteral("Integration"));
        tc.executionType = (lf.parentPath == pCtr || lf.parentPath == pSaf || lf.parentPath == pTrv)
            ? QStringLiteral("HIL/Bench")
            : ((lf.parentPath == pAer || lf.parentPath == pVdy) ? QStringLiteral("Track/Field") : QStringLiteral("Manual"));
        tc.discipline = lf.discipline;
        tc.subsystem = lf.subsystem;
        tc.preconditions = QStringLiteral("Unit assembled per %1-SPEC-001; calibrated instrumentation verified.").arg(lf.prefix);
        tc.testEquipment = {QStringLiteral("Calibrated FSAE Lab Bench / Track Logger"), QStringLiteral("Safety PPE")};
        tc.environmentalConditions = QStringLiteral("Ambient 23 C dry lab/track conditions");
        tc.estimatedDurationMin = 20 + (i % 5) * 5;
        tc.postconditions = QStringLiteral("Archive signed measurement log and update traceability status.");
        tc.steps = {
            {1, QStringLiteral("Configure UUT and verify baseline nominal readings for %1.").arg(lf.prefix),
             QStringLiteral("Nominal input"), QStringLiteral("Baseline readings stable within tolerance")},
            {2, QStringLiteral("Apply qualification stimulus verifying %1 (%2 %3).").arg(lf.r1Title, lf.r1Tol, lf.r1Unit),
             QStringLiteral("Target = %1 %2").arg(lf.r1Target, lf.r1Unit),
             QStringLiteral("Measured output satisfies %1 %2").arg(lf.r1Tol, lf.r1Unit)},
            {3, QStringLiteral("Inspect post-test integrity and confirm secondary compliance (%1).").arg(lf.r2Title),
             QStringLiteral("Post-test check"), QStringLiteral("Zero defects, drift, or safety violations")}
        };
        tc.owner = lf.owner;
        tc.tags = {lf.slug, lf.prefix.toLower()};
        tc.createdAt = kTsMid; tc.updatedAt = kTsNow;
        must(ws.repo().saveTestCase(lf.path(), tc), QStringLiteral("save tc %1").arg(tc.id));

        if (lf.parentPath == pSaf || lf.parentPath == pTrv) plan1Cases.append(tc.id);
        else if (lf.parentPath == pHar || lf.parentPath == pDaq || lf.parentPath == pCtr) plan2Cases.append(tc.id);
        else if (lf.parentPath == pStr || lf.parentPath == pVdy || lf.parentPath == pAer) plan3Cases.append(tc.id);
        else plan4Cases.append(tc.id);
    }

    // 14 Additional Critical Secondary Test Cases (60 total Test Cases!)
    struct ExtraTc { QString proj, id, suiteId, title, status, level, execType, disc, sub, owner; };
    const QList<ExtraTc> extraTcs = {
        {pSdc, QStringLiteral("SDC-TC-002"), QStringLiteral("SAF-TSUITE-001"), QStringLiteral("500V Megger HV/LV Galvanic Isolation Qualification (>= 10 MOhm)"), QStringLiteral("Approved"), QStringLiteral("TechInspection"), QStringLiteral("Manual"), QStringLiteral("Safety"), QStringLiteral("LV-Electronics"), QStringLiteral("Ethan Cole")},
        {pBms, QStringLiteral("BMS-TC-002"), QStringLiteral("SAF-TSUITE-001"), QStringLiteral("BMS Passive Balancing Thermal Soak & 55 C Linear Derating Test"), QStringLiteral("Approved"), QStringLiteral("Integration"), QStringLiteral("HIL/Bench"), QStringLiteral("Electrical"), QStringLiteral("BMS"), QStringLiteral("Ethan Cole")},
        {pPrc, QStringLiteral("PRC-TC-002"), QStringLiteral("SAF-TSUITE-001"), QStringLiteral("AIR Welded-Contact Aux Interlock & TSAL Red Lockout Verification"), QStringLiteral("Approved"), QStringLiteral("Integration"), QStringLiteral("HIL/Bench"), QStringLiteral("Safety"), QStringLiteral("HV-Accumulator"), QStringLiteral("Ethan Cole")},
        {pAcc, QStringLiteral("ACC-TC-002"), QStringLiteral("TRV-TSUITE-001"), QStringLiteral("FLIR Thermographic Busbar Test Under 140 A Continuous Load"), QStringLiteral("Approved"), QStringLiteral("Integration"), QStringLiteral("HIL/Bench"), QStringLiteral("Thermal"), QStringLiteral("HV-Accumulator"), QStringLiteral("Ryan Foster")},
        {pMot, QStringLiteral("MOT-TC-002"), QStringLiteral("TRV-TSUITE-001"), QStringLiteral("1.5-Bar Hydrostatic Cooling Loop Pressure Test & Endurance Thermal Run"), QStringLiteral("ReadyForReview"), QStringLiteral("System"), QStringLiteral("HIL/Bench"), QStringLiteral("Thermal"), QStringLiteral("Powertrain"), QStringLiteral("Ryan Foster")},
        {pAsm, QStringLiteral("ASM-TC-002"), QStringLiteral("HAR-TSUITE-001"), QStringLiteral("CAN-FD 1 Mbps Eye-Diagram Integrity Under 20 kHz Inverter EMI"), QStringLiteral("Approved"), QStringLiteral("Integration"), QStringLiteral("HIL/Bench"), QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Nathan Brooks")},
        {pLog, QStringLiteral("LOG-TC-002"), QStringLiteral("DAQ-TSUITE-001"), QStringLiteral("Abrupt 24V Power-Cut Supercapacitor FAT32/MDF4 Flush Recovery"), QStringLiteral("Approved"), QStringLiteral("Unit"), QStringLiteral("Automated"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Maya Lin")},
        {pEcu, QStringLiteral("ECU-TC-002"), QStringLiteral("CTR-TSUITE-001"), QStringLiteral("External TLF35584 Window Watchdog Fault-Injection Cutoff <= 25 ms"), QStringLiteral("Approved"), QStringLiteral("Unit"), QStringLiteral("Automated"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Owen Miller")},
        {pApp, QStringLiteral("APP-TC-002"), QStringLiteral("CTR-TSUITE-001"), QStringLiteral("Ready-to-Drive Entry Interlock (15 bar Brake + RTD Switch + RTDS)"), QStringLiteral("Approved"), QStringLiteral("Integration"), QStringLiteral("HIL/Bench"), QStringLiteral("Safety"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Owen Miller")},
        {pChs, QStringLiteral("CHS-TC-002"), QStringLiteral("STR-TSUITE-001"), QStringLiteral("Static Chassis Torsional Stiffness Bench Rig (>= 2,800 N*m/deg)"), QStringLiteral("Approved"), QStringLiteral("System"), QStringLiteral("HIL/Bench"), QStringLiteral("Structural"), QStringLiteral("Chassis4130"), QStringLiteral("Daniel Carter")},
        {pUpr, QStringLiteral("UPR-TC-002"), QStringLiteral("VDY-TSUITE-001"), QStringLiteral("100% CMM ISO H7 Bearing Bore Inspection on CNC 7075-T6 Uprights"), QStringLiteral("Approved"), QStringLiteral("Acceptance"), QStringLiteral("Manual"), QStringLiteral("Manufacturing"), QStringLiteral("Uprights"), QStringLiteral("Chloe Bennett")},
        {pBrk, QStringLiteral("BRK-TC-002"), QStringLiteral("VDY-TSUITE-001"), QStringLiteral("2,000 N Static Pedal Proof Load & Mechanical BOTS Trip Verification"), QStringLiteral("Approved"), QStringLiteral("Acceptance"), QStringLiteral("Manual"), QStringLiteral("Safety"), QStringLiteral("Brakes"), QStringLiteral("Chloe Bennett")},
        {pRwn, QStringLiteral("RWN-TC-002"), QStringLiteral("AER-TSUITE-001"), QStringLiteral("DRS Power-Loss Mechanical Fail-Safe Closure Latency <= 150 ms"), QStringLiteral("Approved"), QStringLiteral("Integration"), QStringLiteral("HIL/Bench"), QStringLiteral("Aerodynamics"), QStringLiteral("RearWingDRS"), QStringLiteral("Sofia Alvarez")},
        {pRoot, QStringLiteral("FSAE-TC-001"), QStringLiteral("FSAE-TSUITE-001"), QStringLiteral("Legacy 433 MHz Analog Downlink Bench Check (Deprecated)"), QStringLiteral("Deprecated"), QStringLiteral("Unit"), QStringLiteral("Manual"), QStringLiteral("Electrical"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Maya Lin")}
    };
    for (const auto& et : extraTcs) {
        TestCase t;
        t.id = et.id; t.suiteId = et.suiteId; t.title = et.title; t.status = et.status;
        t.importance = (et.status == QLatin1String("Deprecated")) ? QStringLiteral("Low") : QStringLiteral("High");
        t.testLevel = et.level; t.executionType = et.execType; t.discipline = et.disc; t.subsystem = et.sub;
        t.owner = et.owner; t.estimatedDurationMin = 25;
        t.preconditions = QStringLiteral("Calibrated test rig ready with ESO/safety lead sign-off.");
        t.steps = {
            {1, QStringLiteral("Initialize test fixture and record ambient baseline."), QStringLiteral("Nominal"), QStringLiteral("Fixture verified")},
            {2, QStringLiteral("Execute primary verification step for %1.").arg(et.id), QStringLiteral("Rated load"), QStringLiteral("Measured result within specification")}
        };
        t.createdAt = kTsMid; t.updatedAt = kTsNow;
        must(ws.repo().saveTestCase(et.proj, t), QStringLiteral("save extra tc %1").arg(et.id));
    }

    // SIL & MIL Methodology Test Cases with structured typeFields
    {
        TestCase ecuSil;
        ecuSil.id = QStringLiteral("ECU-TC-003");
        ecuSil.suiteId = QStringLiteral("CTR-TSUITE-001");
        ecuSil.title = QStringLiteral("SIL Verification of VCU Torque Allocation, SecOC Auth & Bus-Off Recovery");
        ecuSil.status = QStringLiteral("Approved");
        ecuSil.importance = QStringLiteral("High");
        ecuSil.testLevel = QStringLiteral("Integration");
        ecuSil.executionType = QStringLiteral("SIL");
        ecuSil.discipline = QStringLiteral("Firmware");
        ecuSil.subsystem = QStringLiteral("VCU-Telemetry");
        ecuSil.owner = QStringLiteral("Owen Miller");
        ecuSil.estimatedDurationMin = 15;
        ecuSil.preconditions = QStringLiteral("STM32H7 VCU firmware compiled for SIL target with SecOC crypto keys loaded.");
        ecuSil.testEquipment = {QStringLiteral("QEMU ARM Cortex-M7"), QStringLiteral("Virtual CAN-FD Bus")};
        ecuSil.steps = {
            {1, QStringLiteral("Inject spoofed CAN-FD torque setpoint with invalid AES-128-CMAC."), QStringLiteral("Bad CMAC"), QStringLiteral("Frame rejected; fault flag raised within 1 ms")},
            {2, QStringLiteral("Inject APPS1 stuck-high + 20 ms CAN frame drop under 60 kW load."), QStringLiteral("Dual fault"), QStringLiteral("Torque command drops to 0 Nm within <= 100 ms per EV.4.7")}
        };
        ecuSil.tags = {QStringLiteral("sil"), QStringLiteral("security"), QStringLiteral("secoc")};
        ecuSil.typeFields.insert(QStringLiteral("sil_binary"), QStringLiteral("build/sil/fsae_vcu_stm32h7_v1.2.elf"));
        ecuSil.typeFields.insert(QStringLiteral("sim_environment"), QStringLiteral("Linux x86_64 Docker / QEMU ARM Cortex-M7 / Virtual CAN-FD"));
        ecuSil.typeFields.insert(QStringLiteral("fault_injection"), QStringLiteral("CAN-FD bus-off, spoofed SecOC MAC, APPS1 stuck-high, 20 ms frame drop"));
        ecuSil.createdAt = kTsMid; ecuSil.updatedAt = kTsNow;
        must(ws.repo().saveTestCase(pEcu, ecuSil), QStringLiteral("save ECU-TC-003"));

        const QString pVclEarly = pCtr + QStringLiteral("/subprojects/control_loop");
        TestCase vclMil;
        vclMil.id = QStringLiteral("VCL-TC-002");
        vclMil.suiteId = QStringLiteral("CTR-TSUITE-001");
        vclMil.title = QStringLiteral("MIL Co-Simulation of Torque Vectoring Yaw Controller & 80 kW Power Cap");
        vclMil.status = QStringLiteral("Approved");
        vclMil.importance = QStringLiteral("High");
        vclMil.testLevel = QStringLiteral("Unit");
        vclMil.executionType = QStringLiteral("MIL");
        vclMil.discipline = QStringLiteral("Software");
        vclMil.subsystem = QStringLiteral("Powertrain");
        vclMil.owner = QStringLiteral("Owen Miller");
        vclMil.estimatedDurationMin = 20;
        vclMil.preconditions = QStringLiteral("4-wheel vehicle dynamics & Hoosier R20 MF6.1 Simulink plant synchronized.");
        vclMil.testEquipment = {QStringLiteral("MATLAB/Simulink R2025a"), QStringLiteral("CarMaker FSAE Plant")};
        vclMil.steps = {
            {1, QStringLiteral("Run 20 m/s skidpad step-steer maneuver with closed-loop yaw controller."), QStringLiteral("Steer step 45 deg"), QStringLiteral("Yaw-rate tracking error <= 4% without understeer saturation")},
            {2, QStringLiteral("Command full throttle launch and verify DC bus power cap."), QStringLiteral("APPS = 100%"), QStringLiteral("DC bus power clamped <= 79.5 kW (< 80 kW EV.2.2 limit)")}
        };
        vclMil.tags = {QStringLiteral("mil"), QStringLiteral("torque-vectoring"), QStringLiteral("ev2.2")};
        vclMil.typeFields.insert(QStringLiteral("model_ref"), QStringLiteral("models/fsae_tv_yaw_plant_v3.4.slx @ git:4c8a21e"));
        vclMil.typeFields.insert(QStringLiteral("sim_tool"), QStringLiteral("MATLAB/Simulink R2025a / CarMaker FSAE Tire MF6.1"));
        vclMil.typeFields.insert(QStringLiteral("solver_config"), QStringLiteral("Fixed-step ode4 (Runge-Kutta), dt = 1 ms"));
        vclMil.createdAt = kTsMid; vclMil.updatedAt = kTsNow;
        must(ws.repo().saveTestCase(pVclEarly, vclMil), QStringLiteral("save VCL-TC-002"));
    }

    plan1Cases << QStringLiteral("SDC-TC-002") << QStringLiteral("BMS-TC-002") << QStringLiteral("PRC-TC-002") << QStringLiteral("ACC-TC-002") << QStringLiteral("MOT-TC-002");
    plan2Cases << QStringLiteral("ASM-TC-002") << QStringLiteral("LOG-TC-002") << QStringLiteral("ECU-TC-002") << QStringLiteral("ECU-TC-003") << QStringLiteral("VCL-TC-002") << QStringLiteral("APP-TC-002");
    plan3Cases << QStringLiteral("CHS-TC-002") << QStringLiteral("UPR-TC-002") << QStringLiteral("BRK-TC-002") << QStringLiteral("RWN-TC-002");

    // 4 First-Class TestBuild Artifacts shared across all 4 Test Plans
    struct BuildDef { QString id, name, hwRev, fwRev, relDate, status, notes; QStringList tags; };
    const QList<BuildDef> buildDefs = {
        {QStringLiteral("FSAE-BLD-001"), QStringLiteral("Bench Prototype EVT v1.0"), QStringLiteral("HW-EVT-RevA"), QStringLiteral("FW-0.9.1"), QStringLiteral("2026-12-16"), QStringLiteral("Active"), QStringLiteral("Initial lab bench & HIL verification"), {QStringLiteral("evt"), QStringLiteral("bench")}},
        {QStringLiteral("FSAE-BLD-002"), QStringLiteral("Rolling Chassis v1.0"), QStringLiteral("CHASSIS-4130-01"), QStringLiteral("FW-1.0.0"), QStringLiteral("2027-01-25"), QStringLiteral("Planned"), QStringLiteral("First 4-wheel mechanical integration"), {QStringLiteral("rolling-chassis"), QStringLiteral("evt")}},
        {QStringLiteral("FSAE-BLD-003"), QStringLiteral("Pre-Competition DVT v2.0"), QStringLiteral("CAR-2027-DVT"), QStringLiteral("FW-1.2.0"), QStringLiteral("2027-02-05"), QStringLiteral("Planned"), QStringLiteral("Full vehicle with TVS/busbar fixes & aero"), {QStringLiteral("dvt"), QStringLiteral("track")}},
        {QStringLiteral("FSAE-BLD-004"), QStringLiteral("Competition Release v3.0"), QStringLiteral("CAR-2027-COMP"), QStringLiteral("FW-1.3.0"), QStringLiteral("2027-02-22"), QStringLiteral("Frozen"), QStringLiteral("Frozen competition configuration"), {QStringLiteral("competition"), QStringLiteral("release")}}
    };
    QStringList sharedBuildIds;
    for (const auto& bd : buildDefs) {
        TestBuild b;
        b.id = bd.id;
        b.name = bd.name;
        b.hardwareRev = bd.hwRev;
        b.firmwareRev = bd.fwRev;
        b.releaseDate = bd.relDate;
        b.status = bd.status;
        b.notes = bd.notes;
        b.tags = bd.tags;
        b.createdAt = kTsMid;
        b.updatedAt = kTsNow;
        must(ws.repo().saveTestBuild(pRoot, b), QStringLiteral("save test build %1").arg(b.id));
        sharedBuildIds.append(b.id);
    }

    auto savePlan = [&](const QString& proj, const QString& id, const QString& title, const QString& msId,
                        const QString& scope, const QString& owner, const QStringList& tcIds) {
        TestPlan tp;
        tp.id = id; tp.title = title; tp.milestoneId = msId; tp.scope = scope;
        tp.entryCriteria = QStringLiteral("Hardware/software build frozen and pre-test safety checklist signed.");
        tp.exitCriteria = QStringLiteral("100% safety tests Pass with zero open Blocker defects.");
        tp.buildIds = sharedBuildIds; tp.testCaseIds = tcIds; tp.owner = owner;
        tp.createdAt = kTsMid; tp.updatedAt = kTsNow;
        must(ws.repo().saveTestPlan(proj, tp), QStringLiteral("save plan %1").arg(id));
    };
    savePlan(pRoot, QStringLiteral("FSAE-TPLAN-001"), QStringLiteral("EV Safety & 400V HV Powertrain Qualification Plan"), QStringLiteral("SAF-MS-001"), QStringLiteral("Complete EV Tech Inspection bench and accumulator qualification."), QStringLiteral("Ethan Cole"), plan1Cases);
    savePlan(pEle,  QStringLiteral("ELE-TPLAN-001"),  QStringLiteral("Controls, DAQ & LV Harness Verification Plan"), QStringLiteral("CTR-MS-001"), QStringLiteral("STM32H7 VCU HIL/SIL/MIL, APPS/BSE, CAN-FD EMI, telemetry, and formboard continuity."), QStringLiteral("Owen Miller"), plan2Cases);
    savePlan(pMec,  QStringLiteral("MEC-TPLAN-001"),  QStringLiteral("Structures, Vehicle Dynamics & Aerodynamics Qualification Plan"), QStringLiteral("VDY-MS-001"), QStringLiteral("IA Drop Test, torsional rigidity, CMM uprights, 4-wheel brakes, and aero."), QStringLiteral("Hannah Brooks"), plan3Cases);
    savePlan(pAdm,  QStringLiteral("ADM-TPLAN-001"),  QStringLiteral("ESO Safety, Static Events & Competition Readiness Plan"), QStringLiteral("MKT-MS-001"), QStringLiteral("ESO rescue drills, physical Cost audit, customs compliance, and BPP judging."), QStringLiteral("Claire Hughes"), plan4Cases);

    // 48 Test Executions covering ALL 5 statuses (Pass, Fail, Blocked, ConditionalPass, NotRun) with measured values!
    struct TexOverride { QString tcId, status, buildId, measured, notes; };
    const QMap<QString, TexOverride> texOverrides = {
        {QStringLiteral("SDC-TC-001"), {QStringLiteral("SDC-TC-001"), QStringLiteral("Fail"), QStringLiteral("FSAE-BLD-001"), QStringLiteral("AIR open 22.4 ms (>15 ms) / Discharge 1.82 s"), QStringLiteral("FAIL on AIR opening time (22.4 ms > 15 ms). Discharge 1.82 s PASS. Filed Blocker SDC-DEF-001.")}},
        {QStringLiteral("ACC-TC-002"), {QStringLiteral("ACC-TC-002"), QStringLiteral("Fail"), QStringLiteral("FSAE-BLD-001"), QStringLiteral("Busbar 78.4 C (>65 C) / 6.2 mV drop"), QStringLiteral("FAIL: Segment 3 1.0 mm copper busbar overheated at 140 A. Filed Blocker ACC-BUG-001.")}},
        {QStringLiteral("BSPD-TC-001"), {QStringLiteral("BSPD-TC-001"), QStringLiteral("ConditionalPass"), QStringLiteral("FSAE-BLD-001"), QStringLiteral("BSPD trip 512 ms (+12 ms margin)"), QStringLiteral("ConditionalPass: functional latch verified; trim RC delay from 512 ms to 430 ms (BSPD-BUG-001).")}},
        {QStringLiteral("TEL-TC-001"), {QStringLiteral("TEL-TC-001"), QStringLiteral("ConditionalPass"), QStringLiteral("FSAE-BLD-001"), QStringLiteral("P95 142 ms / 1.4% packet loss"), QStringLiteral("ConditionalPass: latency within spec; elevate antenna mast to fix 1.4% loss (TEL-DEF-001).")}},
        {QStringLiteral("FWN-TC-001"), {QStringLiteral("FWN-TC-001"), QStringLiteral("ConditionalPass"), QStringLiteral("FSAE-BLD-003"), QStringLiteral("Tip deflection 9.4 mm @ 200 N"), QStringLiteral("ConditionalPass: passes <= 10 mm spec with tight 0.6 mm margin; add 1 UD spar ply (FWN-DEF-001).")}},
        {QStringLiteral("ASM-TC-001"), {QStringLiteral("ASM-TC-001"), QStringLiteral("Blocked"), QStringLiteral("FSAE-BLD-001"), QStringLiteral("Crimp sample 52 N / Full harness pending"), QStringLiteral("Blocked awaiting 1:1 Formboard peg completion (FRB-TASK-001) and connector lot clearance.")}},
        {QStringLiteral("JIG-TC-001"), {QStringLiteral("JIG-TC-001"), QStringLiteral("Blocked"), QStringLiteral("FSAE-BLD-002"), QStringLiteral("Partial jig scan"), QStringLiteral("Blocked pending completion of rear bay TIG welding (JIG-TASK-001).")}},
        {QStringLiteral("FWL-TC-001"), {QStringLiteral("FWL-TC-001"), QStringLiteral("Blocked"), QStringLiteral("FSAE-BLD-002"), QStringLiteral("6 mm clash on HVIL flange"), QStringLiteral("Blocked by FWL-DEF-001 firewall cutout clash with Radlok HVIL connector.")}},
        {QStringLiteral("IMP-TC-001"), {QStringLiteral("IMP-TC-001"), QStringLiteral("Blocked"), QStringLiteral("FSAE-BLD-001"), QStringLiteral("HVP800 Lot #3 held in customs"), QStringLiteral("Blocked awaiting customs yellow-channel release (IMP-TASK-003).")}}
    };

    int texCount = 0;
    for (int i = 0; i < leaves.size(); ++i) {
        const auto& lf = leaves[i];
        const QString tcId = lf.prefix + QStringLiteral("-TC-001");
        const QString planId = (lf.parentPath == pSaf || lf.parentPath == pTrv) ? QStringLiteral("FSAE-TPLAN-001")
            : ((lf.parentPath == pHar || lf.parentPath == pDaq || lf.parentPath == pCtr) ? QStringLiteral("ELE-TPLAN-001")
            : ((lf.parentPath == pStr || lf.parentPath == pVdy || lf.parentPath == pAer) ? QStringLiteral("MEC-TPLAN-001")
            : QStringLiteral("ADM-TPLAN-001")));

        TestExecution ex;
        ex.id = lf.prefix + QStringLiteral("-TEX-001");
        ex.testPlanId = planId;
        ex.testCaseId = tcId;
        ex.testCaseVersion = QStringLiteral("1.0");
        ex.executedBy = lf.owner;
        ex.executedAt = QStringLiteral("2026-12-%1T14:15:00Z").arg(10 + (i % 14), 2, 10, QLatin1Char('0'));
        ex.uutId = lf.prefix + QStringLiteral("-UUT-01");
        ex.environmentUsed = QStringLiteral("FSAE-EV Lab / Test Bay, 23 C");

        if (texOverrides.contains(tcId)) {
            const auto& ov = texOverrides.value(tcId);
            ex.overallStatus = ov.status;
            ex.buildId = ov.buildId;
            ex.actualDurationMin = 28;
            ex.summaryNotes = ov.notes;
            ex.stepResults = {{1, ov.status, ov.notes, ov.measured, ov.buildId}};
        } else if (lf.w1Pct == 100 || lf.r1Status == QLatin1String("Verified")) {
            ex.overallStatus = QStringLiteral("Pass");
            ex.buildId = QStringLiteral("FSAE-BLD-001");
            ex.actualDurationMin = 22;
            const QString meas = QStringLiteral("%1 %2 (within %3)").arg(lf.r1Target, lf.r1Unit, lf.r1Tol);
            ex.summaryNotes = QStringLiteral("PASSED on FSAE-BLD-001: measured %1.").arg(meas);
            ex.stepResults = {{1, QStringLiteral("Pass"), ex.summaryNotes, meas, QStringLiteral("Nominal")}};
        } else if (lf.sprint == QLatin1String("Sprint-05-Manufacturing") || lf.sprint == QLatin1String("Sprint-06-Track-Testing")) {
            ex.overallStatus = QStringLiteral("NotRun");
            ex.buildId = (lf.sprint == QLatin1String("Sprint-05-Manufacturing")) ? QStringLiteral("FSAE-BLD-002") : QStringLiteral("FSAE-BLD-003");
            ex.actualDurationMin = 0;
            ex.summaryNotes = QStringLiteral("Queued for %1 qualification campaign.").arg(ex.buildId);
            ex.stepResults = {{1, QStringLiteral("NotRun"), QString(), QStringLiteral("Pending"), ex.buildId}};
        } else {
            ex.overallStatus = (i % 5 == 0) ? QStringLiteral("ConditionalPass") : QStringLiteral("Pass");
            ex.buildId = QStringLiteral("FSAE-BLD-001");
            ex.actualDurationMin = 20;
            const QString meas = QStringLiteral("%1 %2").arg(lf.r1Target, lf.r1Unit);
            ex.summaryNotes = (ex.overallStatus == QLatin1String("Pass"))
                ? QStringLiteral("PASSED bench verification with nominal margin.")
                : QStringLiteral("ConditionalPass: meets spec; re-verify on FSAE-BLD-003.");
            ex.stepResults = {{1, ex.overallStatus, ex.summaryNotes, meas, ex.buildId}};
        }
        must(ws.repo().saveTestExecution(lf.path(), ex), QStringLiteral("save tex %1").arg(ex.id));
        ++texCount;
    }

    // Add 2 extra high-impact Test Executions (ACC-TEX-002 Fail for thermal busbar + ASM-TEX-002 Pass for CAN-FD EMI) => 48 Executions!
    {
        TestExecution exBus;
        exBus.id = QStringLiteral("ACC-TEX-002");
        exBus.testPlanId = QStringLiteral("FSAE-TPLAN-001");
        exBus.testCaseId = QStringLiteral("ACC-TC-002");
        exBus.testCaseVersion = QStringLiteral("1.0");
        exBus.buildId = QStringLiteral("FSAE-BLD-001");
        exBus.executedBy = QStringLiteral("Ryan Foster");
        exBus.executedAt = QStringLiteral("2026-12-18T17:15:00Z");
        exBus.actualDurationMin = 24;
        exBus.uutId = QStringLiteral("ACC-SEG-03");
        exBus.environmentUsed = QStringLiteral("HV Load Bank 140 A + FLIR E8");
        exBus.overallStatus = QStringLiteral("Fail");
        exBus.summaryNotes = QStringLiteral("FAIL: Segment 3 copper busbar reached 78.4 C (> 65 C spec) and 6.2 mV drop. Logged Blocker ACC-BUG-001.");
        exBus.stepResults = {{1, QStringLiteral("Fail"), exBus.summaryNotes, QStringLiteral("78.4 C / 6.2 mV"), QStringLiteral("Linked ACC-BUG-001")}};
        must(ws.repo().saveTestExecution(pAcc, exBus), QStringLiteral("save ACC-TEX-002"));

        TestExecution exCan;
        exCan.id = QStringLiteral("ASM-TEX-002");
        exCan.testPlanId = QStringLiteral("ELE-TPLAN-001");
        exCan.testCaseId = QStringLiteral("ASM-TC-002");
        exCan.testCaseVersion = QStringLiteral("1.0");
        exCan.buildId = QStringLiteral("FSAE-BLD-001");
        exCan.executedBy = QStringLiteral("Nathan Brooks");
        exCan.executedAt = QStringLiteral("2026-12-19T10:00:00Z");
        exCan.actualDurationMin = 20;
        exCan.uutId = QStringLiteral("CAN-BENCH-01");
        exCan.environmentUsed = QStringLiteral("HV Inverter Switching Lab");
        exCan.overallStatus = QStringLiteral("Pass");
        exCan.summaryNotes = QStringLiteral("PASS: 1 Mbps CAN-FD clean eye diagram with 59.8 Ohm termination and 0 error frames over 100k frames.");
        exCan.stepResults = {{1, QStringLiteral("Pass"), exCan.summaryNotes, QStringLiteral("59.8 Ohm / 0 errors"), QStringLiteral("Nominal")}};
        must(ws.repo().saveTestExecution(pAsm, exCan), QStringLiteral("save ASM-TEX-002"));
        texCount += 2;
    }

    // Attach 10th real technical asset: Oscilloscope PNG to SDC-TEX-001!
    const QString scopePng = assetTmp.filePath(QStringLiteral("fsae_sdc_oscilloscope.png"));
    must(generateSdcOscilloscopePng(scopePng), QStringLiteral("generate fsae_sdc_oscilloscope.png"));
    must(attachFileFast(ws, pSdc, ArtifactType::TestExecution, QStringLiteral("SDC-TEX-001"), scopePng, true,
                        QStringLiteral("EV Tech Bench Oscilloscope Capture: 24V SDC Trip & 400V HV Bus Discharge")),
         QStringLiteral("attach fsae_sdc_oscilloscope.png to SDC-TEX-001"));

    // =========================================================================
    // 8. FMEA (10 Worksheets + 54 Failure Modes across 10x10 S x O Matrix:
    //    7 Unmitigated High-AP, 18 Mitigated & Verified High-AP w/ Residual Shift,
    //    17 Medium-AP, 12 Low-AP)
    // =========================================================================
    auto saveFmeaSheet = [&](const QString& proj, const QString& id, const QString& title, const QString& type,
                             const QString& disc, const QString& sub, const QString& status,
                             const QStringList& team, const QString& scope) {
        FmeaAnalysis a;
        a.id = id; a.title = title; a.fmeaType = type; a.discipline = disc; a.subsystem = sub;
        a.platformOrYear = QStringLiteral("FSAE-EV 2027"); a.status = status;
        a.teamMembers = team; a.scopeBoundaries = scope;
        a.createdAt = kTsMid; a.updatedAt = kTsNow;
        must(ws.repo().saveFmeaAnalysis(proj, a), QStringLiteral("save fmea analysis %1").arg(id));
    };

    saveFmeaSheet(pSaf, QStringLiteral("SAF-FMEA-001"), QStringLiteral("DFMEA Electrical Safety Chain (BMS, SDC, IMD, BSPD, TSAL, AIRs)"), QStringLiteral("DFMEA"), QStringLiteral("Safety"), QStringLiteral("BMS"), QStringLiteral("InReview"), {QStringLiteral("Ethan Cole"), QStringLiteral("Alex Mercer")}, QStringLiteral("400V HV safety interlocks, AIR trip latency, and non-programmable latches."));
    saveFmeaSheet(pTrv, QStringLiteral("TRV-FMEA-001"), QStringLiteral("DFMEA 400V HV Tractive Powertrain (Accumulator, HVIL, Inverters, Cooling)"), QStringLiteral("DFMEA"), QStringLiteral("Electrical"), QStringLiteral("HV-Accumulator"), QStringLiteral("InProgress"), {QStringLiteral("Ryan Foster"), QStringLiteral("Ethan Cole")}, QStringLiteral("96S4P pack busbars, HVP800 HVIL connectors, SiC inverters, and water cooling."));
    saveFmeaSheet(pHar, QStringLiteral("HAR-FMEA-001"), QStringLiteral("PFMEA LV Wiring Harness Manufacturing, Crimping & Formboard"), QStringLiteral("PFMEA"), QStringLiteral("Manufacturing"), QStringLiteral("LV-Electronics"), QStringLiteral("InReview"), {QStringLiteral("Nathan Brooks"), QStringLiteral("Maya Lin")}, QStringLiteral("Electrobuild cut-lengths, Deutsch/Molex crimping, DR-25 boots, and CAN EMI."));
    saveFmeaSheet(pDaq, QStringLiteral("DAQ-FMEA-001"), QStringLiteral("DFMEA Data Acquisition, Telemetry, Logger & Strain Instrumentation"), QStringLiteral("DFMEA"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("Approved"), {QStringLiteral("Maya Lin"), QStringLiteral("Owen Miller")}, QStringLiteral("RF/4G dropout, SD power-cut corruption, strain gauge drift, and dash readability."));
    saveFmeaSheet(pCtr, QStringLiteral("CTR-FMEA-001"), QStringLiteral("DFMEA Main VCU STM32H7, Sensors, Torque Vectoring & APPS/BSE"), QStringLiteral("DFMEA"), QStringLiteral("Firmware"), QStringLiteral("VCU-Telemetry"), QStringLiteral("InReview"), {QStringLiteral("Owen Miller"), QStringLiteral("Chloe Bennett")}, QStringLiteral("RTOS deadlock, wheel-speed sensor dropout, yaw instability, and APPS short."));
    saveFmeaSheet(pStr, QStringLiteral("STR-FMEA-001"), QStringLiteral("DFMEA & PFMEA SAE 4130 Spaceframe, IA/AIP, TIG Welds & Firewall"), QStringLiteral("DFMEA"), QStringLiteral("Structural"), QStringLiteral("Chassis4130"), QStringLiteral("InReview"), {QStringLiteral("Daniel Carter"), QStringLiteral("Hannah Brooks")}, QStringLiteral("4130 TIG weld porosity, IA debonding, firewall clash, and 20g/40g mounts."));
    saveFmeaSheet(pVdy, QStringLiteral("VDY-FMEA-001"), QStringLiteral("DFMEA Suspension, CNC 7075-T6 Uprights, Steering & Dual-Circuit Brakes"), QStringLiteral("DFMEA"), QStringLiteral("VehicleDynamics"), QStringLiteral("Suspension"), QStringLiteral("InReview"), {QStringLiteral("Chloe Bennett"), QStringLiteral("Daniel Carter")}, QStringLiteral("Upright fatigue, spherical bearing pull-out, steering lash, and brake bleeding."));
    saveFmeaSheet(pAer, QStringLiteral("AER-FMEA-001"), QStringLiteral("DFMEA CFRP Aerodynamics Package, Active DRS & Sidepod Ducts"), QStringLiteral("DFMEA"), QStringLiteral("Aerodynamics"), QStringLiteral("FrontWing"), QStringLiteral("Approved"), {QStringLiteral("Sofia Alvarez"), QStringLiteral("Hannah Brooks")}, QStringLiteral("DRS flap stuck open, front-wing kerb strike, diffuser deflection, and bypass air."));
    saveFmeaSheet(pFin, QStringLiteral("FIN-FMEA-001"), QStringLiteral("PFMEA Supply Chain, Critical HV Imports & Official FSAE Cost Report"), QStringLiteral("PFMEA"), QStringLiteral("Procurement"), QStringLiteral("CriticalImport"), QStringLiteral("InProgress"), {QStringLiteral("Noah Kim"), QStringLiteral("Claire Hughes")}, QStringLiteral("Customs red/yellow-channel holds, UN38.3 hazmat rejection, and eBOM mismatch."));
    saveFmeaSheet(pHr,  QStringLiteral("HR-FMEA-001"),  QStringLiteral("PFMEA ESO HV Safety Readiness, Workshop Safety & Leadership Succession"), QStringLiteral("PFMEA"), QStringLiteral("Compliance"), QStringLiteral("PeopleESO"), QStringLiteral("Approved"), {QStringLiteral("Olivia Grant"), QStringLiteral("Ethan Cole")}, QStringLiteral("Expired Class 0 gloves, single-ESO bottleneck, and trainee shop incidents."));

    const QString pImd  = pSaf + QStringLiteral("/subprojects/imd_latch");
    const QString pTsal = pSaf + QStringLiteral("/subprojects/tsal_rtds");
    const QString pIat  = pStr + QStringLiteral("/subprojects/impact_attenuator");
    const QString pStrg = pVdy + QStringLiteral("/subprojects/steering_system");
    const QString pUnd  = pAer + QStringLiteral("/subprojects/undertray_diffuser");
    const QString pEso  = pHr  + QStringLiteral("/subprojects/eso_certification");
    const QString pRec  = pHr  + QStringLiteral("/subprojects/recruitment_trainee");
    const QString pEng  = pHr  + QStringLiteral("/subprojects/hours_performance");
    const QString pBdg  = pFin + QStringLiteral("/subprojects/season_budget");
    const QString pVcl  = pCtr + QStringLiteral("/subprojects/control_loop");
    const QString pWss  = pCtr + QStringLiteral("/subprojects/wheel_steering_sensors");
    const QString pStg  = pDaq + QStringLiteral("/subprojects/strain_gauges");
    const QString pElb  = pHar + QStringLiteral("/subprojects/electrobuild");
    const QString pDsp  = pDaq + QStringLiteral("/subprojects/steering_dash");
    const QString pSus  = pDaq + QStringLiteral("/subprojects/susp_travel");

    const QList<FmeaInput> fmeaItems = {
        // ---- 7 UNMITIGATED HIGH-AP (empty recAct + Open => triggers Dashboard & Warnings!) ----
        {pPrc, QStringLiteral("PRC-FM-001"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Main HV Contactor AIR+ Coil & Contacts"), QStringLiteral("Disconnect 400V bus within <= 15 ms on SDC trip"), QStringLiteral("PRC-REQ-001"),
         QStringLiteral("Contacts weld closed or open > 15 ms (22.4 ms measured)"), QStringLiteral("400V bus stays live"), QStringLiteral("EV.6 shutdown failure"), QStringLiteral("Lethal 400V shock/arc hazard"),
         10, QStringLiteral("Safety"), QStringLiteral("Slow freewheeling diode D14 across AIR coil and inrush arc"), QStringLiteral("Magnetic flux decay lag / arc weld"), QStringLiteral("Firmware precharge timer"), 6, QStringLiteral("Boot-only aux contact poll"), 7,
         {}, QStringLiteral("Ethan Cole"), QStringLiteral("2027-01-03"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pAcc, QStringLiteral("ACC-FM-001"), QStringLiteral("TRV-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Segment 3 Inter-Cell Copper Busbar"), QStringLiteral("Carry 140 A continuous at <= 65 C and <= 4 mV drop"), QStringLiteral("ACC-REQ-002"),
         QStringLiteral("Localized thermal hotspot (78.4 C) melting UL94-V0 cell holder"), QStringLiteral("Segment 3 overheat"), QStringLiteral("Pack thermal propagation"), QStringLiteral("Thermal runaway without warning"),
         10, QStringLiteral("Safety"), QStringLiteral("Undersized 1.0 mm copper cross-section and high weld resistance"), QStringLiteral("I^2*R Joule heating"), QStringLiteral("Steady-state hand calc"), 5, QStringLiteral("NTC only on end cells"), 6,
         {}, QStringLiteral("Ryan Foster"), QStringLiteral("2027-01-02"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pFwl, QStringLiteral("FWL-FM-001"), QStringLiteral("STR-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("Al/Nomex Cockpit Firewall HVIL Pass-Through"), QStringLiteral("Seal driver cockpit from HV arc/fire per EV.4.5"), QStringLiteral("FWL-REQ-002"),
         QStringLiteral("6 mm unsealed gap from mechanical clash with Radlok HVIL"), QStringLiteral("Open breach in firewall"), QStringLiteral("Violation of EV.4.5 fire barrier"), QStringLiteral("Driver exposed to arc/smoke"),
         9, QStringLiteral("Safety"), QStringLiteral("CAD revision mismatch between accumulator flange and laser-cut firewall"), QStringLiteral("Geometric interference"), QStringLiteral("3D CAD review"), 5, QStringLiteral("Visual pre-fit check"), 6,
         {}, QStringLiteral("Daniel Carter"), QStringLiteral("2026-12-30"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pImp, QStringLiteral("IMP-FM-001"), QStringLiteral("FIN-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("International Customs Clearance (HVP800 & Cells)"), QStringLiteral("Deliver critical HV hardware ahead of pack closure"), QStringLiteral("IMP-REQ-001"),
         QStringLiteral("Yellow/red-channel customs hold delays build > 30 days"), QStringLiteral("Missing HV connectors"), QStringLiteral("Missed First Drive & Tech Inspection"), QStringLiteral("Unable to enter dynamic events"),
         8, QStringLiteral("CC"), QStringLiteral("Incomplete HTS tariff documentation and single-lot shipping"), QStringLiteral("Customs detention"), QStringLiteral("Standard freight broker"), 6, QStringLiteral("Tracking checked after arrival"), 6,
         {}, QStringLiteral("Noah Kim"), QStringLiteral("2027-01-04"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pBrk, QStringLiteral("BRK-FM-001"), QStringLiteral("VDY-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Rear Dual-Circuit Brake Line & Balance Bar"), QStringLiteral("Achieve simultaneous 4-wheel lockup <= 650 N pedal"), QStringLiteral("BRK-REQ-001"),
         QStringLiteral("Trapped air in inverted caliper prevents rear wheel lockup"), QStringLiteral("Spongy pedal / low rear pressure"), QStringLiteral("Brake Test rejection"), QStringLiteral("Extended stopping distance"),
         9, QStringLiteral("Safety"), QStringLiteral("Manual gravity bleed leaves vapor pocket in upper chamber"), QStringLiteral("Fluid compressibility"), QStringLiteral("Manual bench bleed"), 4, QStringLiteral("Static pedal feel check"), 6,
         {}, QStringLiteral("Chloe Bennett"), QStringLiteral("2027-01-26"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pAsm, QStringLiteral("ASM-FM-001"), QStringLiteral("HAR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Deutsch DT/DTM Crimp Terminals on SDC Branch"), QStringLiteral("Maintain <= 0.15 Ohm continuity under 4g track vibration"), QStringLiteral("ASM-REQ-001"),
         QStringLiteral("Under-crimped pin backs out during Endurance vibration"), QStringLiteral("Intermittent SDC open circuit"), QStringLiteral("Uncommanded HV shutdown on track"), QStringLiteral("DNF in Endurance event"),
         8, QStringLiteral("CC"), QStringLiteral("Uncalibrated generic crimper used on AWG 20 contact"), QStringLiteral("Contact fretting / pull-out"), QStringLiteral("Basic shop guide"), 6, QStringLiteral("Manual tug test"), 5,
         {}, QStringLiteral("Nathan Brooks"), QStringLiteral("2027-01-19"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pEcu, QStringLiteral("ECU-FM-001"), QStringLiteral("CTR-FMEA-001"), QStringLiteral("SWFMEA"), QStringLiteral("STM32H7 VCU CAN-FD Inverter Command Task"), QStringLiteral("Output deterministic 1 ms torque setpoints safely"), QStringLiteral("ECU-REQ-001"),
         QStringLiteral("DMA buffer overrun corrupts left/right torque split command"), QStringLiteral("Asymmetric torque spike"), QStringLiteral("Unintended yaw impulse"), QStringLiteral("Vehicle spin on corner exit"),
         9, QStringLiteral("Safety"), QStringLiteral("Shared ring buffer without critical-section lock"), QStringLiteral("ISR race condition"), QStringLiteral("Manual code review"), 4, QStringLiteral("Bench smoke test"), 6,
         {}, QStringLiteral("Owen Miller"), QStringLiteral("2027-01-04"), QStringLiteral("Open"), {}, {}, 0, 0, 0,
         {{QStringLiteral("sw_module"), QStringLiteral("vcu_can_torque_task.cpp / STM32H7_VCU_v1.3")},
          {QStringLiteral("sw_fault_type"), QStringLiteral("Concurrency / Race")},
          {QStringLiteral("integrity_level"), QStringLiteral("ASIL-D")}}},

        // ---- 18 MITIGATED & VERIFIED HIGH-AP (clear shift on Pre-Mitigation vs Residual S x O Matrix!) ----
        {pBms, QStringLiteral("BMS-FM-001"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("SWFMEA"), QStringLiteral("BMS Master + 6x LTC6813 Slaves"), QStringLiteral("Detect OV (>4.25V) / OT (>60C) and open SDC"), QStringLiteral("BMS-REQ-001"),
         QStringLiteral("MCU firmware hang masks cell over-temperature fault"), QStringLiteral("SDC remains closed during fault"), QStringLiteral("Cell thermal runaway risk"), QStringLiteral("Accumulator fire hazard"),
         10, QStringLiteral("Safety"), QStringLiteral("Single-point reliance on MCU polling loop"), QStringLiteral("Firmware deadlock"), QStringLiteral("Internal MCU watchdog"), 5, QStringLiteral("isoSPI CRC check"), 6,
         QStringLiteral("Add external TLF35584 hardware watchdog and non-programmable BMS_OK latch."), QStringLiteral("Ethan Cole"), QStringLiteral("2026-12-12"), QStringLiteral("Verified"),
         QStringLiteral("Hardware watchdog and analog latch verified in BMS-TEX-001 (142 ms OV / 185 ms OT)."), QStringLiteral("2026-12-18"), 10, 2, 2,
         {{QStringLiteral("sw_module"), QStringLiteral("bms_cell_monitor.c / BMS_MASTER_v2.1")},
          {QStringLiteral("sw_fault_type"), QStringLiteral("Timing / Deadline Miss")},
          {QStringLiteral("integrity_level"), QStringLiteral("ASIL-D")}}},
        {pImd, QStringLiteral("IMD-FM-001"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("Bender IR155-3204 IMD & Latch PCB"), QStringLiteral("Open SDC when HV isolation < 500 Ohm/V"), QStringLiteral("IMD-REQ-001"),
         QStringLiteral("Auto-reset re-energizes HV after transient moisture ground fault"), QStringLiteral("HV re-enabled with fault active"), QStringLiteral("Double-fault live chassis"), QStringLiteral("Lethal shock to driver/marshal"),
         10, QStringLiteral("Safety"), QStringLiteral("Missing non-programmable latching relay on OKHS output"), QStringLiteral("Transient recovery"), QStringLiteral("VCU polling only"), 5, QStringLiteral("Manual Megger check"), 5,
         QStringLiteral("Implement 100% hardware latching relay requiring protected manual ESO reset."), QStringLiteral("Ethan Cole"), QStringLiteral("2026-12-03"), QStringLiteral("Verified"),
         QStringLiteral("Hardware latch verified at 180 kOhm fault injection in IMD-TEX-001."), QStringLiteral("2026-12-03"), 10, 1, 2},
        {pPrc, QStringLiteral("PRC-FM-002"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Active HV Bus Discharge Resistor Bank"), QStringLiteral("Bleed HV bus < 60 V in <= 5.0 s per EV.6.6"), QStringLiteral("PRC-REQ-002"),
         QStringLiteral("Discharge resistor opens under 400V pulse overload"), QStringLiteral("HV bus stays > 60 V for > 30 s"), QStringLiteral("EV.6.6 failure / service hazard"), QStringLiteral("Residual HV shock during maintenance"),
         9, QStringLiteral("Safety"), QStringLiteral("Undersized continuous-wattage resistor without pulse margin"), QStringLiteral("Thermal open-circuit"), QStringLiteral("Average power calculation"), 5, QStringLiteral("First-cycle bench check"), 6,
         QStringLiteral("Install redundant 100W pulse-rated wirewound bank driven by fail-safe NC relay."), QStringLiteral("Ethan Cole"), QStringLiteral("2026-12-15"), QStringLiteral("Verified"),
         QStringLiteral("Verified 1.82 s discharge to < 60 V in SDC-TEX-001."), QStringLiteral("2026-12-19"), 9, 2, 2},
        {pTsal, QStringLiteral("TSAL-FM-001"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("UFMEA"), QStringLiteral("TSAL Green/Red Hardware Driver Logic"), QStringLiteral("Never show green when Vbus >= 60V or AIR welded"), QStringLiteral("TSAL-REQ-001"),
         QStringLiteral("False steady-green indication while HV bus remains > 60 V"), QStringLiteral("Misleading safe indicator"), QStringLiteral("ESO/marshal approaches live car"), QStringLiteral("Severe electrical shock hazard"),
         10, QStringLiteral("Safety"), QStringLiteral("Software-controlled LED lacking direct HV voltage sensing"), QStringLiteral("False green state"), QStringLiteral("CAN bus status byte"), 4, QStringLiteral("Visual check"), 6,
         QStringLiteral("Wire direct HV isolated comparator + AIR mirror aux contacts in fail-safe AND logic."), QStringLiteral("Ethan Cole"), QStringLiteral("2026-12-05"), QStringLiteral("Verified"),
         QStringLiteral("58 V threshold and 3.2 Hz red flash verified in TSAL-TEX-001."), QStringLiteral("2026-12-17"), 10, 1, 2,
         {{QStringLiteral("user_profile"), QStringLiteral("Track marshal & Electrical Safety Officer (ESO)")},
          {QStringLiteral("use_error_category"), QStringLiteral("Perception")},
          {QStringLiteral("use_environment"), QStringLiteral("Bright outdoor trackside sunlight & post-incident recovery")},
          {QStringLiteral("hmi_control_if"), QStringLiteral("Fail-safe hardware TSAL green/flashing-red beacon + direct HV comparator")}}},
        {pApp, QStringLiteral("APP-FM-001"), QStringLiteral("CTR-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("Dual APPS1 / APPS2 Pedal Position Sensors"), QStringLiteral("Command torque safely with <= 100 ms fault cutoff"), QStringLiteral("APP-REQ-001"),
         QStringLiteral("5V short on single sensor commands unrequested 100% torque"), QStringLiteral("Full-throttle demand without driver"), QStringLiteral("Unintended acceleration"), QStringLiteral("High-speed paddock/track collision"),
         10, QStringLiteral("Safety"), QStringLiteral("Identical sensor transfer curves sharing single 5V rail"), QStringLiteral("Common-mode short"), QStringLiteral("Basic range clamp"), 5, QStringLiteral("Functional pedal sweep"), 5,
         QStringLiteral("Deploy independent dual-slope Hall sensors (0.5-4.5V & 0.25-2.25V) + <= 100 ms cutoff."), QStringLiteral("Owen Miller"), QStringLiteral("2026-12-06"), QStringLiteral("Verified"),
         QStringLiteral("Cutoff verified at 18.2 ms in APP-TEX-001."), QStringLiteral("2026-12-17"), 10, 1, 2},
        {pHvh, QStringLiteral("HVH-FM-001"), QStringLiteral("TRV-FMEA-001"), QStringLiteral("UFMEA"), QStringLiteral("Amphenol Radlok / HVP800 HVIL Connectors"), QStringLiteral("Prevent hot-unplugging under 400V load"), QStringLiteral("HVH-REQ-002"),
         QStringLiteral("HV plug disconnected under load before AIRs open"), QStringLiteral("High-energy 400V arc flash"), QStringLiteral("Connector destruction / burns"), QStringLiteral("Operator arc-flash injury"),
         10, QStringLiteral("Safety"), QStringLiteral("HVIL pilot pins omitted from series SDC loop"), QStringLiteral("Live separation"), QStringLiteral("Warning decal only"), 4, QStringLiteral("Visual inspection"), 6,
         QStringLiteral("Wire first-break/last-make HVIL pins directly in series with 24V SDC."), QStringLiteral("Ryan Foster"), QStringLiteral("2026-12-20"), QStringLiteral("Verified"),
         QStringLiteral("Confirmed 4 mm early HVIL break in HVH-TEX-001."), QStringLiteral("2026-12-22"), 10, 1, 2,
         {{QStringLiteral("user_profile"), QStringLiteral("Pit crew ESO & HV powertrain technician (Class 0 gloved)")},
          {QStringLiteral("use_error_category"), QStringLiteral("Omission / Sequence Error")},
          {QStringLiteral("use_environment"), QStringLiteral("Paddock & tech inspection time pressure near 400V live pack")},
          {QStringLiteral("hmi_control_if"), QStringLiteral("First-break/last-make HVIL pilot pins in 24V SDC + keyed orange Radlok connector")}}},
        {pIat, QStringLiteral("IAT-FM-001"), QStringLiteral("STR-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Al 5052 Honeycomb IA & 4130 AIP Bond"), QStringLiteral("Absorb >= 7,300 J keeping <= 20g avg / <= 40g peak"), QStringLiteral("IAT-REQ-001"),
         QStringLiteral("Honeycomb shears off AIP on off-axis frontal impact"), QStringLiteral("IA detaches before crushing"), QStringLiteral("Peak deceleration > 40g"), QStringLiteral("Severe driver trauma"),
         10, QStringLiteral("Safety"), QStringLiteral("Adhesive-only bond lacking mechanical shear pins"), QStringLiteral("Adhesive peel failure"), QStringLiteral("Simplified FEA"), 4, QStringLiteral("Visual glue fillet check"), 6,
         QStringLiteral("Bond with 3M DP420 epoxy + 4 positive shear pins and certify via 300 kg Drop Test."), QStringLiteral("Daniel Carter"), QStringLiteral("2026-12-04"), QStringLiteral("Verified"),
         QStringLiteral("Drop Test passed (16.8g avg / 31.2g peak / 7,620 J) in IAT-TEX-001."), QStringLiteral("2026-12-03"), 10, 1, 2},
        {pUpr, QStringLiteral("UPR-FM-001"), QStringLiteral("VDY-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("CNC 7075-T6 Upright Brake Caliper Ear"), QStringLiteral("Carry 2.5g braking + 2.0g cornering with FoS >= 1.8"), QStringLiteral("UPR-REQ-001"),
         QStringLiteral("High-cycle fatigue crack initiates at sharp caliper lug fillet"), QStringLiteral("Caliper detachment / wheel loss"), QStringLiteral("Complete loss of braking/steering"), QStringLiteral("Severe track crash"),
         9, QStringLiteral("Safety"), QStringLiteral("Sharp R1 mm internal corner stress concentration"), QStringLiteral("High-cycle fatigue"), QStringLiteral("Static linear FEA only"), 5, QStringLiteral("Visual inspection"), 6,
         QStringLiteral("Increase fillet radii to R4 mm, run fatigue FEA (FoS 2.12), and 100% CMM + dye NDT."), QStringLiteral("Chloe Bennett"), QStringLiteral("2026-12-10"), QStringLiteral("Completed"),
         QStringLiteral("Redesigned CAD achieves FoS 2.12 and CMM plan approved."), QStringLiteral("2026-12-10"), 9, 2, 2},
        {pKin, QStringLiteral("KIN-FM-001"), QStringLiteral("VDY-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Wishbone Spherical Bearing in Bending"), QStringLiteral("Retain suspension arm under 3g kerb impact"), QStringLiteral("KIN-REQ-002"),
         QStringLiteral("Bearing pulls out of rod-end housing without capture washer"), QStringLiteral("Suspension arm separates"), QStringLiteral("Corner collapses at speed"), QStringLiteral("Loss of vehicle control"),
         9, QStringLiteral("Safety"), QStringLiteral("Missing T.6.2 oversized capture washer"), QStringLiteral("Axial bearing pull-out"), QStringLiteral("Press-fit retention only"), 4, QStringLiteral("Visual check"), 5,
         QStringLiteral("Add T.6.2 oversized stainless capture washers and Nord-Lock bolts on every joint."), QStringLiteral("Chloe Bennett"), QStringLiteral("2026-12-08"), QStringLiteral("Verified"),
         QStringLiteral("100% of suspension joints updated with positive capture washers in BOM."), QStringLiteral("2026-12-08"), 9, 1, 2},
        {pStrg, QStringLiteral("STRG-FM-001"), QStringLiteral("VDY-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Collapsible Steering Column U-Joints"), QStringLiteral("Transmit steering torque with <= 3 deg freeplay"), QStringLiteral("STRG-REQ-001"),
         QStringLiteral("Pinch-bolt loosens allowing steering shaft spline slip"), QStringLiteral("Sudden loss of steering"), QStringLiteral("Vehicle leaves track"), QStringLiteral("Severe collision risk"),
         10, QStringLiteral("Safety"), QStringLiteral("Unpinned clamping joint without through-bolt"), QStringLiteral("Vibration loosening"), QStringLiteral("Threadlocker only"), 4, QStringLiteral("Pre-session tug check"), 5,
         QStringLiteral("Machine transverse groove + Grade 10.9 through-bolt + mechanical locknut."), QStringLiteral("Chloe Bennett"), QStringLiteral("2026-12-12"), QStringLiteral("Verified"),
         QStringLiteral("Through-bolt positive retention incorporated and verified in assembly CAD."), QStringLiteral("2026-12-12"), 10, 1, 2},
        {pRwn, QStringLiteral("RWN-FM-001"), QStringLiteral("AER-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("Active Rear Wing DRS Flap & Actuator"), QStringLiteral("Close DRS automatically on braking or power loss"), QStringLiteral("RWN-REQ-001"),
         QStringLiteral("DRS flap jams open entering high-speed braking zone"), QStringLiteral("35% sudden rear downforce loss"), QStringLiteral("Snap oversteer under braking"), QStringLiteral("High-speed spin"),
         8, QStringLiteral("CC"), QStringLiteral("Servo fault without mechanical return spring"), QStringLiteral("Actuator jam / power loss"), QStringLiteral("CAN command only"), 6, QStringLiteral("Servo current telemetry"), 5,
         QStringLiteral("Design aerodynamically self-closing pivot + mechanical return spring + stop pin."), QStringLiteral("Sofia Alvarez"), QStringLiteral("2026-12-16"), QStringLiteral("Verified"),
         QStringLiteral("Fail-safe spring closure verified at 135 ms in RWN-TASK-002."), QStringLiteral("2026-12-18"), 8, 2, 2},
        {pChs, QStringLiteral("CHS-FM-001"), QStringLiteral("STR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Main Roll Hoop 4130 Tube Bend"), QStringLiteral("Protect driver head under rollover per T.3.2"), QStringLiteral("CHS-REQ-001"),
         QStringLiteral("Wall thinning > 15% during cold mandrel bending"), QStringLiteral("Reduced hoop buckling strength"), QStringLiteral("SES non-compliance"), QStringLiteral("Inadequate rollover protection"),
         10, QStringLiteral("Safety"), QStringLiteral("Tight bend radius without internal mandrel"), QStringLiteral("Outer wall thinning"), QStringLiteral("Visual check"), 4, QStringLiteral("Caliper OD check"), 6,
         QStringLiteral("Mandate CNC rotary-draw mandrel bender >= 3x OD radius + ultrasonic wall check."), QStringLiteral("Daniel Carter"), QStringLiteral("2026-12-01"), QStringLiteral("Verified"),
         QStringLiteral("Ultrasonic thickness confirmed >= 2.36 mm across all bends."), QStringLiteral("2026-12-02"), 10, 1, 2},
        {pEcu, QStringLiteral("ECU-FM-002"), QStringLiteral("CTR-FMEA-001"), QStringLiteral("SWFMEA"), QStringLiteral("STM32H7 FreeRTOS Safety Watchdog"), QStringLiteral("Reset VCU and cut inverter enable <= 25 ms on stall"), QStringLiteral("ECU-REQ-002"),
         QStringLiteral("Firmware infinite loop freezes last nonzero torque command"), QStringLiteral("Inverter holds stale torque"), QStringLiteral("Uncommanded acceleration"), QStringLiteral("Loss of driver control"),
         10, QStringLiteral("Safety"), QStringLiteral("Reliance on internal watchdog alone"), QStringLiteral("Clock/software lockup"), QStringLiteral("Internal IWDG"), 4, QStringLiteral("Bench fault check"), 5,
         QStringLiteral("Deploy external Infineon TLF35584 window watchdog wired to inverter hardware enable."), QStringLiteral("Owen Miller"), QStringLiteral("2026-12-03"), QStringLiteral("Verified"),
         QStringLiteral("Watchdog cutoff measured at 14.5 ms in ECU-TC-002 / ECU-TEX-001."), QStringLiteral("2026-12-16"), 10, 1, 2,
         {{QStringLiteral("sw_module"), QStringLiteral("rtos_safety_watchdog.cpp / STM32H7_VCU_v1.3")},
          {QStringLiteral("sw_fault_type"), QStringLiteral("Timing / Deadline Miss")},
          {QStringLiteral("integrity_level"), QStringLiteral("ASIL-D")}}},
        {pMot, QStringLiteral("MOT-FM-001"), QStringLiteral("TRV-FMEA-001"), QStringLiteral("SWFMEA"), QStringLiteral("Dual SiC Inverter 80 kW Power Limiter"), QStringLiteral("Cap battery output <= 80.0 kW per EV.2.2"), QStringLiteral("MOT-REQ-001"),
         QStringLiteral("Peak current transient exceeds 80 kW on launch"), QStringLiteral("Energy meter flags EV.2.2 fault"), QStringLiteral("Run disqualified in Acceleration"), QStringLiteral("Loss of competition points"),
         8, QStringLiteral("CC"), QStringLiteral("Open-loop torque limit without real-time Vbus*Ibus feedback"), QStringLiteral("Voltage sag / overshoot"), QStringLiteral("Static torque lookup table"), 6, QStringLiteral("Post-run log review"), 5,
         QStringLiteral("Implement 1 kHz closed-loop Vbus*Ibus power limiter capped at 79.5 kW + inverter HW clamp."), QStringLiteral("Ryan Foster"), QStringLiteral("2026-12-18"), QStringLiteral("Completed"),
         QStringLiteral("Closed-loop 79.5 kW limiter implemented in VCL-TASK-003."), QStringLiteral("2026-12-18"), 8, 2, 2,
         {{QStringLiteral("sw_module"), QStringLiteral("power_limiter_ctrl.cpp / VCU_VCL_v1.2")},
          {QStringLiteral("sw_fault_type"), QStringLiteral("Logic / Algorithm")},
          {QStringLiteral("integrity_level"), QStringLiteral("ASIL-B")}}},
        {pBms, QStringLiteral("BMS-FM-002"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("LTC6813 isoSPI Transformer Daisy-Chain"), QStringLiteral("Report cell voltages reliably under 20 kHz SiC EMI"), QStringLiteral("BMS-REQ-002"),
         QStringLiteral("Inverter common-mode EMI induces isoSPI CRC drop"), QStringLiteral("False BMS communication fault"), QStringLiteral("Nuisance HV shutdown on track"), QStringLiteral("DNF in dynamic event"),
         8, QStringLiteral("CC"), QStringLiteral("Unfiltered isoSPI lines routed near HV busbars"), QStringLiteral("Common-mode EMI coupling"), QStringLiteral("Twisted pair only"), 6, QStringLiteral("Packet error counter"), 4,
         QStringLiteral("Add Wurth common-mode chokes + shielded twisted isoSPI cable (resolved BMS-DEF-001)."), QStringLiteral("Ethan Cole"), QStringLiteral("2026-12-09"), QStringLiteral("Verified"),
         QStringLiteral("Zero isoSPI CRC errors under 20 kHz switching bench load."), QStringLiteral("2026-12-09"), 8, 2, 2},
        {pEso, QStringLiteral("ESO-FM-001"), QStringLiteral("HR-FMEA-001"), QStringLiteral("UFMEA"), QStringLiteral("Class 0 1,000V Insulated HV Gloves"), QStringLiteral("Protect ESO hands during live 400V pack work"), QStringLiteral("ESO-REQ-002"),
         QStringLiteral("Pinhole puncture or expired dielectric test fails under 400V"), QStringLiteral("Loss of hand insulation"), QStringLiteral("Electric shock during pack service"), QStringLiteral("Severe ESO injury"),
         10, QStringLiteral("Safety"), QStringLiteral("Gloves stored without leather protectors or missed 6-month recert"), QStringLiteral("Mechanical puncture / ozone aging"), QStringLiteral("Visual check"), 4, QStringLiteral("Pre-use air-roll check"), 5,
         QStringLiteral("Enforce leather over-gloves, pre-use air inflation test, and tracked 6-month dielectric recert."), QStringLiteral("Olivia Grant"), QStringLiteral("2026-12-04"), QStringLiteral("Verified"),
         QStringLiteral("All 4 ESO kits certified through Dec 2027 (ESO-TEX-001)."), QStringLiteral("2026-12-20"), 10, 1, 2,
         {{QStringLiteral("user_profile"), QStringLiteral("Certified Electrical Safety Officer (ESO)")},
          {QStringLiteral("use_error_category"), QStringLiteral("Omission / Sequence Error")},
          {QStringLiteral("use_environment"), QStringLiteral("400V HV accumulator workshop & competition paddock")},
          {QStringLiteral("hmi_control_if"), QStringLiteral("Leather over-gloves, pre-use air-roll SOP card, 6-month dielectric recert tag")}}},
        {pBrk, QStringLiteral("BRK-FM-002"), QStringLiteral("VDY-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("7075-T6 Brake Pedal & Balance Bar Clevis"), QStringLiteral("Withstand 2,000 N panic braking per T.7.2"), QStringLiteral("BRK-REQ-002"),
         QStringLiteral("Pedal arm yields or clevis pins shear under panic stop"), QStringLiteral("Brake pedal collapses to stop"), QStringLiteral("Complete loss of mechanical braking"), QStringLiteral("Severe crash"),
         10, QStringLiteral("Safety"), QStringLiteral("Undersized pedal web thickness around balance bar bore"), QStringLiteral("Plastic yield / shear"), QStringLiteral("Hand calc only"), 4, QStringLiteral("Visual inspection"), 5,
         QStringLiteral("Run nonlinear FEA + 2,200 N physical proof-load test (BRK-TASK-003)."), QStringLiteral("Chloe Bennett"), QStringLiteral("2026-12-09"), QStringLiteral("Verified"),
         QStringLiteral("Sustained 2,200 N proof load with zero permanent set."), QStringLiteral("2026-12-09"), 10, 1, 1},
        {pFwl, QStringLiteral("FWL-FM-002"), QStringLiteral("STR-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("8x M8 Grade 10.9 Accumulator Mounting Tabs"), QStringLiteral("Retain 48 kg HV pack under 20g/20g/40g (EV.5.5)"), QStringLiteral("FWL-REQ-001"),
         QStringLiteral("Mounting bolt tears out of thin tab in 40g vertical drop"), QStringLiteral("HV pack shifts inside frame"), QStringLiteral("HV cables shear / short circuit"), QStringLiteral("Fire/shock after impact"),
         10, QStringLiteral("Safety"), QStringLiteral("Single-shear 2 mm tab without gusseting"), QStringLiteral("Tear-out shear failure"), QStringLiteral("Basic bolt shear calc"), 4, QStringLiteral("Visual check"), 5,
         QStringLiteral("Redesign as double-shear 3 mm 4130 gusseted clevises with Grade 10.9 bolts (FoS 2.18)."), QStringLiteral("Daniel Carter"), QStringLiteral("2026-12-08"), QStringLiteral("Verified"),
         QStringLiteral("Verified FoS 2.18 in SES and ANSYS nonlinear contact analysis."), QStringLiteral("2026-12-08"), 10, 1, 2},

        // ---- 17 MEDIUM-AP ITEMS ----
        {pBspd, QStringLiteral("BSPD-FM-001"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Analog BSPD 500 ms RC Delay Network"), QStringLiteral("Trip SDC <= 500 ms on simultaneous brake + >5 kW"), QStringLiteral("BSPD-REQ-001"),
         QStringLiteral("Electrolytic capacitor thermal drift pushes trip to 512 ms"), QStringLiteral("Exceeds 500 ms EV.4.8 rule"), QStringLiteral("Tech Inspection rework delay"), QStringLiteral("Delayed track release"),
         7, QStringLiteral("SC"), QStringLiteral("+/- 20% electrolytic capacitor temperature sensitivity"), QStringLiteral("Capacitance drift"), QStringLiteral("Nominal SPICE sim"), 4, QStringLiteral("23 C bench timing check"), 5,
         QStringLiteral("Swap to 1% NP0/C0G capacitors and calibrate nominal trip to 430 ms (BSPD-BUG-001)."), QStringLiteral("Ethan Cole"), QStringLiteral("2026-12-28"), QStringLiteral("InProgress"), {}, {}, 0, 0, 0},
        {pMot, QStringLiteral("MOT-FM-002"), QStringLiteral("TRV-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Distilled-Water Cooling Loop & Fittings"), QStringLiteral("Hold T_inv <= 65 C across 22 km Endurance"), QStringLiteral("MOT-REQ-002"),
         QStringLiteral("Air lock or hose clamp weep reduces flow below 10 L/min"), QStringLiteral("Inverter temp climbs > 65 C"), QStringLiteral("Thermal power derating"), QStringLiteral("Slower Endurance laps / DNF"),
         7, QStringLiteral("SC"), QStringLiteral("Worm-gear clamps and missing high-point swirl pot"), QStringLiteral("Cavitation / coolant leak"), QStringLiteral("Visual fill check"), 4, QStringLiteral("Inverter NTC telemetry"), 4,
         QStringLiteral("Use AN-10 crimped fittings, high-point swirl bleed pot, and 1.5-bar leak test."), QStringLiteral("Ryan Foster"), QStringLiteral("2027-01-24"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pAsm, QStringLiteral("ASM-FM-002"), QStringLiteral("HAR-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("Shielded CAN-FD 1 Mbps Trunk"), QStringLiteral("Deliver zero-error frames near 400V inverter"), QStringLiteral("ASM-REQ-003"),
         QStringLiteral("SiC switching EMI induces Bus-Off on CAN1-PT"), QStringLiteral("CAN error counter overflows"), QStringLiteral("VCU enters limp mode"), QStringLiteral("Momentary loss of drive"),
         7, QStringLiteral("SC"), QStringLiteral("Parallel routing < 50 mm from HV cables"), QStringLiteral("Inductive EMI coupling"), QStringLiteral("Twisted pair"), 3, QStringLiteral("Error frame logging"), 5,
         QStringLiteral("Enforce >= 100 mm HV separation and single-point shield ground (verified ASM-TEX-002)."), QStringLiteral("Nathan Brooks"), QStringLiteral("2026-12-19"), QStringLiteral("Verified"),
         QStringLiteral("Zero error frames over 100k packets in ASM-TEX-002."), QStringLiteral("2026-12-19"), 7, 2, 2},
        {pJig, QStringLiteral("JIG-FM-001"), QStringLiteral("STR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("SAE 4130 TIG Structural Cluster Welds"), QStringLiteral("Hold +/- 0.5 mm pickup accuracy with zero cracks"), QStringLiteral("JIG-REQ-002"),
         QStringLiteral("Lack of fusion or porosity at rear suspension node"), QStringLiteral("Premature weld fatigue crack"), QStringLiteral("Loss of rear alignment"), QStringLiteral("Black-flagged during event"),
         8, QStringLiteral("CC"), QStringLiteral("Contaminated tube notch or inadequate argon coverage"), QStringLiteral("Weld porosity / crack"), QStringLiteral("Qualified welder"), 3, QStringLiteral("Visual bead inspection"), 5,
         QStringLiteral("Acetone-clean all joints, enforce AWS D17.1 procedure, and 100% dye-penetrant NDT."), QStringLiteral("Daniel Carter"), QStringLiteral("2027-01-15"), QStringLiteral("InProgress"), {}, {}, 0, 0, 0},
        {pFwn, QStringLiteral("FWN-FM-001"), QStringLiteral("AER-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Multi-Element CFRP Front Wing Spar"), QStringLiteral("Generate >= 440 N with <= 10 mm tip deflection"), QStringLiteral("FWN-REQ-002"),
         QStringLiteral("Kerb contact delaminates lower mainplane skin"), QStringLiteral("Wing tip rubs asphalt"), QStringLiteral("Loss of front downforce / debris"), QStringLiteral("Mechanical black flag"),
         6, QStringLiteral("SC"), QStringLiteral("Tight 0.6 mm stiffness margin (9.4 mm @ 200 N)"), QStringLiteral("Core shear / abrasion"), QStringLiteral("Laminate FEA"), 4, QStringLiteral("200 N static tip load"), 5,
         QStringLiteral("Add 1 ply 300 gsm UD carbon spar cap + sacrificial Delrin skid blocks (FWN-DEF-001)."), QStringLiteral("Sofia Alvarez"), QStringLiteral("2027-01-16"), QStringLiteral("InProgress"), {}, {}, 0, 0, 0},
        {pCst, QStringLiteral("CST-FM-001"), QStringLiteral("FIN-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Official FSAE Cost Report & eBOM"), QStringLiteral("Match 100% of physical car parts <= $28,000"), QStringLiteral("CST-REQ-001"),
         QStringLiteral("Late shop bracket missing from submitted Cost Report"), QStringLiteral("Missing-part judging penalty"), QStringLiteral("Drop in Cost Event ranking"), QStringLiteral("Lost overall points"),
         6, QStringLiteral("SC"), QStringLiteral("Post-CDR hardware changes bypassing ECR process"), QStringLiteral("CAD-to-eBOM drift"), QStringLiteral("Monthly spreadsheet audit"), 5, QStringLiteral("Pre-travel review"), 6,
         QStringLiteral("Mandate linked ECR for post-CDR edits and run 25-part physical audit (CST-TC-001)."), QStringLiteral("Noah Kim"), QStringLiteral("2027-02-16"), QStringLiteral("InProgress"), {}, {}, 0, 0, 0},
        {pWss, QStringLiteral("WSS-FM-001"), QStringLiteral("CTR-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("4x Hall Wheel Speed Sensors & Tone Rings"), QStringLiteral("Report 4-wheel speed within <= 0.5% error"), QStringLiteral("WSS-REQ-001"),
         QStringLiteral("Thermal expansion widens air gap causing missed pulses"), QStringLiteral("Spiky wheel slip signal"), QStringLiteral("False traction control cut"), QStringLiteral("Sluggish corner exit"),
         7, QStringLiteral("SC"), QStringLiteral("Flexible aluminum bracket deflects near hot brake rotor"), QStringLiteral("Air-gap drift > 2.5 mm"), QStringLiteral("Feeler gauge setup"), 3, QStringLiteral("Startup spin check"), 5,
         QStringLiteral("Machine rigid 7075-T6 sensor boss + 20 ms signal-dropout fallback to 50/50 torque."), QStringLiteral("Owen Miller"), QStringLiteral("2027-01-22"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pVcl, QStringLiteral("VCL-FM-001"), QStringLiteral("CTR-FMEA-001"), QStringLiteral("SWFMEA"), QStringLiteral("Yaw-Rate Torque Vectoring Controller"), QStringLiteral("Improve cornering agility without instability"), QStringLiteral("VCL-REQ-001"),
         QStringLiteral("Over-aggressive yaw gain induces oscillation in slalom"), QStringLiteral("Steering feel becomes twitchy"), QStringLiteral("Driver loses confidence"), QStringLiteral("Slower Autocross times"),
         7, QStringLiteral("SC"), QStringLiteral("Mismatch between simulated and wet-track tire friction"), QStringLiteral("Excessive derivative gain"), QStringLiteral("Simulink MIL/SIL"), 3, QStringLiteral("Skidpad track tuning"), 4,
         QStringLiteral("Add steering-wheel TV gain dial (0–100%) and yaw-rate saturation clamp."), QStringLiteral("Owen Miller"), QStringLiteral("2027-02-18"), QStringLiteral("Open"), {}, {}, 0, 0, 0,
         {{QStringLiteral("sw_module"), QStringLiteral("yaw_torque_vectoring.cpp / STM32H7_VCU_v1.3")},
          {QStringLiteral("sw_fault_type"), QStringLiteral("Configuration / Calibration")},
          {QStringLiteral("integrity_level"), QStringLiteral("ASIL-B")}}},
        {pStg, QStringLiteral("STG-FM-001"), QStringLiteral("DAQ-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Pushrod Full-Bridge Strain Gauges"), QStringLiteral("Measure aero downforce loads within <= 15 N"), QStringLiteral("STG-REQ-001"),
         QStringLiteral("Moisture ingress shifts Wheatstone bridge zero point"), QStringLiteral("Invalid aero load reading"), QStringLiteral("Biased CFD correlation"), QStringLiteral("Wasted track session"),
         5, QStringLiteral("SC"), QStringLiteral("Incomplete silicone encapsulation over solder tabs"), QStringLiteral("Shunt leakage resistance"), QStringLiteral("RTV silicone coat"), 4, QStringLiteral("Pre-run zero offset check"), 4,
         QStringLiteral("Apply M-Coat D polyurethane + butyl rubber moisture barrier and check zero pre-run."), QStringLiteral("Maya Lin"), QStringLiteral("2027-01-26"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pCon, QStringLiteral("CON-FM-001"), QStringLiteral("HAR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("External LV Bulkhead Connectors"), QStringLiteral("Prevent water ingress during FSAE Rain Test"), QStringLiteral("CON-REQ-001"),
         QStringLiteral("Missing cavity seal plug allows Rain Test water entry"), QStringLiteral("LV 24V / CAN short circuit"), QStringLiteral("IMD or LV fuse trip in Rain Test"), QStringLiteral("Failed Rain Test inspection"),
         7, QStringLiteral("SC"), QStringLiteral("Unplugged spare cavities left open on DT12 bulkhead"), QStringLiteral("Water wicking"), QStringLiteral("Visual check"), 3, QStringLiteral("Continuity check"), 5,
         QStringLiteral("Upgrade to IP68 seals with CPA locks and 100% spare-cavity plug checklist (CON-ECR-001)."), QStringLiteral("Nathan Brooks"), QStringLiteral("2026-12-30"), QStringLiteral("InProgress"), {}, {}, 0, 0, 0},
        {pFrb, QStringLiteral("FRB-FM-001"), QStringLiteral("HAR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("1:1 Formboard Branch Length Geometry"), QStringLiteral("Match 3D CAD harness lengths within +/- 10 mm"), QStringLiteral("FRB-REQ-001"),
         QStringLiteral("Plot scaling error shortens rear wheel-sensor branches"), QStringLiteral("Harness branch 40 mm too short"), QStringLiteral("Re-splicing required on car"), QStringLiteral("3-day integration delay"),
         6, QStringLiteral("SC"), QStringLiteral("Plotter fit-to-page scaling enabled during 1:1 print"), QStringLiteral("Dimensional scaling error"), QStringLiteral("Plotter settings"), 4, QStringLiteral("Tape-measure check"), 4,
         QStringLiteral("Add 500 mm calibration scale bar on formboard plot and verify before nailing pegs."), QStringLiteral("Nathan Brooks"), QStringLiteral("2026-12-27"), QStringLiteral("InProgress"), {}, {}, 0, 0, 0},
        {pUnd, QStringLiteral("UND-FM-001"), QStringLiteral("AER-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("CFRP/Divinycell Undertray & Diffuser"), QStringLiteral("Support 400 N load with <= 10 mm deflection"), QStringLiteral("UND-REQ-002"),
         QStringLiteral("Vacuum-bag resin starvation causes core-to-skin void"), QStringLiteral("Soft spot on floor tunnel"), QStringLiteral("Floor exceeds 10 mm deflection"), QStringLiteral("Tech Inspection reinforcement needed"),
         6, QStringLiteral("SC"), QStringLiteral("Vacuum leak during infusion cure cycle"), QStringLiteral("Interlaminar void"), QStringLiteral("Vacuum drop test"), 4, QStringLiteral("Coin-tap inspection"), 5,
         QStringLiteral("Require 15-min vacuum drop test (< 5 mbar loss) prior to resin infusion + 400 N proof."), QStringLiteral("Sofia Alvarez"), QStringLiteral("2027-01-26"), QStringLiteral("Open"), {}, {}, 0, 0, 0},
        {pSdc, QStringLiteral("SDC-FM-001"), QStringLiteral("SAF-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("Inertia Switch Mounting Orientation"), QStringLiteral("Trip SDC on > 8g longitudinal/lateral crash"), QStringLiteral("SDC-REQ-001"),
         QStringLiteral("Kerb vibration false-trips inertia switch during Autocross"), QStringLiteral("Sudden HV shutdown over kerb"), QStringLiteral("Loss of power mid-lap"), QStringLiteral("DNF / time penalty"),
         7, QStringLiteral("SC"), QStringLiteral("Mounted on flexible thin-gauge sheet bracket amplifying resonance"), QStringLiteral("Structural resonance"), QStringLiteral("Standard bracket"), 3, QStringLiteral("Bench tap check"), 4,
         QStringLiteral("Bolt rigidly to primary 4130 frame gusset near CG per manufacturer orientation spec."), QStringLiteral("Ethan Cole"), QStringLiteral("2026-12-29"), QStringLiteral("Completed"),
         QStringLiteral("Rigid gusset mount welded on main hoop crossmember."), QStringLiteral("2026-12-18"), 7, 1, 2},
        {pImp, QStringLiteral("IMP-FM-002"), QStringLiteral("FIN-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Lithium-Ion Cell Air Freight (UN38.3)"), QStringLiteral("Deliver Molicel P45B cells on schedule"), QStringLiteral("IMP-REQ-002"),
         QStringLiteral("Carrier rejects cell shipment for missing UN38.3 summary"), QStringLiteral("2-week freight re-booking"), QStringLiteral("Accumulator assembly slips"), QStringLiteral("Compressed track test window"),
         7, QStringLiteral("SC"), QStringLiteral("Supplier omits UN38.3 sheet from hazmat airway bill"), QStringLiteral("Hazmat paperwork rejection"), QStringLiteral("Distributor email check"), 3, QStringLiteral("Pre-ship doc review"), 4,
         QStringLiteral("Require UN38.3 PDF verification before wire payment and maintain 10% cell spares."), QStringLiteral("Noah Kim"), QStringLiteral("2026-12-20"), QStringLiteral("Verified"),
         QStringLiteral("UN38.3 verified and 420 Molicel P45B cells received on site."), QStringLiteral("2026-12-10"), 7, 1, 2},
        {pEso, QStringLiteral("ESO-FM-002"), QStringLiteral("HR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("ESO Coverage Roster at Competition"), QStringLiteral("Keep >= 2 ESOs present during all HV operations"), QStringLiteral("ESO-REQ-001"),
         QStringLiteral("Illness or exam conflict leaves only 1 ESO available"), QStringLiteral("HV work halted by rules"), QStringLiteral("Missed Tech Inspection slot"), QStringLiteral("Lost dynamic runs"),
         7, QStringLiteral("CC"), QStringLiteral("Certifying only the minimum 2 required ESOs"), QStringLiteral("Single-point staffing risk"), QStringLiteral("2 ESO roster"), 3, QStringLiteral("Pre-travel check"), 4,
         QStringLiteral("Certify 4 full ESOs (2x redundancy) across Electrical and Mechanical leads."), QStringLiteral("Olivia Grant"), QStringLiteral("2026-12-27"), QStringLiteral("InProgress"), {}, {}, 0, 0, 0},
        {pRec, QStringLiteral("REC-FM-001"), QStringLiteral("HR-FMEA-001"), QStringLiteral("UFMEA"), QStringLiteral("Trainee Machine Shop & Epoxy Safety"), QStringLiteral("Zero workshop injuries during build season"), QStringLiteral("REC-REQ-002"),
         QStringLiteral("Uncertified trainee operates mill or mixes epoxy without PPE"), QStringLiteral("Minor cut or dermal irritation"), QStringLiteral("Lab suspension by faculty"), QStringLiteral("Workshop downtime"),
         7, QStringLiteral("Safety"), QStringLiteral("Informal buddy sign-off without badge tracking"), QStringLiteral("Process bypass"), QStringLiteral("Orientation talk"), 3, QStringLiteral("Shop lead spot-check"), 4,
         QStringLiteral("Enforce QR-coded safety badge log and supervised first-use sign-off (REC-TASK-003)."), QStringLiteral("Olivia Grant"), QStringLiteral("2026-11-20"), QStringLiteral("Verified"),
         QStringLiteral("100% of 22 trainees certified and badge-logged."), QStringLiteral("2026-11-20"), 7, 1, 2,
         {{QStringLiteral("user_profile"), QStringLiteral("First-season FSAE engineering trainee")},
          {QStringLiteral("use_error_category"), QStringLiteral("Foreseeable Misuse")},
          {QStringLiteral("use_environment"), QStringLiteral("University machine shop & composites layup room under deadline pressure")},
          {QStringLiteral("hmi_control_if"), QStringLiteral("QR-coded safety badge lock, machine PPE placard, supervised first-use sign-off")}}},
        {pDsp, QStringLiteral("DSP-FM-001"), QStringLiteral("DAQ-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Steering Wheel Coiled Umbilical Cable"), QStringLiteral("Maintain CAN2-DAQ & 24V power across +/- 120 deg"), QStringLiteral("DSP-REQ-003"),
         QStringLiteral("Conductor fatigue breaks CAN line after 5,000 turns"), QStringLiteral("Steering dash blanks out"), QStringLiteral("Driver loses SoC/DRS display"), QStringLiteral("Reduced situational awareness"),
         6, QStringLiteral("SC"), QStringLiteral("Standard PVC wire instead of high-flex silicone coiled cable"), QStringLiteral("Cyclic flex fatigue"), QStringLiteral("Bench rotation check"), 4, QStringLiteral("Heartbeat LED"), 4,
         QStringLiteral("Specify high-flex 19-strand tinned copper coiled umbilical with Deutsch AS16 strain relief."), QStringLiteral("Maya Lin"), QStringLiteral("2027-01-16"), QStringLiteral("Open"), {}, {}, 0, 0, 0},

        // ---- 12 LOW-AP ITEMS (Completed / Verified across subsystems) ----
        {pLog, QStringLiteral("LOG-FM-001"), QStringLiteral("DAQ-FMEA-001"), QStringLiteral("SWFMEA"), QStringLiteral("Industrial microSD Card in CAN-FD Logger"), QStringLiteral("Log 1 kHz MDF4 files losslessly"), QStringLiteral("LOG-REQ-002"),
         QStringLiteral("Filesystem corruption on sudden 24V main switch off"), QStringLiteral("Last track session unreadable"), QStringLiteral("Lost tuning dataset"), QStringLiteral("Re-run track test"),
         4, QStringLiteral("None"), QStringLiteral("24V cut during flash write block"), QStringLiteral("Write interruption"), QStringLiteral("5 s periodic flush"), 3, QStringLiteral("SD status LED"), 3,
         QStringLiteral("Add 2.7V/5F supercapacitor hold-up with voltage-drop safe-flush ISR."), QStringLiteral("Maya Lin"), QStringLiteral("2026-12-18"), QStringLiteral("Verified"),
         QStringLiteral("Passed 5/5 abrupt power cuts in LOG-TC-002."), QStringLiteral("2026-12-20"), 4, 1, 2,
         {{QStringLiteral("sw_module"), QStringLiteral("mdf4_sd_logger.cpp / DAQ_LOGGER_v1.1")},
          {QStringLiteral("sw_fault_type"), QStringLiteral("Logic / Algorithm")},
          {QStringLiteral("integrity_level"), QStringLiteral("QM")}}},
        {pTel, QStringLiteral("TEL-FM-001"), QStringLiteral("DAQ-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("915 MHz RF Telemetry Antenna Placement"), QStringLiteral("Stream pit-wall telemetry over 1.5 km"), QStringLiteral("TEL-REQ-001"),
         QStringLiteral("Carbon roll-hoop shadows RF signal at far end of track"), QStringLiteral("1.4% packet drop"), QStringLiteral("Brief pit dashboard freeze"), QStringLiteral("Minor (SD records 100% locally)"),
         3, QStringLiteral("None"), QStringLiteral("Low-gain antenna mounted flush to CFRP"), QStringLiteral("RF attenuation"), QStringLiteral("Campus range test"), 3, QStringLiteral("RSSI monitor"), 2,
         QStringLiteral("Mount 5 dBi dipole on 120 mm fiberglass mast above roll hoop (TEL-DEF-001)."), QStringLiteral("Maya Lin"), QStringLiteral("2027-01-02"), QStringLiteral("Completed"),
         QStringLiteral("Fiberglass mast and 5 dBi antenna procured."), QStringLiteral("2026-12-22"), 3, 2, 2},
        {pElb, QStringLiteral("ELB-FM-001"), QStringLiteral("HAR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Brady Heat-Shrink Connector Labels"), QStringLiteral("Enable rapid trackside fault tracing"), QStringLiteral("CON-REQ-003"),
         QStringLiteral("Adhesive label peels off near brake fluid/heat"), QStringLiteral("Unlabeled harness branch"), QStringLiteral("Longer paddock troubleshooting"), QStringLiteral("Minor convenience loss"),
         3, QStringLiteral("None"), QStringLiteral("Paper sticker used instead of printable heat-shrink sleeve"), QStringLiteral("Adhesive degradation"), QStringLiteral("Thermal printer"), 2, QStringLiteral("Visual checklist"), 3,
         QStringLiteral("Standardize Brady PermaSleeve oil-resistant heat-shrink markers."), QStringLiteral("Nathan Brooks"), QStringLiteral("2027-01-23"), QStringLiteral("Completed"),
         QStringLiteral("PermaSleeve stock received in shop."), QStringLiteral("2026-12-15"), 3, 1, 2},
        {pSdp, QStringLiteral("SDP-FM-001"), QStringLiteral("AER-FMEA-001"), QStringLiteral("SFMEA"), QStringLiteral("Sidepod-to-Radiator Foam Perimeter Seal"), QStringLiteral("Force >= 0.45 kg/s through radiator core"), QStringLiteral("SDP-REQ-002"),
         QStringLiteral("Gap around core lets cooling air bypass radiator"), QStringLiteral("Coolant Delta-T rises 3 C"), QStringLiteral("Radiator fan duty increases"), QStringLiteral("Slight LV battery draw"),
         4, QStringLiteral("SC"), QStringLiteral("Tolerance gap between CFRP shroud and aluminum tank"), QStringLiteral("Airflow bypass"), QStringLiteral("Manual trim"), 3, QStringLiteral("Smoke wand check"), 3,
         QStringLiteral("Bond closed-cell EPDM perimeter seal strip around both radiator cores."), QStringLiteral("Sofia Alvarez"), QStringLiteral("2026-12-28"), QStringLiteral("Completed"),
         QStringLiteral("EPDM seal specification integrated into sidepod CAD."), QStringLiteral("2026-12-20"), 4, 1, 2},
        {pCfd, QStringLiteral("CFD-FM-001"), QStringLiteral("AER-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("16-Probe Pitot Wake Survey Rake"), QStringLiteral("Measure front-wing wake velocity profile"), QStringLiteral("CFD-REQ-003"),
         QStringLiteral("Track dust clogs static port on single Pitot tube"), QStringLiteral("Single channel pressure bias"), QStringLiteral("Noisy wake contour plot"), QStringLiteral("Repeat 1 coastdown pass"),
         2, QStringLiteral("None"), QStringLiteral("Stored unprotected in trailer"), QStringLiteral("Particulate blockage"), QStringLiteral("Pre-run checklist"), 2, QStringLiteral("Stationary zero check"), 2,
         QStringLiteral("Fit bright red silicone probe caps and run pre-session zero verification."), QStringLiteral("Sofia Alvarez"), QStringLiteral("2027-01-30"), QStringLiteral("Completed"),
         QStringLiteral("Added probe-cap step to Track Test SOP."), QStringLiteral("2026-12-18"), 2, 1, 2},
        {pBdg, QStringLiteral("BDG-FM-001"), QStringLiteral("FIN-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Monthly Grant Invoice Reconciliation"), QStringLiteral("Maintain 100% auditable receipts by day 5"), QStringLiteral("BDG-REQ-002"),
         QStringLiteral("Missing itemized receipt delays member reimbursement"), QStringLiteral("Month-end ledger variance"), QStringLiteral("University grant disbursement lag"), QStringLiteral("Minor admin rework"),
         4, QStringLiteral("None"), QStringLiteral("Paper receipt misplaced after hardware store run"), QStringLiteral("Admin error"), QStringLiteral("Expense form"), 2, QStringLiteral("Monthly audit"), 2,
         QStringLiteral("Require instant mobile receipt upload on digital PO portal before payout."), QStringLiteral("Noah Kim"), QStringLiteral("2026-12-22"), QStringLiteral("Verified"),
         QStringLiteral("100% invoice match achieved for Nov–Dec closeout."), QStringLiteral("2026-12-22"), 4, 1, 1},
        {pEng, QStringLiteral("ENG-FM-001"), QStringLiteral("HR-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Subsystem Lead Knowledge Handover"), QStringLiteral("Retain engineering continuity across seasons"), QStringLiteral("ENG-REQ-002"),
         QStringLiteral("Graduating lead leaves without documented calibration SOPs"), QStringLiteral("Tribal knowledge loss"), QStringLiteral("Slower 2028 ramp-up"), QStringLiteral("Repeated debugging"),
         4, QStringLiteral("None"), QStringLiteral("Deferred Wiki documentation during finals week"), QStringLiteral("Documentation lag"), QStringLiteral("End-of-year retro"), 3, QStringLiteral("Wiki page audit"), 3,
         QStringLiteral("Enforce 60-day shadowing pairs and live per-project Wiki index updates."), QStringLiteral("Olivia Grant"), QStringLiteral("2027-02-20"), QStringLiteral("Completed"),
         QStringLiteral("All 46 leaf projects now maintain active Wiki engineering pages."), QStringLiteral("2026-12-24"), 4, 1, 2},
        {pSus, QStringLiteral("SUS-FM-001"), QStringLiteral("DAQ-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Linear Damper Travel Potentiometer Rod Ends"), QStringLiteral("Track damper stroke without shaft binding"), QStringLiteral("SUS-REQ-002"),
         QStringLiteral("Rigid bolt mount bends potentiometer wiper shaft"), QStringLiteral("Noisy ride-height trace"), QStringLiteral("Biased aero rake calculation"), QStringLiteral("Swap spare sensor"),
         4, QStringLiteral("None"), QStringLiteral("Misaligned clevis over full 60 mm stroke"), QStringLiteral("Lateral shaft bending"), QStringLiteral("CAD stroke sweep"), 2, QStringLiteral("Manual jounce sweep"), 3,
         QStringLiteral("Mount all 4 linear pots with M4 spherical rod ends."), QStringLiteral("Maya Lin"), QStringLiteral("2027-01-24"), QStringLiteral("Completed"),
         QStringLiteral("M4 spherical rod ends added to standard mounting kit."), QStringLiteral("2026-12-16"), 4, 1, 2},
        {pTrk, QStringLiteral("TRK-FM-001"), QStringLiteral("DAQ-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("20 Hz GNSS Ceramic Patch Antenna"), QStringLiteral("Maintain 20 Hz RTK/EKF track lock"), QStringLiteral("TRK-REQ-001"),
         QStringLiteral("Multipath reflection near grandstands degrades lock"), QStringLiteral("Position jitter 1.5 m"), QStringLiteral("Slight racing-line offset"), QStringLiteral("Minimal (IMU bridges gap)"),
         3, QStringLiteral("None"), QStringLiteral("No aluminum ground plane beneath patch antenna"), QStringLiteral("Multipath interference"), QStringLiteral("EKF IMU fusion"), 2, QStringLiteral("HDOP telemetry flag"), 2,
         QStringLiteral("Bond 80x80 mm aluminum ground plane beneath nosecone patch antenna."), QStringLiteral("Maya Lin"), QStringLiteral("2026-12-14"), QStringLiteral("Verified"),
         QStringLiteral("Confirmed <= 0.4 m path accuracy in TRK-TEX-001."), QStringLiteral("2026-12-14"), 3, 1, 2},
        {pUpr, QStringLiteral("UPR-FM-002"), QStringLiteral("VDY-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Wheel Hub Titanium Stud Threads"), QStringLiteral("Clamp centerlock/4-lug wheel at 65 N*m"), QStringLiteral("UPR-REQ-002"),
         QStringLiteral("Thread galling during repeated pit tire changes"), QStringLiteral("Seized lug nut"), QStringLiteral("Delayed tire swap"), QStringLiteral("Shop rework"),
         4, QStringLiteral("None"), QStringLiteral("Dry titanium-on-titanium nut engagement"), QStringLiteral("Adhesive galling"), QStringLiteral("Torque wrench SOP"), 2, QStringLiteral("Thread gauge check"), 2,
         QStringLiteral("Pair Grade 5 titanium studs with silver-plated chromoly nuts + anti-seize."), QStringLiteral("Chloe Bennett"), QStringLiteral("2027-01-20"), QStringLiteral("Completed"),
         QStringLiteral("Silver-plated lug nuts specified on BOM."), QStringLiteral("2026-12-15"), 4, 1, 2},
        {pFwn, QStringLiteral("FWN-FM-002"), QStringLiteral("AER-FMEA-001"), QStringLiteral("DFMEA"), QStringLiteral("Front Wing Quick-Release Swan-Neck Pins"), QStringLiteral("Enable <= 60 s nose/wing removal"), QStringLiteral("FWN-REQ-003"),
         QStringLiteral("Clevis pin rattle causes minor vibration noise"), QStringLiteral("Slight mount play"), QStringLiteral("Minor endplate buzz"), QStringLiteral("Negligible aero effect"),
         3, QStringLiteral("None"), QStringLiteral("Loose clearance hole on aluminum mount tab"), QStringLiteral("Clearance rattle"), QStringLiteral("Reamed H7 bushing"), 2, QStringLiteral("Pre-session shake test"), 2,
         QStringLiteral("Install bronze flanged bushings and spring-loaded ball-lock quick pins."), QStringLiteral("Sofia Alvarez"), QStringLiteral("2027-01-29"), QStringLiteral("Completed"),
         QStringLiteral("Ball-lock pins and bushings ordered."), QStringLiteral("2026-12-18"), 3, 1, 2},
        {pBdg, QStringLiteral("BDG-FM-002"), QStringLiteral("FIN-FMEA-001"), QStringLiteral("PFMEA"), QStringLiteral("Unbudgeted Emergency Trackside Purchase"), QStringLiteral("Preserve >= $8,000 cash contingency floor"), QStringLiteral("BDG-REQ-003"),
         QStringLiteral("Ad-hoc expedited order exceeds subsystem allocation"), QStringLiteral("Minor budget overrun"), QStringLiteral("Reduced spare-parts reserve"), QStringLiteral("Tighter late-season spend"),
         4, QStringLiteral("None"), QStringLiteral("Missing pre-purchase cap check > $500"), QStringLiteral("Spending control gap"), QStringLiteral("Dual sign-off rule"), 2, QStringLiteral("Weekly ledger review"), 2,
         QStringLiteral("Enforce dual Finance + Captain sign-off on all POs > $500 (verified BDG-REQ-003)."), QStringLiteral("Noah Kim"), QStringLiteral("2026-11-06"), QStringLiteral("Verified"),
         QStringLiteral("Zero unauthorized >$500 purchases recorded in Q4 2026."), QStringLiteral("2026-12-22"), 4, 1, 1}
    };
    struct SeededMitigationLink {
        QString mitId;
        QStringList targetFmIds;
    };
    QList<SeededMitigationLink> seededMitLinks;
    QMap<QString, int> mitPrefixCounter;
    QMap<QString, QString> primaryMitForFm;

    const QSet<QString> acceptedAlarpFms = {
        QStringLiteral("TEL-FM-001"),
        QStringLiteral("ELB-FM-001"),
        QStringLiteral("CFD-FM-001"),
        QStringLiteral("FWN-FM-002")
    };

    auto nextMitId = [&](const QString& fmId) -> QString {
        const QString prefix = fmId.section(QLatin1Char('-'), 0, 0);
        const int seq = mitPrefixCounter.value(prefix, 0) + 1;
        mitPrefixCounter.insert(prefix, seq);
        return QStringLiteral("%1-MIT-%2").arg(prefix).arg(seq, 3, 10, QLatin1Char('0'));
    };

    auto classifyMitigation = [](const QString& plan, QString& mitType, QString& ctrlStrategy) {
        const QString low = plan.toLower();
        if (low.contains(QLatin1String("drop test")) || low.contains(QLatin1String("proof-load")) ||
            low.contains(QLatin1String("ndt")) || low.contains(QLatin1String("cmm")) ||
            low.contains(QLatin1String("audit")) || low.contains(QLatin1String("ultrasonic"))) {
            mitType = QStringLiteral("Detection");
            ctrlStrategy = QStringLiteral("InspectionTest");
        } else if (low.contains(QLatin1String("limiter")) || low.contains(QLatin1String("cutoff")) ||
                   low.contains(QLatin1String("return spring")) || low.contains(QLatin1String("supercapacitor")) ||
                   low.contains(QLatin1String("fallback")) || low.contains(QLatin1String("clamp"))) {
            mitType = QStringLiteral("SeverityReduction");
            ctrlStrategy = QStringLiteral("ProtectiveMeasure");
        } else if (low.contains(QLatin1String("roster")) || low.contains(QLatin1String("shadowing")) ||
                   low.contains(QLatin1String("probe caps")) || low.contains(QLatin1String("skid blocks"))) {
            mitType = QStringLiteral("Containment");
            ctrlStrategy = QStringLiteral("InformationForSafety");
        } else if (low.contains(QLatin1String("badge")) || low.contains(QLatin1String("permasleeve")) ||
                   low.contains(QLatin1String("scale bar")) || low.contains(QLatin1String("checklist")) ||
                   low.contains(QLatin1String("sign-off")) || low.contains(QLatin1String("receipt")) ||
                   low.contains(QLatin1String("un38.3")) || low.contains(QLatin1String("vacuum drop"))) {
            mitType = QStringLiteral("Prevention");
            ctrlStrategy = QStringLiteral("ProcessControl");
        } else if (low.contains(QLatin1String("latch")) || low.contains(QLatin1String("watchdog")) ||
                   low.contains(QLatin1String("hvil")) || low.contains(QLatin1String("comparator")) ||
                   low.contains(QLatin1String("over-gloves"))) {
            mitType = QStringLiteral("Prevention");
            ctrlStrategy = QStringLiteral("ProtectiveMeasure");
        } else {
            mitType = QStringLiteral("Prevention");
            ctrlStrategy = QStringLiteral("InherentlySafeDesign");
        }
    };

    for (const auto& f : fmeaItems) {
        FmeaItem fm;
        fm.id = f.id; fm.analysisId = f.analysisId; fm.fmeaType = f.fmeaType;
        fm.itemComponent = f.comp; fm.functionDesc = f.func;
        fm.requirementRef = f.reqRef; fm.failureMode = f.mode;
        fm.effectLocal = f.effLocal; fm.effectSystem = f.effSys; fm.effectEndUser = f.effUser;
        fm.severity = f.sev; fm.classification = f.cls; fm.failureCause = f.cause; fm.failureMechanism = f.mech;
        fm.preventionControls = f.prevCtrl; fm.occurrence = f.occ; fm.detectionControls = f.detCtrl; fm.detection = f.det;
        fm.postSeverity = f.postS; fm.postOccurrence = f.postO; fm.postDetection = f.postD;
        fm.typeFields = f.typeFields;

        if (f.mitPlan.isEmpty()) {
            // Unmitigated High-AP failure mode -> stays Open with no linked mitigation
            fm.riskStatus = QStringLiteral("Open");
        } else if (acceptedAlarpFms.contains(f.id)) {
            fm.riskStatus = QStringLiteral("Accepted");
            fm.residualRiskNotes = QStringLiteral("Residual risk accepted as ALARP. %1").arg(f.mitActionsTaken);
        } else if (f.postS > 0 && f.postO > 0 && f.postD > 0) {
            fm.riskStatus = QStringLiteral("Mitigated");
            fm.residualRiskNotes = f.mitActionsTaken;
        } else if (f.mitStatus == QLatin1String("InProgress")) {
            fm.riskStatus = QStringLiteral("Mitigating");
            fm.residualRiskNotes = QStringLiteral("Mitigation plan in progress: %1").arg(f.mitPlan);
        } else {
            fm.riskStatus = QStringLiteral("Open");
            fm.residualRiskNotes = QStringLiteral("Mitigation planned (not yet started): %1").arg(f.mitPlan);
        }

        fm.createdAt = kTsMid; fm.updatedAt = kTsNow;
        must(ws.repo().saveFmeaItem(f.proj, fm), QStringLiteral("save fmea item %1").arg(f.id));

        if (!f.mitPlan.isEmpty()) {
            FmeaMitigation mit;
            mit.id = nextMitId(f.id);
            mit.title = QStringLiteral("%1 — %2").arg(f.comp, f.mitPlan.left(68).trimmed());
            if (f.mitPlan.size() > 68) mit.title += QStringLiteral("...");
            classifyMitigation(f.mitPlan, mit.mitigationType, mit.controlStrategy);
            mit.recommendedAction = f.mitPlan;
            mit.owner = f.mitOwner;
            mit.targetDate = f.mitTargetDate;
            mit.status = f.mitStatus;
            mit.actionsTaken = f.mitActionsTaken;
            mit.completionDate = f.mitCompDate;
            if (f.mitStatus == QLatin1String("Verified")) {
                mit.verificationNotes = f.mitActionsTaken;
            } else if (f.mitStatus == QLatin1String("Completed")) {
                mit.verificationNotes = QStringLiteral("Implementation completed; awaiting final track/bench sign-off.");
            }
            mit.tags = {QStringLiteral("fmea-mitigation"), f.cls.toLower()};
            mit.createdAt = kTsMid; mit.updatedAt = kTsNow;
            must(ws.repo().saveFmeaMitigation(f.proj, mit), QStringLiteral("save fmea mitigation %1").arg(mit.id));

            primaryMitForFm.insert(f.id, mit.id);
            QStringList targets = {f.id};
            // M:N showcase (1 mitigation covering 2 failure modes):
            // ASM HV-LV separation & shield ground mitigates both CAN-FD EMI (ASM-FM-002) and isoSPI EMI (BMS-FM-002)
            if (f.id == QLatin1String("ASM-FM-002")) {
                targets.append(QStringLiteral("BMS-FM-002"));
            }
            seededMitLinks.append({mit.id, targets});
        }
    }

    // M:N showcase (2 complementary mitigations on a single safety-critical failure mode):
    // 1) Secondary mitigation on BMS-FM-001 (non-programmable analog latch complementing watchdog)
    const QString bmsSecondMitId = nextMitId(QStringLiteral("BMS-FM-001"));
    {
        FmeaMitigation m;
        m.id = bmsSecondMitId;
        m.title = QStringLiteral("Non-Programmable Analog BMS_OK Hardware Latch in 24V SDC");
        m.mitigationType = QStringLiteral("SeverityReduction");
        m.controlStrategy = QStringLiteral("InherentlySafeDesign");
        m.recommendedAction = QStringLiteral("Wire non-programmable analog BMS_OK fault latch directly into 24V SDC requiring protected ESO manual reset.");
        m.owner = QStringLiteral("Ethan Cole");
        m.targetDate = QStringLiteral("2026-12-12");
        m.status = QStringLiteral("Verified");
        m.actionsTaken = QStringLiteral("Analog BMS_OK latch populated on BMS Master Rev C and verified in series with 24V SDC.");
        m.completionDate = QStringLiteral("2026-12-18");
        m.verificationNotes = QStringLiteral("Confirmed non-programmable latch holds SDC open until manual reset in BMS-TEX-001.");
        m.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("safety"), QStringLiteral("sdc")};
        m.createdAt = kTsMid; m.updatedAt = kTsNow;
        must(ws.repo().saveFmeaMitigation(pBms, m), QStringLiteral("save %1").arg(m.id));
        seededMitLinks.append({m.id, {QStringLiteral("BMS-FM-001")}});
    }
    // 2) Secondary mitigation on IAT-FM-001 (300 kg Drop Test certification complementing epoxy + shear pins)
    const QString iatSecondMitId = nextMitId(QStringLiteral("IAT-FM-001"));
    {
        FmeaMitigation m;
        m.id = iatSecondMitId;
        m.title = QStringLiteral("300 kg Full-Scale Impact Attenuator Drop-Test Certification");
        m.mitigationType = QStringLiteral("Detection");
        m.controlStrategy = QStringLiteral("InspectionTest");
        m.recommendedAction = QStringLiteral("Qualify bonded Al 5052 honeycomb IA + AIP assembly with 300 kg dynamic drop test (>= 7,300 J, <= 20g avg, <= 40g peak).");
        m.owner = QStringLiteral("Daniel Carter");
        m.targetDate = QStringLiteral("2026-12-04");
        m.status = QStringLiteral("Verified");
        m.actionsTaken = QStringLiteral("Executed 300 kg dynamic drop test at university structures lab with high-speed accelerometer array.");
        m.completionDate = QStringLiteral("2026-12-03");
        m.verificationNotes = QStringLiteral("Drop test passed: 16.8g avg, 31.2g peak, 7,620 J absorbed with zero AIP shear (IAT-TEX-001).");
        m.tags = {QStringLiteral("fmea-mitigation"), QStringLiteral("safety"), QStringLiteral("drop-test")};
        m.createdAt = kTsMid; m.updatedAt = kTsNow;
        must(ws.repo().saveFmeaMitigation(pIat, m), QStringLiteral("save %1").arg(m.id));
        seededMitLinks.append({m.id, {QStringLiteral("IAT-FM-001")}});
    }

    // =========================================================================
    // 9. Cross-Subsystem Traceability Matrix (650+ Links, ALL 13 Relation Types!)
    //    + Freeze Baseline 3 (FSAE-BL-003: Pre-CDR Freeze)
    // =========================================================================
    must(ws.reloadFromDisk(&err), err);

    // Systematic per-leaf traceability across ALL 46 leaf projects (~368 links!)
    for (const auto& lf : leaves) {
        const QString r1 = lf.prefix + QStringLiteral("-REQ-001");
        const QString r2 = lf.prefix + QStringLiteral("-REQ-002");
        const QString r3 = lf.prefix + QStringLiteral("-REQ-003");
        const QString f1 = lf.prefix + QStringLiteral("-FEAT-001");
        const QString t1 = lf.prefix + QStringLiteral("-TASK-001");
        const QString t2 = lf.prefix + QStringLiteral("-TASK-002");
        const QString tc = lf.prefix + QStringLiteral("-TC-001");

        must(addLinkFast(ws, r1, lf.parentReqId, QStringLiteral("derives_from")), QStringLiteral("link %1 derives_from").arg(r1));
        must(addLinkFast(ws, r2, r1, QStringLiteral("refines")), QStringLiteral("link %1 refines").arg(r2));
        must(addLinkFast(ws, r3, r1, QStringLiteral("refines")), QStringLiteral("link %1 refines").arg(r3));
        must(addLinkFast(ws, r1, lf.interfacePartnerReq, QStringLiteral("relates_to")), QStringLiteral("link %1 relates_to").arg(r1));
        must(addLinkFast(ws, r1, tc, QStringLiteral("verified_by")), QStringLiteral("link %1 verified_by").arg(r1));
        must(addLinkFast(ws, tc, r1, QStringLiteral("verifies")), QStringLiteral("link %1 verifies %2").arg(tc, r1));
        must(addLinkFast(ws, tc, r2, QStringLiteral("verifies")), QStringLiteral("link %1 verifies %2").arg(tc, r2));
        must(addLinkFast(ws, r1, f1, QStringLiteral("implemented_by")), QStringLiteral("link %1 implemented_by").arg(r1));
        must(addLinkFast(ws, t1, r1, QStringLiteral("implements")), QStringLiteral("link %1 implements").arg(t1));
        must(addLinkFast(ws, t2, r2, QStringLiteral("implements")), QStringLiteral("link %1 implements").arg(t2));
        must(addLinkFast(ws, tc, t1, QStringLiteral("tests")), QStringLiteral("link %1 tests").arg(tc));
    }

    // Systematic FMEA links (every FMEA item analyzes its requirement!)
    for (const auto& f : fmeaItems) {
        if (!f.reqRef.isEmpty()) {
            must(addLinkFast(ws, f.id, f.reqRef, QStringLiteral("analyzes")), QStringLiteral("fmea %1 analyzes %2").arg(f.id, f.reqRef));
        }
    }

    // Systematic M:N FmeaMitigation <-> FmeaItem traceability links
    for (const auto& sm : seededMitLinks) {
        for (const auto& fmId : sm.targetFmIds) {
            must(addLinkFast(ws, sm.mitId, fmId, QStringLiteral("mitigates")),
                 QStringLiteral("mit %1 mitigates %2").arg(sm.mitId, fmId));
            must(addLinkFast(ws, fmId, sm.mitId, QStringLiteral("mitigated_by")),
                 QStringLiteral("fm %1 mitigated_by %2").arg(fmId, sm.mitId));
        }
    }

    // Explicit High-Value Cross-Discipline Chains, Gantt blocks/depends_on, Mitigations & Defect Links
    struct LinkSpec { QString src, tgt, rel; };
    const QList<LinkSpec> explicitLinks = {
        // System-level derivation & cross-discipline chains
        {QStringLiteral("ELE-REQ-001"), QStringLiteral("FSAE-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("ELE-REQ-002"), QStringLiteral("FSAE-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("MEC-REQ-001"), QStringLiteral("FSAE-REQ-002"), QStringLiteral("derives_from")},
        {QStringLiteral("ADM-REQ-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("relates_to")},
        {QStringLiteral("ADM-REQ-002"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("derives_from")},
        {QStringLiteral("HAR-REQ-001"), QStringLiteral("ELE-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("DAQ-REQ-001"), QStringLiteral("ELE-REQ-002"), QStringLiteral("derives_from")},
        {QStringLiteral("CTR-REQ-001"), QStringLiteral("ELE-REQ-002"), QStringLiteral("derives_from")},
        {QStringLiteral("SAF-REQ-001"), QStringLiteral("ELE-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("TRV-REQ-001"), QStringLiteral("FSAE-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("STR-REQ-001"), QStringLiteral("FSAE-REQ-004"), QStringLiteral("derives_from")},
        {QStringLiteral("VDY-REQ-001"), QStringLiteral("MEC-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("AER-REQ-001"), QStringLiteral("MEC-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("HR-REQ-001"),  QStringLiteral("ADM-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("FIN-REQ-001"), QStringLiteral("ADM-REQ-001"), QStringLiteral("derives_from")},
        {QStringLiteral("MKT-REQ-001"), QStringLiteral("FIN-REQ-001"), QStringLiteral("derives_from")},

        // Extra TestCase -> Requirement verifies
        {QStringLiteral("SDC-TC-002"), QStringLiteral("ELE-REQ-001"), QStringLiteral("verifies")},
        {QStringLiteral("BMS-TC-002"), QStringLiteral("BMS-REQ-003"), QStringLiteral("verifies")},
        {QStringLiteral("PRC-TC-002"), QStringLiteral("PRC-REQ-003"), QStringLiteral("verifies")},
        {QStringLiteral("ACC-TC-002"), QStringLiteral("ACC-REQ-002"), QStringLiteral("verifies")},
        {QStringLiteral("MOT-TC-002"), QStringLiteral("MOT-REQ-002"), QStringLiteral("verifies")},
        {QStringLiteral("MOT-TC-002"), QStringLiteral("MOT-REQ-003"), QStringLiteral("verifies")},
        {QStringLiteral("ASM-TC-002"), QStringLiteral("ASM-REQ-003"), QStringLiteral("verifies")},
        {QStringLiteral("LOG-TC-002"), QStringLiteral("LOG-REQ-002"), QStringLiteral("verifies")},
        {QStringLiteral("ECU-TC-002"), QStringLiteral("ECU-REQ-002"), QStringLiteral("verifies")},
        {QStringLiteral("APP-TC-002"), QStringLiteral("APP-REQ-003"), QStringLiteral("verifies")},
        {QStringLiteral("CHS-TC-002"), QStringLiteral("CHS-REQ-002"), QStringLiteral("verifies")},
        {QStringLiteral("UPR-TC-002"), QStringLiteral("UPR-REQ-002"), QStringLiteral("verifies")},
        {QStringLiteral("BRK-TC-002"), QStringLiteral("BRK-REQ-002"), QStringLiteral("verifies")},
        {QStringLiteral("RWN-TC-002"), QStringLiteral("RWN-REQ-001"), QStringLiteral("verifies")}, // BECOMES SUSPECT!

        // TestExecution -> Defect & Defect -> FMEA links
        {QStringLiteral("SDC-TEX-001"), QStringLiteral("SDC-DEF-001"), QStringLiteral("relates_to")},
        {QStringLiteral("ACC-TEX-002"), QStringLiteral("ACC-BUG-001"), QStringLiteral("relates_to")},
        {QStringLiteral("FWL-TEX-001"), QStringLiteral("FWL-DEF-001"), QStringLiteral("relates_to")},
        {QStringLiteral("BSPD-TEX-001"), QStringLiteral("BSPD-BUG-001"), QStringLiteral("relates_to")},
        {QStringLiteral("TEL-TEX-001"), QStringLiteral("TEL-DEF-001"), QStringLiteral("relates_to")},
        {QStringLiteral("FWN-TEX-001"), QStringLiteral("FWN-DEF-001"), QStringLiteral("relates_to")},
        {QStringLiteral("SDC-DEF-001"), QStringLiteral("PRC-FM-001"), QStringLiteral("relates_to")},
        {QStringLiteral("ACC-BUG-001"), QStringLiteral("ACC-FM-001"), QStringLiteral("relates_to")},
        {QStringLiteral("FWL-DEF-001"), QStringLiteral("FWL-FM-001"), QStringLiteral("relates_to")},
        {QStringLiteral("BSPD-BUG-001"), QStringLiteral("BSPD-FM-001"), QStringLiteral("relates_to")},
        {QStringLiteral("TEL-DEF-001"), QStringLiteral("TEL-FM-001"), QStringLiteral("relates_to")},
        {QStringLiteral("FWN-DEF-001"), QStringLiteral("FWN-FM-001"), QStringLiteral("relates_to")},

        // V-Model FMEA Mitigation Chains (WorkItem --implements--> FmeaMitigation <--verifies-- TestCase
        // plus FmeaMitigation --implemented_by/verified_by--> WorkItem/TestCase)
        {QStringLiteral("PRC-REQ-001"), QStringLiteral("PRC-FM-001"), QStringLiteral("mitigated_by")},
        {QStringLiteral("ACC-REQ-001"), QStringLiteral("ACC-FM-001"), QStringLiteral("mitigated_by")},
        {QStringLiteral("BMS-TASK-001"), primaryMitForFm.value(QStringLiteral("BMS-FM-001")), QStringLiteral("implements")},
        {QStringLiteral("BMS-TASK-001"), bmsSecondMitId, QStringLiteral("implements")},
        {QStringLiteral("IMD-TASK-001"), primaryMitForFm.value(QStringLiteral("IMD-FM-001")), QStringLiteral("implements")},
        {QStringLiteral("PRC-TASK-001"), primaryMitForFm.value(QStringLiteral("PRC-FM-002")), QStringLiteral("implements")},
        {QStringLiteral("TSAL-TASK-001"), primaryMitForFm.value(QStringLiteral("TSAL-FM-001")), QStringLiteral("implements")},
        {QStringLiteral("APP-TASK-001"), primaryMitForFm.value(QStringLiteral("APP-FM-001")), QStringLiteral("implements")},
        {QStringLiteral("HVH-TASK-001"), primaryMitForFm.value(QStringLiteral("HVH-FM-001")), QStringLiteral("implements")},
        {QStringLiteral("IAT-TASK-001"), primaryMitForFm.value(QStringLiteral("IAT-FM-001")), QStringLiteral("implements")},
        {QStringLiteral("IAT-TASK-001"), iatSecondMitId, QStringLiteral("implements")},
        {QStringLiteral("RWN-TASK-002"), primaryMitForFm.value(QStringLiteral("RWN-FM-001")), QStringLiteral("implements")},
        {QStringLiteral("ECU-TASK-001"), primaryMitForFm.value(QStringLiteral("ECU-FM-002")), QStringLiteral("implements")},
        {QStringLiteral("BRK-TASK-003"), primaryMitForFm.value(QStringLiteral("BRK-FM-002")), QStringLiteral("implements")},
        {QStringLiteral("ESO-TASK-002"), primaryMitForFm.value(QStringLiteral("ESO-FM-001")), QStringLiteral("implements")},
        {primaryMitForFm.value(QStringLiteral("BMS-FM-001")), QStringLiteral("BMS-TASK-001"), QStringLiteral("implemented_by")},
        {bmsSecondMitId, QStringLiteral("BMS-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("IMD-FM-001")), QStringLiteral("IMD-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("PRC-FM-002")), QStringLiteral("PRC-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("TSAL-FM-001")), QStringLiteral("TSAL-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("APP-FM-001")), QStringLiteral("APP-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("HVH-FM-001")), QStringLiteral("HVH-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("IAT-FM-001")), QStringLiteral("IAT-TASK-001"), QStringLiteral("implemented_by")},
        {iatSecondMitId, QStringLiteral("IAT-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("RWN-FM-001")), QStringLiteral("RWN-TASK-002"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("ECU-FM-002")), QStringLiteral("ECU-TASK-001"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("BRK-FM-002")), QStringLiteral("BRK-TASK-003"), QStringLiteral("implemented_by")},
        {primaryMitForFm.value(QStringLiteral("ESO-FM-001")), QStringLiteral("ESO-TASK-002"), QStringLiteral("implemented_by")},
        {QStringLiteral("BMS-TC-001"), primaryMitForFm.value(QStringLiteral("BMS-FM-001")), QStringLiteral("verifies")},
        {QStringLiteral("BMS-TC-001"), bmsSecondMitId, QStringLiteral("verifies")},
        {QStringLiteral("IMD-TC-001"), primaryMitForFm.value(QStringLiteral("IMD-FM-001")), QStringLiteral("verifies")},
        {QStringLiteral("SDC-TC-001"), primaryMitForFm.value(QStringLiteral("PRC-FM-002")), QStringLiteral("verifies")},
        {QStringLiteral("TSAL-TC-001"), primaryMitForFm.value(QStringLiteral("TSAL-FM-001")), QStringLiteral("verifies")},
        {QStringLiteral("APP-TC-001"), primaryMitForFm.value(QStringLiteral("APP-FM-001")), QStringLiteral("verifies")},
        {QStringLiteral("HVH-TC-001"), primaryMitForFm.value(QStringLiteral("HVH-FM-001")), QStringLiteral("verifies")},
        {QStringLiteral("IAT-TC-001"), primaryMitForFm.value(QStringLiteral("IAT-FM-001")), QStringLiteral("verifies")},
        {QStringLiteral("IAT-TC-001"), iatSecondMitId, QStringLiteral("verifies")},
        {QStringLiteral("RWN-TC-002"), primaryMitForFm.value(QStringLiteral("RWN-FM-001")), QStringLiteral("verifies")},
        {QStringLiteral("ECU-TC-002"), primaryMitForFm.value(QStringLiteral("ECU-FM-002")), QStringLiteral("verifies")},
        {QStringLiteral("BRK-TC-002"), primaryMitForFm.value(QStringLiteral("BRK-FM-002")), QStringLiteral("verifies")},
        {QStringLiteral("ESO-TC-001"), primaryMitForFm.value(QStringLiteral("ESO-FM-001")), QStringLiteral("verifies")},
        {primaryMitForFm.value(QStringLiteral("BMS-FM-001")), QStringLiteral("BMS-TC-001"), QStringLiteral("verified_by")},
        {bmsSecondMitId, QStringLiteral("BMS-TC-001"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("IMD-FM-001")), QStringLiteral("IMD-TC-001"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("PRC-FM-002")), QStringLiteral("SDC-TC-001"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("TSAL-FM-001")), QStringLiteral("TSAL-TC-001"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("APP-FM-001")), QStringLiteral("APP-TC-001"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("HVH-FM-001")), QStringLiteral("HVH-TC-001"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("IAT-FM-001")), QStringLiteral("IAT-TC-001"), QStringLiteral("verified_by")},
        {iatSecondMitId, QStringLiteral("IAT-TC-001"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("RWN-FM-001")), QStringLiteral("RWN-TC-002"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("ECU-FM-002")), QStringLiteral("ECU-TC-002"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("BRK-FM-002")), QStringLiteral("BRK-TC-002"), QStringLiteral("verified_by")},
        {primaryMitForFm.value(QStringLiteral("ESO-FM-001")), QStringLiteral("ESO-TC-001"), QStringLiteral("verified_by")},
        {QStringLiteral("BMS-FM-001"), QStringLiteral("BMS-TC-001"), QStringLiteral("verified_by")},
        {QStringLiteral("IMD-FM-001"), QStringLiteral("IMD-TC-001"), QStringLiteral("verified_by")},
        {QStringLiteral("PRC-FM-002"), QStringLiteral("SDC-TC-001"), QStringLiteral("verified_by")},
        {QStringLiteral("APP-FM-001"), QStringLiteral("APP-TC-001"), QStringLiteral("verified_by")},
        {QStringLiteral("IAT-FM-001"), QStringLiteral("IAT-TC-001"), QStringLiteral("verified_by")},
        {QStringLiteral("RWN-FM-001"), QStringLiteral("RWN-TC-002"), QStringLiteral("verified_by")},
        {QStringLiteral("BMS-TC-001"), QStringLiteral("BMS-FM-001"), QStringLiteral("tests")},
        {QStringLiteral("IMD-TC-001"), QStringLiteral("IMD-FM-001"), QStringLiteral("tests")},
        {QStringLiteral("HVH-TC-001"), QStringLiteral("HVH-FM-001"), QStringLiteral("tests")},
        {QStringLiteral("APP-TC-001"), QStringLiteral("APP-FM-001"), QStringLiteral("tests")},
        {QStringLiteral("IAT-TC-001"), QStringLiteral("IAT-FM-001"), QStringLiteral("tests")},
        {QStringLiteral("RWN-TC-002"), QStringLiteral("RWN-FM-001"), QStringLiteral("tests")},

        // Gantt & Kanban Critical-Path Dependency Pairs (blocks / depends_on)
        {QStringLiteral("SDC-DEF-001"), QStringLiteral("SDC-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("SDC-TASK-001"), QStringLiteral("SDC-DEF-001"), QStringLiteral("depends_on")},
        {QStringLiteral("SDC-DEF-001"), QStringLiteral("SDC-TASK-002"), QStringLiteral("blocks")},
        {QStringLiteral("SDC-TASK-002"), QStringLiteral("SDC-DEF-001"), QStringLiteral("depends_on")},
        {QStringLiteral("ACC-BUG-001"), QStringLiteral("ACC-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("ACC-TASK-001"), QStringLiteral("ACC-BUG-001"), QStringLiteral("depends_on")},
        {QStringLiteral("FWL-DEF-001"), QStringLiteral("FWL-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("FWL-TASK-001"), QStringLiteral("FWL-DEF-001"), QStringLiteral("depends_on")},
        {QStringLiteral("IMP-TASK-003"), QStringLiteral("HVH-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("HVH-TASK-001"), QStringLiteral("IMP-TASK-003"), QStringLiteral("depends_on")},
        {QStringLiteral("FRB-TASK-001"), QStringLiteral("ASM-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("ASM-TASK-001"), QStringLiteral("FRB-TASK-001"), QStringLiteral("depends_on")},
        {QStringLiteral("ASM-TASK-001"), QStringLiteral("ASM-TASK-002"), QStringLiteral("blocks")},
        {QStringLiteral("ASM-TASK-002"), QStringLiteral("ASM-TASK-001"), QStringLiteral("depends_on")},
        {QStringLiteral("JIG-TASK-001"), QStringLiteral("UPR-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("UPR-TASK-001"), QStringLiteral("JIG-TASK-001"), QStringLiteral("depends_on")},
        {QStringLiteral("JIG-TASK-001"), QStringLiteral("JIG-TASK-002"), QStringLiteral("blocks")},
        {QStringLiteral("JIG-TASK-002"), QStringLiteral("JIG-TASK-001"), QStringLiteral("depends_on")},
        {QStringLiteral("CFD-TASK-001"), QStringLiteral("FWN-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("FWN-TASK-001"), QStringLiteral("CFD-TASK-001"), QStringLiteral("depends_on")},
        {QStringLiteral("ACC-TASK-001"), QStringLiteral("FSAE-TASK-003"), QStringLiteral("blocks")},
        {QStringLiteral("FSAE-TASK-003"), QStringLiteral("ACC-TASK-001"), QStringLiteral("depends_on")},
        {QStringLiteral("UPR-TASK-001"), QStringLiteral("BRK-TASK-001"), QStringLiteral("blocks")},
        {QStringLiteral("BRK-TASK-001"), QStringLiteral("UPR-TASK-001"), QStringLiteral("depends_on")},

        // Extra Suspect-Target Incoming Links (guarantees 18+ real SUSPECT links after BL-003 edits!)
        {QStringLiteral("CON-ECR-001"), QStringLiteral("CON-REQ-001"), QStringLiteral("implements")},
        {QStringLiteral("RWN-CR-001"),  QStringLiteral("RWN-REQ-001"), QStringLiteral("implements")},
        {QStringLiteral("BRK-CR-001"),  QStringLiteral("BRK-REQ-001"), QStringLiteral("implements")},
        {QStringLiteral("IMP-TASK-003"), QStringLiteral("IMP-REQ-001"), QStringLiteral("implements")},
        {QStringLiteral("ECU-TASK-003"), QStringLiteral("ECU-REQ-001"), QStringLiteral("implements")},

        // ChangeRequest -> Affected Artifacts ('affects') across Requirements, FMEA Items & TestBuilds
        {QStringLiteral("APP-ECR-001"), QStringLiteral("APP-REQ-001"), QStringLiteral("affects")},
        {QStringLiteral("APP-ECR-001"), QStringLiteral("APP-FM-001"),  QStringLiteral("affects")},
        {QStringLiteral("APP-ECR-001"), QStringLiteral("FSAE-BLD-003"), QStringLiteral("affects")},
        {QStringLiteral("BRK-CR-001"),  QStringLiteral("BRK-REQ-001"), QStringLiteral("affects")},
        {QStringLiteral("BRK-CR-001"),  QStringLiteral("BRK-FM-001"),  QStringLiteral("affects")},
        {QStringLiteral("BRK-CR-001"),  QStringLiteral("FSAE-BLD-003"), QStringLiteral("affects")},
        {QStringLiteral("CON-ECR-001"), QStringLiteral("CON-REQ-001"), QStringLiteral("affects")},
        {QStringLiteral("CON-ECR-001"), QStringLiteral("CON-FM-001"),  QStringLiteral("affects")},
        {QStringLiteral("CON-ECR-001"), QStringLiteral("FSAE-BLD-002"), QStringLiteral("affects")},
        {QStringLiteral("RWN-CR-001"),  QStringLiteral("RWN-REQ-001"), QStringLiteral("affects")},
        {QStringLiteral("RWN-CR-001"),  QStringLiteral("RWN-FM-001"),  QStringLiteral("affects")},
        {QStringLiteral("RWN-CR-001"),  QStringLiteral("FSAE-BLD-003"), QStringLiteral("affects")},

        // Corrective Action (CAPA) Task -> Defect ('resolves')
        {QStringLiteral("ACC-TASK-003"), QStringLiteral("ACC-BUG-001"), QStringLiteral("resolves")},

        // First-class TestBuild & SIL/MIL Security Traceability
        {QStringLiteral("FSAE-BLD-001"), QStringLiteral("SDC-TC-001"),  QStringLiteral("verified_by")},
        {QStringLiteral("FSAE-BLD-003"), QStringLiteral("FSAE-BLD-001"), QStringLiteral("relates_to")},
        {QStringLiteral("ECU-REQ-004"),  QStringLiteral("ECU-TC-003"),  QStringLiteral("verified_by")},
        {QStringLiteral("ECU-TC-003"),   QStringLiteral("ECU-REQ-004"), QStringLiteral("verifies")},
        {QStringLiteral("ECU-TC-003"),   QStringLiteral("ECU-REQ-001"), QStringLiteral("verifies")},
        {QStringLiteral("VCL-TC-002"),   QStringLiteral("VCL-REQ-001"), QStringLiteral("verifies")},
        {QStringLiteral("VCL-TC-002"),   QStringLiteral("CTR-REQ-001"), QStringLiteral("verifies")}
    };
    for (const auto& l : explicitLinks) {
        must(addLinkFast(ws, l.src, l.tgt, l.rel), QStringLiteral("addLink %1 -[%2]-> %3").arg(l.src, l.rel, l.tgt));
    }

    // Freeze Baseline 3 (FSAE-BL-003: Pre-CDR Design Freeze)
    must(ws.reloadFromDisk(&err), err);
    {
        Baseline bl3 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("FSAE-BL-003"),
            QStringLiteral("Pre-CDR Design Freeze v1.2"),
            QStringLiteral("Complete 61-project Pre-CDR freeze with all requirements, work items, test plans, FMEAs, and traceability links."),
            QStringLiteral("Alex Mercer"),
            QStringLiteral("phase-c"),
            QStringLiteral("FSAE-MS-004"),
            ws.index());
        must(ws.repo().saveBaseline(pRoot, bl3), QStringLiteral("save FSAE-BL-003"));
    }

    // =========================================================================
    // 10. Post-BL-003 Edits: Trigger 18+ SUSPECT links + 4 BROKEN links + 4 Added WorkItems
    // =========================================================================
    {
        auto bumpReq = [&](const QString& proj, const QString& id, const QString& newStmt,
                           const AcceptanceThreshold& newThr, const QString& author, const QString& comment) {
            auto opt = ws.repo().loadRequirement(proj, id);
            must(opt.has_value(), QStringLiteral("load %1 for post-BL3 edit").arg(id));
            Requirement r = *opt;
            r.version = QStringLiteral("1.1");
            r.statement = newStmt;
            r.acceptanceThreshold = newThr;
            r.comments.append({author, kTsNow, comment});
            must(ws.repo().saveRequirement(proj, r), QStringLiteral("save bumped %1").arg(id));
        };

        bumpReq(pAcc, QStringLiteral("ACC-REQ-001"),
                QStringLiteral("The 96S4P accumulator SHALL divide into 6 removable segments <= 120 V / <= 5.5 MJ with 2.0 mm copper busbars, toolless HVD, and CFRP/Al container."),
                {QStringLiteral("5.5"), QStringLiteral("<= 5.5"), QStringLiteral("MJ/seg")}, QStringLiteral("Ryan Foster"),
                QStringLiteral("Updated post-ACC-BUG-001: thickened busbar to 2.0 mm and lowered segment energy ceiling to 5.5 MJ."));
        bumpReq(pRwn, QStringLiteral("RWN-REQ-001"),
                QStringLiteral("Opening the upper rear wing DRS flaps SHALL reduce vehicle drag by >= 24% on straights with spring-return fail-safe closure in <= 150 ms."),
                {QStringLiteral("24"), QStringLiteral(">= 24"), QStringLiteral("% drag")}, QStringLiteral("Sofia Alvarez"),
                QStringLiteral("Tightened per CR-019: drag reduction target increased 22% -> 24% and closure tightened to 150 ms."));
        bumpReq(pCon, QStringLiteral("CON-REQ-001"),
                QStringLiteral("All external LV connectors SHALL conform to Connector ICD Rev B using IP68 Deutsch DT/DTM or Molex MX150 housings with CPA secondary locks."),
                {QStringLiteral("IP68"), QStringLiteral(">= IP68"), QStringLiteral("rating")}, QStringLiteral("Nathan Brooks"),
                QStringLiteral("Upgraded per ECR-014 from IP67 to IP68 with CPA locks for Rain Test margin."));
        bumpReq(pEcu, QStringLiteral("ECU-REQ-001"),
                QStringLiteral("The STM32H743 VCU SHALL execute torque control and safety state machines at 1 kHz with <= 80 us worst-case jitter and locked DMA ring buffers."),
                {QStringLiteral("80"), QStringLiteral("<= 80"), QStringLiteral("us jitter")}, QStringLiteral("Owen Miller"),
                QStringLiteral("Tightened worst-case jitter from 100 us to 80 us after CI timing analysis."));
        bumpReq(pBrk, QStringLiteral("BRK-REQ-001"),
                QStringLiteral("Dual independent hydraulic circuits SHALL lock all 4 wheels simultaneously on dry asphalt at <= 600 N pedal force with pressure-bled DOT 5.1 fluid."),
                {QStringLiteral("600"), QStringLiteral("<= 600"), QStringLiteral("N pedal")}, QStringLiteral("Chloe Bennett"),
                QStringLiteral("Reduced max lockup pedal effort from 650 N to 600 N for smaller-stature drivers."));
        bumpReq(pImp, QStringLiteral("IMP-REQ-001"),
                QStringLiteral("Orders for Molicel P45B cells, Bender IR155 IMD, dual SiC inverter, and Amphenol HV plugs SHALL be placed >= 105 days ahead with pre-audited HTS codes."),
                {QStringLiteral("105"), QStringLiteral(">= 105"), QStringLiteral("days")}, QStringLiteral("Noah Kim"),
                QStringLiteral("Extended import lead-time buffer from 90 to 105 days following HVP800 customs delay."));

        // 4 real BROKEN links on LOG-REQ-001, IMP-REQ-002, CFD-REQ-002, FWL-REQ-002
        auto addBroken = [&](const QString& proj, const QString& reqId, const QString& missingTarget) {
            auto opt = ws.repo().loadRequirement(proj, reqId);
            must(opt.has_value(), QStringLiteral("load %1 for broken link").arg(reqId));
            Requirement r = *opt;
            r.links.append({missingTarget, QStringLiteral("relates_to"), QStringLiteral("1.0"), {}, {}, {}});
            must(ws.repo().saveRequirement(proj, r), QStringLiteral("save broken link on %1").arg(reqId));
        };
        addBroken(pLog, QStringLiteral("LOG-REQ-001"), QStringLiteral("LOG-REQ-999"));
        addBroken(pImp, QStringLiteral("IMP-REQ-002"), QStringLiteral("TRV-SPEC-999"));
        addBroken(pCfd, QStringLiteral("CFD-REQ-002"), QStringLiteral("AER-CFD-999"));
        addBroken(pFwl, QStringLiteral("FWL-REQ-002"), QStringLiteral("STR-SES-999"));

        // 4 new post-BL-003 WorkItems so BL-003 vs Live shows both Added and Modified artifacts
        saveWi({pRoot, QStringLiteral("FSAE-TASK-005"), QStringLiteral("Task"), QStringLiteral("FSAE-EPIC-001"), QStringLiteral("Audit Post-BL-003 Suspect Links & 4 Broken References Before Gate 4"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("System"), QStringLiteral("VCU-Telemetry"), QStringLiteral("New"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {8, 13, 8, 1}, QStringLiteral("Alex Mercer"), 6, 0, 0, QStringLiteral("2026-12-25"), QStringLiteral("2027-01-03"), QStringLiteral("Review all suspect links triggered by v1.1 requirement updates and fix 4 broken IDs.")});
        saveWi({pSdc,  QStringLiteral("SDC-TASK-003"),  QStringLiteral("Task"), QStringLiteral("SDC-FEAT-001"),  QStringLiteral("Capture Confirmation Scope Trace After 36V TVS Clamp Rework (SDC-DEF-001)"), QStringLiteral("phase-c"), QStringLiteral("SAF-MS-001"), QStringLiteral("Safety"), QStringLiteral("HV-Accumulator"), QStringLiteral("Ready"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {13, 13, 13, 1}, QStringLiteral("Ethan Cole"), 4, 0, 0, QStringLiteral("2026-12-27"), QStringLiteral("2026-12-29"), QStringLiteral("Verify AIR opening time drops from 22.4 ms to < 10 ms.")});
        saveWi({pAcc,  QStringLiteral("ACC-TASK-004"),  QStringLiteral("Task"), QStringLiteral("ACC-FEAT-001"),  QStringLiteral("Re-Run 140 A FLIR Busbar Thermal Qualification on 2.0 mm Copper Segment"), QStringLiteral("phase-c"), QStringLiteral("TRV-MS-001"), QStringLiteral("Thermal"), QStringLiteral("HV-Accumulator"), QStringLiteral("Ready"), QStringLiteral("P1-Critical"), QStringLiteral("Critical"), QStringLiteral("Sprint-04-CDR-Freeze"), 3, {13, 13, 13, 2}, QStringLiteral("Ryan Foster"), 6, 0, 0, QStringLiteral("2026-12-28"), QStringLiteral("2027-01-02"), QStringLiteral("Verify peak busbar temp drops below 58 C to close ACC-BUG-001.")});
        saveWi({pFwl,  QStringLiteral("FWL-TASK-003"),  QStringLiteral("Task"), QStringLiteral("FWL-FEAT-001"),  QStringLiteral("Inspect Re-Cut Firewall Radlok Grommet Seal & Close FWL-DEF-001"), QStringLiteral("phase-c"), QStringLiteral("FSAE-MS-004"), QStringLiteral("Structural"), QStringLiteral("Firewall"), QStringLiteral("Ready"), QStringLiteral("P1-Critical"), QStringLiteral("Major"), QStringLiteral("Sprint-04-CDR-Freeze"), 2, {8, 13, 8, 1}, QStringLiteral("Daniel Carter"), 3, 0, 0, QStringLiteral("2026-12-28"), QStringLiteral("2026-12-30"), QStringLiteral("Confirm zero gap and full EV.4.5 fire-barrier seal.")});

        // Link post-BL-003 Corrective Action Tasks -> Defects via 'resolves'
        must(ws.reloadFromDisk(&err), err);
        must(addLinkFast(ws, QStringLiteral("SDC-TASK-003"), QStringLiteral("SDC-DEF-001"), QStringLiteral("resolves")), QStringLiteral("link SDC-TASK-003 resolves SDC-DEF-001"));
        must(addLinkFast(ws, QStringLiteral("ACC-TASK-004"), QStringLiteral("ACC-BUG-001"), QStringLiteral("resolves")), QStringLiteral("link ACC-TASK-004 resolves ACC-BUG-001"));
        must(addLinkFast(ws, QStringLiteral("FWL-TASK-003"), QStringLiteral("FWL-DEF-001"), QStringLiteral("resolves")), QStringLiteral("link FWL-TASK-003 resolves FWL-DEF-001"));
    }

    // =========================================================================
    // 11. Update Lifecycle Phases (fsae template: phase-pre-a Completed,
    //     phase-a PassedWithWaivers, phase-b ReadyForReview, phase-c Active)
    // =========================================================================
    {
        auto lcOpt = ws.repo().loadLifecycleConfig(pRoot);
        must(lcOpt.has_value(), QStringLiteral("load lifecycle config"));
        LifecycleConfig lc = *lcOpt;
        lc.enabled = true;
        lc.templateName = QStringLiteral("fsae");
        lc.currentPhaseId = QStringLiteral("phase-c");
        must(ws.repo().saveLifecycleConfig(pRoot, lc), QStringLiteral("save lifecycle config phase-c"));

        auto phases = ws.repo().loadLifecyclePhases(pRoot);
        must(phases.size() == 7, QStringLiteral("expected 7 fsae lifecycle phases"));

        for (auto& ph : phases) {
            if (ph.id == QLatin1String("phase-pre-a")) {
                ph.gateReview.status = QStringLiteral("Completed");
                ph.gateReview.reviewDate = QStringLiteral("2026-11-05");
                ph.gateReview.reviewers = {QStringLiteral("Alex Mercer"), QStringLiteral("Hannah Brooks"), QStringLiteral("Ethan Cole")};
                ph.gateReview.minutesWikiRef = QStringLiteral("reviews/design_review_minutes.md");
                for (auto& chk : ph.checklist) {
                    chk.checked = true;
                    chk.owner = QStringLiteral("Alex Mercer");
                    chk.evidenceArtifactId = QStringLiteral("FSAE-BL-001");
                }
                must(ws.repo().saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-pre-a"));
            } else if (ph.id == QLatin1String("phase-a")) {
                ph.gateReview.status = QStringLiteral("PassedWithWaivers");
                ph.gateReview.reviewDate = QStringLiteral("2026-11-22");
                ph.gateReview.reviewers = {QStringLiteral("Alex Mercer"), QStringLiteral("Ethan Cole"), QStringLiteral("Claire Hughes")};
                ph.gateReview.waiverNotes = QStringLiteral("Waiver WVR-FSAE-01: Final HVIL environmental pull-test qualification report deferred from Gate 2 to Gate 3 with interim bench derating.");
                ph.gateReview.minutesWikiRef = QStringLiteral("rules/fsae_ev_compliance_matrix.md");
                for (auto& chk : ph.checklist) {
                    chk.checked = true;
                    chk.owner = QStringLiteral("Ethan Cole");
                    chk.evidenceArtifactId = QStringLiteral("FSAE-BL-001");
                }
                must(ws.repo().saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-a"));
            } else if (ph.id == QLatin1String("phase-b")) {
                ph.gateReview.status = QStringLiteral("ReadyForReview");
                ph.gateReview.reviewDate = QStringLiteral("2026-12-10");
                ph.gateReview.reviewers = {QStringLiteral("Hannah Brooks"), QStringLiteral("Ethan Cole"), QStringLiteral("Ryan Foster")};
                ph.gateReview.minutesWikiRef = QStringLiteral("reviews/design_review_minutes.md");
                for (auto& chk : ph.checklist) {
                    chk.checked = true;
                    chk.owner = QStringLiteral("Hannah Brooks");
                    chk.evidenceArtifactId = QStringLiteral("FSAE-BL-002");
                }
                must(ws.repo().saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-b"));
            } else if (ph.id == QLatin1String("phase-c")) {
                ph.gateReview.status = QStringLiteral("InPreparation");
                ph.gateReview.reviewDate = QStringLiteral("2027-01-04");
                ph.gateReview.reviewers = {QStringLiteral("Alex Mercer"), QStringLiteral("Hannah Brooks"), QStringLiteral("Ethan Cole")};
                ph.gateReview.minutesWikiRef = QStringLiteral("guides/validation_checklist.md");

                QList<PhaseChecklistItem> mixed;
                mixed.append({QStringLiteral("CHK-ENT-1"), QStringLiteral("entry"),
                              QStringLiteral("PDR Baseline (FSAE-BL-002) and Master Connector ICD frozen"),
                              true, QStringLiteral("Alex Mercer"), QStringLiteral("Verified at Gate 3 handoff"),
                              QStringLiteral("FSAE-BL-002")});
                mixed.append({QStringLiteral("CHK-ENT-2"), QStringLiteral("entry"),
                              QStringLiteral("SAE 4130 TIG chassis welding and Al/Nomex firewall completed"),
                              false, QStringLiteral("Daniel Carter"), QStringLiteral("Pending FWL-DEF-001 Radlok cutout"),
                              QStringLiteral("FWL-DEF-001")});
                if (!ph.checklist.isEmpty()) {
                    ph.checklist[0].checked = true;
                    ph.checklist[0].owner = QStringLiteral("Nathan Brooks");
                    ph.checklist[0].evidenceArtifactId = QStringLiteral("CON-REQ-001");
                    mixed.append(ph.checklist[0]);
                }
                for (int i = 1; i < ph.checklist.size(); ++i) {
                    ph.checklist[i].checked = false;
                    ph.checklist[i].owner = QStringLiteral("Ethan Cole");
                    ph.checklist[i].notes = QStringLiteral("Pending suspect link review and closure of SDC-DEF-001 / ACC-BUG-001");
                    mixed.append(ph.checklist[i]);
                }
                ph.checklist = mixed;
                must(ws.repo().saveLifecyclePhase(pRoot, ph), QStringLiteral("save phase-c"));
            }
        }
    }

    // =========================================================================
    // 12. Re-open with a Fresh WorkspaceService, Assert All Counts & Print Summary
    // =========================================================================
    WorkspaceService verifyWs;
    must(verifyWs.openWorkspace(targetDir, &err), QStringLiteral("Re-open verification failed: %1").arg(err));

    const auto projectPaths = verifyWs.collectProjectAndSubprojectPaths(pRoot, true);
    const auto allArtifacts = verifyWs.index().allArtifacts();
    const auto reqSpecs = verifyWs.collectRequirementSpecs(pRoot, true);
    const auto reqs = verifyWs.collectRequirements(pRoot, true);
    const auto wis = verifyWs.collectWorkItems(pRoot, true);
    const auto sprints = verifyWs.collectSprints(pRoot, true);
    const auto milestones = verifyWs.collectMilestones(pRoot, true);
    const auto testSuites = verifyWs.collectTestSuites(pRoot, true);
    const auto testCasesOut = verifyWs.collectTestCases(pRoot, true);
    const auto testPlans = verifyWs.collectTestPlans(pRoot, true);
    const auto testBuilds = verifyWs.collectTestBuilds(pRoot, true);
    const auto testExecsOut = verifyWs.collectTestExecutions(pRoot, true);
    const auto fmeaAnalyses = verifyWs.collectFmeaAnalyses(pRoot, true);
    const auto fmeaItemsOut = verifyWs.collectFmeaItems(pRoot, true);
    const auto fmeaMitigationsOut = verifyWs.collectFmeaMitigations(pRoot, true);
    const auto baselines = verifyWs.repo().loadBaselines(pRoot);
    const auto suspectLinks = verifyWs.index().allSuspectLinks();

    int totalLinks = 0;
    int brokenLinks = 0;
    QSet<QString> relationTypesSeen;
    for (const auto& a : allArtifacts) {
        for (const auto& l : verifyWs.index().outgoingLinks(a.id)) {
            ++totalLinks;
            if (l.broken) ++brokenLinks;
            if (l.relation != QLatin1String("references")) relationTypesSeen.insert(l.relation);
        }
    }

    int highApTotal = 0;
    int mitigatedWithPost = 0;
    QMap<QString, int> fmeaTypeCounts;
    for (const auto& fi : fmeaItemsOut) {
        if (fi.actionPriority() == QLatin1String("High")) ++highApTotal;
        if (fi.actionPriority() == QLatin1String("High") && fi.hasPostEvaluation()) ++mitigatedWithPost;
        fmeaTypeCounts[fi.fmeaType] += 1;
    }
    const int unmitigatedHighAp = verifyWs.index().countUnmitigatedHighApFmea(pRoot);

    int totalAttachments = 0;
    int wikiCount = 0;
    int indexedTestBuilds = 0;
    int indexedSprints = 0;
    for (const auto& a : allArtifacts) {
        totalAttachments += verifyWs.attachmentsForArtifact(a.id).size();
        if (a.type == ArtifactType::WikiPage) ++wikiCount;
        if (a.type == ArtifactType::TestBuild) ++indexedTestBuilds;
        if (a.type == ArtifactType::Sprint) ++indexedSprints;
    }

    Baseline bl1, bl2, bl3;
    for (const auto& b : baselines) {
        if (b.id == QLatin1String("FSAE-BL-001")) bl1 = b;
        if (b.id == QLatin1String("FSAE-BL-002")) bl2 = b;
        if (b.id == QLatin1String("FSAE-BL-003")) bl3 = b;
    }
    const auto diff12 = LifecycleService::diffBaselines(bl1, bl2);
    const auto diff23 = LifecycleService::diffBaselines(bl2, bl3);
    const auto diff3Live = LifecycleService::diffBaselineAgainstCurrent(bl3, verifyWs.index());

    // Strict verification assertions
    must(projectPaths.size() == 61, QStringLiteral("Expected 61 projects, got %1").arg(projectPaths.size()));
    must(allArtifacts.size() >= 650, QStringLiteral("Expected >= 650 indexed artifacts, got %1").arg(allArtifacts.size()));
    must(reqSpecs.size() >= 35, QStringLiteral("Expected >= 35 req specs, got %1").arg(reqSpecs.size()));
    must(reqs.size() >= 170, QStringLiteral("Expected >= 170 reqs/headings, got %1").arg(reqs.size()));
    must(wis.size() >= 200, QStringLiteral("Expected >= 200 work items, got %1").arg(wis.size()));
    must(sprints.size() == 6 && indexedSprints > 0, QStringLiteral("Expected 6 sprints (>0 indexed), got %1 (indexed %2)").arg(sprints.size()).arg(indexedSprints));
    must(milestones.size() == 15, QStringLiteral("Expected 15 milestones, got %1").arg(milestones.size()));
    must(testSuites.size() >= 12, QStringLiteral("Expected >= 12 test suites, got %1").arg(testSuites.size()));
    must(testCasesOut.size() >= 55, QStringLiteral("Expected >= 55 test cases, got %1").arg(testCasesOut.size()));
    must(testPlans.size() == 4, QStringLiteral("Expected 4 test plans, got %1").arg(testPlans.size()));
    must(testBuilds.size() == 4 && indexedTestBuilds > 0, QStringLiteral("Expected 4 test builds (>0 indexed), got %1 (indexed %2)").arg(testBuilds.size()).arg(indexedTestBuilds));
    must(testExecsOut.size() >= 45 && texCount >= 45, QStringLiteral("Expected >= 45 test executions, got %1").arg(testExecsOut.size()));
    must(fmeaAnalyses.size() == 10, QStringLiteral("Expected 10 FMEA worksheets, got %1").arg(fmeaAnalyses.size()));
    must(fmeaItemsOut.size() >= 50, QStringLiteral("Expected >= 50 FMEA items, got %1").arg(fmeaItemsOut.size()));
    for (const QString& ft : fmeaTypes()) {
        must(fmeaTypeCounts.value(ft, 0) >= 1,
             QStringLiteral("Expected >= 1 FMEA item of type %1").arg(ft));
    }
    must(fmeaMitigationsOut.size() >= 45, QStringLiteral("Expected >= 45 FMEA mitigations, got %1").arg(fmeaMitigationsOut.size()));
    must(unmitigatedHighAp >= 6, QStringLiteral("Expected >= 6 unmitigated High-AP FMEA, got %1").arg(unmitigatedHighAp));
    must(mitigatedWithPost >= 16, QStringLiteral("Expected >= 16 mitigated High-AP FMEA with post-eval, got %1").arg(mitigatedWithPost));
    must(totalLinks >= 600, QStringLiteral("Expected >= 600 links, got %1").arg(totalLinks));
    must(relationTypesSeen.size() >= 15, QStringLiteral("Expected >= 15 relation types (incl. affects & resolves), got %1").arg(relationTypesSeen.size()));
    must(suspectLinks.size() >= 15, QStringLiteral("Expected >= 15 suspect links, got %1").arg(suspectLinks.size()));
    must(brokenLinks == 4, QStringLiteral("Expected exactly 4 broken links, got %1").arg(brokenLinks));
    must(baselines.size() == 3, QStringLiteral("Expected 3 baselines, got %1").arg(baselines.size()));
    must(totalAttachments == 10, QStringLiteral("Expected 10 attachments, got %1").arg(totalAttachments));
    must(wikiCount >= 65, QStringLiteral("Expected >= 65 wiki pages, got %1").arg(wikiCount));
    must(!diff12.items.isEmpty() && !diff23.items.isEmpty() && !diff3Live.items.isEmpty(),
         QStringLiteral("Expected non-empty baseline diffs across BL1->BL2->BL3->Live"));

    std::cout << "=== FSAE-EV 2027 (61-Project, 100% English) Workspace Seeded Successfully ===\n"
              << "Target Dir:            " << targetDir.toStdString() << "\n"
              << "Projects (4 levels):   " << projectPaths.size() << " (root + 3 L1 + 11 L2 + 46 L3)\n"
              << "Indexed Artifacts:     " << allArtifacts.size() << "\n"
              << "  RequirementSpecs:    " << reqSpecs.size() << "\n"
              << "  Requirements/Heads:  " << reqs.size() << "\n"
              << "  WorkItems:           " << wis.size() << "\n"
              << "  Sprints:             " << sprints.size() << " (indexed: " << indexedSprints << ")\n"
              << "  Milestones:          " << milestones.size() << "\n"
              << "  TestSuites:          " << testSuites.size() << "\n"
              << "  TestCases:           " << testCasesOut.size() << "\n"
              << "  TestPlans:           " << testPlans.size() << "\n"
              << "  TestBuilds:          " << testBuilds.size() << " (indexed: " << indexedTestBuilds << ")\n"
              << "  TestExecutions:      " << testExecsOut.size() << "\n"
              << "  FmeaAnalyses:        " << fmeaAnalyses.size() << "\n"
              << "  FmeaItems:           " << fmeaItemsOut.size()
              << " (Pre-High AP: " << highApTotal
              << ", Mitigated w/ Post-Eval: " << mitigatedWithPost
              << ", Unmitigated High AP: " << unmitigatedHighAp
              << "; DFMEA=" << fmeaTypeCounts.value(QStringLiteral("DFMEA"))
              << ", PFMEA=" << fmeaTypeCounts.value(QStringLiteral("PFMEA"))
              << ", SFMEA=" << fmeaTypeCounts.value(QStringLiteral("SFMEA"))
              << ", UFMEA=" << fmeaTypeCounts.value(QStringLiteral("UFMEA"))
              << ", SWFMEA=" << fmeaTypeCounts.value(QStringLiteral("SWFMEA")) << ")\n"
              << "  FmeaMitigations:     " << fmeaMitigationsOut.size() << "\n"
              << "  WikiPages:           " << wikiCount << "\n"
              << "  Baselines:           " << baselines.size() << "\n"
              << "Indexed Links:         " << totalLinks
              << " (" << relationTypesSeen.size() << "/15 relation types)\n"
              << "  Suspect Links:       " << suspectLinks.size() << "\n"
              << "  Broken Links:        " << brokenLinks << "\n"
              << "Attachments:           " << totalAttachments << "\n"
              << "BL-001 vs BL-002 Diff: " << diff12.items.size() << " changed, " << diff12.unchangedCount << " unchanged\n"
              << "BL-002 vs BL-003 Diff: " << diff23.items.size() << " changed, " << diff23.unchangedCount << " unchanged\n"
              << "BL-003 vs Live Diff:   " << diff3Live.items.size() << " changed, " << diff3Live.unchangedCount << " unchanged\n";

    return 0;
}
