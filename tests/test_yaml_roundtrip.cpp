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
};

QTEST_MAIN(TestYamlRoundtrip)
#include "test_yaml_roundtrip.moc"
