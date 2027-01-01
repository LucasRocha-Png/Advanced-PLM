#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <cmath>

#include "core/model/DashboardConfig.h"
#include "core/service/DashboardTemplates.h"
#include "core/service/InheritanceService.h"
#include "core/service/LifecycleService.h"
#include "core/service/SprintMetricsService.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/YamlSerializer.h"

using namespace plm;

class TestCoreBatchA : public QObject {
    Q_OBJECT

private:
    static QString createTempAssetFile(const QDir& dir, const QString& fileName, const QByteArray& bytes) {
        const QString p = dir.filePath(fileName);
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly)) return {};
        f.write(bytes);
        f.close();
        return p;
    }

private slots:
    // -----------------------------------------------------------------------
    // 1. Project Home / Dashboard Config & Managed Photo Assets
    // -----------------------------------------------------------------------
    void projectHomeDashboardAndPhotoManagement() {
        QTemporaryDir wsDir;
        QTemporaryDir srcDir;
        QVERIFY(wsDir.isValid());
        QVERIFY(srcDir.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Apex EV"), QStringLiteral("APX"), QStringLiteral("fsae"));
        QVERIFY(ws.createWorkspace(wsDir.path(), rootCfg, true, QStringLiteral("fsae")));

        QSignalSpy changedSpy(&ws, &WorkspaceService::workspaceChanged);

        // Save customized dashboard config
        DashboardConfig dash = DashboardTemplates::makeDefaultElmDashboard(&rootCfg);
        dash.tabs[0].title = QStringLiteral("Apex EV — Season 2026");
        QVERIFY(ws.saveDashboardConfig(QString(), dash));
        QCOMPARE(changedSpy.count(), 1);

        // Verify PLM-as-Code file on disk
        QVERIFY(QFileInfo::exists(QDir(wsDir.path()).filePath(QStringLiteral("dashboard.yaml"))));

        // Reload and verify fields
        const DashboardConfig loaded = ws.resolveDashboardConfig(QString());
        QCOMPARE(loaded.tabs.size(), 4);
        QCOMPARE(loaded.tabs[0].title, QStringLiteral("Apex EV — Season 2026"));
        QVERIFY(!loaded.updatedAt.isEmpty());

        // Import photo with messy filename -> sanitized into home_assets/
        const QString messySrc = createTempAssetFile(QDir(srcDir.path()), QStringLiteral("Chassis Photo (v2)!!.PNG"), "PNGDATA1");
        QVERIFY(!messySrc.isEmpty());
        const auto p1 = ws.importDashboardImage(QString(), messySrc);
        QVERIFY(p1.has_value());
        QCOMPARE(*p1, QStringLiteral("home_assets/Chassis_Photo_v2.png"));
        QVERIFY(QFileInfo::exists(QDir(wsDir.path()).filePath(*p1)));
        QCOMPARE(changedSpy.count(), 2);

        // Import same filename again -> collision avoided cleanly
        const auto p2 = ws.importDashboardImage(QString(), messySrc);
        QVERIFY(p2.has_value());
        QCOMPARE(*p2, QStringLiteral("home_assets/Chassis_Photo_v2_1.png"));
        QVERIFY(QFileInfo::exists(QDir(wsDir.path()).filePath(*p2)));
        QCOMPARE(changedSpy.count(), 3);

        // Import extensionless photo twice -> handled cleanly with collision suffix
        const QString noExtSrc = createTempAssetFile(QDir(srcDir.path()), QStringLiteral("TRACK_SHOT"), "RAWBYTES");
        QVERIFY(!noExtSrc.isEmpty());
        const auto p3 = ws.importDashboardImage(QString(), noExtSrc);
        const auto p4 = ws.importDashboardImage(QString(), noExtSrc);
        QVERIFY(p3.has_value());
        QVERIFY(p4.has_value());
        QCOMPARE(*p3, QStringLiteral("home_assets/TRACK_SHOT"));
        QCOMPARE(*p4, QStringLiteral("home_assets/TRACK_SHOT_1"));

        // Path traversal attempt must fail safely and NOT delete project.yaml
        QVERIFY(!ws.removeDashboardImage(QString(), QStringLiteral("../project.yaml")));
        QVERIFY(QFileInfo::exists(QDir(wsDir.path()).filePath(QStringLiteral("project.yaml"))));

        // Remove photo removes file on disk and emits workspaceChanged
        const int beforeRemoveCount = changedSpy.count();
        QVERIFY(ws.removeDashboardImage(QString(), *p1));
        QCOMPARE(changedSpy.count(), beforeRemoveCount + 1);
        QVERIFY(!QFileInfo::exists(QDir(wsDir.path()).filePath(*p1)));
    }

    // -----------------------------------------------------------------------
    // 2A. Hybrid Methodologies (V-Model + Custom + Strict/Advisory + Sprint links)
    // -----------------------------------------------------------------------
    void hybridLifecycleTemplatesAndYamlRoundtrip() {
        const QStringList templates = LifecycleService::availableTemplates();
        QVERIFY(templates.contains(QStringLiteral("nasa_se")));
        QVERIFY(templates.contains(QStringLiteral("fsae")));
        QVERIFY(templates.contains(QStringLiteral("evt_dvt_pvt")));
        QVERIFY(templates.contains(QStringLiteral("v_model")));
        QVERIFY(templates.contains(QStringLiteral("custom")));

        const auto vPhases = LifecycleService::createTemplatePhases(QStringLiteral("v_model"));
        QCOMPARE(vPhases.size(), 7);
        QCOMPARE(vPhases.first().code, QStringLiteral("V1"));
        QCOMPARE(vPhases.last().code, QStringLiteral("V7"));
        for (int i = 0; i < vPhases.size(); ++i) {
            QCOMPARE(vPhases[i].order, i);
            QVERIFY(!vPhases[i].gateReview.gateCode.isEmpty());
        }

        const auto customPhases = LifecycleService::createTemplatePhases(QStringLiteral("custom"));
        QCOMPARE(customPhases.size(), 3);
        QCOMPARE(customPhases[0].order, 0);
        QCOMPARE(customPhases[2].order, 2);

        // LifecycleConfig enforcement_mode roundtrip + backwards-compatibility
        LifecycleConfig strictCfg;
        strictCfg.enabled = true;
        strictCfg.templateName = QStringLiteral("v_model");
        strictCfg.currentPhaseId = QStringLiteral("phase-v2");
        strictCfg.enforcementMode = QStringLiteral("strict_gate");
        const QString strictYaml = YamlSerializer::toYaml(strictCfg);
        const auto parsedStrict = YamlSerializer::lifecycleConfigFromYaml(strictYaml);
        QVERIFY(parsedStrict.has_value());
        QCOMPARE(parsedStrict->enforcementMode, QStringLiteral("strict_gate"));
        QCOMPARE(YamlSerializer::toYaml(*parsedStrict), strictYaml);

        // Legacy YAML without enforcement_mode defaults to "advisory"
        const QString legacyLcYaml = QStringLiteral(
            "enabled: true\n"
            "template: nasa_se\n"
            "current_phase_id: phase-a\n");
        const auto parsedLegacyLc = YamlSerializer::lifecycleConfigFromYaml(legacyLcYaml);
        QVERIFY(parsedLegacyLc.has_value());
        QCOMPARE(parsedLegacyLc->enforcementMode, QStringLiteral("advisory"));

        // Sprint optional phaseId & milestoneId roundtrip + backwards compatibility
        Sprint sp;
        sp.id = QStringLiteral("SYS-SPRINT-001");
        sp.name = QStringLiteral("Sprint-01");
        sp.goal = QStringLiteral("Complete V2 system architecture");
        sp.startDate = QStringLiteral("2026-02-01");
        sp.endDate = QStringLiteral("2026-02-14");
        sp.status = QStringLiteral("Active");
        sp.capacityHours = 80.0;
        sp.phaseId = QStringLiteral("phase-v2");
        sp.milestoneId = QStringLiteral("SYS-MS-002");
        const QString spYaml = YamlSerializer::toYaml(sp);
        const auto parsedSp = YamlSerializer::sprintFromYaml(spYaml);
        QVERIFY(parsedSp.has_value());
        QCOMPARE(parsedSp->phaseId, QStringLiteral("phase-v2"));
        QCOMPARE(parsedSp->milestoneId, QStringLiteral("SYS-MS-002"));
        QCOMPARE(YamlSerializer::toYaml(*parsedSp), spYaml);

        const QString legacySpYaml = QStringLiteral(
            "id: SPR-OLD\n"
            "name: Legacy Sprint\n"
            "start_date: 2026-01-01\n"
            "end_date: 2026-01-14\n");
        const auto parsedLegacySp = YamlSerializer::sprintFromYaml(legacySpYaml);
        QVERIFY(parsedLegacySp.has_value());
        QVERIFY(parsedLegacySp->phaseId.isEmpty());
        QVERIFY(parsedLegacySp->milestoneId.isEmpty());
    }

    // -----------------------------------------------------------------------
    // 2B. Gate Minutes Generator & Enhanced Baselines (priority/owner/linkCount/changedFields/scoping)
    // -----------------------------------------------------------------------
    void gateMinutesAndEnhancedBaselineDiff() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Safety Platform"), QStringLiteral("SAF"), QStringLiteral("v_model"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("v_model")));

        ProjectConfig subCfg;
        subCfg.id = QStringLiteral("bms");
        subCfg.name = QStringLiteral("BMS Module");
        subCfg.prefix = QStringLiteral("BMS");
        subCfg.inherits = true;
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("bms"), subCfg));

        Requirement rRoot;
        rRoot.id = QStringLiteral("SAF-REQ-001");
        rRoot.title = QStringLiteral("Cut HV within 100ms");
        rRoot.version = QStringLiteral("1.0");
        rRoot.status = QStringLiteral("Approved");
        rRoot.priority = QStringLiteral("Must");
        rRoot.owner = QStringLiteral("Alice");
        QVERIFY(ws.saveRequirement(QString(), rRoot));

        TestCase tcRoot;
        tcRoot.id = QStringLiteral("SAF-TC-001");
        tcRoot.title = QStringLiteral("Verify 100ms HV cutoff");
        tcRoot.version = QStringLiteral("1.0");
        tcRoot.status = QStringLiteral("Approved");
        tcRoot.importance = QStringLiteral("High");
        tcRoot.owner = QStringLiteral("Bob");
        QVERIFY(ws.saveTestCase(QString(), tcRoot));
        QVERIFY(ws.addLink(tcRoot.id, rRoot.id, QStringLiteral("verifies")));

        FmeaItem fmSub;
        fmSub.id = QStringLiteral("BMS-FM-001");
        fmSub.itemComponent = QStringLiteral("Contactor Driver");
        fmSub.failureMode = QStringLiteral("Stuck closed");
        fmSub.severity = 10;
        fmSub.occurrence = 6;
        fmSub.detection = 5;
        fmSub.riskStatus = QStringLiteral("Open");
        QVERIFY(ws.saveFmeaItem(QStringLiteral("subprojects/bms"), fmSub));

        // Gate Minutes Markdown generation
        auto phases = ws.repo().loadLifecyclePhases(QString());
        QCOMPARE(phases.size(), 7);
        LifecyclePhase v3 = phases[2];
        v3.gateReview.status = QStringLiteral("ReadyForReview");
        v3.gateReview.reviewers = {QStringLiteral("Alice"), QStringLiteral("Bob")};
        v3.gateReview.waiverNotes = QStringLiteral("Pending HIL thermal soak");
        if (!v3.checklist.isEmpty()) {
            v3.checklist[0].checked = true;
            v3.checklist[0].evidenceArtifactId = rRoot.id;
        }
        const auto readiness = LifecycleService::evaluateReadiness(v3, ws.index());
        const QString minutesMd = LifecycleService::generateGateMinutesMarkdown(v3, readiness, ws.index());
        QVERIFY(minutesMd.contains(QStringLiteral("Gate Review Minutes")));
        QVERIFY(minutesMd.contains(v3.gateReview.gateCode));
        QVERIFY(minutesMd.contains(QStringLiteral("Readiness Evaluation")));
        QVERIFY(minutesMd.contains(QStringLiteral("Live Engineering Summary")));
        QVERIFY(minutesMd.contains(QStringLiteral("[[SAF-REQ-001]]")));
        QVERIFY(minutesMd.contains(QStringLiteral("[[SAF-TC-001]]")));
        QVERIFY(minutesMd.contains(QStringLiteral("[[BMS-FM-001]]")));
        QVERIFY(minutesMd.contains(QStringLiteral("Pending HIL thermal soak")));

        // Baseline snapshot scoping: includeSubprojects = false vs true
        const Baseline blRootOnly = LifecycleService::createBaselineSnapshot(
            QStringLiteral("BL-ROOT"), QStringLiteral("Root Only"), {}, QStringLiteral("Lead"),
            QStringLiteral("phase-v2"), {}, ws.index(), QString(), false);
        const Baseline blAll = LifecycleService::createBaselineSnapshot(
            QStringLiteral("BL-ALL"), QStringLiteral("Full Workspace"), {}, QStringLiteral("Lead"),
            QStringLiteral("phase-v2"), {}, ws.index(), QString(), true);

        auto findEntry = [](const Baseline& bl, const QString& id) -> const BaselineEntry* {
            for (const auto& e : bl.entries) {
                if (e.artifactId == id) return &e;
            }
            return nullptr;
        };

        QVERIFY(findEntry(blRootOnly, rRoot.id) != nullptr);
        QVERIFY(findEntry(blRootOnly, fmSub.id) == nullptr);
        QVERIFY(findEntry(blAll, rRoot.id) != nullptr);
        QVERIFY(findEntry(blAll, fmSub.id) != nullptr);

        // Verify enriched BaselineEntry metadata & YAML roundtrip
        const BaselineEntry* reqEntry = findEntry(blAll, rRoot.id);
        QVERIFY(reqEntry != nullptr);
        QCOMPARE(reqEntry->priority, QStringLiteral("Must"));
        QCOMPARE(reqEntry->owner, QStringLiteral("Alice"));
        QCOMPARE(reqEntry->linkCount, 1); // incoming link from SAF-TC-001

        const QString blYaml = YamlSerializer::toYaml(blAll);
        const auto blParsed = YamlSerializer::baselineFromYaml(blYaml);
        QVERIFY(blParsed.has_value());
        const BaselineEntry* reqEntryParsed = findEntry(*blParsed, rRoot.id);
        QVERIFY(reqEntryParsed != nullptr);
        QCOMPARE(reqEntryParsed->priority, QStringLiteral("Must"));
        QCOMPARE(reqEntryParsed->owner, QStringLiteral("Alice"));
        QCOMPARE(reqEntryParsed->linkCount, 1);

        // Modify rRoot (title, status, version, priority, owner, contentHash) and add a new link (linkCount)
        rRoot.title = QStringLiteral("Cut HV within 80ms");
        rRoot.status = QStringLiteral("Verified");
        rRoot.version = QStringLiteral("2.0");
        rRoot.priority = QStringLiteral("Should");
        rRoot.owner = QStringLiteral("Dave");
        QVERIFY(ws.saveRequirement(QString(), rRoot));
        QVERIFY(ws.addLink(fmSub.id, rRoot.id, QStringLiteral("analyzes")));

        const BaselineDiff diff = LifecycleService::diffBaselineAgainstCurrent(blAll, ws.index(), QString(), true);
        const BaselineDiffItem* reqDiff = nullptr;
        for (const auto& it : diff.items) {
            if (it.artifactId == rRoot.id) reqDiff = &it;
        }
        QVERIFY(reqDiff != nullptr);
        QCOMPARE(reqDiff->changeType, QStringLiteral("Modified"));
        QVERIFY(reqDiff->changedFields.contains(QStringLiteral("title")));
        QVERIFY(reqDiff->changedFields.contains(QStringLiteral("status")));
        QVERIFY(reqDiff->changedFields.contains(QStringLiteral("version")));
        QVERIFY(reqDiff->changedFields.contains(QStringLiteral("priority")));
        QVERIFY(reqDiff->changedFields.contains(QStringLiteral("owner")));
        QVERIFY(reqDiff->changedFields.contains(QStringLiteral("contentHash")));
        QVERIFY(reqDiff->changedFields.contains(QStringLiteral("linkCount")));

        // Verify diffBaselineAgainstCurrent respects includeSubprojects = false
        const BaselineDiff rootOnlyDiff = LifecycleService::diffBaselineAgainstCurrent(
            blRootOnly, ws.index(), QString(), false);
        for (const auto& it : rootOnlyDiff.items) {
            QVERIFY(it.artifactId != fmSub.id);
        }
    }

    // -----------------------------------------------------------------------
    // 2C. SprintMetricsService (metrics, burndown, velocity, rollover)
    // -----------------------------------------------------------------------
    void sprintMetricsVelocityAndRollover() {
        Sprint sp1;
        sp1.id = QStringLiteral("SPR-001");
        sp1.name = QStringLiteral("Sprint-01");
        sp1.startDate = QStringLiteral("2026-03-01");
        sp1.endDate = QStringLiteral("2026-03-05"); // 5 days (indices 0..4)
        sp1.status = QStringLiteral("Closed");
        sp1.capacityHours = 40.0;

        Sprint sp2;
        sp2.id = QStringLiteral("SPR-002");
        sp2.name = QStringLiteral("Sprint-02");
        sp2.startDate = QStringLiteral("2026-03-06");
        sp2.endDate = QStringLiteral("2026-03-10");
        sp2.status = QStringLiteral("Active");
        sp2.capacityHours = 50.0;

        WorkItem w1;
        w1.id = QStringLiteral("T-1");
        w1.sprint = QStringLiteral("Sprint-01");
        w1.status = QStringLiteral("Closed");
        w1.storyPoints = 5;
        w1.estimatedHours = 10.0;
        w1.spentHours = 9.0;
        w1.updatedAt = QStringLiteral("2026-03-02T15:00:00Z");

        WorkItem w2;
        w2.id = QStringLiteral("T-2");
        w2.sprint = QStringLiteral("Sprint-01");
        w2.status = QStringLiteral("Blocked");
        w2.storyPoints = 3;
        w2.estimatedHours = 8.0;
        w2.spentHours = 2.0;
        w2.remainingHours = 6.0;

        WorkItem w3;
        w3.id = QStringLiteral("T-3");
        w3.sprint = QStringLiteral("Sprint-01");
        w3.status = QStringLiteral("InProgress");
        w3.storyPoints = 2;
        w3.estimatedHours = 6.0;
        w3.spentHours = 1.5; // remainingHours=0 -> derived as 4.5

        WorkItem w4;
        w4.id = QStringLiteral("T-4");
        w4.sprint = QStringLiteral("Sprint-02");
        w4.status = QStringLiteral("Verified");
        w4.storyPoints = 8;
        w4.estimatedHours = 16.0;
        w4.spentHours = 16.0;

        const QList<WorkItem> allItems = {w1, w2, w3, w4};
        const SprintMetrics m1 = SprintMetricsService::computeSprintMetrics(sp1, allItems);
        QCOMPARE(m1.sprintId, sp1.id);
        QCOMPARE(m1.sprintName, sp1.name);
        QCOMPARE(m1.totalItems, 3);
        QCOMPARE(m1.completedItems, 1);
        QCOMPARE(m1.blockedItems, 1);
        QCOMPARE(m1.totalPoints, 10);
        QCOMPARE(m1.completedPoints, 5);
        QCOMPARE(m1.capacityHours, 40.0);
        QCOMPARE(m1.estimatedHours, 24.0);
        QCOMPARE(m1.spentHours, 12.5);
        QCOMPARE(m1.remainingHours, 10.5); // 6.0 + (6.0 - 1.5)
        QCOMPARE(m1.completionPercent, 50.0);

        // Burndown has 5 points (March 1..March 5)
        QCOMPARE(m1.burndown.size(), 5);
        QCOMPARE(m1.burndown.first().date, QDate(2026, 3, 1));
        QCOMPARE(m1.burndown.first().idealRemaining, 10.0);
        QCOMPARE(m1.burndown.first().actualRemaining, 10.0);
        // On March 2, w1 (5 pts) completes
        QCOMPARE(m1.burndown[1].date, QDate(2026, 3, 2));
        QCOMPARE(m1.burndown[1].actualRemaining, 5.0);
        // End of sprint: ideal 0.0, actual 5.0
        QCOMPARE(m1.burndown.last().date, QDate(2026, 3, 5));
        QCOMPARE(m1.burndown.last().idealRemaining, 0.0);
        QCOMPARE(m1.burndown.last().actualRemaining, 5.0);

        // Velocity by sprint
        const QMap<QString, int> vel = SprintMetricsService::computeVelocityBySprint({sp1, sp2}, allItems);
        QCOMPARE(vel.value(QStringLiteral("Sprint-01")), 5);
        QCOMPARE(vel.value(QStringLiteral("Sprint-02")), 8);

        // Rollover unfinished items in a real workspace with subprojects
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Rollover Test"), QStringLiteral("RLV"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg));

        ProjectConfig subCfg;
        subCfg.id = QStringLiteral("fw");
        subCfg.name = QStringLiteral("Firmware");
        subCfg.prefix = QStringLiteral("FW");
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("fw"), subCfg));

        WorkItem doneRoot;
        doneRoot.id = QStringLiteral("RLV-TASK-001");
        doneRoot.summary = QStringLiteral("Done item");
        doneRoot.sprint = QStringLiteral("Sprint-01");
        doneRoot.status = QStringLiteral("Closed");
        QVERIFY(ws.saveWorkItem(QString(), doneRoot));

        WorkItem openRoot;
        openRoot.id = QStringLiteral("RLV-TASK-002");
        openRoot.summary = QStringLiteral("Open root item");
        openRoot.sprint = QStringLiteral("Sprint-01");
        openRoot.status = QStringLiteral("InProgress");
        QVERIFY(ws.saveWorkItem(QString(), openRoot));

        WorkItem openSub;
        openSub.id = QStringLiteral("FW-TASK-001");
        openSub.summary = QStringLiteral("Blocked firmware item");
        openSub.sprint = QStringLiteral("Sprint-01");
        openSub.status = QStringLiteral("Blocked");
        QVERIFY(ws.saveWorkItem(QStringLiteral("subprojects/fw"), openSub));

        WorkItem deferredRoot;
        deferredRoot.id = QStringLiteral("RLV-TASK-003");
        deferredRoot.summary = QStringLiteral("Deferred item");
        deferredRoot.sprint = QStringLiteral("Sprint-01");
        deferredRoot.status = QStringLiteral("Deferred");
        QVERIFY(ws.saveWorkItem(QString(), deferredRoot));

        // Rollover root + subprojects
        const int moved = SprintMetricsService::rolloverUnfinishedItems(
            ws, QString(), QStringLiteral("Sprint-01"), QStringLiteral("Sprint-02"), true);
        QCOMPARE(moved, 2);
        QCOMPARE(ws.findWorkItemById(doneRoot.id)->sprint, QStringLiteral("Sprint-01"));
        QCOMPARE(ws.findWorkItemById(deferredRoot.id)->sprint, QStringLiteral("Sprint-01"));
        QCOMPARE(ws.findWorkItemById(openRoot.id)->sprint, QStringLiteral("Sprint-02"));
        QCOMPARE(ws.findWorkItemById(openSub.id)->sprint, QStringLiteral("Sprint-02"));
    }

    // -----------------------------------------------------------------------
    // 3. Project & Subproject Config Management & Inheritance Diff
    // -----------------------------------------------------------------------
    void projectConfigManagementAndInheritanceInspect() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Vehicle"), QStringLiteral("VEH"), QStringLiteral("fsae"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg));

        ProjectConfig ptCfg;
        ptCfg.id = QStringLiteral("powertrain");
        ptCfg.name = QStringLiteral("Powertrain");
        ptCfg.prefix = QStringLiteral("PT");
        ptCfg.inherits = true;
        ptCfg.subsystems = {QStringLiteral("Inverter"), QStringLiteral("Motor")};
        ptCfg.fmeaSeverityScale.insert(10, QStringLiteral("Thermal runaway"));
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("powertrain"), ptCfg));

        ProjectConfig invCfg;
        invCfg.id = QStringLiteral("inverter");
        invCfg.name = QStringLiteral("Inverter");
        invCfg.prefix = QStringLiteral("INV");
        invCfg.inherits = true;
        QVERIFY(ws.createSubproject(QStringLiteral("subprojects/powertrain"), QStringLiteral("inverter"), invCfg));

        const ProjectNode* rootNode = ws.findProjectNode(QString());
        const ProjectNode* ptNode = ws.findProjectNode(QStringLiteral("subprojects/powertrain"));
        const ProjectNode* invNode = ws.findProjectNode(QStringLiteral("subprojects/powertrain/subprojects/inverter"));
        QVERIFY(rootNode && ptNode && invNode);

        // inspectInheritance: root has no parent -> all false
        const auto rootMap = InheritanceService::inspectInheritance(*rootNode, nullptr);
        QVERIFY(!rootMap.disciplinesInherited);
        QVERIFY(!rootMap.subsystemsInherited);
        QVERIFY(!rootMap.sprintsInherited);
        QVERIFY(!rootMap.programIncrementsInherited);
        QVERIFY(!rootMap.workItemStatusesInherited);
        QVERIFY(!rootMap.fmeaScalesInherited);

        // Powertrain overrides subsystems & fmeaSeverityScale, inherits everything else
        const auto ptMap = InheritanceService::inspectInheritance(*ptNode, rootNode);
        QVERIFY(ptMap.disciplinesInherited);
        QVERIFY(!ptMap.subsystemsInherited);
        QVERIFY(ptMap.sprintsInherited);
        QVERIFY(ptMap.programIncrementsInherited);
        QVERIFY(ptMap.workItemStatusesInherited);
        QVERIFY(!ptMap.fmeaScalesInherited);

        // Inverter overrides nothing -> inherits all 6 fields
        const auto invMap = InheritanceService::inspectInheritance(*invNode, ptNode);
        QVERIFY(invMap.disciplinesInherited);
        QVERIFY(invMap.subsystemsInherited);
        QVERIFY(invMap.sprintsInherited);
        QVERIFY(invMap.programIncrementsInherited);
        QVERIFY(invMap.workItemStatusesInherited);
        QVERIFY(invMap.fmeaScalesInherited);

        // Prefix uniqueness checks
        QVERIFY(!ws.isPrefixUnique(QStringLiteral("PT")));
        QVERIFY(!ws.isPrefixUnique(QStringLiteral("pt")));
        QVERIFY(ws.isPrefixUnique(QStringLiteral("PT"), QStringLiteral("subprojects/powertrain")));
        QVERIFY(ws.isPrefixUnique(QStringLiteral("CH")));

        // updateProjectConfig rejects duplicate prefix
        ProjectConfig badUpdate = ptNode->rawConfig;
        badUpdate.prefix = QStringLiteral("VEH");
        QString err;
        QVERIFY(!ws.updateProjectConfig(QStringLiteral("subprojects/powertrain"), badUpdate, &err));
        QVERIFY(!err.isEmpty());

        // updateProjectConfig succeeds with unique prefix and propagates inheritance
        QSignalSpy spy(&ws, &WorkspaceService::workspaceChanged);
        ProjectConfig goodUpdate = ptNode->rawConfig;
        goodUpdate.prefix = QStringLiteral("PWR");
        goodUpdate.disciplines = {QStringLiteral("Electrical"), QStringLiteral("Thermal")};
        err.clear();
        QVERIFY(ws.updateProjectConfig(QStringLiteral("subprojects/powertrain"), goodUpdate, &err));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(ws.findProjectNode(QStringLiteral("subprojects/powertrain"))->rawConfig.prefix, QStringLiteral("PWR"));
        // Child Inverter inherits updated disciplines from Powertrain
        QCOMPARE(ws.findProjectNode(QStringLiteral("subprojects/powertrain/subprojects/inverter"))->effectiveConfig.disciplines,
                 QStringList({QStringLiteral("Electrical"), QStringLiteral("Thermal")}));

        // renameSubproject
        QVERIFY(!ws.renameSubproject(QString(), QStringLiteral("Nope"), &err));
        QVERIFY(!ws.renameSubproject(QStringLiteral("subprojects/powertrain"), QStringLiteral("   "), &err));
        QVERIFY(ws.renameSubproject(QStringLiteral("subprojects/powertrain"), QStringLiteral("Electric Powertrain"), &err));
        QCOMPARE(ws.findProjectNode(QStringLiteral("subprojects/powertrain"))->rawConfig.name,
                 QStringLiteral("Electric Powertrain"));

        // Add artifact inside inverter subproject, then deleteSubproject & verify cleanup
        Requirement invReq;
        invReq.id = QStringLiteral("INV-REQ-001");
        invReq.title = QStringLiteral("Inverter peak current");
        QVERIFY(ws.saveRequirement(QStringLiteral("subprojects/powertrain/subprojects/inverter"), invReq));
        QVERIFY(ws.index().findArtifact(invReq.id).has_value());

        // Must refuse deleting root
        QVERIFY(!ws.deleteSubproject(QString(), &err));
        QVERIFY(!err.isEmpty());

        // Delete inverter subproject cleanly
        QVERIFY(ws.deleteSubproject(QStringLiteral("subprojects/powertrain/subprojects/inverter"), &err));
        QVERIFY(ws.findProjectNode(QStringLiteral("subprojects/powertrain/subprojects/inverter")) == nullptr);
        QVERIFY(!ws.index().findArtifact(invReq.id).has_value());
        QVERIFY(!QDir(QDir(tmp.path()).filePath(QStringLiteral("subprojects/powertrain/subprojects/inverter"))).exists());
    }

    // -----------------------------------------------------------------------
    // 4. Artifact Cloning (WorkItem, Requirement, TestCase, FmeaItem)
    // -----------------------------------------------------------------------
    void artifactCloningAllSupportedTypes() {
        QTemporaryDir tmp;
        QTemporaryDir attDir;
        QVERIFY(tmp.isValid());
        QVERIFY(attDir.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("CloneLab"), QStringLiteral("CLN"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg));

        ProjectConfig subCfg;
        subCfg.id = QStringLiteral("mech");
        subCfg.name = QStringLiteral("Mechanical");
        subCfg.prefix = QStringLiteral("MCH");
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("mech"), subCfg));

        const QString sampleFile = createTempAssetFile(QDir(attDir.path()), QStringLiteral("spec.txt"), "data");

        // 1) Requirement with comments, attachments, links, structured fields
        Requirement req;
        req.id = QStringLiteral("CLN-REQ-001");
        req.title = QStringLiteral("Enclosure IP67");
        req.version = QStringLiteral("2.3");
        req.status = QStringLiteral("Approved");
        req.reqType = QStringLiteral("Environmental");
        req.statement = QStringLiteral("The enclosure SHALL withstand 1m immersion for 30 minutes.");
        req.typeFields.insert(QStringLiteral("ingress_rating"), QStringLiteral("IP67"));
        req.comments.append({QStringLiteral("Alice"), QStringLiteral("2026-01-01T00:00:00Z"), QStringLiteral("Reviewed")});
        QVERIFY(ws.saveRequirement(QString(), req));
        QVERIFY(ws.attachFileToArtifact(req.id, sampleFile, true, QStringLiteral("Gasket drawing")));

        // 2) WorkItem linked to req
        WorkItem wi;
        wi.id = QStringLiteral("CLN-TASK-001");
        wi.workItemType = QStringLiteral("Task");
        wi.summary = QStringLiteral("Design silicone O-ring groove");
        wi.version = QStringLiteral("1.5");
        wi.status = QStringLiteral("Closed");
        wi.spentHours = 12.0;
        wi.percentComplete = 100;
        wi.wsjf = {8, 5, 3, 2};
        wi.activityType = QStringLiteral("Design");
        wi.comments.append({QStringLiteral("Bob"), QStringLiteral("2026-01-02T00:00:00Z"), QStringLiteral("Done")});
        QVERIFY(ws.saveWorkItem(QString(), wi));
        QVERIFY(ws.addLink(wi.id, req.id, QStringLiteral("implements")));
        QVERIFY(ws.attachFileToArtifact(wi.id, sampleFile, true));

        // 3) TestCase linked to req
        TestCase tc;
        tc.id = QStringLiteral("CLN-TC-001");
        tc.title = QStringLiteral("IP67 Submersion Test");
        tc.version = QStringLiteral("3.0");
        tc.status = QStringLiteral("Approved");
        tc.steps.append({1, QStringLiteral("Submerge unit to 1m"), QStringLiteral("30 min"), QStringLiteral("No water ingress")});
        QVERIFY(ws.saveTestCase(QString(), tc));
        QVERIFY(ws.addLink(tc.id, req.id, QStringLiteral("verifies")));
        QVERIFY(ws.attachFileToArtifact(tc.id, sampleFile, true));

        // 4) FmeaItem linked to req
        FmeaItem fm;
        fm.id = QStringLiteral("CLN-FM-001");
        fm.itemComponent = QStringLiteral("Lid Seal");
        fm.failureMode = QStringLiteral("Gasket compression set");
        fm.version = QStringLiteral("2.1");
        fm.riskStatus = QStringLiteral("Mitigated");
        fm.residualRiskNotes = QStringLiteral("Residual risk acceptable");
        fm.severity = 8;
        fm.occurrence = 4;
        fm.detection = 3;
        fm.postSeverity = 8;
        fm.postOccurrence = 2;
        fm.postDetection = 2;
        fm.comments.append({QStringLiteral("Carol"), QStringLiteral("2026-01-03T00:00:00Z"), QStringLiteral("Mitigated")});
        QVERIFY(ws.saveFmeaItem(QString(), fm));
        QVERIFY(ws.addLink(fm.id, req.id, QStringLiteral("analyzes")));
        QVERIFY(ws.attachFileToArtifact(fm.id, sampleFile, true));

        // 5) FmeaMitigation linked to fm
        FmeaMitigation mit;
        mit.id = QStringLiteral("CLN-MIT-001");
        mit.title = QStringLiteral("Switch to Silicone Fluoroelastomer O-Ring");
        mit.version = QStringLiteral("2.0");
        mit.mitigationType = QStringLiteral("Prevention");
        mit.controlStrategy = QStringLiteral("InherentlySafeDesign");
        mit.recommendedAction = QStringLiteral("Replace EPDM gasket with FKM O-ring rated to 150C");
        mit.owner = QStringLiteral("Carol");
        mit.targetDate = QStringLiteral("2026-09-01");
        mit.status = QStringLiteral("Verified");
        mit.actionsTaken = QStringLiteral("Updated BOM Rev D with FKM seal");
        mit.completionDate = QStringLiteral("2026-08-20");
        mit.verificationNotes = QStringLiteral("Passed 500h thermal compression test");
        mit.comments.append({QStringLiteral("Carol"), QStringLiteral("2026-08-21T00:00:00Z"), QStringLiteral("Verified")});
        QVERIFY(ws.saveFmeaMitigation(QString(), mit));
        QVERIFY(ws.addLink(mit.id, fm.id, QStringLiteral("mitigates")));
        QVERIFY(ws.attachFileToArtifact(mit.id, sampleFile, true));

        // Clone Requirement without links into same project
        const auto reqCloneId = ws.cloneArtifact(req.id, {}, false);
        QVERIFY(reqCloneId.has_value());
        QCOMPARE(*reqCloneId, QStringLiteral("CLN-REQ-002"));
        const auto reqClone = ws.findRequirementById(*reqCloneId);
        QVERIFY(reqClone.has_value());
        QCOMPARE(reqClone->title, QStringLiteral("Enclosure IP67 (Copy)"));
        QCOMPARE(reqClone->version, QStringLiteral("1.0"));
        QCOMPARE(reqClone->status, QStringLiteral("Draft"));
        QCOMPARE(reqClone->statement, req.statement);
        QCOMPARE(reqClone->typeFields.value(QStringLiteral("ingress_rating")), QStringLiteral("IP67"));
        QVERIFY(reqClone->comments.isEmpty());
        QVERIFY(reqClone->attachments.isEmpty());
        QVERIFY(reqClone->links.isEmpty());

        // Clone WorkItem WITH links into subproject "subprojects/mech"
        const auto wiCloneId = ws.cloneArtifact(wi.id, QStringLiteral("subprojects/mech"), true);
        QVERIFY(wiCloneId.has_value());
        QCOMPARE(*wiCloneId, QStringLiteral("MCH-TASK-001"));
        const auto wiClone = ws.findWorkItemById(*wiCloneId);
        QVERIFY(wiClone.has_value());
        QCOMPARE(wiClone->projectPath, QStringLiteral("subprojects/mech"));
        QCOMPARE(wiClone->summary, QStringLiteral("Design silicone O-ring groove (Copy)"));
        QCOMPARE(wiClone->version, QStringLiteral("1.0"));
        QCOMPARE(wiClone->status, QStringLiteral("New"));
        QCOMPARE(wiClone->percentComplete, 0);
        QCOMPARE(wiClone->spentHours, 0.0);
        QCOMPARE(wiClone->wsjf.businessValue, 8);
        QCOMPARE(wiClone->activityType, QStringLiteral("Design"));
        QVERIFY(wiClone->comments.isEmpty());
        QVERIFY(wiClone->attachments.isEmpty());
        QCOMPARE(wiClone->links.size(), 1);
        QCOMPARE(ws.index().outgoingLinks(*wiCloneId).size(), 1);

        // Clone TestCase WITH links
        const auto tcCloneId = ws.cloneArtifact(tc.id, {}, true);
        QVERIFY(tcCloneId.has_value());
        QCOMPARE(*tcCloneId, QStringLiteral("CLN-TC-002"));
        const auto tcClone = ws.findTestCaseById(*tcCloneId);
        QVERIFY(tcClone.has_value());
        QCOMPARE(tcClone->title, QStringLiteral("IP67 Submersion Test (Copy)"));
        QCOMPARE(tcClone->version, QStringLiteral("1.0"));
        QCOMPARE(tcClone->status, QStringLiteral("Draft"));
        QCOMPARE(tcClone->steps.size(), 1);
        QVERIFY(tcClone->attachments.isEmpty());
        QCOMPARE(tcClone->links.size(), 1);

        // Clone FmeaItem WITHOUT links
        const auto fmCloneId = ws.cloneArtifact(fm.id, {}, false);
        QVERIFY(fmCloneId.has_value());
        QCOMPARE(*fmCloneId, QStringLiteral("CLN-FM-002"));
        const auto fmClone = ws.findFmeaItemById(*fmCloneId);
        QVERIFY(fmClone.has_value());
        QCOMPARE(fmClone->itemComponent, QStringLiteral("Lid Seal"));
        QCOMPARE(fmClone->failureMode, QStringLiteral("Gasket compression set (Copy)"));
        QCOMPARE(fmClone->version, QStringLiteral("1.0"));
        QCOMPARE(fmClone->riskStatus, QStringLiteral("Open"));
        QVERIFY(fmClone->residualRiskNotes.isEmpty());
        QCOMPARE(fmClone->postSeverity, 0);
        QCOMPARE(fmClone->severity, 8);
        QVERIFY(fmClone->comments.isEmpty());
        QVERIFY(fmClone->attachments.isEmpty());
        QVERIFY(fmClone->links.isEmpty());

        // Clone FmeaMitigation WITHOUT links (same project)
        const auto mitCloneId = ws.cloneArtifact(mit.id, {}, false);
        QVERIFY(mitCloneId.has_value());
        QCOMPARE(*mitCloneId, QStringLiteral("CLN-MIT-002"));
        const auto mitClone = ws.findFmeaMitigationById(*mitCloneId);
        QVERIFY(mitClone.has_value());
        QCOMPARE(mitClone->title, QStringLiteral("Switch to Silicone Fluoroelastomer O-Ring (Copy)"));
        QCOMPARE(mitClone->version, QStringLiteral("1.0"));
        QCOMPARE(mitClone->status, QStringLiteral("Open"));
        QCOMPARE(mitClone->mitigationType, QStringLiteral("Prevention"));
        QCOMPARE(mitClone->controlStrategy, QStringLiteral("InherentlySafeDesign"));
        QCOMPARE(mitClone->recommendedAction, mit.recommendedAction);
        QCOMPARE(mitClone->owner, QStringLiteral("Carol"));
        QCOMPARE(mitClone->targetDate, QStringLiteral("2026-09-01"));
        QVERIFY(mitClone->actionsTaken.isEmpty());
        QVERIFY(mitClone->completionDate.isEmpty());
        QVERIFY(mitClone->verificationNotes.isEmpty());
        QVERIFY(mitClone->comments.isEmpty());
        QVERIFY(mitClone->attachments.isEmpty());
        QVERIFY(mitClone->links.isEmpty());

        // Clone FmeaMitigation WITH links into subproject "subprojects/mech"
        const auto mitSubCloneId = ws.cloneArtifact(mit.id, QStringLiteral("subprojects/mech"), true);
        QVERIFY(mitSubCloneId.has_value());
        QCOMPARE(*mitSubCloneId, QStringLiteral("MCH-MIT-001"));
        const auto mitSubClone = ws.findFmeaMitigationById(*mitSubCloneId);
        QVERIFY(mitSubClone.has_value());
        QCOMPARE(mitSubClone->projectPath, QStringLiteral("subprojects/mech"));
        QCOMPARE(mitSubClone->links.size(), 1);
        QCOMPARE(ws.index().outgoingLinks(*mitSubCloneId).size(), 1);

        // Unsupported / non-existent IDs return nullopt
        QVERIFY(!ws.cloneArtifact(QStringLiteral("DOES-NOT-EXIST")).has_value());
        QVERIFY(!ws.cloneArtifact(QStringLiteral("WIKI:index.md")).has_value());
    }

    // -----------------------------------------------------------------------
    // 5. FmeaMitigation WorkspaceService Collection & Bidirectional Traceability
    // -----------------------------------------------------------------------
    void fmeaMitigationCollectionAndTraceabilityHelpers() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("RiskHub"), QStringLiteral("RSK"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false));

        ProjectConfig subCfg;
        subCfg.id = QStringLiteral("power");
        subCfg.name = QStringLiteral("Power");
        subCfg.prefix = QStringLiteral("PWR");
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("power"), subCfg));
        const QString subPath = QStringLiteral("subprojects/power");

        FmeaItem fm1;
        fm1.id = QStringLiteral("RSK-FM-001");
        fm1.itemComponent = QStringLiteral("HV Bus");
        fm1.failureMode = QStringLiteral("Arc fault");
        QVERIFY(ws.saveFmeaItem(QString(), fm1));

        FmeaItem fm2;
        fm2.id = QStringLiteral("PWR-FM-001");
        fm2.itemComponent = QStringLiteral("DC-DC Stage");
        fm2.failureMode = QStringLiteral("Over-voltage surge");
        QVERIFY(ws.saveFmeaItem(subPath, fm2));

        FmeaMitigation m1;
        m1.id = QStringLiteral("RSK-MIT-001");
        m1.title = QStringLiteral("Shared Isolation Monitor");
        m1.recommendedAction = QStringLiteral("Trip contactors on isolation drop");
        QVERIFY(ws.saveFmeaMitigation(QString(), m1));

        FmeaMitigation m2;
        m2.id = QStringLiteral("PWR-MIT-001");
        m2.title = QStringLiteral("TVS Clamp Diode Array");
        m2.recommendedAction = QStringLiteral("Clamp transient spikes below 700V");
        QVERIFY(ws.saveFmeaMitigation(subPath, m2));

        // Verify collectFmeaMitigations scoping & findFmeaMitigationById
        QCOMPARE(ws.collectFmeaMitigations(QString(), true).size(), 2);
        QCOMPARE(ws.collectFmeaMitigations(QString(), false).size(), 1);
        QCOMPARE(ws.collectFmeaMitigations(subPath, false).size(), 1);
        const auto foundM2 = ws.findFmeaMitigationById(m2.id);
        QVERIFY(foundM2.has_value());
        QCOMPARE(foundM2->projectPath, subPath);
        QVERIFY(!ws.findFmeaMitigationById(QStringLiteral("NON-EXISTENT")).has_value());

        // Many-to-many traceability:
        // m1 mitigates both fm1 and fm2; fm1 also has mitigated_by -> m1 (dedup!) and mitigated_by -> m2
        QVERIFY(ws.addLink(m1.id, fm1.id, QStringLiteral("mitigates")));
        QVERIFY(ws.addLink(m1.id, fm2.id, QStringLiteral("mitigates")));
        QVERIFY(ws.addLink(fm1.id, m1.id, QStringLiteral("mitigated_by")));
        QVERIFY(ws.addLink(fm1.id, m2.id, QStringLiteral("mitigated_by")));

        // mitigationsForFmeaItem(fm1): returns sorted & deduplicated [PWR-MIT-001, RSK-MIT-001]
        const auto fm1Mits = ws.mitigationsForFmeaItem(fm1.id);
        QCOMPARE(fm1Mits.size(), 2);
        QCOMPARE(fm1Mits[0].id, QStringLiteral("PWR-MIT-001"));
        QCOMPARE(fm1Mits[1].id, QStringLiteral("RSK-MIT-001"));

        // mitigationsForFmeaItem(fm2): returns [RSK-MIT-001]
        const auto fm2Mits = ws.mitigationsForFmeaItem(fm2.id);
        QCOMPARE(fm2Mits.size(), 1);
        QCOMPARE(fm2Mits[0].id, QStringLiteral("RSK-MIT-001"));

        // fmeaItemsForMitigation(m1): returns sorted & deduplicated [PWR-FM-001, RSK-FM-001]
        const auto m1Items = ws.fmeaItemsForMitigation(m1.id);
        QCOMPARE(m1Items.size(), 2);
        QCOMPARE(m1Items[0].id, QStringLiteral("PWR-FM-001"));
        QCOMPARE(m1Items[1].id, QStringLiteral("RSK-FM-001"));

        // fmeaItemsForMitigation(m2): returns [RSK-FM-001] (via incoming mitigated_by)
        const auto m2Items = ws.fmeaItemsForMitigation(m2.id);
        QCOMPARE(m2Items.size(), 1);
        QCOMPARE(m2Items[0].id, QStringLiteral("RSK-FM-001"));

        // Empty ID safety
        QVERIFY(ws.mitigationsForFmeaItem(QString()).isEmpty());
        QVERIFY(ws.fmeaItemsForMitigation(QString()).isEmpty());
    }

    // -----------------------------------------------------------------------
    // 6. TestBuild Cloning & affects/resolves Link Relations
    // -----------------------------------------------------------------------
    void testBuildCloningAndAffectsResolvesLinks() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("BuildClone"), QStringLiteral("BCL"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false));

        ProjectConfig subCfg;
        subCfg.id = QStringLiteral("hw");
        subCfg.name = QStringLiteral("Hardware");
        subCfg.prefix = QStringLiteral("HW");
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("hw"), subCfg));
        const QString subPath = QStringLiteral("subprojects/hw");

        TestCase tc;
        tc.id = QStringLiteral("BCL-TC-001");
        tc.title = QStringLiteral("SIL Watchdog Check");
        tc.executionType = QStringLiteral("SIL");
        QVERIFY(ws.saveTestCase(QString(), tc));

        TestBuild bld;
        bld.id = QStringLiteral("BCL-BLD-001");
        bld.name = QStringLiteral("DVT Rev A");
        bld.hardwareRev = QStringLiteral("PCB-2.0");
        bld.firmwareRev = QStringLiteral("fw-2.0.1");
        bld.releaseDate = QStringLiteral("2026-09-10");
        bld.notes = QStringLiteral("Qualified bench build");
        bld.status = QStringLiteral("Frozen");
        bld.tags = {QStringLiteral("dvt")};
        QVERIFY(ws.saveTestBuild(QString(), bld));
        QVERIFY(ws.addLink(bld.id, tc.id, QStringLiteral("verified_by")));

        // Clone TestBuild into same project without links
        const auto cloneSame = ws.cloneArtifact(bld.id, QString(), false);
        QVERIFY(cloneSame.has_value());
        QVERIFY(cloneSame->startsWith(QStringLiteral("BCL-BLD-")));
        QVERIFY(*cloneSame != bld.id);
        const auto loadedSame = ws.findTestBuildById(*cloneSame);
        QVERIFY(loadedSame.has_value());
        QCOMPARE(loadedSame->name, QStringLiteral("DVT Rev A (Copy)"));
        QCOMPARE(loadedSame->status, QStringLiteral("Planned"));
        QCOMPARE(loadedSame->hardwareRev, QStringLiteral("PCB-2.0"));
        QCOMPARE(loadedSame->firmwareRev, QStringLiteral("fw-2.0.1"));
        QVERIFY(loadedSame->links.isEmpty());

        // Clone TestBuild into subproject with copyLinks = true
        const auto cloneSub = ws.cloneArtifact(bld.id, subPath, true);
        QVERIFY(cloneSub.has_value());
        QVERIFY(cloneSub->startsWith(QStringLiteral("HW-BLD-")));
        const auto loadedSub = ws.findTestBuildById(*cloneSub);
        QVERIFY(loadedSub.has_value());
        QCOMPARE(loadedSub->projectPath, subPath);
        QCOMPARE(loadedSub->links.size(), 1);
        QCOMPARE(loadedSub->links.first().targetId, tc.id);
        QCOMPARE(ws.index().outgoingLinks(*cloneSub).size(), 1);

        // WorkItem "affects" (CR -> TestBuild) and "resolves" (Task -> Defect) links
        WorkItem cr;
        cr.id = QStringLiteral("BCL-CR-001");
        cr.workItemType = QStringLiteral("ChangeRequest");
        cr.changeOrderKind = QStringLiteral("ECO");
        cr.summary = QStringLiteral("Update connector keying");
        QVERIFY(ws.saveWorkItem(QString(), cr));
        QVERIFY(ws.addLink(cr.id, bld.id, QStringLiteral("affects")));

        WorkItem def;
        def.id = QStringLiteral("BCL-DEF-001");
        def.workItemType = QStringLiteral("Defect");
        def.summary = QStringLiteral("Contactor chatter under brownout");
        QVERIFY(ws.saveWorkItem(QString(), def));

        WorkItem capaTask;
        capaTask.id = QStringLiteral("BCL-TASK-001");
        capaTask.workItemType = QStringLiteral("Task");
        capaTask.summary = QStringLiteral("Add hysteresis to precharge comparator");
        QVERIFY(ws.saveWorkItem(QString(), capaTask));
        QVERIFY(ws.addLink(capaTask.id, def.id, QStringLiteral("resolves")));

        const auto crOut = ws.index().outgoingLinks(cr.id);
        QCOMPARE(crOut.size(), 1);
        QCOMPARE(crOut.first().relation, QStringLiteral("affects"));
        QCOMPARE(crOut.first().targetId, bld.id);

        const auto defIn = ws.index().incomingLinks(def.id);
        QCOMPARE(defIn.size(), 1);
        QCOMPARE(defIn.first().relation, QStringLiteral("resolves"));
        QCOMPARE(defIn.first().sourceId, capaTask.id);
    }
};

QTEST_MAIN(TestCoreBatchA)
#include "test_core_batch_a.moc"
