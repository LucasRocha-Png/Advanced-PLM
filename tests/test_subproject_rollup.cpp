#include <QtTest/QtTest>
#include <QTemporaryDir>

#include "core/service/WorkspaceService.h"

using namespace plm;

class TestSubprojectRollup : public QObject {
    Q_OBJECT
private slots:
    void artifactsRollUpFromNestedSubprojectsToParents() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Vehicle 2026"), QStringLiteral("SYS"), QStringLiteral("fsae"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("fsae")));

        ProjectConfig elecCfg;
        elecCfg.name = QStringLiteral("Electronics");
        elecCfg.prefix = QStringLiteral("EL");
        elecCfg.inherits = true;
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("electronics"), elecCfg));

        ProjectConfig bmsCfg;
        bmsCfg.name = QStringLiteral("BMS Firmware");
        bmsCfg.prefix = QStringLiteral("BMS");
        bmsCfg.inherits = true;
        QVERIFY(ws.createSubproject(QStringLiteral("subprojects/electronics"), QStringLiteral("bms"), bmsCfg));

        // Save items at all 3 levels
        WorkItem rootEpic;
        rootEpic.id = QStringLiteral("SYS-EPIC-001");
        rootEpic.workItemType = QStringLiteral("PortfolioEpic");
        rootEpic.summary = QStringLiteral("High Voltage System");
        QVERIFY(ws.saveWorkItem(QString(), rootEpic));

        WorkItem elecFeat;
        elecFeat.id = QStringLiteral("EL-FEAT-001");
        elecFeat.workItemType = QStringLiteral("Feature");
        elecFeat.parentId = QStringLiteral("SYS-EPIC-001");
        elecFeat.summary = QStringLiteral("Accumulator Control");
        QVERIFY(ws.saveWorkItem(QStringLiteral("subprojects/electronics"), elecFeat));

        WorkItem bmsTask;
        bmsTask.id = QStringLiteral("BMS-TASK-001");
        bmsTask.workItemType = QStringLiteral("Task");
        bmsTask.parentId = QStringLiteral("EL-FEAT-001");
        bmsTask.summary = QStringLiteral("Cell Temperature Polling");
        QVERIFY(ws.saveWorkItem(QStringLiteral("subprojects/electronics/subprojects/bms"), bmsTask));

        // Root roll-up must see all 3 items; Electronics sees 2; BMS sees 1
        QCOMPARE(ws.collectWorkItems(QString(), true).size(), 3);
        QCOMPARE(ws.collectWorkItems(QString(), false).size(), 1);
        QCOMPARE(ws.collectWorkItems(QStringLiteral("subprojects/electronics"), true).size(), 2);
        QCOMPARE(ws.collectWorkItems(QStringLiteral("subprojects/electronics/subprojects/bms"), true).size(), 1);

        // Verify Requirement parentReqId + cross-subproject roll-up
        Requirement parentReq;
        parentReq.id = QStringLiteral("SYS-REQ-001");
        parentReq.title = QStringLiteral("Thermal Protection");
        parentReq.statement = QStringLiteral("The system shall disconnect power above 60 C.");
        QVERIFY(ws.saveRequirement(QString(), parentReq));

        Requirement childReq;
        childReq.id = QStringLiteral("BMS-REQ-001");
        childReq.parentReqId = QStringLiteral("SYS-REQ-001");
        childReq.title = QStringLiteral("NTC Sampling Period");
        childReq.statement = QStringLiteral("The firmware shall sample all NTC sensors every 50 ms.");
        QVERIFY(ws.saveRequirement(QStringLiteral("subprojects/electronics/subprojects/bms"), childReq));

        const auto rolledReqs = ws.collectRequirements(QString(), true);
        QCOMPARE(rolledReqs.size(), 2);
        const auto loadedChild = ws.findRequirementById(QStringLiteral("BMS-REQ-001"));
        QVERIFY(loadedChild.has_value());
        QCOMPARE(loadedChild->parentReqId, QStringLiteral("SYS-REQ-001"));
        QCOMPARE(loadedChild->projectPath, QStringLiteral("subprojects/electronics/subprojects/bms"));

        // Verify Tests & FMEA roll-up
        TestCase tc;
        tc.id = QStringLiteral("BMS-TC-001");
        tc.title = QStringLiteral("Verify 50 ms NTC Sampling");
        QVERIFY(ws.saveTestCase(QStringLiteral("subprojects/electronics/subprojects/bms"), tc));
        QCOMPARE(ws.collectTestCases(QString(), true).size(), 1);

        FmeaItem fm;
        fm.id = QStringLiteral("EL-FM-001");
        fm.itemComponent = QStringLiteral("Contactor");
        fm.failureMode = QStringLiteral("Welded closed");
        QVERIFY(ws.saveFmeaItem(QStringLiteral("subprojects/electronics"), fm));
        QCOMPARE(ws.collectFmeaItems(QString(), true).size(), 1);
        QCOMPARE(ws.collectFmeaItems(QString(), true).first().projectPath, QStringLiteral("subprojects/electronics"));

        FmeaMitigation mit;
        mit.id = QStringLiteral("BMS-MIT-001");
        mit.title = QStringLiteral("Pre-charge Weld Detection");
        mit.recommendedAction = QStringLiteral("Check bus voltage before closing main contactor");
        QVERIFY(ws.saveFmeaMitigation(QStringLiteral("subprojects/electronics/subprojects/bms"), mit));
        QCOMPARE(ws.collectFmeaMitigations(QString(), true).size(), 1);
        QCOMPARE(ws.collectFmeaMitigations(QString(), false).size(), 0);
        QCOMPARE(ws.collectFmeaMitigations(QStringLiteral("subprojects/electronics"), true).size(), 1);
        QCOMPARE(ws.collectFmeaMitigations(QString(), true).first().projectPath,
                 QStringLiteral("subprojects/electronics/subprojects/bms"));
    }
};

QTEST_MAIN(TestSubprojectRollup)
#include "test_subproject_rollup.moc"
