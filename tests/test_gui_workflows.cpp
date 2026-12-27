#include <QtTest/QtTest>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalSpy>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextEdit>
#include <QToolBar>
#include <QTreeWidget>

#include "core/service/WorkspaceService.h"
#include "ui/MainWindow.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/TraceabilityGraphWidget.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/editors/ArtifactEditorWidget.h"
#include "ui/views/DashboardView.h"
#include "ui/views/FmeaView.h"
#include "ui/views/RequirementsView.h"
#include "ui/views/TasksView.h"
#include "ui/views/TestsView.h"
#include "ui/views/TraceabilityView.h"

using namespace plm;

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

            TestPlan plan;
            plan.id = QStringLiteral("SYS-TPLAN-001");
            plan.title = QStringLiteral("Prototype Qualification Plan");
            plan.builds.append({QStringLiteral("BUILD-01"), QStringLiteral("Proto v0.1"), QStringLiteral("2026-12-24"), QStringLiteral("Rev A"), QStringLiteral("0.1.0"), {}});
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

        // 4. Verify FmeaView hierarchical tree rolls up Firmware DFMEA -> Component -> Failure Mode
        auto* fmeaView = win.findChild<FmeaView*>();
        QVERIFY(fmeaView != nullptr);
        fmeaView->setProject(QString());
        auto* fmeaTree = fmeaView->findChild<QTreeWidget*>();
        QVERIFY(fmeaTree != nullptr);
        QCOMPARE(fmeaTree->topLevelItemCount(), 1); // Worksheet FW-FMEA-001
        QCOMPARE(fmeaTree->topLevelItem(0)->childCount(), 1); // Component ADC Interrupt
        QCOMPARE(fmeaTree->topLevelItem(0)->child(0)->childCount(), 1); // FW-FM-001

        // 5. Verify Dedicated ArtifactEditorWidget opens as tabs in MainWindow for all 4 artifact types
        emit tasksView->requestOpenArtifactEditor(QStringLiteral("FW-TASK-001"));
        emit reqView->requestOpenArtifactEditor(QStringLiteral("FW-REQ-001"));
        emit fmeaView->requestOpenArtifactEditor(QStringLiteral("FW-FM-001"));
        auto* testsView = win.findChild<TestsView*>();
        QVERIFY(testsView != nullptr);
        testsView->setProject(QString());
        emit testsView->requestOpenArtifactEditor(QStringLiteral("FW-TC-001"));
        QApplication::processEvents();

        auto* centralTabs = qobject_cast<QTabWidget*>(win.centralWidget());
        QVERIFY(centralTabs != nullptr);
        QCOMPARE(centralTabs->count(), 5); // Tab 0 (Browser) + 4 dedicated artifact editor tabs

        const QString dumpDir = qEnvironmentVariable("PLM_DUMP_SCREENSHOTS");
        if (!dumpDir.isEmpty()) {
            QDir().mkpath(dumpDir);
            inspector->hide();
            centralTabs->setCurrentIndex(0);
            auto* stack = qobject_cast<QStackedWidget*>(centralTabs->widget(0));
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
                // Also capture Tasks sub-tabs
                stack->setCurrentIndex(3);
                if (auto* wTabs = tasksView->findChild<QTabWidget*>()) {
                    for (int t = 0; t < wTabs->count(); ++t) {
                        wTabs->setCurrentIndex(t);
                        QApplication::processEvents();
                        win.grab().save(dumpDir + QStringLiteral("/03_tasks_tab%1.png").arg(t));
                    }
                }
            }
            // Capture Task editor & TestCase editor
            centralTabs->setCurrentIndex(1);
            QApplication::processEvents();
            win.grab().save(dumpDir + QStringLiteral("/08_editor_task.png"));
            centralTabs->setCurrentIndex(4);
            QApplication::processEvents();
            win.grab().save(dumpDir + QStringLiteral("/09_editor_testcase.png"));

            // Capture Structured Side Inspector open on Requirements view
            centralTabs->setCurrentIndex(0);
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
        QVERIFY(AppSettings::editorReadOnlyDefault());
        QCOMPARE(AppSettings::reqHierarchyColumn(), QStringLiteral("id"));
        QCOMPARE(AppSettings::tasksHierarchyColumn(), QStringLiteral("id"));
        QCOMPARE(AppSettings::fmeaHierarchyColumn(), QStringLiteral("id"));
        QCOMPARE(AppSettings::testsHierarchyColumn(), QStringLiteral("id"));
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
        AppSettings::setReqHierarchyColumn(QStringLiteral("title"));
        AppSettings::setReqBoldHeadings(false);
        AppSettings::setTasksBoldParents(false);
        AppSettings::setFmeaBoldHeaders(false);
        AppSettings::setTestsBoldSuites(false);
        win.applyAllSettings();
        QCOMPARE(doorsGrid->treePosition(), 1);
        QVERIFY(!AppSettings::reqBoldHeadings());

        // Test Restore Defaults + OK
        auto* restoreBtn = buttonBox->button(QDialogButtonBox::RestoreDefaults);
        QVERIFY(restoreBtn != nullptr);
        restoreBtn->click();
        okBtn->click();
        QCOMPARE(AppSettings::reqDisplayMode(), QStringLiteral("statement"));
        QCOMPARE(AppSettings::reqHierarchyColumn(), QStringLiteral("id"));
        QCOMPARE(doorsGrid->treePosition(), 0);
        QVERIFY(AppSettings::reqBoldHeadings());
        QVERIFY(AppSettings::tasksBoldParents());
        QVERIFY(AppSettings::fmeaBoldHeaders());
        QVERIFY(AppSettings::testsBoldSuites());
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
        // 1. Verify FMEA Risk Matrix (S x O)
        // -----------------------------------------------------------------
        auto* fmeaTabs = fmeaView->findChild<QTabWidget*>();
        QVERIFY(fmeaTabs != nullptr);
        QCOMPARE(fmeaTabs->count(), 2);
        QCOMPARE(fmeaTabs->tabText(0), QStringLiteral("Failure Modes (Table)"));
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
        auto* fmeaTree = fmeaView->findChild<QTreeWidget*>();
        auto* specTree = testsView->findChild<QTreeWidget*>(QStringLiteral("TestsSpecTree"));
        QVERIFY(doorsGrid && taskTree && fmeaTree && specTree);

        // Hierarchical defaults
        QVERIFY(doorsGrid->rootIsDecorated());
        QCOMPARE(doorsGrid->topLevelItemCount(), 1);
        QVERIFY(taskTree->rootIsDecorated());
        QCOMPARE(taskTree->topLevelItemCount(), 1);
        QVERIFY(fmeaTree->rootIsDecorated());
        QCOMPARE(fmeaTree->topLevelItemCount(), 1); // 1 worksheet
        QVERIFY(specTree->rootIsDecorated());
        QCOMPARE(specTree->topLevelItemCount(), 1); // 1 suite

        // Toggle all 4 flat checkboxes in SettingsDialog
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
            QCOMPARE(flatChecksFound, 4);
            auto* bb = dlg.findChild<QDialogButtonBox*>();
            QVERIFY(bb != nullptr);
            QVERIFY(bb->button(QDialogButtonBox::Ok) != nullptr);
            bb->button(QDialogButtonBox::Ok)->click();
            QApplication::processEvents();

            QVERIFY(AppSettings::reqFlatList());
            QVERIFY(AppSettings::tasksFlatList());
            QVERIFY(AppSettings::fmeaFlatList());
            QVERIFY(AppSettings::testsFlatList());

            QVERIFY(!doorsGrid->rootIsDecorated());
            QCOMPARE(doorsGrid->topLevelItemCount(), 2);
            QVERIFY(!taskTree->rootIsDecorated());
            QCOMPARE(taskTree->topLevelItemCount(), 2);
            QVERIFY(!fmeaTree->rootIsDecorated());
            QCOMPARE(fmeaTree->topLevelItemCount(), 2); // 2 FMEA items directly!
            QVERIFY2(!specTree->rootIsDecorated(),
                     qPrintable(QStringLiteral("specTree obj=%1 topCount=%2 flat=%3")
                                    .arg(specTree->objectName())
                                    .arg(specTree->topLevelItemCount())
                                    .arg(AppSettings::testsFlatList())));
            QCOMPARE(specTree->topLevelItemCount(), 1); // 1 TestCase directly (no suite node)
            QCOMPARE(specTree->topLevelItem(0)->text(0), QStringLiteral("PLM-TC-001"));

            // Restore defaults resets flat mode back to hierarchical
            bb->button(QDialogButtonBox::RestoreDefaults)->click();
            bb->button(QDialogButtonBox::Ok)->click();
            QApplication::processEvents();
            QVERIFY(!AppSettings::reqFlatList());
            QVERIFY(doorsGrid->rootIsDecorated());
            QCOMPARE(doorsGrid->topLevelItemCount(), 1);
            QCOMPARE(fmeaTree->topLevelItemCount(), 1);
        }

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

        // Verify TestsView dynamic field combo syncs across its 4 flat tabs
        auto* testsTabs = testsView->findChild<QTabWidget*>();
        QVERIFY(testsTabs != nullptr);
        QCOMPARE(testsTabs->count(), 4);
        QComboBox* testsFieldCombo = nullptr;
        for (auto* cb : testsView->findChildren<QComboBox*>()) {
            if (cb->findData(-1) >= 0) {
                testsFieldCombo = cb;
                break;
            }
        }
        QVERIFY(testsFieldCombo != nullptr);
        testsTabs->setCurrentIndex(0); // Test Cases: All Visible + 7 default visible cols (incl. Type & Tags)
        QApplication::processEvents();
        QCOMPARE(testsFieldCombo->count(), 8);
        testsTabs->setCurrentIndex(1); // Run Tests: All Visible + 3 cols on m_execTree
        QApplication::processEvents();
        QCOMPARE(testsFieldCombo->count(), 4);
        // Verify Run Tests left sidebar splitter resizes freely both narrower and wider
        auto* runSplit = testsView->findChild<QSplitter*>(QStringLiteral("TestsRunSplitter"));
        QVERIFY(runSplit != nullptr);
        const int totalW = runSplit->width();
        if (totalW >= 700) {
            runSplit->setSizes({200, totalW - 200});
            QApplication::processEvents();
            QVERIFY2(runSplit->sizes().value(0) <= 220,
                     qPrintable(QStringLiteral("Left sidebar failed to shrink: %1").arg(runSplit->sizes().value(0))));
            runSplit->setSizes({440, totalW - 440});
            QApplication::processEvents();
            QVERIFY2(runSplit->sizes().value(0) >= 420,
                     qPrintable(QStringLiteral("Left sidebar failed to expand: %1").arg(runSplit->sizes().value(0))));
        }
        testsTabs->setCurrentIndex(2); // Test Plans: All Visible + 6 default visible cols
        QApplication::processEvents();
        QCOMPARE(testsFieldCombo->count(), 7);
        testsTabs->setCurrentIndex(3); // Execution History: All Visible + 8 default visible cols
        QApplication::processEvents();
        QCOMPARE(testsFieldCombo->count(), 9);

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

        // 1. Switch to TraceabilityView via toolbar action and verify graph loads cleanly
        auto* traceView = win.findChild<TraceabilityView*>();
        QVERIFY(traceView != nullptr);
        auto* navBar = win.findChild<QToolBar*>(QStringLiteral("MainToolBar"));
        QVERIFY(navBar != nullptr);
        QAction* traceAct = nullptr;
        for (auto* act : navBar->actions()) {
            if (act->text().contains(QStringLiteral("Traceability"))) {
                traceAct = act;
                break;
            }
        }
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
        QTableWidget* revTable = nullptr;
        QTableWidget* changesTable = nullptr;
        QStringList diag;
        for (auto* tw : histWidget->findChildren<QTableWidget*>()) {
            diag << QStringLiteral("cols=%1 rows=%2").arg(tw->columnCount()).arg(tw->rowCount());
            if (tw->columnCount() == 5 && !revTable) {
                revTable = tw;
            } else if (tw->columnCount() == 3 && !changesTable &&
                       tw->horizontalHeaderItem(1) &&
                       tw->horizontalHeaderItem(1)->text().contains(QStringLiteral("Before"))) {
                changesTable = tw;
            }
        }
        QVERIFY(revTable != nullptr);
        QVERIFY(changesTable != nullptr);
        QVERIFY2(revTable->rowCount() >= 2,
                 qPrintable(QStringLiteral("Expected >= 2 revisions, got %1 (tables: %2)")
                                .arg(revTable->rowCount())
                                .arg(diag.join(QStringLiteral("; ")))));
        revTable->selectRow(0); // newest revision
        QApplication::processEvents();

        QStringList changedFields;
        for (int r = 0; r < changesTable->rowCount(); ++r) {
            if (auto* it = changesTable->item(r, 0)) changedFields << it->text();
        }
        QVERIFY2(changedFields.contains(QStringLiteral("Title")),
                 qPrintable(QStringLiteral("Changed fields: %1").arg(changedFields.join(QStringLiteral(", ")))));
        QVERIFY2(changedFields.contains(QStringLiteral("Statement")),
                 qPrintable(QStringLiteral("Changed fields: %1").arg(changedFields.join(QStringLiteral(", ")))));

        // 3b. Verify TRC-REQ-001 Traceability tab uses Dashboard-style QTabWidget (All + per-category tabs),
        // deduplicates mirror links & formats Wiki display IDs cleanly
        reqEditor->showTraceabilityTab();
        QApplication::processEvents();
        auto* reqLinkTabs = reqEditor->findChild<QTabWidget*>(QStringLiteral("ArtifactLinkCategoryTabs"));
        QVERIFY(reqLinkTabs != nullptr);
        QVERIFY(reqEditor->findChild<QComboBox*>(QStringLiteral("ArtifactTraceViewModeCombo")) == nullptr);
        QVERIFY(reqEditor->findChild<TraceabilityGraphWidget*>(QStringLiteral("ArtifactLocalGraph")) == nullptr);
        QCOMPARE(reqLinkTabs->count(), 3); // All (2) | Verified By (1) | Referenced By (1)
        QCOMPARE(reqLinkTabs->tabText(0), QStringLiteral("All (2)"));

        auto* reqAllTable = reqLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_all"));
        QVERIFY(reqAllTable != nullptr);
        QCOMPARE(reqAllTable->property("categoryKey").toString(), QStringLiteral("all"));
        QCOMPARE(reqAllTable->columnCount(), 6);
        QCOMPARE(reqAllTable->rowCount(), 2);
        QCOMPARE(reqAllTable->horizontalHeader()->stretchLastSection(), true);
        for (int c = 0; c < reqAllTable->columnCount(); ++c) {
            QCOMPARE(reqAllTable->horizontalHeader()->sectionResizeMode(c), QHeaderView::Interactive);
        }

        auto* verifiedByTable = reqLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_verified_by"));
        QVERIFY(verifiedByTable != nullptr);
        QCOMPARE(verifiedByTable->property("categoryKey").toString(), QStringLiteral("verified_by"));
        QCOMPARE(verifiedByTable->columnCount(), 5);
        QCOMPARE(verifiedByTable->rowCount(), 1); // Mirror deduplication: outgoing verified_by + incoming verifies -> 1 row!
        QCOMPARE(verifiedByTable->horizontalHeader()->stretchLastSection(), true);
        for (int c = 0; c < verifiedByTable->columnCount(); ++c) {
            QCOMPARE(verifiedByTable->horizontalHeader()->sectionResizeMode(c), QHeaderView::Interactive);
        }
        QCOMPARE(verifiedByTable->item(0, 1)->text(), QStringLiteral("TRC-TC-001"));

        auto* refByTable = reqLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_referenced_by"));
        QVERIFY(refByTable != nullptr);
        QCOMPARE(refByTable->property("categoryKey").toString(), QStringLiteral("referenced_by"));
        QCOMPARE(refByTable->columnCount(), 5);
        QCOMPARE(refByTable->rowCount(), 1);
        QCOMPARE(refByTable->item(0, 1)->text(), QStringLiteral("DAQ-WIKI:index"));
        QCOMPARE(refByTable->item(0, 1)->data(Qt::UserRole).toString(), QStringLiteral("subprojects/daq/WIKI:index.md"));

        // 4. Open linked TestCase TRC-TC-001 and verify Dashboard-style QTabWidget tables + Suspect Diff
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
        QCOMPARE(tcLinkTabs->count(), 2); // All (1) | Verifies (1 ⚠) — Mirror deduplication!
        QCOMPARE(tcLinkTabs->tabText(0), QStringLiteral("All (1)"));
        QVERIFY2(tcLinkTabs->tabText(1).contains(QStringLiteral("Verifies")),
                 qPrintable(tcLinkTabs->tabText(1)));
        QVERIFY2(tcLinkTabs->tabText(1).contains(QStringLiteral("⚠")),
                 qPrintable(tcLinkTabs->tabText(1)));

        auto* tcAllTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_all"));
        QVERIFY(tcAllTable != nullptr);
        QCOMPARE(tcAllTable->property("categoryKey").toString(), QStringLiteral("all"));
        QCOMPARE(tcAllTable->columnCount(), 6);
        QCOMPARE(tcAllTable->rowCount(), 1);
        QCOMPARE(tcAllTable->horizontalHeader()->stretchLastSection(), true);
        for (int c = 0; c < tcAllTable->columnCount(); ++c) {
            QCOMPARE(tcAllTable->horizontalHeader()->sectionResizeMode(c), QHeaderView::Interactive);
        }
        QVERIFY2(tcAllTable->item(0, 0)->text().contains(QStringLiteral("Verifies")),
                 qPrintable(tcAllTable->item(0, 0)->text()));
        QCOMPARE(tcAllTable->item(0, 2)->text(), QStringLiteral("TRC-REQ-001"));
        QVERIFY(tcAllTable->item(0, 5)->text().contains(QStringLiteral("Suspect")));

        // Switch to the dedicated "Verifies" category tab
        tcLinkTabs->setCurrentIndex(1);
        QApplication::processEvents();

        auto* verifiesTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_verifies"));
        QVERIFY(verifiesTable != nullptr);
        QCOMPARE(verifiesTable->property("categoryKey").toString(), QStringLiteral("verifies"));
        QCOMPARE(verifiesTable->columnCount(), 5);
        QCOMPARE(verifiesTable->rowCount(), 1);
        QCOMPARE(verifiesTable->horizontalHeader()->stretchLastSection(), true);
        for (int c = 0; c < verifiesTable->columnCount(); ++c) {
            QCOMPARE(verifiesTable->horizontalHeader()->sectionResizeMode(c), QHeaderView::Interactive);
        }

        QCOMPARE(verifiesTable->item(0, 1)->text(), QStringLiteral("TRC-REQ-001"));
        QVERIFY(verifiesTable->item(0, 4)->text().contains(QStringLiteral("Suspect")));

        // Verify TitleFirst vs IdFirst display mode toggle via Options menu actions (and active tab preservation!)
        auto* actIdFirst = tcEditor->findChild<QAction*>(QStringLiteral("ArtifactTraceLabelIdFirstAction"));
        auto* actTitleFirst = tcEditor->findChild<QAction*>(QStringLiteral("ArtifactTraceLabelTitleFirstAction"));
        QVERIFY(actIdFirst != nullptr);
        QVERIFY(actTitleFirst != nullptr);
        QVERIFY(!verifiesTable->item(0, 0)->text().startsWith(QStringLiteral("TRC-REQ-001 —")));
        actIdFirst->trigger();
        QApplication::processEvents();
        QCOMPARE(tcLinkTabs->currentIndex(), 1); // Active "Verifies" tab preserved across rebuild!
        verifiesTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_verifies"));
        QVERIFY(verifiesTable != nullptr);
        QVERIFY2(verifiesTable->item(0, 0)->text().startsWith(QStringLiteral("TRC-REQ-001 —")),
                 qPrintable(verifiesTable->item(0, 0)->text()));
        actTitleFirst->trigger();
        QApplication::processEvents();
        QCOMPARE(tcLinkTabs->currentIndex(), 1);
        verifiesTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_verifies"));
        QVERIFY(verifiesTable != nullptr);

        // Select the suspect row -> contextual bottom drawer auto-opens with embedded HistoryDiffWidget
        verifiesTable->selectRow(0);
        verifiesTable->setCurrentCell(0, 0);
        QApplication::processEvents();
        QVERIFY(!detailPanel->isHidden());
        QVERIFY(!clearSuspectBtn->isHidden());

        auto* suspectDiff = tcEditor->findChild<HistoryDiffWidget*>(QStringLiteral("ArtifactSuspectDiffWidget"));
        QVERIFY(suspectDiff != nullptr);
        QTableWidget* netChangesTable = nullptr;
        for (auto* tw : suspectDiff->findChildren<QTableWidget*>()) {
            if (tw->columnCount() == 3 && tw->horizontalHeaderItem(1) &&
                tw->horizontalHeaderItem(1)->text().contains(QStringLiteral("Verification"))) {
                netChangesTable = tw;
                break;
            }
        }
        QVERIFY(netChangesTable != nullptr);
        QStringList suspectFields;
        for (int r = 0; r < netChangesTable->rowCount(); ++r) {
            if (auto* it = netChangesTable->item(r, 0)) suspectFields << it->text();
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
        QCOMPARE(tcLinkTabs->currentIndex(), 1);
        QVERIFY(!tcLinkTabs->tabText(1).contains(QStringLiteral("⚠")));
        verifiesTable = tcLinkTabs->findChild<QTableWidget*>(QStringLiteral("ArtifactLinksTable_verifies"));
        QVERIFY(verifiesTable != nullptr);
        QCOMPARE(verifiesTable->rowCount(), 1);
        QCOMPARE(verifiesTable->item(0, 4)->text(), QStringLiteral("OK"));

        // 6. Click "Show in Global Graph" -> switches MainWindow to TraceabilityView cleanly
        auto* globalBtn = tcEditor->findChild<QPushButton*>(QStringLiteral("ArtifactShowGlobalGraphBtn"));
        QVERIFY(globalBtn != nullptr);
        globalBtn->click();
        QApplication::processEvents();
        auto* centralTabs = qobject_cast<QTabWidget*>(win.centralWidget());
        QVERIFY(centralTabs != nullptr);
        QCOMPARE(centralTabs->currentIndex(), 0);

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

            // Both outgoing mitigated_by and incoming mitigates should show in "Mitigated By"
            QVERIFY(seed.addLink(fm1.id, r1.id, QStringLiteral("mitigated_by")));
            QVERIFY(seed.addLink(task.id, fm1.id, QStringLiteral("mitigates")));
        }

        MainWindow win;
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* fmeaView = win.findChild<FmeaView*>();
        QVERIFY(fmeaView != nullptr);
        fmeaView->setProject(QString());
        QApplication::processEvents();

        auto* fmeaTree = fmeaView->findChild<QTreeWidget*>();
        QVERIFY(fmeaTree != nullptr);
        QCOMPARE(fmeaTree->columnCount(), 14);
        QCOMPARE(fmeaTree->headerItem()->text(11), QStringLiteral("Mitigated By"));
        QCOMPARE(fmeaTree->headerItem()->text(12), QStringLiteral("Type"));
        QCOMPARE(fmeaTree->headerItem()->text(13), QStringLiteral("Tags"));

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

        // Unmitigated row shows em-dash and no cell widget
        QCOMPARE(fm2Row->text(11), QStringLiteral("—"));
        QVERIFY(fmeaTree->itemWidget(fm2Row, 11) == nullptr);

        // Mitigated row shows clickable direct links including module context
        QWidget* cell = fmeaTree->itemWidget(fm1Row, 11);
        QVERIFY(cell != nullptr);
        QCOMPARE(cell->objectName(), QStringLiteral("FmeaMitigatedByCell"));

        const auto linkLabels = cell->findChildren<QLabel*>(QStringLiteral("FmeaMitigatedByLink"));
        QCOMPARE(linkLabels.size(), 2);

        QLabel* reqLinkLabel = nullptr;
        bool sawTaskLink = false;
        for (auto* lbl : linkLabels) {
            if (lbl->text().contains(QStringLiteral("PUMP-REQ-001"))) {
                reqLinkLabel = lbl;
                QVERIFY2(lbl->text().contains(QStringLiteral("In Module: Safety Requirements")),
                         qPrintable(lbl->text()));
            } else if (lbl->text().contains(QStringLiteral("PUMP-TASK-001"))) {
                sawTaskLink = true;
            }
        }
        QVERIFY(reqLinkLabel != nullptr);
        QVERIFY(sawTaskLink);

        // Activating the direct link navigates directly to PUMP-REQ-001 in MainWindow
        auto* centralTabs = qobject_cast<QTabWidget*>(win.centralWidget());
        QVERIFY(centralTabs != nullptr);
        const int tabsBefore = centralTabs->count();
        emit reqLinkLabel->linkActivated(QStringLiteral("plm:///PUMP-REQ-001"));
        QApplication::processEvents();
        QCOMPARE(centralTabs->count(), tabsBefore + 1);
        const int openedIdx = centralTabs->currentIndex();
        QVERIFY2(centralTabs->tabToolTip(openedIdx).contains(QStringLiteral("PUMP-REQ-001")),
                 qPrintable(centralTabs->tabToolTip(openedIdx)));
        QVERIFY2(!centralTabs->tabText(openedIdx).contains(QStringLiteral("PUMP-REQ-001")),
                 qPrintable(centralTabs->tabText(openedIdx)));
        QVERIFY(!centralTabs->tabIcon(openedIdx).isNull());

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
            fm.actionStatus = QStringLiteral("Open");
            QVERIFY(seed.saveFmeaItem(QString(), fm));
        }

        MainWindow win;
        win.resize(1420, 880);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        win.openWorkspacePath(tmp.path());
        QApplication::processEvents();

        auto* dash = win.findChild<DashboardView*>();
        QVERIFY(dash != nullptr);
        QVERIFY(dash->isVisible());

        // Verify structured QTableWidgets exist (no legacy QListWidgets)
        QCOMPARE(dash->findChildren<QListWidget*>().size(), 0);
        const auto tables = dash->findChildren<QTableWidget*>();
        QVERIFY2(tables.size() >= 6, qPrintable(QStringLiteral("Expected 6 dashboard tables, got %1").arg(tables.size())));

        // Verify work item filter combo switches between Open (2), Blocked & Defects (1), All (3)
        auto* filterCombo = dash->findChild<QComboBox*>();
        QVERIFY(filterCombo != nullptr);
        auto* workTable = dash->findChild<QTableWidget*>(QStringLiteral("DashboardWorkTable"));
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

        // Double-clicking a work item opens its dedicated editor tab
        auto* centralTabs = qobject_cast<QTabWidget*>(win.centralWidget());
        QVERIFY(centralTabs != nullptr);
        const int beforeTabs = centralTabs->count();
        emit workTable->cellDoubleClicked(0, 0);
        QApplication::processEvents();
        QCOMPARE(centralTabs->count(), beforeTabs + 1);

        // Verify DashboardView itself stays compact (never forces huge minimum width)
        QVERIFY2(dash->minimumSizeHint().width() <= 960,
                 qPrintable(QStringLiteral("DashboardView minimumSizeHint width too wide: %1")
                                .arg(dash->minimumSizeHint().width())));

        // Optional screenshot dump of validation_project if requested
        const QString valShot = qEnvironmentVariable("PLM_DUMP_VALIDATION_DASHBOARD");
        const QString valProj = QCoreApplication::applicationDirPath() + QStringLiteral("/../validation_project");
        if (!valShot.isEmpty() && QDir(valProj).exists()) {
            WorkspaceService valWs;
            QVERIFY(valWs.openWorkspace(valProj));
            DashboardView valDash(&valWs);
            valDash.resize(1420, 820);
            valDash.setProject(QString());
            valDash.show();
            QVERIFY(QTest::qWaitForWindowExposed(&valDash));
            QTest::qWait(80);
            QApplication::processEvents();
            valDash.grab().save(valShot);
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
        fmDesign.itemComponent = QStringLiteral("IGBT Module");
        fmDesign.functionDesc = QStringLiteral("Switch phase current");
        fmDesign.failureMode = QStringLiteral("Gate short");
        fmDesign.failureCause = QStringLiteral("Overvoltage spike");
        QVERIFY(ws.saveFmeaItem(QString(), fmDesign));

        FmeaItem fmProcess;
        fmProcess.id = QStringLiteral("SCH-FM-002");
        fmProcess.analysisId = pfmeaWs.id;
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

        // 1. Verify all 6 WorkItem editors have unique primary tabs, unique visible tabs, and unique visible boxes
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
            auto* tabs = ed.findChild<QTabWidget*>();
            Q_ASSERT(tabs != nullptr);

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
            auto* tabs = edHd.findChild<QTabWidget*>();
            QVERIFY(tabs != nullptr);
            QVERIFY(!tabs->isTabVisible(1)); // Verification & Thresholds tab hidden for headings
            auto* dynBox = edHd.findChild<QGroupBox*>(QStringLiteral("RequirementCategoryFieldsBox"));
            QVERIFY(dynBox != nullptr && dynBox->isHidden());

            ArtifactEditorWidget edSafe(&ws, safetyReq.id, false);
            edSafe.show();
            QApplication::processEvents();
            QVERIFY(edSafe.findChild<QWidget*>(QStringLiteral("DynField_safe_state")) != nullptr);
            QVERIFY(edSafe.findChild<QWidget*>(QStringLiteral("DynField_connected_peers")) == nullptr);

            ArtifactEditorWidget edIf(&ws, ifReq.id, false);
            edIf.show();
            QApplication::processEvents();
            QVERIFY(edIf.findChild<QWidget*>(QStringLiteral("DynField_connected_peers")) != nullptr);
            QVERIFY(edIf.findChild<QWidget*>(QStringLiteral("DynField_safe_state")) == nullptr);
        }

        // 3. Verify DFMEA vs PFMEA editors render distinct methodology fields
        {
            ArtifactEditorWidget edDf(&ws, fmDesign.id, false);
            edDf.show();
            QApplication::processEvents();
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_part_drawing_ref")) != nullptr);
            QVERIFY(edDf.findChild<QWidget*>(QStringLiteral("DynField_four_m_category")) == nullptr);

            ArtifactEditorWidget edPf(&ws, fmProcess.id, false);
            edPf.show();
            QApplication::processEvents();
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
};

QTEST_MAIN(TestGuiWorkflows)
#include "test_gui_workflows.moc"
