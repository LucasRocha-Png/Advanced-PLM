#include <QtTest/QtTest>

#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WikiPage.h"
#include "core/model/WorkItem.h"
#include "core/service/WorkspaceService.h"
#include "ui/MainWindow.h"
#include "ui/common/ArtifactContextMenuEngine.h"

#include <QAction>
#include <QClipboard>
#include <QGuiApplication>
#include <QListWidget>
#include <QMenu>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <memory>

using namespace plm;

namespace {

QAction* findActionByName(QMenu* menu, const QString& objectName) {
    if (!menu) return nullptr;
    for (QAction* act : menu->actions()) {
        if (act->objectName() == objectName) {
            return act;
        }
        if (QMenu* sub = act->menu()) {
            if (sub->objectName() == objectName) {
                return act;
            }
            if (QAction* nested = findActionByName(sub, objectName)) {
                return nested;
            }
        }
    }
    return nullptr;
}

QMenu* findSubmenuByName(QMenu* menu, const QString& objectName) {
    if (!menu) return nullptr;
    for (QAction* act : menu->actions()) {
        if (QMenu* sub = act->menu()) {
            if (sub->objectName() == objectName) {
                return sub;
            }
            if (QMenu* nested = findSubmenuByName(sub, objectName)) {
                return nested;
            }
        }
    }
    return nullptr;
}

struct SeededWorkspace {
    QTemporaryDir dir;
    WorkspaceService ws;
    QString workItemId = QStringLiteral("SYS-TASK-001");
    QString reqId = QStringLiteral("SYS-REQ-001");
    QString headingId = QStringLiteral("SYS-REQ-002");
    QString specId = QStringLiteral("SYS-SPEC-001");
    QString testSuiteId = QStringLiteral("SYS-TS-001");
    QString testCaseId = QStringLiteral("SYS-TC-001");
    QString testPlanId = QStringLiteral("SYS-TP-001");
    QString fmeaAnalysisId = QStringLiteral("SYS-FMEA-001");
    QString fmeaItemId = QStringLiteral("SYS-FM-001");
    QString fmeaMitigationId = QStringLiteral("SYS-MIT-001");
    QString milestoneId = QStringLiteral("SYS-MS-001");
    QString baselineId = QStringLiteral("SYS-BL-001");
    QString sprintId = QStringLiteral("SPR-01");
    QString sprintName = QStringLiteral("Sprint 1");
    QString wikiArtifactId = QStringLiteral("WIKI:architecture.md");

    bool init() {
        if (!dir.isValid()) return false;
        ProjectConfig cfg = makeDefaultProjectConfig(
            QStringLiteral("Unified Context Menu Test"), QStringLiteral("SYS"), QStringLiteral("generic"));
        cfg.workItemStatuses = {
            QStringLiteral("New"), QStringLiteral("CustomReview"),
            QStringLiteral("InProgress"), QStringLiteral("Closed")
        };
        QString err;
        if (!ws.createWorkspace(dir.path(), cfg, true, QStringLiteral("generic"), &err)) {
            qWarning() << "createWorkspace failed:" << err;
            return false;
        }

        Sprint sp;
        sp.id = sprintId;
        sp.name = sprintName;
        sp.status = QStringLiteral("Active");
        ws.saveSprint(QString(), sp);

        WorkItem wi;
        wi.id = workItemId;
        wi.workItemType = QStringLiteral("Task");
        wi.summary = QStringLiteral("Implement motor controller PWM");
        wi.status = QStringLiteral("New");
        ws.saveWorkItem(QString(), wi);

        RequirementSpec spec;
        spec.id = specId;
        spec.title = QStringLiteral("System Spec");
        spec.docType = QStringLiteral("SyRS");
        ws.saveRequirementSpec(QString(), spec);

        Requirement req;
        req.id = reqId;
        req.specId = specId;
        req.itemKind = QStringLiteral("Requirement");
        req.title = QStringLiteral("Thermal shutdown threshold");
        req.status = QStringLiteral("Draft");
        ws.saveRequirement(QString(), req);

        Requirement hdg;
        hdg.id = headingId;
        hdg.specId = specId;
        hdg.itemKind = QStringLiteral("Heading");
        hdg.title = QStringLiteral("1. Safety Section");
        ws.saveRequirement(QString(), hdg);

        TestSuite ts;
        ts.id = testSuiteId;
        ts.title = QStringLiteral("Thermal Tests");
        ws.saveTestSuite(QString(), ts);

        TestCase tc;
        tc.id = testCaseId;
        tc.suiteId = testSuiteId;
        tc.title = QStringLiteral("Verify thermal cutoff at 85C");
        tc.status = QStringLiteral("Draft");
        ws.saveTestCase(QString(), tc);

        TestPlan tp;
        tp.id = testPlanId;
        tp.title = QStringLiteral("Qualification Plan");
        ws.saveTestPlan(QString(), tp);

        FmeaAnalysis fa;
        fa.id = fmeaAnalysisId;
        fa.title = QStringLiteral("Inverter DFMEA");
        ws.saveFmeaAnalysis(QString(), fa);

        FmeaItem fi;
        fi.id = fmeaItemId;
        fi.analysisId = fmeaAnalysisId;
        fi.itemComponent = QStringLiteral("IGBT Stage");
        fi.failureMode = QStringLiteral("Over-temperature latch failure");
        fi.riskStatus = QStringLiteral("Open");
        ws.saveFmeaItem(QString(), fi);

        FmeaMitigation fm;
        fm.id = fmeaMitigationId;
        fm.title = QStringLiteral("Add Hardware Thermal Latch Reset Guard");
        fm.mitigationType = QStringLiteral("Prevention");
        fm.controlStrategy = QStringLiteral("ProtectiveMeasure");
        fm.recommendedAction = QStringLiteral("Latch gate disable until temperature drops 15C");
        fm.owner = QStringLiteral("Alice");
        fm.status = QStringLiteral("Open");
        ws.saveFmeaMitigation(QString(), fm);
        ws.addLink(fm.id, fi.id, QStringLiteral("mitigates"));

        Milestone ms;
        ms.id = milestoneId;
        ms.title = QStringLiteral("Design Freeze");
        ms.status = QStringLiteral("Planned");
        ms.targetDate = QStringLiteral("2026-06-01");
        ws.saveMilestone(QString(), ms);

        Baseline bl;
        bl.id = baselineId;
        bl.name = QStringLiteral("Baseline v1");
        bl.createdAt = QStringLiteral("2026-05-01T10:00:00Z");
        ws.saveBaseline(QString(), bl);

        WikiPage wp;
        wp.relativePath = QStringLiteral("architecture.md");
        wp.title = QStringLiteral("System Architecture");
        wp.content = QStringLiteral("# System Architecture\n");
        ws.saveWikiPage(QString(), wp);

        return true;
    }
};

} // namespace

class TestContextMenuEngine : public QObject {
    Q_OBJECT

private slots:
    void testMenuStructureAndHomeModuleSuppression() {
        SeededWorkspace env;
        QVERIFY(env.init());

        QWidget host;
        QString openedId;
        QString locatedId;
        QString tracedId;
        QString ranCaseId;

        WorkbenchActions wb;
        wb.owner = &host;
        wb.openEditor = [&](const QString& id, bool) { openedId = id; };
        wb.navigateToArtifact = [&](const QString& id) { openedId = id; };
        wb.locateInModule = [&](const QString& id) { locatedId = id; };
        wb.openInTraceability = [&](const QString& id) { tracedId = id; };
        wb.openTestRunner = [&](const QString& id, const QString&, const QString&, const QStringList&) {
            ranCaseId = id;
        };
        ArtifactContextMenuEngine::registerWorkbenchActions(wb);

        // 1) WorkItem in TasksModule (home module => Locate hidden, Traceability shown, Status/Sprint/Attach/Clone/Copy/Delete shown)
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            req.source = ArtifactMenuSource::TasksModule;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.header")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.open")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.locate")) == nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.traceability")) != nullptr);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.changeStatus")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.CustomReview")) != nullptr);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.assignSprint")) != nullptr);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.attachFile")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.clone")) != nullptr);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.copy")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.delete")) != nullptr);
        }

        // 2) WorkItem in DashboardWidget (non-home => Locate IS shown)
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            req.source = ArtifactMenuSource::DashboardWidget;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* loc = findActionByName(menu.get(), QStringLiteral("ctx.locate"));
            QVERIFY(loc != nullptr);
            loc->trigger();
            QCOMPARE(locatedId, env.workItemId);

            QAction* trAct = findActionByName(menu.get(), QStringLiteral("ctx.traceability"));
            QVERIFY(trAct != nullptr);
            trAct->trigger();
            QCOMPARE(tracedId, env.workItemId);
        }

        // 3) WorkItem in TraceabilityGraph => Traceability hidden, Locate shown
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            req.source = ArtifactMenuSource::TraceabilityGraph;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.locate")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.traceability")) == nullptr);
        }

        // 4) Heading Requirement => no Change Status submenu
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.headingId;
            req.source = ArtifactMenuSource::RequirementsModule;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.open")) != nullptr);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.changeStatus")) == nullptr);
        }

        // 5) TestCase in BottomDock => Run Test, Test Plans, Change Status, Locate all available
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.testCaseId;
            req.source = ArtifactMenuSource::BottomDock;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* runAct = findActionByName(menu.get(), QStringLiteral("ctx.runTest"));
            QVERIFY(runAct != nullptr);
            runAct->trigger();
            QCOMPARE(ranCaseId, env.testCaseId);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.testPlans")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.locate")) != nullptr);
        }

        // 6) FmeaItem & FmeaMitigation in FmeaModule => Locate hidden, Risk Status vs Mitigation Status submenus
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.fmeaItemId;
            req.source = ArtifactMenuSource::FmeaModule;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.locate")) == nullptr);
            QMenu* riskMenu = findSubmenuByName(menu.get(), QStringLiteral("ctx.changeStatus"));
            QVERIFY(riskMenu != nullptr);
            QCOMPARE(riskMenu->title(), QStringLiteral("Risk Status"));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.Mitigating")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.Mitigated")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.Accepted")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.Verified")) == nullptr);
        }
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.fmeaMitigationId;
            req.source = ArtifactMenuSource::FmeaModule;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.locate")) == nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.open")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.traceability")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.clone")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.delete")) != nullptr);
            QMenu* mitMenu = findSubmenuByName(menu.get(), QStringLiteral("ctx.changeStatus"));
            QVERIFY(mitMenu != nullptr);
            QCOMPARE(mitMenu->title(), QStringLiteral("Mitigation Status"));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.InProgress")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.Completed")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.Verified")) != nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.status.Rejected")) != nullptr);
        }

        ArtifactContextMenuEngine::clearWorkbenchActions(&host);
    }

    void testQuickEditsAndCloneMutations() {
        SeededWorkspace env;
        QVERIFY(env.init());

        QWidget host;
        QString clonedOpenedId;
        bool openedInEditMode = false;
        WorkbenchActions wb;
        wb.owner = &host;
        wb.openEditor = [&](const QString& id, bool editMode) {
            clonedOpenedId = id;
            openedInEditMode = editMode;
        };
        ArtifactContextMenuEngine::registerWorkbenchActions(wb);

        // WorkItem status + sprint
        {
            QString mutatedId;
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            req.source = ArtifactMenuSource::DashboardWidget;
            req.onMutated = [&](const QString& id) { mutatedId = id; };
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));

            QAction* st = findActionByName(menu.get(), QStringLiteral("ctx.status.CustomReview"));
            QVERIFY(st != nullptr);
            QVERIFY(!st->isChecked());
            st->trigger();
            QCOMPARE(mutatedId, env.workItemId);
            QCOMPARE(env.ws.findWorkItemById(env.workItemId)->status, QStringLiteral("CustomReview"));

            QAction* sp = findActionByName(menu.get(), QStringLiteral("ctx.sprint.%1").arg(env.sprintId));
            QVERIFY(sp != nullptr);
            sp->trigger();
            QCOMPARE(env.ws.findWorkItemById(env.workItemId)->sprint, env.sprintName);
        }

        // Requirement status
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.reqId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* st = findActionByName(menu.get(), QStringLiteral("ctx.status.Approved"));
            QVERIFY(st != nullptr);
            st->trigger();
            QCOMPARE(env.ws.findRequirementById(env.reqId)->status, QStringLiteral("Approved"));
        }

        // TestCase status + Test Plan toggle
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.testCaseId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* st = findActionByName(menu.get(), QStringLiteral("ctx.status.Approved"));
            QVERIFY(st != nullptr);
            st->trigger();
            QCOMPARE(env.ws.findTestCaseById(env.testCaseId)->status, QStringLiteral("Approved"));

            QAction* tpAct = findActionByName(menu.get(), QStringLiteral("ctx.testPlan.%1").arg(env.testPlanId));
            QVERIFY(tpAct != nullptr);
            QVERIFY(!tpAct->isChecked());
            tpAct->trigger();
            QVERIFY(env.ws.findTestPlanById(env.testPlanId)->testCaseIds.contains(env.testCaseId));
        }

        // FMEA Item risk status
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.fmeaItemId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* stMit = findActionByName(menu.get(), QStringLiteral("ctx.status.Mitigating"));
            QVERIFY(stMit != nullptr);
            stMit->trigger();
            QCOMPARE(env.ws.findFmeaItemById(env.fmeaItemId)->riskStatus, QStringLiteral("Mitigating"));

            QAction* stDone = findActionByName(menu.get(), QStringLiteral("ctx.status.Mitigated"));
            QVERIFY(stDone != nullptr);
            stDone->trigger();
            QCOMPARE(env.ws.findFmeaItemById(env.fmeaItemId)->riskStatus, QStringLiteral("Mitigated"));
        }

        // FMEA Mitigation status (including auto completionDate on Completed / Verified) & Clone
        {
            const QString todayIso = QDate::currentDate().toString(Qt::ISODate);
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.fmeaMitigationId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));

            QAction* stProg = findActionByName(menu.get(), QStringLiteral("ctx.status.InProgress"));
            QVERIFY(stProg != nullptr);
            stProg->trigger();
            auto mitOpt = env.ws.findFmeaMitigationById(env.fmeaMitigationId);
            QVERIFY(mitOpt.has_value());
            QCOMPARE(mitOpt->status, QStringLiteral("InProgress"));
            QVERIFY(mitOpt->completionDate.isEmpty());

            QAction* stComp = findActionByName(menu.get(), QStringLiteral("ctx.status.Completed"));
            QVERIFY(stComp != nullptr);
            stComp->trigger();
            mitOpt = env.ws.findFmeaMitigationById(env.fmeaMitigationId);
            QVERIFY(mitOpt.has_value());
            QCOMPARE(mitOpt->status, QStringLiteral("Completed"));
            QCOMPARE(mitOpt->completionDate, todayIso);

            // Reset completionDate and verify Verified also auto-sets completionDate
            mitOpt->completionDate.clear();
            QVERIFY(env.ws.saveFmeaMitigation(mitOpt->projectPath, *mitOpt));
            QAction* stVer = findActionByName(menu.get(), QStringLiteral("ctx.status.Verified"));
            QVERIFY(stVer != nullptr);
            stVer->trigger();
            mitOpt = env.ws.findFmeaMitigationById(env.fmeaMitigationId);
            QVERIFY(mitOpt.has_value());
            QCOMPARE(mitOpt->status, QStringLiteral("Verified"));
            QCOMPARE(mitOpt->completionDate, todayIso);

            // Clone FmeaMitigation
            const int mitBefore = env.ws.collectFmeaMitigations(QString(), true).size();
            clonedOpenedId.clear();
            openedInEditMode = false;
            QAction* cloneMit = findActionByName(menu.get(), QStringLiteral("ctx.clone"));
            QVERIFY(cloneMit != nullptr);
            cloneMit->trigger();
            QCOMPARE(env.ws.collectFmeaMitigations(QString(), true).size(), mitBefore + 1);
            QVERIFY(!clonedOpenedId.isEmpty());
            QVERIFY(clonedOpenedId != env.fmeaMitigationId);
            QVERIFY(openedInEditMode);
        }

        // Milestone status
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.milestoneId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* st = findActionByName(menu.get(), QStringLiteral("ctx.status.Completed"));
            QVERIFY(st != nullptr);
            st->trigger();
            const auto msList = env.ws.collectMilestones(QString(), false);
            bool foundCompleted = false;
            for (const auto& m : msList) {
                if (m.id == env.milestoneId && m.status == QStringLiteral("Completed")) {
                    foundCompleted = true;
                }
            }
            QVERIFY(foundCompleted);
        }

        // Clone / Duplicate WorkItem
        {
            const int beforeCount = env.ws.collectWorkItems(QString(), true).size();
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* cloneAct = findActionByName(menu.get(), QStringLiteral("ctx.clone"));
            QVERIFY(cloneAct != nullptr);
            cloneAct->trigger();
            QCOMPARE(env.ws.collectWorkItems(QString(), true).size(), beforeCount + 1);
            QVERIFY(!clonedOpenedId.isEmpty());
            QVERIFY(clonedOpenedId != env.workItemId);
            QVERIFY(openedInEditMode);
        }

        ArtifactContextMenuEngine::clearWorkbenchActions(&host);
    }

    void testClipboardCopyAndReadOnlyAndHistoricalFallback() {
        SeededWorkspace env;
        QVERIFY(env.init());

        QWidget host;

        // Read-only mode (e.g. Baseline Snapshot / Diff table)
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            req.source = ArtifactMenuSource::LifecycleModule;
            req.readOnly = true;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.changeStatus")) == nullptr);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.assignSprint")) == nullptr);
            QVERIFY(findSubmenuByName(menu.get(), QStringLiteral("ctx.attachFile")) == nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.clone")) == nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.delete")) == nullptr);

            QAction* copyId = findActionByName(menu.get(), QStringLiteral("ctx.copyId"));
            QAction* copyTitle = findActionByName(menu.get(), QStringLiteral("ctx.copyIdTitle"));
            QAction* copyWiki = findActionByName(menu.get(), QStringLiteral("ctx.copyWikiLink"));
            QVERIFY(copyId != nullptr);
            QVERIFY(copyTitle != nullptr);
            QVERIFY(copyWiki != nullptr);

            copyId->trigger();
            QCOMPARE(QGuiApplication::clipboard()->text(), env.workItemId);

            copyTitle->trigger();
            QCOMPARE(QGuiApplication::clipboard()->text(),
                     QStringLiteral("%1 — Implement motor controller PWM").arg(env.workItemId));

            copyWiki->trigger();
            QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("[[%1]]").arg(env.workItemId));
        }

        // Missing/deleted historical artifact with fallbackTitle
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = QStringLiteral("SYS-REQ-999");
            req.fallbackTitle = QStringLiteral("Deleted Legacy Requirement");
            req.readOnly = true;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.open")) == nullptr);
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.delete")) == nullptr);
            QAction* copyTitle = findActionByName(menu.get(), QStringLiteral("ctx.copyIdTitle"));
            QVERIFY(copyTitle != nullptr);
            copyTitle->trigger();
            QCOMPARE(QGuiApplication::clipboard()->text(),
                     QStringLiteral("SYS-REQ-999 — Deleted Legacy Requirement"));
        }
    }

    void testSuspectLinkAutoDetection() {
        SeededWorkspace env;
        QVERIFY(env.init());

        QWidget host;
        bool suspectDialogOpened = false;
        WorkbenchActions wb;
        wb.owner = &host;
        wb.openSuspectLinksDialog = [&]() { suspectDialogOpened = true; };
        ArtifactContextMenuEngine::registerWorkbenchActions(wb);

        // Link WorkItem -> Requirement, then modify Requirement so link becomes suspect
        QVERIFY(env.ws.addLink(env.workItemId, env.reqId, QStringLiteral("implements")));
        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QVERIFY(findActionByName(menu.get(), QStringLiteral("ctx.suspectLinks")) == nullptr);
        }

        auto reqOpt = env.ws.findRequirementById(env.reqId);
        QVERIFY(reqOpt.has_value());
        reqOpt->title = QStringLiteral("Thermal shutdown threshold UPDATED");
        QVERIFY(env.ws.saveRequirement(reqOpt->projectPath, *reqOpt));

        {
            ArtifactMenuRequest req;
            req.ws = &env.ws;
            req.parent = &host;
            req.artifactId = env.workItemId;
            std::unique_ptr<QMenu> menu(ArtifactContextMenuEngine::buildMenu(req));
            QAction* sus = findActionByName(menu.get(), QStringLiteral("ctx.suspectLinks"));
            QVERIFY(sus != nullptr);
            sus->trigger();
            QVERIFY(suspectDialogOpened);
        }

        ArtifactContextMenuEngine::clearWorkbenchActions(&host);
    }

    void testMainWindowRegistersCallbacksAndViewsHaveContextMenus() {
        SeededWorkspace env;
        QVERIFY(env.init());

        MainWindow win;
        QCOMPARE(ArtifactContextMenuEngine::workbenchActions().owner.data(), static_cast<QObject*>(&win));
        QVERIFY(static_cast<bool>(ArtifactContextMenuEngine::workbenchActions().openEditor));
        QVERIFY(static_cast<bool>(ArtifactContextMenuEngine::workbenchActions().locateInModule));
        QVERIFY(static_cast<bool>(ArtifactContextMenuEngine::workbenchActions().openInTraceability));
        QVERIFY(static_cast<bool>(ArtifactContextMenuEngine::workbenchActions().openSuspectLinksDialog));
        QVERIFY(static_cast<bool>(ArtifactContextMenuEngine::workbenchActions().openTestRunner));

        win.openWorkspacePath(env.dir.path());
        QCoreApplication::processEvents();

        // Confirm tables/trees/lists across docks & views have Qt::CustomContextMenu wired
        int customMenuTables = 0;
        for (auto* t : win.findChildren<QTableWidget*>()) {
            if (t->contextMenuPolicy() == Qt::CustomContextMenu) ++customMenuTables;
        }
        int customMenuTrees = 0;
        for (auto* tr : win.findChildren<QTreeWidget*>()) {
            if (tr->contextMenuPolicy() == Qt::CustomContextMenu) ++customMenuTrees;
        }
        int customMenuLists = 0;
        for (auto* l : win.findChildren<QListWidget*>()) {
            if (l->contextMenuPolicy() == Qt::CustomContextMenu) ++customMenuLists;
        }
        // Previously many tables/trees/lists had DefaultContextMenu; now all artifact views are wired
        QVERIFY2(customMenuTables >= 8, qPrintable(QStringLiteral("customMenuTables=%1").arg(customMenuTables)));
        QVERIFY2(customMenuTrees >= 8, qPrintable(QStringLiteral("customMenuTrees=%1").arg(customMenuTrees)));
        QVERIFY2(customMenuLists >= 4, qPrintable(QStringLiteral("customMenuLists=%1").arg(customMenuLists)));
    }
};

QTEST_MAIN(TestContextMenuEngine)
#include "test_context_menu_engine.moc"
