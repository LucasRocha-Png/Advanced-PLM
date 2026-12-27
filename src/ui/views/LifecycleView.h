#pragma once

#include "core/model/LifecycleArtifacts.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTabWidget;
class QTableWidget;
class QTextEdit;
class QTreeWidget;

namespace plm {

class ConfigurableColumnsHelper;
class CustomFilterBar;
class WorkspaceService;

class LifecycleView : public QWidget {
    Q_OBJECT

public:
    explicit LifecycleView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void refresh();

signals:
    void lifecycleToggled();
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void navigateToArtifact(const QString& artifactId);

private:
    void setupPhasesTab(QWidget* tab);
    void setupMilestonesTab(QWidget* tab);
    void setupBaselinesTab(QWidget* tab);

    void refreshPhases();
    void displayPhase(int index);
    void saveCurrentPhase();
    void syncMsFilterFieldCombo();
    void refreshMilestones();
    void rebuildMilestonesTree();
    void showMilestoneContextMenu(const QPoint& pos);
    void promptMilestoneDialog(const Milestone* existing = nullptr);
    void refreshBaselines();
    void runBaselineDiff();

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;

    // Header
    QCheckBox* m_enableCheck = nullptr;
    QLabel* m_templateLabel = nullptr;
    QTabWidget* m_tabs = nullptr;

    // Phases tab
    QWidget* m_stepperContainer = nullptr;
    QHBoxLayout* m_stepperLayout = nullptr;
    QLabel* m_phaseTitleLabel = nullptr;
    QLabel* m_phaseObjectiveLabel = nullptr;
    QLabel* m_phaseGuidanceLabel = nullptr;
    QTableWidget* m_readinessTable = nullptr;
    QListWidget* m_checklistWidget = nullptr;
    QComboBox* m_gateStatusCombo = nullptr;
    QLineEdit* m_gateDateEdit = nullptr;
    QLineEdit* m_gateReviewersEdit = nullptr;
    QLineEdit* m_gateWikiEdit = nullptr;
    QTextEdit* m_gateWaiverEdit = nullptr;
    QPushButton* m_btnSetActivePhase = nullptr;

    LifecycleConfig m_lcConfig;
    QList<LifecyclePhase> m_phases;
    int m_selectedPhaseIdx = 0;

    // Milestones tab (TasksView-standard toolbar, CustomFilterBar & ConnectedTreeWidget)
    CustomFilterBar* m_msFilterBar = nullptr;
    QLineEdit* m_msFilterEdit = nullptr;
    QComboBox* m_msFilterFieldCombo = nullptr;
    QCheckBox* m_msIncludeSubsCheck = nullptr;
    QCheckBox* m_msFlatListCheck = nullptr;
    QTreeWidget* m_msTree = nullptr;
    ConfigurableColumnsHelper* m_msColHelper = nullptr;
    QList<Milestone> m_milestones;
    QList<WorkItem> m_msWorkItems;
    QList<TestPlan> m_msTestPlans;

    // Baselines tab
    QTableWidget* m_blTable = nullptr;
    QComboBox* m_blBaseCombo = nullptr;
    QComboBox* m_blTargetCombo = nullptr;
    QTableWidget* m_diffTable = nullptr;
    QLabel* m_diffSummaryLabel = nullptr;
    QList<Baseline> m_baselines;
};

} // namespace plm
