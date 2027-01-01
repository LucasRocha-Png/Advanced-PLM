#include <QtTest/QtTest>

#include "core/model/ArtifactSchema.h"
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
        fm.fmeaType = QStringLiteral("SFMEA");
        fm.itemComponent = QStringLiteral("Relé de Pré-carga HV");
        fm.failureMode = QStringLiteral("Contato soldado fechado");
        fm.severity = 9;
        fm.occurrence = 4;
        fm.detection = 5;
        fm.classification = QStringLiteral("Safety");
        fm.riskStatus = QStringLiteral("Mitigating");
        fm.residualRiskNotes = QStringLiteral("Risco residual sob monitoramento de corrente de pré-carga.");
        fm.postSeverity = 9;
        fm.postOccurrence = 2;
        fm.postDetection = 2;

        const QString fYaml = YamlSerializer::toYaml(fm);
        const auto fParsed = YamlSerializer::fmeaItemFromYaml(fYaml);
        QVERIFY(fParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*fParsed), fYaml);
        QCOMPARE(fParsed->fmeaType, QStringLiteral("SFMEA"));
        QCOMPARE(fParsed->rpn(), 180);
        QCOMPARE(fParsed->actionPriority(), QStringLiteral("High"));
        QCOMPARE(fParsed->postActionPriority(), QStringLiteral("Medium"));
        QCOMPARE(fParsed->riskStatus, QStringLiteral("Mitigating"));
        QCOMPARE(fParsed->residualRiskNotes, fm.residualRiskNotes);
    }

    void fmeaMitigationRoundtripAndSemanticHash() {
        FmeaMitigation m;
        m.id = QStringLiteral("EL-MIT-001");
        m.version = QStringLiteral("1.2");
        m.title = QStringLiteral("Adicionar circuito de detecção de contato soldado");
        m.mitigationType = QStringLiteral("Detection");
        m.controlStrategy = QStringLiteral("ProtectiveMeasure");
        m.recommendedAction = QStringLiteral("Monitorar tensão pós-contator antes do fechamento do AIR+.\nAbortar pré-carga se delta > 5V.");
        m.owner = QStringLiteral("Eng. Ana");
        m.targetDate = QStringLiteral("2026-08-15");
        m.status = QStringLiteral("Verified");
        m.actionsTaken = QStringLiteral("Implementado comparador isolado na placa BMS Rev C.");
        m.completionDate = QStringLiteral("2026-08-10");
        m.verificationNotes = QStringLiteral("Validado em bancada HIL (EL-TC-014) com 100% de detecção.");
        m.createdAt = QStringLiteral("2026-07-01T10:00:00Z");
        m.updatedAt = QStringLiteral("2026-08-11T16:30:00Z");
        m.tags = {QStringLiteral("HV"), QStringLiteral("ASIL-C")};
        m.comments.append({QStringLiteral("Carlos"), QStringLiteral("2026-08-11T17:00:00Z"),
                           QStringLiteral("Evidência revisada emCCB.")});
        m.links.append({QStringLiteral("EL-FM-001"), QStringLiteral("mitigates"),
                        QStringLiteral("1.0"), QStringLiteral("deadbeef"), {}, {}});
        m.attachments.append({QStringLiteral("ATT-1"), QStringLiteral("scope_capture.png"),
                              QStringLiteral("managed"), QStringLiteral("attachments/EL-MIT-001/scope_capture.png"),
                              QStringLiteral("abc123"), 4096, QStringLiteral("Osciloscópio"),
                              QStringLiteral("2026-08-10T12:00:00Z")});

        const QString yaml1 = YamlSerializer::toYaml(m);
        const auto parsed = YamlSerializer::fmeaMitigationFromYaml(yaml1);
        QVERIFY(parsed.has_value());
        const QString yaml2 = YamlSerializer::toYaml(*parsed);
        QCOMPARE(yaml2, yaml1);

        QCOMPARE(parsed->id, m.id);
        QCOMPARE(parsed->version, m.version);
        QCOMPARE(parsed->title, m.title);
        QCOMPARE(parsed->mitigationType, QStringLiteral("Detection"));
        QCOMPARE(parsed->controlStrategy, QStringLiteral("ProtectiveMeasure"));
        QCOMPARE(parsed->recommendedAction, m.recommendedAction);
        QCOMPARE(parsed->owner, m.owner);
        QCOMPARE(parsed->targetDate, m.targetDate);
        QCOMPARE(parsed->status, QStringLiteral("Verified"));
        QCOMPARE(parsed->actionsTaken, m.actionsTaken);
        QCOMPARE(parsed->completionDate, m.completionDate);
        QCOMPARE(parsed->verificationNotes, m.verificationNotes);
        QCOMPARE(parsed->tags, m.tags);
        QCOMPARE(parsed->comments.size(), 1);
        QCOMPARE(parsed->links.size(), 1);
        QCOMPARE(parsed->links.first().relation, QStringLiteral("mitigates"));
        QCOMPARE(parsed->attachments.size(), 1);

        // Semantic hash stability: identical after roundtrip & unaffected by timestamps/links/projectPath
        const QString hash1 = YamlSerializer::semanticHash(m);
        QVERIFY(!hash1.isEmpty());
        QCOMPARE(YamlSerializer::semanticHash(*parsed), hash1);

        FmeaMitigation metaOnlyChange = *parsed;
        metaOnlyChange.createdAt = QStringLiteral("2026-09-01T00:00:00Z");
        metaOnlyChange.updatedAt = QStringLiteral("2026-09-02T00:00:00Z");
        metaOnlyChange.links.clear();
        metaOnlyChange.projectPath = QStringLiteral("subprojects/electronics");
        QCOMPARE(YamlSerializer::semanticHash(metaOnlyChange), hash1);

        // Semantic change must alter the hash
        FmeaMitigation semanticChange = *parsed;
        semanticChange.recommendedAction = QStringLiteral("Abortar pré-carga se delta > 2V.");
        QVERIFY(YamlSerializer::semanticHash(semanticChange) != hash1);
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
        pfmea.fmeaType = QStringLiteral("PFMEA");
        pfmea.itemComponent = QStringLiteral("Op 30 Busbar Torque");
        pfmea.failureMode = QStringLiteral("Under-torqued terminal");
        pfmea.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Machine"));
        pfmea.typeFields.insert(QStringLiteral("workstation_tooling"), QStringLiteral("Nutrunner #04"));
        const QString fmYaml = YamlSerializer::toYaml(pfmea);
        const auto fmParsed = YamlSerializer::fmeaItemFromYaml(fmYaml);
        QVERIFY(fmParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*fmParsed), fmYaml);
        QCOMPARE(fmParsed->fmeaType, QStringLiteral("PFMEA"));
        QCOMPARE(fmParsed->typeFields.value(QStringLiteral("four_m_category")), QStringLiteral("Machine"));

        FmeaItem ufmea;
        ufmea.id = QStringLiteral("SYS-FM-100");
        ufmea.fmeaType = QStringLiteral("UFMEA");
        ufmea.itemComponent = QStringLiteral("Emergency Stop Activation");
        ufmea.failureMode = QStringLiteral("Operator presses adjacent reset button under stress");
        ufmea.typeFields.insert(QStringLiteral("user_profile"), QStringLiteral("Pit crew technician"));
        ufmea.typeFields.insert(QStringLiteral("use_error_category"), QStringLiteral("Perception"));
        ufmea.typeFields.insert(QStringLiteral("use_environment"), QStringLiteral("Low light, wet conditions"));
        ufmea.typeFields.insert(QStringLiteral("hmi_control_if"), QStringLiteral("Shrouded mushroom button + high-contrast collar"));
        const QString uYaml = YamlSerializer::toYaml(ufmea);
        const auto uParsed = YamlSerializer::fmeaItemFromYaml(uYaml);
        QVERIFY(uParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*uParsed), uYaml);
        QCOMPARE(uParsed->fmeaType, QStringLiteral("UFMEA"));
        QCOMPARE(uParsed->typeFields.value(QStringLiteral("user_profile")), QStringLiteral("Pit crew technician"));
        QCOMPARE(uParsed->typeFields.value(QStringLiteral("use_error_category")), QStringLiteral("Perception"));
        QCOMPARE(uParsed->typeFields.value(QStringLiteral("use_environment")), QStringLiteral("Low light, wet conditions"));
        QCOMPARE(uParsed->typeFields.value(QStringLiteral("hmi_control_if")), QStringLiteral("Shrouded mushroom button + high-contrast collar"));

        FmeaItem swfmea;
        swfmea.id = QStringLiteral("SYS-FM-101");
        swfmea.fmeaType = QStringLiteral("SWFMEA");
        swfmea.itemComponent = QStringLiteral("BMS CAN-FD State Machine");
        swfmea.failureMode = QStringLiteral("Missed 10 ms over-voltage shutdown deadline");
        swfmea.typeFields.insert(QStringLiteral("sw_module"), QStringLiteral("bms_monitor.cpp / BMS_MCU_v2.4"));
        swfmea.typeFields.insert(QStringLiteral("sw_fault_type"), QStringLiteral("Timing / Deadline Miss"));
        swfmea.typeFields.insert(QStringLiteral("integrity_level"), QStringLiteral("ASIL-D"));
        const QString swYaml = YamlSerializer::toYaml(swfmea);
        const auto swParsed = YamlSerializer::fmeaItemFromYaml(swYaml);
        QVERIFY(swParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*swParsed), swYaml);
        QCOMPARE(swParsed->fmeaType, QStringLiteral("SWFMEA"));
        QCOMPARE(swParsed->typeFields.value(QStringLiteral("sw_module")), QStringLiteral("bms_monitor.cpp / BMS_MCU_v2.4"));
        QCOMPARE(swParsed->typeFields.value(QStringLiteral("sw_fault_type")), QStringLiteral("Timing / Deadline Miss"));
        QCOMPARE(swParsed->typeFields.value(QStringLiteral("integrity_level")), QStringLiteral("ASIL-D"));

        // Legacy YAML without fmea_type defaults cleanly to DFMEA
        QString legacyFmYaml = fmYaml;
        legacyFmYaml.replace(QStringLiteral("fmea_type: PFMEA\n"), QString());
        const auto legacyFmParsed = YamlSerializer::fmeaItemFromYaml(legacyFmYaml);
        QVERIFY(legacyFmParsed.has_value());
        QCOMPARE(legacyFmParsed->fmeaType, QStringLiteral("DFMEA"));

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

    void block1And2CrossArtifactRoundTripsAndDescriptions() {
        // 1. Requirement: Security type + ArtifactSchema fields, DAL-A..D, specLevel, display/short descriptions
        QVERIFY(requirementTypes().contains(QStringLiteral("Security")));
        for (const QString& rt : requirementTypes()) {
            QVERIFY2(!requirementTypeDisplayName(rt).isEmpty(), qPrintable(rt));
            QVERIFY2(!requirementTypeShortDescription(rt).isEmpty(), qPrintable(rt));
        }
        for (const QString& doc : requirementSpecDocTypes()) {
            QVERIFY2(!requirementSpecDocTypeDisplayName(doc).isEmpty(), qPrintable(doc));
            QVERIFY2(!requirementSpecDocTypeShortDescription(doc).isEmpty(), qPrintable(doc));
        }
        for (const QString& dal : {QStringLiteral("DAL-A"), QStringLiteral("DAL-B"),
                                   QStringLiteral("DAL-C"), QStringLiteral("DAL-D")}) {
            QVERIFY(safetyIntegrityLevels().contains(dal));
            QVERIFY(safetyLevelDisplayName(dal).contains(QStringLiteral("Design Assurance Level")));
        }

        const auto secFields = requirementCategoryFields(QStringLiteral("Security"));
        QStringList secKeys;
        for (const auto& f : secFields) secKeys.append(f.key);
        QVERIFY(secKeys.contains(QStringLiteral("threat_scenario")));
        QVERIFY(secKeys.contains(QStringLiteral("cal_level")));
        QVERIFY(secKeys.contains(QStringLiteral("security_control")));
        QVERIFY(requirementCategoryGuidance(QStringLiteral("Security")).contains(QStringLiteral("21434")));

        Requirement secReq;
        secReq.id = QStringLiteral("SYS-REQ-SEC-01");
        secReq.specId = QStringLiteral("SYS-SPEC-001");
        secReq.specLevel = QStringLiteral("SRS");
        secReq.title = QStringLiteral("Authenticated CAN-FD Torque Frames");
        secReq.statement = QStringLiteral("The VCU SHALL reject any torque command lacking a valid SecOC MAC.");
        secReq.reqType = QStringLiteral("Security");
        secReq.safetyLevel = QStringLiteral("DAL-A");
        secReq.typeFields.insert(QStringLiteral("threat_scenario"), QStringLiteral("Spoofed CAN-FD torque frame"));
        secReq.typeFields.insert(QStringLiteral("cal_level"), QStringLiteral("CAL-3"));
        secReq.typeFields.insert(QStringLiteral("security_control"), QStringLiteral("SecOC AES-CMAC-128"));
        const QString secYaml = YamlSerializer::toYaml(secReq);
        const auto secParsed = YamlSerializer::requirementFromYaml(secYaml);
        QVERIFY(secParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*secParsed), secYaml);
        QCOMPARE(secParsed->reqType, QStringLiteral("Security"));
        QCOMPARE(secParsed->specLevel, QStringLiteral("SRS"));
        QCOMPARE(secParsed->safetyLevel, QStringLiteral("DAL-A"));
        QCOMPARE(secParsed->typeFields.value(QStringLiteral("threat_scenario")), QStringLiteral("Spoofed CAN-FD torque frame"));
        QCOMPARE(secParsed->typeFields.value(QStringLiteral("cal_level")), QStringLiteral("CAL-3"));
        QCOMPARE(secParsed->typeFields.value(QStringLiteral("security_control")), QStringLiteral("SecOC AES-CMAC-128"));

        // 2. TestCase SIL & MIL execution types + ArtifactSchema + descriptions
        QVERIFY(testExecutionTypes().contains(QStringLiteral("SIL")));
        QVERIFY(testExecutionTypes().contains(QStringLiteral("MIL")));
        for (const QString& et : testExecutionTypes()) {
            QVERIFY2(!testExecutionTypeDisplayName(et).isEmpty(), qPrintable(et));
            QVERIFY2(!testExecutionTypeShortDescription(et).isEmpty(), qPrintable(et));
        }
        for (const QString& lv : testLevels()) {
            QVERIFY2(!testLevelDisplayName(lv).isEmpty(), qPrintable(lv));
            QVERIFY2(!testLevelShortDescription(lv).isEmpty(), qPrintable(lv));
        }

        const auto silFields = testCaseExecutionFields(QStringLiteral("SIL"));
        QStringList silKeys;
        for (const auto& f : silFields) silKeys.append(f.key);
        QVERIFY(silKeys.contains(QStringLiteral("sil_binary")));
        QVERIFY(silKeys.contains(QStringLiteral("sim_environment")));
        QVERIFY(silKeys.contains(QStringLiteral("fault_injection")));

        const auto milFields = testCaseExecutionFields(QStringLiteral("MIL"));
        QStringList milKeys;
        for (const auto& f : milFields) milKeys.append(f.key);
        QVERIFY(milKeys.contains(QStringLiteral("model_ref")));
        QVERIFY(milKeys.contains(QStringLiteral("sim_tool")));
        QVERIFY(milKeys.contains(QStringLiteral("solver_config")));

        TestCase silTc;
        silTc.id = QStringLiteral("SYS-TC-SIL-01");
        silTc.title = QStringLiteral("VCU Firmware SIL Bus-Off Recovery");
        silTc.testLevel = QStringLiteral("Integration");
        silTc.executionType = QStringLiteral("SIL");
        silTc.typeFields.insert(QStringLiteral("sil_binary"), QStringLiteral("build/sil/vcu_fw.elf"));
        silTc.typeFields.insert(QStringLiteral("sim_environment"), QStringLiteral("Linux QEMU Cortex-M7"));
        silTc.typeFields.insert(QStringLiteral("fault_injection"), QStringLiteral("CAN bus-off 50 ms"));
        const QString silYaml = YamlSerializer::toYaml(silTc);
        const auto silParsed = YamlSerializer::testCaseFromYaml(silYaml);
        QVERIFY(silParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*silParsed), silYaml);
        QCOMPARE(silParsed->executionType, QStringLiteral("SIL"));
        QCOMPARE(silParsed->typeFields.value(QStringLiteral("sil_binary")), QStringLiteral("build/sil/vcu_fw.elf"));

        TestCase milTc;
        milTc.id = QStringLiteral("SYS-TC-MIL-01");
        milTc.title = QStringLiteral("BMS Thermal Plant MIL Co-Simulation");
        milTc.testLevel = QStringLiteral("System");
        milTc.executionType = QStringLiteral("MIL");
        milTc.typeFields.insert(QStringLiteral("model_ref"), QStringLiteral("models/bms_thermal_v3.slx"));
        milTc.typeFields.insert(QStringLiteral("sim_tool"), QStringLiteral("MATLAB/Simulink R2025a"));
        milTc.typeFields.insert(QStringLiteral("solver_config"), QStringLiteral("ode4 fixed-step 1 ms"));
        const QString milYaml = YamlSerializer::toYaml(milTc);
        const auto milParsed = YamlSerializer::testCaseFromYaml(milYaml);
        QVERIFY(milParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*milParsed), milYaml);
        QCOMPARE(milParsed->executionType, QStringLiteral("MIL"));
        QCOMPARE(milParsed->typeFields.value(QStringLiteral("solver_config")), QStringLiteral("ode4 fixed-step 1 ms"));

        // 3. First-class TestBuild YAML round-trip, semanticHash, and TestPlan::buildIds
        TestBuild bld;
        bld.id = QStringLiteral("SYS-BLD-001");
        bld.name = QStringLiteral("DVT Rev B2");
        bld.hardwareRev = QStringLiteral("PCB-Rev-B2");
        bld.firmwareRev = QStringLiteral("v2.1.0-rc1");
        bld.releaseDate = QStringLiteral("2026-07-01");
        bld.notes = QStringLiteral("Updated shunt resistor + CAN-FD driver");
        bld.status = QStringLiteral("Active");
        bld.tags = {QStringLiteral("dvt"), QStringLiteral("hil")};
        bld.links.append({QStringLiteral("SYS-TC-SIL-01"), QStringLiteral("verified_by"), QStringLiteral("1.0"), {}, {}, {}});
        const QString bldYaml = YamlSerializer::toYaml(bld);
        const auto bldParsed = YamlSerializer::testBuildFromYaml(bldYaml);
        QVERIFY(bldParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*bldParsed), bldYaml);
        QCOMPARE(bldParsed->id, QStringLiteral("SYS-BLD-001"));
        QCOMPARE(bldParsed->hardwareRev, QStringLiteral("PCB-Rev-B2"));
        QCOMPARE(bldParsed->firmwareRev, QStringLiteral("v2.1.0-rc1"));
        QCOMPARE(bldParsed->status, QStringLiteral("Active"));
        QCOMPARE(bldParsed->tags, QStringList({QStringLiteral("dvt"), QStringLiteral("hil")}));
        QCOMPARE(bldParsed->links.size(), 1);

        const QString bldHash1 = YamlSerializer::semanticHash(bld);
        TestBuild bldNonSemantic = bld;
        bldNonSemantic.updatedAt = QStringLiteral("2026-07-02T10:00:00Z");
        bldNonSemantic.links.clear();
        QCOMPARE(YamlSerializer::semanticHash(bldNonSemantic), bldHash1);
        TestBuild bldSemantic = bld;
        bldSemantic.firmwareRev = QStringLiteral("v2.1.1");
        QVERIFY(YamlSerializer::semanticHash(bldSemantic) != bldHash1);

        TestPlan plan;
        plan.id = QStringLiteral("SYS-TPLAN-010");
        plan.title = QStringLiteral("SIL/MIL Qualification Plan");
        plan.buildIds = {QStringLiteral("SYS-BLD-001"), QStringLiteral("SYS-BLD-002")};
        plan.testCaseIds = {silTc.id, milTc.id};
        const QString planYaml = YamlSerializer::toYaml(plan);
        const auto planParsed = YamlSerializer::testPlanFromYaml(planYaml);
        QVERIFY(planParsed.has_value());
        QCOMPARE(YamlSerializer::toYaml(*planParsed), planYaml);
        QCOMPARE(planParsed->buildIds, QStringList({QStringLiteral("SYS-BLD-001"), QStringLiteral("SYS-BLD-002")}));

        // 4. WorkItem changeOrderKind (ECR/ECO/ECN), affects/resolves relations, Milestone::milestoneType
        QCOMPARE(workItemChangeOrderKinds(), QStringList({QStringLiteral("ECR"), QStringLiteral("ECO"), QStringLiteral("ECN")}));
        for (const QString& k : workItemChangeOrderKinds()) {
            QVERIFY(!workItemChangeOrderKindDisplayName(k).isEmpty());
            QVERIFY(!workItemChangeOrderKindShortDescription(k).isEmpty());
            WorkItem cr;
            cr.id = QStringLiteral("SYS-CR-010");
            cr.workItemType = QStringLiteral("ChangeRequest");
            cr.summary = QStringLiteral("Upgrade Busbar %1").arg(k);
            cr.changeOrderKind = k;
            const QString crYaml = YamlSerializer::toYaml(cr);
            const auto crParsed = YamlSerializer::workItemFromYaml(crYaml);
            QVERIFY(crParsed.has_value());
            QCOMPARE(crParsed->changeOrderKind, k);
        }
        // Legacy WorkItem YAML without change_order_kind defaults to ECR
        WorkItem legacyCr;
        legacyCr.id = QStringLiteral("SYS-CR-011");
        legacyCr.workItemType = QStringLiteral("ChangeRequest");
        legacyCr.summary = QStringLiteral("Legacy CR");
        QString legacyCrYaml = YamlSerializer::toYaml(legacyCr);
        legacyCrYaml.replace(QStringLiteral("change_order_kind: ECR\n"), QString());
        const auto legacyCrParsed = YamlSerializer::workItemFromYaml(legacyCrYaml);
        QVERIFY(legacyCrParsed.has_value());
        QCOMPARE(legacyCrParsed->changeOrderKind, QStringLiteral("ECR"));

        QVERIFY(standardLinkRelations().contains(QStringLiteral("affects")));
        QVERIFY(standardLinkRelations().contains(QStringLiteral("resolves")));
        QVERIFY(allowedLinkRelationsFor(ArtifactType::WorkItem).contains(QStringLiteral("affects")));
        QVERIFY(allowedLinkRelationsFor(ArtifactType::WorkItem).contains(QStringLiteral("resolves")));
        QVERIFY(allowedTargetTypesFor(ArtifactType::WorkItem, QStringLiteral("affects")).contains(ArtifactType::Requirement));
        QVERIFY(allowedTargetTypesFor(ArtifactType::WorkItem, QStringLiteral("affects")).contains(ArtifactType::TestBuild));
        QCOMPARE(allowedTargetTypesFor(ArtifactType::WorkItem, QStringLiteral("resolves")),
                 QList<ArtifactType>({ArtifactType::WorkItem}));

        QCOMPARE(milestoneTypes(), QStringList({QStringLiteral("Gate"), QStringLiteral("Release"),
                                                QStringLiteral("Delivery"), QStringLiteral("Compliance")}));
        for (const QString& mt : milestoneTypes()) {
            QVERIFY(!milestoneTypeDisplayName(mt).isEmpty());
            QVERIFY(!milestoneTypeShortDescription(mt).isEmpty());
            Milestone ms;
            ms.id = QStringLiteral("SYS-MS-010");
            ms.title = QStringLiteral("Milestone %1").arg(mt);
            ms.milestoneType = mt;
            ms.targetDate = QStringLiteral("2026-10-01");
            const QString msYaml = YamlSerializer::toYaml(ms);
            const auto msParsed = YamlSerializer::milestoneFromYaml(msYaml);
            QVERIFY(msParsed.has_value());
            QCOMPARE(YamlSerializer::toYaml(*msParsed), msYaml);
            QCOMPARE(msParsed->milestoneType, mt);
        }
        // Legacy Milestone YAML without milestone_type defaults to Gate
        Milestone legacyMs;
        legacyMs.id = QStringLiteral("SYS-MS-011");
        legacyMs.title = QStringLiteral("Legacy Gate");
        legacyMs.milestoneType = QStringLiteral("Release");
        QString legacyMsYaml = YamlSerializer::toYaml(legacyMs);
        legacyMsYaml.replace(QStringLiteral("milestone_type: Release\n"), QString());
        const auto legacyMsParsed = YamlSerializer::milestoneFromYaml(legacyMsYaml);
        QVERIFY(legacyMsParsed.has_value());
        QCOMPARE(legacyMsParsed->milestoneType, QStringLiteral("Gate"));
    }
};

QTEST_MAIN(TestYamlRoundtrip)
#include "test_yaml_roundtrip.moc"
