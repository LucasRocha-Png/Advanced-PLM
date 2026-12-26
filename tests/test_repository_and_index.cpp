#include <QtTest/QtTest>
#include <QFile>
#include <QTemporaryDir>

#include "core/service/WorkspaceService.h"

using namespace plm;

class TestRepositoryAndIndex : public QObject {
    Q_OBJECT
private slots:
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
};

QTEST_MAIN(TestRepositoryAndIndex)
#include "test_repository_and_index.moc"
