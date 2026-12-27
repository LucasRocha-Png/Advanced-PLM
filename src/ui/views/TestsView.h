#pragma once

#include "core/model/TestArtifacts.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
class QTextEdit;
class QTreeWidget;

namespace plm {

struct AutoTagConfig;
struct LinkTagSummary;
class ConfigurableColumnsHelper;
class CustomFilterBar;
class WorkspaceService;

class TestsView : public QWidget {
    Q_OBJECT

public:
    explicit TestsView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void selectArtifact(const QString& id);
    void refresh();

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenNewArtifactEditor(const QString& artifactId);

private:
    void setupCasesTab(QWidget* tab);
    void setupRunTab(QWidget* tab);
    void setupPlansTab(QWidget* tab);
    void setupHistoryTab(QWidget* tab);

    void syncFilterFieldCombo();
    void rebuildPlanFilterCombo();
    void rebuildAllViews();

    // Tab 0: Test Cases
    void rebuildCasesTree();
    void promptNewSuite(const QString& parentSuiteId = {});
    void promptRenameSuite(const QString& suiteId);
    void promptNewTestCase(const QString& suiteIdOverride = {});
    void deleteSuiteOrCase(const QString& id, bool isSuite);
    void toggleCaseInPlan(const QString& tcId, const QString& planId, bool assign);

    // Tab 1: Run Tests
    void rebuildExecBuildCombo();
    void rebuildExecutionTree();
    void loadCaseIntoExecutionRunner(const QString& testCaseId);
    void recordExecutionWithStatus(const QString& forcedOverallStatus = {});
    void attachEvidenceToLastExecution();
    void reportDefectFromFailure(const QString& explicitCaseId = {});
    void promptQuickAddBuild();

    // Tab 2: Test Plans
    void rebuildPlansTable();
    void promptNewPlan();
    void openPlanDialog(const QString& planId);
    void deletePlan(const QString& planId);

    // Tab 3: Execution History
    void rebuildHistoryTable();
    void openExecutionDetailsDialog(const QString& executionId);

    QString activePlanFilterId() const;
    QSet<QString> allowedCaseIdsForPlan(const QString& planId) const;
    QString latestResultForCase(const QString& tcId, const QString& planId = {}, const QString& buildId = {}) const;
    bool matchesCustomFilter(const TestCase& tc,
                             const QString& resultStatus,
                             const QSet<QString>& suspectIds,
                             const AutoTagConfig& tagCfg,
                             const LinkTagSummary& linkSummary) const;

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;

    // Shared standardized toolbar & filter bar
    CustomFilterBar* m_filterBar = nullptr;
    QComboBox* m_planFilterCombo = nullptr;
    QLineEdit* m_globalFilterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    QTabWidget* m_tabs = nullptr;

    ConfigurableColumnsHelper* m_casesCols = nullptr;
    ConfigurableColumnsHelper* m_execCols = nullptr;
    ConfigurableColumnsHelper* m_plansCols = nullptr;
    ConfigurableColumnsHelper* m_historyCols = nullptr;

    // Cached data
    QList<TestSuite> m_suites;
    QList<TestCase> m_cases;
    QList<TestPlan> m_plans;
    QList<TestExecution> m_execs;

    // Tab 0: Test Cases
    QTreeWidget* m_casesTree = nullptr;
    QString m_selectedSuiteId;
    QString m_selectedCaseId;

    // Tab 1: Run Tests
    QComboBox* m_execBuildCombo = nullptr;
    QPushButton* m_btnAddBuild = nullptr;
    QProgressBar* m_execProgressBar = nullptr;
    QLabel* m_execProgressLabel = nullptr;
    QTreeWidget* m_execTree = nullptr;
    QStackedWidget* m_runnerStack = nullptr;
    QString m_runnerCaseId;
    QString m_lastSavedExecutionId;
    QLabel* m_runnerTitleLabel = nullptr;
    QLabel* m_runnerContextLabel = nullptr;
    QLineEdit* m_runnerSerialEdit = nullptr;
    QLineEdit* m_runnerTesterEdit = nullptr;
    QLineEdit* m_runnerEnvEdit = nullptr;
    QSpinBox* m_runnerDurationSpin = nullptr;
    QTableWidget* m_runnerStepsTable = nullptr;
    QTextEdit* m_runnerNotesEdit = nullptr;
    QLabel* m_runnerStatusLabel = nullptr;

    // Tab 2: Test Plans
    QTableWidget* m_plansTable = nullptr;

    // Tab 3: Execution History
    QTableWidget* m_historyTable = nullptr;
};

} // namespace plm
