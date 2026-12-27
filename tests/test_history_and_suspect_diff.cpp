#include <QtTest/QtTest>
#include <QFileInfo>
#include <QTemporaryDir>

#include "core/service/WorkspaceService.h"
#include "core/storage/YamlSerializer.h"

using namespace plm;

class TestHistoryAndSuspectDiff : public QObject {
    Q_OBJECT

private slots:
    void historyYamlRoundTrip() {
        QList<ArtifactHistoryEntry> entries;

        ArtifactHistoryEntry e1;
        e1.revision = 1;
        e1.timestamp = QStringLiteral("2026-01-10T10:00:00Z");
        e1.author = QStringLiteral("Alice");
        e1.version = QStringLiteral("1.0");
        e1.contentHash = QStringLiteral("hash-rev-1");
        e1.changeSummary = QStringLiteral("Initial version");
        entries.append(e1);

        ArtifactHistoryEntry e2;
        e2.revision = 2;
        e2.timestamp = QStringLiteral("2026-01-11T12:30:00Z");
        e2.author = QStringLiteral("Bob");
        e2.version = QStringLiteral("1.1");
        e2.contentHash = QStringLiteral("hash-rev-2");
        e2.previousHash = QStringLiteral("hash-rev-1");
        e2.changeSummary = QStringLiteral("Updated Statement, Priority");
        e2.changes.append(FieldChange{QStringLiteral("Statement"),
                                      QStringLiteral("Line 1\nLine 2"),
                                      QStringLiteral("Updated line 1\nLine 2")});
        e2.changes.append(FieldChange{QStringLiteral("Priority"),
                                      QStringLiteral("Must"),
                                      QStringLiteral("Should")});
        entries.append(e2);

        const QString yaml = YamlSerializer::serializeHistory(entries);
        const auto parsed = YamlSerializer::deserializeHistory(yaml);

        QCOMPARE(parsed.size(), 2);
        QCOMPARE(parsed[0].revision, 1);
        QCOMPARE(parsed[0].author, QStringLiteral("Alice"));
        QCOMPARE(parsed[0].contentHash, QStringLiteral("hash-rev-1"));
        QCOMPARE(parsed[0].changeSummary, QStringLiteral("Initial version"));
        QVERIFY(parsed[0].changes.isEmpty());

        QCOMPARE(parsed[1].revision, 2);
        QCOMPARE(parsed[1].author, QStringLiteral("Bob"));
        QCOMPARE(parsed[1].version, QStringLiteral("1.1"));
        QCOMPARE(parsed[1].previousHash, QStringLiteral("hash-rev-1"));
        QCOMPARE(parsed[1].changes.size(), 2);
        QCOMPARE(parsed[1].changes[0].field, QStringLiteral("Statement"));
        QCOMPARE(parsed[1].changes[0].oldValue, QStringLiteral("Line 1\nLine 2"));
        QCOMPARE(parsed[1].changes[0].newValue, QStringLiteral("Updated line 1\nLine 2"));
        QCOMPARE(parsed[1].changes[1].field, QStringLiteral("Priority"));
        QCOMPARE(parsed[1].changes[1].newValue, QStringLiteral("Should"));
    }

    void fieldLevelDiffs() {
        // 1. WorkItem diff (ignores createdAt, updatedAt, links, attachments)
        WorkItem w1;
        w1.id = QStringLiteral("SYS-WI-001");
        w1.summary = QStringLiteral("Design BMS enclosure");
        w1.status = QStringLiteral("New");
        w1.priority = QStringLiteral("P2-High");
        w1.estimatedHours = 12.0;
        w1.tags = {QStringLiteral("hv"), QStringLiteral("mech")};
        w1.acceptanceCriteria = {{QStringLiteral("IP65 sealed"), false}};

        WorkItem w2 = w1;
        w2.createdAt = QStringLiteral("2026-01-01T00:00:00Z");
        w2.updatedAt = QStringLiteral("2026-01-02T00:00:00Z");
        w2.links.append(ArtifactLink{QStringLiteral("SYS-REQ-001"), QStringLiteral("implements"), {}, {}, {}, {}});
        w2.attachments.append(AttachmentRef{QStringLiteral("ATT-1"), QStringLiteral("cad.step"), {}, {}, {}, 0, {}, {}});
        QVERIFY(YamlSerializer::diffWorkItem(w1, w2).isEmpty());

        w2.status = QStringLiteral("InProgress");
        w2.estimatedHours = 16.5;
        w2.acceptanceCriteria[0].done = true;
        w2.tags.append(QStringLiteral("thermal"));
        const auto wDiff = YamlSerializer::diffWorkItem(w1, w2);
        QCOMPARE(wDiff.size(), 4);

        // 2. Requirement diff
        Requirement r1;
        r1.id = QStringLiteral("SYS-REQ-001");
        r1.title = QStringLiteral("Max Bus Voltage");
        r1.statement = QStringLiteral("Bus voltage <= 600V.");
        r1.acceptanceThreshold = {QStringLiteral("600"), QStringLiteral("5"), QStringLiteral("V")};

        Requirement r2 = r1;
        r2.statement = QStringLiteral("Bus voltage <= 580V.");
        r2.safetyLevel = QStringLiteral("ASIL-C");
        r2.acceptanceThreshold.target = QStringLiteral("580");
        const auto rDiff = YamlSerializer::diffRequirement(r1, r2);
        QCOMPARE(rDiff.size(), 3);

        // 3. TestCase diff
        TestCase tc1;
        tc1.id = QStringLiteral("SYS-TC-001");
        tc1.title = QStringLiteral("HV Isolation Test");
        tc1.estimatedDurationMin = 20;
        tc1.steps = {{1, QStringLiteral("Apply 500V"), QStringLiteral("500V DC"), QStringLiteral("> 500 Ohm/V")}};

        TestCase tc2 = tc1;
        tc2.estimatedDurationMin = 30;
        tc2.steps[0].expectedResult = QStringLiteral("> 1000 Ohm/V");
        const auto tcDiff = YamlSerializer::diffTestCase(tc1, tc2);
        QCOMPARE(tcDiff.size(), 2);

        // 4. FmeaItem diff (includes RPN change)
        FmeaItem f1;
        f1.id = QStringLiteral("SYS-FMEA-001");
        f1.itemComponent = QStringLiteral("Contactor");
        f1.failureMode = QStringLiteral("Welded closed");
        f1.severity = 9;
        f1.occurrence = 3;
        f1.detection = 5;

        FmeaItem f2 = f1;
        f2.occurrence = 2;
        f2.recommendedActions = QStringLiteral("Add pre-charge resistor monitoring");
        const auto fDiff = YamlSerializer::diffFmeaItem(f1, f2);
        // Occurrence (3->2), RPN (135->90), Recommended Actions
        QCOMPARE(fDiff.size(), 3);

        // 5. WikiPage diff
        WikiPage wp1;
        wp1.title = QStringLiteral("Architecture");
        wp1.content = QStringLiteral("# Architecture\nInitial");
        WikiPage wp2 = wp1;
        wp2.content = QStringLiteral("# Architecture\nUpdated");
        const auto wpDiff = YamlSerializer::diffWikiPage(wp1, wp2);
        QCOMPARE(wpDiff.size(), 1);
        QCOMPARE(wpDiff[0].field, QStringLiteral("Content"));
    }

    void automaticHistoryBaselineSeedingAndSuspectDiff() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("PLM Test"), QStringLiteral("SYS"), QStringLiteral("nasa_se"));
        QString err;
        QVERIFY2(ws.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("nasa_se"), &err), qPrintable(err));

        ProjectConfig subCfg;
        subCfg.name = QStringLiteral("Powertrain");
        subCfg.prefix = QStringLiteral("PT");
        subCfg.inherits = true;
        QVERIFY2(ws.createSubproject(QString(), QStringLiteral("powertrain"), subCfg, &err), qPrintable(err));

        // Create Requirement via WorkspaceService -> rev 1 automatically recorded
        Requirement req;
        req.id = QStringLiteral("SYS-REQ-001");
        req.title = QStringLiteral("Max Bus Voltage");
        req.version = QStringLiteral("1.0");
        req.status = QStringLiteral("Approved");
        req.priority = QStringLiteral("Must");
        req.owner = QStringLiteral("Ana");
        req.statement = QStringLiteral("Voltage <= 600V");
        QVERIFY(ws.saveRequirement(QString(), req));

        auto hist = ws.artifactHistory(QStringLiteral("SYS-REQ-001"));
        QCOMPARE(hist.size(), 1);
        QCOMPARE(hist[0].revision, 1);
        QCOMPARE(hist[0].changeSummary, QStringLiteral("Initial version"));
        QCOMPARE(hist[0].author, QStringLiteral("Ana"));

        // Create TestCase in subproject and link -> SYS-REQ-001
        TestCase tc;
        tc.id = QStringLiteral("PT-TC-001");
        tc.title = QStringLiteral("Bus Voltage Verification");
        tc.version = QStringLiteral("1.2");
        tc.status = QStringLiteral("ReadyForReview");
        tc.owner = QStringLiteral("Bruno");
        QVERIFY(ws.saveTestCase(QStringLiteral("subprojects/powertrain"), tc));
        QVERIFY(ws.addLink(QStringLiteral("PT-TC-001"), QStringLiteral("SYS-REQ-001"), QStringLiteral("verifies")));

        // Adding a link must NOT create a spurious history entry on PT-TC-001
        QCOMPARE(ws.artifactHistory(QStringLiteral("PT-TC-001")).size(), 1);

        // Edit 1 on SYS-REQ-001: statement 600V -> 580V, priority Must -> Should
        req.statement = QStringLiteral("Voltage <= 580V");
        req.priority = QStringLiteral("Should");
        req.version = QStringLiteral("1.1");
        QVERIFY(ws.saveRequirement(QString(), req));

        // Edit 2 on SYS-REQ-001: statement 580V -> 550V, priority reverted Should -> Must, rationale added
        req.statement = QStringLiteral("Voltage <= 550V");
        req.priority = QStringLiteral("Must");
        req.rationale = QStringLiteral("Added 50V insulation safety margin");
        req.version = QStringLiteral("1.2");
        QVERIFY(ws.saveRequirement(QString(), req));

        hist = ws.artifactHistory(QStringLiteral("SYS-REQ-001"));
        QCOMPARE(hist.size(), 3);
        QCOMPARE(hist[1].revision, 2);
        QCOMPARE(hist[2].revision, 3);
        QCOMPARE(hist[2].previousHash, hist[1].contentHash);

        // Suspect link check & diff folding
        const auto allLinksList = ws.allLinks();
        QVERIFY(allLinksList.size() >= 1);
        const auto ptLinks = ws.allLinks(QStringLiteral("subprojects/powertrain"));
        QCOMPARE(ptLinks.size(), 1);
        const auto& lnk = ptLinks.first();
        QCOMPARE(lnk.sourceId, QStringLiteral("PT-TC-001"));
        QCOMPARE(lnk.targetId, QStringLiteral("SYS-REQ-001"));
        QVERIFY(lnk.suspect);
        QCOMPARE(lnk.sourceStatus, QStringLiteral("ReadyForReview"));
        QCOMPARE(lnk.targetStatus, QStringLiteral("Approved"));
        QCOMPARE(lnk.sourceVersion, QStringLiteral("1.2"));
        QVERIFY(lnk.suspectClearedAt.isEmpty());
        QVERIFY(lnk.suspectClearedBy.isEmpty());

        // Filtered allLinks(projectPrefix)
        QCOMPARE(ws.allLinks(QStringLiteral("subprojects/nonexistent")).size(), 0);

        // allArtifacts (subproject has PT-TC-001 + default welcome wiki page, and excludes root SYS-REQ-001)
        const auto allArts = ws.allArtifacts();
        const auto ptArts = ws.allArtifacts(QStringLiteral("subprojects/powertrain"));
        QVERIFY(allArts.size() > ptArts.size());
        QVERIFY(ptArts.size() >= 1);
        bool hasPtTc = false;
        bool hasRootReq = false;
        for (const auto& a : ptArts) {
            if (a.id == QStringLiteral("PT-TC-001")) hasPtTc = true;
            if (a.id == QStringLiteral("SYS-REQ-001")) hasRootReq = true;
        }
        QVERIFY(hasPtTc);
        QVERIFY(!hasRootReq);

        // Suspect diff must fold rev 2 + rev 3 and omit reverted Priority
        const auto diff = ws.suspectLinkDiff(lnk.targetId, lnk.recordedHash, lnk.recordedVersion);
        QVERIFY(diff.exactBaselineFound);
        QCOMPARE(diff.targetId, QStringLiteral("SYS-REQ-001"));
        QCOMPARE(diff.recordedVersion, QStringLiteral("1.0"));
        QCOMPARE(diff.currentVersion, QStringLiteral("1.2"));
        QCOMPARE(diff.revisionsSinceLink.size(), 2);

        // Verify folded netChanges: Version (1.0->1.2), Statement (600V->550V), Rationale (""->margin); Priority omitted!
        QMap<QString, FieldChange> netByField;
        for (const auto& ch : diff.netChanges) {
            netByField.insert(ch.field, ch);
        }
        QVERIFY(!netByField.contains(QStringLiteral("Priority")));
        QVERIFY(netByField.contains(QStringLiteral("Statement")));
        QCOMPARE(netByField[QStringLiteral("Statement")].oldValue, QStringLiteral("Voltage <= 600V"));
        QCOMPARE(netByField[QStringLiteral("Statement")].newValue, QStringLiteral("Voltage <= 550V"));
        QVERIFY(netByField.contains(QStringLiteral("Rationale")));
        QCOMPARE(netByField[QStringLiteral("Rationale")].oldValue, QString());
        QCOMPARE(netByField[QStringLiteral("Rationale")].newValue, QStringLiteral("Added 50V insulation safety margin"));
        QVERIFY(netByField.contains(QStringLiteral("Version")));
        QCOMPARE(netByField[QStringLiteral("Version")].oldValue, QStringLiteral("1.0"));
        QCOMPARE(netByField[QStringLiteral("Version")].newValue, QStringLiteral("1.2"));

        // Unknown baseline hash -> exactBaselineFound == false, still populates currentVersion/currentHash & history
        const auto missingDiff = ws.suspectLinkDiff(QStringLiteral("SYS-REQ-001"),
                                                    QStringLiteral("nonexistent-hash"),
                                                    QStringLiteral("0.1"));
        QVERIFY(!missingDiff.exactBaselineFound);
        QCOMPARE(missingDiff.currentVersion, QStringLiteral("1.2"));
        QVERIFY(!missingDiff.currentHash.isEmpty());
        QCOMPARE(missingDiff.revisionsSinceLink.size(), 3);

        // Clear suspect link -> verify suspectClearedAt / suspectClearedBy in IndexedLinkRecord
        QVERIFY(ws.clearSuspectLink(QStringLiteral("PT-TC-001"),
                                    QStringLiteral("SYS-REQ-001"),
                                    QStringLiteral("verifies"),
                                    QStringLiteral("Carlos")));
        const auto clearedLinks = ws.allLinks(QStringLiteral("subprojects/powertrain"));
        QCOMPARE(clearedLinks.size(), 1);
        QVERIFY(!clearedLinks.first().suspect);
        QVERIFY(!clearedLinks.first().suspectClearedAt.isEmpty());
        QCOMPARE(clearedLinks.first().suspectClearedBy, QStringLiteral("Carlos"));

        // Pre-existing artifact without history -> baseline seeding on first tracked edit
        WorkItem legacy;
        legacy.id = QStringLiteral("SYS-WI-LEGACY");
        legacy.summary = QStringLiteral("Legacy Task");
        legacy.status = QStringLiteral("New");
        legacy.version = QStringLiteral("1.0");
        legacy.createdAt = QStringLiteral("2025-12-01T00:00:00Z");
        legacy.updatedAt = QStringLiteral("2025-12-02T00:00:00Z");
        QVERIFY(ws.repo().saveWorkItem(QString(), legacy));
        QVERIFY(ws.reloadFromDisk(&err));
        QVERIFY(ws.artifactHistory(QStringLiteral("SYS-WI-LEGACY")).isEmpty());

        legacy.status = QStringLiteral("InProgress");
        QVERIFY(ws.saveWorkItem(QString(), legacy));
        const auto legacyHist = ws.artifactHistory(QStringLiteral("SYS-WI-LEGACY"));
        QCOMPARE(legacyHist.size(), 2);
        QCOMPARE(legacyHist[0].revision, 1);
        QCOMPARE(legacyHist[0].changeSummary, QStringLiteral("Baseline before tracked edit"));
        QCOMPARE(legacyHist[1].revision, 2);
        QCOMPARE(legacyHist[1].changes.size(), 1);
        QCOMPARE(legacyHist[1].changes[0].field, QStringLiteral("Status"));
        QCOMPARE(legacyHist[1].changes[0].oldValue, QStringLiteral("New"));
        QCOMPARE(legacyHist[1].changes[0].newValue, QStringLiteral("InProgress"));

        // WikiPage history with sanitized filename (WIKI:arch/overview.md -> WIKI_arch_overview.md.yaml)
        WikiPage wp;
        wp.relativePath = QStringLiteral("arch/overview.md");
        wp.content = QStringLiteral("# System Overview\nInitial draft");
        QVERIFY(ws.saveWikiPage(QString(), wp));
        QVERIFY(QFileInfo::exists(tmp.filePath(QStringLiteral("history/WIKI_arch_overview.md.yaml"))));

        wp.content = QStringLiteral("# System Overview\nRevised draft");
        QVERIFY(ws.saveWikiPage(QString(), wp));
        const auto wikiHist = ws.artifactHistory(QStringLiteral("WIKI:arch/overview.md"));
        QCOMPARE(wikiHist.size(), 2);
        QCOMPARE(wikiHist[1].changes.size(), 1);
        QCOMPARE(wikiHist[1].changes[0].field, QStringLiteral("Content"));
    }

    void typeSpecificFieldDiffs() {
        WorkItem cr1;
        cr1.id = QStringLiteral("SYS-CR-001");
        cr1.workItemType = QStringLiteral("ChangeRequest");
        cr1.summary = QStringLiteral("Change busbar");
        cr1.ccbDecision = QStringLiteral("Pending Review");
        cr1.costImpact = QStringLiteral("+$50");

        WorkItem cr2 = cr1;
        cr2.ccbDecision = QStringLiteral("Approved");
        cr2.costImpact = QStringLiteral("+$28");
        const auto crDiff = YamlSerializer::diffWorkItem(cr1, cr2);
        QCOMPARE(crDiff.size(), 2);
        QCOMPARE(crDiff[0].field, QStringLiteral("Cost Impact"));
        QCOMPARE(crDiff[1].field, QStringLiteral("CCB Disposition"));

        Requirement r1;
        r1.id = QStringLiteral("SYS-REQ-002");
        r1.reqType = QStringLiteral("Safety");
        r1.typeFields.insert(QStringLiteral("ftti"), QStringLiteral("200 ms"));
        Requirement r2 = r1;
        r2.typeFields.insert(QStringLiteral("ftti"), QStringLiteral("100 ms"));
        const auto rDiff = YamlSerializer::diffRequirement(r1, r2);
        QCOMPARE(rDiff.size(), 1);
        QVERIFY(rDiff[0].field.contains(QStringLiteral("FTTI")));

        FmeaItem f1;
        f1.id = QStringLiteral("SYS-FM-002");
        f1.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Man (Operator)"));
        FmeaItem f2 = f1;
        f2.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Machine"));
        const auto fDiff = YamlSerializer::diffFmeaItem(f1, f2);
        QCOMPARE(fDiff.size(), 1);
        QVERIFY(fDiff[0].field.contains(QStringLiteral("4M")));

        TestCase tc1;
        tc1.id = QStringLiteral("SYS-TC-002");
        tc1.executionType = QStringLiteral("Automated");
        tc1.typeFields.insert(QStringLiteral("script_path"), QStringLiteral("tests/v1.py"));
        TestCase tc2 = tc1;
        tc2.typeFields.insert(QStringLiteral("script_path"), QStringLiteral("tests/v2.py"));
        const auto tcDiff = YamlSerializer::diffTestCase(tc1, tc2);
        QCOMPARE(tcDiff.size(), 1);
        QVERIFY(tcDiff[0].field.contains(QStringLiteral("Script")));
    }
};

QTEST_MAIN(TestHistoryAndSuspectDiff)
#include "test_history_and_suspect_diff.moc"
