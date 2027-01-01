#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <atomic>

#include "core/export/ExportService.h"
#include "core/service/GitService.h"
#include "core/service/LifecycleService.h"
#include "core/service/WikiService.h"
#include "core/service/WorkspaceService.h"

using namespace plm;

class TestCoreBatchB : public QObject {
    Q_OBJECT

private:
    static bool runGit(const QString& dir, const QStringList& args) {
        QProcess proc;
        proc.setWorkingDirectory(dir);
        proc.start(QStringLiteral("git"), args);
        return proc.waitForFinished(5000) && proc.exitCode() == 0;
    }

    static bool writeFile(const QString& path, const QByteArray& data) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return false;
        return f.write(data) == data.size();
    }

    struct SeededWorkspace {
        QTemporaryDir dir;
        WorkspaceService ws;
        QString subPath = QStringLiteral("subprojects/powertrain");
    };

    static void seedRichWorkspace(SeededWorkspace& s) {
        QVERIFY(s.dir.isValid());
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Apollo Rover"), QStringLiteral("APL"), QStringLiteral("nasa_se"));
        QVERIFY(s.ws.createWorkspace(s.dir.path(), rootCfg, true, QStringLiteral("nasa_se")));

        auto subCfg = makeDefaultProjectConfig(QStringLiteral("Powertrain"), QStringLiteral("PT"), QStringLiteral("nasa_se"));
        subCfg.inherits = true;
        QVERIFY(s.ws.createSubproject(QString(), QStringLiteral("powertrain"), subCfg));

        // Requirement Specs
        RequirementSpec spec1;
        spec1.id = QStringLiteral("APL-SPEC-001");
        spec1.title = QStringLiteral("System Requirements <Core & Safety>");
        spec1.docType = QStringLiteral("SyRS");
        spec1.owner = QStringLiteral("Alice");
        spec1.description = QStringLiteral("Primary vehicle requirements");
        spec1.version = QStringLiteral("1.2");
        QVERIFY(s.ws.saveRequirementSpec(QString(), spec1));

        RequirementSpec spec2;
        spec2.id = QStringLiteral("PT-SPEC-001");
        spec2.title = QStringLiteral("Powertrain Spec");
        spec2.docType = QStringLiteral("HRS");
        spec2.owner = QStringLiteral("Bob");
        QVERIFY(s.ws.saveRequirementSpec(s.subPath, spec2));

        // Hierarchical Requirements (1 -> 1.1 -> 1.1.1)
        Requirement h1;
        h1.id = QStringLiteral("APL-REQ-001");
        h1.specId = spec1.id;
        h1.itemKind = QStringLiteral("Heading");
        h1.title = QStringLiteral("Braking Subsystem");
        h1.statement = QStringLiteral("Section covering braking performance and redundancy.");
        QVERIFY(s.ws.saveRequirement(QString(), h1));

        Requirement r11;
        r11.id = QStringLiteral("APL-REQ-002");
        r11.specId = spec1.id;
        r11.parentReqId = h1.id;
        r11.itemKind = QStringLiteral("Requirement");
        r11.title = QStringLiteral("Emergency Stopping Distance");
        r11.status = QStringLiteral("Approved");
        r11.priority = QStringLiteral("Must");
        r11.safetyLevel = QStringLiteral("ASIL-D");
        r11.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Analysis")};
        r11.version = QStringLiteral("2.0");
        r11.owner = QStringLiteral("Alice");
        r11.statement = QStringLiteral("The vehicle shall stop within 15 m from 60 km/h, even under \"wet\" conditions.\nLine 2 detail.");
        r11.rationale = QStringLiteral("Prevents collision & meets ISO <26262> safety goal.");
        r11.acceptanceThreshold = {QStringLiteral("15"), QStringLiteral("0.5"), QStringLiteral("m")};
        QVERIFY(s.ws.saveRequirement(QString(), r11));

        Requirement r111;
        r111.id = QStringLiteral("APL-REQ-003");
        r111.specId = spec1.id;
        r111.parentReqId = r11.id;
        r111.itemKind = QStringLiteral("Requirement");
        r111.title = QStringLiteral("Hydraulic Dual-Circuit Redundancy");
        r111.status = QStringLiteral("Verified");
        r111.priority = QStringLiteral("Must");
        r111.safetyLevel = QStringLiteral("ASIL-C");
        r111.verificationMethods = {QStringLiteral("Inspection")};
        r111.version = QStringLiteral("1.1");
        r111.statement = QStringLiteral("Two independent hydraulic circuits shall operate.");
        QVERIFY(s.ws.saveRequirement(QString(), r111));

        Requirement subReq;
        subReq.id = QStringLiteral("PT-REQ-001");
        subReq.specId = spec2.id;
        subReq.title = QStringLiteral("Inverter Thermal Limit");
        subReq.status = QStringLiteral("Approved");
        subReq.priority = QStringLiteral("Should");
        subReq.statement = QStringLiteral("Inverter IGBT junction temperature shall stay <= 125 C.");
        QVERIFY(s.ws.saveRequirement(s.subPath, subReq));

        // Work Items
        WorkItem wi1;
        wi1.id = QStringLiteral("APL-TASK-001");
        wi1.workItemType = QStringLiteral("Task");
        wi1.summary = QStringLiteral("Design dual master cylinder, \"rev B\"");
        wi1.status = QStringLiteral("InProgress");
        wi1.priority = QStringLiteral("P1-Critical");
        wi1.owner = QStringLiteral("Carol");
        wi1.storyPoints = 5;
        wi1.wsjf = {8, 5, 5, 3};
        QVERIFY(s.ws.saveWorkItem(QString(), wi1));

        WorkItem wiSub;
        wiSub.id = QStringLiteral("PT-TASK-001");
        wiSub.workItemType = QStringLiteral("Defect");
        wiSub.summary = QStringLiteral("Inverter heatsink warp");
        wiSub.status = QStringLiteral("New");
        wiSub.severity = QStringLiteral("Critical");
        QVERIFY(s.ws.saveWorkItem(s.subPath, wiSub));

        // FMEA Analysis & Items
        FmeaAnalysis fa;
        fa.id = QStringLiteral("APL-FMEA-001");
        fa.title = QStringLiteral("Braking System DFMEA");
        fa.fmeaType = QStringLiteral("DFMEA");
        fa.standard = QStringLiteral("AIAG-VDA-2019");
        fa.teamMembers = {QStringLiteral("Alice"), QStringLiteral("Carol")};
        fa.scopeBoundaries = QStringLiteral("Pedal box to calipers");
        QVERIFY(s.ws.saveFmeaAnalysis(QString(), fa));

        FmeaItem fHighOpen;
        fHighOpen.id = QStringLiteral("APL-FI-001");
        fHighOpen.analysisId = fa.id;
        fHighOpen.fmeaType = QStringLiteral("UFMEA");
        fHighOpen.itemComponent = QStringLiteral("Brake Line");
        fHighOpen.functionDesc = QStringLiteral("Transmit hydraulic pressure");
        fHighOpen.failureMode = QStringLiteral("Hose rupture under peak load");
        fHighOpen.effectLocal = QStringLiteral("Loss of circuit pressure");
        fHighOpen.effectSystem = QStringLiteral("50% braking loss");
        fHighOpen.severity = 9;
        fHighOpen.occurrence = 5;
        fHighOpen.detection = 5;
        fHighOpen.riskStatus = QStringLiteral("Open");
        fHighOpen.residualRiskNotes = QStringLiteral("Awaiting braided PTFE hose qualification");
        QVERIFY(s.ws.saveFmeaItem(QString(), fHighOpen));

        FmeaItem fMitigated;
        fMitigated.id = QStringLiteral("APL-FI-002");
        fMitigated.analysisId = fa.id;
        fMitigated.fmeaType = QStringLiteral("SWFMEA");
        fMitigated.itemComponent = QStringLiteral("Master Cylinder Seal");
        fMitigated.failureMode = QStringLiteral("Slow fluid seepage");
        fMitigated.severity = 8;
        fMitigated.occurrence = 6;
        fMitigated.detection = 4;
        fMitigated.riskStatus = QStringLiteral("Mitigated");
        fMitigated.residualRiskNotes = QStringLiteral("Residual risk acceptable after dual lip seal verification");
        fMitigated.postSeverity = 8;
        fMitigated.postOccurrence = 2;
        fMitigated.postDetection = 2;
        QVERIFY(s.ws.saveFmeaItem(QString(), fMitigated));

        // First-class FMEA Mitigations
        FmeaMitigation mitOpen;
        mitOpen.id = QStringLiteral("APL-MIT-001");
        mitOpen.title = QStringLiteral("Upgrade Brake Hose to Braided PTFE");
        mitOpen.mitigationType = QStringLiteral("Prevention");
        mitOpen.controlStrategy = QStringLiteral("InherentlySafeDesign");
        mitOpen.recommendedAction = QStringLiteral("Upgrade to braided PTFE hose & add pressure sensor");
        mitOpen.owner = QStringLiteral("Carol");
        mitOpen.targetDate = QStringLiteral("2026-08-15");
        mitOpen.status = QStringLiteral("InProgress");
        QVERIFY(s.ws.saveFmeaMitigation(QString(), mitOpen));

        FmeaMitigation mitVerified;
        mitVerified.id = QStringLiteral("APL-MIT-002");
        mitVerified.title = QStringLiteral("Dual EPDM Lip Seal Redesign");
        mitVerified.mitigationType = QStringLiteral("Prevention");
        mitVerified.controlStrategy = QStringLiteral("ProtectiveMeasure");
        mitVerified.recommendedAction = QStringLiteral("Dual EPDM lip seal");
        mitVerified.owner = QStringLiteral("Alice");
        mitVerified.targetDate = QStringLiteral("2026-05-01");
        mitVerified.status = QStringLiteral("Verified");
        mitVerified.actionsTaken = QStringLiteral("Replaced with dual lip seal");
        mitVerified.completionDate = QStringLiteral("2026-04-28");
        mitVerified.verificationNotes = QStringLiteral("Passed 100k cycle pressure endurance soak");
        QVERIFY(s.ws.saveFmeaMitigation(QString(), mitVerified));

        // Tests: Cases, Plan with Builds, Executions (Pass, Fail, Blocked, NotRun)
        auto makeTc = [&](const QString& id, const QString& title, const QString& proj) {
            TestCase tc;
            tc.id = id;
            tc.title = title;
            tc.status = QStringLiteral("Approved");
            tc.importance = QStringLiteral("High");
            tc.testLevel = QStringLiteral("System");
            tc.executionType = QStringLiteral("Track/Field");
            tc.steps = {{1, QStringLiteral("Accelerate to 60 km/h"), QStringLiteral("Dry track"), QStringLiteral("Stop <= 15 m")}};
            QVERIFY(s.ws.saveTestCase(proj, tc));
        };
        makeTc(QStringLiteral("APL-TC-001"), QStringLiteral("Dry Emergency Stop Test"), QString());
        makeTc(QStringLiteral("APL-TC-002"), QStringLiteral("Wet Emergency Stop Test"), QString());
        makeTc(QStringLiteral("APL-TC-003"), QStringLiteral("Single-Circuit Redundancy Test"), QString());
        makeTc(QStringLiteral("APL-TC-004"), QStringLiteral("Cold Soak Brake Test"), QString());

        TestBuild b1;
        b1.id = QStringLiteral("APL-BLD-001");
        b1.name = QStringLiteral("Proto Rev A");
        b1.releaseDate = QStringLiteral("2026-04-01");
        b1.hardwareRev = QStringLiteral("HW-1.0");
        b1.firmwareRev = QStringLiteral("FW-0.9");
        b1.notes = QStringLiteral("Initial bench");
        QVERIFY(s.ws.saveTestBuild(QString(), b1));

        TestBuild b2;
        b2.id = QStringLiteral("APL-BLD-002");
        b2.name = QStringLiteral("Proto Rev B");
        b2.releaseDate = QStringLiteral("2026-05-10");
        b2.hardwareRev = QStringLiteral("HW-1.1");
        b2.firmwareRev = QStringLiteral("FW-1.0");
        b2.notes = QStringLiteral("Track build");
        QVERIFY(s.ws.saveTestBuild(QString(), b2));

        TestPlan tp;
        tp.id = QStringLiteral("APL-TP-001");
        tp.title = QStringLiteral("Brake System Verification Plan");
        tp.owner = QStringLiteral("Dave");
        tp.scope = QStringLiteral("Full vehicle braking campaign");
        tp.entryCriteria = QStringLiteral("Hardware build complete");
        tp.exitCriteria = QStringLiteral("100% safety cases pass");
        tp.buildIds = {b1.id, b2.id};
        tp.testCaseIds = {QStringLiteral("APL-TC-001"), QStringLiteral("APL-TC-002"), QStringLiteral("APL-TC-003"), QStringLiteral("APL-TC-004")};
        QVERIFY(s.ws.saveTestPlan(QString(), tp));

        auto saveExec = [&](const QString& id, const QString& tcId, const QString& status, const QString& build, const QString& at, const QString& notes) {
            TestExecution ex;
            ex.id = id;
            ex.testPlanId = tp.id;
            ex.testCaseId = tcId;
            ex.buildId = build;
            ex.executedBy = QStringLiteral("Dave");
            ex.executedAt = at;
            ex.uutId = QStringLiteral("SN-001");
            ex.overallStatus = status;
            ex.summaryNotes = notes;
            QVERIFY(s.ws.saveTestExecution(QString(), ex));
        };
        saveExec(QStringLiteral("APL-EX-001"), QStringLiteral("APL-TC-001"), QStringLiteral("Pass"), b2.id, QStringLiteral("2026-05-12T10:00:00Z"), QStringLiteral("Stopped in 13.8 m"));
        saveExec(QStringLiteral("APL-EX-002"), QStringLiteral("APL-TC-002"), QStringLiteral("Fail"), b2.id, QStringLiteral("2026-05-12T11:00:00Z"), QStringLiteral("Stopped in 16.2 m"));
        saveExec(QStringLiteral("APL-EX-003"), QStringLiteral("APL-TC-003"), QStringLiteral("Blocked"), b2.id, QStringLiteral("2026-05-12T12:00:00Z"), QStringLiteral("Sensor harness damaged"));
        // APL-TC-004 intentionally NotRun

        // Traceability Links (clean chain: FmeaMitigation -> FmeaItem, WorkItem -> FmeaMitigation, TestCase -> FmeaMitigation)
        QVERIFY(s.ws.addLink(QStringLiteral("APL-TC-001"), QStringLiteral("APL-REQ-002"), QStringLiteral("verifies")));
        QVERIFY(s.ws.addLink(QStringLiteral("APL-TASK-001"), QStringLiteral("APL-REQ-002"), QStringLiteral("implements")));
        QVERIFY(s.ws.addLink(QStringLiteral("APL-MIT-001"), QStringLiteral("APL-FI-001"), QStringLiteral("mitigates")));
        QVERIFY(s.ws.addLink(QStringLiteral("APL-MIT-002"), QStringLiteral("APL-FI-002"), QStringLiteral("mitigates")));
        QVERIFY(s.ws.addLink(QStringLiteral("APL-TASK-001"), QStringLiteral("APL-MIT-001"), QStringLiteral("implements")));
        QVERIFY(s.ws.addLink(QStringLiteral("APL-TC-001"), QStringLiteral("APL-MIT-002"), QStringLiteral("verifies")));
    }

private slots:
    // -----------------------------------------------------------------------
    // 1. CSV Escaping & All 6 CSV / TSV Exporters
    // -----------------------------------------------------------------------
    void csvEscapingAndAllCsvExporters() {
        // RFC 4180 escaping unit tests
        QCOMPARE(ExportService::escapeCsvField(QStringLiteral("plain")), QStringLiteral("plain"));
        QCOMPARE(ExportService::escapeCsvField(QStringLiteral("a,b")), QStringLiteral("\"a,b\""));
        QCOMPARE(ExportService::escapeCsvField(QStringLiteral("say \"hi\"")), QStringLiteral("\"say \"\"hi\"\"\""));
        QCOMPARE(ExportService::escapeCsvField(QStringLiteral("line1\nline2")), QStringLiteral("\"line1\nline2\""));
        QCOMPARE(ExportService::escapeCsvField(QStringLiteral("a,b"), QLatin1Char('\t')), QStringLiteral("a,b"));
        QCOMPARE(ExportService::escapeCsvField(QStringLiteral("a\tb"), QLatin1Char('\t')), QStringLiteral("\"a\tb\""));

        SeededWorkspace s;
        seedRichWorkspace(s);

        // Requirements CSV (root + subproject vs root only)
        const QString reqCsvAll = ExportService::exportRequirementsCsv(s.ws, QString(), true, QLatin1Char(','));
        QVERIFY(reqCsvAll.startsWith(QStringLiteral("ID,Project,Spec ID,")));
        QVERIFY(reqCsvAll.contains(QStringLiteral("APL-REQ-002")));
        QVERIFY(reqCsvAll.contains(QStringLiteral("PT-REQ-001")));
        // Verify RFC 4180 quoting of comma + double-quotes + newline in APL-REQ-002 statement
        QVERIFY(reqCsvAll.contains(QStringLiteral("\"The vehicle shall stop within 15 m from 60 km/h, even under \"\"wet\"\" conditions.\nLine 2 detail.\"")));

        const QString reqCsvRootOnly = ExportService::exportRequirementsCsv(s.ws, QString(), false, QLatin1Char(','));
        QVERIFY(reqCsvRootOnly.contains(QStringLiteral("APL-REQ-002")));
        QVERIFY(!reqCsvRootOnly.contains(QStringLiteral("PT-REQ-001")));

        // TSV separator test
        const QString reqTsv = ExportService::exportRequirementsCsv(s.ws, QString(), true, QLatin1Char('\t'));
        QVERIFY(reqTsv.startsWith(QStringLiteral("ID\tProject\tSpec ID\t")));

        // WorkItems CSV
        const QString wiCsv = ExportService::exportWorkItemsCsv(s.ws, QString(), true, QLatin1Char(','));
        QVERIFY(wiCsv.contains(QStringLiteral("APL-TASK-001")));
        QVERIFY(wiCsv.contains(QStringLiteral("PT-TASK-001")));
        QVERIFY(wiCsv.contains(QStringLiteral("\"Design dual master cylinder, \"\"rev B\"\"\"")));
        QVERIFY(wiCsv.contains(QStringLiteral("6.00"))); // WSJF = (8+5+5)/3 = 6.00

        // FMEA CSV (with FMEA Type, Risk Status, Residual Risk Notes & resolved Linked Mitigations)
        const QString fmeaCsv = ExportService::exportFmeaCsv(s.ws, QString(), true, QLatin1Char(','));
        QVERIFY(fmeaCsv.startsWith(QStringLiteral("ID,Project,Analysis ID,FMEA Type,")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("Risk Status,Residual Risk Notes")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("Linked Mitigations")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("APL-FI-001")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("UFMEA")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("APL-FI-002")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("SWFMEA")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("225"))); // 9*5*5
        QVERIFY(fmeaCsv.contains(QStringLiteral("32")));  // Post RPN = 8*2*2
        QVERIFY(fmeaCsv.contains(QStringLiteral("APL-MIT-001")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("APL-MIT-002")));
        QVERIFY(fmeaCsv.contains(QStringLiteral("Awaiting braided PTFE hose qualification")));

        // FMEA Mitigations CSV & TSV
        const QString mitCsv = ExportService::exportFmeaMitigationsCsv(s.ws, QString(), true, QLatin1Char(','));
        QVERIFY(mitCsv.startsWith(QStringLiteral("ID,Project,Version,Title,Mitigation Type,Control Strategy,Status,Owner,Target Date,Completion Date,Recommended Action,Actions Taken,Verification Notes,Mitigated Failure Modes,")));
        QVERIFY(mitCsv.contains(QStringLiteral("APL-MIT-001")));
        QVERIFY(mitCsv.contains(QStringLiteral("Upgrade Brake Hose to Braided PTFE")));
        QVERIFY(mitCsv.contains(QStringLiteral("InherentlySafeDesign")));
        QVERIFY(mitCsv.contains(QStringLiteral("APL-FI-001")));
        QVERIFY(mitCsv.contains(QStringLiteral("APL-MIT-002")));
        QVERIFY(mitCsv.contains(QStringLiteral("Passed 100k cycle pressure endurance soak")));
        QVERIFY(mitCsv.contains(QStringLiteral("APL-FI-002")));
        const QString mitTsv = ExportService::exportFmeaMitigationsCsv(s.ws, QString(), true, QLatin1Char('\t'));
        QVERIFY(mitTsv.startsWith(QStringLiteral("ID\tProject\tVersion\tTitle\t")));

        // Tests CSV
        const QString testsCsv = ExportService::exportTestsCsv(s.ws, QString(), true, QLatin1Char(','));
        QVERIFY(testsCsv.contains(QStringLiteral("APL-TC-001")));
        QVERIFY(testsCsv.contains(QStringLiteral("Pass")));
        QVERIFY(testsCsv.contains(QStringLiteral("Fail")));
        QVERIFY(testsCsv.contains(QStringLiteral("Blocked")));
        QVERIFY(testsCsv.contains(QStringLiteral("NotRun")));

        // Traceability Matrix CSV
        const QString traceCsv = ExportService::exportTraceabilityMatrixCsv(s.ws, QString(), true, QLatin1Char(','));
        QVERIFY(traceCsv.startsWith(QStringLiteral("Source ID,Source Type,")));
        QVERIFY(traceCsv.contains(QStringLiteral("APL-TC-001")));
        QVERIFY(traceCsv.contains(QStringLiteral("verifies")));
        QVERIFY(traceCsv.contains(QStringLiteral("APL-REQ-002")));
        QVERIFY(traceCsv.contains(QStringLiteral("APL-MIT-001")));
        QVERIFY(traceCsv.contains(QStringLiteral("mitigates")));
        QVERIFY(traceCsv.contains(QStringLiteral("APL-FI-001")));
        QVERIFY(traceCsv.contains(QStringLiteral("APL-TASK-001")));
        QVERIFY(traceCsv.contains(QStringLiteral("implements")));
    }

    // -----------------------------------------------------------------------
    // 2. Rich Markdown & HTML Exporters (Req Spec, Test Report, FMEA, Baseline)
    // -----------------------------------------------------------------------
    void richMarkdownAndHtmlExporters() {
        SeededWorkspace s;
        seedRichWorkspace(s);

        // --- Requirement Spec Markdown & HTML ---
        const QString reqMdSingle = ExportService::exportRequirementSpecMarkdown(
            s.ws, QString(), true, QStringLiteral("APL-SPEC-001"));
        QVERIFY(reqMdSingle.contains(QStringLiteral("APL-SPEC-001")));
        QVERIFY(!reqMdSingle.contains(QStringLiteral("PT-SPEC-001")));
        // Verify hierarchical numbering 1, 1.1, 1.1.1 & heading vs requirement
        QVERIFY(reqMdSingle.contains(QStringLiteral("### 1 Braking Subsystem")));
        QVERIFY(reqMdSingle.contains(QStringLiteral("#### 1.1 [APL-REQ-002] Emergency Stopping Distance")));
        QVERIFY(reqMdSingle.contains(QStringLiteral("##### 1.1.1 [APL-REQ-003] Hydraulic Dual-Circuit Redundancy")));
        // Verify key requirement attributes & linked IDs
        QVERIFY(reqMdSingle.contains(QStringLiteral("ASIL-D")));
        QVERIFY(reqMdSingle.contains(QStringLiteral("Test, Analysis")));
        QVERIFY(reqMdSingle.contains(QStringLiteral("v2.0")));
        QVERIFY(reqMdSingle.contains(QStringLiteral("Prevents collision")));
        QVERIFY(reqMdSingle.contains(QStringLiteral("APL-TC-001")));

        const QString reqMdAll = ExportService::exportRequirementSpecMarkdown(s.ws, QString(), true);
        QVERIFY(reqMdAll.contains(QStringLiteral("APL-SPEC-001")));
        QVERIFY(reqMdAll.contains(QStringLiteral("PT-SPEC-001")));

        const QString reqHtml = ExportService::exportRequirementSpecHtml(
            s.ws, QString(), true, QStringLiteral("APL-SPEC-001"));
        QVERIFY(reqHtml.startsWith(QStringLiteral("<!DOCTYPE html>")));
        QVERIFY(reqHtml.contains(QStringLiteral("<style>")));
        QVERIFY(reqHtml.contains(QStringLiteral("1.1.1")));
        // HTML entities properly escaped
        QVERIFY(reqHtml.contains(QStringLiteral("&lt;Core &amp; Safety&gt;")));
        QVERIFY(reqHtml.contains(QStringLiteral("&lt;26262&gt;")));

        // --- Test Report Markdown & HTML ---
        const QString testMd = ExportService::exportTestReportMarkdown(
            s.ws, QString(), true, QStringLiteral("APL-TP-001"));
        QVERIFY(testMd.contains(QStringLiteral("APL-TP-001")));
        QVERIFY(testMd.contains(QStringLiteral("Proto Rev B")));
        QVERIFY(testMd.contains(QStringLiteral("| 4 | 3 | 1 | 0 | 1 | 1 | 1 | 25.0% |")));
        QVERIFY(testMd.contains(QStringLiteral("Stopped in 13.8 m")));
        QVERIFY(testMd.contains(QStringLiteral("APL-TC-004")));

        const QString testHtml = ExportService::exportTestReportHtml(
            s.ws, QString(), true, QStringLiteral("APL-TP-001"));
        QVERIFY(testHtml.contains(QStringLiteral("<!DOCTYPE html>")));
        QVERIFY(testHtml.contains(QStringLiteral("Brake System Verification Plan")));
        QVERIFY(testHtml.contains(QStringLiteral("APL-BLD-002")));
        QVERIFY(testHtml.contains(QStringLiteral("Proto Rev B")));
        QVERIFY(testHtml.contains(QStringLiteral("HW-1.1")));
        QVERIFY(testHtml.contains(QStringLiteral("FW-1.0")));
        QVERIFY(testHtml.contains(QStringLiteral("NotRun")));

        // --- FMEA Report Markdown & HTML ---
        const QString fmeaMd = ExportService::exportFmeaReportMarkdown(
            s.ws, QString(), true, QStringLiteral("APL-FMEA-001"));
        QVERIFY(fmeaMd.contains(QStringLiteral("Braking System DFMEA")));
        QVERIFY(fmeaMd.contains(QStringLiteral("## FMEA Suite: APL-FMEA-001")));
        QVERIFY(fmeaMd.contains(QStringLiteral("| ID | Type | Component |")));
        QVERIFY(fmeaMd.contains(QStringLiteral("| APL-FI-001 | UFMEA |")));
        QVERIFY(fmeaMd.contains(QStringLiteral("| APL-FI-002 | SWFMEA |")));
        QVERIFY(fmeaMd.contains(QStringLiteral("Total Mitigations | Verified Mitigations | Open Mitigations")));
        QVERIFY(fmeaMd.contains(QStringLiteral("| 2 | 2 / 0 / 0 | 1 / 0 / 1 | 1 | 2 | 1 | 1 |")));
        QVERIFY(fmeaMd.contains(QStringLiteral("## Open High Action Priority Items")));
        QVERIFY(fmeaMd.contains(QStringLiteral("APL-FI-001")));
        QVERIFY(fmeaMd.contains(QStringLiteral("9/5/5")));
        QVERIFY(fmeaMd.contains(QStringLiteral("225")));
        QVERIFY(fmeaMd.contains(QStringLiteral("8/2/2"))); // Post S/O/D for APL-FI-002
        QVERIFY(fmeaMd.contains(QStringLiteral("32")));    // Post RPN for APL-FI-002
        QVERIFY(fmeaMd.contains(QStringLiteral("## Mitigation Actions Register")));
        QVERIFY(fmeaMd.contains(QStringLiteral("APL-MIT-001")));
        QVERIFY(fmeaMd.contains(QStringLiteral("APL-MIT-002")));
        QVERIFY(fmeaMd.contains(QStringLiteral("Upgrade to braided PTFE hose")));
        QVERIFY(fmeaMd.contains(QStringLiteral("Passed 100k cycle pressure endurance soak")));

        const QString fmeaHtml = ExportService::exportFmeaReportHtml(
            s.ws, QString(), true, QStringLiteral("APL-FMEA-001"));
        QVERIFY(fmeaHtml.contains(QStringLiteral("Open High Action Priority Summary")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("FMEA Suites")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("<h2>FMEA Suite: APL-FMEA-001")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("UFMEA")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("SWFMEA")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("Total Mitigations")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("Verified Mitigations")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("Open Mitigations")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("Mitigation Actions Register")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("APL-FI-001")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("APL-FI-002")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("APL-MIT-001")));
        QVERIFY(fmeaHtml.contains(QStringLiteral("APL-MIT-002")));

        // --- Baseline Package Markdown & HTML (with diff + linked phase gate readiness) ---
        Baseline bl1 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("APL-BL-001"), QStringLiteral("SRR Baseline v1"),
            QStringLiteral("Initial freeze"), QStringLiteral("Alice"),
            QStringLiteral("phase-a"), QString(), s.ws.index(), QString(), true);
        bl1.projectPath = QString();
        QVERIFY(s.ws.saveBaseline(QString(), bl1));

        // Mutate workspace before BL-002: modify APL-REQ-002, add APL-REQ-004, remove PT-TASK-001
        auto req2Opt = s.ws.findRequirementById(QStringLiteral("APL-REQ-002"));
        QVERIFY(req2Opt.has_value());
        req2Opt->status = QStringLiteral("Verified");
        req2Opt->version = QStringLiteral("2.1");
        QVERIFY(s.ws.saveRequirement(QString(), *req2Opt));

        Requirement reqNew;
        reqNew.id = QStringLiteral("APL-REQ-004");
        reqNew.specId = QStringLiteral("APL-SPEC-001");
        reqNew.title = QStringLiteral("Brake Fluid Boiling Point");
        reqNew.status = QStringLiteral("Approved");
        QVERIFY(s.ws.saveRequirement(QString(), reqNew));

        QVERIFY(s.ws.deleteWorkItem(s.subPath, QStringLiteral("PT-TASK-001")));

        Baseline bl2 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("APL-BL-002"), QStringLiteral("SRR Baseline v2"),
            QStringLiteral("Updated freeze after review"), QStringLiteral("Alice"),
            QStringLiteral("phase-a"), QString(), s.ws.index(), QString(), true);
        bl2.projectPath = QString();
        QVERIFY(s.ws.saveBaseline(QString(), bl2));

        const QString blMd = ExportService::exportBaselinePackageMarkdown(s.ws, bl2, bl1);
        QVERIFY(blMd.contains(QStringLiteral("APL-BL-002")));
        QVERIFY(blMd.contains(QStringLiteral("## Artifact Summary by Type")));
        QVERIFY(blMd.contains(QStringLiteral("## Gate Readiness Status (SRR")));
        QVERIFY(blMd.contains(QStringLiteral("requirements.approved_min")));
        QVERIFY(blMd.contains(QStringLiteral("## Comparison vs. Previous Baseline")));
        QVERIFY(blMd.contains(QStringLiteral("APL-REQ-004")));
        QVERIFY(blMd.contains(QStringLiteral("Added")));
        QVERIFY(blMd.contains(QStringLiteral("PT-TASK-001")));
        QVERIFY(blMd.contains(QStringLiteral("Removed")));
        QVERIFY(blMd.contains(QStringLiteral("Modified")));
        QVERIFY(blMd.contains(QStringLiteral("status")));
        QVERIFY(blMd.contains(QStringLiteral("version")));
        QVERIFY(blMd.contains(QStringLiteral("## Artifact Snapshot Inventory")));

        const QString blHtml = ExportService::exportBaselinePackageHtml(s.ws, bl2, bl1);
        QVERIFY(blHtml.contains(QStringLiteral("<!DOCTYPE html>")));
        QVERIFY(blHtml.contains(QStringLiteral("Gate Readiness Status")));
        QVERIFY(blHtml.contains(QStringLiteral("Comparison vs. Previous Baseline")));
        QVERIFY(blHtml.contains(QStringLiteral("APL-REQ-004")));
        QVERIFY(blHtml.contains(QStringLiteral("status, version")));
    }

    // -----------------------------------------------------------------------
    // 3. File Write & Real PDF Export via QPdfWriter
    // -----------------------------------------------------------------------
    void fileWriteAndPdfExport() {
        SeededWorkspace s;
        seedRichWorkspace(s);

        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());

        // writeTextFile creates nested directories
        const QString mdPath = outDir.filePath(QStringLiteral("reports/nested/spec.md"));
        const QString mdContent = ExportService::exportRequirementSpecMarkdown(s.ws, QString(), true);
        QString err;
        QVERIFY2(ExportService::writeTextFile(mdPath, mdContent, &err), qPrintable(err));
        QVERIFY(QFileInfo::exists(mdPath));
        QFile readBack(mdPath);
        QVERIFY(readBack.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(readBack.readAll()), mdContent);

        // Empty path fails cleanly
        QString emptyErr;
        QVERIFY(!ExportService::writeTextFile(QString(), QStringLiteral("x"), &emptyErr));
        QVERIFY(!emptyErr.isEmpty());

        // Real PDF generation via QPdfWriter + QTextDocument (QGuiApplication active via QTEST_MAIN + offscreen)
        QVERIFY(QGuiApplication::instance() != nullptr);
        const QString html = ExportService::exportRequirementSpecHtml(s.ws, QString(), true);
        const QString pdfPath = outDir.filePath(QStringLiteral("reports/pdf/requirement_spec.pdf"));
        QString pdfErr;
        QVERIFY2(ExportService::exportHtmlToPdf(html, pdfPath, QStringLiteral("Apollo Spec"), &pdfErr), qPrintable(pdfErr));

        QFile pdfFile(pdfPath);
        QVERIFY(pdfFile.exists());
        QVERIFY2(pdfFile.size() > 500, "Generated PDF should be non-trivial in size");
        QVERIFY(pdfFile.open(QIODevice::ReadOnly));
        const QByteArray magic = pdfFile.read(5);
        QCOMPARE(magic, QByteArray("%PDF-"));

        // Empty PDF path fails cleanly
        QString badPdfErr;
        QVERIFY(!ExportService::exportHtmlToPdf(html, QString(), {}, &badPdfErr));
        QVERIFY(!badPdfErr.isEmpty());
    }

    // -----------------------------------------------------------------------
    // 4. WikiService: Headings, References & Templates
    // -----------------------------------------------------------------------
    void wikiHeadingsReferencesAndTemplates() {
        const QString md = QStringLiteral(
            "# System Architecture\n"
            "\n"
            "References [[APL-REQ-002]] and [[APL-TC-001|Dry Stop Test]] and [[WIKI:design/power.md]].\n"
            "Duplicate ref [[APL-REQ-002]].\n"
            "\n"
            "```python\n"
            "# Not a heading inside backtick fence\n"
            "## Also ignored\n"
            "x = '[[FAKE-IN-CODE]]'\n"
            "```\n"
            "\n"
            "## Overview\n"
            "### Power Bus ##\n"
            "\n"
            "~~~\n"
            "# Not a heading inside tilde fence\n"
            "[[FAKE-IN-TILDE]]\n"
            "~~~\n"
            "\n"
            "## Overview\n"
            "###### Deepest Level\n");

        const auto headings = WikiService::extractHeadings(md);
        QCOMPARE(headings.size(), 5);
        QCOMPARE(headings[0].level, 1);
        QCOMPARE(headings[0].title, QStringLiteral("System Architecture"));
        QCOMPARE(headings[0].lineNumber, 1);
        QCOMPARE(headings[0].anchor, QStringLiteral("system-architecture"));

        QCOMPARE(headings[1].level, 2);
        QCOMPARE(headings[1].title, QStringLiteral("Overview"));
        QCOMPARE(headings[1].lineNumber, 12);
        QCOMPARE(headings[1].anchor, QStringLiteral("overview"));

        QCOMPARE(headings[2].level, 3);
        QCOMPARE(headings[2].title, QStringLiteral("Power Bus"));
        QCOMPARE(headings[2].anchor, QStringLiteral("power-bus"));

        // Duplicate "Overview" gets deterministic "-1" suffix
        QCOMPARE(headings[3].level, 2);
        QCOMPARE(headings[3].title, QStringLiteral("Overview"));
        QCOMPARE(headings[3].anchor, QStringLiteral("overview-1"));

        QCOMPARE(headings[4].level, 6);
        QCOMPARE(headings[4].title, QStringLiteral("Deepest Level"));
        QCOMPARE(headings[4].anchor, QStringLiteral("deepest-level"));

        // Referenced IDs (unique, sorted, code fences ignored, alias stripped)
        const QStringList refs = WikiService::extractReferencedIds(md);
        QCOMPARE(refs, (QStringList{
            QStringLiteral("APL-REQ-002"),
            QStringLiteral("APL-TC-001"),
            QStringLiteral("WIKI:design/power.md")
        }));

        // All 5 templates
        const auto templates = WikiService::availableTemplates();
        QCOMPARE(templates.size(), 5);
        const QStringList expectedIds = {
            QStringLiteral("adr"),
            QStringLiteral("design_doc"),
            QStringLiteral("gate_minutes"),
            QStringLiteral("test_summary"),
            QStringLiteral("meeting_notes")
        };
        for (int i = 0; i < expectedIds.size(); ++i) {
            QCOMPARE(templates[i].id, expectedIds[i]);
            QVERIFY(!templates[i].name.isEmpty());
            QVERIFY(!templates[i].description.isEmpty());
            QVERIFY(!templates[i].suggestedFolder.isEmpty());

            const QString rendered = WikiService::renderTemplate(
                templates[i].id, QStringLiteral("Sample Title"), QStringLiteral("Apollo Rover"));
            QVERIFY(rendered.startsWith(QStringLiteral("# Sample Title\n")));
            QVERIFY(rendered.contains(QStringLiteral("Apollo Rover")));
            const auto tplHeadings = WikiService::extractHeadings(rendered);
            QVERIFY2(tplHeadings.size() >= 4, qPrintable(QStringLiteral("Template %1 should have structured headings").arg(templates[i].id)));
        }
    }

    // -----------------------------------------------------------------------
    // 5. SqliteIndex: Wiki Backlinks & Outgoing Artifacts
    // -----------------------------------------------------------------------
    void sqliteIndexWikiBacklinksAndOutgoing() {
        SeededWorkspace s;
        seedRichWorkspace(s);

        WikiPage p1;
        p1.relativePath = QStringLiteral("design/braking.md");
        p1.title = QStringLiteral("Braking Design");
        p1.content = QStringLiteral(
            "# Braking Design\n\n"
            "Satisfies [[APL-REQ-002]] and verified by [[APL-TC-001]].\n"
            "See also [[WIKI:adr/adr-001.md]] and nonexistent [[MISSING-999]].\n");
        QVERIFY(s.ws.saveWikiPage(QString(), p1));

        WikiPage p2;
        p2.relativePath = QStringLiteral("adr/adr-001.md");
        p2.title = QStringLiteral("ADR-001 Dual Hydraulic Circuit");
        p2.content = QStringLiteral(
            "# ADR-001 Dual Hydraulic Circuit\n\n"
            "Drives [[APL-REQ-002]] and [[APL-REQ-003]].\n");
        QVERIFY(s.ws.saveWikiPage(QString(), p2));

        // Backlinks to APL-REQ-002: must return ONLY the 2 wiki pages, NOT APL-TC-001 or APL-TASK-001
        const auto backlinks = s.ws.index().wikiBacklinks(QStringLiteral("APL-REQ-002"));
        QCOMPARE(backlinks.size(), 2);
        QCOMPARE(backlinks[0].id, QStringLiteral("WIKI:adr/adr-001.md"));
        QCOMPARE(backlinks[0].type, ArtifactType::WikiPage);
        QCOMPARE(backlinks[1].id, QStringLiteral("WIKI:design/braking.md"));
        QCOMPARE(backlinks[1].type, ArtifactType::WikiPage);

        // Wiki-to-wiki backlink: adr-001.md is referenced by design/braking.md
        const auto wikiToWikiBacklinks = s.ws.index().wikiBacklinks(QStringLiteral("WIKI:adr/adr-001.md"));
        QCOMPARE(wikiToWikiBacklinks.size(), 1);
        QCOMPARE(wikiToWikiBacklinks[0].id, QStringLiteral("WIKI:design/braking.md"));

        // Outgoing artifacts from design/braking.md: APL-REQ-002, APL-TC-001, WIKI:adr/adr-001.md (MISSING-999 excluded)
        const auto outgoing = s.ws.index().wikiOutgoingArtifacts(QStringLiteral("WIKI:design/braking.md"));
        QCOMPARE(outgoing.size(), 3);
        QCOMPARE(outgoing[0].id, QStringLiteral("APL-REQ-002"));
        QCOMPARE(outgoing[0].status, QStringLiteral("Approved"));
        QCOMPARE(outgoing[0].type, ArtifactType::Requirement);
        QCOMPARE(outgoing[0].title, QStringLiteral("Emergency Stopping Distance"));

        QCOMPARE(outgoing[1].id, QStringLiteral("APL-TC-001"));
        QCOMPARE(outgoing[1].status, QStringLiteral("Approved"));
        QCOMPARE(outgoing[1].type, ArtifactType::TestCase);

        QCOMPARE(outgoing[2].id, QStringLiteral("WIKI:adr/adr-001.md"));
        QCOMPARE(outgoing[2].type, ArtifactType::WikiPage);
    }

    // -----------------------------------------------------------------------
    // 6. GitService: Non-repo, Real Repo Status, Diff & Async
    // -----------------------------------------------------------------------
    void gitServiceStatusDiffAndAsync() {
        // Non-git directory -> graceful isRepo=false without error
        QTemporaryDir nonRepoDir;
        QVERIFY(nonRepoDir.isValid());
        const GitStatusSummary nonRepoStatus = GitService::inspectStatus(nonRepoDir.path());
        QVERIFY(!nonRepoStatus.isRepo);
        QVERIFY(nonRepoStatus.error.isEmpty());
        QVERIFY(GitService::fileDiff(nonRepoDir.path(), QStringLiteral("foo.txt")).isEmpty());

        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) {
            QSKIP("git executable not installed in test environment");
        }
        QVERIFY(nonRepoStatus.available);

        // Initialize a temporary git repository
        QTemporaryDir repoDir;
        QVERIFY(repoDir.isValid());
        QVERIFY(runGit(repoDir.path(), {QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")}));
        QVERIFY(runGit(repoDir.path(), {QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")}));
        QVERIFY(runGit(repoDir.path(), {QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("PLM Tester")}));

        QVERIFY(writeFile(repoDir.filePath(QStringLiteral("tracked.txt")), "line1\nline2\n"));
        QVERIFY(runGit(repoDir.path(), {QStringLiteral("add"), QStringLiteral("tracked.txt")}));
        QVERIFY(runGit(repoDir.path(), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("Initial commit")}));

        // Clean state
        const GitStatusSummary clean = GitService::inspectStatus(repoDir.path());
        QVERIFY(clean.available);
        QVERIFY(clean.isRepo);
        QCOMPARE(clean.branch, QStringLiteral("main"));
        QCOMPARE(clean.stagedCount, 0);
        QCOMPARE(clean.modifiedCount, 0);
        QCOMPARE(clean.untrackedCount, 0);
        QVERIFY(clean.changedFiles.isEmpty());
        QVERIFY(clean.error.isEmpty());

        // Create staged, modified, and untracked files
        QVERIFY(writeFile(repoDir.filePath(QStringLiteral("staged.txt")), "staged content\n"));
        QVERIFY(runGit(repoDir.path(), {QStringLiteral("add"), QStringLiteral("staged.txt")}));
        QVERIFY(writeFile(repoDir.filePath(QStringLiteral("tracked.txt")), "line1\nline2-modified\n"));
        QVERIFY(writeFile(repoDir.filePath(QStringLiteral("untracked.txt")), "new untracked\n"));

        const GitStatusSummary dirty = GitService::inspectStatus(repoDir.path());
        QVERIFY(dirty.available);
        QVERIFY(dirty.isRepo);
        QCOMPARE(dirty.branch, QStringLiteral("main"));
        QCOMPARE(dirty.stagedCount, 1);
        QCOMPARE(dirty.modifiedCount, 1);
        QCOMPARE(dirty.untrackedCount, 1);
        QCOMPARE(dirty.changedFiles.size(), 3);
        QVERIFY(dirty.changedFiles.contains(QStringLiteral("staged.txt")));
        QVERIFY(dirty.changedFiles.contains(QStringLiteral("tracked.txt")));
        QVERIFY(dirty.changedFiles.contains(QStringLiteral("untracked.txt")));

        // fileDiff on modified working-tree file
        const QString trackedDiff = GitService::fileDiff(repoDir.path(), QStringLiteral("tracked.txt"));
        QVERIFY(trackedDiff.contains(QStringLiteral("-line2")));
        QVERIFY(trackedDiff.contains(QStringLiteral("+line2-modified")));

        // fileDiff on staged-only file (fallback to --cached)
        const QString stagedDiff = GitService::fileDiff(repoDir.path(), QStringLiteral("staged.txt"));
        QVERIFY(stagedDiff.contains(QStringLiteral("+staged content")));

        // Async inspectStatusAsync delivers result on caller's thread
        QObject ctx;
        bool received = false;
        GitStatusSummary asyncResult;
        QThread* callbackThread = nullptr;
        QThread* mainThread = QThread::currentThread();

        GitService::inspectStatusAsync(repoDir.path(), &ctx, [&](GitStatusSummary s) {
            asyncResult = std::move(s);
            callbackThread = QThread::currentThread();
            received = true;
        });

        QTRY_VERIFY_WITH_TIMEOUT(received, 5000);
        QCOMPARE(callbackThread, mainThread);
        QVERIFY(asyncResult.isRepo);
        QCOMPARE(asyncResult.branch, QStringLiteral("main"));
        QCOMPARE(asyncResult.stagedCount, 1);
        QCOMPARE(asyncResult.modifiedCount, 1);
        QCOMPARE(asyncResult.untrackedCount, 1);

        // Destroyed context guard: callback must NOT fire after context deletion
        std::atomic<bool> danglingCalled{false};
        {
            QObject ephemeral;
            GitService::inspectStatusAsync(repoDir.path(), &ephemeral, [&](GitStatusSummary) {
                danglingCalled.store(true);
            });
        }
        QCoreApplication::processEvents();
        QThread::msleep(100);
        QCoreApplication::processEvents();
        QVERIFY(!danglingCalled.load());
    }

    // -----------------------------------------------------------------------
    // 7. Block 1 & 2 ExportService: Requirement::specLevel & TestPlan::buildIds
    // -----------------------------------------------------------------------
    void block1And2ExportSpecLevelAndBuildIdsResolution() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("ExportB12"), QStringLiteral("EB"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false));

        RequirementSpec spec;
        spec.id = QStringLiteral("EB-SPEC-001");
        spec.title = QStringLiteral("Cybersecurity Specification");
        spec.docType = QStringLiteral("SRS");
        QVERIFY(ws.saveRequirementSpec(QString(), spec));

        Requirement secReq;
        secReq.id = QStringLiteral("EB-REQ-001");
        secReq.specId = spec.id;
        secReq.specLevel = QStringLiteral("HRS");
        secReq.title = QStringLiteral("Hardware Secure Boot");
        secReq.statement = QStringLiteral("The MCU SHALL verify RSA-3072 signature before executing firmware.");
        secReq.reqType = QStringLiteral("Security");
        secReq.safetyLevel = QStringLiteral("DAL-A");
        secReq.status = QStringLiteral("Approved");
        secReq.typeFields.insert(QStringLiteral("threat_scenario"), QStringLiteral("Unsigned firmware flash"));
        secReq.typeFields.insert(QStringLiteral("cal_level"), QStringLiteral("CAL-4"));
        secReq.typeFields.insert(QStringLiteral("security_control"), QStringLiteral("HSM Secure Boot"));
        QVERIFY(ws.saveRequirement(QString(), secReq));

        const QString reqCsv = ExportService::exportRequirementsCsv(ws, QString(), true);
        QVERIFY(reqCsv.contains(QStringLiteral("Spec Level")));
        QVERIFY(reqCsv.contains(QStringLiteral("HRS")));
        QVERIFY(reqCsv.contains(QStringLiteral("Security")));
        QVERIFY(reqCsv.contains(QStringLiteral("DAL-A")));

        const QString reqMd = ExportService::exportRequirementSpecMarkdown(ws, QString(), true, spec.id);
        QVERIFY(reqMd.contains(QStringLiteral("| HRS |")));
        QVERIFY(reqMd.contains(QStringLiteral("Security")));
        QVERIFY(reqMd.contains(QStringLiteral("DAL-A")));

        const QString reqHtml = ExportService::exportRequirementSpecHtml(ws, QString(), true, spec.id);
        QVERIFY(reqHtml.contains(QStringLiteral("Spec Level: HRS")));
        QVERIFY(reqHtml.contains(QStringLiteral("DAL-A")));

        // TestPlan::buildIds resolution (both existing TestBuild & unresolved ID fallback)
        TestCase tc;
        tc.id = QStringLiteral("EB-TC-001");
        tc.title = QStringLiteral("SIL Secure Boot Signature Reject");
        tc.executionType = QStringLiteral("SIL");
        tc.testLevel = QStringLiteral("Integration");
        QVERIFY(ws.saveTestCase(QString(), tc));

        TestBuild bld;
        bld.id = QStringLiteral("EB-BLD-001");
        bld.name = QStringLiteral("Security RC1");
        bld.status = QStringLiteral("Frozen");
        bld.releaseDate = QStringLiteral("2026-10-15");
        bld.hardwareRev = QStringLiteral("HSM-Rev-C");
        bld.firmwareRev = QStringLiteral("boot-3.0.0");
        bld.notes = QStringLiteral("Signed with production root key");
        QVERIFY(ws.saveTestBuild(QString(), bld));

        TestPlan plan;
        plan.id = QStringLiteral("EB-TP-001");
        plan.title = QStringLiteral("Cybersecurity Qualification Plan");
        plan.buildIds = {bld.id, QStringLiteral("EB-BLD-MISSING")};
        plan.testCaseIds = {tc.id};
        QVERIFY(ws.saveTestPlan(QString(), plan));

        const QString testMd = ExportService::exportTestReportMarkdown(ws, QString(), true, plan.id);
        QVERIFY(testMd.contains(QStringLiteral("EB-BLD-001")));
        QVERIFY(testMd.contains(QStringLiteral("Security RC1")));
        QVERIFY(testMd.contains(QStringLiteral("Frozen")));
        QVERIFY(testMd.contains(QStringLiteral("HSM-Rev-C")));
        QVERIFY(testMd.contains(QStringLiteral("boot-3.0.0")));
        QVERIFY(testMd.contains(QStringLiteral("EB-BLD-MISSING")));
        QVERIFY(testMd.contains(QStringLiteral("SIL")));

        const QString testHtml = ExportService::exportTestReportHtml(ws, QString(), true, plan.id);
        QVERIFY(testHtml.contains(QStringLiteral("EB-BLD-001")));
        QVERIFY(testHtml.contains(QStringLiteral("Security RC1")));
        QVERIFY(testHtml.contains(QStringLiteral("HSM-Rev-C")));
        QVERIFY(testHtml.contains(QStringLiteral("boot-3.0.0")));
        QVERIFY(testHtml.contains(QStringLiteral("EB-BLD-MISSING")));
    }
};

QTEST_MAIN(TestCoreBatchB)
#include "test_core_batch_b.moc"
