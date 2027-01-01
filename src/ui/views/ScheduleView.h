#pragma once

#include "core/model/LifecycleArtifacts.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"

#include <QDate>
#include <QWidget>

class QButtonGroup;
class QCalendarWidget;
class QCheckBox;
class QComboBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTreeWidget;

namespace plm {

class ConfigurableColumnsHelper;
class ConnectedTreeWidget;
class CustomFilterBar;
class EvolutionCalendarGrid;
class GanttMinimapWidget;
class SprintBurndownWidget;
class WorkspaceService;

class ScheduleView : public QWidget {
    Q_OBJECT

public:
    explicit ScheduleView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void setIncludeSubprojects(bool include);
    void setGlobalScopeManaged(bool managed);
    void selectMilestone(const QString& milestoneId);
    void selectSprint(const QString& sprintIdOrName);
    void focusItemInGantt(const QString& itemId);
    void scrollGanttToToday();
    void navigateCalendarToDate(const QDate& date);
    void navigateCalendarToToday();
    void promptNewMilestoneFromOutline();
    void editMilestoneFromOutline(const QString& msId);
    void deleteMilestoneFromOutline(const QString& msId);
    void promptNewSprintFromOutline();
    void editSprintFromOutline(const QString& sprintIdOrName);
    void deleteSprintFromOutline(const QString& sprintId);
    void rolloverSprintFromOutline(const QString& sprintIdOrName);
    int currentPageIndex() const;
    void setPage(int index);
    void showGanttPage();
    void showCalendarPage();
    void showMilestonesPage();
    void showSprintsPage();
    void showSprintsTab();
    void refresh();
    void scheduleRefresh();

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void navigateToArtifact(const QString& artifactId);
    void requestNavigateToPhase(const QString& phaseId);
    void requestNavigateToMilestone(const QString& milestoneId);
    void sprintSelectionChanged(const QString& sprintId);
    void milestoneSelectionChanged(const QString& milestoneId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class CalendarViewMode { Day, WorkWeek, Week, Month, List };
    enum class CalendarCategory { All, Milestones, WorkItems, Sprints };
    enum class GanttScaleMode { Day, Week, Month, Quarter };

    void setupGanttTab(QWidget* tab);
    void setupCalendarTab(QWidget* tab);
    void setupMilestonesTab(QWidget* tab);
    void setupSprintsTab(QWidget* tab);
    void syncFilterFieldCombo();
    void syncMsFilterFieldCombo();
    void updateToolbarState();
    void rebuildFilteredViews();
    void rebuildGantt();
    void redrawGanttCanvas();
    void rebuildCalendar();
    void refreshMilestones();
    void rebuildMilestonesTree();
    void showMilestoneContextMenu(const QPoint& pos);
    void promptMilestoneDialog(const Milestone* existing = nullptr);
    void rebuildSprintsView();
    void promptNewSprint();
    void editSelectedSprint();
    void promptRolloverSprint();
    void deleteSelectedSprint();
    const Sprint* currentSelectedSprint() const;
    void assignItemToSprint(const QString& id, const QString& sprintName);
    void changeItemStatus(const QString& id, const QString& status);
    void showSprintItemContextMenu(const QString& id, const QPoint& globalPos);
    void populateAgendaForDate(const QDate& date);
    void setCalendarAnchorDate(const QDate& date);
    void stepCalendarPeriod(int direction);
    void updateCalendarHeaderLabel();
    void scrollGanttByPages(int direction);
    double ganttDayWidthForScale() const;

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    bool m_refreshPending = false;
    QWidget* m_topToolbar = nullptr;
    CustomFilterBar* m_filterBar = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    QPushButton* m_btnCols = nullptr;
    ConfigurableColumnsHelper* m_colHelper = nullptr;
    QStackedWidget* m_pages = nullptr;

    QList<WorkItem> m_items;
    QList<WorkItem> m_filteredItems;
    QList<Sprint> m_sprints;
    QList<Milestone> m_milestones;
    QList<TestPlan> m_msTestPlans;
    QList<Baseline> m_msBaselines;
    QList<LifecyclePhase> m_phases;

    // Gantt widgets & state
    GanttScaleMode m_ganttScale = GanttScaleMode::Week;
    QButtonGroup* m_ganttScaleGroup = nullptr;
    QCheckBox* m_ganttProgressLineCheck = nullptr;
    QCheckBox* m_ganttDepsCheck = nullptr;
    QWidget* m_ganttExpandBar = nullptr;
    ConnectedTreeWidget* m_ganttTree = nullptr;
    QGraphicsScene* m_ganttScene = nullptr;
    QGraphicsView* m_ganttView = nullptr;
    GanttMinimapWidget* m_ganttMinimap = nullptr;
    QDate m_ganttMinDate;
    QDate m_ganttMaxDate;
    double m_ganttDayW = 14.0;

    // Calendar widgets & state
    QDate m_calAnchorDate = QDate::currentDate();
    CalendarViewMode m_calViewMode = CalendarViewMode::Month;
    CalendarCategory m_calCategory = CalendarCategory::All;
    QLabel* m_calRangeLabel = nullptr;
    QButtonGroup* m_calModeGroup = nullptr;
    QComboBox* m_calCategoryCombo = nullptr;
    QCalendarWidget* m_calendar = nullptr;
    QLabel* m_agendaTitle = nullptr;
    QListWidget* m_agendaList = nullptr;
    QStackedWidget* m_calMainStack = nullptr;
    EvolutionCalendarGrid* m_calGrid = nullptr;
    QTableWidget* m_calListTable = nullptr;

    // Milestones tab widgets & state
    CustomFilterBar* m_msFilterBar = nullptr;
    QLineEdit* m_msFilterEdit = nullptr;
    QComboBox* m_msFilterFieldCombo = nullptr;
    QCheckBox* m_msIncludeSubsCheck = nullptr;
    QCheckBox* m_msFlatListCheck = nullptr;
    QWidget* m_msExpandBar = nullptr;
    QTreeWidget* m_msTree = nullptr;
    ConfigurableColumnsHelper* m_msColHelper = nullptr;

    // Sprints & Backlog tab widgets & state
    QComboBox* m_activeSprintCombo = nullptr;
    QPushButton* m_btnRolloverSprint = nullptr;
    QPushButton* m_btnDeleteSprint = nullptr;
    SprintBurndownWidget* m_sprintChart = nullptr;
    QLabel* m_sprintInfoLabel = nullptr;
    QPushButton* m_sprintPhaseLinkBtn = nullptr;
    QPushButton* m_sprintMilestoneLinkBtn = nullptr;
    QLabel* m_sprintKpiLabel = nullptr;
    QLabel* m_sprintHoursLabel = nullptr;
    QProgressBar* m_sprintCapBar = nullptr;
    QLineEdit* m_backlogFilterEdit = nullptr;
    QListWidget* m_backlogList = nullptr;
    QListWidget* m_sprintItemsList = nullptr;
    QString m_activeSprintPhaseId;
    QString m_activeSprintMilestoneId;
};

} // namespace plm
