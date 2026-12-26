#include <QtTest/QtTest>
#include <QTemporaryDir>

#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"

using namespace plm;

class TestLifecycleAndBaselines : public QObject {
    Q_OBJECT
private slots:
    void nasaLifecycleReadinessToggleAndBaselineDiff() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Sat-1"), QStringLiteral("SAT"), QStringLiteral("nasa_se"));
        QVERIFY(ws.createWorkspace(tmp.path(), cfg, true, QStringLiteral("nasa_se")));

        const auto phases = ws.repo().loadLifecyclePhases(QString());
        QCOMPARE(phases.size(), 7); // Pre-A through F

        // Phase A requires >= 1 approved requirement (advisory only)
        const auto& phaseA = phases[1];
        auto resBefore = LifecycleService::evaluateReadiness(phaseA, ws.index());
        QCOMPARE(resBefore.size(), 1);
        QVERIFY(!resBefore[0].met);

        // Add an approved requirement -> readiness rule turns green
        Requirement r1;
        r1.id = QStringLiteral("SAT-REQ-001");
        r1.title = QStringLiteral("Massa total <= 12 kg");
        r1.version = QStringLiteral("1.0");
        r1.status = QStringLiteral("Approved");
        QVERIFY(ws.saveRequirement(QString(), r1));

        auto resAfter = LifecycleService::evaluateReadiness(phaseA, ws.index());
        QVERIFY(resAfter[0].met);

        // Toggle lifecycle disabled and back enabled without losing phases
        auto lc = ws.repo().loadLifecycleConfig(QString());
        QVERIFY(lc.has_value());
        lc->enabled = false;
        QVERIFY(ws.saveLifecycleConfig(QString(), *lc));
        QVERIFY(!ws.repo().loadLifecycleConfig(QString())->enabled);
        QCOMPARE(ws.repo().loadLifecyclePhases(QString()).size(), 7);

        // Create Baseline BL-SRR
        Baseline bl1 = LifecycleService::createBaselineSnapshot(
            QStringLiteral("BL-SRR"), QStringLiteral("SRR Freeze"), {}, QStringLiteral("Lead"),
            QStringLiteral("phase-a"), {}, ws.index());
        QVERIFY(ws.saveBaseline(QString(), bl1));

        // Modify r1 and add r2
        r1.version = QStringLiteral("1.1");
        r1.title = QStringLiteral("Massa total <= 11.5 kg");
        QVERIFY(ws.saveRequirement(QString(), r1));

        Requirement r2;
        r2.id = QStringLiteral("SAT-REQ-002");
        r2.title = QStringLiteral("Potência pico <= 45W");
        r2.version = QStringLiteral("1.0");
        r2.status = QStringLiteral("Draft");
        QVERIFY(ws.saveRequirement(QString(), r2));

        const BaselineDiff diff = LifecycleService::diffBaselineAgainstCurrent(bl1, ws.index());
        bool sawModified = false;
        bool sawAdded = false;
        for (const auto& item : diff.items) {
            if (item.artifactId == QLatin1String("SAT-REQ-001") && item.changeType == QLatin1String("Modified"))
                sawModified = true;
            if (item.artifactId == QLatin1String("SAT-REQ-002") && item.changeType == QLatin1String("Added"))
                sawAdded = true;
        }
        QVERIFY(sawModified);
        QVERIFY(sawAdded);
    }
};

QTEST_MAIN(TestLifecycleAndBaselines)
#include "test_lifecycle_and_baselines.moc"
