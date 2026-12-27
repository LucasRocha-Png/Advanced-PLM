#include <QtTest/QtTest>

#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"
#include "core/storage/YamlSerializer.h"

using namespace plm;

class TestYamlRoundtrip : public QObject {
    Q_OBJECT
private slots:
    void workItemRoundtripAndDeterminism() {
        WorkItem w;
        w.id = QStringLiteral("EL-EPIC-001");
        w.workItemType = QStringLiteral("PortfolioEpic");
        w.summary = QStringLiteral("Desenvolver BMS de Alta Tensão 600V");
        w.discipline = QStringLiteral("Electrical");
        w.subsystem = QStringLiteral("BMS");
        w.status = QStringLiteral("InProgress");
        w.priority = QStringLiteral("P1-Critical");
        w.severity = QStringLiteral("Critical");
        w.pi = QStringLiteral("PI-2-Design");
        w.sprint = QStringLiteral("Sprint-03");
        w.storyPoints = 13;
        w.wsjf = {8, 8, 5, 3};
        w.estimatedHours = 40.0;
        w.spentHours = 12.5;
        w.description = QStringLiteral("Linha 1\nLinha 2 com detalhes técnicos.");
        w.acceptanceCriteria.append({QStringLiteral("Atende FSAE EV 7.1"), true});
        w.comments.append({QStringLiteral("Ana"), QStringLiteral("2026-12-24T10:00:00Z"), QStringLiteral("Revisado em banca.")});
        w.links.append({QStringLiteral("SYS-REQ-001"), QStringLiteral("implements"), QStringLiteral("1.0"), QStringLiteral("abc123"), {}, {}});

        const QString yaml1 = YamlSerializer::toYaml(w);
        const auto parsed = YamlSerializer::workItemFromYaml(yaml1);
        QVERIFY(parsed.has_value());
        const QString yaml2 = YamlSerializer::toYaml(*parsed);
        QCOMPARE(yaml1, yaml2);
        QCOMPARE(parsed->wsjf.businessValue, 8);
        QCOMPARE(parsed->acceptanceCriteria.size(), 1);
        QCOMPARE(parsed->comments.size(), 1);
        QCOMPARE(parsed->links.size(), 1);
    }

    void requirementAndFmeaRoundtrip() {
        Requirement r;
        r.id = QStringLiteral("SYS-REQ-001");
        r.specId = QStringLiteral("SYS-RSPEC-001");
        r.title = QStringLiteral("Desligamento do Acumulador em Sobretemperatura");
        r.version = QStringLiteral("1.2");
        r.status = QStringLiteral("Approved");
        r.reqType = QStringLiteral("Safety");
        r.safetyLevel = QStringLiteral("ASIL-C");
        r.statement = QStringLiteral("O BMS DEVE abrir os AIRs em menos de 1s se qualquer célula exceder 60°C.");
        r.sourceReference = QStringLiteral("FSAE Rules 2026 §EV.7.1");
        r.acceptanceThreshold = {QStringLiteral("60"), QStringLiteral("±1"), QStringLiteral("°C")};
        r.verificationMethods = {QStringLiteral("Test"), QStringLiteral("Analysis")};

        const QString rYaml = YamlSerializer::toYaml(r);
        const auto rParsed = YamlSerializer::requirementFromYaml(rYaml);
        QVERIFY(rParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*rParsed), rYaml);
        QCOMPARE(rParsed->safetyLevel, QStringLiteral("ASIL-C"));
        QCOMPARE(rParsed->acceptanceThreshold.unit, QStringLiteral("°C"));

        FmeaItem fm;
        fm.id = QStringLiteral("EL-FM-001");
        fm.analysisId = QStringLiteral("EL-FMEA-001");
        fm.itemComponent = QStringLiteral("Relé de Pré-carga HV");
        fm.failureMode = QStringLiteral("Contato soldado fechado");
        fm.severity = 9;
        fm.occurrence = 4;
        fm.detection = 5;
        fm.classification = QStringLiteral("Safety");
        fm.postSeverity = 9;
        fm.postOccurrence = 2;
        fm.postDetection = 2;

        const QString fYaml = YamlSerializer::toYaml(fm);
        const auto fParsed = YamlSerializer::fmeaItemFromYaml(fYaml);
        QVERIFY(fParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*fParsed), fYaml);
        QCOMPARE(fParsed->rpn(), 180);
        QCOMPARE(fParsed->actionPriority(), QStringLiteral("High"));
        QCOMPARE(fParsed->postActionPriority(), QStringLiteral("Medium"));
    }

    void testCaseAndLifecycleRoundtrip() {
        TestCase tc;
        tc.id = QStringLiteral("EL-TC-001");
        tc.title = QStringLiteral("Teste de abertura de AIR sob 61°C");
        tc.executionType = QStringLiteral("HIL/Bench");
        tc.testEquipment = {QStringLiteral("Osciloscópio"), QStringLiteral("Simulador NTC")};
        tc.steps.append({1, QStringLiteral("Injetar resistência equivalente a 61°C"), QStringLiteral("R=2.4kOhm"), QStringLiteral("AIR abre em < 1s")});

        const QString tcYaml = YamlSerializer::toYaml(tc);
        const auto tcParsed = YamlSerializer::testCaseFromYaml(tcYaml);
        QVERIFY(tcParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*tcParsed), tcYaml);
        QCOMPARE(tcParsed->steps.size(), 1);
        QCOMPARE(tcParsed->testEquipment.size(), 2);

        Baseline bl;
        bl.id = QStringLiteral("BL-SRR-2026");
        bl.name = QStringLiteral("Baseline SRR");
        bl.entries.append({QStringLiteral("SYS-REQ-001"), {}, QStringLiteral("requirement"), QStringLiteral("Req 1"), QStringLiteral("1.0"), QStringLiteral("Approved"), QStringLiteral("deadbeef")});
        const QString blYaml = YamlSerializer::toYaml(bl);
        const auto blParsed = YamlSerializer::baselineFromYaml(blYaml);
        QVERIFY(blParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*blParsed), blYaml);

        Sprint sp;
        sp.id = QStringLiteral("SPR-001");
        sp.name = QStringLiteral("Sprint 1 — Prototype Bring-up");
        sp.goal = QStringLiteral("Validate HV BMS bench power-on");
        sp.startDate = QStringLiteral("2026-01-05");
        sp.endDate = QStringLiteral("2026-01-19");
        sp.status = QStringLiteral("Active");
        sp.capacityHours = 120.0;
        const QString spYaml = YamlSerializer::toYaml(sp);
        const auto spParsed = YamlSerializer::sprintFromYaml(spYaml);
        QVERIFY(spParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*spParsed), spYaml);
        QCOMPARE(spParsed->capacityHours, 120.0);

        Requirement hd;
        hd.id = QStringLiteral("SYS-REQ-HD1");
        hd.itemKind = QStringLiteral("Heading");
        hd.title = QStringLiteral("3. Electrical Safety Requirements");
        const QString hdYaml = YamlSerializer::toYaml(hd);
        const auto hdParsed = YamlSerializer::requirementFromYaml(hdYaml);
        QVERIFY(hdParsed.has_value());
        QCOMPARE(hdParsed->itemKind, QStringLiteral("Heading"));
        QCOMPARE(YamlSerializer::toYaml(*hdParsed), hdYaml);
    }

    void typeSpecificArtifactFieldsRoundtrip() {
        // 1. ChangeRequest (ECR/ECO) fields roundtrip & clean omission on unrelated types
        WorkItem cr;
        cr.id = QStringLiteral("SYS-CR-001");
        cr.workItemType = QStringLiteral("ChangeRequest");
        cr.summary = QStringLiteral("ECO-001: Upgrade HV Busbar thickness");
        cr.changeClass = QStringLiteral("Class I - Major (Form/Fit/Function/Safety)");
        cr.changeUrgency = QStringLiteral("Urgent (Next Build)");
        cr.affectedBaseline = QStringLiteral("BL-CDR-2026");
        cr.affectedItems = QStringLiteral("HV-BUS-001 Rev A, Pack Assembly DWG-04");
        cr.proposedSolution = QStringLiteral("Increase busbar thickness from 2mm to 3mm Cu-ETP");
        cr.technicalImpact = QStringLiteral("Reduces steady-state temperature rise by 14 C");
        cr.costImpact = QStringLiteral("+$28/pack BOM");
        cr.scheduleImpact = QStringLiteral("+3 days CNC lead time");
        cr.ccbDecision = QStringLiteral("Approved with Conditions");
        cr.ccbDecisionDate = QStringLiteral("2026-12-26");
        cr.ccbNotes = QStringLiteral("Verify clearance with enclosure lid CAD before cutting");

        const QString crYaml = YamlSerializer::toYaml(cr);
        const auto crParsed = YamlSerializer::workItemFromYaml(crYaml);
        QVERIFY(crParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*crParsed), crYaml);
        QCOMPARE(crParsed->ccbDecision, QStringLiteral("Approved with Conditions"));
        QCOMPARE(crParsed->costImpact, QStringLiteral("+$28/pack BOM"));
        QVERIFY(!crYaml.contains(QStringLiteral("business_case:")));
        QVERIFY(!crYaml.contains(QStringLiteral("user_role:")));

        // 2. Epic / Feature / Story / Task / Defect specific fields
        WorkItem epic;
        epic.id = QStringLiteral("SYS-EPIC-010");
        epic.workItemType = QStringLiteral("Epic");
        epic.summary = QStringLiteral("600V Powertrain Platform");
        epic.sponsor = QStringLiteral("Chief Engineer");
        epic.businessCase = QStringLiteral("Reduce pack mass by 12% while increasing continuous power");
        epic.scopeBoundaries = QStringLiteral("Includes pack & inverter; excludes charger");
        epic.budgetEstimate = QStringLiteral("$45,000 / 600 eng-hrs");
        const auto epicParsed = YamlSerializer::workItemFromYaml(YamlSerializer::toYaml(epic));
        QVERIFY(epicParsed.has_value());
        QCOMPARE(epicParsed->sponsor, QStringLiteral("Chief Engineer"));
        QCOMPARE(epicParsed->budgetEstimate, QStringLiteral("$45,000 / 600 eng-hrs"));

        WorkItem task;
        task.id = QStringLiteral("SYS-TASK-010");
        task.workItemType = QStringLiteral("Task");
        task.summary = QStringLiteral("Thermal FEA on coldplate");
        task.activityType = QStringLiteral("Analysis / Simulation");
        task.deliverable = QStringLiteral("FEA Report PDF + STEP Rev B");
        const QString taskYaml = YamlSerializer::toYaml(task);
        const auto taskParsed = YamlSerializer::workItemFromYaml(taskYaml);
        QVERIFY(taskParsed.has_value());
        QCOMPARE(taskParsed->activityType, QStringLiteral("Analysis / Simulation"));
        QCOMPARE(taskParsed->deliverable, QStringLiteral("FEA Report PDF + STEP Rev B"));
        QVERIFY(!taskYaml.contains(QStringLiteral("ccb_decision:")));

        // 3. Requirement, FmeaItem, and TestCase typeFields roundtrip
        Requirement safetyReq;
        safetyReq.id = QStringLiteral("SYS-REQ-099");
        safetyReq.reqType = QStringLiteral("Safety");
        safetyReq.title = QStringLiteral("HV Isolation Loss Cutoff");
        safetyReq.statement = QStringLiteral("The BMS SHALL open AIRs within 100 ms upon IMD fault.");
        safetyReq.typeFields.insert(QStringLiteral("safe_state"), QStringLiteral("All AIRs open, Bus < 60V"));
        safetyReq.typeFields.insert(QStringLiteral("ftti"), QStringLiteral("<= 100 ms"));
        const QString reqYaml = YamlSerializer::toYaml(safetyReq);
        const auto reqParsed = YamlSerializer::requirementFromYaml(reqYaml);
        QVERIFY(reqParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*reqParsed), reqYaml);
        QCOMPARE(reqParsed->typeFields.value(QStringLiteral("ftti")), QStringLiteral("<= 100 ms"));

        FmeaItem pfmea;
        pfmea.id = QStringLiteral("SYS-FM-099");
        pfmea.itemComponent = QStringLiteral("Op 30 Busbar Torque");
        pfmea.failureMode = QStringLiteral("Under-torqued terminal");
        pfmea.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Machine"));
        pfmea.typeFields.insert(QStringLiteral("workstation_tooling"), QStringLiteral("Nutrunner #04"));
        const QString fmYaml = YamlSerializer::toYaml(pfmea);
        const auto fmParsed = YamlSerializer::fmeaItemFromYaml(fmYaml);
        QVERIFY(fmParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*fmParsed), fmYaml);
        QCOMPARE(fmParsed->typeFields.value(QStringLiteral("four_m_category")), QStringLiteral("Machine"));

        TestCase autoTc;
        autoTc.id = QStringLiteral("SYS-TC-099");
        autoTc.title = QStringLiteral("Automated CAN Watchdog Timeout");
        autoTc.executionType = QStringLiteral("Automated");
        autoTc.typeFields.insert(QStringLiteral("script_path"), QStringLiteral("tests/test_can_wd.py"));
        autoTc.typeFields.insert(QStringLiteral("ci_framework"), QStringLiteral("pytest / Python"));
        const QString tcYaml = YamlSerializer::toYaml(autoTc);
        const auto tcParsed = YamlSerializer::testCaseFromYaml(tcYaml);
        QVERIFY(tcParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*tcParsed), tcYaml);
        QCOMPARE(tcParsed->typeFields.value(QStringLiteral("script_path")), QStringLiteral("tests/test_can_wd.py"));
    }
};

QTEST_MAIN(TestYamlRoundtrip)
#include "test_yaml_roundtrip.moc"
