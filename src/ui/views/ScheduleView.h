#pragma once

#include "core/model/LifecycleArtifacts.h"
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
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
class QTreeWidget;

namespace plm {

class ConfigurableColumnsHelper;
class ConnectedTreeWidget;
class CustomFilterBar;
class EvolutionCalendarGrid;
class GanttMinimapWidget;
class WorkspaceService;

class ScheduleView : public QWidget {
    Q_OBJECT

public:
    explicit ScheduleView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void refresh();

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class CalendarViewMode { Day, WorkWeek, Week, Month, List };
    enum class CalendarCategory { All, Milestones, WorkItems, Sprints };
    enum class GanttScaleMode { Day, Week, Month, Quarter };

    void setupGanttTab(QWidget* tab);
    void setupCalendarTab(QWidget* tab);
    void syncFilterFieldCombo();
    void rebuildFilteredViews();
    void rebuildGantt();
    void redrawGanttCanvas();
    void rebuildCalendar();
    void populateAgendaForDate(const QDate& date);
    void setCalendarAnchorDate(const QDate& date);
    void stepCalendarPeriod(int direction);
    void updateCalendarHeaderLabel();
    void scrollGanttToToday();
    void scrollGanttByPages(int direction);
    double ganttDayWidthForScale() const;

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    CustomFilterBar* m_filterBar = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    ConfigurableColumnsHelper* m_colHelper = nullptr;
    QTabWidget* m_tabs = nullptr;

    QList<WorkItem> m_items;
    QList<WorkItem> m_filteredItems;
    QList<Sprint> m_sprints;
    QList<Milestone> m_milestones;

    // Gantt widgets & state
    GanttScaleMode m_ganttScale = GanttScaleMode::Week;
    QButtonGroup* m_ganttScaleGroup = nullptr;
    QCheckBox* m_ganttProgressLineCheck = nullptr;
    QCheckBox* m_ganttDepsCheck = nullptr;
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
};

} // namespace plm
