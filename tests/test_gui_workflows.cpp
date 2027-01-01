#include <QtTest/QtTest>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalSpy>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QTreeWidget>

#include "core/export/ExportService.h"
#include "core/service/InheritanceService.h"
#include "core/service/LifecycleService.h"
#include "core/service/SprintMetricsService.h"
#include "core/service/WorkspaceService.h"
#include "ui/MainWindow.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/TagRenderer.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/SprintBurndownWidget.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TraceabilityGraphWidget.h"
#include "ui/dialogs/ProjectPropertiesDialog.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/docks/ArtifactEditorDock.h"
#include "ui/docks/ArtifactInspectorDock.h"
#include "ui/docks/OutlineDock.h"
#include "ui/docks/TestRunnerDock.h"
#include "ui/docks/ViewsDock.h"
#include "ui/docks/WorkbenchBottomDock.h"
#include "ui/docks/WorkbenchDockTitleBar.h"
#include "ui/editors/ArtifactEditorWidget.h"
#include "ui/editors/OptionalDateEdit.h"
#include "core/service/DashboardTemplates.h"
#include "ui/dashboard/DashboardWidgetBase.h"
#include "ui/dashboard/DashboardWidgetRegistry.h"
#include "ui/views/FmeaView.h"
#include "ui/views/KanbanBoardWidget.h"
#include "ui/views/LifecycleView.h"
#include "ui/views/ProjectHomeView.h"
#include "ui/views/RequirementsView.h"
#include "ui/views/ScheduleView.h"
#include "ui/views/TasksView.h"
#include "ui/views/TestsView.h"
#include "ui/views/TraceabilityView.h"
#include "ui/views/WikiView.h"

using namespace plm;

namespace {
QTreeWidget* findFmeaModesTree(FmeaView* fmeaView) {
    return fmeaView ? fmeaView->findChild<QTreeWidget*>() : nullptr;
}
} // namespace

class TestGuiWorkflows : public QObject {
    Q_OBJECT

private slots:
    void dockSizingRollupStrictDocTestLinkAndDedicatedEditors() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        // Populate a realistic multi-level engineering repository
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Product X"), QStringLiteral("SYS"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("evt_dvt_pvt")));

            ProjectConfig fwCfg;
            fwCfg.name = QStringLiteral("Firmware");
            fwCfg.prefix = QStringLiteral("FW");
            fwCfg.inherits = true;
            QVERIFY(seed.createSubproject(QString(), QStringLiteral("firmware"), fwCfg));

            Requirement rRoot;
            rRoot.id = QStringLiteral("SYS-REQ-001");
            rRoot.title = QStringLiteral("Overcurrent Trip Limit");
            rRoot.statement = QStringLiteral("The system SHALL trip within 10 ms above 50 A.");
            rRoot.status = QStringLiteral("Approved");
            QVERIFY(seed.saveRequirement(QString(), rRoot));

            Requirement rChild;
            rChild.id = QStringLiteral("FW-REQ-001");
            rChild.parentReqId = QStringLiteral("SYS-REQ-001");
            rChild.title = QStringLiteral("ADC Overcurrent ISR Latency");
            rChild.statement = QStringLiteral("The firmware ISR SHALL react within 100 us.");
            QVERIFY(seed.saveRequirement(QStringLiteral("subprojects/firmware"), rChild));

            WorkItem epic;
            epic.id = QStringLiteral("SYS-EPIC-001");
            epic.workItemType = QStringLiteral("PortfolioEpic");
            epic.summary = QStringLiteral("Power Protection Subsystem");
            QVERIFY(seed.saveWorkItem(QString(), epic));

            WorkItem fwTask;
            fwTask.id = QStringLiteral("FW-TASK-001");
            fwTask.workItemType = QStringLiteral("Task");
            fwTask.parentId = QStringLiteral("SYS-EPIC-001");
            fwTask.summary = QStringLiteral("Implement ADC Comparator ISR");
            QVERIFY(seed.saveWorkItem(QStringLiteral("subprojects/firmware"), fwTask));

            TestSuite suite;
            suite.id = QStringLiteral("FW-TSUITE-001");
            suite.title = QStringLiteral("Protection Bench Suite");
            QVERIFY(seed.saveTestSuite(QStringLiteral("subprojects/firmware"), suite));

            TestCase tc;
            tc.id = QStringLiteral("FW-TC-001");
            tc.suiteId = suite.id;
            tc.title = QStringLiteral("Verify 50 A Overcurrent Trip");
            tc.steps.append({1, QStringLiteral("Inject 52 A pulse"), QStringLiteral("52 A"), QStringLiteral("Contactor opens < 10 ms")});
            QVERIFY(seed.saveTestCase(QStringLiteral("subprojects/firmware"), tc));
            QVERIFY(seed.addLink(tc.id, rChild.id, QStringLiteral("verifies")));

            TestBuild b1;
            b1.id = QStringLiteral("SYS-BLD-001");
            b1.name = QStringLiteral("Proto v0.1");
            b1.releaseDate = QStringLiteral("2026-12-24");
            b1.hardwareRev = QStringLiteral("Rev A");
            b1.firmwareRev = QStringLiteral("0.1.0");
            QVERIFY(seed.saveTestBuild(QString(), b1));

            TestPlan plan;
            plan.id = QStringLiteral("SYS-TPLAN-001");
            plan.title = QStringLiteral("Prototype Qualification Plan");
            plan.buildIds = {b1.id};
            plan.testCaseIds = {tc.id};
            QVERIFY(seed.saveTestPlan(QString(), plan));

            FmeaAnalysis fa;
            fa.id = QStringLiteral("FW-FMEA-001");
            fa.title = QStringLiteral("Firmware Protection DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QStringLiteral("subprojects/firmware"), fa));

            FmeaItem fm;
            fm.id = QStringLiteral("FW-FM-001");
            fm.analysisId = fa.id;
            fm.itemComponent = QStringLiteral("ADC Interrupt");
            fm.functionDesc = QStringLiteral("Sample current sensor");
            fm.failureMode = QStringLiteral("Interrupt masked too long");
            fm.failureCause = QStringLiteral("Critical section priority inversion");
            fm.severity = 9;
            fm.occurrence = 4;
            fm.detection = 5;
            QVERIFY(seed.saveFmeaItem(QStringLiteral("subprojects/firmware"), fm));
        }

        // Launch MainWindow: Projects and Artifact Inspector docks must be hidden on Welcome screen
        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        QApplication::processEvents();

        auto* explorer = win.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
        auto* inspector = win.findChild<QDockWidget*>(QStringLiteral("ArtifactInspectorDock"));
        auto* navBar = win.findChild<QToolBar*>(QStringLiteral("MainToolBar"));
        QVERIFY(explorer != nullptr);
        QVERIFY(inspector != nullptr);
        QVERIFY(navBar != nullptr);
        QVERIFY2(!explorer->isVisible(), "ProjectExplorerDock should be hidden before a project is opened");
        QVERIFY2(!inspector->isVisible(), "ArtifactInspectorDock should be hidden before a project is opened");
        QVERIFY2(!navBar->isVisible(), "MainToolBar should be hidden before a project is opened");

        // Open the workspace: docks and navigation toolbar must automatically become visible
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        // 1. Verify BOTH docks and toolbar are now visible and ProjectExplorerDock NEVER collapses below 250px
        QVERIFY2(explorer->isVisible(), "ProjectExplorerDock should open automatically when a project is opened");
        QVERIFY2(inspector->isVisible(), "ArtifactInspectorDock should open automatically when a project is opened");
        QVERIFY2(navBar->isVisible(), "MainToolBar should open automatically when a project is opened");
        QVERIFY2(explorer->width() >= 250, qPrintable(QStringLiteral("Explorer width was %1").arg(explorer->width())));
        QVERIFY2(inspector->width() >= 290, qPrintable(QStringLiteral("Inspector width was %1").arg(inspector->width())));

        // 2. Verify RequirementsView uses single left tree + DOORS-style module grid with 1.1 hierarchy roll-up
        auto* reqView = win.findChild<RequirementsView*>();
        QVERIFY(reqView != nullptr);
        reqView->setProject(QString());
        const auto reqTrees = reqView->findChildren<QTreeWidget*>();
        QCOMPARE(reqTrees.size(), 2); // 1 unified left nav tree + 1 DOORS module grid (no duplicate outline tree!)
        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        QVERIFY(doorsGrid != nullptr);
        QVERIFY2(doorsGrid->topLevelItemCount() == 1,
                 qPrintable(QStringLiteral("Expected 1 top-level req, got %1").arg(doorsGrid->topLevelItemCount())));
        QVERIFY2(doorsGrid->topLevelItem(0)->childCount() == 1,
                 qPrintable(QStringLiteral("Top item text0='%1' text1='%2' childCount=%3")
                                .arg(doorsGrid->topLevelItem(0)->text(0),
                                     doorsGrid->topLevelItem(0)->text(1))
                                .arg(doorsGrid->topLevelItem(0)->childCount())));
        QVERIFY(!doorsGrid->topLevelItem(0)->child(0)->text(1).startsWith(QStringLiteral("1.1")));
        QCOMPARE(doorsGrid->topLevelItem(0)->child(0)->text(0), QStringLiteral("FW-REQ-001"));
        QCOMPARE(doorsGrid->topLevelItem(0)->text(1), QStringLiteral("The system SHALL trip within 10 ms above 50 A."));
        QCOMPARE(doorsGrid->topLevelItem(0)->child(0)->text(1), QStringLiteral("The firmware ISR SHALL react within 100 us."));

        // 3. Verify TasksView rolls up Firmware child task nested under Root Epic in Tree
        auto* tasksView = win.findChild<TasksView*>();
        QVERIFY(tasksView != nullptr);
        tasksView->setProject(QString());
        auto* taskTree = tasksView->findChild<QTreeWidget*>();
        QVERIFY(taskTree != nullptr);
        QCOMPARE(taskTree->topLevelItemCount(), 1); // SYS-EPIC-001 at top
        QCOMPARE(taskTree->topLevelItem(0)->childCount(), 1); // FW-TASK-001 nested underneath!

        // 4. Verify FmeaView hierarchical tree rolls up Component -> Failure Mode (Suites live in OutlineDock)
        auto* fmeaView = win.findChild<FmeaView*>();
        QVERIFY(fmeaView != nullptr);
        fmeaView->setProject(QString());
        auto* fmeaTree = findFmeaModesTree(fmeaView);
        QVERIFY(fmeaTree != nullptr);
        QCOMPARE(fmeaTree->topLevelItemCount(), 1); // Component ADC Interrupt (no Suite rows in table)
        QCOMPARE(fmeaTree->topLevelItem(0)->data(0, Qt::UserRole + 4).toString(), QStringLiteral("component"));
        QCOMPARE(fmeaTree->topLevelItem(0)->childCount(), 1); // FW-FM-001
        QCOMPARE(fmeaTree->topLevelItem(0)->child(0)->text(0), QStringLiteral("FW-FM-001"));

        // 5. Verify Dedicated ArtifactEditorWidget opens as first-class ArtifactEditorDocks for all 4 artifact types
        emit tasksView->requestOpenArtifactEditor(QStringLiteral("FW-TASK-001"));
        emit reqView->requestOpenArtifactEditor(QStringLiteral("FW-REQ-001"));
        emit fmeaView->requestOpenArtifactEditor(QStringLiteral("FW-FM-001"));
        auto* testsView = win.findChild<TestsView*>();
        QVERIFY(testsView != nullptr);
        testsView->setProject(QString());
        emit testsView->requestOpenArtifactEditor(QStringLiteral("FW-TC-001"));
        QApplication::processEvents();

        auto* workspaceDock = win.findChild<QDockWidget*>(QStringLiteral("WorkspaceDock"));
        auto* stack = win.findChild<QStackedWidget*>(QStringLiteral("WorkspaceCenterStack"));
        QVERIFY(workspaceDock != nullptr);
        QVERIFY(stack != nullptr);
        QCOMPARE(win.openEditorCount(), 4); // 4 dedicated artifact editor docks
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_FW-TASK-001")) != nullptr);
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_FW-REQ-001")) != nullptr);
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_FW-FM-001")) != nullptr);
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_FW-TC-001")) != nullptr);
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("FW-TC-001"));

        const QString dumpDir = qEnvironmentVariable("PLM_DUMP_SCREENSHOTS");
        if (!dumpDir.isEmpty()) {
            QDir().mkpath(dumpDir);
            inspector->hide();
            workspaceDock->show();
            workspaceDock->raise();
            if (stack) {
                const QStringList names = {
                    QStringLiteral("00_welcome"), QStringLiteral("01_dashboard"), QStringLiteral("02_lifecycle"),
                    QStringLiteral("03_tasks"), QStringLiteral("04_requirements"), QStringLiteral("05_tests"),
                    QStringLiteral("06_fmea"), QStringLiteral("07_wiki")
                };
                for (int i = 1; i < stack->count() && i < names.size(); ++i) {
                    stack->setCurrentIndex(i);
                    QApplication::processEvents();
                    win.grab().save(dumpDir + QLatin1Char('/') + names[i] + QStringLiteral(".png"));
                }
                // Also capture Tests sub-tabs
                stack->setCurrentIndex(5);
                if (auto* tTabs = testsView->findChild<QTabWidget*>()) {
                    for (int t = 0; t < tTabs->count(); ++t) {
                        tTabs->setCurrentIndex(t);
                        QApplication::processEvents();
                        win.grab().save(dumpDir + QStringLiteral("/05_tests_tab%1.png").arg(t));
                    }
                }
                // Also capture Tasks & Kanban pages
                stack->setCurrentIndex(3);
                if (auto* wPages = tasksView->findChild<QStackedWidget*>(QStringLiteral("TasksPagesStack"))) {
                    for (int t = 0; t < wPages->count(); ++t) {
                        wPages->setCurrentIndex(t);
                        QApplication::processEvents();
                        win.grab().save(dumpDir + QStringLiteral("/03_tasks_tab%1.png").arg(t));
                    }
                }
            }
            // Capture Task editor & TestCase editor
            if (auto* dTask = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_FW-TASK-001"))) {
                dTask->show();
                dTask->raise();
                QApplication::processEvents();
                win.grab().save(dumpDir + QStringLiteral("/08_editor_task.png"));
            }
            if (auto* dTc = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_FW-TC-001"))) {
                dTc->show();
                dTc->raise();
                QApplication::processEvents();
                win.grab().save(dumpDir + QStringLiteral("/09_editor_testcase.png"));
            }

            // Capture Structured Side Inspector open on Requirements view
            workspaceDock->show();
            workspaceDock->raise();
            if (stack) stack->setCurrentIndex(4);
            inspector->show();
            emit reqView->artifactSelected(QStringLiteral("FW-REQ-001"));
            QApplication::processEvents();
            win.grab().save(dumpDir + QStringLiteral("/10_inspector_structured.png"));
        }
    }

    void settingsDialogPersistenceRestoreAndLiveApply() {
        QStandardPaths::setTestModeEnabled(true);
        AppSettings::resetToDefaults();
        QCOMPARE(AppSettings::reqDisplayMode(), QStringLiteral("statement"));
        QCOMPARE(AppSettings::reqNumberingMode(), QStringLiteral("headings"));
        QCOMPARE(AppSettings::tableRowHeight(), 22);
        QCOMPARE(AppSettings::branchLineStyle(), QStringLiteral("dotted"));
        QCOMPARE(AppSettings::hierarchyBandStyle(), QStringLiteral("classic_gray"));
        QVERIFY(AppSettings::hierarchyBandShading());
        QVERIFY(AppSettings::hierarchyBeveledHeaders());
        QVERIFY(AppSettings::hierarchySteppedHeight());
        QVERIFY(AppSettings::hierarchyUnbrokenGroupRows());
        QVERIFY(AppSettings::hierarchyShowRollups());
        QVERIFY(AppSettings::editorReadOnlyDefault());
        QCOMPARE(AppSettings::reqHierarchyColumn(), QStringLiteral("title"));
        QCOMPARE(AppSettings::tasksHierarchyColumn(), QStringLiteral("title"));
        QCOMPARE(AppSettings::fmeaHierarchyColumn(), QStringLiteral("title"));
        QCOMPARE(AppSettings::testsHierarchyColumn(), QStringLiteral("title"));
        QVERIFY(AppSettings::reqBoldHeadings());
        QVERIFY(AppSettings::tasksBoldParents());
        QVERIFY(AppSettings::fmeaBoldHeaders());
        QVERIFY(AppSettings::testsBoldSuites());

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Settings Test"), QStringLiteral("SET"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            Requirement r;
            r.id = QStringLiteral("SET-REQ-001");
            r.title = QStringLiteral("Input Voltage Range");
            r.statement = QStringLiteral("The unit SHALL operate from 18 V to 36 V DC.");
            QVERIFY(seed.saveRequirement(QString(), r));
        }

        MainWindow win;
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* reqView = win.findChild<RequirementsView*>();
        QVERIFY(reqView != nullptr);
        reqView->setProject(QString());
        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        QVERIFY(doorsGrid != nullptr);
        QCOMPARE(doorsGrid->topLevelItemCount(), 1);
        QCOMPARE(doorsGrid->topLevelItem(0)->text(1), QStringLiteral("The unit SHALL operate from 18 V to 36 V DC."));

        // Open artifact editor and verify IBM ELM-style header (without obsolete Artifact Overview box)
        emit reqView->requestOpenArtifactEditor(QStringLiteral("SET-REQ-001"));
        QApplication::processEvents();
        auto* editor = win.findChild<ArtifactEditorWidget*>();
        QVERIFY(editor != nullptr);
        for (auto* gb : editor->findChildren<QGroupBox*>()) {
            QVERIFY(gb->title() != QStringLiteral("Artifact Overview"));
        }
        auto* headerId = editor->findChild<QLabel*>(QStringLiteral("ArtifactHeaderId"));
        auto* headerTitle = editor->findChild<QLabel*>(QStringLiteral("ArtifactHeaderTitle"));
        QVERIFY(headerId != nullptr);
        QVERIFY(headerTitle != nullptr);
        QVERIFY(headerId->text().contains(QStringLiteral("SET-REQ-001")));
        QVERIFY(headerTitle->text().contains(QStringLiteral("Input Voltage Range")));

        // Exercise SettingsDialog categories, Apply, and Restore Defaults
        SettingsDialog dlg(&win);
        int appliedCount = 0;
        QObject::connect(&dlg, &SettingsDialog::settingsApplied, &win, [&]() {
            ++appliedCount;
            win.applyAllSettings();
        });

        auto* catList = dlg.findChild<QListWidget*>();
        auto* pageStack = dlg.findChild<QStackedWidget*>();
        QVERIFY(catList != nullptr);
        QVERIFY(pageStack != nullptr);
        QCOMPARE(catList->count(), 8);
        QCOMPARE(pageStack->count(), 8);

        // Switch through all 8 categories
        for (int i = 0; i < 8; ++i) {
            catList->setCurrentRow(i);
            QCOMPARE(pageStack->currentIndex(), i);
        }

        // Modify settings via combos/checkboxes inside dialog and click Apply
        catList->setCurrentRow(1); // Requirements
        auto combos = dlg.findChildren<QComboBox*>();
        QComboBox* reqDisplayCombo = nullptr;
        for (auto* cb : combos) {
            if (cb->findData(QStringLiteral("title_statement")) >= 0) {
                reqDisplayCombo = cb;
                break;
            }
        }
        QVERIFY(reqDisplayCombo != nullptr);
        reqDisplayCombo->setCurrentIndex(reqDisplayCombo->findData(QStringLiteral("title_statement")));

        auto* buttonBox = dlg.findChild<QDialogButtonBox*>();
        QVERIFY(buttonBox != nullptr);
        QVERIFY(buttonBox->button(QDialogButtonBox::Apply) == nullptr);
        auto* okBtn = buttonBox->button(QDialogButtonBox::Ok);
        QVERIFY(okBtn != nullptr);
        okBtn->click();
        QCOMPARE(appliedCount, 1);
        QCOMPARE(AppSettings::reqDisplayMode(), QStringLiteral("title_statement"));
        QCOMPARE(doorsGrid->topLevelItem(0)->text(1),
                 QStringLiteral("Input Voltage Range — The unit SHALL operate from 18 V to 36 V DC."));

        // Test "title" mode
        reqDisplayCombo->setCurrentIndex(reqDisplayCombo->findData(QStringLiteral("title")));
        okBtn->click();
        QCOMPARE(doorsGrid->topLevelItem(0)->text(1), QStringLiteral("Input Voltage Range"));

        // Test per-tab hierarchy column & bold header settings live-apply and Restore Defaults
        AppSettings::setReqHierarchyColumn(QStringLiteral("id"));
        AppSettings::setReqBoldHeadings(false);
        AppSettings::setTasksBoldParents(false);
        AppSettings::setFmeaBoldHeaders(false);
        AppSettings::setTestsColorizeResults(false);
        AppSettings::setScheduleHierarchyColumn(QStringLiteral("id"));
        AppSettings::setMilestonesHierarchyColumn(QStringLiteral("id"));
        win.applyAllSettings();
        QCOMPARE(doorsGrid->treePosition(), 0);
        QVERIFY(!AppSettings::reqBoldHeadings());

        // Test new Trees & Tables hierarchy controls in SettingsDialog
        auto* branchCombo = dlg.findChild<QComboBox*>(QStringLiteral("SettingsBranchStyleCombo"));
        auto* bandStyleCombo = dlg.findChild<QComboBox*>(QStringLiteral("SettingsHierarchyBandStyleCombo"));
        auto* bandShadingCheck = dlg.findChild<QCheckBox*>(QStringLiteral("SettingsHierarchyBandShadingCheck"));
        auto* bevelCheck = dlg.findChild<QCheckBox*>(QStringLiteral("SettingsHierarchyBeveledHeadersCheck"));
        auto* steppedCheck = dlg.findChild<QCheckBox*>(QStringLiteral("SettingsHierarchySteppedHeightCheck"));
        auto* unbrokenCheck = dlg.findChild<QCheckBox*>(QStringLiteral("SettingsHierarchyUnbrokenGroupsCheck"));
        auto* rollupsCheck = dlg.findChild<QCheckBox*>(QStringLiteral("SettingsHierarchyShowRollupsCheck"));
        QVERIFY(branchCombo && bandStyleCombo && bandShadingCheck && bevelCheck && steppedCheck && unbrokenCheck && rollupsCheck);
        QCOMPARE(branchCombo->currentData().toString(), QStringLiteral("dotted"));
        QCOMPARE(bandStyleCombo->currentData().toString(), QStringLiteral("classic_gray"));
        QVERIFY(bandStyleCombo->isEnabled());

        bandShadingCheck->setChecked(false);
        QVERIFY(!bandStyleCombo->isEnabled());
        bandShadingCheck->setChecked(true);
        QVERIFY(bandStyleCombo->isEnabled());

        branchCombo->setCurrentIndex(branchCombo->findData(QStringLiteral("modern")));
        bandStyleCombo->setCurrentIndex(bandStyleCombo->findData(QStringLiteral("classic_steel")));
        bevelCheck->setChecked(false);
        steppedCheck->setChecked(false);
        unbrokenCheck->setChecked(false);
        rollupsCheck->setChecked(false);
        okBtn->click();
        QCOMPARE(AppSettings::branchLineStyle(), QStringLiteral("modern"));
        QCOMPARE(AppSettings::hierarchyBandStyle(), QStringLiteral("classic_steel"));
        QVERIFY(!AppSettings::hierarchyBeveledHeaders());
        QVERIFY(!AppSettings::hierarchySteppedHeight());
        QVERIFY(!AppSettings::hierarchyUnbrokenGroupRows());
        QVERIFY(!AppSettings::hierarchyShowRollups());

        // Test Restore Defaults + OK
        auto* restoreBtn = buttonBox->button(QDialogButtonBox::RestoreDefaults);
        QVERIFY(restoreBtn != nullptr);
        restoreBtn->click();
        okBtn->click();
        QCOMPARE(AppSettings::branchLineStyle(), QStringLiteral("dotted"));
        QCOMPARE(AppSettings::hierarchyBandStyle(), QStringLiteral("classic_gray"));
        QVERIFY(AppSettings::hierarchyBandShading());
        QVERIFY(AppSettings::hierarchyBeveledHeaders());
        QVERIFY(AppSettings::hierarchySteppedHeight());
        QVERIFY(AppSettings::hierarchyUnbrokenGroupRows());
        QVERIFY(AppSettings::hierarchyShowRollups());
        QCOMPARE(AppSettings::reqDisplayMode(), QStringLiteral("statement"));
        QCOMPARE(AppSettings::reqHierarchyColumn(), QStringLiteral("title"));
        QCOMPARE(doorsGrid->treePosition(), 1);
        QVERIFY(AppSettings::reqBoldHeadings());
        QVERIFY(AppSettings::tasksBoldParents());
        QVERIFY(AppSettings::fmeaBoldHeaders());
        QVERIFY(AppSettings::testsColorizeResults());
        QCOMPARE(AppSettings::scheduleHierarchyColumn(), QStringLiteral("title"));
        QCOMPARE(AppSettings::milestonesHierarchyColumn(), QStringLiteral("title"));
        QCOMPARE(doorsGrid->topLevelItem(0)->text(1), QStringLiteral("The unit SHALL operate from 18 V to 36 V DC."));

        AppSettings::resetToDefaults();
    }

    void fmeaRiskMatrixFlatListModeAndDynamicColumnSearch() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
        QVERIFY(!AppSettings::reqFlatList());
        QVERIFY(!AppSettings::tasksFlatList());
        QVERIFY(!AppSettings::fmeaFlatList());
        QVERIFY(!AppSettings::testsFlatList());

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Matrix & Search"), QStringLiteral("PLM"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            Requirement r1;
            r1.id = QStringLiteral("PLM-REQ-001");
            r1.title = QStringLiteral("Bus Voltage");
            r1.statement = QStringLiteral("Bus voltage SHALL stay within 24V.");
            r1.status = QStringLiteral("Approved");
            r1.safetyLevel = QStringLiteral("ASIL-D");
            QVERIFY(seed.saveRequirement(QString(), r1));

            Requirement r2;
            r2.id = QStringLiteral("PLM-REQ-002");
            r2.parentReqId = r1.id;
            r2.title = QStringLiteral("Ripple Filter");
            r2.statement = QStringLiteral("Ripple SHALL stay below 50mV.");
            r2.status = QStringLiteral("Draft");
            r2.safetyLevel = QStringLiteral("QM");
            QVERIFY(seed.saveRequirement(QString(), r2));

            WorkItem epic;
            epic.id = QStringLiteral("PLM-EPIC-001");
            epic.workItemType = QStringLiteral("Epic");
            epic.summary = QStringLiteral("Power Architecture");
            epic.owner = QStringLiteral("Alice");
            QVERIFY(seed.saveWorkItem(QString(), epic));

            WorkItem task;
            task.id = QStringLiteral("PLM-TASK-001");
            task.workItemType = QStringLiteral("Task");
            task.parentId = epic.id;
            task.summary = QStringLiteral("Size input inductors");
            task.owner = QStringLiteral("Bob");
            QVERIFY(seed.saveWorkItem(QString(), task));

            TestSuite suite;
            suite.id = QStringLiteral("PLM-TSUITE-001");
            suite.title = QStringLiteral("Power Bench");
            QVERIFY(seed.saveTestSuite(QString(), suite));

            TestCase tc;
            tc.id = QStringLiteral("PLM-TC-001");
            tc.suiteId = suite.id;
            tc.title = QStringLiteral("Ripple Under Load");
            tc.importance = QStringLiteral("Critical");
            tc.status = QStringLiteral("Ready");
            QVERIFY(seed.saveTestCase(QString(), tc));

            TestPlan tp;
            tp.id = QStringLiteral("PLM-TPLAN-001");
            tp.title = QStringLiteral("EVT Bench Plan");
            tp.milestoneId = QStringLiteral("MS-EVT");
            tp.testCaseIds = {tc.id};
            QVERIFY(seed.saveTestPlan(QString(), tp));

            FmeaAnalysis fa;
            fa.id = QStringLiteral("PLM-FMEA-001");
            fa.title = QStringLiteral("Power DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QString(), fa));

            FmeaItem fm1;
            fm1.id = QStringLiteral("PLM-FM-001");
            fm1.analysisId = fa.id;
            fm1.itemComponent = QStringLiteral("MOSFET");
            fm1.failureMode = QStringLiteral("Gate short");
            fm1.failureCause = QStringLiteral("ESD spike");
            fm1.severity = 9;
            fm1.occurrence = 6;
            fm1.detection = 4;
            fm1.postSeverity = 9;
            fm1.postOccurrence = 2;
            fm1.postDetection = 3;
            QVERIFY(seed.saveFmeaItem(QString(), fm1));

            FmeaItem fm2;
            fm2.id = QStringLiteral("PLM-FM-002");
            fm2.analysisId = fa.id;
            fm2.itemComponent = QStringLiteral("Capacitor");
            fm2.failureMode = QStringLiteral("Electrolyte dry-out");
            fm2.failureCause = QStringLiteral("Thermal aging");
            fm2.severity = 4;
            fm2.occurrence = 3;
            fm2.detection = 5;
            QVERIFY(seed.saveFmeaItem(QString(), fm2));
        }

        MainWindow win;
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* reqView = win.findChild<RequirementsView*>();
        auto* tasksView = win.findChild<TasksView*>();
        auto* fmeaView = win.findChild<FmeaView*>();
        auto* testsView = win.findChild<TestsView*>();
        QVERIFY(reqView && tasksView && fmeaView && testsView);
        reqView->setProject(QString());
        tasksView->setProject(QString());
        fmeaView->setProject(QString());
        testsView->setProject(QString());

        // -----------------------------------------------------------------
        // 1. Verify FMEA 2-Tab Unified Layout & Risk Matrix (S x O)
        // -----------------------------------------------------------------
        auto* fmeaTabs = fmeaView->findChild<QTabWidget*>();
        QVERIFY(fmeaTabs != nullptr);
        QCOMPARE(fmeaTabs->count(), 2);
        QCOMPARE(fmeaTabs->tabText(0), QStringLiteral("Failure Modes && Mitigations (Table)"));
        QCOMPARE(fmeaTabs->tabText(1), QStringLiteral("Risk Matrix (S × O)"));

        auto* matrixTable = fmeaView->findChild<QTableWidget*>(QStringLiteral("FmeaRiskMatrixTable"));
        auto* matrixList = fmeaView->findChild<QListWidget*>(QStringLiteral("FmeaRiskMatrixList"));
        QVERIFY(matrixTable != nullptr);
        QVERIFY(matrixList != nullptr);
        QCOMPARE(matrixTable->rowCount(), 10);
        QCOMPARE(matrixTable->columnCount(), 10);
        QCOMPARE(matrixTable->verticalHeaderItem(0)->text(), QStringLiteral("S=10"));
        QCOMPARE(matrixTable->verticalHeaderItem(9)->text(), QStringLiteral("S=1"));
        QCOMPARE(matrixTable->horizontalHeaderItem(0)->text(), QStringLiteral("O=1"));
        QCOMPARE(matrixTable->horizontalHeaderItem(9)->text(), QStringLiteral("O=10"));

        // fm1 is (S=9, O=6) -> row = 10 - 9 = 1, col = 6 - 1 = 5
        QVERIFY(matrixTable->item(1, 5)->text().contains(QStringLiteral("PLM-FM-001")));
        QCOMPARE(matrixTable->item(1, 5)->background().color(), QColor(255, 179, 179));

        // Click occupied cell (1, 5) -> matrixList shows PLM-FM-001
        matrixTable->setCurrentCell(1, 5);
        QApplication::processEvents();
        QCOMPARE(matrixList->count(), 1);
        QCOMPARE(matrixList->item(0)->data(Qt::UserRole).toString(), QStringLiteral("PLM-FM-001"));

        QSignalSpy selSpy(fmeaView, &FmeaView::artifactSelected);
        QSignalSpy openSpy(fmeaView, &FmeaView::requestOpenArtifactEditor);
        emit matrixList->itemClicked(matrixList->item(0));
        QCOMPARE(selSpy.count(), 1);
        QCOMPARE(selSpy.takeFirst().at(0).toString(), QStringLiteral("PLM-FM-001"));
        emit matrixList->itemDoubleClicked(matrixList->item(0));
        QCOMPARE(openSpy.count(), 1);
        QCOMPARE(openSpy.takeFirst().at(0).toString(), QStringLiteral("PLM-FM-001"));

        // Switch to Residual Risk -> fm1 moves to (S=9, O=2) -> row 1, col 1
        QRadioButton* residualRadio = nullptr;
        for (auto* rb : fmeaView->findChildren<QRadioButton*>()) {
            if (rb->text().contains(QStringLiteral("Residual"))) {
                residualRadio = rb;
                break;
            }
        }
        QVERIFY(residualRadio != nullptr);
        residualRadio->setChecked(true);
        QApplication::processEvents();
        QVERIFY(matrixTable->item(1, 5)->text().isEmpty());
        QVERIFY(matrixTable->item(1, 1)->text().contains(QStringLiteral("PLM-FM-001")));

        // Filter FMEA by "Capacitor" -> only fm2 remains in matrix (S=4, O=3 -> row 6, col 2)
        auto* fmeaFilterEdit = fmeaView->findChild<QLineEdit*>();
        QVERIFY(fmeaFilterEdit != nullptr);
        fmeaFilterEdit->setText(QStringLiteral("Thermal"));
        QApplication::processEvents();
        QVERIFY(matrixTable->item(1, 1)->text().isEmpty());
        QVERIFY(matrixTable->item(6, 2)->text().contains(QStringLiteral("PLM-FM-002")));
        fmeaFilterEdit->clear();
        QApplication::processEvents();

        // -----------------------------------------------------------------
        // 2. Verify Per-Tab Flat List Mode via SettingsDialog + live apply
        // -----------------------------------------------------------------
        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        auto* taskTree = tasksView->findChild<QTreeWidget*>();
        auto* fmeaTree = findFmeaModesTree(fmeaView);
        auto* specTree = testsView->findChild<QTreeWidget*>(QStringLiteral("TestsSpecTree"));
        QVERIFY(doorsGrid && taskTree && fmeaTree && specTree);

        // Hierarchical defaults + visual hierarchy roles & roll-ups
        QVERIFY(doorsGrid->rootIsDecorated());
        QCOMPARE(doorsGrid->topLevelItemCount(), 1);
        QVERIFY(taskTree->rootIsDecorated());
        QCOMPARE(taskTree->topLevelItemCount(), 1);
        QVERIFY(taskTree->topLevelItem(0)->text(1).contains(QStringLiteral("[0/1]")));
        QCOMPARE(taskTree->topLevelItem(0)->data(0, kHierarchyLevelRole).toInt(), 0);
        QVERIFY(fmeaTree->rootIsDecorated());
        QCOMPARE(fmeaTree->topLevelItemCount(), 2); // 2 components (no Suite rows in FMEA table)
        QCOMPARE(fmeaTree->topLevelItem(0)->data(0, kHierarchyLevelRole).toInt(), 0);
        QCOMPARE(fmeaTree->topLevelItem(0)->text(0), QStringLiteral("1"));
        QCOMPARE(fmeaTree->topLevelItem(0)->text(6), QStringLiteral("1 mode"));
        QCOMPARE(fmeaTree->topLevelItem(0)->text(7), QStringLiteral("9"));
        QCOMPARE(fmeaTree->topLevelItem(0)->text(8), QStringLiteral("6"));
        QCOMPARE(fmeaTree->topLevelItem(0)->text(9), QStringLiteral("4"));
        QCOMPARE(fmeaTree->topLevelItem(0)->text(10), QStringLiteral("max 216"));
        QCOMPARE(fmeaTree->topLevelItem(0)->text(11), QStringLiteral("High"));
        QCOMPARE(fmeaTree->topLevelItem(0)->text(12), QStringLiteral("0/1 Mitigated"));
        QCOMPARE(fmeaTree->topLevelItem(1)->text(0), QStringLiteral("2"));
        QCOMPARE(fmeaTree->topLevelItem(1)->data(0, kHierarchyLevelRole).toInt(), 0);
        QVERIFY(!specTree->rootIsDecorated());
        QCOMPARE(specTree->topLevelItemCount(), 1); // 1 TestCase directly (Suites live in OutlineDock)
        QCOMPARE(specTree->topLevelItem(0)->text(0), QStringLiteral("PLM-TC-001"));

        // Toggle flat checkboxes in SettingsDialog (Req, Tasks, FMEA + Schedule Gantt & Milestones)
        {
            SettingsDialog dlg(&win);
            QObject::connect(&dlg, &SettingsDialog::settingsApplied, &win, &MainWindow::applyAllSettings);
            int flatChecksFound = 0;
            for (auto* cb : dlg.findChildren<QCheckBox*>()) {
                if (cb->text().contains(QStringLiteral("Flatten hierarchy"))) {
                    cb->setChecked(true);
                    ++flatChecksFound;
                }
            }
            QCOMPARE(flatChecksFound, 3);
            auto* schedFlat = dlg.findChild<QCheckBox*>(QStringLiteral("ScheduleFlatListCheck"));
            auto* msFlat = dlg.findChild<QCheckBox*>(QStringLiteral("MilestonesFlatListCheck"));
            QVERIFY(schedFlat != nullptr && msFlat != nullptr);
            schedFlat->setChecked(true);
            msFlat->setChecked(true);
            auto* bb = dlg.findChild<QDialogButtonBox*>();
            QVERIFY(bb != nullptr);
            QVERIFY(bb->button(QDialogButtonBox::Ok) != nullptr);
            bb->button(QDialogButtonBox::Ok)->click();
            QApplication::processEvents();

            QVERIFY(AppSettings::reqFlatList());
            QVERIFY(AppSettings::tasksFlatList());
            QVERIFY(AppSettings::fmeaFlatList());
            QVERIFY(AppSettings::scheduleFlatList());
            QVERIFY(AppSettings::milestonesFlatList());

            QVERIFY(!doorsGrid->rootIsDecorated());
            QCOMPARE(doorsGrid->topLevelItemCount(), 2);
            QVERIFY(!taskTree->rootIsDecorated());
            QCOMPARE(taskTree->topLevelItemCount(), 2);
            QVERIFY(!fmeaTree->rootIsDecorated());
            QCOMPARE(fmeaTree->topLevelItemCount(), 2); // 2 FMEA items directly!
            QVERIFY(!specTree->rootIsDecorated());
            QCOMPARE(specTree->topLevelItemCount(), 1); // 1 TestCase directly (no suite node)
            QCOMPARE(specTree->topLevelItem(0)->text(0), QStringLiteral("PLM-TC-001"));

            // Restore defaults resets flat mode back to hierarchical
            bb->button(QDialogButtonBox::RestoreDefaults)->click();
            bb->button(QDialogButtonBox::Ok)->click();
            QApplication::processEvents();
            QVERIFY(!AppSettings::scheduleFlatList());
            QVERIFY(!AppSettings::milestonesFlatList());
            QVERIFY(!AppSettings::reqFlatList());
            QVERIFY(doorsGrid->rootIsDecorated());
            QCOMPARE(doorsGrid->topLevelItemCount(), 1);
            QVERIFY(fmeaTree->rootIsDecorated());
            QCOMPARE(fmeaTree->topLevelItemCount(), 2); // 2 Component group rows restored
        }

        // Toggle parent roll-up summaries off and verify FMEA and Tasks hide computed roll-ups
        AppSettings::setHierarchyShowRollups(false);
        win.applyAllSettings();
        QApplication::processEvents();
        QCOMPARE(fmeaTree->topLevelItem(0)->text(6), QString());
        QCOMPARE(fmeaTree->topLevelItem(0)->text(10), QString());
        QVERIFY(!taskTree->topLevelItem(0)->text(1).contains(QStringLiteral("[0/1]")));
        AppSettings::setHierarchyShowRollups(true);
        win.applyAllSettings();
        QApplication::processEvents();
        QCOMPARE(fmeaTree->topLevelItem(0)->text(6), QStringLiteral("1 mode"));
        QVERIFY(taskTree->topLevelItem(0)->text(1).contains(QStringLiteral("[0/1]")));

        // -----------------------------------------------------------------
        // 3. Verify Dynamic Search Field Selector Synced to Visible Columns
        // -----------------------------------------------------------------
        auto* reqColHelper = reqView->findChild<ConfigurableColumnsHelper*>();
        QVERIFY(reqColHelper != nullptr);
        QComboBox* reqFieldCombo = nullptr;
        for (auto* cb : reqView->findChildren<QComboBox*>()) {
            if (cb->findData(-1) >= 0) {
                reqFieldCombo = cb;
                break;
            }
        }
        QVERIFY(reqFieldCombo != nullptr);
        // Default visible columns in RequirementsView: 0..4 + Type (10) + Tags (11) => 1 ("All Visible") + 7 = 8 items
        QCOMPARE(reqFieldCombo->count(), 8);
        QCOMPARE(reqFieldCombo->itemData(0).toInt(), -1);
        QVERIFY(reqFieldCombo->findData(9) < 0); // Safety (col 9) is hidden by default

        // Verify "ASIL-D" doesn't match when Safety column is hidden
        auto* reqFilterEdit = reqView->findChild<QLineEdit*>();
        QVERIFY(reqFilterEdit != nullptr);
        reqFilterEdit->setText(QStringLiteral("ASIL-D"));
        QApplication::processEvents();
        QCOMPARE(doorsGrid->topLevelItemCount(), 0);

        // Reveal Safety column (col 9) & emit columnsChanged
        doorsGrid->header()->setSectionHidden(9, false);
        emit reqColHelper->columnsChanged();
        QApplication::processEvents();
        QVERIFY(reqFieldCombo->findData(9) >= 0);
        // Now "All Visible Columns" matches "ASIL-D"!
        QCOMPARE(doorsGrid->topLevelItemCount(), 1);

        // Select Safety column specifically -> "Bus" should NOT match Safety, "ASIL-D" SHOULD match
        reqFieldCombo->setCurrentIndex(reqFieldCombo->findData(9));
        reqFilterEdit->setText(QStringLiteral("Bus"));
        QApplication::processEvents();
        QCOMPARE(doorsGrid->topLevelItemCount(), 0);
        reqFilterEdit->setText(QStringLiteral("ASIL-D"));
        QApplication::processEvents();
        QCOMPARE(doorsGrid->topLevelItemCount(), 1);
        reqFilterEdit->clear();

        // Verify TestsView has ZERO inner QTabWidget and dynamic field combo matches Unified table
        QVERIFY(testsView->findChild<QTabWidget*>() == nullptr);
        QVERIFY(testsView->findChild<QPushButton*>(QStringLiteral("TestsUncoveredFilterBtn")) == nullptr);
        QComboBox* testsFieldCombo = nullptr;
        for (auto* cb : testsView->findChildren<QComboBox*>()) {
            if (cb->findData(-1) >= 0) {
                testsFieldCombo = cb;
                break;
            }
        }
        QVERIFY(testsFieldCombo != nullptr);
        // Unified Test Library & Execution table: All Visible + 9 default visible cols
        QCOMPARE(testsFieldCombo->count(), 10);

        auto* mainSplit = testsView->findChild<QSplitter*>(QStringLiteral("TestsMainSplitter"));
        QVERIFY(mainSplit != nullptr);

        // -----------------------------------------------------------------
        // 4. Verify Floating Filter Window (DOORS style default) & Live Toggle to Inline
        // -----------------------------------------------------------------
        QVERIFY(AppSettings::floatingFilters());
        auto* reqFilterBar = reqView->findChild<CustomFilterBar*>();
        auto* testsFilterBar = testsView->findChild<CustomFilterBar*>();
        QVERIFY(reqFilterBar && testsFilterBar);

        // Opening Filters in default floating mode opens a Qt::Dialog (floats cleanly on i3wm)
        QVERIFY(testsFilterBar->toggleButton()->text().isEmpty());
        QVERIFY(!testsFilterBar->toggleButton()->icon().isNull());
        testsFilterBar->toggleButton()->setChecked(true);
        QApplication::processEvents();
        QVERIFY(testsFilterBar->floatingDialog() != nullptr);
        QCOMPARE(testsFilterBar->floatingDialog()->windowType(), Qt::Dialog);
        QVERIFY(testsFilterBar->floatingDialog()->isVisible());
        QVERIFY(!testsFilterBar->isVisible());

        // Disable floating filters in SettingsDialog -> live-switches all modules to inline mode
        {
            SettingsDialog dlg(&win);
            QObject::connect(&dlg, &SettingsDialog::settingsApplied, &win, &MainWindow::applyAllSettings);
            bool foundCheck = false;
            for (auto* cb : dlg.findChildren<QCheckBox*>()) {
                if (cb->text().contains(QStringLiteral("floating window"))) {
                    QVERIFY(cb->isChecked());
                    cb->setChecked(false);
                    foundCheck = true;
                    break;
                }
            }
            QVERIFY(foundCheck);
            auto* bb = dlg.findChild<QDialogButtonBox*>();
            QVERIFY(bb != nullptr);
            QVERIFY(bb->button(QDialogButtonBox::Ok) != nullptr);
            bb->button(QDialogButtonBox::Ok)->click();
            QApplication::processEvents();

            QVERIFY(!AppSettings::floatingFilters());
            QVERIFY(!testsFilterBar->floatingDialog()->isVisible());
            QVERIFY(testsFilterBar->toggleButton()->isChecked());
            QVERIFY(!testsFilterBar->isHidden());

            // Restore defaults brings back floating mode cleanly
            bb->button(QDialogButtonBox::RestoreDefaults)->click();
            bb->button(QDialogButtonBox::Ok)->click();
            QApplication::processEvents();
            QVERIFY(AppSettings::floatingFilters());
            QVERIFY(testsFilterBar->floatingDialog()->isVisible());
            QVERIFY(testsFilterBar->isHidden());
            testsFilterBar->toggleButton()->setChecked(false);
            QApplication::processEvents();
            QVERIFY(!testsFilterBar->floatingDialog()->isVisible());
        }

        AppSettings::resetToDefaults();
    }

    void traceabilityGraphHistoryAndSuspectDiffWorkflow() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Trace Test"), QStringLiteral("TRC"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            Requirement req;
            req.id = QStringLiteral("TRC-REQ-001");
            req.title = QStringLiteral("Thermal Shutdown Limit");
            req.statement = QStringLiteral("The controller SHALL shut down above 85 C.");
            req.status = QStringLiteral("Approved");
            req.verificationMethods = {QStringLiteral("Test")};
            QVERIFY(seed.saveRequirement(QString(), req));

            TestSuite suite;
            suite.id = QStringLiteral("TRC-TSUITE-001");
            suite.title = QStringLiteral("Thermal Suite");
            QVERIFY(seed.saveTestSuite(QString(), suite));

            TestCase tc;
            tc.id = QStringLiteral("TRC-TC-001");
            tc.suiteId = suite.id;
            tc.title = QStringLiteral("Verify 85 C Thermal Shutdown");
            tc.steps.append({1, QStringLiteral("Heat board to 88 C"), QStringLiteral("88 C"), QStringLiteral("Outputs disable")});
            QVERIFY(seed.saveTestCase(QString(), tc));

            QVERIFY(seed.addLink(tc.id, req.id, QStringLiteral("verifies")));
            // Add reciprocal mirror link to verify canonical mirror deduplication
            QVERIFY(seed.addLink(req.id, tc.id, QStringLiteral("verified_by")));

            // Add a subproject with a Wiki page referencing TRC-REQ-001 to verify clean Wiki display IDs
            auto daqCfg = makeDefaultProjectConfig(QStringLiteral("Data Acquisition (DAQ)"), QStringLiteral("DAQ"), QStringLiteral("generic"));
            QVERIFY(seed.createSubproject(QString(), QStringLiteral("daq"), daqCfg));
            WikiPage daqPage;
            daqPage.relativePath = QStringLiteral("index.md");
            daqPage.title = QStringLiteral("DAQ Thermal Overview");
            daqPage.content = QStringLiteral("# DAQ Thermal Overview\n\nSee [[TRC-REQ-001]] for thermal limits.\n");
            QVERIFY(seed.saveWikiPage(QStringLiteral("subprojects/daq"), daqPage));
        }

        // Direct unit assertions on formatArtifactDisplayId
        QCOMPARE(formatArtifactDisplayId(QStringLiteral("subprojects/daq/WIKI:index.md"),
                                         ArtifactType::WikiPage,
                                         QStringLiteral("Data Acquisition (DAQ) [DAQ]"),
                                         QStringLiteral("subprojects/daq")),
                 QStringLiteral("DAQ-WIKI:index"));
        QCOMPARE(formatArtifactDisplayId(QStringLiteral("subprojects/avionics/WIKI:arch/overview.md"),
                                         ArtifactType::WikiPage),
                 QStringLiteral("AVIONICS-WIKI:arch/overview"));
        QCOMPARE(formatArtifactDisplayId(QStringLiteral("WIKI:index.md"),
                                         ArtifactType::WikiPage),
                 QStringLiteral("WIKI:index"));
        QCOMPARE(formatArtifactDisplayId(QStringLiteral("TRC-REQ-001"),
                                         ArtifactType::Requirement,
                                         QStringLiteral("Trace Test [TRC]"),
                                         QString()),
                 QStringLiteral("TRC-REQ-001"));

        MainWindow win;
        win.resize(1360, 840);
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        // 1. Switch to TraceabilityView via Go to View action and verify graph loads cleanly
        auto* traceView = win.findChild<TraceabilityView*>();
        QVERIFY(traceView != nullptr);
        auto* traceAct = win.findChild<QAction*>(QStringLiteral("ActionModule_Traceability"));
        QVERIFY(traceAct != nullptr);
        traceAct->trigger();
        QApplication::processEvents();

        auto* globalGraph = traceView->findChild<TraceabilityGraphWidget*>();
        QVERIFY(globalGraph != nullptr);
        QVERIFY(globalGraph->scene() != nullptr);
        QVERIFY(globalGraph->scene()->items().size() >= 2);

        // 2. Open TRC-REQ-001 in ArtifactEditorWidget, edit Title & Statement, and save
        auto* reqView = win.findChild<RequirementsView*>();
        QVERIFY(reqView != nullptr);
        emit reqView->requestOpenArtifactEditor(QStringLiteral("TRC-REQ-001"));
        QApplication::processEvents();

        ArtifactEditorWidget* reqEditor = nullptr;
        for (auto* ed : win.findChildren<ArtifactEditorWidget*>()) {
            if (ed->artifactId() == QStringLiteral("TRC-REQ-001")) {
                reqEditor = ed;
                break;
            }
        }
        QVERIFY(reqEditor != nullptr);
        reqEditor->setEditMode(true);
        QApplication::processEvents();

        QLineEdit* titleEdit = nullptr;
        for (auto* le : reqEditor->findChildren<QLineEdit*>()) {
            if (le->text() == QStringLiteral("Thermal Shutdown Limit")) {
                titleEdit = le;
                break;
            }
        }
        QVERIFY(titleEdit != nullptr);
        titleEdit->setText(QStringLiteral("Thermal Shutdown Limit (Rev B)"));

        QTextEdit* stmtEdit = nullptr;
        for (auto* te : reqEditor->findChildren<QTextEdit*>()) {
            if (te->toPlainText().contains(QStringLiteral("85 C"))) {
                stmtEdit = te;
                break;
            }
        }
        QVERIFY(stmtEdit != nullptr);
        stmtEdit->setPlainText(QStringLiteral("The controller SHALL shut down above 90 C within 500 ms."));

        QPushButton* saveBtn = nullptr;
        for (auto* pb : reqEditor->findChildren<QPushButton*>()) {
            if (pb->text().contains(QStringLiteral("Save Changes"))) {
                saveBtn = pb;
                break;
            }
        }
        QVERIFY(saveBtn != nullptr);
        saveBtn->click();
        QApplication::processEvents();

        // 3. Verify History tab in TRC-REQ-001 shows >= 2 revisions and Title + Statement diffs
        reqEditor->showHistoryTab();
        QApplication::processEvents();
        auto* histWidget = reqEditor->findChild<HistoryDiffWidget*>(QStringLiteral("ArtifactHistoryWidget"));
        QVERIFY(histWidget != nullptr);
        QTreeWidget* histTree = nullptr;
        for (auto* trw : histWidget->findChildren<QTreeWidget*>()) {
            if (trw->columnCount() == 3 && trw->topLevelItemCount() >= 2) {
                histTree = trw;
                break;
            }
        }
        QVERIFY(histTree != nullptr);
        QVERIFY2(histTree->topLevelItemCount() >= 2,
                 qPrintable(QStringLiteral("Expected >= 2 revisions, got %1").arg(histTree->topLevelItemCount())));

        QTreeWidgetItem* latestRevItem = histTree->topLevelItem(0);
        QVERIFY(latestRevItem != nullptr);
        QStringList changedFields;
        for (int i = 0; i < latestRevItem->childCount(); ++i) {
            if (auto* ch = latestRevItem->child(i)) changedFields << ch->text(0);
        }
        QVERIFY2(changedFields.contains(QStringLiteral("Title")),
                 qPrintable(QStringLiteral("Changed fields: %1").arg(changedFields.join(QStringLiteral(", ")))));
        QVERIFY2(changedFields.contains(QStringLiteral("Statement")),
                 qPrintable(QStringLiteral("Changed fields: %1").arg(changedFields.join(QStringLiteral(", ")))));

        // 3b. Verify TRC-REQ-001 Traceability tab uses unified All table (7 cols),
        // deduplicates mirror links & formats Wiki display IDs cleanly
        reqEditor->showTraceabilityTab();
        QApplication::processEvents();
        auto* reqLinkTabs = reqEditor->findChild<QTabWidget*>(QStringLiteral("ArtifactLinkCategoryTabs"));
        QVERIFY(reqLinkTabs != nullptr);
        QVERIFY(reqEditor->findChild<QComboBox*>(QStringLiteral("ArtifactTraceViewModeCombo")) == nullptr);
        QVERIFY(reqEditor->findChild<TraceabilityGraphWidget*>(QStringLiteral("ArtifactLocalGraph")) == nullptr);
        QCOMPARE(reqLinkTabs->count(), 1); // Unified "All (2)" tab
        QCOMPARE(reqLinkTabs->tabText(0), QStringLiteral("All (2)"));

        auto* reqAllTable = reqLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_all"));
        QVERIFY(reqAllTable != nullptr);
        QCOMPARE(reqAllTable->property("categoryKey").toString(), QStringLiteral("all"));
        QCOMPARE(reqAllTable->columnCount(), 7);
        QCOMPARE(reqAllTable->rowCount(), 2); // Mirror deduplication: outgoing verified_by + incoming verifies -> 1 row + 1 wiki ref!
        QCOMPARE(reqAllTable->horizontalHeader()->stretchLastSection(), true);
        for (int c = 0; c < reqAllTable->columnCount(); ++c) {
            QCOMPARE(reqAllTable->horizontalHeader()->sectionResizeMode(c), QHeaderView::Interactive);
        }

        bool sawTcRow = false;
        bool sawWikiRow = false;
        for (int r = 0; r < reqAllTable->rowCount(); ++r) {
            const QString idTxt = reqAllTable->item(r, 3)->text();
            if (idTxt == QStringLiteral("TRC-TC-001")) {
                sawTcRow = true;
            } else if (idTxt == QStringLiteral("DAQ-WIKI:index")) {
                sawWikiRow = true;
                QCOMPARE(reqAllTable->item(r, 3)->data(Qt::UserRole).toString(), QStringLiteral("subprojects/daq/WIKI:index.md"));
            }
        }
        QVERIFY(sawTcRow);
        QVERIFY(sawWikiRow);

        // 4. Open linked TestCase TRC-TC-001 and verify unified traceability table + Suspect Diff
        auto* testsView = win.findChild<TestsView*>();
        QVERIFY(testsView != nullptr);
        emit testsView->requestOpenArtifactEditor(QStringLiteral("TRC-TC-001"));
        QApplication::processEvents();

        ArtifactEditorWidget* tcEditor = nullptr;
        for (auto* ed : win.findChildren<ArtifactEditorWidget*>()) {
            if (ed->artifactId() == QStringLiteral("TRC-TC-001")) {
                tcEditor = ed;
                break;
            }
        }
        QVERIFY(tcEditor != nullptr);
        tcEditor->showTraceabilityTab();
        QApplication::processEvents();

        auto* issuesBtn = tcEditor->findChild<QPushButton*>(QStringLiteral("ArtifactTraceIssuesBtn"));
        QVERIFY(issuesBtn != nullptr);
        QVERIFY(!issuesBtn->isHidden());
        QVERIFY2(issuesBtn->text().contains(QStringLiteral("1 Suspect")),
                 qPrintable(issuesBtn->text()));

        auto* clearSuspectBtn = tcEditor->findChild<QPushButton*>(QStringLiteral("ArtifactClearSuspectBtn"));
        QVERIFY(clearSuspectBtn != nullptr);
        QVERIFY(clearSuspectBtn->isHidden()); // Hidden until a suspect row is selected

        auto* detailPanel = tcEditor->findChild<QGroupBox*>(QStringLiteral("ArtifactTraceDetailPanel"));
        QVERIFY(detailPanel != nullptr);
        QVERIFY(detailPanel->isHidden()); // Auto-hidden when nothing or a healthy link is selected

        auto* tcLinkTabs = tcEditor->findChild<QTabWidget*>(QStringLiteral("ArtifactLinkCategoryTabs"));
        QVERIFY(tcLinkTabs != nullptr);
        QCOMPARE(tcLinkTabs->count(), 1); // Unified "All (1)" tab
        QCOMPARE(tcLinkTabs->tabText(0), QStringLiteral("All (1)"));

        auto* tcAllTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_all"));
        QVERIFY(tcAllTable != nullptr);
        QCOMPARE(tcAllTable->property("categoryKey").toString(), QStringLiteral("all"));
        QCOMPARE(tcAllTable->columnCount(), 7);
        QCOMPARE(tcAllTable->rowCount(), 1);
        QCOMPARE(tcAllTable->horizontalHeader()->stretchLastSection(), true);
        for (int c = 0; c < tcAllTable->columnCount(); ++c) {
            QCOMPARE(tcAllTable->horizontalHeader()->sectionResizeMode(c), QHeaderView::Interactive);
        }
        QVERIFY2(tcAllTable->item(0, 0)->text().contains(QStringLiteral("Verifies")),
                 qPrintable(tcAllTable->item(0, 0)->text()));
        QCOMPARE(tcAllTable->item(0, 3)->text(), QStringLiteral("TRC-REQ-001"));
        QVERIFY(tcAllTable->item(0, 6)->text().contains(QStringLiteral("Suspect")));

        // Verify TitleFirst vs IdFirst display mode toggle via Options menu actions
        auto* actIdFirst = tcEditor->findChild<QAction*>(QStringLiteral("ArtifactTraceLabelIdFirstAction"));
        auto* actTitleFirst = tcEditor->findChild<QAction*>(QStringLiteral("ArtifactTraceLabelTitleFirstAction"));
        QVERIFY(actIdFirst != nullptr);
        QVERIFY(actTitleFirst != nullptr);
        QVERIFY(!tcAllTable->item(0, 2)->text().startsWith(QStringLiteral("TRC-REQ-001 —")));
        actIdFirst->trigger();
        QApplication::processEvents();
        tcAllTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_all"));
        QVERIFY(tcAllTable != nullptr);
        QVERIFY2(tcAllTable->item(0, 2)->text().startsWith(QStringLiteral("TRC-REQ-001 —")),
                 qPrintable(tcAllTable->item(0, 2)->text()));
        actTitleFirst->trigger();
        QApplication::processEvents();
        tcAllTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_all"));
        QVERIFY(tcAllTable != nullptr);

        // Select the suspect row -> contextual bottom drawer auto-opens with embedded HistoryDiffWidget
        tcAllTable->selectRow(0);
        tcAllTable->setCurrentCell(0, 0);
        QApplication::processEvents();
        QVERIFY(!detailPanel->isHidden());
        QVERIFY(!clearSuspectBtn->isHidden());

        auto* suspectDiff = tcEditor->findChild<HistoryDiffWidget*>(QStringLiteral("ArtifactSuspectDiffWidget"));
        QVERIFY(suspectDiff != nullptr);
        QTreeWidget* suspectTree = nullptr;
        for (auto* trw : suspectDiff->findChildren<QTreeWidget*>()) {
            if (trw->columnCount() == 3 && trw->topLevelItemCount() >= 1) {
                suspectTree = trw;
                break;
            }
        }
        QVERIFY(suspectTree != nullptr);
        QStringList suspectFields;
        for (int r = 0; r < suspectTree->topLevelItemCount(); ++r) {
            auto* rev = suspectTree->topLevelItem(r);
            for (int c = 0; c < rev->childCount(); ++c) {
                if (auto* ch = rev->child(c)) suspectFields << ch->text(0);
            }
        }
        QVERIFY2(suspectFields.contains(QStringLiteral("Title")),
                 qPrintable(QStringLiteral("Suspect diff fields: %1").arg(suspectFields.join(QStringLiteral(", ")))));
        QVERIFY2(suspectFields.contains(QStringLiteral("Statement")),
                 qPrintable(QStringLiteral("Suspect diff fields: %1").arg(suspectFields.join(QStringLiteral(", ")))));

        // 5. Click "Mark Suspect Link Reviewed" in the embedded HistoryDiffWidget -> clears suspect status & auto-hides drawer
        QPushButton* reviewBtn = nullptr;
        for (auto* pb : suspectDiff->findChildren<QPushButton*>()) {
            if (pb->text().contains(QStringLiteral("Mark Suspect Link Reviewed"))) {
                reviewBtn = pb;
                break;
            }
        }
        QVERIFY(reviewBtn != nullptr);
        reviewBtn->click();
        QApplication::processEvents();

        QVERIFY(issuesBtn->isHidden());
        QVERIFY(clearSuspectBtn->isHidden());
        QVERIFY(detailPanel->isHidden());
        tcAllTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_all"));
        QVERIFY(tcAllTable != nullptr);
        QCOMPARE(tcAllTable->rowCount(), 1);
        QCOMPARE(tcAllTable->item(0, 6)->text(), QStringLiteral("OK"));

        // 6. Click "Show in Global Graph" -> switches MainWindow to TraceabilityView cleanly
        auto* globalBtn = tcEditor->findChild<QPushButton*>(QStringLiteral("ArtifactShowGlobalGraphBtn"));
        QVERIFY(globalBtn != nullptr);
        globalBtn->click();
        QApplication::processEvents();
        auto* centerStack = win.findChild<QStackedWidget*>(QStringLiteral("WorkspaceCenterStack"));
        QVERIFY(centerStack != nullptr && traceView != nullptr);
        QVERIFY(win.activeEditorArtifactId().isEmpty());
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(traceView));

        AppSettings::resetToDefaults();
    }

    void testFmeaMitigatedByColumnAndDirectLinks() {
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Infusion Pump"), QStringLiteral("PUMP"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            RequirementSpec spec;
            spec.id = QStringLiteral("PUMP-SPEC-001");
            spec.title = QStringLiteral("Safety Requirements");
            QVERIFY(seed.saveRequirementSpec(QString(), spec));

            Requirement r1;
            r1.id = QStringLiteral("PUMP-REQ-001");
            r1.specId = spec.id;
            r1.title = QStringLiteral("The basal delivery rate shall be programmable for durations of up to 24 hours.");
            r1.statement = r1.title;
            r1.status = QStringLiteral("Approved");
            QVERIFY(seed.saveRequirement(QString(), r1));

            WorkItem task;
            task.id = QStringLiteral("PUMP-TASK-001");
            task.workItemType = QStringLiteral("Task");
            task.summary = QStringLiteral("Add dual-channel delivery watchdog");
            QVERIFY(seed.saveWorkItem(QString(), task));

            FmeaAnalysis fa;
            fa.id = QStringLiteral("PUMP-FMEA-001");
            fa.title = QStringLiteral("Delivery Subsystem DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QString(), fa));

            FmeaItem fm1;
            fm1.id = QStringLiteral("PUMP-FM-001");
            fm1.analysisId = fa.id;
            fm1.itemComponent = QStringLiteral("Basal Pump");
            fm1.failureMode = QStringLiteral("Over-delivery beyond 24h");
            fm1.failureCause = QStringLiteral("Timer overflow");
            fm1.severity = 9;
            fm1.occurrence = 4;
            fm1.detection = 3;
            QVERIFY(seed.saveFmeaItem(QString(), fm1));

            FmeaItem fm2;
            fm2.id = QStringLiteral("PUMP-FM-002");
            fm2.analysisId = fa.id;
            fm2.itemComponent = QStringLiteral("Display");
            fm2.failureMode = QStringLiteral("Backlight dim");
            fm2.failureCause = QStringLiteral("LED aging");
            fm2.severity = 2;
            fm2.occurrence = 2;
            fm2.detection = 2;
            QVERIFY(seed.saveFmeaItem(QString(), fm2));

            FmeaMitigation mit1;
            mit1.id = QStringLiteral("PUMP-MIT-001");
            mit1.title = QStringLiteral("Dual-channel delivery watchdog");
            mit1.mitigationType = QStringLiteral("Detection");
            mit1.controlStrategy = QStringLiteral("ProtectiveMeasure");
            mit1.recommendedAction = QStringLiteral("Add independent hardware watchdog timer");
            mit1.status = QStringLiteral("InProgress");
            QVERIFY(seed.saveFmeaMitigation(QString(), mit1));

            // Both outgoing mitigated_by (Requirement) and incoming mitigates (FmeaMitigation) show in "Mitigated By"
            QVERIFY(seed.addLink(fm1.id, r1.id, QStringLiteral("mitigated_by")));
            QVERIFY(seed.addLink(mit1.id, fm1.id, QStringLiteral("mitigates")));
            QVERIFY(seed.addLink(task.id, mit1.id, QStringLiteral("implements")));
        }

        MainWindow win;
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* fmeaView = win.findChild<FmeaView*>();
        QVERIFY(fmeaView != nullptr);
        fmeaView->setProject(QString());
        QApplication::processEvents();

        auto* fmeaTree = findFmeaModesTree(fmeaView);
        QVERIFY(fmeaTree != nullptr);
        QCOMPARE(fmeaTree->columnCount(), 19);
        QCOMPARE(fmeaTree->headerItem()->text(2), QStringLiteral("FMEA Type"));
        QCOMPARE(fmeaTree->headerItem()->text(3), QStringLiteral("Component"));
        QCOMPARE(fmeaTree->headerItem()->text(4), QStringLiteral("FMEA Suite"));
        QCOMPARE(fmeaTree->headerItem()->text(14), QStringLiteral("Owner"));
        QCOMPARE(fmeaTree->headerItem()->text(15), QStringLiteral("Target Date"));
        QCOMPARE(fmeaTree->headerItem()->text(16), QStringLiteral("Traceability / Links"));
        QCOMPARE(fmeaTree->headerItem()->text(17), QStringLiteral("Type"));
        QCOMPARE(fmeaTree->headerItem()->text(18), QStringLiteral("Tags"));

        auto findRowById = [&](const QString& targetId) -> QTreeWidgetItem* {
            QTreeWidgetItem* found = nullptr;
            auto walk = [&](const auto& self, QTreeWidgetItem* item) -> void {
                if (!item || found) return;
                if (item->data(0, Qt::UserRole).toString() == targetId) {
                    found = item;
                    return;
                }
                for (int i = 0; i < item->childCount(); ++i) {
                    self(self, item->child(i));
                }
            };
            for (int i = 0; i < fmeaTree->topLevelItemCount(); ++i) {
                walk(walk, fmeaTree->topLevelItem(i));
            }
            return found;
        };

        QTreeWidgetItem* fm1Row = findRowById(QStringLiteral("PUMP-FM-001"));
        QTreeWidgetItem* fm2Row = findRowById(QStringLiteral("PUMP-FM-002"));
        QVERIFY(fm1Row != nullptr);
        QVERIFY(fm2Row != nullptr);

        // Linked FmeaMitigation appears as a direct child under PUMP-FM-001 in the 3-level tree
        QCOMPARE(fm1Row->childCount(), 1);
        QCOMPARE(fm1Row->child(0)->data(0, Qt::UserRole).toString(), QStringLiteral("PUMP-MIT-001"));

        // Decluttered tree mode: Failure Mode rows leave Owner/Target Date blank (shown on Mitigation child rows)
        QVERIFY(fm1Row->text(14).isEmpty());
        QVERIFY(fm1Row->text(15).isEmpty());

        // Unmitigated row shows em-dash and no cell widget
        QCOMPARE(fm2Row->text(16), QStringLiteral("—"));
        QVERIFY(fmeaTree->itemWidget(fm2Row, 16) == nullptr);

        // Decluttered tree mode: Failure Mode Links column shows external links (Requirement) WITHOUT duplicating child FmeaMitigation links
        QWidget* cell = fmeaTree->itemWidget(fm1Row, 16);
        QVERIFY(cell != nullptr);
        QCOMPARE(cell->objectName(), QStringLiteral("FmeaMitigatedByCell"));

        const auto linkLabels = cell->findChildren<QLabel*>(QStringLiteral("FmeaMitigatedByLink"));
        QCOMPARE(linkLabels.size(), 1);
        QLabel* reqLinkLabel = linkLabels.first();
        QVERIFY2(reqLinkLabel->text().contains(QStringLiteral("PUMP-REQ-001")), qPrintable(reqLinkLabel->text()));
        QVERIFY2(reqLinkLabel->text().contains(QStringLiteral("In Module: Safety Requirements")),
                 qPrintable(reqLinkLabel->text()));

        // Activating the direct link navigates directly to PUMP-REQ-001 in MainWindow
        const int editorsBefore = win.openEditorCount();
        emit reqLinkLabel->linkActivated(QStringLiteral("plm:///PUMP-REQ-001"));
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), editorsBefore + 1);
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("PUMP-REQ-001"));
        auto* openedDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_PUMP-REQ-001"));
        QVERIFY(openedDock != nullptr);
        QVERIFY2(openedDock->toolTip().contains(QStringLiteral("PUMP-REQ-001")),
                 qPrintable(openedDock->toolTip()));
        QVERIFY2(!openedDock->windowTitle().contains(QStringLiteral("PUMP-REQ-001")),
                 qPrintable(openedDock->windowTitle()));
        QVERIFY(!openedDock->windowIcon().isNull());

        // In Flat List mode, child mitigation rows are flattened away so BOTH Requirement & FmeaMitigation links appear in Links column
        AppSettings::setFmeaFlatList(true);
        fmeaView->refresh();
        QApplication::processEvents();
        QTreeWidgetItem* fm1FlatRow = findRowById(QStringLiteral("PUMP-FM-001"));
        QVERIFY(fm1FlatRow != nullptr);
        QWidget* flatCell = fmeaTree->itemWidget(fm1FlatRow, 16);
        QVERIFY(flatCell != nullptr);
        const auto flatLinkLabels = flatCell->findChildren<QLabel*>(QStringLiteral("FmeaMitigatedByLink"));
        QCOMPARE(flatLinkLabels.size(), 2);
        bool sawFlatReq = false;
        bool sawFlatMit = false;
        for (auto* lbl : flatLinkLabels) {
            if (lbl->text().contains(QStringLiteral("PUMP-REQ-001"))) sawFlatReq = true;
            if (lbl->text().contains(QStringLiteral("PUMP-MIT-001")) &&
                lbl->text().contains(QStringLiteral("[InProgress]"))) {
                sawFlatMit = true;
            }
        }
        QVERIFY(sawFlatReq);
        QVERIFY(sawFlatMit);
        AppSettings::setFmeaFlatList(false);
        fmeaView->refresh();
        QApplication::processEvents();

        // Search box matches the Mitigated By column text (e.g. module title)
        auto* fmeaFilterEdit = fmeaView->findChild<QLineEdit*>();
        QVERIFY(fmeaFilterEdit != nullptr);
        fmeaFilterEdit->setText(QStringLiteral("Safety Requirements"));
        QApplication::processEvents();
        QVERIFY(findRowById(QStringLiteral("PUMP-FM-001")) != nullptr);
        QVERIFY(findRowById(QStringLiteral("PUMP-FM-002")) == nullptr);
        fmeaFilterEdit->clear();
        QApplication::processEvents();

        AppSettings::resetToDefaults();
    }

    void dashboardViewMetricsFilterAndRollup() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Rover Alpha"), QStringLiteral("ROV"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("nasa_se")));

            ProjectConfig bmsCfg;
            bmsCfg.name = QStringLiteral("BMS");
            bmsCfg.prefix = QStringLiteral("BMS");
            bmsCfg.inherits = true;
            QVERIFY(seed.createSubproject(QString(), QStringLiteral("bms"), bmsCfg));

            Sprint sp;
            sp.id = QStringLiteral("ROV-SP-01");
            sp.name = QStringLiteral("Sprint-01");
            sp.startDate = QStringLiteral("2026-12-01");
            sp.endDate = QStringLiteral("2026-12-31");
            sp.status = QStringLiteral("Active");
            QVERIFY(seed.saveSprint(QString(), sp));

            Milestone ms;
            ms.id = QStringLiteral("ROV-MS-01");
            ms.title = QStringLiteral("Preliminary Design Review");
            ms.gateCode = QStringLiteral("PDR");
            ms.targetDate = QStringLiteral("2027-02-15");
            ms.status = QStringLiteral("Active");
            QVERIFY(seed.saveMilestone(QString(), ms));

            WorkItem w1;
            w1.id = QStringLiteral("ROV-TASK-001");
            w1.workItemType = QStringLiteral("Task");
            w1.summary = QStringLiteral("Integrate Power Bus");
            w1.priority = QStringLiteral("P2-High");
            w1.status = QStringLiteral("InProgress");
            w1.sprint = sp.name;
            w1.milestoneId = ms.id;
            QVERIFY(seed.saveWorkItem(QString(), w1));

            WorkItem w2;
            w2.id = QStringLiteral("BMS-BUG-001");
            w2.workItemType = QStringLiteral("Defect");
            w2.summary = QStringLiteral("Contactor Trip Latency");
            w2.priority = QStringLiteral("P1-Critical");
            w2.status = QStringLiteral("Blocked");
            w2.milestoneId = ms.id;
            QVERIFY(seed.saveWorkItem(QStringLiteral("subprojects/bms"), w2));

            WorkItem wDone;
            wDone.id = QStringLiteral("ROV-TASK-002");
            wDone.workItemType = QStringLiteral("Task");
            wDone.summary = QStringLiteral("Completed Harness Check");
            wDone.priority = QStringLiteral("P3-Medium");
            wDone.status = QStringLiteral("Closed");
            wDone.milestoneId = ms.id;
            QVERIFY(seed.saveWorkItem(QString(), wDone));

            FmeaAnalysis fa;
            fa.id = QStringLiteral("ROV-FMEA-01");
            fa.title = QStringLiteral("HV Safety DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QString(), fa));

            FmeaItem fm;
            fm.id = QStringLiteral("ROV-FM-001");
            fm.analysisId = fa.id;
            fm.itemComponent = QStringLiteral("E-Stop Relay");
            fm.failureMode = QStringLiteral("Contacts weld closed");
            fm.severity = 9;
            fm.occurrence = 6;
            fm.detection = 7;
            fm.riskStatus = QStringLiteral("Open");
            QVERIFY(seed.saveFmeaItem(QString(), fm));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* home = win.findChild<ProjectHomeView*>();
        QVERIFY(home != nullptr);
        QVERIFY(home->isVisible());
        QCOMPARE(home->tabCount(), 4);

        // Verify structured QTableWidgets exist on default Overview tab
        const auto tables = home->findChildren<QTableWidget*>();
        QVERIFY2(tables.size() >= 6, qPrintable(QStringLiteral("Expected >= 6 dashboard tables, got %1").arg(tables.size())));

        // Verify work item filter combo switches between Open (2), Blocked & Defects (1), All (3)
        auto* filterCombo = home->findChild<QComboBox*>(QStringLiteral("DashboardWorkFilterCombo"));
        QVERIFY(filterCombo != nullptr);
        auto* workTable = home->findChild<QTableWidget*>(QStringLiteral("DashboardWorkTable"));
        QVERIFY(workTable != nullptr);
        QCOMPARE(workTable->rowCount(), 2);

        const int attIdx = filterCombo->findData(QStringLiteral("attention"));
        QVERIFY(attIdx >= 0);
        filterCombo->setCurrentIndex(attIdx);
        QApplication::processEvents();
        QCOMPARE(workTable->rowCount(), 1);
        QCOMPARE(workTable->item(0, 0)->text(), QStringLiteral("BMS-BUG-001"));

        const int allIdx = filterCombo->findData(QStringLiteral("all"));
        QVERIFY(allIdx >= 0);
        filterCombo->setCurrentIndex(allIdx);
        QApplication::processEvents();
        QCOMPARE(workTable->rowCount(), 3);

        // Double-clicking a work item opens its dedicated ArtifactEditorDock
        auto* workspaceDock = win.findChild<QDockWidget*>(QStringLiteral("WorkspaceDock"));
        QVERIFY(workspaceDock != nullptr);
        const int beforeEditors = win.openEditorCount();
        emit workTable->cellDoubleClicked(0, 0);
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), beforeEditors + 1);
        workspaceDock->show();
        workspaceDock->raise();
        QApplication::processEvents();

        // Cycle through all 4 pre-configured IBM ELM tabs and verify headless render
        for (int t = 0; t < home->tabCount(); ++t) {
            home->selectTab(t);
            QApplication::processEvents();
            QVERIFY(!home->grab().isNull());
        }
        home->selectTab(0);
        QApplication::processEvents();

        // Verify all 38 registered dashboard widgets instantiate, refresh, and render cleanly
        {
            WorkspaceService checkWs;
            QVERIFY(checkWs.openWorkspace(tmp.path()));
            const auto snap = DashboardDataSnapshot::build(&checkWs, QString(), true);
            const auto& descs = DashboardWidgetRegistry::allDescriptors();
            QCOMPARE(descs.size(), 38);
            for (const auto& d : descs) {
                std::unique_ptr<DashboardWidgetBase> w(
                    DashboardWidgetRegistry::createWidget(d.typeId, QStringLiteral("t-") + d.typeId, d.defaultConfig));
                QVERIFY2(w != nullptr, qPrintable(d.typeId));
                w->resize(420, 260);
                w->setEditMode(false);
                w->refreshData(snap);
                QVERIFY2(!w->grab().isNull(), qPrintable(d.typeId));
                w->setEditMode(true);
                QVERIFY2(!w->grab().isNull(), qPrintable(d.typeId));
            }
        }

        // Verify ProjectHomeView itself stays compact (never forces huge minimum width)
        QVERIFY2(home->minimumSizeHint().width() <= 960,
                 qPrintable(QStringLiteral("ProjectHomeView minimumSizeHint width too wide: %1")
                                .arg(home->minimumSizeHint().width())));

        // Optional screenshot dump of validation_project if requested
        const QString valShot = qEnvironmentVariable("PLM_DUMP_VALIDATION_DASHBOARD");
        const QString valProj = QCoreApplication::applicationDirPath() + QStringLiteral("/../validation_project");
        if (!valShot.isEmpty() && QDir(valProj).exists()) {
            WorkspaceService valWs;
            QVERIFY(valWs.openWorkspace(valProj));
            ProjectHomeView valHome(&valWs);
            valHome.resize(1420, 820);
            valHome.setProject(QString());
            valHome.show();
            QVERIFY(QTest::qWaitForWindowExposed(&valHome));
            QTest::qWait(80);
            QApplication::processEvents();
            valHome.grab().save(valShot);
        }

        AppSettings::resetToDefaults();
    }

    void artifactTypeSpecificEditorsAndInspector() {
        QStandardPaths::setTestModeEnabled(true);
        AppSettings::resetToDefaults();
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Schema Validation"), QStringLiteral("SCH"), QStringLiteral("generic"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

        // Seed all 6 distinct Work Item types
        WorkItem epic;
        epic.id = QStringLiteral("SCH-EPIC-001");
        epic.workItemType = QStringLiteral("Epic");
        epic.summary = QStringLiteral("Next-Gen HV Architecture");
        epic.sponsor = QStringLiteral("VP Engineering");
        epic.businessCase = QStringLiteral("Cut pack mass by 10%");
        QVERIFY(ws.saveWorkItem(QString(), epic));

        WorkItem feat;
        feat.id = QStringLiteral("SCH-FEAT-001");
        feat.workItemType = QStringLiteral("Feature");
        feat.parentId = epic.id;
        feat.summary = QStringLiteral("Active Thermal Derating");
        feat.benefitHypothesis = QStringLiteral("Prevent thermal shutdown during endurance");
        QVERIFY(ws.saveWorkItem(QString(), feat));

        WorkItem story;
        story.id = QStringLiteral("SCH-STORY-001");
        story.workItemType = QStringLiteral("Story");
        story.parentId = feat.id;
        story.summary = QStringLiteral("Show thermal derating gauge");
        story.userRole = QStringLiteral("Track Driver");
        story.userBenefit = QStringLiteral("driver adapts pace early");
        story.storyPoints = 5;
        QVERIFY(ws.saveWorkItem(QString(), story));

        WorkItem task;
        task.id = QStringLiteral("SCH-TASK-001");
        task.workItemType = QStringLiteral("Task");
        task.parentId = story.id;
        task.summary = QStringLiteral("Run coldplate CFD");
        task.activityType = QStringLiteral("Analysis / Simulation");
        task.deliverable = QStringLiteral("CFD Report v1");
        QVERIFY(ws.saveWorkItem(QString(), task));

        WorkItem defect;
        defect.id = QStringLiteral("SCH-DEF-001");
        defect.workItemType = QStringLiteral("Defect");
        defect.summary = QStringLiteral("Contactor chatter at 17V");
        defect.severity = QStringLiteral("Critical");
        defect.foundIn = QStringLiteral("PCB Rev A / FW 0.4");
        defect.detectionPhase = QStringLiteral("Bench / HIL");
        defect.workaround = QStringLiteral("Maintain auxiliary rail above 20V");
        QVERIFY(ws.saveWorkItem(QString(), defect));

        WorkItem cr;
        cr.id = QStringLiteral("SCH-CR-001");
        cr.workItemType = QStringLiteral("ChangeRequest");
        cr.summary = QStringLiteral("ECO-01: Upgrade HV Busbar");
        cr.changeClass = QStringLiteral("Class I - Major (Form/Fit/Function/Safety)");
        cr.affectedBaseline = QStringLiteral("BL-CDR-2026");
        cr.costImpact = QStringLiteral("+$28/pack");
        cr.ccbDecision = QStringLiteral("Approved");
        QVERIFY(ws.saveWorkItem(QString(), cr));

        // Seed Requirement (Heading, Safety, Interface)
        Requirement heading;
        heading.id = QStringLiteral("SCH-SEC-001");
        heading.itemKind = QStringLiteral("Heading");
        heading.title = QStringLiteral("1. Safety Architecture");
        QVERIFY(ws.saveRequirement(QString(), heading));

        Requirement safetyReq;
        safetyReq.id = QStringLiteral("SCH-REQ-001");
        safetyReq.reqType = QStringLiteral("Safety");
        safetyReq.title = QStringLiteral("IMD Cutoff");
        safetyReq.statement = QStringLiteral("System SHALL open AIRs < 100 ms.");
        safetyReq.typeFields.insert(QStringLiteral("safe_state"), QStringLiteral("All AIRs open"));
        QVERIFY(ws.saveRequirement(QString(), safetyReq));

        Requirement ifReq;
        ifReq.id = QStringLiteral("SCH-REQ-002");
        ifReq.reqType = QStringLiteral("Interface");
        ifReq.title = QStringLiteral("BMS-VCU CAN Link");
        ifReq.statement = QStringLiteral("BMS SHALL transmit 0x301 at 100 Hz.");
        ifReq.typeFields.insert(QStringLiteral("connected_peers"), QStringLiteral("BMS <-> VCU"));
        QVERIFY(ws.saveRequirement(QString(), ifReq));

        // Seed DFMEA & PFMEA worksheets + items
        FmeaAnalysis dfmeaWs;
        dfmeaWs.id = QStringLiteral("SCH-FMEA-001");
        dfmeaWs.title = QStringLiteral("Inverter Design FMEA");
        dfmeaWs.fmeaType = QStringLiteral("DFMEA");
        QVERIFY(ws.saveFmeaAnalysis(QString(), dfmeaWs));

        FmeaAnalysis pfmeaWs;
        pfmeaWs.id = QStringLiteral("SCH-FMEA-002");
        pfmeaWs.title = QStringLiteral("Pack Assembly PFMEA");
        pfmeaWs.fmeaType = QStringLiteral("PFMEA");
        QVERIFY(ws.saveFmeaAnalysis(QString(), pfmeaWs));

        FmeaItem fmDesign;
        fmDesign.id = QStringLiteral("SCH-FM-001");
        fmDesign.analysisId = dfmeaWs.id;
        fmDesign.fmeaType = QStringLiteral("DFMEA");
        fmDesign.itemComponent = QStringLiteral("IGBT Module");
        fmDesign.functionDesc = QStringLiteral("Switch phase current");
        fmDesign.failureMode = QStringLiteral("Gate short");
        fmDesign.failureCause = QStringLiteral("Overvoltage spike");
        QVERIFY(ws.saveFmeaItem(QString(), fmDesign));

        FmeaItem fmProcess;
        fmProcess.id = QStringLiteral("SCH-FM-002");
        fmProcess.analysisId = pfmeaWs.id;
        fmProcess.fmeaType = QStringLiteral("PFMEA");
        fmProcess.itemComponent = QStringLiteral("Op 30 Busbar Torque");
        fmProcess.functionDesc = QStringLiteral("Torque bolt to 12 Nm");
        fmProcess.failureMode = QStringLiteral("Under-torqued joint");
        fmProcess.failureCause = QStringLiteral("Uncalibrated tool");
        fmProcess.typeFields.insert(QStringLiteral("four_m_category"), QStringLiteral("Machine"));
        QVERIFY(ws.saveFmeaItem(QString(), fmProcess));

        // Seed Automated vs Track/Field Test Cases
        TestCase tcAuto;
        tcAuto.id = QStringLiteral("SCH-TC-001");
        tcAuto.title = QStringLiteral("CI Watchdog Unit Test");
        tcAuto.executionType = QStringLiteral("Automated");
        tcAuto.typeFields.insert(QStringLiteral("script_path"), QStringLiteral("tests/test_wd.py"));
        tcAuto.steps.append({1, QStringLiteral("Run pytest"), {}, QStringLiteral("Exit code 0")});
        QVERIFY(ws.saveTestCase(QString(), tcAuto));

        TestCase tcTrack;
        tcTrack.id = QStringLiteral("SCH-TC-002");
        tcTrack.title = QStringLiteral("Skidpad Thermal Soak");
        tcTrack.executionType = QStringLiteral("Track/Field");
        tcTrack.typeFields.insert(QStringLiteral("test_venue"), QStringLiteral("East Proving Ground"));
        tcTrack.steps.append({1, QStringLiteral("Run 10 laps"), {}, QStringLiteral("Coolant < 65 C")});
        QVERIFY(ws.saveTestCase(QString(), tcTrack));

        // 1. Verify all 6 WorkItem editors use clean top-separated tabs (QTabWidget::North) with unique primary tabs & specialized per-type tabs
        auto checkWorkItemEditor = [&](const QString& id,
                                       bool expectEpicBox,
                                       bool expectFeatBox,
                                       bool expectStoryBox,
                                       bool expectCrSolBox,
                                       bool expectWsjfBox,
                                       bool expectDefectTab,
                                       bool expectCrTab) -> QString {
            ArtifactEditorWidget ed(&ws, id, false);
            ed.show();
            QApplication::processEvents();
            auto* tabs = ed.findChild<QTabWidget*>(QStringLiteral("ArtifactEditorTabs"));
            Q_ASSERT(tabs != nullptr);
            if (tabs->tabPosition() != QTabWidget::North) qFatal("Expected North tab position for %s", qPrintable(id));

            auto* epicBox  = ed.findChild<QGroupBox*>(QStringLiteral("WorkItemEpicBusinessCaseBox"));
            auto* featBox  = ed.findChild<QGroupBox*>(QStringLiteral("WorkItemFeatureBenefitBox"));
            auto* storyBox = ed.findChild<QGroupBox*>(QStringLiteral("WorkItemUserStoryBox"));
            auto* crSolBox = ed.findChild<QGroupBox*>(QStringLiteral("WorkItemChangeSolutionBox"));
            auto* wsjfBox  = ed.findChild<QGroupBox*>(QStringLiteral("WorkItemWsjfBox"));
            auto* defTab   = ed.findChild<QWidget*>(QStringLiteral("WorkItemDefectCapaTab"));
            auto* crTab    = ed.findChild<QWidget*>(QStringLiteral("WorkItemChangeControlTab"));

            Q_ASSERT(epicBox && featBox && storyBox && crSolBox && wsjfBox && defTab && crTab);
            if (!epicBox->isHidden() != expectEpicBox) qFatal("Epic box visibility mismatch for %s", qPrintable(id));
            if (!featBox->isHidden() != expectFeatBox) qFatal("Feature box visibility mismatch for %s", qPrintable(id));
            if (!storyBox->isHidden() != expectStoryBox) qFatal("Story box visibility mismatch for %s", qPrintable(id));
            if (!crSolBox->isHidden() != expectCrSolBox) qFatal("CR Solution box visibility mismatch for %s", qPrintable(id));
            if (!wsjfBox->isHidden() != expectWsjfBox) qFatal("WSJF box visibility mismatch for %s", qPrintable(id));
            if (tabs->isTabVisible(tabs->indexOf(defTab)) != expectDefectTab) qFatal("Defect tab visibility mismatch for %s", qPrintable(id));
            if (tabs->isTabVisible(tabs->indexOf(crTab)) != expectCrTab) qFatal("CR tab visibility mismatch for %s", qPrintable(id));
            return tabs->tabText(0);
        };

        QSet<QString> primaryTabTitles;
        primaryTabTitles.insert(checkWorkItemEditor(epic.id,   true,  false, false, false, true,  false, false));
        primaryTabTitles.insert(checkWorkItemEditor(feat.id,   false, true,  false, false, true,  false, false));
        primaryTabTitles.insert(checkWorkItemEditor(story.id,  false, false, true,  false, false, false, false));
        primaryTabTitles.insert(checkWorkItemEditor(task.id,   false, false, false, false, false, false, false));
        primaryTabTitles.insert(checkWorkItemEditor(defect.id, false, false, false, false, false, true,  false));
        primaryTabTitles.insert(checkWorkItemEditor(cr.id,     false, false, false, true,  false, false, true));
        QCOMPARE(primaryTabTitles.size(), 6); // Every single Work Item type has its own unique primary tab!

        // 2. Verify Heading hides Verification tab & Category attributes; Safety vs Interface Requirements differ
        {
            ArtifactEditorWidget edHd(&ws, heading.id, false);
            edHd.show();
            QApplication::processEvents();
            auto* tabs = edHd.findChild<QTabWidget*>(QStringLiteral("ArtifactEditorTabs"));
            QVERIFY(tabs != nullptr);
            QCOMPARE(tabs->tabPosition(), QTabWidget::North);
            QVERIFY(!tabs->isTabVisible(1)); // Verification & Context tab hidden for headings
            auto* dynBox = edHd.findChild<QGroupBox*>(QStringLiteral("RequirementCategoryFieldsBox"));
            QVERIFY(dynBox != nullptr && dynBox->isHidden());

            ArtifactEditorWidget edSafe(&ws, safetyReq.id, false);
            edSafe.show();
            QApplication::processEvents();
            auto* safeTabs = edSafe.findChild<QTabWidget*>(QStringLiteral("ArtifactEditorTabs"));
            QVERIFY(safeTabs != nullptr && safeTabs->isTabVisible(1));
            QVERIFY(edSafe.findChild<QWidget*>(QStringLiteral("DynField_safe_state")) != nullptr);
            QVERIFY(edSafe.findChild<QWidget*>(QStringLiteral("DynField_connected_peers")) == nullptr);

            ArtifactEditorWidget edIf(&ws, ifReq.id, false);
            edIf.show();
            QApplication::processEvents();
            QVERIFY(edIf.findChild<QWidget*>(QStringLiteral("DynField_connected_peers")) != nullptr);
            QVERIFY(edIf.findChild<QWidget*>(QStringLiteral("DynField_safe_state")) == nullptr);
        }

        // 3. Verify DFMEA vs PFMEA editors and live FmeaTypeCombo switching across DFMEA, UFMEA & SWFMEA
        {
            ArtifactEditorWidget edDf(&ws, fmDesign.id, false);
            edDf.show();
            QApplication::processEvents();
            auto* typeCombo = edDf.findChild<QComboBox*>(QStringLiteral("FmeaTypeCombo"));
            auto* typeDesc = edDf.findChild<QLabel*>(QStringLiteral("FmeaTypeDescLabel"));
            QVERIFY(typeCombo != nullptr && typeDesc != nullptr);
            QCOMPARE(typeCombo->count(), 5);
            QCOMPARE(typeCombo->currentData().toString(), QStringLiteral("DFMEA"));
            QCOMPARE(typeDesc->text(), fmeaTypeShortDescription(QStringLiteral("DFMEA")));
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_part_drawing_ref")) != nullptr);
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_four_m_category")) == nullptr);

            // Live switch to UFMEA -> updates description & dynamic fields immediately
            edDf.setEditMode(true);
            const int uIdx = typeCombo->findData(QStringLiteral("UFMEA"));
            QVERIFY(uIdx >= 0);
            typeCombo->setCurrentIndex(uIdx);
            QApplication::processEvents();
            QCOMPARE(typeDesc->text(), fmeaTypeShortDescription(QStringLiteral("UFMEA")));
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_user_profile")) != nullptr);
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_use_error_category")) != nullptr);
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_part_drawing_ref")) == nullptr);

            // Live switch to SWFMEA -> updates description & dynamic fields, then save & verify persistence
            const int swIdx = typeCombo->findData(QStringLiteral("SWFMEA"));
            QVERIFY(swIdx >= 0);
            typeCombo->setCurrentIndex(swIdx);
            QApplication::processEvents();
            QCOMPARE(typeDesc->text(), fmeaTypeShortDescription(QStringLiteral("SWFMEA")));
            auto* swModEdit = edDf.findChild<QLineEdit*>(QStringLiteral("DynField_sw_module"));
            QVERIFY(swModEdit != nullptr);
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_sw_fault_type")) != nullptr);
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_integrity_level")) != nullptr);
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_use_error_category")) == nullptr);
            swModEdit->setText(QStringLiteral("inverter_gate_ctrl.cpp"));
            QVERIFY(edDf.saveChanges());
            QApplication::processEvents();

            const auto savedFm = ws.findFmeaItemById(fmDesign.id);
            QVERIFY(savedFm.has_value());
            QCOMPARE(savedFm->fmeaType, QStringLiteral("SWFMEA"));
            QCOMPARE(savedFm->typeFields.value(QStringLiteral("sw_module")), QStringLiteral("inverter_gate_ctrl.cpp"));

            ArtifactEditorWidget edPf(&ws, fmProcess.id, false);
            edPf.show();
            QApplication::processEvents();
            auto* pfTypeCombo = edPf.findChild<QComboBox*>(QStringLiteral("FmeaTypeCombo"));
            auto* pfTypeDesc = edPf.findChild<QLabel*>(QStringLiteral("FmeaTypeDescLabel"));
            QVERIFY(pfTypeCombo != nullptr && pfTypeDesc != nullptr);
            QCOMPARE(pfTypeCombo->currentData().toString(), QStringLiteral("PFMEA"));
            QCOMPARE(pfTypeDesc->text(), fmeaTypeShortDescription(QStringLiteral("PFMEA")));
            QVERIFY(edPf.findChild<QWidget*>(QStringLiteral("DynField_four_m_category")) != nullptr);
            QVERIFY(edPf.findChild<QWidget*>(QStringLiteral("DynField_part_drawing_ref")) == nullptr);
        }

        // 4. Verify Automated vs Track/Field TestCase editors render distinct execution fields & persist edits
        {
            ArtifactEditorWidget edAuto(&ws, tcAuto.id, false);
            edAuto.show();
            QApplication::processEvents();
            auto* scriptField = edAuto.findChild<QLineEdit*>(QStringLiteral("DynField_script_path"));
            QVERIFY(scriptField != nullptr);
            QCOMPARE(scriptField->text(), QStringLiteral("tests/test_wd.py"));
            QVERIFY(edAuto.findChild<QWidget*>(QStringLiteral("DynField_test_venue")) == nullptr);

            // Edit and save via Edit -> Save buttons
            edAuto.setEditMode(true);
            scriptField->setText(QStringLiteral("tests/test_wd_v2.py"));
            for (auto* btn : edAuto.findChildren<QPushButton*>()) {
                if (btn->text().contains(QStringLiteral("Save"))) {
                    btn->click();
                    break;
                }
            }
            QApplication::processEvents();
            const auto reloaded = ws.findTestCaseById(tcAuto.id);
            QVERIFY(reloaded.has_value());
            QCOMPARE(reloaded->typeFields.value(QStringLiteral("script_path")), QStringLiteral("tests/test_wd_v2.py"));

            ArtifactEditorWidget edTrack(&ws, tcTrack.id, false);
            edTrack.show();
            QApplication::processEvents();
            QVERIFY(edTrack.findChild<QWidget*>(QStringLiteral("DynField_test_venue")) != nullptr);
            QVERIFY(edTrack.findChild<QWidget*>(QStringLiteral("DynField_script_path")) == nullptr);
        }

        // 5. Verify MainWindow + ArtifactInspectorDock displays type-specific rows for ChangeRequest & Epic
        MainWindow win;
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();
        auto* inspector = win.findChild<QDockWidget*>(QStringLiteral("ArtifactInspectorDock"));
        QVERIFY(inspector != nullptr);
        auto* tasksView = win.findChild<TasksView*>();
        QVERIFY(tasksView != nullptr);

        emit tasksView->artifactSelected(cr.id);
        QApplication::processEvents();
        QString crInspectorText;
        for (auto* lbl : inspector->findChildren<QLabel*>()) crInspectorText += lbl->text() + QLatin1Char(' ');
        QVERIFY(crInspectorText.contains(QStringLiteral("Approved")));
        QVERIFY(crInspectorText.contains(QStringLiteral("+$28/pack")));

        emit tasksView->artifactSelected(epic.id);
        QApplication::processEvents();
        QString epicInspectorText;
        for (auto* lbl : inspector->findChildren<QLabel*>()) epicInspectorText += lbl->text() + QLatin1Char(' ');
        QVERIFY(epicInspectorText.contains(QStringLiteral("VP Engineering")));
    }

    void wave1bProfileDirtyStateCommentsAndWiki() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        // 1. Verify AppSettings::userName / userEmail and SettingsDialog Engineer Profile group
        QVERIFY(!AppSettings::userName().isEmpty());
        QCOMPARE(AppSettings::userEmail(), QString());
        AppSettings::setUserName(QStringLiteral("Ada Lovelace"));
        AppSettings::setUserEmail(QStringLiteral("ada@eng.example"));
        QCOMPARE(AppSettings::userName(), QStringLiteral("Ada Lovelace"));
        QCOMPARE(AppSettings::userEmail(), QStringLiteral("ada@eng.example"));

        {
            SettingsDialog dlg;
            auto* nameEdit = dlg.findChild<QLineEdit*>(QStringLiteral("SettingsUserNameEdit"));
            auto* emailEdit = dlg.findChild<QLineEdit*>(QStringLiteral("SettingsUserEmailEdit"));
            QVERIFY(nameEdit != nullptr);
            QVERIFY(emailEdit != nullptr);
            QCOMPARE(nameEdit->text(), QStringLiteral("Ada Lovelace"));
            QCOMPARE(emailEdit->text(), QStringLiteral("ada@eng.example"));

            nameEdit->setText(QStringLiteral("Grace Hopper"));
            emailEdit->setText(QStringLiteral("grace@navy.example"));
            auto* bb = dlg.findChild<QDialogButtonBox*>();
            QVERIFY(bb != nullptr);
            bb->button(QDialogButtonBox::Ok)->click();
            QApplication::processEvents();
            QCOMPARE(AppSettings::userName(), QStringLiteral("Grace Hopper"));
            QCOMPARE(AppSettings::userEmail(), QStringLiteral("grace@navy.example"));
        }

        // 2. Seed workspace for dirty-state, structured comments, WorkItem version bump, Wiki & YAML warnings
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Wave 1B Test"), QStringLiteral("W1B"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            WorkItem task;
            task.id = QStringLiteral("W1B-TASK-001");
            task.workItemType = QStringLiteral("Task");
            task.summary = QStringLiteral("Calibrate Current Sensor");
            task.version = QStringLiteral("1.0");
            QVERIFY(seed.saveWorkItem(QString(), task));

            Milestone ms;
            ms.id = QStringLiteral("W1B-MS-001");
            ms.title = QStringLiteral("EVT Gate");
            ms.targetDate = QStringLiteral("2027-03-01");
            QVERIFY(seed.saveMilestone(QString(), ms));

            // Drop a malformed YAML file to verify parseWarnings() surface in MainWindow Warnings button
            QFile badYaml(tmp.path() + QStringLiteral("/tasks/W1B-TASK-CORRUPT.yaml"));
            QVERIFY(badYaml.open(QIODevice::WriteOnly | QIODevice::Text));
            badYaml.write("id: W1B-TASK-CORRUPT\nsummary: [unterminated\n");
            badYaml.close();
        }

        MainWindow win;
        win.resize(1360, 840);
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        // 3. Verify YAML parse warning is reflected in the top-bar Warnings button count
        QPushButton* warningsBtn = nullptr;
        for (auto* pb : win.findChildren<QPushButton*>()) {
            if (pb->text().startsWith(QStringLiteral("Warnings ("))) {
                warningsBtn = pb;
                break;
            }
        }
        QVERIFY(warningsBtn != nullptr);
        QVERIFY2(warningsBtn->text() != QStringLiteral("Warnings (0)"),
                 qPrintable(QStringLiteral("Expected YAML parse warning in count, got: %1").arg(warningsBtn->text())));

        // 4. Open W1B-TASK-001 in ArtifactEditorWidget -> test dirty state, tab indicator, save & version bump
        auto* tasksView = win.findChild<TasksView*>();
        QVERIFY(tasksView != nullptr);
        emit tasksView->requestOpenArtifactEditor(QStringLiteral("W1B-TASK-001"));
        QApplication::processEvents();

        ArtifactEditorWidget* ed = nullptr;
        for (auto* w : win.findChildren<ArtifactEditorWidget*>()) {
            if (w->artifactId() == QStringLiteral("W1B-TASK-001")) {
                ed = w;
                break;
            }
        }
        QVERIFY(ed != nullptr);
        QVERIFY(!ed->isDirty());

        auto* edDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_W1B-TASK-001"));
        QVERIFY(edDock != nullptr);
        QCOMPARE(edDock->editor(), ed);
        QVERIFY(!edDock->windowTitle().startsWith(QStringLiteral("● ")));

        // 4a. Post a tricky comment in Read-Only mode -> immediately saved to disk with structured fields intact!
        auto* commBody = ed->findChild<QLineEdit*>(QStringLiteral("ArtifactCommentBodyEdit"));
        auto* commBtn = ed->findChild<QPushButton*>(QStringLiteral("ArtifactAddCommentBtn"));
        QVERIFY(commBody != nullptr && commBtn != nullptr);
        const QString trickyBody = QStringLiteral("[2099-01-01] FakeAuthor: real note: check [bracket] value");
        commBody->setText(trickyBody);
        commBtn->click();
        QApplication::processEvents();
        QVERIFY(!ed->isDirty()); // Read-only comment persists immediately

        {
            WorkspaceService verifyWs;
            QVERIFY(verifyWs.openWorkspace(tmp.path()));
            const auto loaded = verifyWs.findWorkItemById(QStringLiteral("W1B-TASK-001"));
            QVERIFY(loaded.has_value());
            QCOMPARE(loaded->comments.size(), 1);
            QCOMPARE(loaded->comments[0].author, QStringLiteral("Grace Hopper"));
            QCOMPARE(loaded->comments[0].body, trickyBody);
        }

        // 4b. Enter Edit mode, modify summary -> dirtyChanged(true) & "● " prefix on tab
        QSignalSpy dirtySpy(ed, &ArtifactEditorWidget::dirtyChanged);
        ed->setEditMode(true);
        QApplication::processEvents();
        QVERIFY(!ed->isDirty());

        QLineEdit* summaryEdit = nullptr;
        for (auto* le : ed->findChildren<QLineEdit*>()) {
            if (le->text() == QStringLiteral("Calibrate Current Sensor")) {
                summaryEdit = le;
                break;
            }
        }
        QVERIFY(summaryEdit != nullptr);
        summaryEdit->setText(QStringLiteral("Calibrate Current Sensor (Rev 2)"));
        QApplication::processEvents();
        QVERIFY(ed->isDirty());
        QVERIFY(dirtySpy.count() >= 1);
        QVERIFY2(edDock->windowTitle().startsWith(QStringLiteral("● ")),
                 qPrintable(edDock->windowTitle()));

        // Save changes -> clears dirty, removes "● " prefix, auto-increments WorkItem version to 1.1!
        QVERIFY(ed->saveChanges());
        QApplication::processEvents();
        QVERIFY(!ed->isDirty());
        QVERIFY(!edDock->windowTitle().startsWith(QStringLiteral("● ")));

        {
            WorkspaceService verifyWs;
            QVERIFY(verifyWs.openWorkspace(tmp.path()));
            const auto loaded = verifyWs.findWorkItemById(QStringLiteral("W1B-TASK-001"));
            QVERIFY(loaded.has_value());
            QCOMPARE(loaded->summary, QStringLiteral("Calibrate Current Sensor (Rev 2)"));
            QCOMPARE(loaded->version, QStringLiteral("1.1"));
            QCOMPARE(loaded->comments.size(), 1);
            QCOMPARE(loaded->comments[0].body, trickyBody);
        }

        // 4c. External workspaceChanged() sync when clean (!isDirty()) reloads fields automatically
        {
            WorkspaceService sharedWs;
            QVERIFY(sharedWs.openWorkspace(tmp.path()));
            ArtifactEditorWidget edSync(&sharedWs, QStringLiteral("W1B-TASK-001"), false);
            QApplication::processEvents();
            QVERIFY(!edSync.isDirty());

            auto itemOpt = sharedWs.findWorkItemById(QStringLiteral("W1B-TASK-001"));
            QVERIFY(itemOpt.has_value());
            itemOpt->summary = QStringLiteral("Calibrate Current Sensor (External Sync)");
            QVERIFY(sharedWs.saveWorkItem(QString(), *itemOpt));
            QApplication::processEvents();

            auto* hdrTitle = edSync.findChild<QLabel*>(QStringLiteral("ArtifactHeaderTitle"));
            QVERIFY(hdrTitle != nullptr);
            QCOMPARE(hdrTitle->text(), QStringLiteral("Calibrate Current Sensor (External Sync)"));
        }

        // 5. Verify WikiView empty state hides Edit button, page selection, and dirty state tracking
        {
            WorkspaceService wikiWs;
            QVERIFY(wikiWs.openWorkspace(tmp.path()));
            // Remove any seeded wiki pages so we verify empty-state behavior first
            for (const auto& existingPage : wikiWs.repo().loadWikiPages(QString())) {
                QVERIFY(wikiWs.deleteWikiPage(QString(), existingPage.relativePath));
            }

            WikiView wikiView(&wikiWs);
            wikiView.setProject(QString());
            QApplication::processEvents();

            QPushButton* editBtn = nullptr;
            QPushButton* saveBtn = nullptr;
            for (auto* pb : wikiView.findChildren<QPushButton*>()) {
                if (pb->text() == QStringLiteral("Edit Page")) editBtn = pb;
                else if (pb->text() == QStringLiteral("Save")) saveBtn = pb;
            }
            QVERIFY(editBtn != nullptr && saveBtn != nullptr);
            QVERIFY(editBtn->isHidden()); // No wiki pages yet -> Edit button hidden!

            WikiPage p1;
            p1.relativePath = QStringLiteral("index.md");
            p1.content = QStringLiteral("# Home\n\nWelcome.\n");
            QVERIFY(wikiWs.saveWikiPage(QString(), p1));

            WikiPage p2;
            p2.relativePath = QStringLiteral("architecture/power.md");
            p2.content = QStringLiteral("# Power Architecture\n\n48V Bus.\n");
            QVERIFY(wikiWs.saveWikiPage(QString(), p2));

            wikiView.refresh();
            QApplication::processEvents();
            QVERIFY(!editBtn->isHidden());

            wikiView.selectPageByIdOrPath(QStringLiteral("WIKI:architecture/power.md"));
            QApplication::processEvents();
            auto* plainEdit = wikiView.findChild<QPlainTextEdit*>();
            QVERIFY(plainEdit != nullptr);
            QVERIFY(plainEdit->toPlainText().contains(QStringLiteral("Power Architecture")));

            // Enter edit mode, modify -> dirty, save -> clean & persisted
            editBtn->click();
            QApplication::processEvents();
            QVERIFY(!wikiView.isDirty());
            plainEdit->setPlainText(QStringLiteral("# Power Architecture\n\nUpdated 48V Bus Spec.\n"));
            QApplication::processEvents();
            QVERIFY(wikiView.isDirty());

            saveBtn->click();
            QApplication::processEvents();
            QVERIFY(!wikiView.isDirty());

            const auto savedPage = wikiWs.repo().loadWikiPage(QString(), QStringLiteral("architecture/power.md"));
            QVERIFY(savedPage.has_value());
            QVERIFY(savedPage->content.contains(QStringLiteral("Updated 48V Bus Spec.")));
        }

        AppSettings::resetToDefaults();
    }

    void ui01NavigationHistoryMouseButtonsAndShortcuts() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Nav Project"), QStringLiteral("NAV"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("evt_dvt_pvt")));

            Requirement req;
            req.id = QStringLiteral("NAV-REQ-001");
            req.title = QStringLiteral("Navigation Requirement");
            req.statement = QStringLiteral("The workbench SHALL support browser-style navigation history.");
            QVERIFY(seed.saveRequirement(QString(), req));

            WorkItem task;
            task.id = QStringLiteral("NAV-TASK-001");
            task.workItemType = QStringLiteral("Task");
            task.summary = QStringLiteral("Verify shortcuts");
            QVERIFY(seed.saveWorkItem(QString(), task));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.activateWindow();
        QApplication::processEvents();

        auto* navBar = win.findChild<QToolBar*>(QStringLiteral("MainToolBar"));
        auto* explorer = win.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
        auto* inspector = win.findChild<QDockWidget*>(QStringLiteral("ArtifactInspectorDock"));
        auto* actBack = win.findChild<QAction*>(QStringLiteral("ActionNavBack"));
        auto* actForward = win.findChild<QAction*>(QStringLiteral("ActionNavForward"));
        auto* actCloseTab = win.findChild<QAction*>(QStringLiteral("ActionCloseTab"));
        QVERIFY(navBar != nullptr);
        QVERIFY(explorer != nullptr);
        QVERIFY(inspector != nullptr);
        QVERIFY(actBack != nullptr);
        QVERIFY(actForward != nullptr);
        QVERIFY(actCloseTab != nullptr);

        // Verify &Navigate menu exists and New/Reload | Back/Forward are at the left start of MainToolBar
        bool foundNavMenu = false;
        for (auto* menuAct : win.menuBar()->actions()) {
            if (menuAct->text().contains(QStringLiteral("Navigate"))) {
                foundNavMenu = true;
                break;
            }
        }
        QVERIFY2(foundNavMenu, "Expected &Navigate menu in MainWindow menu bar");
        const auto tbActions = navBar->actions();
        QVERIFY(tbActions.size() >= 6);
        QVERIFY(tbActions[2]->isSeparator());
        QCOMPARE(tbActions[3], actBack);
        QCOMPARE(tbActions[4], actForward);
        QVERIFY(tbActions[5]->isSeparator());

        // Open workspace -> initial Dashboard location; Back & Forward both disabled
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();
        QVERIFY(!actBack->isEnabled());
        QVERIFY(!actForward->isEnabled());
        QVERIFY(!win.canNavigateBack());
        QVERIFY(!win.canNavigateForward());

        auto* workspaceDock = win.findChild<QDockWidget*>(QStringLiteral("WorkspaceDock"));
        QVERIFY(workspaceDock != nullptr);
        auto* stack = win.findChild<QStackedWidget*>(QStringLiteral("WorkspaceCenterStack"));
        QVERIFY(stack != nullptr);
        auto* dashView = win.findChild<ProjectHomeView*>();
        auto* reqView = win.findChild<RequirementsView*>();
        auto* testsView = win.findChild<TestsView*>();
        auto* fmeaView = win.findChild<FmeaView*>();
        QVERIFY(dashView && reqView && testsView && fmeaView);
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(dashView));

        auto* actReq = win.findChild<QAction*>(QStringLiteral("ActionModule_Requirements"));
        auto* actTests = win.findChild<QAction*>(QStringLiteral("ActionModule_Tests"));
        auto* actFmea = win.findChild<QAction*>(QStringLiteral("ActionModule_Fmea"));
        QVERIFY(actReq && actTests && actFmea);

        // 1. Switch Dashboard -> Requirements -> Tests; verify Back/Forward actions & module restoration
        actReq->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(reqView));
        QVERIFY(actBack->isEnabled());
        QVERIFY(!actForward->isEnabled());

        actTests->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(testsView));
        QVERIFY(actBack->isEnabled());
        QVERIFY(!actForward->isEnabled());

        // Back -> Requirements
        actBack->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(reqView));
        QVERIFY(actBack->isEnabled());
        QVERIFY(actForward->isEnabled());

        // Back -> Dashboard
        actBack->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(dashView));
        QVERIFY(!actBack->isEnabled());
        QVERIFY(actForward->isEnabled());

        // Forward -> Requirements
        actForward->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(reqView));
        QVERIFY(actBack->isEnabled());
        QVERIFY(actForward->isEnabled());

        // Forward -> Tests
        actForward->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(testsView));
        QVERIFY(actBack->isEnabled());
        QVERIFY(!actForward->isEnabled());

        // 2. Synthetic mouse side buttons (Qt::BackButton & Qt::ForwardButton) on a child widget inside MainWindow
        {
            const QPointF localPos(10.0, 10.0);
            const QPointF globalPos = testsView->mapToGlobal(localPos);
            QMouseEvent backEv(QEvent::MouseButtonPress, localPos, globalPos,
                               Qt::BackButton, Qt::BackButton, Qt::NoModifier);
            QApplication::sendEvent(testsView, &backEv);
            QApplication::processEvents();
            QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(reqView));
            QVERIFY(actBack->isEnabled());
            QVERIFY(actForward->isEnabled());
        }
        {
            const QPointF localPos(10.0, 10.0);
            const QPointF globalPos = reqView->mapToGlobal(localPos);
            QMouseEvent fwdEv(QEvent::MouseButtonPress, localPos, globalPos,
                              Qt::ForwardButton, Qt::ForwardButton, Qt::NoModifier);
            QApplication::sendEvent(reqView, &fwdEv);
            QApplication::processEvents();
            QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(testsView));
            QVERIFY(actBack->isEnabled());
            QVERIFY(!actForward->isEnabled());
        }

        // Verify Alt+Left / Alt+Right shortcuts and forward history truncation
        QTest::keyClick(&win, Qt::Key_Left, Qt::AltModifier);
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(reqView));
        QVERIFY(actForward->isEnabled());

        // Navigate to FMEA from Requirements -> truncates forward history (Tests)
        actFmea->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(fmeaView));
        QVERIFY(actBack->isEnabled());
        QVERIFY(!actForward->isEnabled());

        // 3. Open an ArtifactEditorDock -> history records editor dock -> Back/Forward toggles cleanly
        emit reqView->requestOpenArtifactEditor(QStringLiteral("NAV-REQ-001"));
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), 1);
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("NAV-REQ-001"));
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_NAV-REQ-001")) != nullptr);
        QVERIFY(actCloseTab->isEnabled());

        QTest::keyClick(&win, Qt::Key_Left, Qt::AltModifier);
        QApplication::processEvents();
        QVERIFY(win.activeEditorArtifactId().isEmpty());
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(fmeaView));

        QTest::keyClick(&win, Qt::Key_Right, Qt::AltModifier);
        QApplication::processEvents();
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("NAV-REQ-001"));

        // 4. Core Workbench Shortcuts: Ctrl+I (Inspector), Ctrl+B (Project Explorer), Ctrl+W (Close Editor)
        QVERIFY(inspector->isVisible());
        QVERIFY(explorer->isVisible());

        QTest::keyClick(&win, Qt::Key_I, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!inspector->isVisible());
        QTest::keyClick(&win, Qt::Key_I, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(inspector->isVisible());

        QTest::keyClick(&win, Qt::Key_B, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!explorer->isVisible());
        QTest::keyClick(&win, Qt::Key_B, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(explorer->isVisible());

        // Ctrl+W closes the active ArtifactEditorDock, leaving WorkspaceDock intact
        QCOMPARE(win.openEditorCount(), 1);
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("NAV-REQ-001"));
        QTest::keyClick(&win, Qt::Key_W, Qt::ControlModifier);
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), 0);
        QVERIFY(win.activeEditorArtifactId().isEmpty());
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_NAV-REQ-001")) == nullptr);
        QVERIFY(!actCloseTab->isEnabled());
        QVERIFY(!workspaceDock->isHidden());

        // Pressing Ctrl+W again on WorkspaceDock MUST NOT close WorkspaceDock
        QTest::keyClick(&win, Qt::Key_W, Qt::ControlModifier);
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), 0);
        QVERIFY(!workspaceDock->isHidden());

        AppSettings::resetToDefaults();
    }

    void ui02And03ExplorerPerspectivesBreadcrumbsQuickAccessAndGit() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Mars Rover"), QStringLiteral("MRV"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("evt_dvt_pvt")));

            ProjectConfig fwCfg;
            fwCfg.name = QStringLiteral("Firmware");
            fwCfg.prefix = QStringLiteral("FW");
            fwCfg.inherits = true;
            QVERIFY(seed.createSubproject(QString(), QStringLiteral("firmware"), fwCfg));

            ProjectConfig hwCfg;
            hwCfg.name = QStringLiteral("Hardware");
            hwCfg.prefix = QStringLiteral("HW");
            hwCfg.inherits = false;
            QVERIFY(seed.createSubproject(QString(), QStringLiteral("hardware"), hwCfg));

            Sprint sp;
            sp.id = QStringLiteral("MRV-SP-01");
            sp.name = QStringLiteral("Sprint-Alpha");
            sp.startDate = QStringLiteral("2026-12-01");
            sp.endDate = QStringLiteral("2026-12-31");
            sp.status = QStringLiteral("Active");
            QVERIFY(seed.saveSprint(QString(), sp));

            Requirement rRoot;
            rRoot.id = QStringLiteral("MRV-REQ-001");
            rRoot.title = QStringLiteral("System Power Budget");
            rRoot.statement = QStringLiteral("Total rover power SHALL stay below 120 W.");
            QVERIFY(seed.saveRequirement(QString(), rRoot));

            Requirement rFw;
            rFw.id = QStringLiteral("FW-REQ-001");
            rFw.title = QStringLiteral("Watchdog Heartbeat");
            rFw.statement = QStringLiteral("Firmware SHALL kick the hardware watchdog every 50 ms.");
            QVERIFY(seed.saveRequirement(QStringLiteral("subprojects/firmware"), rFw));

            WorkItem tRoot;
            tRoot.id = QStringLiteral("MRV-TASK-001");
            tRoot.workItemType = QStringLiteral("Task");
            tRoot.summary = QStringLiteral("Assemble chassis harness");
            QVERIFY(seed.saveWorkItem(QString(), tRoot));

            WorkItem tFw;
            tFw.id = QStringLiteral("FW-TASK-001");
            tFw.workItemType = QStringLiteral("Task");
            tFw.summary = QStringLiteral("Write CAN driver");
            QVERIFY(seed.saveWorkItem(QStringLiteral("subprojects/firmware"), tFw));

            WikiPage wp;
            wp.relativePath = QStringLiteral("index.md");
            wp.title = QStringLiteral("Firmware Architecture");
            wp.content = QStringLiteral("# Firmware Architecture\n\nWatchdog overview.\n");
            QVERIFY(seed.saveWikiPage(QStringLiteral("subprojects/firmware"), wp));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.activateWindow();

        QVERIFY(win.findChild<QFrame*>(QStringLiteral("GlobalContextStrip")) == nullptr);
        auto* mainToolBar = win.findChild<QToolBar*>(QStringLiteral("MainToolBar"));
        auto* statusGitBtn = win.statusBar()->findChild<QPushButton*>(QStringLiteral("StatusGitButton"));
        QVERIFY(mainToolBar != nullptr);
        QVERIFY(statusGitBtn != nullptr);
        QVERIFY(!mainToolBar->isVisible()); // Hidden on Welcome screen

        // Verify Classic Eclipse menu bar order: File, Edit, Navigate, Project, Window, Settings, Help
        QStringList menuTexts;
        for (auto* a : win.menuBar()->actions()) {
            menuTexts << a->text().remove(QLatin1Char('&'));
        }
        QCOMPARE(menuTexts, QStringList({
            QStringLiteral("File"), QStringLiteral("Edit"), QStringLiteral("Navigate"),
            QStringLiteral("Project"), QStringLiteral("Window"), QStringLiteral("Settings"),
            QStringLiteral("Help")
        }));

        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        // -----------------------------------------------------------------
        // 1. ProjectExplorerDock (pure Projects & Subprojects) + ViewsDock (dedicated Views dock)
        // -----------------------------------------------------------------
        auto* explorer = win.findChild<ProjectExplorerDock*>(QStringLiteral("ProjectExplorerDock"));
        auto* viewsDock = win.findChild<ViewsDock*>(QStringLiteral("ViewsDock"));
        QVERIFY(explorer != nullptr);
        QVERIFY(viewsDock != nullptr);
        QCOMPARE(explorer->windowTitle(), QStringLiteral("Project Explorer"));
        QCOMPARE(viewsDock->windowTitle(), QStringLiteral("Views"));
        QVERIFY(viewsDock->isVisible());

        auto* expTree = explorer->findChild<QTreeWidget*>(QStringLiteral("ProjectExplorerTree"));
        auto* viewsTree = viewsDock->findChild<QTreeWidget*>(QStringLiteral("ViewsTree"));
        QVERIFY(expTree != nullptr && viewsTree != nullptr);
        QCOMPARE(expTree->topLevelItemCount(), 1);
        QTreeWidgetItem* rootItem = expTree->topLevelItem(0);
        QVERIFY(rootItem != nullptr);
        QCOMPARE(rootItem->text(0), QStringLiteral("Mars Rover"));
        QVERIFY(rootItem->toolTip(0).contains(QStringLiteral("[MRV]")));
        QVERIFY(rootItem->isExpanded());
        // Pure project hierarchy: ONLY the 2 subprojects (no repeated 10 module children!)
        QCOMPARE(rootItem->childCount(), 2);

        QTreeWidgetItem* fwItem = nullptr;
        QTreeWidgetItem* hwItem = nullptr;
        for (int i = 0; i < rootItem->childCount(); ++i) {
            QTreeWidgetItem* ch = rootItem->child(i);
            if (ch->text(0) == QStringLiteral("Firmware")) fwItem = ch;
            if (ch->text(0) == QStringLiteral("Hardware")) hwItem = ch;
        }
        QVERIFY(fwItem != nullptr);
        QVERIFY(hwItem != nullptr);
        QVERIFY(fwItem->toolTip(0).contains(QStringLiteral("inherits")));
        QVERIFY(hwItem->toolTip(0).contains(QStringLiteral("custom")));
        QCOMPARE(fwItem->childCount(), 0);
        QCOMPARE(hwItem->childCount(), 0);

        // Enabling optional Prefix & Inheritance badges updates ProjectExplorer labels immediately
        AppSettings::setProjectExplorerShowPrefix(true);
        AppSettings::setProjectExplorerShowInheritance(true);
        explorer->refresh();
        QApplication::processEvents();
        rootItem = expTree->topLevelItem(0);
        QCOMPARE(rootItem->text(0), QStringLiteral("Mars Rover [MRV]"));
        fwItem = nullptr;
        hwItem = nullptr;
        for (int i = 0; i < rootItem->childCount(); ++i) {
            QTreeWidgetItem* ch = rootItem->child(i);
            if (ch->text(0).contains(QStringLiteral("Firmware [FW] [inherits]"))) fwItem = ch;
            if (ch->text(0).contains(QStringLiteral("Hardware [HW] [custom]"))) hwItem = ch;
        }
        QVERIFY(fwItem != nullptr);
        QVERIFY(hwItem != nullptr);
        AppSettings::setProjectExplorerShowPrefix(false);
        AppSettings::setProjectExplorerShowInheritance(false);
        explorer->refresh();
        QApplication::processEvents();
        rootItem = expTree->topLevelItem(0);
        fwItem = nullptr;
        hwItem = nullptr;
        for (int i = 0; i < rootItem->childCount(); ++i) {
            if (rootItem->child(i)->text(0) == QStringLiteral("Firmware")) fwItem = rootItem->child(i);
            if (rootItem->child(i)->text(0) == QStringLiteral("Hardware")) hwItem = rootItem->child(i);
        }
        QVERIFY(fwItem != nullptr);
        QVERIFY(hwItem != nullptr);

        // ViewsDock lists all 14 standalone first-class views flat by default with live root counts
        QCOMPARE(viewsTree->topLevelItemCount(), 14);
        QVERIFY(!viewsTree->rootIsDecorated());
        QCOMPARE(viewsTree->topLevelItem(0)->text(0), QStringLiteral("Project Home"));
        QCOMPARE(viewsTree->topLevelItem(1)->text(0), QStringLiteral("Requirements (2)"));
        QCOMPARE(viewsTree->topLevelItem(5)->text(0), QStringLiteral("Traceability"));
        QCOMPARE(viewsTree->topLevelItem(7)->text(0), QStringLiteral("Kanban Board"));
        QCOMPARE(viewsTree->topLevelItem(8)->text(0), QStringLiteral("Gantt Timeline"));
        QCOMPARE(viewsTree->topLevelItem(9)->text(0), QStringLiteral("Calendar"));
        QVERIFY(viewsTree->topLevelItem(10)->text(0).startsWith(QStringLiteral("Milestones (")));
        QVERIFY(viewsTree->topLevelItem(11)->text(0).startsWith(QStringLiteral("Sprints & Backlog (")));
        QCOMPARE(viewsTree->topLevelItem(12)->text(0), QStringLiteral("Lifecycle & Gates"));
        QVERIFY(viewsTree->topLevelItem(13)->text(0).startsWith(QStringLiteral("Baselines (")));

        // Optional category grouping in ViewsDock (default false -> toggle true -> 4 categories with 14 nested views)
        {
            QCOMPARE(AppSettings::viewsDockGroupByCategory(), false);
            {
                SettingsDialog sdlg;
                auto* grpCheck = sdlg.findChild<QCheckBox*>(QStringLiteral("SettingsViewsGroupByCategoryCheck"));
                QVERIFY(grpCheck != nullptr);
                QCOMPARE(grpCheck->isChecked(), false);
                grpCheck->setChecked(true);
                auto* bb = sdlg.findChild<QDialogButtonBox*>();
                QVERIFY(bb != nullptr);
                bb->button(QDialogButtonBox::Ok)->click();
                QApplication::processEvents();
            }
            QCOMPARE(AppSettings::viewsDockGroupByCategory(), true);
            viewsDock->refresh();
            QApplication::processEvents();
            QVERIFY(viewsTree->rootIsDecorated());
            QCOMPARE(viewsTree->topLevelItemCount(), 4);
            QCOMPARE(viewsTree->topLevelItem(0)->text(0), QStringLiteral("Overview"));
            QCOMPARE(viewsTree->topLevelItem(0)->childCount(), 1);
            QCOMPARE(viewsTree->topLevelItem(1)->text(0), QStringLiteral("Engineering"));
            QCOMPARE(viewsTree->topLevelItem(1)->childCount(), 5);
            QCOMPARE(viewsTree->topLevelItem(2)->text(0), QStringLiteral("Planning"));
            QCOMPARE(viewsTree->topLevelItem(2)->childCount(), 6);
            QCOMPARE(viewsTree->topLevelItem(3)->text(0), QStringLiteral("Governance"));
            QCOMPARE(viewsTree->topLevelItem(3)->childCount(), 2);

            // Clicking a category header must NOT emit moduleSelected
            QSignalSpy catClickSpy(viewsDock, &ViewsDock::moduleSelected);
            emit viewsTree->itemClicked(viewsTree->topLevelItem(2), 0);
            QApplication::processEvents();
            QCOMPARE(catClickSpy.count(), 0);

            // Restore flat default
            AppSettings::setViewsDockGroupByCategory(false);
            viewsDock->refresh();
            QApplication::processEvents();
            QCOMPARE(viewsTree->topLevelItemCount(), 14);
        }

        // Click Firmware in ProjectExplorer -> switches scope, inherits parent Project Home & updates ViewsDock counts
        QSignalSpy projSpy(explorer, &ProjectExplorerDock::projectSelected);
        emit expTree->itemClicked(fwItem, 0);
        QApplication::processEvents();
        QCOMPARE(projSpy.count(), 1);
        QCOMPARE(projSpy.at(0).at(0).toString(), QStringLiteral("subprojects/firmware"));
        QCOMPARE(viewsTree->topLevelItem(1)->text(0), QStringLiteral("Requirements (1)"));
        QCOMPARE(viewsTree->topLevelItem(2)->text(0), QStringLiteral("Wiki (1)"));
        if (auto* home = win.findChild<ProjectHomeView*>()) {
            QVERIFY(home->isInherited());
        }

        // Click Requirements (1) in ViewsDock -> emits moduleSelected & switches view
        QSignalSpy modSpy(viewsDock, &ViewsDock::moduleSelected);
        emit viewsTree->itemClicked(viewsTree->topLevelItem(1), 0);
        QApplication::processEvents();
        QCOMPARE(modSpy.count(), 1);
        QCOMPARE(modSpy.at(0).at(0).value<ModuleKind>(), ModuleKind::Requirements);

        // Verify footer workspace label shows concise Folder path without redundant Scope text
        bool sawFolderLabel = false;
        for (auto* lbl : win.statusBar()->findChildren<QLabel*>()) {
            if (lbl->text().startsWith(QStringLiteral("Folder: "))) {
                sawFolderLabel = true;
                QVERIFY2(!lbl->text().contains(QStringLiteral("Scope:")), qPrintable(lbl->text()));
            }
        }
        QVERIFY(sawFolderLabel);

        auto* workspaceDock = win.findChild<QDockWidget*>(QStringLiteral("WorkspaceDock"));
        QVERIFY(workspaceDock != nullptr);
        QCOMPARE(win.tabPosition(Qt::TopDockWidgetArea), QTabWidget::North);
        auto* stack = win.findChild<QStackedWidget*>(QStringLiteral("WorkspaceCenterStack"));
        auto* reqView = win.findChild<RequirementsView*>();
        auto* tasksView = win.findChild<TasksView*>();
        auto* scheduleView = win.findChild<ScheduleView*>();
        auto* lifecycleView = win.findChild<LifecycleView*>();
        auto* testsView = win.findChild<TestsView*>();
        auto* fmeaView = win.findChild<FmeaView*>();
        auto* dashView = win.findChild<ProjectHomeView*>();
        QVERIFY(stack && reqView && tasksView && scheduleView && lifecycleView && testsView && fmeaView && dashView);
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(reqView));

        // Duplicate local "Subprojects" checkboxes must be hidden inside MainWindow across all scoped views
        for (QWidget* view : std::initializer_list<QWidget*>{reqView, tasksView, testsView, fmeaView, scheduleView}) {
            bool foundLocalSubs = false;
            for (auto* cb : view->findChildren<QCheckBox*>()) {
                if (cb->text().contains(QStringLiteral("Subprojects"))) {
                    foundLocalSubs = true;
                    QVERIFY2(cb->isHidden(),
                             qPrintable(QStringLiteral("Expected local Subprojects checkbox hidden in %1")
                                            .arg(QLatin1String(view->metaObject()->className()))));
                }
            }
            QVERIFY(foundLocalSubs);
        }

        // Explorer filter matches project & subproject names cleanly
        auto* expSearch = explorer->findChild<QLineEdit*>(QStringLiteral("ProjectExplorerSearchEdit"));
        QVERIFY(expSearch != nullptr);
        expSearch->setText(QStringLiteral("Hardware"));
        QApplication::processEvents();
        QVERIFY(!rootItem->isHidden());
        QVERIFY(fwItem->isHidden());
        QVERIFY(!hwItem->isHidden());
        expSearch->clear();
        QApplication::processEvents();
        QVERIFY(!fwItem->isHidden());
        QVERIFY(!hwItem->isHidden());

        // -----------------------------------------------------------------
        // 2. Unified MainToolBar Breadcrumbs + Global "Subprojects" + Footer Phase/Sprint
        // -----------------------------------------------------------------
        QVERIFY(mainToolBar->isVisible());
        auto* bcRoot = mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbProj_root"));
        auto* bcSub = mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbProj_1"));
        auto* bcMod = mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbModuleBtn"));
        QVERIFY(bcRoot && bcSub && bcMod);
        QCOMPARE(bcRoot->text(), QStringLiteral("Mars Rover"));
        QCOMPARE(bcSub->text(), QStringLiteral("Firmware"));
        QCOMPARE(bcMod->text(), QStringLiteral("Requirements"));

        // Click Root breadcrumb -> switches scope back to Mars Rover root
        bcRoot->click();
        QApplication::processEvents();
        QVERIFY(mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbProj_1")) == nullptr);

        // Toggle Global "Subprojects" on MainToolBar off -> RequirementsView excludes FW-REQ-001 (1 row instead of 2)
        auto* globalSubsCheck = mainToolBar->findChild<QCheckBox*>(QStringLiteral("GlobalIncludeSubprojectsCheck"));
        QVERIFY(globalSubsCheck != nullptr);
        QVERIFY(globalSubsCheck->isVisible());
        QVERIFY(globalSubsCheck->isChecked());
        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        QVERIFY(doorsGrid != nullptr);
        QCOMPARE(doorsGrid->topLevelItemCount(), 2);

        globalSubsCheck->setChecked(false);
        QApplication::processEvents();
        QCOMPARE(doorsGrid->topLevelItemCount(), 1);
        QCOMPARE(doorsGrid->topLevelItem(0)->text(0), QStringLiteral("MRV-REQ-001"));

        globalSubsCheck->setChecked(true);
        QApplication::processEvents();
        QCOMPARE(doorsGrid->topLevelItemCount(), 2);

        // Active Phase & Sprint buttons live in footer statusBar() and are clickable
        auto* phaseBtn = win.statusBar()->findChild<QPushButton*>(QStringLiteral("ContextPhaseButton"));
        auto* sprintBtn = win.statusBar()->findChild<QPushButton*>(QStringLiteral("ContextSprintButton"));
        QVERIFY(phaseBtn != nullptr && phaseBtn->isVisible());
        QVERIFY(sprintBtn != nullptr && sprintBtn->isVisible());
        QVERIFY(sprintBtn->text().contains(QStringLiteral("Sprint-Alpha")));

        phaseBtn->click();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(lifecycleView));
        auto* lcPages = lifecycleView->findChild<QStackedWidget*>(QStringLiteral("LifecyclePagesStack"));
        QVERIFY(lcPages != nullptr);
        QCOMPARE(lcPages->currentIndex(), 0); // Lifecycle & Gates
        QVERIFY(lifecycleView->findChild<QTabWidget*>(QString(), Qt::FindDirectChildrenOnly) == nullptr);

        sprintBtn->click();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(scheduleView));
        auto* schedPages = scheduleView->findChild<QStackedWidget*>(QStringLiteral("SchedulePagesStack"));
        QVERIFY(schedPages != nullptr);
        QCOMPARE(schedPages->count(), 4);
        QCOMPARE(schedPages->currentIndex(), 3); // Sprints & Backlog
        QVERIFY(scheduleView->findChild<QTabWidget*>() == nullptr);
        QCOMPARE(workspaceDock->windowTitle(), QStringLiteral("Sprints && Backlog"));

        // Verify Kanban Board, Baselines, and zero inner tab bars on Tasks/Schedule/Lifecycle vs kept tabs on Tests/FMEA
        auto* actKanbanMod = win.findChild<QAction*>(QStringLiteral("ActionModule_Kanban"));
        auto* actBaselinesMod = win.findChild<QAction*>(QStringLiteral("ActionModule_Baselines"));
        QVERIFY(actKanbanMod != nullptr && actBaselinesMod != nullptr);
        actKanbanMod->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(tasksView));
        auto* tasksPages = tasksView->findChild<QStackedWidget*>(QStringLiteral("TasksPagesStack"));
        QVERIFY(tasksPages != nullptr);
        QCOMPARE(tasksPages->currentIndex(), 1); // Kanban Board
        QVERIFY(tasksView->findChild<QTabWidget*>() == nullptr);

        actBaselinesMod->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(lifecycleView));
        QCOMPARE(lcPages->currentIndex(), 1); // Baselines

        // TestsView is unified with ZERO inner QTabWidget (Plans/Suites live in OutlineDock); FMEA retains its 2-tab QTabWidget
        QVERIFY(testsView->findChild<QTabWidget*>() == nullptr);
        auto* fmeaTabsCheck = fmeaView->findChild<QTabWidget*>();
        QVERIFY(fmeaTabsCheck != nullptr && fmeaTabsCheck->count() == 2);

        // Switch to TasksView (Tree) for Layout Slot F1 test
        auto* actTasksMod = win.findChild<QAction*>(QStringLiteral("ActionModule_Tasks"));
        QVERIFY(actTasksMod != nullptr);
        actTasksMod->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(tasksView));
        QCOMPARE(tasksPages->currentIndex(), 0); // Work Breakdown Tree

        // -----------------------------------------------------------------
        // 3. Custom Interface Layout Slots (Ctrl+F1..F12 Save / F1..F12 Load) & Reset Layout
        // -----------------------------------------------------------------
        QVERIFY(win.findChild<QWidget*>(QStringLiteral("PerspectiveSwitcher")) == nullptr);
        QVERIFY(win.findChild<QAction*>(QStringLiteral("ActionPerspective_Overview")) == nullptr);
        QVERIFY(win.findChild<QAction*>(QStringLiteral("ActionPerspective_Engineering")) == nullptr);

        auto* actSaveF1 = win.findChild<QAction*>(QStringLiteral("ActionSaveLayout_1"));
        auto* actLoadF1 = win.findChild<QAction*>(QStringLiteral("ActionLoadLayout_1"));
        auto* actSaveF12 = win.findChild<QAction*>(QStringLiteral("ActionSaveLayout_12"));
        auto* actLoadF12 = win.findChild<QAction*>(QStringLiteral("ActionLoadLayout_12"));
        QVERIFY(actSaveF1 && actLoadF1 && actSaveF12 && actLoadF12);
        QCOMPARE(actSaveF1->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_F1));
        QCOMPARE(actLoadF1->shortcut(), QKeySequence(Qt::Key_F1));
        QCOMPARE(actSaveF12->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_F12));
        QCOMPARE(actLoadF12->shortcut(), QKeySequence(Qt::Key_F12));

        // Save custom interface (TasksView + hidden Inspector) into Slot F1 via Ctrl+F1
        auto* inspector = win.findChild<QDockWidget*>(QStringLiteral("ArtifactInspectorDock"));
        QVERIFY(inspector != nullptr);
        inspector->hide();
        QApplication::processEvents();
        QVERIFY(!inspector->isVisible());
        QVERIFY(!win.hasInterfaceLayoutSlot(1));
        actSaveF1->trigger();
        QApplication::processEvents();
        QVERIFY(win.hasInterfaceLayoutSlot(1));

        // Switch to TestsView and show Inspector, then save into Slot F12
        auto* actTestsMod = win.findChild<QAction*>(QStringLiteral("ActionModule_Tests"));
        QVERIFY(actTestsMod != nullptr);
        actTestsMod->trigger();
        inspector->show();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(testsView));
        QVERIFY(inspector->isVisible());
        actSaveF12->trigger();
        QApplication::processEvents();
        QVERIFY(win.hasInterfaceLayoutSlot(12));

        // Load Slot F1 -> restores TasksView AND hidden Inspector
        actLoadF1->trigger();
        QApplication::processEvents();
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(tasksView));
        QVERIFY(!inspector->isVisible());

        // Focus Mode (Ctrl+M): hides ONLY docked panels, leaves floating docks untouched, restores on 2nd press
        QVERIFY(win.findChild<QAction*>(QStringLiteral("ActionSaveDockLayout_1")) == nullptr);
        QVERIFY(win.findChild<QAction*>(QStringLiteral("ActionLoadDockLayout_1")) == nullptr);
        auto* actFocusMode = win.findChild<QAction*>(QStringLiteral("ActionToggleFocusMode"));
        QVERIFY(actFocusMode != nullptr);
        QCOMPARE(actFocusMode->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_M));

        // Verify redundant inner tree headers are hidden in Project Explorer and Outline docks
        auto* outlineDock = win.findChild<QDockWidget*>(QStringLiteral("OutlineDock"));
        QVERIFY(outlineDock != nullptr);
        auto* outlineTreeCheck = outlineDock->findChild<QTreeWidget*>(QStringLiteral("OutlineTree"));
        QVERIFY(outlineTreeCheck != nullptr);
        QVERIFY(expTree->isHeaderHidden());
        QVERIFY(outlineTreeCheck->isHeaderHidden());

        // Setup: Explorer & Inspector are docked and visible; Outline is floating and visible
        explorer->setFloating(false);
        explorer->show();
        inspector->setFloating(false);
        inspector->show();
        outlineDock->setFloating(true);
        outlineDock->show();
        QApplication::processEvents();
        QVERIFY(!win.isFocusModeActive());
        QVERIFY(explorer->isVisible() && !explorer->isFloating());
        QVERIFY(inspector->isVisible() && !inspector->isFloating());
        QVERIFY(outlineDock->isVisible() && outlineDock->isFloating());

        // 1st Ctrl+M -> hides docked Explorer & Inspector, leaves floating Outline untouched!
        actFocusMode->trigger();
        QApplication::processEvents();
        QVERIFY(win.isFocusModeActive());
        QVERIFY(actFocusMode->isChecked());
        QVERIFY(explorer->isHidden());
        QVERIFY(inspector->isHidden());
        QVERIFY(!outlineDock->isHidden() && outlineDock->isFloating());

        // 2nd Ctrl+M -> restores docked Explorer & Inspector, floating Outline still untouched!
        actFocusMode->trigger();
        QApplication::processEvents();
        QVERIFY(!win.isFocusModeActive());
        QVERIFY(!actFocusMode->isChecked());
        QVERIFY(!explorer->isHidden() && !explorer->isFloating());
        QVERIFY(!inspector->isHidden() && !inspector->isFloating());
        QVERIFY(!outlineDock->isHidden() && outlineDock->isFloating());

        // Reset Panel Layout restores default balanced docks (and re-docks Outline)
        auto* actResetLayout = win.findChild<QAction*>(QStringLiteral("ActionResetLayout"));
        QVERIFY(actResetLayout != nullptr);
        actResetLayout->trigger();
        QApplication::processEvents();
        QVERIFY(explorer->isVisible());
        QVERIFY(inspector->isVisible());
        QVERIFY(!outlineDock->isFloating());

        // Verify global PopupWindowHeader is automatically attached to popup QDialogs
        {
            QDialog testPopup(&win);
            testPopup.setWindowTitle(QStringLiteral("Suspect Links Review"));
            auto* popLay = new QVBoxLayout(&testPopup);
            popLay->addWidget(new QLabel(QStringLiteral("Body"), &testPopup));
            testPopup.show();
            QApplication::processEvents();
            auto* hdr = testPopup.findChild<QFrame*>(QStringLiteral("PopupWindowHeader"));
            QVERIFY(hdr != nullptr);
            QCOMPARE(popLay->menuBar(), static_cast<QWidget*>(hdr));
            auto* titleLbl = hdr->findChild<QLabel*>(QStringLiteral("PopupHeaderTitleLabel"));
            auto* closeBtn = hdr->findChild<QToolButton*>(QStringLiteral("PopupHeaderCloseButton"));
            QVERIFY(titleLbl && closeBtn);
            QCOMPARE(titleLbl->text(), QStringLiteral("Suspect Links Review"));
            testPopup.setWindowTitle(QStringLiteral("Updated Popup Title"));
            QCOMPARE(titleLbl->text(), QStringLiteral("Updated Popup Title"));
            closeBtn->click();
            QApplication::processEvents();
            QVERIFY(!testPopup.isVisible());
        }

        win.activateWindow();
        win.setFocus();
        QApplication::processEvents();

        // -----------------------------------------------------------------
        // 4. Unified Quick Access (Ctrl+K / Ctrl+3): Commands, FTS5 search, Keyboard nav
        // -----------------------------------------------------------------
        auto* quickEdit = win.findChild<QLineEdit*>(QStringLiteral("QuickAccessEdit"));
        auto* quickPopup = win.findChild<QListWidget*>(QStringLiteral("QuickAccessPopup"));
        QVERIFY(quickEdit && quickPopup);

        // Ctrl+K focuses Quick Access and opens command list immediately
        QTest::keyClick(&win, Qt::Key_K, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(quickPopup->isVisible());
        QVERIFY(quickPopup->count() > 5);

        // Type "> Load Layout F12" and press Enter -> switches back to saved TestsView layout
        quickEdit->setText(QStringLiteral("> Load Layout F12"));
        QApplication::processEvents();
        QVERIFY(quickPopup->isVisible());
        QTest::keyClick(quickEdit, Qt::Key_Return);
        QApplication::processEvents();
        QVERIFY(!quickPopup->isVisible());
        QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(testsView));

        // Ctrl+3 opens Quick Access; FTS5 search for "Watchdog" finds FW-REQ-001; Down/Up/Enter opens ArtifactEditorDock
        QTest::keyClick(&win, Qt::Key_3, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(quickPopup->isVisible());
        quickEdit->setText(QStringLiteral("FW-REQ-001"));
        QApplication::processEvents();
        QVERIFY(quickPopup->isVisible());
        QTest::keyClick(quickEdit, Qt::Key_Down);
        QTest::keyClick(quickEdit, Qt::Key_Up);
        QTest::keyClick(quickEdit, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), 1);
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("FW-REQ-001"));
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_FW-REQ-001")) != nullptr);
        auto* bcArt = mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbArtifactBtn"));
        QVERIFY(bcArt != nullptr);
        QCOMPARE(bcArt->text(), QStringLiteral("FW-REQ-001"));

        // Edit -> Clone Selected Artifact clones FW-REQ-001 and opens the cloned ArtifactEditorDock
        auto* actClone = win.findChild<QAction*>(QStringLiteral("ActionCloneArtifact"));
        QVERIFY(actClone != nullptr);
        actClone->trigger();
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), 2);

        // Clicking module breadcrumb returns to WorkspaceDock cleanly
        bcMod = mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbModuleBtn"));
        QVERIFY(bcMod != nullptr);
        bcMod->click();
        QApplication::processEvents();
        QVERIFY(win.activeEditorArtifactId().isEmpty());
        QVERIFY(mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbArtifactBtn")) == nullptr);

        // Escape closes Quick Access popup cleanly
        QTest::keyClick(&win, Qt::Key_K, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(quickPopup->isVisible());
        QTest::keyClick(quickEdit, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!quickPopup->isVisible());

        // -----------------------------------------------------------------
        // 5. Async Git Status Bar: hidden for non-git workspace, live for git repo
        // -----------------------------------------------------------------
        QTest::qWait(150);
        QApplication::processEvents();
        QVERIFY(!statusGitBtn->isVisible());

        const QString gitExe = QStandardPaths::findExecutable(QStringLiteral("git"));
        if (!gitExe.isEmpty()) {
            QTemporaryDir gitTmp;
            QVERIFY(gitTmp.isValid());
            {
                WorkspaceService seed;
                auto cfg = makeDefaultProjectConfig(QStringLiteral("Git Repo Proj"), QStringLiteral("GIT"), QStringLiteral("generic"));
                QVERIFY(seed.createWorkspace(gitTmp.path(), cfg, false, QStringLiteral("evt_dvt_pvt")));
            }
            auto runGit = [&](const QStringList& args) -> bool {
                QProcess p;
                p.setWorkingDirectory(gitTmp.path());
                p.start(gitExe, args);
                return p.waitForFinished(5000) && p.exitCode() == 0;
            };
            if (runGit({QStringLiteral("init")}) &&
                runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")}) &&
                runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Test User")}) &&
                runGit({QStringLiteral("add"), QStringLiteral(".")}) &&
                runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("Initial commit")})) {
                // Modify project.yaml so we have 1 modified file
                QFile pf(gitTmp.path() + QStringLiteral("/project.yaml"));
                QVERIFY(pf.open(QIODevice::Append | QIODevice::Text));
                pf.write("\n# git status test modification\n");
                pf.close();

                win.openWorkspacePath(gitTmp.path());
                QTRY_VERIFY_WITH_TIMEOUT(statusGitBtn->isVisible(), 4000);
                QVERIFY2(statusGitBtn->text().startsWith(QStringLiteral("Git: ")),
                         qPrintable(statusGitBtn->text()));
                QVERIFY2(statusGitBtn->text().contains(QStringLiteral("(1 mod)")),
                         qPrintable(statusGitBtn->text()));
            }
        }

        AppSettings::resetToDefaults();
    }

    void ui04And05OutlineDockAndWorkbenchBottomDock() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Orbiter X"), QStringLiteral("ORB"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("nasa_se")));

            RequirementSpec spec1;
            spec1.id = QStringLiteral("ORB-RSPEC-001");
            spec1.docType = QStringLiteral("SyRS");
            spec1.title = QStringLiteral("Powertrain System Spec");
            QVERIFY(seed.saveRequirementSpec(QString(), spec1));

            RequirementSpec spec2;
            spec2.id = QStringLiteral("ORB-RSPEC-002");
            spec2.docType = QStringLiteral("HRS");
            spec2.title = QStringLiteral("Avionics Hardware Spec");
            QVERIFY(seed.saveRequirementSpec(QString(), spec2));

            Requirement sec1;
            sec1.id = QStringLiteral("ORB-SEC-001");
            sec1.specId = spec1.id;
            sec1.itemKind = QStringLiteral("Heading");
            sec1.title = QStringLiteral("High Voltage Safety");
            QVERIFY(seed.saveRequirement(QString(), sec1));

            Requirement sec1Sub;
            sec1Sub.id = QStringLiteral("ORB-SEC-002");
            sec1Sub.specId = spec1.id;
            sec1Sub.parentReqId = sec1.id;
            sec1Sub.itemKind = QStringLiteral("Heading");
            sec1Sub.title = QStringLiteral("Isolation Monitoring");
            QVERIFY(seed.saveRequirement(QString(), sec1Sub));

            Requirement rCovered;
            rCovered.id = QStringLiteral("ORB-REQ-001");
            rCovered.specId = spec1.id;
            rCovered.parentReqId = sec1Sub.id;
            rCovered.title = QStringLiteral("Leaf Isolation Cutoff Req");
            rCovered.statement = QStringLiteral("The IMD SHALL trip within 100 ms.");
            rCovered.version = QStringLiteral("1.0");
            QVERIFY(seed.saveRequirement(QString(), rCovered));

            Requirement rUncovered;
            rUncovered.id = QStringLiteral("ORB-REQ-002");
            rUncovered.specId = spec2.id;
            rUncovered.title = QStringLiteral("Leaf Watchdog Reset Req");
            rUncovered.statement = QStringLiteral("Avionics MCU SHALL reset on watchdog timeout.");
            QVERIFY(seed.saveRequirement(QString(), rUncovered));

            TestSuite suite;
            suite.id = QStringLiteral("ORB-TSUITE-001");
            suite.title = QStringLiteral("HV Safety Suite");
            QVERIFY(seed.saveTestSuite(QString(), suite));

            TestCase tc;
            tc.id = QStringLiteral("ORB-TC-001");
            tc.suiteId = suite.id;
            tc.title = QStringLiteral("Verify IMD Cutoff Latency");
            QVERIFY(seed.saveTestCase(QString(), tc));
            QVERIFY(seed.addLink(tc.id, rCovered.id, QStringLiteral("verifies")));

            // Mutate rCovered so tc -> rCovered becomes a Suspect Link
            rCovered.statement = QStringLiteral("The IMD SHALL trip within 50 ms.");
            rCovered.version = QStringLiteral("1.1");
            QVERIFY(seed.saveRequirement(QString(), rCovered));

            FmeaAnalysis fa;
            fa.id = QStringLiteral("ORB-FMEA-001");
            fa.title = QStringLiteral("HV Bus DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QString(), fa));

            FmeaItem fm;
            fm.id = QStringLiteral("ORB-FM-001");
            fm.analysisId = fa.id;
            fm.itemComponent = QStringLiteral("Contactor");
            fm.failureMode = QStringLiteral("Welded contacts");
            fm.severity = 9;
            fm.occurrence = 6;
            fm.detection = 5;
            fm.riskStatus = QStringLiteral("Open");
            QVERIFY(seed.saveFmeaItem(QString(), fm));

            WikiPage wp;
            wp.relativePath = QStringLiteral("arch/design.md");
            wp.title = QStringLiteral("System Design");
            wp.content = QStringLiteral(
                "# Architecture Overview\n\nIntro text.\n\n"
                "## Power Subsystem\n\nDetails.\n\n"
                "### Isolation Stage\n\nMore details.\n\n"
                "## Avionics Bus\n\nCAN details.\n");
            QVERIFY(seed.saveWikiPage(QString(), wp));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.activateWindow();

        auto* outlineDock = win.findChild<OutlineDock*>(QStringLiteral("OutlineDock"));
        auto* bottomDock = win.findChild<WorkbenchBottomDock*>(QStringLiteral("WorkbenchBottomDock"));
        auto* explorerDock = win.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
        auto* inspectorDock = win.findChild<QDockWidget*>(QStringLiteral("ArtifactInspectorDock"));
        QVERIFY(outlineDock && bottomDock && explorerDock && inspectorDock);

        // Hidden on Welcome screen
        QVERIFY(!outlineDock->isVisible());
        QVERIFY(!bottomDock->isAnyVisible());

        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        // -----------------------------------------------------------------
        // 1. Custom Layout Slots (Ctrl+F2 Save / F2 Load) & Switch to Requirements
        // -----------------------------------------------------------------
        auto* actReqMod = win.findChild<QAction*>(QStringLiteral("ActionModule_Requirements"));
        QVERIFY(actReqMod != nullptr);
        actReqMod->trigger();
        outlineDock->show();
        outlineDock->raise();
        bottomDock->showAll(WorkbenchBottomDock::Tab::Problems);
        QApplication::processEvents();
        QVERIFY(win.saveInterfaceLayoutSlot(2));

        bottomDock->hideAll();
        outlineDock->hide();
        QApplication::processEvents();
        QVERIFY(!bottomDock->isAnyVisible());
        QVERIFY(!outlineDock->isVisible());

        QVERIFY(win.loadInterfaceLayoutSlot(2));
        QApplication::processEvents();
        QVERIFY(explorerDock->isVisible());
        QVERIFY(outlineDock->isVisible());
        QVERIFY(inspectorDock->isVisible());
        QVERIFY(bottomDock->isAnyVisible());
        QCOMPARE(bottomDock->currentTab(), WorkbenchBottomDock::Tab::Problems);

        // -----------------------------------------------------------------
        // 2. UI-04: OutlineDock (Specs + Headings ONLY, zero leaf reqs) & RequirementsView cleanup
        // -----------------------------------------------------------------
        auto* mainToolBar = win.findChild<QToolBar*>(QStringLiteral("MainToolBar"));
        auto* reqView = win.findChild<RequirementsView*>();
        QVERIFY(mainToolBar != nullptr && reqView != nullptr);
        auto* navTree = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsNavTree"));
        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        auto* exportBtn = reqView->findChild<QPushButton*>(QStringLiteral("RequirementsExportSpecBtn"));
        QVERIFY(navTree && doorsGrid && exportBtn);

        // Redundant internal RequirementsNavTree & RequirementsSpecHeaderBar must be hidden/absent
        QVERIFY(navTree->isHidden());
        QVERIFY(reqView->findChild<QFrame*>(QStringLiteral("RequirementsSpecHeaderBar")) == nullptr);
        QVERIFY(exportBtn->isVisible());
        QVERIFY(mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbSpecBtn")) == nullptr);

        auto* outlineTree = outlineDock->findChild<QTreeWidget*>(QStringLiteral("OutlineTree"));
        QVERIFY(outlineTree != nullptr);
        QCOMPARE(outlineTree->topLevelItemCount(), 1);
        QTreeWidgetItem* allSpecsItem = outlineTree->topLevelItem(0);
        QVERIFY2(allSpecsItem->text(0).contains(QStringLiteral("All Requirement Suites (4)")),
                 qPrintable(allSpecsItem->text(0)));
        QCOMPARE(allSpecsItem->childCount(), 2);

        // Collect all labels in OutlineTree and verify headings exist while ZERO leaf requirements appear
        QStringList outlineTexts;
        QTreeWidgetItem* spec1Item = nullptr;
        auto walkOutline = [&](const auto& self, QTreeWidgetItem* item) -> void {
            if (!item) return;
            outlineTexts << item->text(0);
            if (item->text(0).contains(QStringLiteral("Powertrain System Spec"))) {
                spec1Item = item;
            }
            for (int i = 0; i < item->childCount(); ++i) {
                self(self, item->child(i));
            }
        };
        walkOutline(walkOutline, allSpecsItem);

        QVERIFY(spec1Item != nullptr);
        QVERIFY2(spec1Item->text(0).contains(QStringLiteral("[SyRS]")), qPrintable(spec1Item->text(0)));
        QVERIFY2(outlineTexts.join(QLatin1Char('\n')).contains(QStringLiteral("High Voltage Safety")),
                 qPrintable(outlineTexts.join(QStringLiteral(" | "))));
        QVERIFY2(outlineTexts.join(QLatin1Char('\n')).contains(QStringLiteral("Isolation Monitoring")),
                 qPrintable(outlineTexts.join(QStringLiteral(" | "))));
        QVERIFY2(!outlineTexts.join(QLatin1Char('\n')).contains(QStringLiteral("ORB-REQ-001")),
                 qPrintable(outlineTexts.join(QStringLiteral(" | "))));
        QVERIFY2(!outlineTexts.join(QLatin1Char('\n')).contains(QStringLiteral("Leaf Isolation Cutoff Req")),
                 qPrintable(outlineTexts.join(QStringLiteral(" | "))));
        QVERIFY2(!outlineTexts.join(QLatin1Char('\n')).contains(QStringLiteral("ORB-REQ-002")),
                 qPrintable(outlineTexts.join(QStringLiteral(" | "))));
        QVERIFY2(!outlineTexts.join(QLatin1Char('\n')).contains(QStringLiteral("Leaf Watchdog Reset Req")),
                 qPrintable(outlineTexts.join(QStringLiteral(" | "))));

        // Clicking Spec 1 in Outline filters RequirementsDoorsGrid & updates MainToolBar Breadcrumb
        emit outlineTree->itemClicked(spec1Item, 0);
        QApplication::processEvents();
        auto* bcSpec = mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbSpecBtn"));
        QVERIFY(bcSpec != nullptr);
        QVERIFY2(bcSpec->text().contains(QStringLiteral("[SyRS] Powertrain System Spec")),
                 qPrintable(bcSpec->text()));
        QCOMPARE(doorsGrid->topLevelItemCount(), 1); // Only ORB-SEC-001 hierarchy (excludes ORB-REQ-002)

        // Clicking "Requirements" in Breadcrumb resets back to All Modules
        auto* bcMod = mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbModuleBtn"));
        QVERIFY(bcMod != nullptr);
        bcMod->click();
        QApplication::processEvents();
        QVERIFY(mainToolBar->findChild<QToolButton*>(QStringLiteral("BreadcrumbSpecBtn")) == nullptr);
        QCOMPARE(doorsGrid->topLevelItemCount(), 2); // ORB-SEC-001 + ORB-REQ-002

        // Switch to Wiki -> OutlineDock v2 shows Document Outline (H1 -> H2 -> H3) + Project Pages
        auto* actWiki = win.findChild<QAction*>(QStringLiteral("ActionModule_Wiki"));
        QVERIFY(actWiki != nullptr);
        actWiki->trigger();
        QApplication::processEvents();
        QCOMPARE(outlineTree->topLevelItemCount(), 2);
        QTreeWidgetItem* docGroup = outlineTree->topLevelItem(0);
        QVERIFY(docGroup->text(0).startsWith(QStringLiteral("Document Outline")));
        QCOMPARE(docGroup->childCount(), 1);
        QTreeWidgetItem* h1 = docGroup->child(0);
        QCOMPARE(h1->text(0), QStringLiteral("Architecture Overview"));
        QCOMPARE(h1->childCount(), 2);
        QCOMPARE(h1->child(0)->text(0), QStringLiteral("Power Subsystem"));
        QCOMPARE(h1->child(0)->childCount(), 1);
        QCOMPARE(h1->child(0)->child(0)->text(0), QStringLiteral("Isolation Stage"));
        QCOMPARE(h1->child(1)->text(0), QStringLiteral("Avionics Bus"));
        QTreeWidgetItem* pagesGroup = outlineTree->topLevelItem(1);
        QVERIFY(pagesGroup->text(0).startsWith(QStringLiteral("Project Pages")));
        QVERIFY(pagesGroup->childCount() >= 1);

        // -----------------------------------------------------------------
        // 3. UI-05: WorkbenchBottomDock (Ctrl+J, Problems, Activity, Traceability, Git)
        // -----------------------------------------------------------------
        QVERIFY(bottomDock->isAnyVisible());
        QTest::keyClick(&win, Qt::Key_J, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!bottomDock->isAnyVisible());
        QTest::keyClick(&win, Qt::Key_J, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(bottomDock->isAnyVisible());

        // Dock 0: ProblemsTree has suspect link + high-AP FMEA + uncovered req
        auto* problemsTree = win.findChild<QTreeWidget*>(QStringLiteral("ProblemsTree"));
        auto* problemsFilter = win.findChild<QComboBox*>(QStringLiteral("ProblemsFilterCombo"));
        QVERIFY(problemsTree && problemsFilter);

        bool sawSuspect = false;
        bool sawFmea = false;
        bool sawCoverage = false;
        for (int i = 0; i < problemsTree->topLevelItemCount(); ++i) {
            auto* row = problemsTree->topLevelItem(i);
            const QString cat = row->text(1);
            const QString res = row->text(3);
            if (cat == QStringLiteral("Suspect Link") && res == QStringLiteral("ORB-TC-001")) sawSuspect = true;
            if (cat == QStringLiteral("FMEA High-AP") && res == QStringLiteral("ORB-FM-001")) sawFmea = true;
            if (cat == QStringLiteral("Coverage") && res == QStringLiteral("ORB-REQ-002")) sawCoverage = true;
        }
        QVERIFY2(sawSuspect, "Expected Suspect Link for ORB-TC-001 in ProblemsTree");
        QVERIFY2(sawFmea, "Expected High-AP FMEA for ORB-FM-001 in ProblemsTree");
        QVERIFY2(sawCoverage, "Expected uncovered requirement ORB-REQ-002 in ProblemsTree");

        // Filter to High-AP FMEA only
        const int fmeaIdx = problemsFilter->findData(QStringLiteral("fmea"));
        QVERIFY(fmeaIdx >= 0);
        problemsFilter->setCurrentIndex(fmeaIdx);
        QApplication::processEvents();
        int visibleProblems = 0;
        for (int i = 0; i < problemsTree->topLevelItemCount(); ++i) {
            if (!problemsTree->topLevelItem(i)->isHidden()) ++visibleProblems;
        }
        QCOMPARE(visibleProblems, 1);
        problemsFilter->setCurrentIndex(0);
        QApplication::processEvents();

        // Dock 1: ActivityFeedTree populated
        auto* activityTree = win.findChild<QTreeWidget*>(QStringLiteral("ActivityFeedTree"));
        QVERIFY(activityTree != nullptr);
        QVERIFY(activityTree->topLevelItemCount() >= 4);

        // Dock 2: BottomTraceTree updates when an artifact is selected
        auto* actReq = win.findChild<QAction*>(QStringLiteral("ActionModule_Requirements"));
        QVERIFY(actReq != nullptr);
        actReq->trigger();
        QApplication::processEvents();
        reqView->selectArtifact(QStringLiteral("ORB-REQ-001"));
        QApplication::processEvents();

        auto* bottomTraceTree = win.findChild<QTreeWidget*>(QStringLiteral("BottomTraceTree"));
        auto* bottomTraceHdr = win.findChild<QLabel*>(QStringLiteral("BottomTraceHeaderLabel"));
        QVERIFY(bottomTraceTree && bottomTraceHdr);
        QVERIFY2(bottomTraceHdr->text().contains(QStringLiteral("ORB-REQ-001")),
                 qPrintable(bottomTraceHdr->text()));
        QCOMPARE(bottomTraceTree->topLevelItemCount(), 1);
        QCOMPARE(bottomTraceTree->topLevelItem(0)->text(2), QStringLiteral("ORB-TC-001"));
        QCOMPARE(bottomTraceTree->topLevelItem(0)->text(4), QStringLiteral("SUSPECT"));

        // Dock 3: Git / Status + StatusGitButton opens GitStatusDock
        const QString gitExe = QStandardPaths::findExecutable(QStringLiteral("git"));
        if (!gitExe.isEmpty()) {
            QTemporaryDir gitTmp;
            QVERIFY(gitTmp.isValid());
            {
                WorkspaceService seed;
                auto cfg = makeDefaultProjectConfig(QStringLiteral("Bottom Git Proj"), QStringLiteral("BGT"), QStringLiteral("generic"));
                QVERIFY(seed.createWorkspace(gitTmp.path(), cfg, false, QStringLiteral("evt_dvt_pvt")));
            }
            auto runGit = [&](const QStringList& args) -> bool {
                QProcess p;
                p.setWorkingDirectory(gitTmp.path());
                p.start(gitExe, args);
                return p.waitForFinished(5000) && p.exitCode() == 0;
            };
            if (runGit({QStringLiteral("init")}) &&
                runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")}) &&
                runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Test User")}) &&
                runGit({QStringLiteral("add"), QStringLiteral(".")}) &&
                runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("Initial commit")})) {
                QFile pf(gitTmp.path() + QStringLiteral("/project.yaml"));
                QVERIFY(pf.open(QIODevice::Append | QIODevice::Text));
                pf.write("\n# bottom dock git diff test\n");
                pf.close();

                auto* statusGitBtn = win.findChild<QPushButton*>(QStringLiteral("StatusGitButton"));
                QVERIFY(statusGitBtn != nullptr);
                win.openWorkspacePath(gitTmp.path());
                QTRY_VERIFY_WITH_TIMEOUT(statusGitBtn->isVisible(), 4000);

                bottomDock->hideAll();
                QApplication::processEvents();
                QVERIFY(!bottomDock->isAnyVisible());

                statusGitBtn->click();
                QApplication::processEvents();
                QVERIFY(bottomDock->isAnyVisible());
                QCOMPARE(bottomDock->currentTab(), WorkbenchBottomDock::Tab::Git);

                auto* gitFilesTree = win.findChild<QTreeWidget*>(QStringLiteral("BottomGitFilesTree"));
                auto* gitDiffEdit = win.findChild<QPlainTextEdit*>(QStringLiteral("BottomGitDiffEdit"));
                QVERIFY(gitFilesTree && gitDiffEdit);
                QCOMPARE(gitFilesTree->topLevelItemCount(), 1);
                QCOMPARE(gitFilesTree->topLevelItem(0)->text(1), QStringLiteral("project.yaml"));
                QVERIFY2(gitDiffEdit->toPlainText().contains(QStringLiteral("bottom dock git diff test")),
                         qPrintable(gitDiffEdit->toPlainText()));
            }
        }

        AppSettings::resetToDefaults();
    }

    void eclipseDockingUi06ProjectHomeAndUi07Inspector() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto cfg = makeDefaultProjectConfig(QStringLiteral("Lunar Lander"), QStringLiteral("LND"), QStringLiteral("nasa_se"));
            QVERIFY(seed.createWorkspace(tmp.path(), cfg, true, QStringLiteral("nasa_se")));

            DashboardConfig customHome = DashboardTemplates::makeDefaultElmDashboard(&cfg);
            if (auto* banner = customHome.tabs[0].findWidget(QStringLiteral("ov-banner"))) {
                banner->config.insert(QStringLiteral("title"), QStringLiteral("Lunar Lander Program"));
            }
            if (auto* notes = customHome.tabs[0].findWidget(QStringLiteral("ov-notes"))) {
                notes->config.insert(QStringLiteral("markdown"),
                                     QStringLiteral("# Mission Summary\n\nPrimary requirement: [[LND-REQ-001]].\n"));
            }
            QVERIFY(seed.saveDashboardConfig(QString(), customHome));

            Requirement r;
            r.id = QStringLiteral("LND-REQ-001");
            r.title = QStringLiteral("Touchdown Velocity Limit");
            r.statement = QStringLiteral("Vertical touchdown speed SHALL not exceed 2.0 m/s.");
            r.status = QStringLiteral("Draft");
            r.priority = QStringLiteral("Must");
            r.owner = QStringLiteral("Initial Lead");
            QVERIFY(seed.saveRequirement(QString(), r));

            TestCase tc;
            tc.id = QStringLiteral("LND-TC-001");
            tc.title = QStringLiteral("Drop Test Verification");
            tc.status = QStringLiteral("Approved");
            QVERIFY(seed.saveTestCase(QString(), tc));
            QVERIFY(seed.addLink(tc.id, r.id, QStringLiteral("verifies")));

            // Trigger a suspect link by modifying requirement statement after linking
            auto rMod = seed.findRequirementById(r.id);
            QVERIFY(rMod.has_value());
            rMod->statement = QStringLiteral("Vertical touchdown speed SHALL not exceed 1.5 m/s.");
            QVERIFY(seed.saveRequirement(QString(), *rMod));

            WikiPage wp;
            wp.relativePath = QStringLiteral("propulsion.md");
            wp.title = QStringLiteral("Propulsion Architecture");
            wp.content = QStringLiteral("# Propulsion Architecture\n\nImplements [[LND-REQ-001]] verified by [[LND-TC-001]].\n");
            QVERIFY(seed.saveWikiPage(QString(), wp));
        }

        // Create a real temporary PNG image to test photo gallery ingest
        const QString samplePng = tmp.path() + QStringLiteral("/sample_rover.png");
        {
            QImage img(64, 48, QImage::Format_ARGB32);
            img.fill(QColor(40, 110, 180));
            QVERIFY(img.save(samplePng, "PNG"));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.activateWindow();
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        // -----------------------------------------------------------------
        // 1. True Eclipse Docking Engine: all 8 docks support all areas, native titlebar, float & re-dock
        // -----------------------------------------------------------------
        const QStringList allDockNames = {
            QStringLiteral("WorkspaceDock"),
            QStringLiteral("ProjectExplorerDock"),
            QStringLiteral("ViewsDock"),
            QStringLiteral("OutlineDock"),
            QStringLiteral("ArtifactInspectorDock"),
            QStringLiteral("ProblemsDock"),
            QStringLiteral("ActivityFeedDock"),
            QStringLiteral("TraceabilityDock"),
            QStringLiteral("GitStatusDock")
        };
        for (const QString& name : allDockNames) {
            auto* dock = win.findChild<QDockWidget*>(name);
            QVERIFY2(dock != nullptr, qPrintable(QStringLiteral("Missing dock: %1").arg(name)));
            QCOMPARE(dock->allowedAreas(), Qt::AllDockWidgetAreas);
            QVERIFY2(dock->titleBarWidget() == nullptr || dock->titleBarWidget()->property("plmEmptyTitle").toBool(),
                     qPrintable(QStringLiteral("Expected native Qt titlebar on %1").arg(name)));
            QVERIFY(dock->features().testFlag(QDockWidget::DockWidgetMovable));
            QVERIFY(dock->features().testFlag(QDockWidget::DockWidgetFloatable));
            QVERIFY(dock->features().testFlag(QDockWidget::DockWidgetClosable));

            dock->show();
            QApplication::processEvents();
            dock->setFloating(true);
            QApplication::processEvents();
            QVERIFY2(dock->isFloating(), qPrintable(QStringLiteral("Expected %1 to float").arg(name)));

            // Re-dock cleanly via native QDockWidget::setFloating(false)
            dock->setFloating(false);
            QApplication::processEvents();
            QVERIFY2(!dock->isFloating(), qPrintable(QStringLiteral("Expected %1 to re-dock cleanly").arg(name)));
        }

        // 1b. True Eclipse All-Docking Artifact Editor Architecture:
        // Opening an artifact creates a first-class native QDockWidget (ArtifactEditorDock_<id>)
        // that can float, re-dock, split side-by-side, show dirty "● " title, survive Focus Mode (Ctrl+M),
        // and close cleanly via Ctrl+W without closing WorkspaceDock.
        QCOMPARE(win.tabPosition(Qt::TopDockWidgetArea), QTabWidget::North);
        auto* workspaceDock = win.findChild<QDockWidget*>(QStringLiteral("WorkspaceDock"));
        auto* explorerDock = win.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
        auto* reqViewForEditor = win.findChild<RequirementsView*>();
        QVERIFY(workspaceDock != nullptr && explorerDock != nullptr && reqViewForEditor != nullptr);

        emit reqViewForEditor->requestOpenArtifactEditor(QStringLiteral("LND-REQ-001"));
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), 1);
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("LND-REQ-001"));

        auto* edDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_LND-REQ-001"));
        QVERIFY(edDock != nullptr);
        QCOMPARE(edDock->allowedAreas(), Qt::AllDockWidgetAreas);
        QVERIFY(edDock->titleBarWidget() == nullptr || edDock->titleBarWidget()->property("plmEmptyTitle").toBool());
        QVERIFY(edDock->features().testFlag(QDockWidget::DockWidgetMovable));
        QVERIFY(edDock->features().testFlag(QDockWidget::DockWidgetFloatable));
        QVERIFY(edDock->features().testFlag(QDockWidget::DockWidgetClosable));

        // Float -> Re-dock -> Split side-by-side with WorkspaceDock
        edDock->setFloating(true);
        QApplication::processEvents();
        QVERIFY(edDock->isFloating());
        edDock->setFloating(false);
        QApplication::processEvents();
        QVERIFY(!edDock->isFloating());

        win.splitDockWidget(workspaceDock, edDock, Qt::Horizontal);
        QApplication::processEvents();
        QVERIFY(!edDock->isFloating());
        QVERIFY(!edDock->isHidden());
        QVERIFY(!workspaceDock->isHidden());

        // Focus Mode (Ctrl+M) hides surrounding docks while preserving BOTH WorkspaceDock AND ArtifactEditorDock
        QVERIFY(!explorerDock->isHidden());
        win.toggleFocusMode();
        QApplication::processEvents();
        QVERIFY(win.isFocusModeActive());
        QVERIFY(explorerDock->isHidden());
        QVERIFY(!workspaceDock->isHidden());
        QVERIFY(!edDock->isHidden());
        win.toggleFocusMode();
        QApplication::processEvents();
        QVERIFY(!win.isFocusModeActive());
        QVERIFY(!explorerDock->isHidden());
        QVERIFY(!edDock->isHidden());

        // Dirty state prefixes dock title with "● ", then saving clears it
        QVERIFY(!edDock->windowTitle().startsWith(QStringLiteral("● ")));
        edDock->editor()->setEditMode(true);
        QApplication::processEvents();
        QLineEdit* reqTitleEdit = nullptr;
        for (auto* le : edDock->editor()->findChildren<QLineEdit*>()) {
            if (le->text() == QStringLiteral("Touchdown Velocity Limit")) {
                reqTitleEdit = le;
                break;
            }
        }
        QVERIFY(reqTitleEdit != nullptr);
        reqTitleEdit->setText(QStringLiteral("Touchdown Velocity Limit (Rev A)"));
        QApplication::processEvents();
        QVERIFY(edDock->editor()->isDirty());
        QVERIFY2(edDock->windowTitle().startsWith(QStringLiteral("● ")),
                 qPrintable(edDock->windowTitle()));
        QVERIFY(edDock->editor()->saveChanges());
        QApplication::processEvents();
        QVERIFY(!edDock->editor()->isDirty());
        QVERIFY(!edDock->windowTitle().startsWith(QStringLiteral("● ")));

        // Ctrl+W closes only the active ArtifactEditorDock (never closing WorkspaceDock)
        win.activateWindow();
        QApplication::processEvents();
        QTest::keyClick(&win, Qt::Key_W, Qt::ControlModifier);
        QApplication::processEvents();
        QCOMPARE(win.openEditorCount(), 0);
        QVERIFY(win.activeEditorArtifactId().isEmpty());
        QVERIFY(win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_LND-REQ-001")) == nullptr);
        QVERIFY(!workspaceDock->isHidden());

        QTest::keyClick(&win, Qt::Key_W, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!workspaceDock->isHidden());

        // Ctrl+J toggles the 4-dock bottom group cleanly
        win.activateWindow();
        win.setFocus();
        QApplication::processEvents();
        auto* bottomCtrl = win.findChild<WorkbenchBottomDock*>(QStringLiteral("WorkbenchBottomDock"));
        QVERIFY(bottomCtrl != nullptr);
        QVERIFY(bottomCtrl->isAnyVisible());
        QTest::keyClick(&win, Qt::Key_J, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!bottomCtrl->isAnyVisible());
        QTest::keyClick(&win, Qt::Key_J, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(bottomCtrl->isAnyVisible());

        // -----------------------------------------------------------------
        // 2. UI-06: Unified IBM ELM + ImGui ProjectHomeView & DashboardPhaseStrip
        // -----------------------------------------------------------------
        auto* homeView = win.findChild<ProjectHomeView*>(QStringLiteral("ProjectHomeView"));
        QVERIFY(homeView != nullptr);
        QCOMPARE(homeView->tabCount(), 4);
        auto* phaseStrip = homeView->findChild<QWidget*>(QStringLiteral("DashboardPhaseStrip"));
        QVERIFY(phaseStrip != nullptr);
        QVERIFY(phaseStrip->isVisible());
        const auto phaseBtns = phaseStrip->findChildren<QToolButton*>();
        QVERIFY2(phaseBtns.size() >= 2, "Expected NASA SE lifecycle phase buttons in DashboardPhaseStrip");
        bool sawActiveStar = false;
        for (auto* b : phaseBtns) {
            if (b->text().contains(QStringLiteral("★"))) sawActiveStar = true;
        }
        QVERIFY2(sawActiveStar, "Expected active phase button marked with ★");

        // Clicking a phase button jumps to LifecycleView
        phaseBtns.first()->click();
        QApplication::processEvents();
        auto* lcView = win.findChild<LifecycleView*>();
        auto* centerStack = win.findChild<QStackedWidget*>(QStringLiteral("WorkspaceCenterStack"));
        QVERIFY(centerStack != nullptr);
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(lcView));

        // Switch back to Project Home and verify custom banner, markdown [[ID]], new tab, row/col & save
        auto* actHome = win.findChild<QAction*>(QStringLiteral("ActionModule_ProjectHome"));
        QVERIFY(actHome != nullptr);
        actHome->trigger();
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(homeView));

        bool foundLanderTitle = false;
        for (auto* lbl : homeView->findChildren<QLabel*>()) {
            if (lbl->text() == QStringLiteral("Lunar Lander Program")) {
                foundLanderTitle = true;
                break;
            }
        }
        QVERIFY2(foundLanderTitle, "Expected custom banner title 'Lunar Lander Program'");

        bool foundReqLink = false;
        for (auto* tb : homeView->findChildren<QTextBrowser*>()) {
            if (tb->toPlainText().contains(QStringLiteral("LND-REQ-001"))) {
                foundReqLink = true;
                break;
            }
        }
        QVERIFY2(foundReqLink, "Expected LND-REQ-001 inside Markdown widget");

        // Verify View Mode hides Edit-only toolbar buttons until Edit is clicked
        QVERIFY(!homeView->isEditMode());
        auto* homeEditBtn = homeView->findChild<QPushButton*>(QStringLiteral("ProjectHomeEditButton"));
        QVERIFY(homeEditBtn && homeEditBtn->isVisible());
        homeEditBtn->click();
        QApplication::processEvents();
        QVERIFY(homeView->isEditMode());

        // Create a custom tab, switch to 3-column IBM ELM layout, add widget, and save to dashboard.yaml
        homeView->addNewTab(QStringLiteral("Propulsion Custom"));
        QCOMPARE(homeView->tabCount(), 5);
        QVERIFY(homeView->isDirty());
        homeView->setActiveTabLayout(TabColumnLayout::ThreeEqual);
        const QString newW = homeView->addWidget(QStringLiteral("quick_search_widget"), 2);
        QVERIFY(!newW.isEmpty());
        QVERIFY(homeView->saveDashboard());
        QVERIFY(!homeView->isDirty());
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/dashboard.yaml")));
        homeView->setEditMode(false);
        Q_UNUSED(samplePng);

        // -----------------------------------------------------------------
        // 3. UI-07: Clean Read-Only Artifact Inspector (3 states) + Unified TraceabilityView
        // -----------------------------------------------------------------
        auto* inspector = win.findChild<ArtifactInspectorDock*>(QStringLiteral("ArtifactInspectorDock"));
        QVERIFY(inspector != nullptr);
        QCOMPARE(inspector->windowTitle(), QStringLiteral("Artifact Inspector"));

        // Switch to Wiki & open propulsion.md -> State 0 shows compact References & Backlinks box
        auto* actWiki = win.findChild<QAction*>(QStringLiteral("ActionModule_Wiki"));
        auto* wikiView = win.findChild<WikiView*>();
        QVERIFY(actWiki && wikiView);
        actWiki->trigger();
        QApplication::processEvents();
        wikiView->selectPageByIdOrPath(QStringLiteral("propulsion.md"));
        QApplication::processEvents();
        QCOMPARE(inspector->currentStateIndex(), static_cast<int>(ArtifactInspectorDock::StatePageContext));
        auto* ctxHeader = inspector->findChild<QLabel*>(QStringLiteral("InspectorContextHeaderLabel"));
        QVERIFY(ctxHeader != nullptr);
        QCOMPARE(ctxHeader->text(), QStringLiteral("Wiki"));
        auto* wikiLinksBox = inspector->findChild<QGroupBox*>(QStringLiteral("InspectorWikiLinksBox"));
        auto* wikiLinksList = inspector->findChild<QListWidget*>(QStringLiteral("InspectorWikiLinksList"));
        QVERIFY(wikiLinksBox && wikiLinksList);
        QVERIFY(!wikiLinksBox->isHidden());
        QVERIFY2(wikiLinksList->count() >= 2, "Expected LND-REQ-001 and LND-TC-001 in Wiki references & backlinks");

        // Select LND-REQ-001 -> State 1 shows clean read-only overview (NO inline Quick-Edit / Engineering Thread clutter)
        inspector->setCurrentArtifact(QStringLiteral("LND-REQ-001"));
        QApplication::processEvents();
        QCOMPARE(inspector->currentStateIndex(), static_cast<int>(ArtifactInspectorDock::StateArtifact));

        QVERIFY(inspector->findChild<QWidget*>(QStringLiteral("InspectorEngineeringThread")) == nullptr);
        QVERIFY(inspector->findChild<QListWidget*>(QStringLiteral("InspectorWikiBacklinks")) == nullptr);
        QVERIFY(inspector->findChild<QComboBox*>(QStringLiteral("InspectorQuickStatusCombo")) == nullptr);
        QVERIFY(inspector->findChild<QLineEdit*>(QStringLiteral("InspectorQuickOwnerEdit")) == nullptr);

        auto* editBtn = inspector->findChild<QPushButton*>(QStringLiteral("InspectorEditBtn"));
        auto* inspTabs = inspector->findChild<QTabWidget*>(QStringLiteral("InspectorArtifactTabs"));
        QVERIFY(editBtn && inspTabs);
        QCOMPARE(inspTabs->count(), 4); // Summary, Test Steps (contextual), Traceability, Attachments
        QVERIFY(!inspTabs->isTabVisible(1)); // Test Steps tab hidden for non-test artifacts

        QString reqOverviewText;
        for (auto* lbl : inspector->findChildren<QLabel*>()) reqOverviewText += lbl->text() + QLatin1Char(' ');
        QVERIFY2(reqOverviewText.contains(QStringLiteral("LND-REQ-001")), qPrintable(reqOverviewText));
        QVERIFY2(reqOverviewText.contains(QStringLiteral("Draft")), qPrintable(reqOverviewText));
        QVERIFY2(reqOverviewText.contains(QStringLiteral("Initial Lead")), qPrintable(reqOverviewText));

        // Pressing Esc clears selection and returns Inspector to State 0 (Page Summary)
        win.setFocus();
        QApplication::processEvents();
        QTest::keyClick(&win, Qt::Key_Escape);
        QApplication::processEvents();
        QCOMPARE(inspector->currentStateIndex(), static_cast<int>(ArtifactInspectorDock::StatePageContext));

        // TraceabilityView unification: NO duplicated internal QGroupBox or HistoryDiffWidget inside TraceabilityView
        auto* actTrace = win.findChild<QAction*>(QStringLiteral("ActionModule_Traceability"));
        QVERIFY(actTrace != nullptr);
        actTrace->trigger();
        QApplication::processEvents();
        QVERIFY(wikiLinksBox->isHidden()); // Wiki links box hidden on non-Wiki modules

        auto* traceView = win.findChild<TraceabilityView*>();
        QVERIFY(traceView != nullptr);
        QVERIFY2(traceView->findChildren<QGroupBox*>().isEmpty(),
                 "TraceabilityView must not contain a duplicated embedded inspector QGroupBox");
        QVERIFY2(traceView->findChildren<HistoryDiffWidget*>().isEmpty(),
                 "TraceabilityView must not contain a duplicated internal HistoryDiffWidget");

        // Emitting edgeSelected from TraceabilityView populates ArtifactInspectorDock State 2 with Suspect Diff
        IndexedLinkRecord suspectEdge;
        {
            WorkspaceService verifyWs;
            QVERIFY(verifyWs.openWorkspace(tmp.path()));
            const auto suspects = verifyWs.index().allSuspectLinks();
            QVERIFY(!suspects.isEmpty());
            suspectEdge = suspects.first();
        }
        emit traceView->edgeSelected(suspectEdge);
        QApplication::processEvents();
        QCOMPARE(inspector->currentStateIndex(), static_cast<int>(ArtifactInspectorDock::StateEdge));

        auto* edgeDiff = inspector->findChild<HistoryDiffWidget*>(QStringLiteral("InspectorEdgeDiffWidget"));
        auto* markReviewedBtn = inspector->findChild<QPushButton*>(QStringLiteral("InspectorMarkEdgeReviewedBtn"));
        QVERIFY(edgeDiff != nullptr);
        QVERIFY(!edgeDiff->isHidden());
        // Read-only inspector contract: no mutating buttons in ArtifactInspectorDock
        QVERIFY(markReviewedBtn == nullptr);

        AppSettings::resetToDefaults();
    }

    void ui08EclipseFormEditorTwoTabsDatesAndClone() {
        QStandardPaths::setTestModeEnabled(true);
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto cfg = makeDefaultProjectConfig(QStringLiteral("UI08 FormEditor"), QStringLiteral("U08"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), cfg, false, QStringLiteral("evt_dvt_pvt")));

            WorkItem task;
            task.id = QStringLiteral("U08-TASK-001");
            task.workItemType = QStringLiteral("Task");
            task.summary = QStringLiteral("Design Busbar Bracket");
            task.startDate = QStringLiteral("2026-05-01");
            task.dueDate = QString();
            QVERIFY(seed.saveWorkItem(QString(), task));

            WorkItem defect;
            defect.id = QStringLiteral("U08-DEF-001");
            defect.workItemType = QStringLiteral("Defect");
            defect.summary = QStringLiteral("Contactor Welded on Precharge");
            QVERIFY(seed.saveWorkItem(QString(), defect));

            WorkItem cr;
            cr.id = QStringLiteral("U08-CR-001");
            cr.workItemType = QStringLiteral("ChangeRequest");
            cr.summary = QStringLiteral("Switch to 3mm Busbar");
            cr.ccbDecisionDate = QStringLiteral("2026-06-15");
            QVERIFY(seed.saveWorkItem(QString(), cr));

            Requirement heading;
            heading.id = QStringLiteral("U08-REQ-001");
            heading.itemKind = QStringLiteral("Heading");
            heading.title = QStringLiteral("1. Thermal Requirements");
            QVERIFY(seed.saveRequirement(QString(), heading));

            Requirement req;
            req.id = QStringLiteral("U08-REQ-002");
            req.itemKind = QStringLiteral("Requirement");
            req.title = QStringLiteral("Cell Cutoff Temp");
            req.statement = QStringLiteral("The BMS SHALL open contactors above 60 C.");
            req.verificationMethods = {QStringLiteral("Test")};
            QVERIFY(seed.saveRequirement(QString(), req));

            TestCase tc;
            tc.id = QStringLiteral("U08-TC-001");
            tc.title = QStringLiteral("Thermal Cutoff Verification");
            tc.steps.append({1, QStringLiteral("Heat sensor to 61 C"), {}, QStringLiteral("Contactors open < 500 ms")});
            QVERIFY(seed.saveTestCase(QString(), tc));

            FmeaItem fm;
            fm.id = QStringLiteral("U08-FM-001");
            fm.itemComponent = QStringLiteral("Precharge Relay");
            fm.functionDesc = QStringLiteral("Limit inrush current");
            fm.failureMode = QStringLiteral("Stuck closed");
            fm.failureCause = QStringLiteral("Contact arc erosion");
            fm.riskStatus = QStringLiteral("Open");
            QVERIFY(seed.saveFmeaItem(QString(), fm));

            FmeaMitigation mit;
            mit.id = QStringLiteral("U08-MIT-001");
            mit.title = QStringLiteral("Precharge Relay Weld Monitor");
            mit.mitigationType = QStringLiteral("Detection");
            mit.controlStrategy = QStringLiteral("ProtectiveMeasure");
            mit.recommendedAction = QStringLiteral("Sample bus voltage before enabling main contactor");
            mit.owner = QStringLiteral("Alice");
            mit.targetDate = QStringLiteral("2026-08-01");
            mit.status = QStringLiteral("Open");
            QVERIFY(seed.saveFmeaMitigation(QString(), mit));
            QVERIFY(seed.addLink(mit.id, fm.id, QStringLiteral("mitigates")));
        }

        // 1. Verify EVERY artifact type & subtype uses clean top-separated tabs (QTabWidget::North)
        {
            WorkspaceService ws;
            QVERIFY(ws.openWorkspace(tmp.path()));

            const QStringList allIds = {
                QStringLiteral("U08-TASK-001"),
                QStringLiteral("U08-DEF-001"),
                QStringLiteral("U08-CR-001"),
                QStringLiteral("U08-REQ-001"),
                QStringLiteral("U08-REQ-002"),
                QStringLiteral("U08-TC-001"),
                QStringLiteral("U08-FM-001")
            };
            for (const QString& id : allIds) {
                ArtifactEditorWidget ed(&ws, id, false);
                ed.show();
                QApplication::processEvents();

                auto* tabs = ed.findChild<QTabWidget*>(QStringLiteral("ArtifactEditorTabs"));
                QVERIFY(tabs != nullptr);
                QCOMPARE(tabs->tabPosition(), QTabWidget::North);
                QVERIFY2(tabs->count() >= 5, qPrintable(QStringLiteral("Expected separated topic tabs for %1, got %2").arg(id).arg(tabs->count())));
                QVERIFY(ed.findChild<QTabWidget*>(QStringLiteral("ArtifactLinkCategoryTabs")) != nullptr);
            }

            // FmeaMitigation uses 4 top-separated tabs (Mitigation Plan & Verification + Traceability + History + Attachments)
            {
                ArtifactEditorWidget edMit(&ws, QStringLiteral("U08-MIT-001"), false);
                edMit.show();
                QApplication::processEvents();
                auto* tabs = edMit.findChild<QTabWidget*>(QStringLiteral("ArtifactEditorTabs"));
                QVERIFY(tabs != nullptr);
                QCOMPARE(tabs->tabPosition(), QTabWidget::North);
                QCOMPARE(tabs->count(), 4);
                QVERIFY(edMit.findChild<QTabWidget*>(QStringLiteral("ArtifactLinkCategoryTabs")) != nullptr);
            }

            // 2. Verify OptionalDateEdit sets, persists, and clears ISO dates cleanly on WorkItem & FmeaMitigation
            ArtifactEditorWidget edTask(&ws, QStringLiteral("U08-TASK-001"), false);
            edTask.show();
            QApplication::processEvents();

            auto* startPicker = edTask.findChild<OptionalDateEdit*>(QStringLiteral("WorkItemStartDateEdit"));
            auto* duePicker = edTask.findChild<OptionalDateEdit*>(QStringLiteral("WorkItemDueDateEdit"));
            QVERIFY(startPicker != nullptr && duePicker != nullptr);
            QCOMPARE(startPicker->isoDate(), QStringLiteral("2026-05-01"));
            QCOMPARE(duePicker->isoDate(), QString());
            QVERIFY(startPicker->isReadOnly());

            edTask.setEditMode(true);
            QVERIFY(!startPicker->isReadOnly());
            QVERIFY(!duePicker->isReadOnly());

            // Set due date via native QCheckBox + QDateEdit, clear start date via QCheckBox
            duePicker->checkBox()->setChecked(true);
            duePicker->dateEdit()->setDate(QDate(2026, 7, 20));
            startPicker->checkBox()->setChecked(false);
            QApplication::processEvents();

            QVERIFY(edTask.isDirty());
            QCOMPARE(startPicker->isoDate(), QString());
            QCOMPARE(duePicker->isoDate(), QStringLiteral("2026-07-20"));
            QVERIFY(edTask.saveChanges());

            const auto reloadedTask = ws.findWorkItemById(QStringLiteral("U08-TASK-001"));
            QVERIFY(reloadedTask.has_value());
            QCOMPARE(reloadedTask->startDate, QString());
            QCOMPARE(reloadedTask->dueDate, QStringLiteral("2026-07-20"));

            // Also verify CCB Decision Date picker on ChangeRequest, Linked Mitigations on FmeaItem,
            // and Target/Completion Date pickers on FmeaMitigation
            ArtifactEditorWidget edCr(&ws, QStringLiteral("U08-CR-001"), false);
            auto* ccbDate = edCr.findChild<OptionalDateEdit*>(QStringLiteral("WorkItemCcbDateEdit"));
            QVERIFY(ccbDate != nullptr);
            QCOMPARE(ccbDate->isoDate(), QStringLiteral("2026-06-15"));

            ArtifactEditorWidget edFm(&ws, QStringLiteral("U08-FM-001"), false);
            QVERIFY(edFm.findChild<QGroupBox*>(QStringLiteral("FmeaLinkedMitigationsBox")) != nullptr);
            auto* linkedMitTree = edFm.findChild<QTreeWidget*>(QStringLiteral("FmeaLinkedMitigationsTree"));
            QVERIFY(linkedMitTree != nullptr);
            QCOMPARE(linkedMitTree->topLevelItemCount(), 1);
            QCOMPARE(linkedMitTree->topLevelItem(0)->text(0), QStringLiteral("U08-MIT-001"));
            QVERIFY(edFm.findChild<QPushButton*>(QStringLiteral("BtnNewLinkedMitigation")) != nullptr);
            QVERIFY(edFm.findChild<OptionalDateEdit*>(QStringLiteral("FmeaTargetDateEdit")) == nullptr);

            ArtifactEditorWidget edMit(&ws, QStringLiteral("U08-MIT-001"), false);
            auto* mitTargetDate = edMit.findChild<OptionalDateEdit*>(QStringLiteral("MitigationTargetDateEdit"));
            auto* mitCompDate = edMit.findChild<OptionalDateEdit*>(QStringLiteral("MitigationCompletionDateEdit"));
            QVERIFY(mitTargetDate != nullptr && mitCompDate != nullptr);
            QCOMPARE(mitTargetDate->isoDate(), QStringLiteral("2026-08-01"));
            QCOMPARE(mitCompDate->isoDate(), QString());
            QVERIFY(mitTargetDate->isReadOnly());
            QVERIFY(mitCompDate->isReadOnly());

            edMit.setEditMode(true);
            mitCompDate->checkBox()->setChecked(true);
            mitCompDate->dateEdit()->setDate(QDate(2026, 7, 28));
            QApplication::processEvents();
            QVERIFY(edMit.saveChanges());
            const auto reloadedMit = ws.findFmeaMitigationById(QStringLiteral("U08-MIT-001"));
            QVERIFY(reloadedMit.has_value());
            QCOMPARE(reloadedMit->completionDate, QStringLiteral("2026-07-28"));
        }

        // 3. Verify BtnCloneArtifact clones artifact and MainWindow immediately opens the cloned ArtifactEditorDock
        MainWindow win;
        win.resize(1360, 840);
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* tasksView = win.findChild<TasksView*>();
        QVERIFY(tasksView != nullptr);
        emit tasksView->requestOpenArtifactEditor(QStringLiteral("U08-TASK-001"));
        QApplication::processEvents();

        QCOMPARE(win.openEditorCount(), 1);
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("U08-TASK-001"));
        auto* taskDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_U08-TASK-001"));
        QVERIFY(taskDock != nullptr);
        auto* taskEditor = taskDock->editor();
        QVERIFY(taskEditor != nullptr);
        QCOMPARE(taskEditor->artifactId(), QStringLiteral("U08-TASK-001"));

        auto* cloneBtn = taskEditor->findChild<QPushButton*>(QStringLiteral("BtnCloneArtifact"));
        QVERIFY(cloneBtn != nullptr);
        cloneBtn->click();
        QApplication::processEvents();

        QCOMPARE(win.openEditorCount(), 2); // U08-TASK-001 + Cloned artifact dock
        const QString clonedId = win.activeEditorArtifactId();
        QVERIFY(!clonedId.isEmpty());
        QVERIFY(clonedId != QStringLiteral("U08-TASK-001"));
        QVERIFY2(clonedId.startsWith(QStringLiteral("U08-TASK-")),
                 qPrintable(clonedId));
        auto* clonedDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_%1").arg(clonedId));
        QVERIFY(clonedDock != nullptr);
        QVERIFY(clonedDock->editor() != nullptr);
        QCOMPARE(clonedDock->editor()->artifactId(), clonedId);

        AppSettings::resetToDefaults();
    }

    void testUi10TestsRedesign() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        {
            WorkspaceService seed;
            auto cfg = makeDefaultProjectConfig(QStringLiteral("Tests Redesign Lab"), QStringLiteral("U10"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), cfg, true, QStringLiteral("evt_dvt_pvt")));

            Requirement heading;
            heading.id = QStringLiteral("U10-REQ-001");
            heading.itemKind = QStringLiteral("Heading");
            heading.title = QStringLiteral("1. Safety Section");
            QVERIFY(seed.saveRequirement(QString(), heading));

            Requirement reqCovered;
            reqCovered.id = QStringLiteral("U10-REQ-002");
            reqCovered.itemKind = QStringLiteral("Requirement");
            reqCovered.title = QStringLiteral("Emergency Stop Latency");
            reqCovered.statement = QStringLiteral("E-Stop SHALL de-energize relays within 50 ms.");
            reqCovered.priority = QStringLiteral("Must");
            reqCovered.verificationMethods = {QStringLiteral("Test")};
            QVERIFY(seed.saveRequirement(QString(), reqCovered));

            Requirement reqUncovered;
            reqUncovered.id = QStringLiteral("U10-REQ-003");
            reqUncovered.itemKind = QStringLiteral("Requirement");
            reqUncovered.title = QStringLiteral("Isolation Resistance Check");
            reqUncovered.statement = QStringLiteral("HV isolation resistance SHALL exceed 500 Ohm/V.");
            reqUncovered.priority = QStringLiteral("Must");
            reqUncovered.verificationMethods = {QStringLiteral("Inspection")};
            QVERIFY(seed.saveRequirement(QString(), reqUncovered));

            TestSuite suite;
            suite.id = QStringLiteral("U10-TSUITE-001");
            suite.title = QStringLiteral("Safety Bench Suite");
            QVERIFY(seed.saveTestSuite(QString(), suite));

            TestCase tc1;
            tc1.id = QStringLiteral("U10-TC-001");
            tc1.suiteId = suite.id;
            tc1.title = QStringLiteral("Verify E-Stop Relay Drop Time");
            tc1.importance = QStringLiteral("High");
            tc1.executionType = QStringLiteral("HIL/Bench");
            tc1.steps.append({1, QStringLiteral("Assert E-Stop input"), {}, QStringLiteral("Relay opens < 50 ms")});
            tc1.steps.append({2, QStringLiteral("Verify HV bus discharge"), {}, QStringLiteral("Bus < 60 V within 5 s")});
            QVERIFY(seed.saveTestCase(QString(), tc1));
            QVERIFY(seed.addLink(tc1.id, reqCovered.id, QStringLiteral("verifies")));

            TestBuild b1;
            b1.id = QStringLiteral("U10-BLD-001");
            b1.name = QStringLiteral("DVT Rev A");
            b1.releaseDate = QStringLiteral("2026-06-01");
            b1.hardwareRev = QStringLiteral("Rev A");
            b1.firmwareRev = QStringLiteral("1.0.0");
            QVERIFY(seed.saveTestBuild(QString(), b1));

            TestBuild b2;
            b2.id = QStringLiteral("U10-BLD-002");
            b2.name = QStringLiteral("DVT Rev B");
            b2.releaseDate = QStringLiteral("2026-06-15");
            b2.hardwareRev = QStringLiteral("Rev B");
            b2.firmwareRev = QStringLiteral("1.1.0");
            QVERIFY(seed.saveTestBuild(QString(), b2));

            TestPlan plan;
            plan.id = QStringLiteral("U10-TPLAN-001");
            plan.title = QStringLiteral("DVT Safety Qualification");
            plan.milestoneId = QStringLiteral("DVT-Gate");
            plan.scope = QStringLiteral("Bench & HIL safety verification");
            plan.buildIds = {b1.id, b2.id};
            plan.testCaseIds = {tc1.id};
            QVERIFY(seed.saveTestPlan(QString(), plan));
        }

        MainWindow win;
        win.resize(1360, 840);
        win.openWorkspacePath(tmp.path());
        win.show();
        QApplication::processEvents();

        auto* actTests = win.findChild<QAction*>(QStringLiteral("ActionModule_Tests"));
        QVERIFY(actTests != nullptr);
        actTests->trigger();
        QApplication::processEvents();

        auto* testsView = win.findChild<TestsView*>();
        QVERIFY(testsView != nullptr);

        // 1. ZERO inner QTabWidget in TestsView!
        QVERIFY(testsView->findChild<QTabWidget*>() == nullptr);

        // 2. OutlineDock lists All Test Cases, Test Plans (with live pass counts), and Test Suites
        auto* outlineDock = win.findChild<OutlineDock*>(QStringLiteral("OutlineDock"));
        QVERIFY(outlineDock != nullptr);
        outlineDock->show();
        outlineDock->raise();
        QApplication::processEvents();
        auto* outlineTree = outlineDock->findChild<QTreeWidget*>(QStringLiteral("OutlineTree"));
        QVERIFY(outlineTree != nullptr);
        QCOMPARE(outlineTree->topLevelItemCount(), 3);

        QTreeWidgetItem* allCasesItem = outlineTree->topLevelItem(0);
        QTreeWidgetItem* plansGroupItem = outlineTree->topLevelItem(1);
        QTreeWidgetItem* suitesGroupItem = outlineTree->topLevelItem(2);
        QVERIFY(allCasesItem && plansGroupItem && suitesGroupItem);
        QVERIFY2(allCasesItem->text(0).contains(QStringLiteral("All Test Suites (1)")), qPrintable(allCasesItem->text(0)));
        QVERIFY2(plansGroupItem->text(0).contains(QStringLiteral("Test Plans (1)")), qPrintable(plansGroupItem->text(0)));
        QVERIFY2(suitesGroupItem->text(0).contains(QStringLiteral("Test Suites (1)")), qPrintable(suitesGroupItem->text(0)));
        QCOMPARE(plansGroupItem->childCount(), 1);
        QCOMPARE(suitesGroupItem->childCount(), 1);

        QTreeWidgetItem* planOutlineItem = plansGroupItem->child(0);
        QTreeWidgetItem* suiteOutlineItem = suitesGroupItem->child(0);
        QVERIFY2(planOutlineItem->text(0).contains(QStringLiteral("DVT Safety Qualification (0/1)")),
                 qPrintable(planOutlineItem->text(0)));
        QVERIFY2(suiteOutlineItem->text(0).contains(QStringLiteral("Safety Bench Suite (1)")),
                 qPrintable(suiteOutlineItem->text(0)));

        // Lookup unified TestsView widgets
        auto* specTree = testsView->findChild<QTreeWidget*>(QStringLiteral("TestsSpecTree"));
        auto* planCombo = testsView->findChild<QComboBox*>(QStringLiteral("TestsPlanFilterCombo"));
        auto* buildCombo = testsView->findChild<QComboBox*>(QStringLiteral("TestsExecBuildCombo"));
        auto* editPlanBtn = testsView->findChild<QPushButton*>(QStringLiteral("TestsEditPlanBtn"));
        auto* runSelectedBtn = testsView->findChild<QPushButton*>(QStringLiteral("TestsRunSelectedBtn"));
        auto* covBar = testsView->findChild<QProgressBar*>(QStringLiteral("TestsCoverageProgressBar"));
        auto* covLbl = testsView->findChild<QLabel*>(QStringLiteral("TestsCoverageSummaryLabel"));
        auto* historyToggleBtn = testsView->findChild<QPushButton*>(QStringLiteral("TestsHistoryToggleBtn"));
        auto* historyPane = testsView->findChild<QWidget*>(QStringLiteral("TestsHistoryPane"));
        auto* historyTable = testsView->findChild<QTableWidget*>(QStringLiteral("TestsHistoryTable"));
        auto* allCasesCheck = testsView->findChild<QCheckBox*>(QStringLiteral("TestsHistoryAllCasesCheck"));
        QVERIFY(specTree && planCombo && buildCombo && editPlanBtn && runSelectedBtn &&
                covBar && covLbl && historyToggleBtn &&
                historyPane && historyTable && allCasesCheck);
        QVERIFY(testsView->findChild<QPushButton*>(QStringLiteral("TestsUncoveredFilterBtn")) == nullptr);
        QVERIFY(testsView->findChild<QPushButton*>(QStringLiteral("TestsGenerateTcBtn")) == nullptr);
        QVERIFY(testsView->findChild<QStackedWidget*>(QStringLiteral("TestsLibraryStack")) == nullptr);
        QVERIFY(testsView->findChild<QTableWidget*>(QStringLiteral("TestsUncoveredReqsTable")) == nullptr);

        QVERIFY(!historyToggleBtn->isChecked());
        QVERIFY(historyPane->isHidden());
        QVERIFY(!editPlanBtn->isEnabled());
        QVERIFY(!runSelectedBtn->isEnabled());

        auto countCasesInSpecTree = [&]() -> int {
            int count = 0;
            auto walk = [&](const auto& self, QTreeWidgetItem* item) -> void {
                if (!item) return;
                if (item->text(0).startsWith(QStringLiteral("U10-TC-"))) ++count;
                for (int i = 0; i < item->childCount(); ++i) self(self, item->child(i));
            };
            for (int i = 0; i < specTree->topLevelItemCount(); ++i) {
                walk(walk, specTree->topLevelItem(i));
            }
            return count;
        };

        // 3. Clicking a Test Plan in OutlineDock emits testPlanSelected, filters TestsView, switches progress bar to Pass Rate & enables Edit Plan
        QSignalSpy planSpy(outlineDock, &OutlineDock::testPlanSelected);
        emit outlineTree->itemClicked(planOutlineItem, 0);
        QApplication::processEvents();
        QCOMPARE(planSpy.count(), 1);
        QCOMPARE(planSpy.takeFirst().at(0).toString(), QStringLiteral("U10-TPLAN-001"));
        QCOMPARE(planCombo->currentData().toString(), QStringLiteral("U10-TPLAN-001"));
        QVERIFY(editPlanBtn->isEnabled());
        QCOMPARE(covBar->format(), QStringLiteral("%p% Passed"));
        QCOMPARE(covBar->maximum(), 1);
        QCOMPARE(covBar->value(), 0);
        QCOMPARE(countCasesInSpecTree(), 1);

        // 4. Clicking "All Test Cases" in OutlineDock restores Coverage mode & all cases; Verified Reqs & Uncovered -> Generate TC jumps coverage to 100%
        QSignalSpy allSpy(outlineDock, &OutlineDock::testAllSelected);
        emit outlineTree->itemClicked(allCasesItem, 0);
        QApplication::processEvents();
        QCOMPARE(allSpy.count(), 1);
        QCOMPARE(planCombo->currentData().toString(), QString());
        QVERIFY(!editPlanBtn->isEnabled());
        QCOMPARE(covBar->format(), QStringLiteral("%p% Covered"));
        QCOMPARE(covBar->maximum(), 2);
        QCOMPARE(covBar->value(), 1);

        // Verify "Verified Reqs" column (col 2) is visible by default & shows U10-REQ-002 on U10-TC-001
        QVERIFY(!specTree->isColumnHidden(2));
        QCOMPARE(specTree->headerItem()->text(2), QStringLiteral("Verified Reqs"));
        QString verifiedReqsCell;
        auto findTcVerified = [&](const auto& self, QTreeWidgetItem* item) -> void {
            if (!item) return;
            if (item->text(0) == QStringLiteral("U10-TC-001")) {
                verifiedReqsCell = item->text(2);
                return;
            }
            for (int i = 0; i < item->childCount(); ++i) self(self, item->child(i));
        };
        for (int i = 0; i < specTree->topLevelItemCount(); ++i) {
            findTcVerified(findTcVerified, specTree->topLevelItem(i));
        }
        QVERIFY2(verifiedReqsCell.contains(QStringLiteral("U10-REQ-002")), qPrintable(verifiedReqsCell));

        // Switch to Requirements -> select built-in "Uncovered by Tests" view -> ONLY U10-REQ-003 matches
        auto* actReqs = win.findChild<QAction*>(QStringLiteral("ActionModule_Requirements"));
        QVERIFY(actReqs != nullptr);
        actReqs->trigger();
        QApplication::processEvents();

        auto* reqView = win.findChild<RequirementsView*>();
        QVERIFY(reqView != nullptr);
        auto* reqViewCombo = reqView->findChild<QComboBox*>(QStringLiteral("ModuleToolbarViewCombo"));
        auto* reqGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        QVERIFY(reqViewCombo != nullptr && reqGrid != nullptr);

        const int uncovViewIdx = reqViewCombo->findText(QStringLiteral("Uncovered by Tests"));
        QVERIFY2(uncovViewIdx >= 0, "Built-in 'Uncovered by Tests' view missing from RequirementsView");
        reqViewCombo->setCurrentIndex(uncovViewIdx);
        QApplication::processEvents();

        QCOMPARE(reqGrid->topLevelItemCount(), 1);
        QCOMPARE(reqGrid->topLevelItem(0)->text(0), QStringLiteral("U10-REQ-003"));

        // Generate Test Case directly from RequirementsView -> creates linked TC, opens editor, clears uncovered view
        const QString genTcId = reqView->generateTestCaseForRequirement(QStringLiteral("U10-REQ-003"));
        QApplication::processEvents();
        QVERIFY2(genTcId.startsWith(QStringLiteral("U10-TC-")), qPrintable(genTcId));
        QCOMPARE(win.activeEditorArtifactId(), genTcId);
        QCOMPARE(reqGrid->topLevelItemCount(), 0);

        // Return to Tests -> coverage jumped to 2/2 (100%), both TCs visible, newly generated TC shows U10-REQ-003
        actTests->trigger();
        QApplication::processEvents();
        QCOMPARE(covBar->maximum(), 2);
        QCOMPARE(covBar->value(), 2);
        QCOMPARE(countCasesInSpecTree(), 2);
        QString genVerifiedCell;
        auto findGenVerified = [&](const auto& self, QTreeWidgetItem* item) -> void {
            if (!item) return;
            if (item->text(0) == genTcId) {
                genVerifiedCell = item->text(2);
                return;
            }
            for (int i = 0; i < item->childCount(); ++i) self(self, item->child(i));
        };
        for (int i = 0; i < specTree->topLevelItemCount(); ++i) {
            findGenVerified(findGenVerified, specTree->topLevelItem(i));
        }
        QVERIFY2(genVerifiedCell.contains(QStringLiteral("U10-REQ-003")), qPrintable(genVerifiedCell));

        // Clicking Plan in OutlineDock now visibly filters TestsSpecTree from 2 cases down to 1 assigned case
        QVERIFY(outlineTree->topLevelItemCount() == 3);
        QVERIFY2(outlineTree->topLevelItem(0)->text(0).contains(QStringLiteral("All Test Suites (2)")),
                 qPrintable(outlineTree->topLevelItem(0)->text(0)));
        planOutlineItem = outlineTree->topLevelItem(1)->child(0);
        QVERIFY(planOutlineItem != nullptr);
        emit outlineTree->itemClicked(planOutlineItem, 0);
        QApplication::processEvents();
        QCOMPARE(planCombo->currentData().toString(), QStringLiteral("U10-TPLAN-001"));
        QCOMPARE(countCasesInSpecTree(), 1);
        QVERIFY(editPlanBtn->isEnabled());

        const int b2Idx = buildCombo->findData(QStringLiteral("U10-BLD-002"));
        QVERIFY(b2Idx >= 0);
        buildCombo->setCurrentIndex(b2Idx);
        QApplication::processEvents();

        QVERIFY(!allCasesCheck->isChecked());
        QCOMPARE(historyTable->rowCount(), 0);
        QCOMPARE(win.openTestRunnerCount(), 0);

        // 5. Single-click select U10-TC-001 in unified TestsSpecTree -> enables ▶ Run Test,
        // shows ALL test steps up front in ArtifactInspectorDock, updates History (0), does NOT open TestRunnerDock
        QTreeWidgetItem* tc1Item = nullptr;
        auto findTcItem = [&](const auto& self, QTreeWidgetItem* item) -> void {
            if (!item || tc1Item) return;
            if (item->text(0) == QStringLiteral("U10-TC-001")) {
                tc1Item = item;
                return;
            }
            for (int i = 0; i < item->childCount(); ++i) self(self, item->child(i));
        };
        for (int i = 0; i < specTree->topLevelItemCount(); ++i) {
            findTcItem(findTcItem, specTree->topLevelItem(i));
        }
        QVERIFY(tc1Item != nullptr);
        specTree->setCurrentItem(tc1Item);
        QApplication::processEvents();

        auto* inspector = win.findChild<ArtifactInspectorDock*>(QStringLiteral("ArtifactInspectorDock"));
        QVERIFY(inspector != nullptr);
        auto* stepsBox = inspector->findChild<QGroupBox*>(QStringLiteral("InspectorTestStepsBox"));
        auto* stepsTable = inspector->findChild<QTableWidget*>(QStringLiteral("InspectorTestStepsTable"));
        QVERIFY(stepsBox != nullptr && stepsTable != nullptr);
        QVERIFY(!stepsBox->isHidden());
        QCOMPARE(stepsTable->rowCount(), 2);
        QCOMPARE(stepsTable->item(0, 1)->text(), QStringLiteral("Assert E-Stop input"));
        QCOMPARE(stepsTable->item(1, 1)->text(), QStringLiteral("Verify HV bus discharge"));
        QCOMPARE(stepsTable->item(1, 2)->text(), QStringLiteral("Bus < 60 V within 5 s"));

        QVERIFY(runSelectedBtn->isEnabled());
        QVERIFY(!runSelectedBtn->text().contains(QStringLiteral("▶")));

        // TestsSpecTree lists TestCases directly (no TestSuite rows); selecting the Test Suite in OutlineDock
        // filters TestsSpecTree to that suite, shows its cases in ArtifactInspectorDock, and enables "Run Suite (1)"!
        QCOMPARE(specTree->topLevelItemCount(), 1);
        QCOMPARE(specTree->topLevelItem(0)->text(0), QStringLiteral("U10-TC-001"));
        specTree->setCurrentItem(nullptr);
        QApplication::processEvents();
        suiteOutlineItem = outlineTree->topLevelItem(2)->child(0);
        QVERIFY(suiteOutlineItem != nullptr);
        emit outlineTree->itemClicked(suiteOutlineItem, 0);
        QApplication::processEvents();
        QVERIFY(!stepsBox->isHidden());
        QVERIFY2(stepsBox->title().contains(QStringLiteral("Test Cases in Suite (1)")), qPrintable(stepsBox->title()));
        QCOMPARE(stepsTable->rowCount(), 1);
        QVERIFY2(runSelectedBtn->isEnabled() && runSelectedBtn->text().contains(QStringLiteral("Run Suite (1)")),
                 qPrintable(runSelectedBtn->text()));

        // Restore plan + build selection and re-select U10-TC-001 to verify single-case Run Test button and History (0)
        emit outlineTree->itemClicked(planOutlineItem, 0);
        QApplication::processEvents();
        buildCombo->setCurrentIndex(buildCombo->findData(QStringLiteral("U10-BLD-002")));
        QApplication::processEvents();
        tc1Item = nullptr;
        for (int i = 0; i < specTree->topLevelItemCount(); ++i) {
            findTcItem(findTcItem, specTree->topLevelItem(i));
        }
        QVERIFY(tc1Item != nullptr);
        specTree->setCurrentItem(tc1Item);
        QApplication::processEvents();
        QCOMPARE(runSelectedBtn->text(), QStringLiteral("Run Test"));
        QVERIFY2(historyToggleBtn->text().contains(QStringLiteral("(0)")), qPrintable(historyToggleBtn->text()));
        QVERIFY(historyPane->isHidden());
        QCOMPARE(win.openTestRunnerCount(), 0);
        QVERIFY(win.findChildren<TestRunnerDock*>().isEmpty());

        // 6. Click "▶ Run Test" -> launches first-class dockable TestRunnerDock
        runSelectedBtn->click();
        QApplication::processEvents();

        QCOMPARE(win.openTestRunnerCount(), 1);
        auto* runnerDock = win.findChild<TestRunnerDock*>(QStringLiteral("TestRunnerDock_U10-TC-001"));
        QVERIFY(runnerDock != nullptr);
        QCOMPARE(runnerDock->allowedAreas(), Qt::AllDockWidgetAreas);
        QVERIFY(!runnerDock->isHidden());

        // Verify Focus Mode (Ctrl+M) preserves TestRunnerDock alongside WorkspaceDock
        win.toggleFocusMode();
        QApplication::processEvents();
        QVERIFY(win.isFocusModeActive());
        QVERIFY(!runnerDock->isHidden());
        win.toggleFocusMode();
        QApplication::processEvents();
        QVERIFY(!win.isFocusModeActive());

        // Verify switching WorkspaceDock to Requirements keeps TestRunnerDock open & intact
        QVERIFY(actReqs != nullptr);
        actReqs->trigger();
        QApplication::processEvents();
        QCOMPARE(win.openTestRunnerCount(), 1);
        QVERIFY(!runnerDock->isHidden());
        QCOMPARE(runnerDock->testCaseId(), QStringLiteral("U10-TC-001"));

        // Step-by-step IBM ELM verification inside TestRunnerDock:
        // Steps start as NotRun (never pre-passed!), per-step comment + evidence + verdict row-by-row, then Final Comment + Finish & Save!
        auto* runnerSteps = runnerDock->findChild<QTableWidget*>(QStringLiteral("TestRunnerStepsTable"));
        auto* btnPassStep = runnerDock->findChild<QPushButton*>(QStringLiteral("TestRunnerPassStepBtn"));
        auto* btnFailStep = runnerDock->findChild<QPushButton*>(QStringLiteral("TestRunnerFailStepBtn"));
        auto* btnSaveExec = runnerDock->findChild<QPushButton*>(QStringLiteral("TestRunnerSaveBtn"));
        auto* stepActualEd = runnerDock->findChild<QLineEdit*>(QStringLiteral("TestRunnerStepActualEdit"));
        auto* stepMeasEd = runnerDock->findChild<QLineEdit*>(QStringLiteral("TestRunnerStepMeasuredEdit"));
        auto* stepCommentEd = runnerDock->findChild<QLineEdit*>(QStringLiteral("TestRunnerStepCommentEdit"));
        auto* finalNotesEd = runnerDock->findChild<QTextEdit*>(QStringLiteral("TestRunnerNotesEdit"));
        QVERIFY(runnerSteps && btnPassStep && btnFailStep && btnSaveExec && stepActualEd && stepMeasEd && stepCommentEd && finalNotesEd);
        QCOMPARE(runnerSteps->rowCount(), 2);
        QCOMPARE(runnerSteps->columnCount(), 8);
        QCOMPARE(runnerSteps->item(0, 7)->text(), QStringLiteral("NotRun"));
        QCOMPARE(runnerSteps->item(1, 7)->text(), QStringLiteral("NotRun"));
        QCOMPARE(runnerDock->currentStepRow(), 0);

        // Validate Step 1 with comment + evidence -> Pass Step auto-advances to Step 2 (does NOT save/finish test yet!)
        stepActualEd->setText(QStringLiteral("Relay opened cleanly"));
        emit stepActualEd->textEdited(stepActualEd->text());
        stepMeasEd->setText(QStringLiteral("32 ms"));
        emit stepMeasEd->textEdited(stepMeasEd->text());
        stepCommentEd->setText(QStringLiteral("Scope CH1 verified"));
        emit stepCommentEd->textEdited(stepCommentEd->text());
        const QString evFile = tmp.path() + QStringLiteral("/scope_step1.txt");
        const QString evFile2 = tmp.path() + QStringLiteral("/log_step1.csv");
        {
            QFile f(evFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("CH1=32ms");
            QFile f2(evFile2);
            QVERIFY(f2.open(QIODevice::WriteOnly));
            f2.write("t,v\n0,48\n");
        }
        runnerDock->attachEvidenceFileToStep(0, evFile);
        runnerDock->attachEvidenceFileToStep(0, evFile2);
        QCOMPARE(runnerSteps->item(0, 6)->text(), QStringLiteral("2 files"));
        btnPassStep->click();
        QApplication::processEvents();
        QCOMPARE(runnerSteps->item(0, 7)->text(), QStringLiteral("Pass"));
        QCOMPARE(runnerSteps->item(0, 4)->text(), QStringLiteral("32 ms"));
        QCOMPARE(runnerSteps->item(0, 5)->text(), QStringLiteral("Scope CH1 verified"));
        QCOMPARE(runnerDock->currentStepRow(), 1);
        QVERIFY(runnerDock->isDirty());

        // Validate Step 2 as Fail with step comment + final conclusion comment
        stepActualEd->setText(QStringLiteral("Bus stayed at 85 V"));
        emit stepActualEd->textEdited(stepActualEd->text());
        stepCommentEd->setText(QStringLiteral("Bleeder resistor overheated"));
        emit stepCommentEd->textEdited(stepCommentEd->text());
        btnFailStep->click();
        QApplication::processEvents();
        QCOMPARE(runnerSteps->item(1, 7)->text(), QStringLiteral("Fail"));
        finalNotesEd->setPlainText(QStringLiteral("Bench run aborted after discharge failure on Step 2."));
        QVERIFY(runnerDock->isDirty());

        // Click "Finish & Save Execution" -> persists TEX with per-step comments, step evidence, final comment & Fail verdict
        btnSaveExec->click();
        QApplication::processEvents();
        QVERIFY(!runnerDock->isDirty());

        {
            WorkspaceService verifyWs;
            QVERIFY(verifyWs.openWorkspace(tmp.path()));
            const auto execs = verifyWs.collectTestExecutions(QString(), true);
            QCOMPARE(execs.size(), 1);
            QCOMPARE(execs[0].overallStatus, QStringLiteral("Fail"));
            QCOMPARE(execs[0].summaryNotes, QStringLiteral("Bench run aborted after discharge failure on Step 2."));
            QCOMPARE(execs[0].stepResults.size(), 2);
            QCOMPARE(execs[0].stepResults[0].notes, QStringLiteral("Scope CH1 verified"));
            QCOMPARE(execs[0].stepResults[0].attachments.size(), 2);
            QCOMPARE(execs[0].stepResults[1].notes, QStringLiteral("Bleeder resistor overheated"));
        }

        // Switch back to Tests so OutlineDock & TestsView are active and verify live updates
        actTests->trigger();
        QApplication::processEvents();

        // Unified TestsSpecTree shows Last Result == "Fail" on U10-TC-001
        QString tc1LastResult;
        auto findTcResult = [&](const auto& self, QTreeWidgetItem* item) -> void {
            if (!item) return;
            if (item->text(0) == QStringLiteral("U10-TC-001")) {
                tc1LastResult = item->text(3);
                return;
            }
            for (int i = 0; i < item->childCount(); ++i) self(self, item->child(i));
        };
        for (int i = 0; i < specTree->topLevelItemCount(); ++i) {
            findTcResult(findTcResult, specTree->topLevelItem(i));
        }
        QCOMPARE(tc1LastResult, QStringLiteral("Fail"));

        // Toggle History drawer ON -> shows the Fail execution on U10-BLD-002
        QVERIFY2(historyToggleBtn->text().contains(QStringLiteral("(1)")), qPrintable(historyToggleBtn->text()));
        historyToggleBtn->setChecked(true);
        QApplication::processEvents();
        QVERIFY(!historyPane->isHidden());
        QCOMPARE(historyTable->rowCount(), 1);
        QVERIFY(historyTable->item(0, 1)->text().contains(QStringLiteral("U10-TC-001")));
        QCOMPARE(historyTable->item(0, 2)->text(), QStringLiteral("U10-TPLAN-001"));
        QCOMPARE(historyTable->item(0, 3)->text(), QStringLiteral("U10-BLD-002"));
        QCOMPARE(historyTable->item(0, 6)->text(), QStringLiteral("Fail"));
        QVERIFY2(historyTable->item(0, 8)->text().contains(QStringLiteral("2 files")),
                 qPrintable(historyTable->item(0, 8)->text()));
        QCOMPARE(historyTable->item(0, 8)->data(Qt::UserRole).toStringList().size(), 2);
        QVERIFY2(historyTable->item(0, 9)->text().contains(QStringLiteral("Bench run aborted")),
                 qPrintable(historyTable->item(0, 9)->text()));

        // Selecting the Execution row in History drives ArtifactInspectorDock live with step results + comments!
        historyTable->setCurrentCell(0, 1);
        QApplication::processEvents();
        QVERIFY(!stepsBox->isHidden());
        QVERIFY2(stepsBox->title().contains(QStringLiteral("Step Results (2)")), qPrintable(stepsBox->title()));
        QCOMPARE(stepsTable->rowCount(), 2);
        QVERIFY2(stepsTable->item(0, 1)->text().contains(QStringLiteral("Scope CH1 verified")),
                 qPrintable(stepsTable->item(0, 1)->text()));
        QVERIFY2(stepsTable->item(1, 1)->text().contains(QStringLiteral("Bleeder resistor overheated")),
                 qPrintable(stepsTable->item(1, 1)->text()));
        QCOMPARE(stepsTable->item(1, 2)->text(), QStringLiteral("Fail"));

        // Opening U10-TC-001 in ArtifactEditorWidget -> Execution History tab shows live step results, comments, evidence & final comment!
        emit testsView->requestOpenArtifactEditor(QStringLiteral("U10-TC-001"));
        QApplication::processEvents();
        auto* tcEdDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_U10-TC-001"));
        QVERIFY(tcEdDock != nullptr && tcEdDock->editor() != nullptr);
        auto* edExecTable = tcEdDock->editor()->findChild<QTableWidget*>(QStringLiteral("ArtifactTcExecTable"));
        auto* edExecSteps = tcEdDock->editor()->findChild<QTableWidget*>(QStringLiteral("ArtifactTcExecStepsTable"));
        auto* edExecFinal = tcEdDock->editor()->findChild<QTextEdit*>(QStringLiteral("ArtifactTcExecFinalCommentEdit"));
        QVERIFY(edExecTable && edExecSteps && edExecFinal);
        QCOMPARE(edExecTable->rowCount(), 1);
        emit edExecTable->cellClicked(0, 0);
        QApplication::processEvents();
        QCOMPARE(edExecSteps->rowCount(), 2);
        QCOMPARE(edExecSteps->item(0, 4)->text(), QStringLiteral("Scope CH1 verified"));
        QVERIFY2(edExecSteps->item(0, 5)->text().contains(QStringLiteral("2 files")),
                 qPrintable(edExecSteps->item(0, 5)->text()));
        QCOMPARE(edExecSteps->item(0, 5)->data(Qt::UserRole).toStringList().size(), 2);
        QCOMPARE(edExecTable->item(0, 7)->data(Qt::UserRole).toStringList().size(), 2);
        QCOMPARE(edExecSteps->item(0, 6)->text(), QStringLiteral("Pass"));
        QCOMPARE(edExecSteps->item(1, 4)->text(), QStringLiteral("Bleeder resistor overheated"));
        QCOMPARE(edExecSteps->item(1, 6)->text(), QStringLiteral("Fail"));
        QVERIFY2(edExecFinal->toPlainText().contains(QStringLiteral("Bench run aborted")),
                 qPrintable(edExecFinal->toPlainText()));

        // OutlineDock still accurately reflects Plan pass count (0/1)
        QCOMPARE(outlineTree->topLevelItemCount(), 3);
        QVERIFY2(outlineTree->topLevelItem(1)->child(0)->text(0).contains(QStringLiteral("DVT Safety Qualification (0/1)")),
                 qPrintable(outlineTree->topLevelItem(1)->child(0)->text(0)));

        // ProblemsDock surfaces the failed test under category "tests" with severity "Error"
        auto* problemsTree = win.findChild<QTreeWidget*>(QStringLiteral("ProblemsTree"));
        auto* problemsFilter = win.findChild<QComboBox*>(QStringLiteral("ProblemsFilterCombo"));
        QVERIFY(problemsTree && problemsFilter);
        const int testsCatIdx = problemsFilter->findData(QStringLiteral("tests"));
        QVERIFY(testsCatIdx >= 0);
        problemsFilter->setCurrentIndex(testsCatIdx);
        QApplication::processEvents();

        bool sawFailedTestProblem = false;
        for (int i = 0; i < problemsTree->topLevelItemCount(); ++i) {
            auto* row = problemsTree->topLevelItem(i);
            if (!row->isHidden() &&
                row->text(0) == QStringLiteral("Error") &&
                row->text(1) == QStringLiteral("Failed Test") &&
                row->text(3) == QStringLiteral("U10-TC-001")) {
                sawFailedTestProblem = true;
                break;
            }
        }
        QVERIFY2(sawFailedTestProblem, "Expected Failed Test Error row for U10-TC-001 in ProblemsDock");

        AppSettings::resetToDefaults();
    }

    void testFaseDMethodologiesSprintsBaselinesProperties() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString subPath = QStringLiteral("subprojects/bms");

        // Seed realistic workspace with root + subproject, V-Model phases, sprints, milestone, requirements & work items
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Fase D Vehicle"), QStringLiteral("FD"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("v_model")));

            ProjectConfig bmsCfg;
            bmsCfg.name = QStringLiteral("Battery Management");
            bmsCfg.prefix = QStringLiteral("BMS");
            bmsCfg.inherits = true;
            QVERIFY(seed.createSubproject(QString(), QStringLiteral("bms"), bmsCfg));

            Milestone ms;
            ms.id = QStringLiteral("FD-MS-001");
            ms.title = QStringLiteral("System Design Gate");
            ms.gateCode = QStringLiteral("SDR");
            ms.targetDate = QStringLiteral("2027-04-15");
            ms.status = QStringLiteral("Active");
            QVERIFY(seed.saveMilestone(QString(), ms));

            const auto phases = seed.repo().loadLifecyclePhases(QString());
            QVERIFY(!phases.isEmpty());
            const QString firstPhaseId = phases.first().id;

            Sprint sp1;
            sp1.id = QStringLiteral("FD-SPRINT-001");
            sp1.name = QStringLiteral("Sprint-01");
            sp1.goal = QStringLiteral("Deliver HV Safety Interlock");
            sp1.startDate = QStringLiteral("2026-12-01");
            sp1.endDate = QStringLiteral("2026-12-15");
            sp1.status = QStringLiteral("Active");
            sp1.capacityHours = 40.0;
            sp1.phaseId = firstPhaseId;
            sp1.milestoneId = ms.id;
            QVERIFY(seed.saveSprint(QString(), sp1));

            Sprint sp2;
            sp2.id = QStringLiteral("FD-SPRINT-002");
            sp2.name = QStringLiteral("Sprint-02");
            sp2.goal = QStringLiteral("HIL Integration");
            sp2.startDate = QStringLiteral("2026-12-16");
            sp2.endDate = QStringLiteral("2026-12-30");
            sp2.status = QStringLiteral("Planned");
            sp2.capacityHours = 32.0;
            QVERIFY(seed.saveSprint(QString(), sp2));

            WorkItem wiDone;
            wiDone.id = QStringLiteral("FD-TASK-001");
            wiDone.workItemType = QStringLiteral("Task");
            wiDone.summary = QStringLiteral("Design IMD Isolation Board");
            wiDone.status = QStringLiteral("Closed");
            wiDone.sprint = sp1.name;
            wiDone.storyPoints = 5;
            wiDone.estimatedHours = 12.0;
            wiDone.spentHours = 12.0;
            wiDone.remainingHours = 0.0;
            wiDone.updatedAt = QStringLiteral("2026-12-08T12:00:00Z");
            QVERIFY(seed.saveWorkItem(QString(), wiDone));

            WorkItem wiBlocked;
            wiBlocked.id = QStringLiteral("FD-TASK-002");
            wiBlocked.workItemType = QStringLiteral("Defect");
            wiBlocked.summary = QStringLiteral("Contactor Precharge Fault");
            wiBlocked.status = QStringLiteral("Blocked");
            wiBlocked.sprint = sp1.name;
            wiBlocked.storyPoints = 3;
            wiBlocked.estimatedHours = 10.0;
            wiBlocked.spentHours = 2.0;
            wiBlocked.remainingHours = 8.0;
            QVERIFY(seed.saveWorkItem(QString(), wiBlocked));

            WorkItem wiBacklog;
            wiBacklog.id = QStringLiteral("FD-TASK-003");
            wiBacklog.workItemType = QStringLiteral("Story");
            wiBacklog.summary = QStringLiteral("Log Cell Temps over CAN");
            wiBacklog.status = QStringLiteral("Ready");
            wiBacklog.storyPoints = 2;
            wiBacklog.estimatedHours = 6.0;
            QVERIFY(seed.saveWorkItem(QString(), wiBacklog));

            Requirement req;
            req.id = QStringLiteral("FD-REQ-001");
            req.title = QStringLiteral("HV Isolation Threshold");
            req.statement = QStringLiteral("System SHALL trip below 500 Ohm/V.");
            req.status = QStringLiteral("Draft");
            req.version = QStringLiteral("1.0");
            req.owner = QStringLiteral("Alice");
            QVERIFY(seed.saveRequirement(QString(), req));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        // -------------------------------------------------------------------
        // 1. UI-11A: Methodologies & Gate Governance (LifecycleView)
        // -------------------------------------------------------------------
        auto* actLifecycle = win.findChild<QAction*>(QStringLiteral("ActionModule_Lifecycle"));
        QVERIFY(actLifecycle != nullptr);
        actLifecycle->trigger();
        QApplication::processEvents();

        auto* lcView = win.findChild<LifecycleView*>();
        QVERIFY(lcView != nullptr);

        auto* tplCombo = lcView->findChild<QComboBox*>(QStringLiteral("LifecycleTemplateCombo"));
        auto* enfCombo = lcView->findChild<QComboBox*>(QStringLiteral("LifecycleEnforcementCombo"));
        auto* readinessTable = lcView->findChild<QTableWidget*>(QStringLiteral("LifecycleReadinessTable"));
        auto* genMinBtn = lcView->findChild<QPushButton*>(QStringLiteral("LifecycleGenGateMinutesBtn"));
        QVERIFY(tplCombo && enfCombo && readinessTable && genMinBtn);

        QVERIFY2(tplCombo->findData(QStringLiteral("v_model")) >= 0, "Expected v_model template in LifecycleTemplateCombo");
        QVERIFY2(tplCombo->findData(QStringLiteral("custom")) >= 0, "Expected custom template in LifecycleTemplateCombo");
        QCOMPARE(tplCombo->currentData().toString(), QStringLiteral("v_model"));

        // Switch enforcement mode to strict_gate and back to advisory, verifying persistence
        const int strictIdx = enfCombo->findData(QStringLiteral("strict_gate"));
        const int advIdx = enfCombo->findData(QStringLiteral("advisory"));
        QVERIFY(strictIdx >= 0 && advIdx >= 0);
        enfCombo->setCurrentIndex(strictIdx);
        QApplication::processEvents();
        {
            WorkspaceService checkWs;
            QVERIFY(checkWs.openWorkspace(tmp.path()));
            const auto lc = checkWs.repo().loadLifecycleConfig(QString());
            QVERIFY(lc.has_value());
            QCOMPARE(lc->enforcementMode, QStringLiteral("strict_gate"));
        }
        enfCombo->setCurrentIndex(advIdx);
        QApplication::processEvents();
        {
            WorkspaceService checkWs;
            QVERIFY(checkWs.openWorkspace(tmp.path()));
            const auto lc = checkWs.repo().loadLifecycleConfig(QString());
            QVERIFY(lc.has_value());
            QCOMPARE(lc->enforcementMode, QStringLiteral("advisory"));
        }

        // Verify readiness table has 4 columns and double-clicking emits requestNavigateForReadinessMetric
        QCOMPARE(readinessTable->columnCount(), 4);
        QVERIFY(readinessTable->rowCount() >= 1);
        QSignalSpy readinessNavSpy(lcView, &LifecycleView::requestNavigateForReadinessMetric);
        emit readinessTable->cellDoubleClicked(0, 0);
        QApplication::processEvents();
        QCOMPARE(readinessNavSpy.count(), 1);
        QVERIFY(!readinessNavSpy.at(0).at(0).toString().isEmpty());

        // Return to Lifecycle and trigger Generate Gate Minutes -> creates Wiki page + saves minutesWikiRef
        actLifecycle->trigger();
        QApplication::processEvents();
        genMinBtn->click();
        QApplication::processEvents();

        {
            WorkspaceService checkWs;
            QVERIFY(checkWs.openWorkspace(tmp.path()));
            const auto phases = checkWs.repo().loadLifecyclePhases(QString());
            QVERIFY(!phases.isEmpty());
            const QString savedRef = phases.first().gateReview.minutesWikiRef;
            QVERIFY2(!savedRef.isEmpty(), "Expected minutesWikiRef to be saved on phase");

            const auto pages = checkWs.repo().loadWikiPages(QString());
            bool foundMinutesPage = false;
            for (const auto& pg : pages) {
                if (pg.relativePath == savedRef) {
                    foundMinutesPage = true;
                    break;
                }
            }
            QVERIFY2(foundMinutesPage, qPrintable(QStringLiteral("Expected generated wiki page %1 on disk").arg(savedRef)));
        }

        // -------------------------------------------------------------------
        // 2. UI-11B: Sprint Center (ScheduleView Page 3)
        // -------------------------------------------------------------------
        auto* actSprints = win.findChild<QAction*>(QStringLiteral("ActionModule_Sprints"));
        QVERIFY(actSprints != nullptr);
        actSprints->trigger();
        QApplication::processEvents();

        auto* schedView = win.findChild<ScheduleView*>();
        QVERIFY(schedView != nullptr);
        QCOMPARE(schedView->currentPageIndex(), 3);

        auto* burnWidget = schedView->findChild<SprintBurndownWidget*>(QStringLiteral("SprintBurndownWidget"));
        auto* velBtn = schedView->findChild<QPushButton*>(QStringLiteral("SprintChartVelocityBtn"));
        auto* burnBtn = schedView->findChild<QPushButton*>(QStringLiteral("SprintChartBurndownBtn"));
        auto* kpiLabel = schedView->findChild<QLabel*>(QStringLiteral("SprintKpiLabel"));
        auto* spCombo = schedView->findChild<QComboBox*>(QStringLiteral("SprintActiveCombo"));
        auto* spItemsList = schedView->findChild<QListWidget*>(QStringLiteral("SprintItemsList"));
        QVERIFY(burnWidget && velBtn && burnBtn && kpiLabel && spCombo && spItemsList);

        // Select Sprint-01 and verify KPI label & burndown/velocity mode switching
        schedView->selectSprint(QStringLiteral("FD-SPRINT-001"));
        QApplication::processEvents();
        QCOMPARE(spCombo->currentData(Qt::UserRole).toString(), QStringLiteral("Sprint-01"));
        QCOMPARE(spItemsList->count(), 2);
        QVERIFY2(kpiLabel->text().contains(QStringLiteral("Items: 1/2")), qPrintable(kpiLabel->text()));
        QVERIFY2(kpiLabel->text().contains(QStringLiteral("Points: 5/8")), qPrintable(kpiLabel->text()));
        QVERIFY2(kpiLabel->text().contains(QStringLiteral("Blocked: 1")), qPrintable(kpiLabel->text()));

        QCOMPARE(burnWidget->mode(), SprintBurndownWidget::Mode::Burndown);
        QVERIFY(!burnWidget->grab().isNull());
        velBtn->click();
        QApplication::processEvents();
        QCOMPARE(burnWidget->mode(), SprintBurndownWidget::Mode::Velocity);
        QVERIFY(!burnWidget->grab().isNull());
        burnBtn->click();
        QApplication::processEvents();
        QCOMPARE(burnWidget->mode(), SprintBurndownWidget::Mode::Burndown);

        // selectSprint by ID switches to Sprint-02
        schedView->selectSprint(QStringLiteral("FD-SPRINT-002"));
        QApplication::processEvents();
        QCOMPARE(spCombo->currentData(Qt::UserRole).toString(), QStringLiteral("Sprint-02"));
        QCOMPARE(spItemsList->count(), 0);

        // Rollover unfinished items from Sprint-01 -> Sprint-02 and verify refreshed lists
        {
            WorkspaceService rollWs;
            QVERIFY(rollWs.openWorkspace(tmp.path()));
            const int moved = SprintMetricsService::rolloverUnfinishedItems(
                rollWs, QString(), QStringLiteral("Sprint-01"), QStringLiteral("Sprint-02"), true);
            QCOMPARE(moved, 1); // FD-TASK-002 (Blocked) moves; FD-TASK-001 (Closed) stays
        }
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();
        actSprints->trigger();
        QApplication::processEvents();
        schedView->selectSprint(QStringLiteral("Sprint-02"));
        QApplication::processEvents();
        QCOMPARE(spItemsList->count(), 1);
        QCOMPARE(spItemsList->item(0)->data(Qt::UserRole).toString(), QStringLiteral("FD-TASK-002"));
        schedView->selectSprint(QStringLiteral("Sprint-01"));
        QApplication::processEvents();
        QCOMPARE(spItemsList->count(), 1);
        QCOMPARE(spItemsList->item(0)->data(Qt::UserRole).toString(), QStringLiteral("FD-TASK-001"));

        // -------------------------------------------------------------------
        // 3. UI-12A: Baselines v2 (LifecycleView Page 1 + ExportService)
        // -------------------------------------------------------------------
        Baseline bl1;
        Baseline bl2;
        {
            WorkspaceService blWs;
            QVERIFY(blWs.openWorkspace(tmp.path()));
            bl1 = LifecycleService::createBaselineSnapshot(
                QStringLiteral("FD-BL-001"),
                QStringLiteral("BL-Initial"),
                QStringLiteral("Initial freeze"),
                QStringLiteral("Tester"),
                QString(),
                QString(),
                blWs.index(),
                QString(),
                true);
            QVERIFY(blWs.saveBaseline(QString(), bl1));

            auto reqOpt = blWs.findRequirementById(QStringLiteral("FD-REQ-001"));
            QVERIFY(reqOpt.has_value());
            reqOpt->status = QStringLiteral("Approved");
            reqOpt->version = QStringLiteral("2.0");
            reqOpt->title = QStringLiteral("HV Isolation Threshold (Approved)");
            QVERIFY(blWs.saveRequirement(QString(), *reqOpt));

            bl2 = LifecycleService::createBaselineSnapshot(
                QStringLiteral("FD-BL-002"),
                QStringLiteral("BL-Approved"),
                QStringLiteral("Post-review freeze"),
                QStringLiteral("Tester"),
                QString(),
                QString(),
                blWs.index(),
                QString(),
                true);
            QVERIFY(blWs.saveBaseline(QString(), bl2));

            const QString pkgMd = ExportService::exportBaselinePackageMarkdown(blWs, bl2, bl1);
            const QString pkgHtml = ExportService::exportBaselinePackageHtml(blWs, bl2, bl1);
            QVERIFY2(pkgMd.contains(QStringLiteral("BL-Approved")) && pkgMd.contains(QStringLiteral("FD-REQ-001")),
                     qPrintable(pkgMd.left(300)));
            QVERIFY2(pkgHtml.contains(QStringLiteral("BL-Approved")) && pkgHtml.contains(QStringLiteral("FD-REQ-001")),
                     qPrintable(pkgHtml.left(300)));
        }

        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();
        auto* actBaselines = win.findChild<QAction*>(QStringLiteral("ActionModule_Baselines"));
        QVERIFY(actBaselines != nullptr);
        actBaselines->trigger();
        QApplication::processEvents();

        auto* blTable = lcView->findChild<QTableWidget*>(QStringLiteral("BaselinesTable"));
        auto* snapTable = lcView->findChild<QTableWidget*>(QStringLiteral("BaselineSnapshotTable"));
        auto* baseCombo = lcView->findChild<QComboBox*>(QStringLiteral("BaselineBaseCombo"));
        auto* targetCombo = lcView->findChild<QComboBox*>(QStringLiteral("BaselineTargetCombo"));
        auto* diffBtn = lcView->findChild<QPushButton*>(QStringLiteral("BaselineCompareBtn"));
        auto* diffTable = lcView->findChild<QTableWidget*>(QStringLiteral("BaselineDiffTable"));
        QVERIFY(blTable && snapTable && baseCombo && targetCombo && diffBtn && diffTable);

        QCOMPARE(blTable->rowCount(), 2);
        blTable->selectRow(0);
        blTable->setCurrentCell(0, 0);
        QApplication::processEvents();
        QVERIFY2(snapTable->rowCount() >= 4, qPrintable(QStringLiteral("Snapshot rows: %1").arg(snapTable->rowCount())));

        const int b1Idx = baseCombo->findData(bl1.id);
        const int b2Idx = targetCombo->findData(bl2.id);
        QVERIFY(b1Idx >= 0 && b2Idx >= 0);
        baseCombo->setCurrentIndex(b1Idx);
        targetCombo->setCurrentIndex(b2Idx);
        diffBtn->click();
        QApplication::processEvents();

        QCOMPARE(diffTable->columnCount(), 7);
        bool foundReqDiff = false;
        for (int r = 0; r < diffTable->rowCount(); ++r) {
            if (diffTable->item(r, 1) && diffTable->item(r, 1)->text() == QStringLiteral("FD-REQ-001")) {
                const QString changedFields = diffTable->item(r, 6) ? diffTable->item(r, 6)->text() : QString();
                QVERIFY2(!changedFields.isEmpty() && changedFields != QStringLiteral("—"),
                         qPrintable(QStringLiteral("Expected non-empty Changed Fields, got: %1").arg(changedFields)));
                foundReqDiff = true;
                break;
            }
        }
        QVERIFY2(foundReqDiff, "Expected FD-REQ-001 modification in BaselineDiffTable");

        // -------------------------------------------------------------------
        // 4. UI-12B: ProjectPropertiesDialog (Inheritance & Validation)
        // -------------------------------------------------------------------
        {
            WorkspaceService propWs;
            QVERIFY(propWs.openWorkspace(tmp.path()));

            ProjectPropertiesDialog dlg(&propWs, subPath);
            dlg.show();
            QApplication::processEvents();

            auto* inhTable = dlg.findChild<QTableWidget*>(QStringLiteral("PropInheritanceTable"));
            auto* nameEdit = dlg.findChild<QLineEdit*>(QStringLiteral("PropNameEdit"));
            auto* prefixEdit = dlg.findChild<QLineEdit*>(QStringLiteral("PropPrefixEdit"));
            auto* btnBox = dlg.findChild<QDialogButtonBox*>();
            QVERIFY(inhTable && nameEdit && prefixEdit && btnBox);

            // InheritanceService::inspectInheritance surfaces 6 rows
            QCOMPARE(inhTable->rowCount(), 6);

            auto* okBtn = btnBox->button(QDialogButtonBox::Ok);
            auto* applyBtn = btnBox->button(QDialogButtonBox::Apply);
            QVERIFY(okBtn && applyBtn);
            QVERIFY(okBtn->isEnabled());
            QVERIFY(applyBtn->isEnabled());

            // Entering root project's duplicate prefix ("FD") disables OK & Apply
            prefixEdit->setText(QStringLiteral("FD"));
            QApplication::processEvents();
            QVERIFY(!okBtn->isEnabled());
            QVERIFY(!applyBtn->isEnabled());

            // Restore valid unique prefix and edit project name -> OK saves cleanly
            prefixEdit->setText(QStringLiteral("BMS"));
            nameEdit->setText(QStringLiteral("Battery Management System v2"));
            QApplication::processEvents();
            QVERIFY(okBtn->isEnabled());
            QVERIFY(applyBtn->isEnabled());

            okBtn->click();
            QApplication::processEvents();
            QVERIFY(dlg.configChanged());

            const ProjectNode* updatedNode = propWs.findProjectNode(subPath);
            QVERIFY(updatedNode != nullptr);
            QCOMPARE(updatedNode->rawConfig.name, QStringLiteral("Battery Management System v2"));
            QCOMPARE(updatedNode->rawConfig.prefix, QStringLiteral("BMS"));
        }

        AppSettings::resetToDefaults();
    }

    void testOutlineDockAllViews() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        // Seed a rich repository covering all 14 modules
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Orbital Telemetry"), QStringLiteral("ORB"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("nasa_se")));

            // Dashboard with 2 tabs
            DashboardConfig dash = seed.resolveDashboardConfig(QString());
            if (dash.tabs.size() < 2) {
                DashboardTab tab2;
                tab2.tabId = QStringLiteral("tab_verification");
                tab2.title = QStringLiteral("Verification & Risk");
                DashboardWidgetInstance w1;
                w1.instanceId = QStringLiteral("w_risk_1");
                w1.typeId = QStringLiteral("fmea_risk_summary");
                w1.title = QStringLiteral("Risk Matrix Overview");
                tab2.widgets.append(w1);
                dash.tabs.append(tab2);
                QVERIFY(seed.saveDashboardConfig(QString(), dash));
            }

            // Requirements Spec + Heading + Requirement
            RequirementSpec spec;
            spec.id = QStringLiteral("ORB-SPEC-001");
            spec.title = QStringLiteral("System Requirements");
            spec.docType = QStringLiteral("SRS");
            QVERIFY(seed.saveRequirementSpec(QString(), spec));

            Requirement heading;
            heading.id = QStringLiteral("ORB-REQ-001");
            heading.specId = spec.id;
            heading.itemKind = QStringLiteral("Heading");
            heading.title = QStringLiteral("Power Subsystem");
            QVERIFY(seed.saveRequirement(QString(), heading));

            Requirement req;
            req.id = QStringLiteral("ORB-REQ-002");
            req.specId = spec.id;
            req.parentReqId = heading.id;
            req.title = QStringLiteral("Bus Voltage Regulation");
            req.statement = QStringLiteral("The bus SHALL stay within 28V +/- 2%.");
            req.status = QStringLiteral("Approved");
            QVERIFY(seed.saveRequirement(QString(), req));

            // Milestones & Sprints
            Milestone ms;
            ms.id = QStringLiteral("ORB-MS-001");
            ms.title = QStringLiteral("PDR Gate");
            ms.targetDate = QStringLiteral("2026-08-15");
            ms.status = QStringLiteral("Active");
            QVERIFY(seed.saveMilestone(QString(), ms));

            Sprint sp1;
            sp1.id = QStringLiteral("ORB-SPR-001");
            sp1.name = QStringLiteral("Sprint 1");
            sp1.status = QStringLiteral("Active");
            sp1.startDate = QStringLiteral("2026-07-01");
            sp1.endDate = QStringLiteral("2026-07-14");
            QVERIFY(seed.saveSprint(QString(), sp1));

            Sprint sp2;
            sp2.id = QStringLiteral("ORB-SPR-002");
            sp2.name = QStringLiteral("Sprint 2");
            sp2.status = QStringLiteral("Planned");
            sp2.startDate = QStringLiteral("2026-07-15");
            sp2.endDate = QStringLiteral("2026-07-28");
            QVERIFY(seed.saveSprint(QString(), sp2));

            // WorkItems (Epic + 2 Tasks in distinct sprints)
            WorkItem epic;
            epic.id = QStringLiteral("ORB-EPIC-001");
            epic.workItemType = QStringLiteral("Epic");
            epic.summary = QStringLiteral("Avionics Core");
            epic.status = QStringLiteral("InProgress");
            epic.startDate = QStringLiteral("2026-07-01");
            epic.dueDate = QStringLiteral("2026-08-10");
            QVERIFY(seed.saveWorkItem(QString(), epic));

            WorkItem t1;
            t1.id = QStringLiteral("ORB-TASK-001");
            t1.workItemType = QStringLiteral("Task");
            t1.parentId = epic.id;
            t1.summary = QStringLiteral("Design Power Board");
            t1.sprint = QStringLiteral("Sprint 1");
            t1.status = QStringLiteral("InProgress");
            t1.startDate = QStringLiteral("2026-07-02");
            t1.dueDate = QStringLiteral("2026-07-12");
            QVERIFY(seed.saveWorkItem(QString(), t1));

            WorkItem t2;
            t2.id = QStringLiteral("ORB-TASK-002");
            t2.workItemType = QStringLiteral("Task");
            t2.summary = QStringLiteral("Calibrate Star Tracker");
            t2.sprint = QStringLiteral("Sprint 2");
            t2.status = QStringLiteral("Closed");
            t2.startDate = QStringLiteral("2026-07-16");
            t2.dueDate = QStringLiteral("2026-07-26");
            QVERIFY(seed.saveWorkItem(QString(), t2));

            // Tests
            TestSuite suite;
            suite.id = QStringLiteral("ORB-TSUITE-001");
            suite.title = QStringLiteral("Electrical Verification");
            QVERIFY(seed.saveTestSuite(QString(), suite));

            TestCase tc;
            tc.id = QStringLiteral("ORB-TC-001");
            tc.suiteId = suite.id;
            tc.title = QStringLiteral("Verify 28V Rail Ripple");
            QVERIFY(seed.saveTestCase(QString(), tc));
            QVERIFY(seed.addLink(tc.id, req.id, QStringLiteral("verifies")));

            TestPlan plan;
            plan.id = QStringLiteral("ORB-TPLAN-001");
            plan.title = QStringLiteral("Flight Qualification Plan");
            plan.testCaseIds = {tc.id};
            QVERIFY(seed.saveTestPlan(QString(), plan));

            // FMEA (2 worksheets / 2 components)
            FmeaAnalysis fa1;
            fa1.id = QStringLiteral("ORB-FMEA-001");
            fa1.title = QStringLiteral("Power Distribution DFMEA");
            fa1.fmeaType = QStringLiteral("DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QString(), fa1));

            FmeaItem fm1;
            fm1.id = QStringLiteral("ORB-FM-001");
            fm1.analysisId = fa1.id;
            fm1.itemComponent = QStringLiteral("Buck Converter");
            fm1.failureMode = QStringLiteral("MOSFET Short Circuit");
            fm1.severity = 9;
            fm1.occurrence = 5;
            fm1.detection = 5;
            QVERIFY(seed.saveFmeaItem(QString(), fm1));

            FmeaItem fm2;
            fm2.id = QStringLiteral("ORB-FM-002");
            fm2.analysisId = fa1.id;
            fm2.itemComponent = QStringLiteral("Telemetry UART");
            fm2.failureMode = QStringLiteral("Baud Drift");
            fm2.severity = 3;
            fm2.occurrence = 2;
            fm2.detection = 2;
            QVERIFY(seed.saveFmeaItem(QString(), fm2));

            // Wiki pages
            WikiPage wp1;
            wp1.relativePath = QStringLiteral("index.md");
            wp1.title = QStringLiteral("Mission Home");
            wp1.content = QStringLiteral("# Mission Home\n\n## Avionics Overview\n\nLinked [[ORB-REQ-002]].\n");
            QVERIFY(seed.saveWikiPage(QString(), wp1));

            WikiPage wp2;
            wp2.relativePath = QStringLiteral("thermal.md");
            wp2.title = QStringLiteral("Thermal Design");
            wp2.content = QStringLiteral("# Thermal Design\n\n## Radiator Sizing\n");
            QVERIFY(seed.saveWikiPage(QString(), wp2));

            // Baseline
            Baseline bl = LifecycleService::createBaselineSnapshot(
                QStringLiteral("ORB-BL-001"),
                QStringLiteral("PDR Snapshot"),
                QStringLiteral("Preliminary Design Review Baseline"),
                QStringLiteral("Engineer"),
                QString(),
                ms.id,
                seed.index(),
                QString(),
                true);
            QVERIFY(seed.saveBaseline(QString(), bl));
        }

        MainWindow win;
        win.resize(1360, 860);
        win.show();
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* outlineDock = win.findChild<OutlineDock*>(QStringLiteral("OutlineDock"));
        QVERIFY(outlineDock != nullptr);
        auto* outlineTree = outlineDock->findChild<QTreeWidget*>(QStringLiteral("OutlineTree"));
        auto* filterEdit = outlineDock->findChild<QLineEdit*>(QStringLiteral("OutlineFilterEdit"));
        auto* expandBtn = outlineDock->findChild<QToolButton*>(QStringLiteral("OutlineExpandAllBtn"));
        auto* collapseBtn = outlineDock->findChild<QToolButton*>(QStringLiteral("OutlineCollapseAllBtn"));
        QVERIFY(outlineTree && filterEdit && expandBtn && collapseBtn);

        auto* centerStack = win.findChild<QStackedWidget*>(QStringLiteral("WorkspaceCenterStack"));
        auto* homeView = win.findChild<ProjectHomeView*>();
        auto* tasksView = win.findChild<TasksView*>();
        auto* scheduleView = win.findChild<ScheduleView*>();
        auto* fmeaView = win.findChild<FmeaView*>();
        auto* traceView = win.findChild<TraceabilityView*>();
        QVERIFY(centerStack && homeView && tasksView && scheduleView && fmeaView && traceView);

        auto switchMod = [&](const QString& actionObjName) {
            auto* act = win.findChild<QAction*>(actionObjName);
            QVERIFY2(act != nullptr, qPrintable(QStringLiteral("Missing action %1").arg(actionObjName)));
            act->trigger();
            QApplication::processEvents();
        };

        auto collectAllTexts = [&]() -> QStringList {
            QStringList texts;
            for (QTreeWidgetItemIterator it(outlineTree); *it; ++it) {
                texts << (*it)->text(0);
            }
            return texts;
        };

        auto findOutlineItemContaining = [&](const QString& substr) -> QTreeWidgetItem* {
            for (QTreeWidgetItemIterator it(outlineTree); *it; ++it) {
                if ((*it)->text(0).contains(substr, Qt::CaseInsensitive)) {
                    return *it;
                }
            }
            return nullptr;
        };

        auto countVisibleOutlineItems = [&]() -> int {
            int count = 0;
            for (QTreeWidgetItemIterator it(outlineTree); *it; ++it) {
                if (!(*it)->isHidden()) ++count;
            }
            return count;
        };

        // 1. Verify all 14 modules produce non-empty structured outlines with ZERO placeholders
        const QStringList allModules = {
            QStringLiteral("ActionModule_ProjectHome"),
            QStringLiteral("ActionModule_Tasks"),
            QStringLiteral("ActionModule_Kanban"),
            QStringLiteral("ActionModule_Gantt"),
            QStringLiteral("ActionModule_Calendar"),
            QStringLiteral("ActionModule_Milestones"),
            QStringLiteral("ActionModule_Sprints"),
            QStringLiteral("ActionModule_Lifecycle"),
            QStringLiteral("ActionModule_Baselines"),
            QStringLiteral("ActionModule_Fmea"),
            QStringLiteral("ActionModule_Traceability"),
            QStringLiteral("ActionModule_Wiki"),
            QStringLiteral("ActionModule_Requirements"),
            QStringLiteral("ActionModule_Tests")
        };

        for (const QString& modAct : allModules) {
            switchMod(modAct);
            QVERIFY2(outlineTree->topLevelItemCount() >= 1,
                     qPrintable(QStringLiteral("Empty outline for %1").arg(modAct)));
            const QStringList texts = collectAllTexts();
            for (const QString& t : texts) {
                QVERIFY2(!t.contains(QStringLiteral("No structural outline"), Qt::CaseInsensitive),
                         qPrintable(QStringLiteral("Placeholder outline found in %1: %2").arg(modAct, t)));
            }
        }

        // 2. Verify live OutlineFilterEdit filtering & clean restore on clear
        switchMod(QStringLiteral("ActionModule_Fmea"));
        const int totalFmeaOutline = countVisibleOutlineItems();
        QVERIFY(totalFmeaOutline >= 4);
        filterEdit->setText(QStringLiteral("Buck Converter"));
        QApplication::processEvents();
        const int filteredFmeaOutline = countVisibleOutlineItems();
        QVERIFY(filteredFmeaOutline > 0 && filteredFmeaOutline < totalFmeaOutline);
        auto* buckItem = findOutlineItemContaining(QStringLiteral("Buck Converter"));
        QVERIFY(buckItem && !buckItem->isHidden());
        auto* uartItem = findOutlineItemContaining(QStringLiteral("Telemetry UART"));
        QVERIFY(uartItem && uartItem->isHidden());
        filterEdit->clear();
        QApplication::processEvents();
        QCOMPARE(countVisibleOutlineItems(), totalFmeaOutline);

        // 3. Clicking an FMEA worksheet / component filters FmeaView in-place (stays in FMEA)
        QTreeWidget* fmeaTree = findFmeaModesTree(fmeaView);
        QVERIFY(fmeaTree != nullptr);
        auto* fmeaCompItem = findOutlineItemContaining(QStringLiteral("Buck Converter"));
        QVERIFY(fmeaCompItem != nullptr);
        emit outlineTree->itemClicked(fmeaCompItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(fmeaView));
        QVERIFY(win.activeEditorArtifactId().isEmpty());
        bool sawFm1 = false;
        bool sawFm2 = false;
        for (QTreeWidgetItemIterator it(fmeaTree); *it; ++it) {
            if ((*it)->text(0) == QStringLiteral("ORB-FM-001")) sawFm1 = true;
            if ((*it)->text(0) == QStringLiteral("ORB-FM-002")) sawFm2 = true;
        }
        QVERIFY(sawFm1);
        QVERIFY(!sawFm2);

        // 4. Clicking Sprint & Epic in Tasks & Kanban Outline filters TasksView in-place
        switchMod(QStringLiteral("ActionModule_Tasks"));
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(tasksView));
        QCOMPARE(tasksView->currentPageIndex(), 0);
        auto* sprint1Item = findOutlineItemContaining(QStringLiteral("Sprint 1"));
        QVERIFY(sprint1Item != nullptr);
        emit outlineTree->itemClicked(sprint1Item, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(tasksView));
        QCOMPARE(tasksView->currentPageIndex(), 0);
        QVERIFY(win.activeEditorArtifactId().isEmpty());

        auto* epicItem = findOutlineItemContaining(QStringLiteral("Avionics Core"));
        QVERIFY(epicItem != nullptr);
        emit outlineTree->itemClicked(epicItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(tasksView));
        QCOMPARE(tasksView->currentPageIndex(), 0);
        QVERIFY(win.activeEditorArtifactId().isEmpty());

        switchMod(QStringLiteral("ActionModule_Kanban"));
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(tasksView));
        QCOMPARE(tasksView->currentPageIndex(), 1);
        auto* kanbanSprintItem = findOutlineItemContaining(QStringLiteral("Sprint 1"));
        QVERIFY(kanbanSprintItem != nullptr);
        emit outlineTree->itemClicked(kanbanSprintItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(tasksView));
        QCOMPARE(tasksView->currentPageIndex(), 1);
        QVERIFY(win.activeEditorArtifactId().isEmpty());

        // 5. Clicking Milestone / Sprint in Gantt stays in Gantt
        switchMod(QStringLiteral("ActionModule_Gantt"));
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(scheduleView));
        QCOMPARE(scheduleView->currentPageIndex(), 0);
        auto* ganttMsItem = findOutlineItemContaining(QStringLiteral("PDR Gate"));
        QVERIFY(ganttMsItem != nullptr);
        emit outlineTree->itemClicked(ganttMsItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(scheduleView));
        QCOMPARE(scheduleView->currentPageIndex(), 0);
        QVERIFY(win.activeEditorArtifactId().isEmpty());

        auto* ganttSpItem = findOutlineItemContaining(QStringLiteral("Sprint 1"));
        QVERIFY(ganttSpItem != nullptr);
        emit outlineTree->itemClicked(ganttSpItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(scheduleView));
        QCOMPARE(scheduleView->currentPageIndex(), 0);

        // 6. Clicking a date / milestone in Calendar stays in Calendar
        switchMod(QStringLiteral("ActionModule_Calendar"));
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(scheduleView));
        QCOMPARE(scheduleView->currentPageIndex(), 1);
        auto* calMsItem = findOutlineItemContaining(QStringLiteral("PDR Gate"));
        QVERIFY(calMsItem != nullptr);
        emit outlineTree->itemClicked(calMsItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(scheduleView));
        QCOMPARE(scheduleView->currentPageIndex(), 1);
        QVERIFY(win.activeEditorArtifactId().isEmpty());

        // 7. Clicking a node in Traceability focuses it without leaving Traceability, and Entire Graph resets focus
        switchMod(QStringLiteral("ActionModule_Traceability"));
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(traceView));
        QSignalSpy focusSpy(traceView, &TraceabilityView::focusSelectionChanged);
        auto* traceNodeItem = findOutlineItemContaining(QStringLiteral("ORB-REQ-002"));
        QVERIFY(traceNodeItem != nullptr);
        emit outlineTree->itemClicked(traceNodeItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(traceView));
        QVERIFY(win.activeEditorArtifactId().isEmpty());
        QVERIFY(focusSpy.count() >= 1);
        QCOMPARE(focusSpy.last().at(0).toString(), QStringLiteral("ORB-REQ-002"));

        auto* traceResetItem = findOutlineItemContaining(QStringLiteral("Entire Graph"));
        QVERIFY(traceResetItem != nullptr);
        emit outlineTree->itemClicked(traceResetItem, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(traceView));
        QCOMPARE(focusSpy.last().at(0).toString(), QString());

        // 8. Clicking a Dashboard Tab in ProjectHome switches tabs in ProjectHomeView
        switchMod(QStringLiteral("ActionModule_ProjectHome"));
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(homeView));
        QVERIFY(homeView->tabCount() >= 2);
        const QString secondTabTitle = homeView->dashboardConfig().tabs.at(1).title;
        QVERIFY(!secondTabTitle.isEmpty());
        auto* tab2Item = findOutlineItemContaining(secondTabTitle);
        QVERIFY(tab2Item != nullptr);
        emit outlineTree->itemClicked(tab2Item, 0);
        QApplication::processEvents();
        QCOMPARE(centerStack->currentWidget(), static_cast<QWidget*>(homeView));
        QCOMPARE(homeView->activeTabIndex(), 1);

        const QString firstTabTitle = homeView->dashboardConfig().tabs.at(0).title;
        auto* tab1Item = findOutlineItemContaining(firstTabTitle);
        QVERIFY(tab1Item != nullptr);
        emit outlineTree->itemClicked(tab1Item, 0);
        QApplication::processEvents();
        QCOMPARE(homeView->activeTabIndex(), 0);

        AppSettings::resetToDefaults();
    }

    void testKanbanBoardIbmElmWorkflow() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString yesterday = QDate::currentDate().addDays(-2).toString(Qt::ISODate);
        const QString nextWeek = QDate::currentDate().addDays(7).toString(Qt::ISODate);

        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("IBM ELM Kanban"), QStringLiteral("KB"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            Sprint sp1;
            sp1.id = QStringLiteral("KB-SP-01");
            sp1.name = QStringLiteral("Sprint 1");
            sp1.status = QStringLiteral("Active");
            sp1.startDate = QDate::currentDate().addDays(-5).toString(Qt::ISODate);
            sp1.endDate = QDate::currentDate().addDays(9).toString(Qt::ISODate);
            QVERIFY(seed.saveSprint(QString(), sp1));

            Sprint sp2;
            sp2.id = QStringLiteral("KB-SP-02");
            sp2.name = QStringLiteral("Sprint 2");
            sp2.status = QStringLiteral("Planned");
            sp2.startDate = QDate::currentDate().addDays(10).toString(Qt::ISODate);
            sp2.endDate = QDate::currentDate().addDays(24).toString(Qt::ISODate);
            QVERIFY(seed.saveSprint(QString(), sp2));

            WorkItem epic;
            epic.id = QStringLiteral("KB-EPIC-001");
            epic.workItemType = QStringLiteral("Epic");
            epic.summary = QStringLiteral("Powertrain Firmware");
            epic.status = QStringLiteral("InProgress");
            epic.priority = QStringLiteral("P1-Critical");
            epic.owner = QStringLiteral("Alice");
            epic.sprint = QStringLiteral("Sprint 1");
            epic.storyPoints = 8;
            epic.estimatedHours = 12.0;
            epic.percentComplete = 40;
            epic.dueDate = nextWeek;
            epic.tags = {QStringLiteral("safety"), QStringLiteral("hv")};
            QVERIFY(seed.saveWorkItem(QString(), epic));

            WorkItem story;
            story.id = QStringLiteral("KB-STORY-001");
            story.workItemType = QStringLiteral("Story");
            story.parentId = epic.id;
            story.summary = QStringLiteral("Implement CAN Telemetry Stream");
            story.status = QStringLiteral("InProgress");
            story.priority = QStringLiteral("P2-High");
            story.owner = QStringLiteral("Bob");
            story.sprint = QStringLiteral("Sprint 1");
            story.storyPoints = 5;
            story.estimatedHours = 8.5;
            story.spentHours = 4.0;
            story.dueDate = yesterday; // Overdue!
            story.tags = {QStringLiteral("can"), QStringLiteral("telemetry"), QStringLiteral("v1")};
            QVERIFY(seed.saveWorkItem(QString(), story));

            WorkItem defect;
            defect.id = QStringLiteral("KB-DEF-001");
            defect.workItemType = QStringLiteral("Defect");
            defect.parentId = epic.id;
            defect.summary = QStringLiteral("Watchdog Reset Under Thermal Load");
            defect.status = QStringLiteral("Blocked");
            defect.priority = QStringLiteral("P1-Critical");
            defect.owner = QStringLiteral("Alice");
            defect.sprint = QStringLiteral("Sprint 2");
            defect.storyPoints = 3;
            defect.estimatedHours = 6.0;
            defect.dueDate = yesterday; // Overdue + Blocked!
            QVERIFY(seed.saveWorkItem(QString(), defect));

            WorkItem doneTask;
            doneTask.id = QStringLiteral("KB-TASK-001");
            doneTask.workItemType = QStringLiteral("Task");
            doneTask.summary = QStringLiteral("Baseline Pinout Checklist");
            doneTask.status = QStringLiteral("Closed");
            doneTask.priority = QStringLiteral("P3-Medium");
            doneTask.owner = QString(); // Unassigned
            doneTask.sprint = QString(); // Backlog
            doneTask.storyPoints = 2;
            doneTask.estimatedHours = 4.0;
            doneTask.percentComplete = 100;
            doneTask.dueDate = yesterday; // Closed -> NOT overdue!
            QVERIFY(seed.saveWorkItem(QString(), doneTask));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* actKanban = win.findChild<QAction*>(QStringLiteral("ActionModule_Kanban"));
        QVERIFY(actKanban != nullptr);
        actKanban->trigger();
        QApplication::processEvents();

        auto* tasksView = win.findChild<TasksView*>();
        QVERIFY(tasksView != nullptr);
        QCOMPARE(tasksView->currentPageIndex(), 1);

        // 1. Verify KanbanBoardWidget, KanbanControlsBar, and ModuleToolbarColumnsBtn visible & enabled
        auto* kanban = tasksView->findChild<KanbanBoardWidget*>();
        QVERIFY(kanban != nullptr);
        QVERIFY(kanban->isVisible());

        auto* controlsBar = kanban->findChild<QWidget*>(QStringLiteral("KanbanControlsBar"));
        QVERIFY(controlsBar != nullptr);
        QVERIFY(controlsBar->isVisible());

        auto* colsBtn = tasksView->findChild<QPushButton*>(QStringLiteral("ModuleToolbarColumnsBtn"));
        QVERIFY(colsBtn != nullptr);
        QVERIFY(colsBtn->isVisible());
        QVERIFY(colsBtn->isEnabled());

        auto* flatCheck = tasksView->findChild<QCheckBox*>(QStringLiteral("ModuleToolbarFlatListCheck"));
        QVERIFY(flatCheck != nullptr);
        QVERIFY(flatCheck->isHidden());

        // 6. Verify KPI summary accuracy (4 items, 18 points, 30.5h est, 1 blocked, 2 overdue)
        const QString kpi = kanban->kpiSummaryText();
        QVERIFY2(kpi.contains(QStringLiteral("Items: 4")), qPrintable(kpi));
        QVERIFY2(kpi.contains(QStringLiteral("Points: 18")), qPrintable(kpi));
        QVERIFY2(kpi.contains(QStringLiteral("Est: 30.5h")), qPrintable(kpi));
        QVERIFY2(kpi.contains(QStringLiteral("Blocked: 1")), qPrintable(kpi));
        QVERIFY2(kpi.contains(QStringLiteral("Overdue: 2")), qPrintable(kpi));

        // 2. Verify Swimlane modes via KanbanSwimlaneCombo
        auto* laneCombo = kanban->findChild<QComboBox*>(QStringLiteral("KanbanSwimlaneCombo"));
        auto* expandBtn = kanban->findChild<QPushButton*>(QStringLiteral("KanbanExpandLanesBtn"));
        auto* collapseBtn = kanban->findChild<QPushButton*>(QStringLiteral("KanbanCollapseLanesBtn"));
        QVERIFY(laneCombo && expandBtn && collapseBtn);
        QVERIFY(expandBtn->isHidden());
        QVERIFY(collapseBtn->isHidden());

        auto selectSwimlane = [&](KanbanBoardWidget::SwimlaneMode mode, int expectedLanes) {
            const int idx = laneCombo->findData(static_cast<int>(mode));
            QVERIFY(idx >= 0);
            laneCombo->setCurrentIndex(idx);
            QApplication::processEvents();
            QCOMPARE(kanban->swimlaneMode(), mode);
            QCOMPARE(kanban->visibleSwimlaneCount(), expectedLanes);
            QVERIFY(!kanban->grab().isNull());
        };

        selectSwimlane(KanbanBoardWidget::SwimlaneMode::ByParentEpic, 2); // KB-EPIC-001 + Unassigned / No Parent
        QVERIFY(expandBtn->isVisible() && collapseBtn->isVisible());
        collapseBtn->click();
        QApplication::processEvents();
        expandBtn->click();
        QApplication::processEvents();

        selectSwimlane(KanbanBoardWidget::SwimlaneMode::ByOwner, 3);      // Alice, Bob, Unassigned
        selectSwimlane(KanbanBoardWidget::SwimlaneMode::ByPriority, 3);   // P1-Critical, P2-High, P3-Medium
        selectSwimlane(KanbanBoardWidget::SwimlaneMode::BySprint, 3);     // Sprint 1, Sprint 2, Backlog
        selectSwimlane(KanbanBoardWidget::SwimlaneMode::ByType, 4);       // Epic, Story, Task, Defect
        selectSwimlane(KanbanBoardWidget::SwimlaneMode::None, 0);
        QVERIFY(expandBtn->isHidden() && collapseBtn->isHidden());

        // 3. Verify Card Density modes via KanbanDensityCombo
        auto* densityCombo = kanban->findChild<QComboBox*>(QStringLiteral("KanbanDensityCombo"));
        QVERIFY(densityCombo != nullptr);
        for (const auto d : {KanbanBoardWidget::CardDensity::Compact,
                             KanbanBoardWidget::CardDensity::Detailed,
                             KanbanBoardWidget::CardDensity::Standard}) {
            const int idx = densityCombo->findData(static_cast<int>(d));
            QVERIFY(idx >= 0);
            densityCombo->setCurrentIndex(idx);
            QApplication::processEvents();
            QCOMPARE(kanban->cardDensity(), d);
            QVERIFY(!kanban->grab().isNull());
        }

        // 4. Verify WIP limit breach detection & column collapse/expand
        QVERIFY(!kanban->isColumnOverWip(QStringLiteral("InProgress")));
        kanban->setWipLimit(QStringLiteral("InProgress"), 1); // 2 items currently InProgress
        QApplication::processEvents();
        QCOMPARE(kanban->wipLimit(QStringLiteral("InProgress")), 1);
        QVERIFY(kanban->isColumnOverWip(QStringLiteral("InProgress")));
        QVERIFY(!kanban->grab().isNull());

        QVERIFY(!kanban->isColumnCollapsed(QStringLiteral("Blocked")));
        kanban->setColumnCollapsed(QStringLiteral("Blocked"), true);
        QApplication::processEvents();
        QVERIFY(kanban->isColumnCollapsed(QStringLiteral("Blocked")));
        QVERIFY(!kanban->grab().isNull());
        kanban->setColumnCollapsed(QStringLiteral("Blocked"), false);
        QApplication::processEvents();
        QVERIFY(!kanban->isColumnCollapsed(QStringLiteral("Blocked")));

        // 5. Verify cardMoved persists BOTH new status AND swimlane attribute on disk!
        emit kanban->cardMoved(QStringLiteral("KB-STORY-001"),
                               QStringLiteral("InReview"),
                               KanbanBoardWidget::SwimlaneMode::ByOwner,
                               QStringLiteral("Alice"));
        QApplication::processEvents();

        // Reload fresh from disk via a clean WorkspaceService to guarantee persistence
        {
            WorkspaceService verifyWs;
            QVERIFY(verifyWs.openWorkspace(tmp.path()));
            const auto moved = verifyWs.findWorkItemById(QStringLiteral("KB-STORY-001"));
            QVERIFY(moved.has_value());
            QCOMPARE(moved->status, QStringLiteral("InReview"));
            QCOMPARE(moved->owner, QStringLiteral("Alice"));
        }

        // After moving KB-STORY-001 out of InProgress, only 1 item remains -> no longer over WIP limit 1!
        QVERIFY(!kanban->isColumnOverWip(QStringLiteral("InProgress")));

        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
    }

    void classicWin95DeepHierarchyAndExpandBars() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(
                QStringLiteral("Deep Hierarchy"), QStringLiteral("DH"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            // 4-level Requirements headings: H1 -> H2 -> H3 -> H4 -> Req
            Requirement h1;
            h1.id = QStringLiteral("DH-REQ-001");
            h1.itemKind = QStringLiteral("Heading");
            h1.title = QStringLiteral("Power Subsystem");
            QVERIFY(seed.saveRequirement(QString(), h1));

            Requirement h2;
            h2.id = QStringLiteral("DH-REQ-002");
            h2.itemKind = QStringLiteral("Heading");
            h2.parentReqId = h1.id;
            h2.title = QStringLiteral("DC-DC Stage");
            QVERIFY(seed.saveRequirement(QString(), h2));

            Requirement h3;
            h3.id = QStringLiteral("DH-REQ-003");
            h3.itemKind = QStringLiteral("Heading");
            h3.parentReqId = h2.id;
            h3.title = QStringLiteral("Buck Converter");
            QVERIFY(seed.saveRequirement(QString(), h3));

            Requirement h4;
            h4.id = QStringLiteral("DH-REQ-004");
            h4.itemKind = QStringLiteral("Heading");
            h4.parentReqId = h3.id;
            h4.title = QStringLiteral("Thermal Limits");
            QVERIFY(seed.saveRequirement(QString(), h4));

            Requirement rLeaf;
            rLeaf.id = QStringLiteral("DH-REQ-005");
            rLeaf.parentReqId = h4.id;
            rLeaf.title = QStringLiteral("Junction Temp");
            rLeaf.statement = QStringLiteral("MOSFET junction temp SHALL stay below 125 C.");
            QVERIFY(seed.saveRequirement(QString(), rLeaf));

            // 4-level WorkItem hierarchy: Epic -> Feature -> Story -> Subtask
            Milestone ms;
            ms.id = QStringLiteral("DH-MS-001");
            ms.title = QStringLiteral("EVT Gate");
            ms.status = QStringLiteral("Active");
            ms.targetDate = QDate::currentDate().addDays(14).toString(Qt::ISODate);
            QVERIFY(seed.saveMilestone(QString(), ms));

            Sprint sp;
            sp.id = QStringLiteral("DH-SPR-001");
            sp.name = QStringLiteral("Sprint 1");
            sp.status = QStringLiteral("Active");
            sp.startDate = QDate::currentDate().addDays(-3).toString(Qt::ISODate);
            sp.endDate = QDate::currentDate().addDays(11).toString(Qt::ISODate);
            QVERIFY(seed.saveSprint(QString(), sp));

            WorkItem epic;
            epic.id = QStringLiteral("DH-EPIC-001");
            epic.workItemType = QStringLiteral("Epic");
            epic.summary = QStringLiteral("Platform Bringup");
            epic.sprint = sp.name;
            epic.milestoneId = ms.id;
            QVERIFY(seed.saveWorkItem(QString(), epic));

            WorkItem feat;
            feat.id = QStringLiteral("DH-FEAT-001");
            feat.workItemType = QStringLiteral("Feature");
            feat.parentId = epic.id;
            feat.summary = QStringLiteral("Board Power");
            feat.sprint = sp.name;
            QVERIFY(seed.saveWorkItem(QString(), feat));

            WorkItem story;
            story.id = QStringLiteral("DH-STORY-001");
            story.workItemType = QStringLiteral("Story");
            story.parentId = feat.id;
            story.summary = QStringLiteral("Regulator Layout");
            story.sprint = sp.name;
            QVERIFY(seed.saveWorkItem(QString(), story));

            WorkItem sub;
            sub.id = QStringLiteral("DH-TASK-001");
            sub.workItemType = QStringLiteral("Task");
            sub.parentId = story.id;
            sub.summary = QStringLiteral("Place input caps");
            sub.status = QStringLiteral("Done");
            sub.sprint = sp.name;
            QVERIFY(seed.saveWorkItem(QString(), sub));

            // 3-level nested TestSuites -> TestCase
            TestSuite ts1;
            ts1.id = QStringLiteral("DH-TSUITE-001");
            ts1.title = QStringLiteral("Hardware Verification");
            QVERIFY(seed.saveTestSuite(QString(), ts1));

            TestSuite ts2;
            ts2.id = QStringLiteral("DH-TSUITE-002");
            ts2.parentSuiteId = ts1.id;
            ts2.title = QStringLiteral("Power Bench");
            QVERIFY(seed.saveTestSuite(QString(), ts2));

            TestSuite ts3;
            ts3.id = QStringLiteral("DH-TSUITE-003");
            ts3.parentSuiteId = ts2.id;
            ts3.title = QStringLiteral("Thermal Soak");
            QVERIFY(seed.saveTestSuite(QString(), ts3));

            TestCase tc;
            tc.id = QStringLiteral("DH-TC-001");
            tc.suiteId = ts3.id;
            tc.title = QStringLiteral("Measure MOSFET Temp");
            QVERIFY(seed.saveTestCase(QString(), tc));
        }

        MainWindow win;
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* reqView = win.findChild<RequirementsView*>();
        auto* tasksView = win.findChild<TasksView*>();
        auto* testsView = win.findChild<TestsView*>();
        auto* schedView = win.findChild<ScheduleView*>();
        QVERIFY(reqView && tasksView && testsView && schedView);
        reqView->setProject(QString());
        tasksView->setProject(QString());
        testsView->setProject(QString());
        schedView->setProject(QString());
        QApplication::processEvents();

        // 1. RequirementsView: 4-level headings + classic band shading + expand bar
        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        auto* reqExpandBar = reqView->findChild<QWidget*>(QStringLiteral("RequirementsExpandLevelBar"));
        QVERIFY(doorsGrid && reqExpandBar);
        QCOMPARE(doorsGrid->indentation(), 16);
        auto* rH1 = doorsGrid->topLevelItem(0);
        QVERIFY(rH1 && rH1->childCount() == 1);
        auto* rH2 = rH1->child(0);
        QVERIFY(rH2 && rH2->childCount() == 1);
        auto* rH3 = rH2->child(0);
        QVERIFY(rH3 && rH3->childCount() == 1);
        auto* rH4 = rH3->child(0);
        QVERIFY(rH4);
        QCOMPARE(rH1->data(0, kHierarchyLevelRole).toInt(), 0);
        QCOMPARE(rH2->data(0, kHierarchyLevelRole).toInt(), 1);
        QCOMPARE(rH3->data(0, kHierarchyLevelRole).toInt(), 2);
        QCOMPARE(rH4->data(0, kHierarchyLevelRole).toInt(), 3);
        QCOMPARE(rH1->background(0).color(), hierarchyBandColor(doorsGrid->palette(), 0));
        QCOMPARE(rH2->background(0).color(), hierarchyBandColor(doorsGrid->palette(), 1));
        QCOMPARE(rH3->background(0).color(), hierarchyBandColor(doorsGrid->palette(), 2));
        QCOMPARE(rH4->background(0).color(), hierarchyBandColor(doorsGrid->palette(), 3));

        // Exercise Requirements L1/L2/All native QToolButtons
        const auto reqBtns = reqExpandBar->findChildren<QToolButton*>();
        QCOMPARE(reqBtns.size(), 4); // L1, L2, L3, All
        reqBtns[0]->click(); // L1
        QVERIFY(!rH1->isExpanded());
        reqBtns[1]->click(); // L2
        QVERIFY(rH1->isExpanded());
        QVERIFY(!rH2->isExpanded());
        reqBtns[3]->click(); // All
        QVERIFY(rH1->isExpanded() && rH2->isExpanded() && rH3->isExpanded() && rH4->isExpanded());

        // 2. TasksView: true depth 0, 1, 2 on parents + breadcrumb tooltips + expand bar
        auto* taskTree = tasksView->findChild<QTreeWidget*>();
        auto* tasksExpandBar = tasksView->findChild<QWidget*>(QStringLiteral("TasksExpandLevelBar"));
        QVERIFY(taskTree && tasksExpandBar);
        QCOMPARE(taskTree->indentation(), 16);
        auto* tEpic = taskTree->topLevelItem(0);
        QVERIFY(tEpic && tEpic->childCount() == 1);
        auto* tFeat = tEpic->child(0);
        QVERIFY(tFeat && tFeat->childCount() == 1);
        auto* tStory = tFeat->child(0);
        QVERIFY(tStory && tStory->childCount() == 1);
        auto* tSub = tStory->child(0);
        QVERIFY(tSub);
        QCOMPARE(tEpic->data(0, kHierarchyLevelRole).toInt(), 0);
        QCOMPARE(tFeat->data(0, kHierarchyLevelRole).toInt(), 1);
        QCOMPARE(tStory->data(0, kHierarchyLevelRole).toInt(), 2);
        QVERIFY(!tSub->data(0, kHierarchyLevelRole).isValid());
        QVERIFY(tStory->toolTip(1).contains(QStringLiteral("Path:")));
        QVERIFY(tStory->toolTip(1).contains(QStringLiteral("Platform Bringup")));
        QVERIFY(tStory->toolTip(1).contains(QStringLiteral("Board Power")));
        QCOMPARE(tasksExpandBar->findChildren<QToolButton*>().size(), 4);

        // 3. TestsView: TestsSpecTree lists TestCases directly (no Suite rows in table),
        // while OutlineDock holds nested Test Suites (s1 -> s2 -> s3) and clicking a Suite filters TestsSpecTree cleanly!
        auto* specTree = testsView->findChild<QTreeWidget*>(QStringLiteral("TestsSpecTree"));
        auto* testsExpandBar = testsView->findChild<QWidget*>(QStringLiteral("TestsExpandLevelBar"));
        QVERIFY(specTree && testsExpandBar);
        QCOMPARE(specTree->indentation(), 16);
        QVERIFY(!specTree->rootIsDecorated());
        QCOMPARE(specTree->topLevelItemCount(), 1);
        QCOMPARE(specTree->topLevelItem(0)->text(0), QStringLiteral("DH-TC-001"));
        QCOMPARE(specTree->topLevelItem(0)->childCount(), 0);
        QVERIFY(!testsExpandBar->isEnabled());

        auto* actTests = win.findChild<QAction*>(QStringLiteral("ActionModule_Tests"));
        auto* outlineDock = win.findChild<OutlineDock*>(QStringLiteral("OutlineDock"));
        QVERIFY(actTests && outlineDock);
        actTests->trigger();
        QApplication::processEvents();
        auto* outlineTree = outlineDock->findChild<QTreeWidget*>(QStringLiteral("OutlineTree"));
        QVERIFY(outlineTree != nullptr);
        QCOMPARE(outlineTree->topLevelItemCount(), 3);
        QVERIFY2(outlineTree->topLevelItem(0)->text(0).contains(QStringLiteral("All Test Suites (1)")),
                 qPrintable(outlineTree->topLevelItem(0)->text(0)));
        QTreeWidgetItem* suitesGroup = outlineTree->topLevelItem(2);
        QVERIFY(suitesGroup != nullptr && suitesGroup->childCount() == 1);
        auto* s1 = suitesGroup->child(0);
        QVERIFY(s1 && s1->text(0).contains(QStringLiteral("Hardware Verification")) && s1->childCount() == 1);
        auto* s2 = s1->child(0);
        QVERIFY(s2 && s2->text(0).contains(QStringLiteral("Power Bench")) && s2->childCount() == 1);
        auto* s3 = s2->child(0);
        QVERIFY(s3 && s3->text(0).contains(QStringLiteral("Thermal Soak")));
        emit outlineTree->itemClicked(s3, 0);
        QApplication::processEvents();
        QCOMPARE(specTree->topLevelItemCount(), 1);
        QCOMPARE(specTree->topLevelItem(0)->text(0), QStringLiteral("DH-TC-001"));

        // 4. ScheduleView: Gantt fixed row height + hierarchy roles + Milestones hierarchy + expand bars
        auto* ganttExpandBar = schedView->findChild<QWidget*>(QStringLiteral("ScheduleGanttExpandLevelBar"));
        auto* msExpandBar = schedView->findChild<QWidget*>(QStringLiteral("ScheduleMilestonesExpandLevelBar"));
        auto* msTree = schedView->findChild<QTreeWidget*>(QStringLiteral("ScheduleMilestonesTree"));
        QVERIFY(ganttExpandBar && msExpandBar && msTree);
        QCOMPARE(ganttExpandBar->findChildren<QToolButton*>().size(), 4); // L1, L2, L3, All
        QCOMPARE(msExpandBar->findChildren<QToolButton*>().size(), 2);    // L1, All
        QVERIFY(msTree->topLevelItemCount() >= 1);
        QCOMPARE(msTree->topLevelItem(0)->data(0, kHierarchyLevelRole).toInt(), 0);

        // Verify every row in Gantt tree keeps exact AppSettings::tableRowHeight() for 1:1 canvas sync
        QTreeWidget* ganttTree = nullptr;
        for (auto* t : schedView->findChildren<QTreeWidget*>()) {
            if (t != msTree) {
                ganttTree = t;
                break;
            }
        }
        QVERIFY(ganttTree != nullptr);
        QVERIFY(ganttTree->topLevelItemCount() >= 1);
        const int expectedRowH = AppSettings::tableRowHeight();
        auto verifyGanttHeights = [&](const auto& self, QTreeWidgetItem* item) -> void {
            if (!item) return;
            QCOMPARE(item->sizeHint(0).height(), expectedRowH);
            for (int i = 0; i < item->childCount(); ++i) {
                self(self, item->child(i));
            }
        };
        for (int i = 0; i < ganttTree->topLevelItemCount(); ++i) {
            verifyGanttHeights(verifyGanttHeights, ganttTree->topLevelItem(i));
        }

        // Verify dark-mode palette safety of hierarchyBandColor
        QPalette darkPal;
        darkPal.setColor(QPalette::Base, QColor(30, 30, 30));
        darkPal.setColor(QPalette::Window, QColor(45, 45, 45));
        darkPal.setColor(QPalette::Highlight, QColor(42, 100, 170));
        const QColor d0 = hierarchyBandColor(darkPal, 0);
        const QColor d1 = hierarchyBandColor(darkPal, 1);
        const QColor d4 = hierarchyBandColor(darkPal, 4);
        QVERIFY(d0.isValid() && d1.isValid() && d4.isValid());
        QVERIFY(d0.lightness() > d1.lightness());
        QVERIFY(d1.lightness() > d4.lightness());
        QVERIFY(d4.lightness() >= darkPal.color(QPalette::Base).lightness());

        // Verify "none" style returns invalid color
        AppSettings::setHierarchyBandStyle(QStringLiteral("none"));
        QVERIFY(!hierarchyBandColor(darkPal, 0).isValid());

        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
    }

    void testOverdueHighlightSetting() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        // 1. SettingsDialog has SettingsHighlightOverdueCheck checked by default
        QVERIFY(AppSettings::highlightOverdueItems());
        QVERIFY(AppSettings::highlightAutoTagText());
        {
            SettingsDialog dlg;
            auto* check = dlg.findChild<QCheckBox*>(QStringLiteral("SettingsHighlightOverdueCheck"));
            QVERIFY(check != nullptr);
            QVERIFY(check->isChecked());
        }

        // 2. Verify distinct colors for overdue (Crimson), blocked (Burgundy), and suspect_link (Plum)
        {
            const QPalette pal = QApplication::palette();
            TagBadge bOverdue;
            bOverdue.id = QStringLiteral("overdue");
            bOverdue.isAuto = true;
            bOverdue.category = QStringLiteral("danger");

            TagBadge bBlocked;
            bBlocked.id = QStringLiteral("blocked");
            bBlocked.isAuto = true;
            bBlocked.category = QStringLiteral("blocked");

            TagBadge bSuspect;
            bSuspect.id = QStringLiteral("suspect_link");
            bSuspect.isAuto = true;
            bSuspect.category = QStringLiteral("suspect");

            const auto cOverdue = TagRenderer::dominantAutoTagTextColor({bOverdue}, pal);
            const auto cBlocked = TagRenderer::dominantAutoTagTextColor({bBlocked}, pal);
            const auto cSuspect = TagRenderer::dominantAutoTagTextColor({bSuspect}, pal);
            QVERIFY(cOverdue.has_value());
            QVERIFY(cBlocked.has_value());
            QVERIFY(cSuspect.has_value());
            QCOMPARE(*cOverdue, semanticTextColor(SemanticTone::Crimson, pal));
            QCOMPARE(*cBlocked, semanticTextColor(SemanticTone::Burgundy, pal));
            QCOMPARE(*cSuspect, semanticTextColor(SemanticTone::Plum, pal));
            QVERIFY(*cOverdue != *cBlocked);
            QVERIFY(*cOverdue != *cSuspect);
            QVERIFY(*cBlocked != *cSuspect);

            // Priority check: overdue > blocked > suspect_link
            QCOMPARE(*TagRenderer::dominantAutoTagTextColor({bSuspect, bBlocked, bOverdue}, pal), *cOverdue);
            QCOMPARE(*TagRenderer::dominantAutoTagTextColor({bSuspect, bBlocked}, pal), *cBlocked);
        }

        // 3. Seed a workspace with overdue, blocked, and clean WorkItems
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(
                QStringLiteral("Overdue Highlight"), QStringLiteral("OH"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            WorkItem overdueWi;
            overdueWi.id = QStringLiteral("OH-TASK-001");
            overdueWi.workItemType = QStringLiteral("Task");
            overdueWi.summary = QStringLiteral("Overdue PCB bring-up");
            overdueWi.status = QStringLiteral("InProgress");
            overdueWi.priority = QStringLiteral("P1-Critical");
            overdueWi.owner = QStringLiteral("alice");
            overdueWi.dueDate = QDate::currentDate().addDays(-5).toString(Qt::ISODate);
            QVERIFY(seed.saveWorkItem(QString(), overdueWi));

            WorkItem okWi;
            okWi.id = QStringLiteral("OH-TASK-002");
            okWi.workItemType = QStringLiteral("Task");
            okWi.summary = QStringLiteral("Future thermal test");
            okWi.status = QStringLiteral("Ready");
            okWi.priority = QStringLiteral("P3-Medium");
            okWi.owner = QStringLiteral("alice");
            okWi.dueDate = QDate::currentDate().addDays(10).toString(Qt::ISODate);
            QVERIFY(seed.saveWorkItem(QString(), okWi));

            WorkItem blockedWi;
            blockedWi.id = QStringLiteral("OH-TASK-003");
            blockedWi.workItemType = QStringLiteral("Task");
            blockedWi.summary = QStringLiteral("Blocked enclosure tooling");
            blockedWi.status = QStringLiteral("Blocked");
            blockedWi.priority = QStringLiteral("P3-Medium");
            blockedWi.owner = QStringLiteral("alice");
            blockedWi.dueDate = QDate::currentDate().addDays(10).toString(Qt::ISODate);
            QVERIFY(seed.saveWorkItem(QString(), blockedWi));
        }

        WorkspaceService ws;
        QVERIFY(ws.openWorkspace(tmp.path()));

        TasksView tasksView(&ws);
        tasksView.resize(1100, 700);
        tasksView.show();
        tasksView.refresh();
        QApplication::processEvents();

        auto* tree = tasksView.findChild<QTreeWidget*>();
        QVERIFY(tree != nullptr);

        auto findRowById = [&](const QString& id) -> QTreeWidgetItem* {
            for (int i = 0; i < tree->topLevelItemCount(); ++i) {
                QTreeWidgetItem* it = tree->topLevelItem(i);
                if (it && it->text(0) == id) return it;
            }
            return nullptr;
        };

        const QColor expectedRed = overdueTextColor(tree->palette());
        const QColor expectedBurgundy = semanticTextColor(SemanticTone::Burgundy, tree->palette());

        // Enabled by default: overdue item has Crimson foreground, blocked has Burgundy, clean item has NoBrush
        QTreeWidgetItem* overdueRow = findRowById(QStringLiteral("OH-TASK-001"));
        QTreeWidgetItem* okRow = findRowById(QStringLiteral("OH-TASK-002"));
        QTreeWidgetItem* blockedRow = findRowById(QStringLiteral("OH-TASK-003"));
        QVERIFY(overdueRow != nullptr);
        QVERIFY(okRow != nullptr);
        QVERIFY(blockedRow != nullptr);
        QCOMPARE(overdueRow->foreground(0).color(), expectedRed);
        QCOMPARE(overdueRow->foreground(1).color(), expectedRed);
        QCOMPARE(overdueRow->foreground(8).color(), expectedRed);
        QCOMPARE(blockedRow->foreground(0).color(), expectedBurgundy);
        QCOMPARE(blockedRow->foreground(1).color(), expectedBurgundy);
        QCOMPARE(blockedRow->foreground(8).color(), expectedBurgundy);
        QVERIFY(expectedRed != expectedBurgundy);
        QCOMPARE(okRow->foreground(0).style(), Qt::NoBrush);

        // Disabled: after toggling off + refresh(), overdue & blocked items use default foreground
        AppSettings::setHighlightAutoTagText(false);
        QVERIFY(!AppSettings::highlightOverdueItems());
        tasksView.refresh();
        QApplication::processEvents();

        overdueRow = findRowById(QStringLiteral("OH-TASK-001"));
        blockedRow = findRowById(QStringLiteral("OH-TASK-003"));
        QVERIFY(overdueRow != nullptr);
        QVERIFY(blockedRow != nullptr);
        QCOMPARE(overdueRow->foreground(0).style(), Qt::NoBrush);
        QCOMPARE(overdueRow->foreground(1).style(), Qt::NoBrush);
        QCOMPARE(overdueRow->foreground(8).style(), Qt::NoBrush);
        QCOMPARE(blockedRow->foreground(0).style(), Qt::NoBrush);

        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
    }

    void testWindowAndDockLayoutPersistence() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            QString err;
            auto cfg = makeDefaultProjectConfig(QStringLiteral("Layout Persist Project"),
                                                QStringLiteral("LAY"),
                                                QStringLiteral("generic"));
            QVERIFY2(seed.createWorkspace(tmp.path(), cfg, true, QStringLiteral("evt_dvt_pvt"), &err),
                     qPrintable(err));
            WorkItem wi;
            wi.id = QStringLiteral("LAY-TASK-001");
            wi.workItemType = QStringLiteral("Task");
            wi.summary = QStringLiteral("Verify dock persistence");
            wi.status = QStringLiteral("Open");
            QVERIFY(seed.saveWorkItem(QString(), wi));
        }

        const QRect avail = QGuiApplication::primaryScreen()
                                ? QGuiApplication::primaryScreen()->availableGeometry()
                                : QRect(0, 0, 1280, 800);
        const int targetWinW = std::max(760, std::min(1220, avail.width() - 40));
        const int targetWinH = std::max(640, std::min(740, avail.height() - 40));
        const int targetExpW = (targetWinW >= 1150) ? 390 : 185;
        const int targetInsW = 200;
        const int targetBotH = 265;

        QSize savedWinSize;
        int savedExpW = 0;
        int savedInsW = 0;
        int savedBotH = 0;
        QSize savedOutlineSize;

        // -----------------------------------------------------------------
        // Session 1: Customize main window size, dock sizes (outside old clamps),
        // dock areas, individual bottom dock visibility, and floating dock geometry,
        // then close with an open dynamic ArtifactEditorDock.
        // -----------------------------------------------------------------
        {
            MainWindow win1;
            win1.resize(targetWinW, targetWinH);
            win1.show();
            QVERIFY(QTest::qWaitForWindowExposed(&win1));
            win1.openWorkspacePath(tmp.path());
            QApplication::processEvents();
            QTest::qWait(40);

            auto* explorer  = win1.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
            auto* views     = win1.findChild<QDockWidget*>(QStringLiteral("ViewsDock"));
            auto* outline   = win1.findChild<QDockWidget*>(QStringLiteral("OutlineDock"));
            auto* inspector = win1.findChild<QDockWidget*>(QStringLiteral("ArtifactInspectorDock"));
            auto* workspace = win1.findChild<QDockWidget*>(QStringLiteral("WorkspaceDock"));
            auto* problems  = win1.findChild<QDockWidget*>(QStringLiteral("ProblemsDock"));
            auto* activity  = win1.findChild<QDockWidget*>(QStringLiteral("ActivityFeedDock"));
            auto* trace     = win1.findChild<QDockWidget*>(QStringLiteral("TraceabilityDock"));
            auto* gitDock   = win1.findChild<QDockWidget*>(QStringLiteral("GitStatusDock"));
            QVERIFY(explorer && views && outline && inspector && workspace);
            QVERIFY(problems && activity && trace && gitDock);

            // Hide Views, Problems, Traceability; keep Activity visible; move Git dock to Top area
            views->hide();
            problems->hide();
            trace->hide();
            activity->show();
            activity->raise();
            win1.addDockWidget(Qt::TopDockWidgetArea, gitDock);
            gitDock->show();

            // Float OutlineDock with a custom size and position
            outline->setFloating(true);
            outline->resize(340, 280);
            outline->move(100, 90);
            outline->show();

            // Resize docked panels OUTSIDE the old ensureBalancedDockSizes() bounds
            const int targetCtrW = std::max(260, targetWinW - targetExpW - targetInsW - 24);
            win1.resizeDocks({explorer, workspace, inspector}, {targetExpW, targetCtrW, targetInsW}, Qt::Horizontal);
            win1.resizeDocks({workspace, activity}, {std::max(240, targetWinH - targetBotH - 180), targetBotH}, Qt::Vertical);
            QApplication::processEvents();
            QTest::qWait(40);

            savedWinSize = win1.size();
            savedExpW = explorer->width();
            savedInsW = inspector->width();
            savedBotH = activity->height();
            savedOutlineSize = outline->size();
            QVERIFY2(savedExpW >= 160 && savedInsW <= 260 && savedBotH >= 220,
                     qPrintable(QStringLiteral("Setup sizes exp=%1 ins=%2 bot=%3")
                                    .arg(savedExpW).arg(savedInsW).arg(savedBotH)));

            // Open a transient dynamic ArtifactEditorDock right before closing to verify
            // closeEvent strips transient docks before capturing window/state_v7.
            auto* tasksView = win1.findChild<TasksView*>();
            QVERIFY(tasksView != nullptr);
            emit tasksView->requestOpenArtifactEditor(QStringLiteral("LAY-TASK-001"));
            QApplication::processEvents();
            QCOMPARE(win1.openEditorCount(), 1);

            QVERIFY(win1.close());
            QApplication::processEvents();
        }

        // -----------------------------------------------------------------
        // Session 2: Reopen on Welcome screen (hidePanelsOnWelcome=true), verify
        // window size restored and docks hidden, then close WITHOUT opening a project.
        // Saved workspace dock layout MUST remain intact.
        // -----------------------------------------------------------------
        {
            MainWindow win2;
            win2.show();
            QVERIFY(QTest::qWaitForWindowExposed(&win2));
            QApplication::processEvents();

            const int expectedWinW = std::min(savedWinSize.width(), avail.width());
            const int expectedWinH = std::min(savedWinSize.height(), avail.height());
            QVERIFY2(std::abs(win2.width() - expectedWinW) <= 24 &&
                     std::abs(win2.height() - expectedWinH) <= 24,
                     qPrintable(QStringLiteral("Restored win2 size was %1x%2 expected~%3x%4")
                                    .arg(win2.width()).arg(win2.height())
                                    .arg(expectedWinW).arg(expectedWinH)));

            auto* explorer = win2.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
            auto* outline  = win2.findChild<QDockWidget*>(QStringLiteral("OutlineDock"));
            QVERIFY(explorer && outline);
            QVERIFY2(!explorer->isVisible(), "Explorer must remain hidden on Welcome screen");
            QVERIFY2(!outline->isVisible(), "Floating Outline must remain hidden on Welcome screen");

            QVERIFY(win2.close());
            QApplication::processEvents();
        }

        // -----------------------------------------------------------------
        // Session 3: Reopen and open the project -> verify full layout restored!
        // -----------------------------------------------------------------
        {
            MainWindow win3;
            win3.show();
            QVERIFY(QTest::qWaitForWindowExposed(&win3));
            win3.openWorkspacePath(tmp.path());
            QApplication::processEvents();
            QTest::qWait(50);

            auto* explorer  = win3.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
            auto* views     = win3.findChild<QDockWidget*>(QStringLiteral("ViewsDock"));
            auto* outline   = win3.findChild<QDockWidget*>(QStringLiteral("OutlineDock"));
            auto* inspector = win3.findChild<QDockWidget*>(QStringLiteral("ArtifactInspectorDock"));
            auto* workspace = win3.findChild<QDockWidget*>(QStringLiteral("WorkspaceDock"));
            auto* problems  = win3.findChild<QDockWidget*>(QStringLiteral("ProblemsDock"));
            auto* activity  = win3.findChild<QDockWidget*>(QStringLiteral("ActivityFeedDock"));
            auto* trace     = win3.findChild<QDockWidget*>(QStringLiteral("TraceabilityDock"));
            auto* gitDock   = win3.findChild<QDockWidget*>(QStringLiteral("GitStatusDock"));
            QVERIFY(explorer && views && outline && inspector && workspace);
            QVERIFY(problems && activity && trace && gitDock);

            const int expectedWinW = std::min(savedWinSize.width(), avail.width());
            const int expectedWinH = std::min(savedWinSize.height(), avail.height());
            QVERIFY2(std::abs(win3.width() - expectedWinW) <= 24 &&
                     std::abs(win3.height() - expectedWinH) <= 24,
                     qPrintable(QStringLiteral("Restored win3 size was %1x%2 expected~%3x%4")
                                    .arg(win3.width()).arg(win3.height())
                                    .arg(expectedWinW).arg(expectedWinH)));
            QVERIFY(workspace->isVisible());
            QVERIFY(explorer->isVisible() && !explorer->isFloating());
            QVERIFY(inspector->isVisible() && !inspector->isFloating());
            QVERIFY2(!views->isVisible(), "ViewsDock should remain hidden as saved");
            QVERIFY2(!problems->isVisible(), "ProblemsDock should remain hidden (not resurrected by showAll)");
            QVERIFY2(!trace->isVisible(), "TraceabilityDock should remain hidden");
            QVERIFY2(activity->isVisible(), "ActivityFeedDock should be visible as saved");
            QVERIFY2(gitDock->isVisible() && win3.dockWidgetArea(gitDock) == Qt::TopDockWidgetArea,
                     "GitStatusDock should remain docked in TopDockWidgetArea");
            QVERIFY2(outline->isVisible() && outline->isFloating(),
                     "OutlineDock should remain visible and floating");
            QVERIFY2(std::abs(outline->width() - savedOutlineSize.width()) <= 20 &&
                     std::abs(outline->height() - savedOutlineSize.height()) <= 20,
                     qPrintable(QStringLiteral("Floating Outline size=%1x%2 expected=%3x%4")
                                    .arg(outline->width()).arg(outline->height())
                                    .arg(savedOutlineSize.width()).arg(savedOutlineSize.height())));

            QVERIFY2(std::abs(explorer->width() - savedExpW) <= 24,
                     qPrintable(QStringLiteral("Explorer width=%1 expected~%2").arg(explorer->width()).arg(savedExpW)));
            QVERIFY2(std::abs(inspector->width() - savedInsW) <= 24,
                     qPrintable(QStringLiteral("Inspector width=%1 expected~%2").arg(inspector->width()).arg(savedInsW)));
            QVERIFY2(std::abs(activity->height() - savedBotH) <= 28,
                     qPrintable(QStringLiteral("Bottom height=%1 expected~%2").arg(activity->height()).arg(savedBotH)));

            // Enable Focus Mode (Ctrl+M) and close while active -> closeEvent must exit
            // Focus Mode before saving so panels are NOT persisted as hidden.
            win3.toggleFocusMode();
            QApplication::processEvents();
            QVERIFY(win3.isFocusModeActive());
            QVERIFY(explorer->isHidden());

            QVERIFY(win3.close());
            QApplication::processEvents();
        }

        // -----------------------------------------------------------------
        // Session 4: Verify hidePanelsOnWelcome=false restores saved layout immediately
        // on startup and panels were NOT stuck hidden after closing in Focus Mode.
        // -----------------------------------------------------------------
        AppSettings::setHidePanelsOnWelcome(false);
        {
            MainWindow win4;
            win4.show();
            QVERIFY(QTest::qWaitForWindowExposed(&win4));
            QApplication::processEvents();
            QTest::qWait(40);

            auto* explorer = win4.findChild<QDockWidget*>(QStringLiteral("ProjectExplorerDock"));
            auto* views    = win4.findChild<QDockWidget*>(QStringLiteral("ViewsDock"));
            auto* problems = win4.findChild<QDockWidget*>(QStringLiteral("ProblemsDock"));
            auto* outline  = win4.findChild<QDockWidget*>(QStringLiteral("OutlineDock"));
            QVERIFY(explorer && views && problems && outline);

            QVERIFY2(explorer->isVisible(), "Explorer should be visible after closing from Focus Mode");
            QVERIFY2(!views->isVisible(), "ViewsDock must still be hidden when hidePanelsOnWelcome=false");
            QVERIFY2(!problems->isVisible(), "ProblemsDock must still be hidden when hidePanelsOnWelcome=false");
            QVERIFY2(outline->isVisible() && outline->isFloating(),
                     "Floating OutlineDock must be restored when hidePanelsOnWelcome=false");
            QVERIFY2(std::abs(explorer->width() - savedExpW) <= 24,
                     qPrintable(QStringLiteral("win4 Explorer width=%1 expected~%2").arg(explorer->width()).arg(savedExpW)));
        }

        // -----------------------------------------------------------------
        // Session 5: Verify persistent QSplitter state restores across instances
        // -----------------------------------------------------------------
        {
            WorkspaceService ws;
            QVERIFY(ws.openWorkspace(tmp.path()));

            QList<int> savedSplitSizes;
            {
                WikiView wiki1(&ws);
                wiki1.resize(900, 600);
                wiki1.show();
                QApplication::processEvents();
                auto* split = wiki1.findChild<QSplitter*>(QStringLiteral("PersistentSplitter_wiki_main"));
                QVERIFY(split != nullptr);
                split->setSizes({420, 480});
                emit split->splitterMoved(420, 1);
                QApplication::processEvents();
                savedSplitSizes = split->sizes();
                QVERIFY(savedSplitSizes.size() == 2 && savedSplitSizes[0] >= 360);
            }
            {
                WikiView wiki2(&ws);
                wiki2.resize(900, 600);
                wiki2.show();
                QApplication::processEvents();
                QTest::qWait(20);
                auto* split = wiki2.findChild<QSplitter*>(QStringLiteral("PersistentSplitter_wiki_main"));
                QVERIFY(split != nullptr);
                const QList<int> restored = split->sizes();
                QCOMPARE(restored.size(), 2);
                QVERIFY2(std::abs(restored[0] - savedSplitSizes[0]) <= 20,
                         qPrintable(QStringLiteral("Wiki splitter left=%1 expected~%2")
                                        .arg(restored[0]).arg(savedSplitSizes[0])));
            }
        }

        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
    }

    void fmeaMitigationEndToEndWorkflow() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Inverter Safety"), QStringLiteral("INV"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false));

            FmeaAnalysis fa;
            fa.id = QStringLiteral("INV-FMEA-001");
            fa.title = QStringLiteral("Traction Inverter DFMEA");
            fa.fmeaType = QStringLiteral("DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QString(), fa));

            FmeaItem fm;
            fm.id = QStringLiteral("INV-FM-001");
            fm.analysisId = fa.id;
            fm.itemComponent = QStringLiteral("DC-Link Capacitor");
            fm.functionDesc = QStringLiteral("Filter HV bus ripple");
            fm.failureMode = QStringLiteral("Internal dielectric short");
            fm.failureCause = QStringLiteral("Over-voltage transient");
            fm.severity = 9;
            fm.occurrence = 5;
            fm.detection = 5;
            fm.riskStatus = QStringLiteral("Open");
            QVERIFY(seed.saveFmeaItem(QString(), fm));
        }

        MainWindow win;
        win.resize(1400, 860);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* fmeaView = win.findChild<FmeaView*>();
        auto* inspectorDock = win.findChild<ArtifactInspectorDock*>(QStringLiteral("ArtifactInspectorDock"));
        auto* outlineDock = win.findChild<OutlineDock*>();
        QVERIFY(fmeaView != nullptr);
        QVERIFY(inspectorDock != nullptr);
        QVERIFY(outlineDock != nullptr);

        // Navigate to FMEA module
        auto* actFmea = win.findChild<QAction*>(QStringLiteral("ActionModule_Fmea"));
        QVERIFY(actFmea != nullptr);
        actFmea->trigger();
        QApplication::processEvents();

        auto* fmeaTabs = fmeaView->findChild<QTabWidget*>();
        auto* fmeaTree = findFmeaModesTree(fmeaView);
        QVERIFY(fmeaTabs != nullptr && fmeaTree != nullptr);
        QVERIFY(fmeaView->findChild<QTreeWidget*>(QStringLiteral("FmeaMitigationsTree")) == nullptr);
        QCOMPARE(fmeaTabs->count(), 2);
        QCOMPARE(fmeaTabs->tabText(0), QStringLiteral("Failure Modes && Mitigations (Table)"));
        QCOMPARE(fmeaTabs->tabText(1), QStringLiteral("Risk Matrix (S × O)"));
        QCOMPARE(fmeaTree->columnCount(), 19);

        auto findTreeRowById = [&](const QString& targetId) -> QTreeWidgetItem* {
            for (QTreeWidgetItemIterator it(fmeaTree); *it; ++it) {
                if ((*it)->data(0, Qt::UserRole).toString() == targetId) {
                    return *it;
                }
            }
            return nullptr;
        };

        QTreeWidgetItem* initialFmRow = findTreeRowById(QStringLiteral("INV-FM-001"));
        QVERIFY(initialFmRow != nullptr);
        QCOMPARE(initialFmRow->childCount(), 0);

        // 1. Open INV-FM-001 in ArtifactEditorDock and create a linked FmeaMitigation via BtnNewLinkedMitigation
        emit fmeaView->requestOpenArtifactEditor(QStringLiteral("INV-FM-001"));
        QApplication::processEvents();

        auto* fmDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_INV-FM-001"));
        QVERIFY(fmDock != nullptr);
        auto* fmEditor = fmDock->editor();
        QVERIFY(fmEditor != nullptr);

        auto* linkedMitBox = fmEditor->findChild<QGroupBox*>(QStringLiteral("FmeaLinkedMitigationsBox"));
        auto* linkedMitTree = fmEditor->findChild<QTreeWidget*>(QStringLiteral("FmeaLinkedMitigationsTree"));
        auto* btnNewMit = fmEditor->findChild<QPushButton*>(QStringLiteral("BtnNewLinkedMitigation"));
        QVERIFY(linkedMitBox != nullptr && linkedMitTree != nullptr && btnNewMit != nullptr);
        QCOMPARE(linkedMitTree->topLevelItemCount(), 0);

        bool modalHandled = false;
        QTimer::singleShot(50, [&]() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            const auto lineEdits = dlg->findChildren<QLineEdit*>();
            if (lineEdits.size() >= 2) {
                lineEdits[0]->setText(QStringLiteral("Add Active Over-Voltage Crowbar"));
                lineEdits[1]->setText(QStringLiteral("Alice"));
            }
            if (auto* dateEdit = dlg->findChild<OptionalDateEdit*>()) {
                dateEdit->setIsoDate(QStringLiteral("2026-10-15"));
            }
            if (auto* recEdit = dlg->findChild<QTextEdit*>()) {
                recEdit->setPlainText(QStringLiteral("Install active crowbar clamp triggering at 650V DC"));
            }
            if (auto* bb = dlg->findChild<QDialogButtonBox*>()) {
                if (auto* okBtn = bb->button(QDialogButtonBox::Ok)) {
                    modalHandled = true;
                    okBtn->click();
                }
            }
        });

        btnNewMit->click();
        QApplication::processEvents();
        QVERIFY(modalHandled);

        // Verify INV-MIT-001 was created, linked to INV-FM-001, and transitioned INV-FM-001 riskStatus -> Mitigating
        QCOMPARE(linkedMitTree->topLevelItemCount(), 1);
        const QString newMitId = linkedMitTree->topLevelItem(0)->text(0);
        QCOMPARE(newMitId, QStringLiteral("INV-MIT-001"));

        // Verify MainWindow automatically opened INV-MIT-001 in ArtifactEditorDock
        QCOMPARE(win.activeEditorArtifactId(), QStringLiteral("INV-MIT-001"));
        auto* mitDock = win.findChild<ArtifactEditorDock*>(QStringLiteral("ArtifactEditorDock_INV-MIT-001"));
        QVERIFY(mitDock != nullptr);
        auto* mitEditor = mitDock->editor();
        QVERIFY(mitEditor != nullptr);

        // 2. Verify unified 3-level FmeaView tree (Component -> FM -> Mitigation) displays INV-MIT-001 under INV-FM-001
        // without repeating Owner/Target Date on Failure Mode rows in tree mode
        fmeaView->refresh();
        QApplication::processEvents();
        QCOMPARE(fmeaTabs->currentIndex(), 0);
        QCOMPARE(fmeaTree->topLevelItemCount(), 1);
        QCOMPARE(fmeaTree->topLevelItem(0)->data(0, Qt::UserRole + 4).toString(), QStringLiteral("component"));
        QVERIFY(fmeaTree->isColumnHidden(3)); // Component column hidden while Component grouping is ON
        QTreeWidgetItem* fmRow = findTreeRowById(QStringLiteral("INV-FM-001"));
        QVERIFY(fmRow != nullptr);
        QCOMPARE(fmRow->text(2), QStringLiteral("DFMEA"));
        QVERIFY(fmRow->text(14).isEmpty()); // Owner not repeated on Failure Mode in tree mode
        QVERIFY(fmRow->text(15).isEmpty()); // Target Date not repeated on Failure Mode in tree mode
        QCOMPARE(fmRow->childCount(), 1);
        QTreeWidgetItem* mitRow = fmRow->child(0);
        QVERIFY(mitRow != nullptr);
        QCOMPARE(mitRow->data(0, Qt::UserRole).toString(), QStringLiteral("INV-MIT-001"));
        QCOMPARE(mitRow->text(0), QStringLiteral("INV-MIT-001"));
        QCOMPARE(mitRow->text(1), QStringLiteral("Add Active Over-Voltage Crowbar"));
        QCOMPARE(mitRow->text(12), QStringLiteral("Open"));
        QCOMPARE(mitRow->text(14), QStringLiteral("Alice"));
        QCOMPARE(mitRow->text(15), QStringLiteral("2026-10-15"));
        QCOMPARE(mitRow->text(17), QStringLiteral("Mitigation (Prevention)"));

        // Selecting mitRow updates ArtifactInspectorDock; double-clicking requests opening its editor
        fmeaTree->setCurrentItem(mitRow);
        QApplication::processEvents();
        auto* inspHeader = inspectorDock->findChild<QLabel*>(QStringLiteral("InspectorArtifactHeaderLabel"));
        QVERIFY(inspHeader != nullptr);
        QVERIFY2(inspHeader->text().contains(QStringLiteral("INV-MIT-001")), qPrintable(inspHeader->text()));

        QSignalSpy openMitSpy(fmeaView, &FmeaView::requestOpenArtifactEditor);
        emit fmeaTree->itemDoubleClicked(mitRow, 0);
        QApplication::processEvents();
        QCOMPARE(openMitSpy.count(), 1);
        QCOMPARE(openMitSpy.takeFirst().at(0).toString(), QStringLiteral("INV-MIT-001"));

        // 3. Edit & save INV-MIT-001 in ArtifactEditorWidget (mark Verified + completion date + actions/verification)
        mitEditor->setEditMode(true);
        QApplication::processEvents();

        auto* mitCompDate = mitEditor->findChild<OptionalDateEdit*>(QStringLiteral("MitigationCompletionDateEdit"));
        QVERIFY(mitCompDate != nullptr);
        mitCompDate->checkBox()->setChecked(true);
        mitCompDate->dateEdit()->setDate(QDate(2026, 10, 10));

        // Update Status combobox to Verified
        bool setVerified = false;
        for (auto* cb : mitEditor->findChildren<QComboBox*>()) {
            const int vIdx = cb->findData(QStringLiteral("Verified"));
            if (vIdx >= 0) {
                cb->setCurrentIndex(vIdx);
                setVerified = true;
                break;
            }
        }
        QVERIFY(setVerified);

        const auto textEdits = mitEditor->findChildren<QTextEdit*>();
        QVERIFY(textEdits.size() >= 3);
        textEdits[1]->setPlainText(QStringLiteral("Crowbar PCB assembled and integrated on Rev B inverter"));
        textEdits[2]->setPlainText(QStringLiteral("Verified clamp trigger at 648V on surge generator"));
        QApplication::processEvents();

        QVERIFY(mitEditor->isDirty());
        QVERIFY(mitEditor->saveChanges());
        QApplication::processEvents();

        // Confirm persistence on disk via fresh WorkspaceService & updated unified tree child row
        {
            WorkspaceService checkWs;
            QVERIFY(checkWs.openWorkspace(tmp.path()));
            const auto savedMit = checkWs.findFmeaMitigationById(QStringLiteral("INV-MIT-001"));
            QVERIFY(savedMit.has_value());
            QCOMPARE(savedMit->status, QStringLiteral("Verified"));
            QCOMPARE(savedMit->completionDate, QStringLiteral("2026-10-10"));
            QVERIFY(savedMit->actionsTaken.contains(QStringLiteral("Crowbar PCB")));
            QVERIFY(savedMit->verificationNotes.contains(QStringLiteral("648V")));

            const auto savedFm = checkWs.findFmeaItemById(QStringLiteral("INV-FM-001"));
            QVERIFY(savedFm.has_value());
            QCOMPARE(savedFm->riskStatus, QStringLiteral("Mitigating"));
        }

        fmeaView->refresh();
        QApplication::processEvents();
        QTreeWidgetItem* updatedMitRow = findTreeRowById(QStringLiteral("INV-MIT-001"));
        QVERIFY(updatedMitRow != nullptr);
        QVERIFY(updatedMitRow->parent() != nullptr);
        QCOMPARE(updatedMitRow->parent()->data(0, Qt::UserRole).toString(), QStringLiteral("INV-FM-001"));
        QCOMPARE(updatedMitRow->text(12), QStringLiteral("Verified"));
        QVERIFY2(updatedMitRow->toolTip(15).contains(QStringLiteral("2026-10-10")),
                 qPrintable(updatedMitRow->toolTip(15)));

        // 4. Verify ArtifactInspectorDock displays INV-MIT-001 details
        inspectorDock->setCurrentArtifact(QStringLiteral("INV-MIT-001"));
        QApplication::processEvents();
        QVERIFY2(inspHeader->text().contains(QStringLiteral("INV-MIT-001")), qPrintable(inspHeader->text()));
        auto* inspPage = inspectorDock->findChild<QWidget*>(QStringLiteral("InspectorArtifactPage"));
        QVERIFY(inspPage != nullptr);
        bool sawInspectorText = false;
        for (auto* pte : inspPage->findChildren<QPlainTextEdit*>()) {
            if (pte->toPlainText().contains(QStringLiteral("Crowbar PCB")) &&
                pte->toPlainText().contains(QStringLiteral("648V"))) {
                sawInspectorText = true;
            }
        }
        QVERIFY(sawInspectorText);

        // 5. Verify orphan/unlinked mitigations appear under "Unlinked Mitigations" group
        {
            WorkspaceService orphanWs;
            QVERIFY(orphanWs.openWorkspace(tmp.path()));
            FmeaMitigation orphanMit;
            orphanMit.id = QStringLiteral("INV-MIT-002");
            orphanMit.title = QStringLiteral("Standalone ESD Grounding Strap");
            orphanMit.mitigationType = QStringLiteral("Containment");
            orphanMit.recommendedAction = QStringLiteral("Add grounding strap during assembly");
            orphanMit.owner = QStringLiteral("Bob");
            orphanMit.status = QStringLiteral("Open");
            QVERIFY(orphanWs.saveFmeaMitigation(QString(), orphanMit));
        }
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();
        actFmea->trigger();
        QApplication::processEvents();

        QTreeWidgetItem* orphanRow = findTreeRowById(QStringLiteral("INV-MIT-002"));
        QVERIFY(orphanRow != nullptr);
        QVERIFY(orphanRow->parent() != nullptr);
        QCOMPARE(orphanRow->parent()->text(1), QStringLiteral("Unlinked Mitigations"));
        QCOMPARE(orphanRow->text(17), QStringLiteral("Mitigation (Containment)"));

        // 6. Verify configurable fmeaGroupByComponent (SettingsDialog FmeaGroupByComponentCheck):
        // Disabling collapses 3 levels (Component -> FM -> Mitigation) to 2 levels (FM -> Mitigation) & reveals Component col
        {
            QVERIFY(AppSettings::fmeaGroupByComponent());
            SettingsDialog dlg(&win);
            QObject::connect(&dlg, &SettingsDialog::settingsApplied, &win, &MainWindow::applyAllSettings);
            auto* grpCheck = dlg.findChild<QCheckBox*>(QStringLiteral("FmeaGroupByComponentCheck"));
            QVERIFY(grpCheck != nullptr);
            QVERIFY(grpCheck->isChecked());
            grpCheck->setChecked(false);
            auto* okBtn = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            QVERIFY(okBtn != nullptr);
            okBtn->click();
            QApplication::processEvents();
        }
        QVERIFY(!AppSettings::fmeaGroupByComponent());
        QVERIFY(!fmeaTree->isColumnHidden(3)); // Component column auto-shown when grouping is OFF
        QTreeWidgetItem* fmTop = findTreeRowById(QStringLiteral("INV-FM-001"));
        QVERIFY(fmTop != nullptr);
        QVERIFY(fmTop->parent() == nullptr); // Level 0 = Failure Mode directly!
        QCOMPARE(fmTop->text(3), QStringLiteral("DC-Link Capacitor"));
        QCOMPARE(fmTop->childCount(), 1);
        QCOMPARE(fmTop->child(0)->data(0, Qt::UserRole).toString(), QStringLiteral("INV-MIT-001"));

        // Restoring fmeaGroupByComponent(true) brings back Component -> FM -> Mitigation & re-hides Component column
        AppSettings::setFmeaGroupByComponent(true);
        win.applyAllSettings();
        QApplication::processEvents();
        QVERIFY(AppSettings::fmeaGroupByComponent());
        QVERIFY(fmeaTree->isColumnHidden(3));
        QTreeWidgetItem* fmGroupedAgain = findTreeRowById(QStringLiteral("INV-FM-001"));
        QVERIFY(fmGroupedAgain != nullptr && fmGroupedAgain->parent() != nullptr);
        QCOMPARE(fmGroupedAgain->parent()->data(0, Qt::UserRole + 4).toString(), QStringLiteral("component"));

        // 7. Verify OutlineDock lists All FMEA Suites, FMEA Suites, Mitigations (2), and emits rename/delete Suite signals
        fmeaTabs->setCurrentIndex(1); // switch to Risk Matrix tab first
        QApplication::processEvents();
        QCOMPARE(fmeaTabs->currentIndex(), 1);
        auto* outlineTree = outlineDock->findChild<QTreeWidget*>();
        QVERIFY(outlineTree != nullptr);
        QVERIFY2(outlineTree->topLevelItemCount() >= 2 &&
                     outlineTree->topLevelItem(0)->text(0).contains(QStringLiteral("All FMEA Suites (1)")),
                 qPrintable(outlineTree->topLevelItemCount() > 0 ? outlineTree->topLevelItem(0)->text(0) : QString()));
        QTreeWidgetItem* suiteNode = nullptr;
        QTreeWidgetItem* mitRootNode = nullptr;
        QTreeWidgetItem* mitChildNode = nullptr;
        for (QTreeWidgetItemIterator it(outlineTree); *it; ++it) {
            if ((*it)->data(0, Qt::UserRole + 1).toString() == QLatin1String("fmea_analysis")) suiteNode = *it;
            if ((*it)->text(0).startsWith(QStringLiteral("Mitigations ("))) mitRootNode = *it;
            if ((*it)->text(0).contains(QStringLiteral("INV-MIT-001"))) mitChildNode = *it;
        }
        QVERIFY(suiteNode != nullptr);
        QVERIFY(mitRootNode != nullptr);
        QCOMPARE(mitRootNode->text(0), QStringLiteral("Mitigations (2)"));
        QVERIFY(mitChildNode != nullptr);
        QVERIFY(mitChildNode->text(0).contains(QStringLiteral("Verified")));

        // Verify OutlineDock FMEA Suite context menu emits requestRenameFmeaSuite & requestDeleteFmeaSuite
        {
            WorkspaceService outlineWs;
            QVERIFY(outlineWs.openWorkspace(tmp.path()));
            OutlineDock testOutline(&outlineWs);
            testOutline.setContext(QString(), ModuleKind::Fmea, true);
            testOutline.resize(300, 400);
            testOutline.show();
            QApplication::processEvents();

            auto* oTree = testOutline.findChild<QTreeWidget*>(QStringLiteral("OutlineTree"));
            QVERIFY(oTree != nullptr);
            QTreeWidgetItem* fmeaSuiteItem = nullptr;
            for (QTreeWidgetItemIterator it(oTree); *it; ++it) {
                if ((*it)->data(0, Qt::UserRole + 1).toString() == QLatin1String("fmea_analysis")) {
                    fmeaSuiteItem = *it;
                    break;
                }
            }
            QVERIFY(fmeaSuiteItem != nullptr);
            if (fmeaSuiteItem->parent()) fmeaSuiteItem->parent()->setExpanded(true);
            oTree->scrollToItem(fmeaSuiteItem);
            QApplication::processEvents();
            const QPoint itemPos = oTree->visualItemRect(fmeaSuiteItem).center();

            auto triggerContextAction = [&](const QString& textSubstr) {
                QTimer::singleShot(30, [&]() {
                    QMenu* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
                    if (!menu) {
                        for (auto* w : QApplication::topLevelWidgets()) {
                            if (auto* m = qobject_cast<QMenu*>(w); m && m->isVisible()) {
                                menu = m;
                                break;
                            }
                        }
                    }
                    if (!menu) return;
                    for (auto* act : menu->actions()) {
                        if (act->text().contains(textSubstr)) {
                            act->trigger();
                            break;
                        }
                    }
                    menu->close();
                });
                emit oTree->customContextMenuRequested(itemPos);
                QApplication::processEvents();
            };

            QSignalSpy renameSpy(&testOutline, &OutlineDock::requestRenameFmeaSuite);
            triggerContextAction(QStringLiteral("Rename FMEA Suite"));
            QCOMPARE(renameSpy.count(), 1);
            QCOMPARE(renameSpy.takeFirst().at(0).toString(), QStringLiteral("INV-FMEA-001"));

            QSignalSpy deleteSpy(&testOutline, &OutlineDock::requestDeleteFmeaSuite);
            triggerContextAction(QStringLiteral("Delete"));
            QCOMPARE(deleteSpy.count(), 1);
            QCOMPARE(deleteSpy.takeFirst().at(0).toString(), QStringLiteral("INV-FMEA-001"));
        }

        emit outlineTree->itemClicked(mitRootNode, 0);
        QApplication::processEvents();
        QCOMPARE(fmeaTabs->currentIndex(), 0);
        QVERIFY(fmeaTree->currentItem() != nullptr);
        QCOMPARE(fmeaTree->currentItem()->data(0, Qt::UserRole).toString(), QStringLiteral("INV-MIT-001"));

        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
    }

    void titleIconsStandardizationAndSettingsToggle() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
        QVERIFY(AppSettings::showTitleIcons());

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        {
            WorkspaceService seed;
            auto rootCfg = makeDefaultProjectConfig(
                QStringLiteral("Icon Std Project"), QStringLiteral("ICN"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), rootCfg, false, QStringLiteral("evt_dvt_pvt")));

            // Requirements: Heading + Requirement
            Requirement h;
            h.id = QStringLiteral("ICN-REQ-001");
            h.itemKind = QStringLiteral("Heading");
            h.title = QStringLiteral("Power Architecture");
            QVERIFY(seed.saveRequirement(QString(), h));

            Requirement r;
            r.id = QStringLiteral("ICN-REQ-002");
            r.parentReqId = h.id;
            r.title = QStringLiteral("DC Bus Voltage");
            r.statement = QStringLiteral("The DC bus SHALL remain within 48 V ± 5%.");
            r.status = QStringLiteral("Approved");
            QVERIFY(seed.saveRequirement(QString(), r));

            // Tasks + Schedule (Sprint + Milestone + WorkItem)
            Sprint sp;
            sp.id = QStringLiteral("ICN-SPRINT-001");
            sp.name = QStringLiteral("Sprint 1");
            sp.startDate = QStringLiteral("2026-06-01");
            sp.endDate = QStringLiteral("2026-06-14");
            sp.status = QStringLiteral("Active");
            QVERIFY(seed.saveSprint(QString(), sp));

            Milestone ms;
            ms.id = QStringLiteral("ICN-MS-001");
            ms.title = QStringLiteral("EVT Gate");
            ms.targetDate = QStringLiteral("2026-06-15");
            ms.status = QStringLiteral("Planned");
            QVERIFY(seed.saveMilestone(QString(), ms));

            WorkItem wi;
            wi.id = QStringLiteral("ICN-TASK-001");
            wi.workItemType = QStringLiteral("Task");
            wi.summary = QStringLiteral("Validate DC-DC converter efficiency");
            wi.sprint = sp.name;
            wi.milestoneId = ms.id;
            wi.startDate = QStringLiteral("2026-06-02");
            wi.dueDate = QStringLiteral("2026-06-10");
            QVERIFY(seed.saveWorkItem(QString(), wi));

            // Tests: Suite + Case + Execution
            TestSuite ts;
            ts.id = QStringLiteral("ICN-TSUITE-001");
            ts.title = QStringLiteral("Power Bench Suite");
            QVERIFY(seed.saveTestSuite(QString(), ts));

            TestCase tc;
            tc.id = QStringLiteral("ICN-TC-001");
            tc.suiteId = ts.id;
            tc.title = QStringLiteral("Verify 48V Regulation");
            QVERIFY(seed.saveTestCase(QString(), tc));

            TestExecution ex;
            ex.id = QStringLiteral("ICN-TEX-001");
            ex.testCaseId = tc.id;
            ex.overallStatus = QStringLiteral("Pass");
            ex.executedBy = QStringLiteral("Alice");
            ex.executedAt = QStringLiteral("2026-06-10T12:00:00Z");
            QVERIFY(seed.saveTestExecution(QString(), ex));

            // FMEA: Worksheet + Failure Mode + Linked Mitigation
            FmeaAnalysis fa;
            fa.id = QStringLiteral("ICN-FMEA-001");
            fa.title = QStringLiteral("Power Stage DFMEA");
            fa.fmeaType = QStringLiteral("DFMEA");
            QVERIFY(seed.saveFmeaAnalysis(QString(), fa));

            FmeaItem fm;
            fm.id = QStringLiteral("ICN-FM-001");
            fm.analysisId = fa.id;
            fm.itemComponent = QStringLiteral("MOSFET Bridge");
            fm.failureMode = QStringLiteral("Gate driver latch-up");
            fm.severity = 8;
            fm.occurrence = 4;
            fm.detection = 5;
            QVERIFY(seed.saveFmeaItem(QString(), fm));

            FmeaMitigation mit;
            mit.id = QStringLiteral("ICN-MIT-001");
            mit.title = QStringLiteral("Add Desaturation Clamp");
            mit.mitigationType = QStringLiteral("Prevention");
            mit.status = QStringLiteral("In Progress");
            QVERIFY(seed.saveFmeaMitigation(QString(), mit));
            QVERIFY(seed.addLink(fm.id, mit.id, QStringLiteral("mitigated_by")));

            // Lifecycle: Baseline snapshot
            Baseline bl = LifecycleService::createBaselineSnapshot(
                QStringLiteral("ICN-BL-001"),
                QStringLiteral("EVT Baseline"),
                QStringLiteral("Initial freeze"),
                QStringLiteral("Alice"),
                QString(),
                ms.id,
                seed.index(),
                QString(),
                true);
            QVERIFY(seed.saveBaseline(QString(), bl));
        }

        MainWindow win;
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* fmeaView = win.findChild<FmeaView*>();
        auto* tasksView = win.findChild<TasksView*>();
        auto* reqView = win.findChild<RequirementsView*>();
        auto* testsView = win.findChild<TestsView*>();
        auto* scheduleView = win.findChild<ScheduleView*>();
        auto* lifecycleView = win.findChild<LifecycleView*>();
        QVERIFY(fmeaView && tasksView && reqView && testsView && scheduleView && lifecycleView);

        fmeaView->setProject(QString());
        tasksView->setProject(QString());
        reqView->setProject(QString());
        testsView->setProject(QString());
        scheduleView->setProject(QString());
        lifecycleView->setProject(QString());
        QApplication::processEvents();

        auto* fmeaTree = findFmeaModesTree(fmeaView);
        auto* taskTree = tasksView->findChild<QTreeWidget*>();
        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        auto* testsTree = testsView->findChild<QTreeWidget*>(QStringLiteral("TestsSpecTree"));
        auto* historyTable = testsView->findChild<QTableWidget*>(QStringLiteral("TestsHistoryTable"));
        auto* msTree = scheduleView->findChild<QTreeWidget*>(QStringLiteral("ScheduleMilestonesTree"));
        QTreeWidget* ganttTree = nullptr;
        for (auto* t : scheduleView->findChildren<QTreeWidget*>()) {
            if (t != msTree) {
                ganttTree = t;
                break;
            }
        }
        auto* blTable = lifecycleView->findChild<QTableWidget*>(QStringLiteral("BaselinesTable"));
        auto* blSnapTable = lifecycleView->findChild<QTableWidget*>(QStringLiteral("BaselineSnapshotTable"));
        QVERIFY(fmeaTree && taskTree && doorsGrid && testsTree && historyTable && ganttTree && msTree && blTable && blSnapTable);

        // Enable "All Cases" in history table so execution row is populated
        if (auto* allCasesChk = testsView->findChild<QCheckBox*>(QStringLiteral("TestsHistoryAllCasesCheck"))) {
            allCasesChk->setChecked(true);
            QApplication::processEvents();
        }

        // Verify unified Suite icon standardization (Requirement Suite == Test Suite == FMEA Suite == artifactSuite)
        const QImage suiteImg = IconProvider::artifactSuite().pixmap(16, 16).toImage();
        QVERIFY(!suiteImg.isNull());
        QCOMPARE(IconProvider::reqModule().pixmap(16, 16).toImage(), suiteImg);
        QCOMPARE(IconProvider::testSuite().pixmap(16, 16).toImage(), suiteImg);
        QCOMPARE(IconProvider::fmeaWorksheet().pixmap(16, 16).toImage(), suiteImg);

        auto verifyAllViews = [&](bool expectTitleIcons) {
            // 1. FMEA: Component -> Failure Mode -> Mitigation (no Suite/Worksheet rows in table; Type is col 17)
            QVERIFY(fmeaTree->topLevelItemCount() >= 1);
            int wsCount = 0, compCount = 0, fmCount = 0, mitCount = 0;
            for (QTreeWidgetItemIterator it(fmeaTree); *it; ++it) {
                QTreeWidgetItem* item = *it;
                QVERIFY2(item->icon(0).isNull(), qPrintable(QStringLiteral("FMEA col 0 had icon on %1").arg(item->text(0))));
                QCOMPARE(!item->icon(1).isNull(), expectTitleIcons);
                QVERIFY(!item->icon(17).isNull()); // Type column always keeps icon
                const QString nt = item->data(0, Qt::UserRole + 4).toString();
                if (nt == QLatin1String("worksheet")) ++wsCount;
                else if (nt == QLatin1String("component")) ++compCount;
                else if (nt == QLatin1String("failure_mode")) ++fmCount;
                else if (nt == QLatin1String("mitigation")) ++mitCount;
            }
            QCOMPARE(wsCount, 0);
            QVERIFY(compCount >= 1 && fmCount >= 1 && mitCount >= 1);

            // 2. Tasks
            QVERIFY(taskTree->topLevelItemCount() >= 1);
            for (QTreeWidgetItemIterator it(taskTree); *it; ++it) {
                QVERIFY((*it)->icon(0).isNull());
                QCOMPARE(!(*it)->icon(1).isNull(), expectTitleIcons);
                QVERIFY(!(*it)->icon(2).isNull()); // Type column
            }

            // 3. Requirements (Heading + Requirement)
            QVERIFY(doorsGrid->topLevelItemCount() >= 1);
            int reqRows = 0;
            for (QTreeWidgetItemIterator it(doorsGrid); *it; ++it) {
                ++reqRows;
                QVERIFY((*it)->icon(0).isNull());
                QCOMPARE(!(*it)->icon(1).isNull(), expectTitleIcons);
                QVERIFY(!(*it)->icon(10).isNull()); // Type column
            }
            QVERIFY(reqRows >= 2);

            // 4. Tests (Cases directly in table — no Suite rows; Type is col 11; plus History)
            QVERIFY(testsTree->topLevelItemCount() >= 1);
            int testRows = 0;
            for (QTreeWidgetItemIterator it(testsTree); *it; ++it) {
                ++testRows;
                QVERIFY((*it)->icon(0).isNull());
                QCOMPARE(!(*it)->icon(1).isNull(), expectTitleIcons);
                QVERIFY(!(*it)->icon(11).isNull()); // Type column
            }
            QVERIFY(testRows >= 1);
            QVERIFY(historyTable->rowCount() >= 1);
            for (int r = 0; r < historyTable->rowCount(); ++r) {
                QVERIFY(historyTable->item(r, 0)->icon().isNull());
                QCOMPARE(!historyTable->item(r, 1)->icon().isNull(), expectTitleIcons);
            }

            // 5. Schedule (Gantt + Milestones)
            QVERIFY(ganttTree->topLevelItemCount() >= 1);
            for (QTreeWidgetItemIterator it(ganttTree); *it; ++it) {
                QVERIFY((*it)->icon(0).isNull());
                QCOMPARE(!(*it)->icon(1).isNull(), expectTitleIcons);
                QVERIFY(!(*it)->icon(2).isNull()); // Type column
            }
            QVERIFY(msTree->topLevelItemCount() >= 1);
            for (QTreeWidgetItemIterator it(msTree); *it; ++it) {
                QVERIFY((*it)->icon(0).isNull());
                QCOMPARE(!(*it)->icon(1).isNull(), expectTitleIcons);
                QVERIFY(!(*it)->icon(9).isNull()); // Type column
            }

            // 6. Lifecycle (Baselines + Snapshot Browser)
            QVERIFY(blTable->rowCount() >= 1);
            for (int r = 0; r < blTable->rowCount(); ++r) {
                QVERIFY(blTable->item(r, 0)->icon().isNull());
                QCOMPARE(!blTable->item(r, 1)->icon().isNull(), expectTitleIcons);
            }
            QVERIFY(blSnapTable->rowCount() >= 1);
            for (int r = 0; r < blSnapTable->rowCount(); ++r) {
                QVERIFY(blSnapTable->item(r, 0)->icon().isNull());
                QVERIFY(!blSnapTable->item(r, 1)->icon().isNull()); // Type column
                QCOMPARE(!blSnapTable->item(r, 2)->icon().isNull(), expectTitleIcons);
            }
        };

        // Default state: showTitleIcons == true
        verifyAllViews(true);

        // Toggle OFF via SettingsDialog (ShowTitleIconsCheck) and verify instant refresh
        {
            SettingsDialog dlg(&win);
            QObject::connect(&dlg, &SettingsDialog::settingsApplied, &win, &MainWindow::applyAllSettings);
            auto* chk = dlg.findChild<QCheckBox*>(QStringLiteral("ShowTitleIconsCheck"));
            QVERIFY(chk != nullptr);
            QVERIFY(chk->isChecked());
            chk->setChecked(false);
            auto* okBtn = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            QVERIFY(okBtn != nullptr);
            okBtn->click();
            QApplication::processEvents();
        }
        QVERIFY(!AppSettings::showTitleIcons());
        verifyAllViews(false);

        // Restore ON via SettingsDialog (RestoreDefaults -> Ok) and verify icons return
        {
            SettingsDialog dlg(&win);
            QObject::connect(&dlg, &SettingsDialog::settingsApplied, &win, &MainWindow::applyAllSettings);
            auto* chk = dlg.findChild<QCheckBox*>(QStringLiteral("ShowTitleIconsCheck"));
            QVERIFY(chk != nullptr);
            QVERIFY(!chk->isChecked());
            auto* defaultsBtn = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::RestoreDefaults);
            QVERIFY(defaultsBtn != nullptr);
            defaultsBtn->click();
            QVERIFY(chk->isChecked());
            auto* okBtn = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            QVERIFY(okBtn != nullptr);
            okBtn->click();
            QApplication::processEvents();
        }
        QVERIFY(AppSettings::showTitleIcons());
        verifyAllViews(true);

        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
    }

    void testBlock1And2EditorsSettingsScheduleAndOutlineCrud() {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        {
            WorkspaceService seed;
            auto cfg = makeDefaultProjectConfig(QStringLiteral("Block12"), QStringLiteral("B12"), QStringLiteral("generic"));
            QVERIFY(seed.createWorkspace(tmp.path(), cfg, true, QStringLiteral("nasa_se")));

            RequirementSpec spec;
            spec.id = QStringLiteral("B12-SPEC-001");
            spec.title = QStringLiteral("System & Security Spec");
            spec.docType = QStringLiteral("SyRS");
            QVERIFY(seed.saveRequirementSpec(QString(), spec));

            Requirement req;
            req.id = QStringLiteral("B12-REQ-001");
            req.specId = spec.id;
            req.title = QStringLiteral("CAN-FD Message Authentication");
            req.statement = QStringLiteral("The VCU SHALL authenticate critical CAN-FD frames.");
            req.reqType = QStringLiteral("Functional");
            req.status = QStringLiteral("Approved");
            QVERIFY(seed.saveRequirement(QString(), req));

            TestSuite suite;
            suite.id = QStringLiteral("B12-TS-001");
            suite.title = QStringLiteral("Simulation Verification Suite");
            QVERIFY(seed.saveTestSuite(QString(), suite));

            TestCase tc;
            tc.id = QStringLiteral("B12-TC-001");
            tc.suiteId = suite.id;
            tc.title = QStringLiteral("CAN-FD Spoof Rejection Test");
            tc.executionType = QStringLiteral("Manual");
            tc.testLevel = QStringLiteral("System");
            tc.steps.append({1, QStringLiteral("Inject spoofed CAN-FD torque frame"), QStringLiteral("0x120 bad MAC"), QStringLiteral("VCU drops frame and logs DTC")});
            QVERIFY(seed.saveTestCase(QString(), tc));

            TestBuild bld;
            bld.id = QStringLiteral("B12-BLD-001");
            bld.name = QStringLiteral("EVT Bench Rev A");
            bld.status = QStringLiteral("Active");
            bld.hardwareRev = QStringLiteral("PCB-Rev-A");
            bld.firmwareRev = QStringLiteral("fw-1.0.0");
            bld.releaseDate = QStringLiteral("2026-06-01");
            bld.notes = QStringLiteral("Initial EVT cut");
            QVERIFY(seed.saveTestBuild(QString(), bld));

            TestPlan plan;
            plan.id = QStringLiteral("B12-TPLAN-001");
            plan.title = QStringLiteral("EVT Campaign");
            plan.buildIds = {bld.id};
            plan.testCaseIds = {tc.id};
            QVERIFY(seed.saveTestPlan(QString(), plan));

            WorkItem epic;
            epic.id = QStringLiteral("B12-EPIC-001");
            epic.workItemType = QStringLiteral("Epic");
            epic.summary = QStringLiteral("Cybersecurity Hardening Initiative");
            epic.status = QStringLiteral("InProgress");
            epic.startDate = QStringLiteral("2026-06-01");
            epic.dueDate = QStringLiteral("2026-07-15");
            QVERIFY(seed.saveWorkItem(QString(), epic));

            WorkItem cr;
            cr.id = QStringLiteral("B12-CR-001");
            cr.workItemType = QStringLiteral("ChangeRequest");
            cr.changeOrderKind = QStringLiteral("ECR");
            cr.summary = QStringLiteral("Add HSM IC to VCU PCB");
            cr.status = QStringLiteral("Submitted");
            QVERIFY(seed.saveWorkItem(QString(), cr));
            QVERIFY(seed.addLink(cr.id, req.id, QStringLiteral("affects")));
            QVERIFY(seed.addLink(cr.id, bld.id, QStringLiteral("affects")));

            WorkItem def;
            def.id = QStringLiteral("B12-DEF-001");
            def.workItemType = QStringLiteral("Defect");
            def.summary = QStringLiteral("MAC verification stalls on burst frames");
            def.status = QStringLiteral("Triaged");
            def.priority = QStringLiteral("P1-Critical");
            QVERIFY(seed.saveWorkItem(QString(), def));

            Sprint spClosed;
            spClosed.id = QStringLiteral("B12-SP-001");
            spClosed.name = QStringLiteral("Sprint 1 - Closed");
            spClosed.goal = QStringLiteral("Complete EVT bringup");
            spClosed.startDate = QStringLiteral("2026-05-01");
            spClosed.endDate = QStringLiteral("2026-05-15");
            spClosed.status = QStringLiteral("Closed");
            QVERIFY(seed.saveSprint(QString(), spClosed));

            Milestone ms;
            ms.id = QStringLiteral("B12-MS-001");
            ms.title = QStringLiteral("Security Compliance Audit");
            ms.milestoneType = QStringLiteral("Compliance");
            ms.targetDate = QStringLiteral("2026-08-01");
            ms.status = QStringLiteral("Planned");
            QVERIFY(seed.saveMilestone(QString(), ms));

            WikiPage wp;
            wp.relativePath = QStringLiteral("security-arch.md");
            wp.title = QStringLiteral("Security Architecture");
            wp.content = QStringLiteral("# Security Architecture\n\n## HSM Integration\nDetails.\n");
            QVERIFY(seed.saveWikiPage(QString(), wp));
        }

        // 1. MainWindow view headers: RequirementsView 14 cols & TestsView col 11 "Execution Method"
        MainWindow win;
        win.resize(1360, 860);
        win.openWorkspacePath(tmp.path());
        win.show();
        QApplication::processEvents();

        auto* reqView = win.findChild<RequirementsView*>();
        auto* testsView = win.findChild<TestsView*>();
        auto* schedView = win.findChild<ScheduleView*>();
        QVERIFY(reqView != nullptr && testsView != nullptr && schedView != nullptr);

        auto* doorsGrid = reqView->findChild<QTreeWidget*>(QStringLiteral("RequirementsDoorsGrid"));
        QVERIFY(doorsGrid != nullptr);
        QCOMPARE(doorsGrid->columnCount(), 14);
        QCOMPARE(doorsGrid->headerItem()->text(12), QStringLiteral("Spec Level"));
        QCOMPARE(doorsGrid->headerItem()->text(13), QStringLiteral("Requirement Suite"));

        auto* testsTree = testsView->findChild<QTreeWidget*>(QStringLiteral("TestsSpecTree"));
        QVERIFY(testsTree != nullptr);
        QCOMPARE(testsTree->headerItem()->text(11), QStringLiteral("Execution Method"));

        // 2. ArtifactEditorWidget — Requirement: ReqTypeCombo/Desc, ReqSpecLevelCombo/Desc, Security fields
        WorkspaceService ws;
        QVERIFY(ws.openWorkspace(tmp.path()));
        {
            ArtifactEditorWidget reqEd(&ws, QStringLiteral("B12-REQ-001"), false);
            reqEd.resize(900, 640);
            reqEd.show();
            reqEd.setEditMode(true);
            QApplication::processEvents();

            auto* reqTypeCombo = reqEd.findChild<QComboBox*>(QStringLiteral("ReqTypeCombo"));
            auto* reqTypeDesc = reqEd.findChild<QLabel*>(QStringLiteral("ReqTypeDescLabel"));
            auto* reqSpecLvlCombo = reqEd.findChild<QComboBox*>(QStringLiteral("ReqSpecLevelCombo"));
            auto* reqSpecLvlDesc = reqEd.findChild<QLabel*>(QStringLiteral("ReqSpecLevelDescLabel"));
            QVERIFY(reqTypeCombo && reqTypeDesc && reqSpecLvlCombo && reqSpecLvlDesc);

            const int secIdx = reqTypeCombo->findData(QStringLiteral("Security"));
            QVERIFY(secIdx >= 0);
            reqTypeCombo->setCurrentIndex(secIdx);
            QApplication::processEvents();
            QCOMPARE(reqTypeDesc->text(), requirementTypeShortDescription(QStringLiteral("Security")));

            const int hrsIdx = reqSpecLvlCombo->findData(QStringLiteral("HRS"));
            QVERIFY(hrsIdx >= 0);
            reqSpecLvlCombo->setCurrentIndex(hrsIdx);
            QApplication::processEvents();
            QCOMPARE(reqSpecLvlDesc->text(), requirementSpecDocTypeShortDescription(QStringLiteral("HRS")));

            auto* threatEdit = reqEd.findChild<QLineEdit*>(QStringLiteral("DynField_threat_scenario"));
            auto* calCombo = reqEd.findChild<QComboBox*>(QStringLiteral("DynField_cal_level"));
            auto* ctrlEdit = reqEd.findChild<QLineEdit*>(QStringLiteral("DynField_security_control"));
            QVERIFY(threatEdit && calCombo && ctrlEdit);
            threatEdit->setText(QStringLiteral("CAN-FD spoofing attack"));
            calCombo->setCurrentText(QStringLiteral("CAL-3"));
            ctrlEdit->setText(QStringLiteral("SecOC AES-CMAC"));

            QVERIFY(reqEd.saveChanges());
            QApplication::processEvents();

            const auto savedReq = ws.findRequirementById(QStringLiteral("B12-REQ-001"));
            QVERIFY(savedReq.has_value());
            QCOMPARE(savedReq->reqType, QStringLiteral("Security"));
            QCOMPARE(savedReq->specLevel, QStringLiteral("HRS"));
            QCOMPARE(savedReq->typeFields.value(QStringLiteral("threat_scenario")), QStringLiteral("CAN-FD spoofing attack"));
            QCOMPARE(savedReq->typeFields.value(QStringLiteral("cal_level")), QStringLiteral("CAL-3"));
            QCOMPARE(savedReq->typeFields.value(QStringLiteral("security_control")), QStringLiteral("SecOC AES-CMAC"));
        }

        // 3. ArtifactEditorWidget — TestCase: TcExecTypeCombo (SIL/MIL)/Desc, TcLevelCombo/Desc
        {
            ArtifactEditorWidget tcEd(&ws, QStringLiteral("B12-TC-001"), false);
            tcEd.resize(900, 640);
            tcEd.show();
            tcEd.setEditMode(true);
            QApplication::processEvents();

            auto* execCombo = tcEd.findChild<QComboBox*>(QStringLiteral("TcExecTypeCombo"));
            auto* execDesc = tcEd.findChild<QLabel*>(QStringLiteral("TcExecTypeDescLabel"));
            auto* lvlCombo = tcEd.findChild<QComboBox*>(QStringLiteral("TcLevelCombo"));
            auto* lvlDesc = tcEd.findChild<QLabel*>(QStringLiteral("TcLevelDescLabel"));
            QVERIFY(execCombo && execDesc && lvlCombo && lvlDesc);

            // Switch to SIL -> check description & SIL dynamic fields
            const int silIdx = execCombo->findData(QStringLiteral("SIL"));
            QVERIFY(silIdx >= 0);
            execCombo->setCurrentIndex(silIdx);
            QApplication::processEvents();
            QCOMPARE(execDesc->text(), testExecutionTypeShortDescription(QStringLiteral("SIL")));
            QVERIFY(tcEd.findChild<QLineEdit*>(QStringLiteral("DynField_sil_binary")) != nullptr);
            QVERIFY(tcEd.findChild<QLineEdit*>(QStringLiteral("DynField_sim_environment")) != nullptr);
            QVERIFY(tcEd.findChild<QLineEdit*>(QStringLiteral("DynField_fault_injection")) != nullptr);

            // Switch to MIL + Integration level -> populate & save
            const int milIdx = execCombo->findData(QStringLiteral("MIL"));
            QVERIFY(milIdx >= 0);
            execCombo->setCurrentIndex(milIdx);
            const int intIdx = lvlCombo->findData(QStringLiteral("Integration"));
            QVERIFY(intIdx >= 0);
            lvlCombo->setCurrentIndex(intIdx);
            QApplication::processEvents();
            QCOMPARE(execDesc->text(), testExecutionTypeShortDescription(QStringLiteral("MIL")));
            QCOMPARE(lvlDesc->text(), testLevelShortDescription(QStringLiteral("Integration")));

            auto* modelEdit = tcEd.findChild<QLineEdit*>(QStringLiteral("DynField_model_ref"));
            auto* simToolEdit = tcEd.findChild<QLineEdit*>(QStringLiteral("DynField_sim_tool"));
            auto* solverEdit = tcEd.findChild<QLineEdit*>(QStringLiteral("DynField_solver_config"));
            QVERIFY(modelEdit && simToolEdit && solverEdit);
            modelEdit->setText(QStringLiteral("models/vcu_sec_v2.slx"));
            simToolEdit->setText(QStringLiteral("Simulink R2025a"));
            solverEdit->setText(QStringLiteral("ode4 dt=1ms"));

            QVERIFY(tcEd.saveChanges());
            QApplication::processEvents();

            const auto savedTc = ws.findTestCaseById(QStringLiteral("B12-TC-001"));
            QVERIFY(savedTc.has_value());
            QCOMPARE(savedTc->executionType, QStringLiteral("MIL"));
            QCOMPARE(savedTc->testLevel, QStringLiteral("Integration"));
            QCOMPARE(savedTc->typeFields.value(QStringLiteral("model_ref")), QStringLiteral("models/vcu_sec_v2.slx"));
            QCOMPARE(savedTc->typeFields.value(QStringLiteral("solver_config")), QStringLiteral("ode4 dt=1ms"));
        }

        // 4. ArtifactEditorWidget — WorkItem ChangeRequest (WiChangeOrderKindCombo & CrAffectedArtifactsBox)
        {
            ArtifactEditorWidget crEd(&ws, QStringLiteral("B12-CR-001"), false);
            crEd.resize(900, 640);
            crEd.show();
            crEd.setEditMode(true);
            QApplication::processEvents();

            auto* kindCombo = crEd.findChild<QComboBox*>(QStringLiteral("WiChangeOrderKindCombo"));
            auto* kindDesc = crEd.findChild<QLabel*>(QStringLiteral("WiChangeOrderKindDescLabel"));
            auto* affectedBox = crEd.findChild<QGroupBox*>(QStringLiteral("CrAffectedArtifactsBox"));
            auto* affectedTree = crEd.findChild<QTreeWidget*>(QStringLiteral("CrAffectedArtifactsTree"));
            QVERIFY(kindCombo && kindDesc && affectedBox && affectedTree);

            QCOMPARE(affectedTree->topLevelItemCount(), 2); // B12-REQ-001 & B12-BLD-001
            const int ecoIdx = kindCombo->findData(QStringLiteral("ECO"));
            QVERIFY(ecoIdx >= 0);
            kindCombo->setCurrentIndex(ecoIdx);
            QApplication::processEvents();
            QCOMPARE(kindDesc->text(), workItemChangeOrderKindShortDescription(QStringLiteral("ECO")));

            const int ecnIdx = kindCombo->findData(QStringLiteral("ECN"));
            QVERIFY(ecnIdx >= 0);
            kindCombo->setCurrentIndex(ecnIdx);
            QApplication::processEvents();
            QCOMPARE(kindDesc->text(), workItemChangeOrderKindShortDescription(QStringLiteral("ECN")));

            QVERIFY(crEd.saveChanges());
            QApplication::processEvents();
            const auto savedCr = ws.findWorkItemById(QStringLiteral("B12-CR-001"));
            QVERIFY(savedCr.has_value());
            QCOMPARE(savedCr->changeOrderKind, QStringLiteral("ECN"));
        }

        // 5. ArtifactEditorWidget — WorkItem Defect (DefectCorrectiveActionsBox + BtnNewCorrectiveAction)
        {
            ArtifactEditorWidget defEd(&ws, QStringLiteral("B12-DEF-001"), false);
            defEd.resize(900, 640);
            defEd.show();
            defEd.setEditMode(true);
            QApplication::processEvents();

            auto* capaBox = defEd.findChild<QGroupBox*>(QStringLiteral("DefectCorrectiveActionsBox"));
            auto* capaTree = defEd.findChild<QTreeWidget*>(QStringLiteral("DefectCorrectiveActionsTree"));
            auto* btnNewCapa = defEd.findChild<QPushButton*>(QStringLiteral("BtnNewCorrectiveAction"));
            QVERIFY(capaBox && capaTree && btnNewCapa);
            QCOMPARE(capaTree->topLevelItemCount(), 0);

            // Clicking BtnNewCorrectiveAction opens modal dialog -> accept via QTimer
            QTimer::singleShot(40, [&]() {
                if (auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                    auto* bb = dlg->findChild<QDialogButtonBox*>();
                    if (bb && bb->button(QDialogButtonBox::Ok)) {
                        bb->button(QDialogButtonBox::Ok)->click();
                    } else {
                        dlg->accept();
                    }
                }
            });
            btnNewCapa->click();
            QApplication::processEvents();

            QCOMPARE(capaTree->topLevelItemCount(), 1);
            const QString newTaskId = capaTree->topLevelItem(0)->text(0);
            QVERIFY(newTaskId.startsWith(QStringLiteral("B12-TASK-")));
            const auto createdTask = ws.findWorkItemById(newTaskId);
            QVERIFY(createdTask.has_value());
            QCOMPARE(createdTask->workItemType, QStringLiteral("Task"));
            const auto taskLinks = ws.index().outgoingLinks(newTaskId);
            QCOMPARE(taskLinks.size(), 1);
            QCOMPARE(taskLinks.first().targetId, QStringLiteral("B12-DEF-001"));
            QCOMPARE(taskLinks.first().relation, QStringLiteral("resolves"));
        }

        // 6. ArtifactEditorWidget — First-class TestBuild editor
        {
            ArtifactEditorWidget tbEd(&ws, QStringLiteral("B12-BLD-001"), false);
            tbEd.resize(900, 640);
            tbEd.show();
            tbEd.setEditMode(true);
            QApplication::processEvents();

            auto* nameEdit = tbEd.findChild<QLineEdit*>(QStringLiteral("TbNameEdit"));
            auto* statusCombo = tbEd.findChild<QComboBox*>(QStringLiteral("TbStatusCombo"));
            auto* hwEdit = tbEd.findChild<QLineEdit*>(QStringLiteral("TbHwRevEdit"));
            auto* fwEdit = tbEd.findChild<QLineEdit*>(QStringLiteral("TbFwRevEdit"));
            auto* notesEdit = tbEd.findChild<QTextEdit*>(QStringLiteral("TbNotesEdit"));
            QVERIFY(nameEdit && statusCombo && hwEdit && fwEdit && notesEdit);
            QCOMPARE(nameEdit->text(), QStringLiteral("EVT Bench Rev A"));

            nameEdit->setText(QStringLiteral("DVT Qualification Rev B"));
            statusCombo->setCurrentText(QStringLiteral("Frozen"));
            hwEdit->setText(QStringLiteral("PCB-Rev-B2"));
            fwEdit->setText(QStringLiteral("fw-2.1.0-signed"));
            notesEdit->setPlainText(QStringLiteral("Frozen after HSM sign-off"));

            QVERIFY(tbEd.saveChanges());
            QApplication::processEvents();

            const auto savedBld = ws.findTestBuildById(QStringLiteral("B12-BLD-001"));
            QVERIFY(savedBld.has_value());
            QCOMPARE(savedBld->name, QStringLiteral("DVT Qualification Rev B"));
            QCOMPARE(savedBld->status, QStringLiteral("Frozen"));
            QCOMPARE(savedBld->hardwareRev, QStringLiteral("PCB-Rev-B2"));
            QCOMPARE(savedBld->firmwareRev, QStringLiteral("fw-2.1.0-signed"));
            QCOMPARE(savedBld->notes, QStringLiteral("Frozen after HSM sign-off"));
        }

        // 7. SettingsDialog Schedule/Milestones isolation (no collision with tasks/hierarchy_column) & ScheduleView Closed Sprint
        {
            AppSettings::setTasksHierarchyColumn(QStringLiteral("id"));
            AppSettings::setTasksFlatList(true);

            SettingsDialog dlg(&win);
            QObject::connect(&dlg, &SettingsDialog::settingsApplied, &win, &MainWindow::applyAllSettings);

            auto* schedHier = dlg.findChild<QComboBox*>(QStringLiteral("ScheduleHierColCombo"));
            auto* schedFlat = dlg.findChild<QCheckBox*>(QStringLiteral("ScheduleFlatListCheck"));
            auto* msHier = dlg.findChild<QComboBox*>(QStringLiteral("MilestonesHierColCombo"));
            auto* msFlat = dlg.findChild<QCheckBox*>(QStringLiteral("MilestonesFlatListCheck"));
            QVERIFY(schedHier && schedFlat && msHier && msFlat);

            // Verify dead Tests checkboxes are absent
            for (auto* cb : dlg.findChildren<QCheckBox*>()) {
                QVERIFY2(!cb->text().contains(QStringLiteral("Bold Test Suite")), qPrintable(cb->text()));
            }

            schedHier->setCurrentIndex(schedHier->findData(QStringLiteral("title")));
            schedFlat->setChecked(false);
            msHier->setCurrentIndex(msHier->findData(QStringLiteral("id")));
            msFlat->setChecked(true);

            auto* okBtn = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            QVERIFY(okBtn != nullptr);
            okBtn->click();
            QApplication::processEvents();

            QCOMPARE(AppSettings::scheduleHierarchyColumn(), QStringLiteral("title"));
            QVERIFY(!AppSettings::scheduleFlatList());
            QCOMPARE(AppSettings::milestonesHierarchyColumn(), QStringLiteral("id"));
            QVERIFY(AppSettings::milestonesFlatList());
            // Tasks settings remain completely isolated (zero collision!)
            QCOMPARE(AppSettings::tasksHierarchyColumn(), QStringLiteral("id"));
            QVERIFY(AppSettings::tasksFlatList());

            // Switch to Schedule Gantt and verify Closed Sprint renders cleanly
            auto* actGantt = win.findChild<QAction*>(QStringLiteral("ActionModule_Gantt"));
            QVERIFY(actGantt != nullptr);
            actGantt->trigger();
            QApplication::processEvents();

            bool foundClosedSprint = false;
            for (auto* trw : schedView->findChildren<QTreeWidget*>()) {
                for (QTreeWidgetItemIterator it(trw); *it; ++it) {
                    if ((*it)->text(0) == QLatin1String("B12-SP-001") ||
                        (*it)->text(1).contains(QStringLiteral("Sprint 1 - Closed"))) {
                        foundClosedSprint = true;
                        break;
                    }
                }
            }
            QVERIFY(foundClosedSprint);
        }

        // 8. OutlineDock CRUD parity signals across Milestones, Sprints, Wiki, and Tasks
        {
            OutlineDock outline(&ws);
            outline.resize(300, 420);
            outline.show();
            QApplication::processEvents();

            auto* oTree = outline.findChild<QTreeWidget*>(QStringLiteral("OutlineTree"));
            QVERIFY(oTree != nullptr);

            auto triggerOutlineCtx = [&](const QString& targetKind, const QString& actionTextSubstr,
                                         const QString& idSubstr = {}) -> bool {
                QTreeWidgetItem* found = nullptr;
                for (QTreeWidgetItemIterator it(oTree); *it; ++it) {
                    if ((*it)->data(0, Qt::UserRole + 1).toString() == targetKind) {
                        if (!idSubstr.isEmpty() && !(*it)->data(0, Qt::UserRole + 2).toString().contains(idSubstr)) {
                            continue;
                        }
                        found = *it;
                        break;
                    }
                }
                if (!found) return false;
                for (auto* p = found->parent(); p; p = p->parent()) p->setExpanded(true);
                oTree->scrollToItem(found);
                QApplication::processEvents();
                const QPoint pos = oTree->visualItemRect(found).center();
                bool triggered = false;
                QTimer::singleShot(30, [&]() {
                    QMenu* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
                    if (!menu) {
                        for (auto* w : QApplication::topLevelWidgets()) {
                            if (auto* m = qobject_cast<QMenu*>(w); m && m->isVisible()) {
                                menu = m;
                                break;
                            }
                        }
                    }
                    if (!menu) return;
                    for (auto* act : menu->actions()) {
                        if (act->text().contains(actionTextSubstr)) {
                            act->trigger();
                            triggered = true;
                            break;
                        }
                    }
                    menu->close();
                });
                emit oTree->customContextMenuRequested(pos);
                QApplication::processEvents();
                return triggered;
            };

            // Milestones: requestEditMilestone & requestDeleteMilestone
            outline.setContext(QString(), ModuleKind::Milestones, true);
            QApplication::processEvents();
            QSignalSpy editMsSpy(&outline, &OutlineDock::requestEditMilestone);
            QSignalSpy delMsSpy(&outline, &OutlineDock::requestDeleteMilestone);
            QVERIFY(triggerOutlineCtx(QStringLiteral("milestone"), QStringLiteral("Edit Milestone")));
            QCOMPARE(editMsSpy.count(), 1);
            QCOMPARE(editMsSpy.first().first().toString(), QStringLiteral("B12-MS-001"));
            QVERIFY(triggerOutlineCtx(QStringLiteral("milestone"), QStringLiteral("Delete")));
            QCOMPARE(delMsSpy.count(), 1);
            QCOMPARE(delMsSpy.first().first().toString(), QStringLiteral("B12-MS-001"));

            // Sprints: requestDeleteSprint
            outline.setContext(QString(), ModuleKind::Sprints, true);
            QApplication::processEvents();
            QSignalSpy delSpSpy(&outline, &OutlineDock::requestDeleteSprint);
            QVERIFY(triggerOutlineCtx(QStringLiteral("sprint"), QStringLiteral("Delete Sprint")));
            QCOMPARE(delSpSpy.count(), 1);
            QCOMPARE(delSpSpy.first().first().toString(), QStringLiteral("B12-SP-001"));

            // Wiki: requestEditWikiPage & requestDeleteWikiPage
            outline.setContext(QString(), ModuleKind::Wiki, true);
            QApplication::processEvents();
            QSignalSpy editWikiSpy(&outline, &OutlineDock::requestEditWikiPage);
            QSignalSpy delWikiSpy(&outline, &OutlineDock::requestDeleteWikiPage);
            QVERIFY(triggerOutlineCtx(QStringLiteral("wiki_page"), QStringLiteral("Edit Page"), QStringLiteral("security-arch.md")));
            QCOMPARE(editWikiSpy.count(), 1);
            QVERIFY(editWikiSpy.first().first().toString().contains(QStringLiteral("security-arch.md")));
            QVERIFY(triggerOutlineCtx(QStringLiteral("wiki_page"), QStringLiteral("Delete"), QStringLiteral("security-arch.md")));
            QCOMPARE(delWikiSpy.count(), 1);
            QVERIFY(delWikiSpy.first().first().toString().contains(QStringLiteral("security-arch.md")));

            // Tasks: requestNewChildWorkItem & requestDeleteWorkItem on Epic node
            outline.setContext(QString(), ModuleKind::Tasks, true);
            QApplication::processEvents();
            QSignalSpy childWiSpy(&outline, &OutlineDock::requestNewChildWorkItem);
            QSignalSpy delWiSpy(&outline, &OutlineDock::requestDeleteWorkItem);
            QVERIFY(triggerOutlineCtx(QStringLiteral("tasks_epic"), QStringLiteral("Add Child Work Item")));
            QCOMPARE(childWiSpy.count(), 1);
            QCOMPARE(childWiSpy.first().first().toString(), QStringLiteral("B12-EPIC-001"));
            QVERIFY(triggerOutlineCtx(QStringLiteral("tasks_epic"), QStringLiteral("Delete")));
            QCOMPARE(delWiSpy.count(), 1);
            QCOMPARE(delWiSpy.first().first().toString(), QStringLiteral("B12-EPIC-001"));
        }

        QSettings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM")).clear();
        AppSettings::resetToDefaults();
    }
};

QTEST_MAIN(TestGuiWorkflows)
#include "test_gui_workflows.moc"
