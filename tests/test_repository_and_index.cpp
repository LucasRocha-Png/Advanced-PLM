#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "core/service/WorkspaceService.h"
#include "core/storage/YamlSerializer.h"

using namespace plm;

class TestRepositoryAndIndex : public QObject {
    Q_OBJECT
private slots:
    void versionMacroUnified() {
        QCOMPARE(QStringLiteral(PLM_APP_VERSION), QStringLiteral("1.0.0"));
    }

    void workspaceSubprojectsSuspectLinksAndAttachments() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("FSAE 2026"), QStringLiteral("SYS"), QStringLiteral("fsae"));
        QString err;
        QVERIFY2(ws.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("fsae"), &err), qPrintable(err));

        // .gitignore must ignore .plm-cache/
        const auto gi = RepositoryManager::readTextFile(tmp.filePath(QStringLiteral(".gitignore")));
        QVERIFY(gi.has_value());
        QVERIFY(gi->contains(QStringLiteral(".plm-cache/")));

        // Create subproject electronics
        ProjectConfig subCfg;
        subCfg.name = QStringLiteral("Electronics");
        subCfg.prefix = QStringLiteral("EL");
        subCfg.inherits = true;
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("electronics"), subCfg, &err));

        // Create Requirement in root
        Requirement req;
        req.id = QStringLiteral("SYS-REQ-001");
        req.title = QStringLiteral("Tensão máxima TS <= 600V");
        req.version = QStringLiteral("1.0");
        req.status = QStringLiteral("Approved");
        req.statement = QStringLiteral("A tensão do Tractive System não deve exceder 600V DC.");
        QVERIFY(ws.saveRequirement(QString(), req));

        // Create TestCase in subproject and link -> SYS-REQ-001
        TestCase tc;
        tc.id = QStringLiteral("EL-TC-001");
        tc.title = QStringLiteral("Medir tensão de barramento HV");
        tc.status = QStringLiteral("Approved");
        QVERIFY(ws.saveTestCase(QStringLiteral("subprojects/electronics"), tc));

        QVERIFY(ws.addLink(QStringLiteral("EL-TC-001"), QStringLiteral("SYS-REQ-001"), QStringLiteral("verifies")));
        QVERIFY(ws.index().hasTestCoverage(QStringLiteral("SYS-REQ-001")));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);

        // Edit Requirement statement WITHOUT bumping version -> semantic hash triggers Suspect Link!
        req.statement = QStringLiteral("A tensão do Tractive System não deve exceder 580V DC.");
        QVERIFY(ws.saveRequirement(QString(), req));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 1);
        const auto incoming = ws.index().incomingLinks(QStringLiteral("SYS-REQ-001"));
        QCOMPARE(incoming.size(), 1);
        QVERIFY(incoming.first().suspect);

        // Clear suspect link
        QVERIFY(ws.clearSuspectLink(QStringLiteral("EL-TC-001"), QStringLiteral("SYS-REQ-001"), QStringLiteral("verifies"), QStringLiteral("Carlos")));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);

        // Attachments: managed copy + relative reference
        const QString dummyFile = tmp.filePath(QStringLiteral("datasheet.txt"));
        QVERIFY(RepositoryManager::writeTextFileAtomic(dummyFile, QStringLiteral("Datasheet content")));
        QVERIFY(ws.attachFileToArtifact(QStringLiteral("SYS-REQ-001"), dummyFile, true, QStringLiteral("Cópia gerenciada")));
        QVERIFY(ws.attachFileToArtifact(QStringLiteral("SYS-REQ-001"), dummyFile, false, QStringLiteral("Referência relativa")));
        const auto atts = ws.attachmentsForArtifact(QStringLiteral("SYS-REQ-001"));
        QCOMPARE(atts.size(), 2);
        QCOMPARE(atts[0].mode, QStringLiteral("managed"));
        QVERIFY(!atts[0].sha256.isEmpty());
        QCOMPARE(atts[1].mode, QStringLiteral("reference"));
        QCOMPARE(atts[1].path, QStringLiteral("datasheet.txt"));
    }

    void verifiedByAndVerifiesCoverage() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Coverage"), QStringLiteral("COV"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg, false));

        Requirement r1;
        r1.id = QStringLiteral("COV-REQ-001");
        r1.title = QStringLiteral("Covered via verifies");
        r1.status = QStringLiteral("Approved");
        QVERIFY(ws.saveRequirement(QString(), r1));

        Requirement r2;
        r2.id = QStringLiteral("COV-REQ-002");
        r2.title = QStringLiteral("Covered via verified_by");
        r2.status = QStringLiteral("Approved");
        QVERIFY(ws.saveRequirement(QString(), r2));

        Requirement r3;
        r3.id = QStringLiteral("COV-REQ-003");
        r3.title = QStringLiteral("Uncovered requirement");
        r3.status = QStringLiteral("Approved");
        QVERIFY(ws.saveRequirement(QString(), r3));

        Requirement rObs;
        rObs.id = QStringLiteral("COV-REQ-004");
        rObs.title = QStringLiteral("Obsolete requirement");
        rObs.status = QStringLiteral("Obsolete");
        QVERIFY(ws.saveRequirement(QString(), rObs));

        TestCase tc1;
        tc1.id = QStringLiteral("COV-TC-001");
        tc1.title = QStringLiteral("Test 1");
        QVERIFY(ws.saveTestCase(QString(), tc1));

        TestCase tc2;
        tc2.id = QStringLiteral("COV-TC-002");
        tc2.title = QStringLiteral("Test 2");
        QVERIFY(ws.saveTestCase(QString(), tc2));

        // Direction 1: TestCase --verifies--> Requirement
        QVERIFY(ws.addLink(QStringLiteral("COV-TC-001"), QStringLiteral("COV-REQ-001"), QStringLiteral("verifies")));
        // Direction 2: Requirement --verified_by--> TestCase
        QVERIFY(ws.addLink(QStringLiteral("COV-REQ-002"), QStringLiteral("COV-TC-002"), QStringLiteral("verified_by")));

        QVERIFY(ws.index().hasTestCoverage(QStringLiteral("COV-REQ-001")));
        QVERIFY(ws.index().hasTestCoverage(QStringLiteral("COV-REQ-002")));
        QVERIFY(!ws.index().hasTestCoverage(QStringLiteral("COV-REQ-003")));
        QCOMPARE(ws.index().requirementTestCoveragePercent(QString()), 66); // 2 of 3 non-obsolete
    }

    void incrementalIndexUpsertRemoveBaselinesFmeaAndRecentActivity() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Inc"), QStringLiteral("INC"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg, false));

        // Save Baseline incrementally and verify indexed
        Baseline bl;
        bl.id = QStringLiteral("INC-BL-001");
        bl.name = QStringLiteral("PDR Baseline");
        bl.phaseId = QStringLiteral("phase-b");
        bl.createdAt = QStringLiteral("2026-06-01T10:00:00Z");
        QVERIFY(ws.saveBaseline(QString(), bl));
        const auto blIdx = ws.index().findArtifact(QStringLiteral("INC-BL-001"));
        QVERIFY(blIdx.has_value());
        QCOMPARE(blIdx->type, ArtifactType::Baseline);
        QCOMPARE(blIdx->title, QStringLiteral("PDR Baseline"));

        // Save WikiPage with unnormalized relativePath -> must normalize on disk and index
        WikiPage wp;
        wp.relativePath = QStringLiteral("guides/../architecture.md");
        wp.content = QStringLiteral("# System Architecture\n\nLinks to [[INC-BL-001]].\n");
        QVERIFY(ws.saveWikiPage(QString(), wp));
        QVERIFY(QFileInfo::exists(tmp.filePath(QStringLiteral("wiki/architecture.md"))));
        const auto wpIdx = ws.index().findArtifact(QStringLiteral("WIKI:architecture.md"));
        QVERIFY(wpIdx.has_value());
        QCOMPARE(wpIdx->title, QStringLiteral("System Architecture"));

        // FMEA high-risk count via incremental upsert matches isHighRiskOpen()
        FmeaItem fm;
        fm.id = QStringLiteral("INC-FM-001");
        fm.itemComponent = QStringLiteral("Inverter");
        fm.failureMode = QStringLiteral("IGBT short");
        fm.severity = 10;
        fm.occurrence = 6;
        fm.detection = 5;
        fm.riskStatus = QStringLiteral("Open");
        fm.residualRiskNotes = QStringLiteral("Pending desat detection mitigation"); // still open high risk!
        QVERIFY(ws.saveFmeaItem(QString(), fm));
        QCOMPARE(ws.index().countUnmitigatedHighApFmea(QString()), 1);

        // Post-evaluation reduces AP to Medium -> count drops to 0 incrementally
        fm.postSeverity = 9;
        fm.postOccurrence = 4;
        fm.postDetection = 1; // Medium
        QVERIFY(ws.saveFmeaItem(QString(), fm));
        QCOMPARE(ws.index().countUnmitigatedHighApFmea(QString()), 0);

        // Suspect link lifecycle via incremental upsert & delete
        Requirement req;
        req.id = QStringLiteral("INC-REQ-001");
        req.title = QStringLiteral("Bus Voltage");
        req.version = QStringLiteral("1.0");
        req.statement = QStringLiteral("400V nominal");
        QVERIFY(ws.saveRequirement(QString(), req));

        TestCase tc;
        tc.id = QStringLiteral("INC-TC-001");
        tc.title = QStringLiteral("Verify Bus Voltage");
        QVERIFY(ws.saveTestCase(QString(), tc));
        QVERIFY(ws.addLink(QStringLiteral("INC-TC-001"), QStringLiteral("INC-REQ-001"), QStringLiteral("verifies")));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);

        // Mutate requirement incrementally -> incoming link becomes suspect immediately
        req.statement = QStringLiteral("450V nominal");
        QVERIFY(ws.saveRequirement(QString(), req));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 1);
        QCOMPARE(ws.index().allSuspectLinks().size(), 1);

        // Deleting requirement removes artifact and clears suspect count (link becomes broken, not suspect)
        QVERIFY(ws.deleteRequirement(QString(), QStringLiteral("INC-REQ-001")));
        QVERIFY(!ws.index().findArtifact(QStringLiteral("INC-REQ-001")).has_value());
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);

        // Verify recentActivity ordering (updated_at DESC)
        QTest::qWait(1100); // Ensure distinct ISO-8601 second timestamp
        WorkItem latest;
        latest.id = QStringLiteral("INC-TASK-001");
        latest.summary = QStringLiteral("Most Recent Task");
        QVERIFY(ws.saveWorkItem(QString(), latest));

        const auto recent = ws.index().recentActivity(10);
        QVERIFY(!recent.isEmpty());
        QCOMPARE(recent.first().id, QStringLiteral("INC-TASK-001"));
        QVERIFY(!recent.first().updatedAt.isEmpty());
        for (int i = 1; i < recent.size(); ++i) {
            QVERIFY(recent[i - 1].updatedAt >= recent[i].updatedAt);
        }

        // Delete Baseline and WikiPage incrementally
        QVERIFY(ws.deleteBaseline(QString(), QStringLiteral("INC-BL-001")));
        QVERIFY(!ws.index().findArtifact(QStringLiteral("INC-BL-001")).has_value());
        QVERIFY(ws.deleteWikiPage(QString(), QStringLiteral("architecture.md")));
        QVERIFY(!ws.index().findArtifact(QStringLiteral("WIKI:architecture.md")).has_value());
    }

    void fts5SearchAcrossStepsCommentsAndWiki() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Search"), QStringLiteral("SRC"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg, false));

        WorkItem wi;
        wi.id = QStringLiteral("SRC-TASK-001");
        wi.summary = QStringLiteral("Battery Enclosure");
        wi.comments.append({QStringLiteral("Alice"), QStringLiteral("2026-06-01T12:00:00Z"),
                            QStringLiteral("Investigate intumescent flame barrier material")});
        QVERIFY(ws.saveWorkItem(QString(), wi));

        TestCase tc;
        tc.id = QStringLiteral("SRC-TC-001");
        tc.title = QStringLiteral("HV Isolation Check");
        tc.steps.append({1, QStringLiteral("Connect calibrated megometer probe"), QStringLiteral("500V DC"),
                         QStringLiteral("Resistance exceeds 500 Ohm/V")});
        QVERIFY(ws.saveTestCase(QString(), tc));

        WikiPage wp;
        wp.relativePath = QStringLiteral("thermal.md");
        wp.content = QStringLiteral("# Thermal Design\n\nAluminum coldplate with glycol coolant.\n");
        QVERIFY(ws.saveWikiPage(QString(), wp));

        auto containsId = [](const QList<IndexedArtifactSummary>& list, const QString& id) {
            for (const auto& a : list) {
                if (a.id == id) return true;
            }
            return false;
        };

        // Comment text search
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("intumescent")), QStringLiteral("SRC-TASK-001")));
        // Test step action search
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("megometer")), QStringLiteral("SRC-TC-001")));
        // Wiki content search
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("coldplate")), QStringLiteral("WIKI:thermal.md")));
        // Hyphenated artifact ID search (must not break FTS5 syntax)
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("SRC-TC-001")), QStringLiteral("SRC-TC-001")));
        // Mid-word substring fallback
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("egomet")), QStringLiteral("SRC-TC-001")));

        // Incremental removal clears FTS index too
        QVERIFY(ws.deleteTestCase(QString(), QStringLiteral("SRC-TC-001")));
        QVERIFY(!containsId(ws.index().searchArtifacts(QStringLiteral("megometer")), QStringLiteral("SRC-TC-001")));
    }

    void subprojectIdCollisionPrevention() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Vehicle"), QStringLiteral("SYS"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false));

        ProjectConfig subA;
        subA.name = QStringLiteral("Powertrain");
        subA.prefix = QStringLiteral("SYS"); // Same prefix as root!
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("powertrain"), subA));

        ProjectConfig subB;
        subB.name = QStringLiteral("Inverter");
        subB.prefix = QStringLiteral("SYS"); // Same prefix nested!
        QVERIFY(ws.createSubproject(QStringLiteral("subprojects/powertrain"), QStringLiteral("inverter"), subB));

        Requirement r1;
        r1.id = ws.repo().nextArtifactId(QString(), QStringLiteral("SYS"), QStringLiteral("REQ"), QStringLiteral("requirements/items"));
        QCOMPARE(r1.id, QStringLiteral("SYS-REQ-001"));
        r1.title = QStringLiteral("Root Req");
        QVERIFY(ws.saveRequirement(QString(), r1));

        // Subproject A must NOT collide with root's SYS-REQ-001
        Requirement r2;
        r2.id = ws.repo().nextArtifactId(QStringLiteral("subprojects/powertrain"), QStringLiteral("SYS"), QStringLiteral("REQ"), QStringLiteral("requirements/items"));
        QCOMPARE(r2.id, QStringLiteral("SYS-REQ-002"));
        r2.title = QStringLiteral("Powertrain Req");
        QVERIFY(ws.saveRequirement(QStringLiteral("subprojects/powertrain"), r2));

        // Nested Subproject B via WorkspaceService::nextArtifactId must get SYS-REQ-003
        Requirement r3;
        r3.id = ws.nextArtifactId(QStringLiteral("subprojects/powertrain/subprojects/inverter"), QStringLiteral("SYS"), QStringLiteral("REQ"), QStringLiteral("requirements/items"));
        QCOMPARE(r3.id, QStringLiteral("SYS-REQ-003"));
        r3.title = QStringLiteral("Inverter Req");
        QVERIFY(ws.saveRequirement(QStringLiteral("subprojects/powertrain/subprojects/inverter"), r3));

        // Root next ID must see subproject IDs and return SYS-REQ-004
        QCOMPARE(ws.repo().nextArtifactId(QString(), QStringLiteral("SYS"), QStringLiteral("REQ"), QStringLiteral("requirements/items")),
                 QStringLiteral("SYS-REQ-004"));
    }

    void yamlParseWarningsAndDefaultTemplate() {
        // Default templateName must be "generic"
        const auto parsedCfg = YamlSerializer::projectConfigFromYaml(QStringLiteral("id: p1\nname: Demo\nprefix: DM\n"));
        QVERIFY(parsedCfg.has_value());
        QCOMPARE(parsedCfg->templateName, QStringLiteral("generic"));

        // Direct serializer error capture
        QString parseErr;
        const auto badItem = YamlSerializer::workItemFromYaml(QStringLiteral("id: [unterminated"), &parseErr);
        QVERIFY(!badItem.has_value());
        QVERIFY(!parseErr.isEmpty());

        // WorkspaceService exposes parse warnings collected by RepositoryManager
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Diag"), QStringLiteral("DG"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg, false));
        QVERIFY(ws.parseWarnings().isEmpty());

        const QString corruptPath = tmp.filePath(QStringLiteral("tasks/DG-TASK-CORRUPT.yaml"));
        QVERIFY(RepositoryManager::writeTextFileAtomic(corruptPath, QStringLiteral("id: DG-TASK-CORRUPT\nsummary: [broken yaml\n")));

        QVERIFY(ws.reloadFromDisk());
        const auto warnings = ws.parseWarnings();
        QCOMPARE(warnings.size(), 1);
        QVERIFY(warnings.first().filePath.endsWith(QStringLiteral("DG-TASK-CORRUPT.yaml")));
        QVERIFY(!warnings.first().message.isEmpty());

        // Removing corrupt file and reloading clears warnings
        QVERIFY(QFile::remove(corruptPath));
        QVERIFY(ws.reloadFromDisk());
        QVERIFY(ws.parseWarnings().isEmpty());
    }

    void storageSafetyAndSidecarCleanupOnDelete() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Safe"), QStringLiteral("SF"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg, false));

        // Path traversal IDs must be rejected
        WorkItem badWi;
        badWi.id = QStringLiteral("../escape");
        badWi.summary = QStringLiteral("Malicious");
        QVERIFY(!ws.saveWorkItem(QString(), badWi));
        badWi.id = QStringLiteral("dir/sub");
        QVERIFY(!ws.saveWorkItem(QString(), badWi));
        badWi.id = QStringLiteral("dir\\sub");
        QVERIFY(!ws.saveWorkItem(QString(), badWi));

        WikiPage badWiki;
        badWiki.relativePath = QStringLiteral("../../escape.md");
        badWiki.content = QStringLiteral("# Nope\n");
        QVERIFY(!ws.saveWikiPage(QString(), badWiki));

        // Extensionless attachment must NOT get a trailing dot on duplicate copy
        const QString noExtFile = tmp.filePath(QStringLiteral("README"));
        QVERIFY(RepositoryManager::writeTextFileAtomic(noExtFile, QStringLiteral("No extension file")));

        WorkItem wi;
        wi.id = QStringLiteral("SF-TASK-001");
        wi.summary = QStringLiteral("Cleanup Task");
        QVERIFY(ws.saveWorkItem(QString(), wi));

        const auto att1 = ws.repo().attachManagedFile(QString(), wi.id, noExtFile);
        const auto att2 = ws.repo().attachManagedFile(QString(), wi.id, noExtFile);
        QVERIFY(att1.has_value());
        QVERIFY(att2.has_value());
        QCOMPARE(att1->name, QStringLiteral("README"));
        QCOMPARE(att2->name, QStringLiteral("README_1"));
        QVERIFY(!att2->name.endsWith(QLatin1Char('.')));

        // Verify attachments dir and history file exist before delete, and are cleaned up on delete
        const QString wiAttDir = tmp.filePath(QStringLiteral("attachments/SF-TASK-001"));
        const QString wiHistFile = tmp.filePath(QStringLiteral("history/SF-TASK-001.yaml"));
        QVERIFY(QDir(wiAttDir).exists());
        QVERIFY(QFileInfo::exists(wiHistFile));
        QVERIFY(ws.deleteWorkItem(QString(), wi.id));
        QVERIFY(!QDir(wiAttDir).exists());
        QVERIFY(!QFileInfo::exists(wiHistFile));

        // Same sidecar cleanup check for Requirement, TestCase, FmeaItem, Milestone
        Requirement req;
        req.id = QStringLiteral("SF-REQ-001");
        req.title = QStringLiteral("Cleanup Req");
        QVERIFY(ws.saveRequirement(QString(), req));
        QVERIFY(ws.repo().attachManagedFile(QString(), req.id, noExtFile).has_value());
        QVERIFY(QDir(tmp.filePath(QStringLiteral("attachments/SF-REQ-001"))).exists());
        QVERIFY(QFileInfo::exists(tmp.filePath(QStringLiteral("history/SF-REQ-001.yaml"))));
        QVERIFY(ws.deleteRequirement(QString(), req.id));
        QVERIFY(!QDir(tmp.filePath(QStringLiteral("attachments/SF-REQ-001"))).exists());
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("history/SF-REQ-001.yaml"))));

        TestCase tc;
        tc.id = QStringLiteral("SF-TC-001");
        tc.title = QStringLiteral("Cleanup TC");
        QVERIFY(ws.saveTestCase(QString(), tc));
        QVERIFY(ws.repo().attachManagedFile(QString(), tc.id, noExtFile).has_value());
        QVERIFY(ws.deleteTestCase(QString(), tc.id));
        QVERIFY(!QDir(tmp.filePath(QStringLiteral("attachments/SF-TC-001"))).exists());
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("history/SF-TC-001.yaml"))));

        FmeaItem fm;
        fm.id = QStringLiteral("SF-FM-001");
        fm.itemComponent = QStringLiteral("Sensor");
        fm.failureMode = QStringLiteral("Drift");
        QVERIFY(ws.saveFmeaItem(QString(), fm));
        QVERIFY(ws.repo().attachManagedFile(QString(), fm.id, noExtFile).has_value());
        QVERIFY(ws.deleteFmeaItem(QString(), fm.id));
        QVERIFY(!QDir(tmp.filePath(QStringLiteral("attachments/SF-FM-001"))).exists());
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("history/SF-FM-001.yaml"))));

        // Path traversal guard & sidecar cleanup for FmeaMitigation
        FmeaMitigation badMit;
        badMit.id = QStringLiteral("../escape-mit");
        badMit.title = QStringLiteral("Invalid");
        QVERIFY(!ws.saveFmeaMitigation(QString(), badMit));

        FmeaMitigation mit;
        mit.id = QStringLiteral("SF-MIT-001");
        mit.title = QStringLiteral("Cleanup Mitigation");
        mit.recommendedAction = QStringLiteral("Add dual-channel filter");
        QVERIFY(ws.saveFmeaMitigation(QString(), mit));
        QVERIFY(ws.repo().attachManagedFile(QString(), mit.id, noExtFile).has_value());
        QVERIFY(QDir(tmp.filePath(QStringLiteral("attachments/SF-MIT-001"))).exists());
        QVERIFY(QFileInfo::exists(tmp.filePath(QStringLiteral("history/SF-MIT-001.yaml"))));
        QVERIFY(ws.deleteFmeaMitigation(QString(), mit.id));
        QVERIFY(!QDir(tmp.filePath(QStringLiteral("attachments/SF-MIT-001"))).exists());
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("history/SF-MIT-001.yaml"))));

        Milestone ms;
        ms.id = QStringLiteral("SF-MS-001");
        ms.title = QStringLiteral("Cleanup MS");
        QVERIFY(ws.saveMilestone(QString(), ms));
        QVERIFY(ws.repo().attachManagedFile(QString(), ms.id, noExtFile).has_value());
        QVERIFY(ws.repo().saveArtifactHistory(QString(), ms.id, {{1, QStringLiteral("2026-06-01T00:00:00Z"), {}, QStringLiteral("1.0"), {}, {}, QStringLiteral("Init"), {}}}));
        QVERIFY(ws.deleteMilestone(QString(), ms.id));
        QVERIFY(!QDir(tmp.filePath(QStringLiteral("attachments/SF-MS-001"))).exists());
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("history/SF-MS-001.yaml"))));
    }

    void fmeaMitigationIndexSearchLinksAndSuspectDetection() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("MitLab"), QStringLiteral("ML"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg, false));

        FmeaAnalysis fa;
        fa.id = QStringLiteral("ML-FMEA-001");
        fa.title = QStringLiteral("Inverter DFMEA");
        QVERIFY(ws.saveFmeaAnalysis(QString(), fa));

        FmeaItem fm;
        fm.id = QStringLiteral("ML-FM-001");
        fm.analysisId = fa.id;
        fm.itemComponent = QStringLiteral("Gate Driver");
        fm.failureMode = QStringLiteral("Shoot-through short circuit");
        fm.severity = 10;
        fm.occurrence = 5;
        fm.detection = 5;
        fm.riskStatus = QStringLiteral("Open");
        QVERIFY(ws.saveFmeaItem(QString(), fm));

        FmeaMitigation mit;
        mit.id = QStringLiteral("ML-MIT-001");
        mit.version = QStringLiteral("1.0");
        mit.title = QStringLiteral("Hardware Desaturation Protection");
        mit.mitigationType = QStringLiteral("Detection");
        mit.controlStrategy = QStringLiteral("ProtectiveMeasure");
        mit.recommendedAction = QStringLiteral("Add fast desaturation comparator with 2us blanking");
        mit.actionsTaken = QStringLiteral("Populated UCC21750 desat pin network on Rev B");
        mit.verificationNotes = QStringLiteral("Confirmed clean fault shutdown on double-pulse rig");
        mit.owner = QStringLiteral("Alice");
        mit.targetDate = QStringLiteral("2026-09-01");
        mit.status = QStringLiteral("InProgress");
        QVERIFY(ws.saveFmeaMitigation(QString(), mit));

        // Verify disk load & SqliteIndex summary
        const auto loaded = ws.repo().loadFmeaMitigation(QString(), mit.id);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->title, mit.title);
        const auto idxSum = ws.index().findArtifact(mit.id);
        QVERIFY(idxSum.has_value());
        QCOMPARE(idxSum->type, ArtifactType::FmeaMitigation);
        QCOMPARE(idxSum->title, mit.title);
        QCOMPARE(idxSum->status, QStringLiteral("InProgress"));
        QCOMPARE(idxSum->owner, QStringLiteral("Alice"));

        // Verify FTS5 search across title, recommendedAction, actionsTaken, verificationNotes, and hyphenated ID
        auto containsId = [](const QList<IndexedArtifactSummary>& list, const QString& id) {
            for (const auto& a : list) {
                if (a.id == id) return true;
            }
            return false;
        };
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("Desaturation")), mit.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("blanking")), mit.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("UCC21750")), mit.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("double-pulse")), mit.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("ML-MIT-001")), mit.id));

        // Full chain links: FmeaMitigation -> FmeaItem, WorkItem -> FmeaMitigation, TestCase -> FmeaMitigation
        WorkItem wi;
        wi.id = QStringLiteral("ML-TASK-001");
        wi.summary = QStringLiteral("Route desat sense trace on gate driver PCB");
        QVERIFY(ws.saveWorkItem(QString(), wi));

        TestCase tc;
        tc.id = QStringLiteral("ML-TC-001");
        tc.title = QStringLiteral("Double-Pulse Desat Trip Time Verification");
        QVERIFY(ws.saveTestCase(QString(), tc));

        QVERIFY(ws.addLink(mit.id, fm.id, QStringLiteral("mitigates")));
        QVERIFY(ws.addLink(wi.id, mit.id, QStringLiteral("implements")));
        QVERIFY(ws.addLink(tc.id, mit.id, QStringLiteral("verifies")));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);

        const auto mitOut = ws.index().outgoingLinks(mit.id);
        QCOMPARE(mitOut.size(), 1);
        QCOMPARE(mitOut.first().targetId, fm.id);
        QCOMPARE(mitOut.first().relation, QStringLiteral("mitigates"));

        const auto mitIn = ws.index().incomingLinks(mit.id);
        QCOMPARE(mitIn.size(), 2);

        // Mutate FmeaMitigation semantically -> incoming links from WorkItem & TestCase become suspect!
        mit.recommendedAction = QStringLiteral("Add fast desaturation comparator with 1.5us blanking");
        QVERIFY(ws.saveFmeaMitigation(QString(), mit));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 2);

        int suspectIncoming = 0;
        for (const auto& lk : ws.index().incomingLinks(mit.id)) {
            if (lk.suspect) ++suspectIncoming;
        }
        QCOMPARE(suspectIncoming, 2);

        // Clear suspect link on TestCase -> FmeaMitigation
        QVERIFY(ws.clearSuspectLink(tc.id, mit.id, QStringLiteral("verifies"), QStringLiteral("Bob")));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 1);

        // Delete FmeaMitigation -> removed from disk, index, FTS5 search, and suspect count returns to 0
        QVERIFY(ws.deleteFmeaMitigation(QString(), mit.id));
        QVERIFY(!ws.repo().loadFmeaMitigation(QString(), mit.id).has_value());
        QVERIFY(!ws.index().findArtifact(mit.id).has_value());
        QVERIFY(!containsId(ws.index().searchArtifacts(QStringLiteral("UCC21750")), mit.id));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);
    }

    void testBuildCrudIndexingAndSprintIndexAndRenamePropagation() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("BuildSprint"), QStringLiteral("BS"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false));

        ProjectConfig subCfg;
        subCfg.id = QStringLiteral("fw");
        subCfg.name = QStringLiteral("Firmware");
        subCfg.prefix = QStringLiteral("FW");
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("fw"), subCfg));
        const QString subPath = QStringLiteral("subprojects/fw");

        auto containsId = [](const QList<IndexedArtifactSummary>& list, const QString& id) {
            for (const auto& a : list) {
                if (a.id == id) return true;
            }
            return false;
        };

        // 1. TestBuild full CRUD + SqliteIndex indexing & search + suspect links
        TestBuild bld;
        bld.id = QStringLiteral("BS-BLD-001");
        bld.name = QStringLiteral("EVT Bench Candidate");
        bld.hardwareRev = QStringLiteral("PCB-Rev-A3");
        bld.firmwareRev = QStringLiteral("fw-0.9.4-alpha");
        bld.releaseDate = QStringLiteral("2026-08-01");
        bld.status = QStringLiteral("Active");
        bld.notes = QStringLiteral("Includes CAN-FD transceiver rework");
        QVERIFY(ws.saveTestBuild(QString(), bld));

        const auto loadedBld = ws.repo().loadTestBuild(QString(), bld.id);
        QVERIFY(loadedBld.has_value());
        QCOMPARE(loadedBld->name, bld.name);
        QCOMPARE(loadedBld->hardwareRev, QStringLiteral("PCB-Rev-A3"));
        QCOMPARE(ws.collectTestBuilds(QString(), true).size(), 1);
        QVERIFY(ws.findTestBuildById(bld.id).has_value());

        const auto bldIdx = ws.index().findArtifact(bld.id);
        QVERIFY(bldIdx.has_value());
        QCOMPARE(bldIdx->type, ArtifactType::TestBuild);
        QCOMPARE(bldIdx->status, QStringLiteral("Active"));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("EVT Bench")), bld.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("PCB-Rev-A3")), bld.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("transceiver")), bld.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("BS-BLD-001")), bld.id));

        WorkItem cr;
        cr.id = QStringLiteral("BS-CR-001");
        cr.workItemType = QStringLiteral("ChangeRequest");
        cr.changeOrderKind = QStringLiteral("ECO");
        cr.summary = QStringLiteral("Replace CAN transceiver footprint");
        QVERIFY(ws.saveWorkItem(QString(), cr));
        QVERIFY(ws.addLink(cr.id, bld.id, QStringLiteral("affects")));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);

        // Mutate TestBuild semantically -> incoming "affects" link becomes suspect
        bld.firmwareRev = QStringLiteral("fw-0.9.5-beta");
        QVERIFY(ws.saveTestBuild(QString(), bld));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 1);
        QVERIFY(ws.clearSuspectLink(cr.id, bld.id, QStringLiteral("affects"), QStringLiteral("Alice")));
        QCOMPARE(ws.index().totalSuspectLinkCount(), 0);

        // Delete TestBuild -> removed from disk & SqliteIndex
        QVERIFY(ws.deleteTestBuild(QString(), bld.id));
        QVERIFY(!ws.findTestBuildById(bld.id).has_value());
        QVERIFY(!ws.index().findArtifact(bld.id).has_value());
        QVERIFY(!containsId(ws.index().searchArtifacts(QStringLiteral("transceiver")), bld.id));

        // 2. Sprint indexing in SqliteIndex + automatic WorkItem::sprint rename propagation
        Sprint sp;
        sp.id = QStringLiteral("BS-SP-001");
        sp.name = QStringLiteral("Sprint 1 - Bringup");
        sp.goal = QStringLiteral("Complete inverter bench bringup");
        sp.startDate = QStringLiteral("2026-08-01");
        sp.endDate = QStringLiteral("2026-08-14");
        sp.status = QStringLiteral("Active");
        QVERIFY(ws.saveSprint(QString(), sp));

        const auto spIdx = ws.index().findArtifact(sp.id);
        QVERIFY(spIdx.has_value());
        QCOMPARE(spIdx->type, ArtifactType::Sprint);
        QCOMPARE(spIdx->title, sp.name);
        QCOMPARE(spIdx->status, QStringLiteral("Active"));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("Bringup")), sp.id));
        QVERIFY(containsId(ws.index().searchArtifacts(QStringLiteral("inverter")), sp.id));

        WorkItem rootTask;
        rootTask.id = QStringLiteral("BS-TASK-001");
        rootTask.summary = QStringLiteral("Flash boot firmware");
        rootTask.sprint = sp.name;
        QVERIFY(ws.saveWorkItem(QString(), rootTask));

        WorkItem subTask;
        subTask.id = QStringLiteral("FW-TASK-001");
        subTask.summary = QStringLiteral("Calibrate ADC channels");
        subTask.sprint = sp.name;
        QVERIFY(ws.saveWorkItem(subPath, subTask));

        WorkItem otherTask;
        otherTask.id = QStringLiteral("BS-TASK-002");
        otherTask.summary = QStringLiteral("Backlog item in another sprint");
        otherTask.sprint = QStringLiteral("Sprint 2 - Validation");
        QVERIFY(ws.saveWorkItem(QString(), otherTask));

        // Rename Sprint via saveSprint -> must propagate to rootTask & subTask, leaving otherTask untouched!
        sp.name = QStringLiteral("Sprint 1 - HV Bench Bringup");
        QVERIFY(ws.saveSprint(QString(), sp));

        const auto rootReloaded = ws.findWorkItemById(rootTask.id);
        const auto subReloaded = ws.findWorkItemById(subTask.id);
        const auto otherReloaded = ws.findWorkItemById(otherTask.id);
        QVERIFY(rootReloaded.has_value() && subReloaded.has_value() && otherReloaded.has_value());
        QCOMPARE(rootReloaded->sprint, QStringLiteral("Sprint 1 - HV Bench Bringup"));
        QCOMPARE(subReloaded->sprint, QStringLiteral("Sprint 1 - HV Bench Bringup"));
        QCOMPARE(otherReloaded->sprint, QStringLiteral("Sprint 2 - Validation"));

        // History recorded for propagated sprint rename
        QVERIFY(ws.artifactHistory(rootTask.id).size() >= 2);
        QVERIFY(ws.artifactHistory(subTask.id).size() >= 2);

        // Updated sprint title indexed in SqliteIndex, then removed on deleteSprint
        const auto spIdxAfter = ws.index().findArtifact(sp.id);
        QVERIFY(spIdxAfter.has_value());
        QCOMPARE(spIdxAfter->title, QStringLiteral("Sprint 1 - HV Bench Bringup"));
        QVERIFY(ws.deleteSprint(QString(), sp.id));
        QVERIFY(!ws.index().findArtifact(sp.id).has_value());
    }
};

QTEST_MAIN(TestRepositoryAndIndex)
#include "test_repository_and_index.moc"
