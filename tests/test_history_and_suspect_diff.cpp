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

        // 4. FmeaItem diff (includes RPN, Risk Status, Residual Risk Notes)
        FmeaItem f1;
        f1.id = QStringLiteral("SYS-FMEA-001");
        f1.itemComponent = QStringLiteral("Contactor");
        f1.failureMode = QStringLiteral("Welded closed");
        f1.severity = 9;
        f1.occurrence = 3;
        f1.detection = 5;
        f1.riskStatus = QStringLiteral("Open");

        FmeaItem f2 = f1;
        f2.occurrence = 2;
        f2.riskStatus = QStringLiteral("Mitigating");
        f2.residualRiskNotes = QStringLiteral("Pre-charge monitoring action assigned");
        const auto fDiff = YamlSerializer::diffFmeaItem(f1, f2);
        // Occurrence (3->2), RPN (135->90), Risk Status (Open->Mitigating), Residual Risk Notes
        QCOMPARE(fDiff.size(), 4);
        QMap<QString, FieldChange> fDiffByField;
        for (const auto& ch : fDiff) fDiffByField.insert(ch.field, ch);
        QVERIFY(fDiffByField.contains(QStringLiteral("Occurrence")));
        QVERIFY(fDiffByField.contains(QStringLiteral("RPN")));
        QVERIFY(fDiffByField.contains(QStringLiteral("Risk Status")));
        QCOMPARE(fDiffByField[QStringLiteral("Risk Status")].oldValue, QStringLiteral("Open"));
        QCOMPARE(fDiffByField[QStringLiteral("Risk Status")].newValue, QStringLiteral("Mitigating"));
        QVERIFY(fDiffByField.contains(QStringLiteral("Residual Risk Notes")));
        QCOMPARE(fDiffByField[QStringLiteral("Residual Risk Notes")].newValue,
                 QStringLiteral("Pre-charge monitoring action assigned"));

        // 5. FmeaMitigation diff (ignores createdAt, updatedAt, links, attachments)
        FmeaMitigation m1;
        m1.id = QStringLiteral("SYS-MIT-001");
        m1.version = QStringLiteral("1.0");
        m1.title = QStringLiteral("Add pre-charge voltage comparator");
        m1.mitigationType = QStringLiteral("Detection");
        m1.controlStrategy = QStringLiteral("ProtectiveMeasure");
        m1.recommendedAction = QStringLiteral("Check bus voltage before closing AIR+");
        m1.owner = QStringLiteral("Alice");
        m1.targetDate = QStringLiteral("2026-07-01");
        m1.status = QStringLiteral("Open");
        m1.tags = {QStringLiteral("hv")};

        FmeaMitigation m2 = m1;
        m2.createdAt = QStringLiteral("2026-01-01T00:00:00Z");
        m2.updatedAt = QStringLiteral("2026-01-02T00:00:00Z");
        m2.links.append(ArtifactLink{QStringLiteral("SYS-FMEA-001"), QStringLiteral("mitigates"), {}, {}, {}, {}});
        m2.attachments.append(AttachmentRef{QStringLiteral("ATT-1"), QStringLiteral("sch.pdf"), {}, {}, {}, 0, {}, {}});
        QVERIFY(YamlSerializer::diffFmeaMitigation(m1, m2).isEmpty());

        m2.version = QStringLiteral("1.1");
        m2.title = QStringLiteral("Add isolated pre-charge voltage comparator");
        m2.mitigationType = QStringLiteral("Prevention");
        m2.controlStrategy = QStringLiteral("InherentlySafeDesign");
        m2.recommendedAction = QStringLiteral("Block AIR+ closure if pre-charge delta > 5V");
        m2.owner = QStringLiteral("Bob");
        m2.targetDate = QStringLiteral("2026-07-15");
        m2.status = QStringLiteral("Verified");
        m2.actionsTaken = QStringLiteral("Added ISO224 comparator on BMS Rev C");
        m2.completionDate = QStringLiteral("2026-07-10");
        m2.verificationNotes = QStringLiteral("Verified in HIL bench run #42");
        m2.tags.append(QStringLiteral("safety"));
        m2.comments.append({QStringLiteral("Carol"), QStringLiteral("2026-07-11T09:00:00Z"), QStringLiteral("Approved")});
        const auto mDiff = YamlSerializer::diffFmeaMitigation(m1, m2);
        QCOMPARE(mDiff.size(), 13);
        QMap<QString, FieldChange> mDiffByField;
        for (const auto& ch : mDiff) mDiffByField.insert(ch.field, ch);
        QCOMPARE(mDiffByField[QStringLiteral("Status")].oldValue, QStringLiteral("Open"));
        QCOMPARE(mDiffByField[QStringLiteral("Status")].newValue, QStringLiteral("Verified"));
        QCOMPARE(mDiffByField[QStringLiteral("Completion Date")].newValue, QStringLiteral("2026-07-10"));
        QCOMPARE(mDiffByField[QStringLiteral("Verification Notes")].newValue, QStringLiteral("Verified in HIL bench run #42"));

        // 6. WikiPage diff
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
        f1.fmeaType = QStringLiteral("PFMEA");
        f1.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Man (Operator)"));
        FmeaItem f2 = f1;
        f2.fmeaType = QStringLiteral("SWFMEA");
        f2.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Machine"));
        f2.typeFields.insert(QStringLiteral("integrity_level"), QStringLiteral("ASIL-D"));
        const auto fDiff = YamlSerializer::diffFmeaItem(f1, f2);
        QCOMPARE(fDiff.size(), 3);
        QMap<QString, FieldChange> fmTypeDiffByField;
        for (const auto& ch : fDiff) fmTypeDiffByField.insert(ch.field, ch);
        QVERIFY(fmTypeDiffByField.contains(QStringLiteral("FMEA Type")));
        QCOMPARE(fmTypeDiffByField[QStringLiteral("FMEA Type")].oldValue, QStringLiteral("PFMEA"));
        QCOMPARE(fmTypeDiffByField[QStringLiteral("FMEA Type")].newValue, QStringLiteral("SWFMEA"));
        QVERIFY(fmTypeDiffByField.contains(QStringLiteral("4M Cause Category")));
        QVERIFY(fmTypeDiffByField.contains(QStringLiteral("Safety Integrity Level")));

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

    void fmeaMitigationHistoryAndSuspectLinkDiff() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("MitHist"), QStringLiteral("MH"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false));

        FmeaMitigation mit;
        mit.id = QStringLiteral("MH-MIT-001");
        mit.version = QStringLiteral("1.0");
        mit.title = QStringLiteral("Dual-Channel Watchdog");
        mit.recommendedAction = QStringLiteral("Reset MCU if heartbeat exceeds 50 ms");
        mit.owner = QStringLiteral("Alice");
        mit.status = QStringLiteral("Open");
        QVERIFY(ws.saveFmeaMitigation(QString(), mit));

        TestCase tc;
        tc.id = QStringLiteral("MH-TC-001");
        tc.title = QStringLiteral("Verify Watchdog Reset");
        QVERIFY(ws.saveTestCase(QString(), tc));
        QVERIFY(ws.addLink(tc.id, mit.id, QStringLiteral("verifies")));

        // Edit 1 & Edit 2 on FmeaMitigation
        mit.version = QStringLiteral("1.1");
        mit.status = QStringLiteral("InProgress");
        mit.recommendedAction = QStringLiteral("Reset MCU if heartbeat exceeds 25 ms");
        QVERIFY(ws.saveFmeaMitigation(QString(), mit));

        mit.version = QStringLiteral("1.2");
        mit.status = QStringLiteral("Verified");
        mit.completionDate = QStringLiteral("2026-08-01");
        mit.verificationNotes = QStringLiteral("Verified on HIL rig");
        QVERIFY(ws.saveFmeaMitigation(QString(), mit));

        const auto hist = ws.artifactHistory(mit.id);
        QCOMPARE(hist.size(), 3);
        QCOMPARE(hist[0].changeSummary, QStringLiteral("Initial version"));
        QCOMPARE(hist[1].revision, 2);
        QCOMPARE(hist[2].revision, 3);

        const auto incoming = ws.index().incomingLinks(mit.id);
        QCOMPARE(incoming.size(), 1);
        QCOMPARE(incoming.first().sourceId, tc.id);
        QVERIFY(incoming.first().suspect);

        const auto sDiff = ws.suspectLinkDiff(incoming.first().targetId,
                                              incoming.first().recordedHash,
                                              incoming.first().recordedVersion);
        QVERIFY(sDiff.exactBaselineFound);
        QCOMPARE(sDiff.revisionsSinceLink.size(), 2);
        QMap<QString, FieldChange> netByField;
        for (const auto& ch : sDiff.netChanges) netByField.insert(ch.field, ch);
        QCOMPARE(netByField[QStringLiteral("Status")].oldValue, QStringLiteral("Open"));
        QCOMPARE(netByField[QStringLiteral("Status")].newValue, QStringLiteral("Verified"));
        QCOMPARE(netByField[QStringLiteral("Recommended Action")].newValue,
                 QStringLiteral("Reset MCU if heartbeat exceeds 25 ms"));
        QCOMPARE(netByField[QStringLiteral("Completion Date")].newValue, QStringLiteral("2026-08-01"));
        QCOMPARE(netByField[QStringLiteral("Verification Notes")].newValue, QStringLiteral("Verified on HIL rig"));
    }

    void block1And2DiffsAndTestBuildHistory() {
        // 1. diffRequirement: specLevel + Security typeFields
        Requirement r1;
        r1.id = QStringLiteral("SYS-REQ-050");
        r1.specLevel = QStringLiteral("SyRS");
        r1.reqType = QStringLiteral("Security");
        r1.safetyLevel = QStringLiteral("DAL-B");
        r1.typeFields.insert(QStringLiteral("threat_scenario"), QStringLiteral("Replay attack on CAN"));
        r1.typeFields.insert(QStringLiteral("cal_level"), QStringLiteral("CAL-2"));
        r1.typeFields.insert(QStringLiteral("security_control"), QStringLiteral("Rolling counter"));

        Requirement r2 = r1;
        r2.specLevel = QStringLiteral("SRS");
        r2.safetyLevel = QStringLiteral("DAL-A");
        r2.typeFields.insert(QStringLiteral("cal_level"), QStringLiteral("CAL-4"));
        r2.typeFields.insert(QStringLiteral("security_control"), QStringLiteral("SecOC AES-CMAC"));

        const auto reqDiff = YamlSerializer::diffRequirement(r1, r2);
        QMap<QString, FieldChange> reqByField;
        for (const auto& ch : reqDiff) reqByField.insert(ch.field, ch);
        QVERIFY(reqByField.contains(QStringLiteral("Spec Level")));
        QCOMPARE(reqByField[QStringLiteral("Spec Level")].oldValue, QStringLiteral("SyRS"));
        QCOMPARE(reqByField[QStringLiteral("Spec Level")].newValue, QStringLiteral("SRS"));
        QVERIFY(reqByField.contains(QStringLiteral("Safety Level")));
        QCOMPARE(reqByField[QStringLiteral("Safety Level")].newValue, QStringLiteral("DAL-A"));
        bool foundCal = false, foundCtrl = false;
        for (const auto& ch : reqDiff) {
            if (ch.field.contains(QStringLiteral("CAL"))) foundCal = true;
            if (ch.field.contains(QStringLiteral("Security Control"))) foundCtrl = true;
        }
        QVERIFY(foundCal);
        QVERIFY(foundCtrl);

        // 2. diffWorkItem: changeOrderKind (ECR -> ECO -> ECN)
        WorkItem cr1;
        cr1.id = QStringLiteral("SYS-CR-050");
        cr1.workItemType = QStringLiteral("ChangeRequest");
        cr1.changeOrderKind = QStringLiteral("ECR");
        WorkItem cr2 = cr1;
        cr2.changeOrderKind = QStringLiteral("ECO");
        const auto crDiff = YamlSerializer::diffWorkItem(cr1, cr2);
        QCOMPARE(crDiff.size(), 1);
        QCOMPARE(crDiff[0].field, QStringLiteral("Change Stage"));
        QCOMPARE(crDiff[0].oldValue, QStringLiteral("ECR"));
        QCOMPARE(crDiff[0].newValue, QStringLiteral("ECO"));

        // 3. diffTestCase: SIL & MIL typeFields
        TestCase tc1;
        tc1.id = QStringLiteral("SYS-TC-050");
        tc1.executionType = QStringLiteral("SIL");
        tc1.typeFields.insert(QStringLiteral("sil_binary"), QStringLiteral("vcu_v1.elf"));
        TestCase tc2 = tc1;
        tc2.executionType = QStringLiteral("MIL");
        tc2.typeFields.clear();
        tc2.typeFields.insert(QStringLiteral("model_ref"), QStringLiteral("plant_v2.slx"));
        const auto tcDiff = YamlSerializer::diffTestCase(tc1, tc2);
        QVERIFY(tcDiff.size() >= 2);

        // 4. diffTestBuild + WorkspaceService history & suspectLinkDiff
        TestBuild tb1;
        tb1.id = QStringLiteral("TBH-BLD-001");
        tb1.name = QStringLiteral("Proto Rev A");
        tb1.status = QStringLiteral("Planned");
        tb1.hardwareRev = QStringLiteral("HW-A1");
        tb1.firmwareRev = QStringLiteral("FW-1.0");
        tb1.releaseDate = QStringLiteral("2026-06-01");
        tb1.notes = QStringLiteral("Initial cut");
        tb1.tags = {QStringLiteral("evt")};

        TestBuild tb2 = tb1;
        tb2.name = QStringLiteral("Proto Rev A2");
        tb2.status = QStringLiteral("Active");
        tb2.hardwareRev = QStringLiteral("HW-A2");
        tb2.firmwareRev = QStringLiteral("FW-1.1");
        tb2.releaseDate = QStringLiteral("2026-06-15");
        tb2.notes = QStringLiteral("Fixed gate resistor");
        tb2.tags = {QStringLiteral("evt"), QStringLiteral("hil")};

        const auto tbDiff = YamlSerializer::diffTestBuild(tb1, tb2);
        QCOMPARE(tbDiff.size(), 7);
        QMap<QString, FieldChange> tbByField;
        for (const auto& ch : tbDiff) tbByField.insert(ch.field, ch);
        QCOMPARE(tbByField[QStringLiteral("Name")].newValue, QStringLiteral("Proto Rev A2"));
        QCOMPARE(tbByField[QStringLiteral("Status")].newValue, QStringLiteral("Active"));
        QCOMPARE(tbByField[QStringLiteral("Hardware Rev")].newValue, QStringLiteral("HW-A2"));
        QCOMPARE(tbByField[QStringLiteral("Firmware Rev")].newValue, QStringLiteral("FW-1.1"));
        QCOMPARE(tbByField[QStringLiteral("Release Date")].newValue, QStringLiteral("2026-06-15"));
        QCOMPARE(tbByField[QStringLiteral("Notes")].newValue, QStringLiteral("Fixed gate resistor"));
        QVERIFY(tbByField.contains(QStringLiteral("Tags")));

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("BuildHist"), QStringLiteral("TBH"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false));

        QVERIFY(ws.saveTestBuild(QString(), tb1));
        WorkItem cr;
        cr.id = QStringLiteral("TBH-CR-001");
        cr.workItemType = QStringLiteral("ChangeRequest");
        cr.summary = QStringLiteral("Gate resistor ECO");
        QVERIFY(ws.saveWorkItem(QString(), cr));
        QVERIFY(ws.addLink(cr.id, tb1.id, QStringLiteral("affects")));

        // Edit TestBuild twice -> verify history & suspectLinkDiff
        tb1.status = QStringLiteral("Active");
        tb1.firmwareRev = QStringLiteral("FW-1.1");
        QVERIFY(ws.saveTestBuild(QString(), tb1));

        tb1.status = QStringLiteral("Frozen");
        tb1.notes = QStringLiteral("Frozen for qualification");
        QVERIFY(ws.saveTestBuild(QString(), tb1));

        const auto hist = ws.artifactHistory(tb1.id);
        QCOMPARE(hist.size(), 3);
        const auto incoming = ws.index().incomingLinks(tb1.id);
        QCOMPARE(incoming.size(), 1);
        QVERIFY(incoming.first().suspect);

        const auto sDiff = ws.suspectLinkDiff(incoming.first().targetId,
                                              incoming.first().recordedHash,
                                              incoming.first().recordedVersion);
        QVERIFY(sDiff.exactBaselineFound);
        QCOMPARE(sDiff.revisionsSinceLink.size(), 2);
        QMap<QString, FieldChange> netByField;
        for (const auto& ch : sDiff.netChanges) netByField.insert(ch.field, ch);
        QCOMPARE(netByField[QStringLiteral("Status")].oldValue, QStringLiteral("Planned"));
        QCOMPARE(netByField[QStringLiteral("Status")].newValue, QStringLiteral("Frozen"));
        QCOMPARE(netByField[QStringLiteral("Firmware Rev")].newValue, QStringLiteral("FW-1.1"));
        QCOMPARE(netByField[QStringLiteral("Notes")].newValue, QStringLiteral("Frozen for qualification"));
    }
};

QTEST_MAIN(TestHistoryAndSuspectDiff)
#include "test_history_and_suspect_diff.moc"
