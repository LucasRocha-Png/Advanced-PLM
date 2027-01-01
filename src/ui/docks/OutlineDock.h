#pragma once

#include "core/model/DashboardConfig.h"
#include "ui/docks/ProjectExplorerDock.h"

#include <QDate>
#include <QDockWidget>
#include <QSet>
#include <QString>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;

class OutlineDock : public QDockWidget {
    Q_OBJECT

public:
    explicit OutlineDock(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setContext(const QString& projectPath, ModuleKind module, bool includeSubprojects);
    void setWikiPageOutline(const QString& pageTitle, const QString& markdown);
    void selectRequirementSpec(const QString& specId);
    void selectRequirementHeading(const QString& reqId);
    void selectTestPlan(const QString& planId);
    void selectTestSuite(const QString& suiteId);
    void selectPhase(const QString& phaseId);
    void selectBaseline(const QString& baselineId);
    void selectSprint(const QString& sprintId);
    void selectMilestone(const QString& milestoneId);
    void selectFmeaAnalysis(const QString& analysisId);
    void selectTraceabilityFocus(const QString& artifactId);
    void setDashboardOutline(const DashboardConfig& config, int activeTabIndex);
    void selectDashboardTab(int tabIndex);
    void refresh();

signals:
    // Requirements
    void requirementSpecSelected(const QString& specId);
    void requirementHeadingSelected(const QString& specId, const QString& reqId);
    void requestOpenRequirementHeading(const QString& reqId);
    void requestNewSpec();
    void requestRenameSpec(const QString& specId);
    void requestDeleteSpec(const QString& specId);
    void requestNewHeading(const QString& specId, const QString& parentReqId);
    void requestNewRequirement(const QString& specId, const QString& parentReqId);
    void requestExportSpec(const QString& specId);

    // Tests
    void testAllSelected();
    void testPlanSelected(const QString& planId);
    void testSuiteSelected(const QString& suiteId);
    void requestNewTestPlan();
    void requestEditTestPlan(const QString& planId);
    void requestAddBuildToPlan(const QString& planId);
    void requestDeleteTestPlan(const QString& planId);
    void requestRunTestPlan(const QString& planId);
    void requestRunTestSuite(const QString& suiteId);
    void requestNewTestCase(const QString& suiteId);
    void requestNewTestSuite(const QString& parentSuiteId);
    void requestRenameTestSuite(const QString& suiteId);
    void requestDeleteTestSuite(const QString& suiteId);

    // Wiki
    void wikiHeadingSelected(int lineNumber, const QString& anchor);
    void wikiPageSelected(const QString& pageRelPath);
    void requestNewWikiPage();
    void requestEditWikiPage(const QString& relPath);
    void requestDeleteWikiPage(const QString& relPath);

    // Tasks / Kanban
    void tasksClearFilterRequested();
    void tasksSprintFilterRequested(const QString& sprintName);
    void tasksEpicFilterRequested(const QString& epicId);
    void requestNewWorkItem();
    void requestNewChildWorkItem(const QString& epicId);
    void requestDeleteWorkItem(const QString& epicId);
    void requestOpenArtifactEditor(const QString& artifactId);

    // Gantt
    void ganttItemSelected(const QString& itemId);
    void ganttTodayRequested();

    // Calendar
    void calendarDateSelected(const QDate& date);
    void calendarTodayRequested();

    // Milestones / Sprints
    void milestoneSelected(const QString& milestoneId);
    void sprintSelected(const QString& sprintId);
    void requestNewMilestone();
    void requestEditMilestone(const QString& msId);
    void requestDeleteMilestone(const QString& msId);
    void requestNewSprint();
    void requestEditSprint(const QString& sprintId);
    void requestDeleteSprint(const QString& sprintId);
    void requestRolloverSprint(const QString& sprintId);

    // Lifecycle / Baselines
    void phaseActivated(const QString& phaseId);
    void baselineSelected(const QString& baselineId);
    void requestManagePhases();
    void requestGenerateGateMinutes(const QString& phaseId);
    void requestCreateBaseline();
    void requestCompareBaselineVsCurrent(const QString& baselineId);
    void requestExportBaseline(const QString& baselineId);

    // FMEA
    void fmeaAllSelected();
    void fmeaAnalysisSelected(const QString& analysisId);
    void fmeaComponentSelected(const QString& analysisId, const QString& componentName);
    void fmeaItemSelected(const QString& itemId);
    void fmeaMitigationsSelected();
    void requestNewFmeaWorksheet();
    void requestRenameFmeaSuite(const QString& analysisId);
    void requestDeleteFmeaSuite(const QString& analysisId);
    void requestNewFmeaFailureMode(const QString& analysisId);
    void requestNewFmeaMitigation();

    // Traceability
    void traceabilityResetRequested();
    void traceabilityFocusRequested(const QString& artifactId);

    // Project Home
    void dashboardTabSelected(int tabIndex);
    void requestNewDashboardTab();

    // Legacy / generic fallback
    void artifactActivated(const QString& artifactId);

private:
    void populateRequirementsOutline();
    void populateWikiOutline();
    void populateTestsOutline();
    void populateTasksOutline();
    void populateKanbanOutline();
    void populateGanttOutline();
    void populateCalendarOutline();
    void populateMilestonesOutline();
    void populateSprintsOutline();
    void populateLifecycleOutline();
    void populateBaselinesOutline();
    void populateFmeaOutline();
    void populateTraceabilityOutline();
    void populateProjectHomeOutline();
    void populateHint(const QString& message);
    void applyFilter();
    void showContextMenu(const QPoint& pos);
    void highlightSelection();

    WorkspaceService* m_ws = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QTreeWidget* m_tree = nullptr;

    QString m_projectPath;
    ModuleKind m_module = ModuleKind::ProjectHome;
    bool m_includeSubs = true;

    QString m_wikiPageTitle;
    QString m_wikiMarkdown;
    DashboardConfig m_dashboardConfig;
    int m_dashboardActiveTabIndex = 0;

    QString m_selectedKind;
    QString m_selectedId;
    QString m_selectedSpecId;
    QString m_selectedHeadingId;
    QString m_selectedTestPlanId;
    QString m_selectedTestSuiteId;
    QString m_selectedPhaseId;
    QString m_selectedBaselineId;
    QString m_selectedSprintId;
    QString m_selectedMilestoneId;
    QString m_selectedFmeaAnalysisId;
    QString m_selectedFmeaComponent;
    QString m_selectedTraceFocusId;
    QSet<QString> m_collapsedSpecIds;
};

} // namespace plm
