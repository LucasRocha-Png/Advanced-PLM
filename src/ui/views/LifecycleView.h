#pragma once

#include "core/model/LifecycleArtifacts.h"

#include <QList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
class QTextEdit;

namespace plm {

class WorkspaceService;

class LifecycleView : public QWidget {
    Q_OBJECT

public:
    explicit LifecycleView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void setIncludeSubprojects(bool include);
    void setGlobalScopeManaged(bool managed);
    void refresh();
    void scheduleRefresh();
    int currentPageIndex() const;
    void setPage(int index);
    void showPhasesPage();
    void showBaselinesPage();
    void selectPhase(const QString& phaseId);
    void selectBaseline(const QString& baselineId);
    void openManagePhasesFromOutline();
    void generateGateMinutesFromOutline(const QString& phaseId = {});
    void createBaselineFromOutline();
    void compareBaselineVsCurrentFromOutline(const QString& baselineId);
    void exportBaselineFromOutline(const QString& baselineId);

signals:
    void lifecycleToggled();
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void navigateToArtifact(const QString& artifactId);
    void requestNavigateForReadinessMetric(const QString& metricKey);
    void requestOpenWikiPage(const QString& projectPath, const QString& relativeMdPath);
    void phaseSelectionChanged(const QString& phaseId);
    void baselineSelectionChanged(const QString& baselineId);

private:
    void setupPhasesTab(QWidget* tab);
    void setupBaselinesTab(QWidget* tab);

    // Page 0: Lifecycle & Gates
    void refreshPhases();
    void displayPhase(int index);
    void saveCurrentPhase();
    void applySelectedTemplate();
    void openManagePhasesDialog();
    void openChecklistItemDialog(int editRow);
    void removeSelectedChecklistItem();
    void openSelectedEvidence();
    void generateGateMinutesInWiki();
    void setSelectedPhaseActive();
    void updateChecklistActionButtons();
    void updateEnforcementVisuals();
    void removeStalePhaseFiles(const QList<LifecyclePhase>& nextPhases);

    // Page 1: Baselines v2
    void refreshBaselines();
    void openCreateBaselineDialog();
    void deleteSelectedBaseline();
    void exportSelectedBaseline();
    void populateSnapshotBrowser(const Baseline* baseline);
    void applySnapshotFilter();
    void runBaselineDiff();
    void applyDiffFilter();
    const Baseline* selectedBaseline() const;

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    bool m_includeSubprojects = true;
    bool m_refreshPending = false;
    bool m_updatingUi = false;

    // Header (Page 0)
    QWidget* m_phasesHeaderWidget = nullptr;
    QCheckBox* m_enableCheck = nullptr;
    QComboBox* m_templateCombo = nullptr;
    QPushButton* m_btnApplyTemplate = nullptr;
    QComboBox* m_enforcementCombo = nullptr;
    QPushButton* m_btnManagePhases = nullptr;
    QStackedWidget* m_pages = nullptr;

    // Phases tab
    QWidget* m_stepperContainer = nullptr;
    QHBoxLayout* m_stepperLayout = nullptr;
    QList<QPushButton*> m_stepperButtons;
    QLabel* m_phaseTitleLabel = nullptr;
    QLabel* m_phaseObjectiveLabel = nullptr;
    QLabel* m_phaseGuidanceLabel = nullptr;
    QLabel* m_phaseActionsLabel = nullptr;
    QGroupBox* m_readinessBox = nullptr;
    QProgressBar* m_readinessBar = nullptr;
    QTableWidget* m_readinessTable = nullptr;
    QTableWidget* m_checklistTable = nullptr;
    QPushButton* m_btnAddChk = nullptr;
    QPushButton* m_btnEditChk = nullptr;
    QPushButton* m_btnRemoveChk = nullptr;
    QPushButton* m_btnOpenEvidence = nullptr;
    QComboBox* m_gateStatusCombo = nullptr;
    QLineEdit* m_gateDateEdit = nullptr;
    QLineEdit* m_gateReviewersEdit = nullptr;
    QLineEdit* m_gateWikiEdit = nullptr;
    QPushButton* m_btnOpenMinutes = nullptr;
    QTextEdit* m_gateWaiverEdit = nullptr;
    QPushButton* m_btnGenMinutes = nullptr;
    QPushButton* m_btnSavePhase = nullptr;
    QPushButton* m_btnSetActivePhase = nullptr;

    LifecycleConfig m_lcConfig;
    QList<LifecyclePhase> m_phases;
    int m_selectedPhaseIdx = 0;

    // Baselines tab
    QPushButton* m_btnCreateBl = nullptr;
    QPushButton* m_btnDeleteBl = nullptr;
    QPushButton* m_btnExportBl = nullptr;
    QComboBox* m_blBaseCombo = nullptr;
    QComboBox* m_blTargetCombo = nullptr;
    QPushButton* m_btnDiff = nullptr;
    QTableWidget* m_blTable = nullptr;
    QTabWidget* m_blDetailTabs = nullptr;

    // Baselines tab -> Snapshot Browser
    QLineEdit* m_snapSearchEdit = nullptr;
    QComboBox* m_snapTypeCombo = nullptr;
    QLabel* m_snapSummaryLabel = nullptr;
    QTableWidget* m_blSnapshotTable = nullptr;
    QString m_activeSnapshotBaselineId;

    // Baselines tab -> Compare Diff
    QLabel* m_diffSummaryLabel = nullptr;
    QCheckBox* m_diffShowAddedCheck = nullptr;
    QCheckBox* m_diffShowModifiedCheck = nullptr;
    QCheckBox* m_diffShowRemovedCheck = nullptr;
    QTableWidget* m_diffTable = nullptr;

    QList<Baseline> m_baselines;
};

} // namespace plm
