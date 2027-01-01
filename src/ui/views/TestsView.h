#pragma once

#include "core/model/TestArtifacts.h"

#include <QMap>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QWidget>

class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSplitter;
class QTableWidget;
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
    void setIncludeSubprojects(bool include);
    void setGlobalScopeManaged(bool managed);
    void selectArtifact(const QString& id);
    void refresh();
    void scheduleRefresh();
    void triggerNewTestCase() { promptNewTestCase(); }

    // OutlineDock bridge slots
    void selectAllFromOutline();
    void selectPlanFromOutline(const QString& planId);
    void selectSuiteFromOutline(const QString& suiteId);
    void promptNewPlanFromOutline();
    void editPlanFromOutline(const QString& planId);
    void addBuildFromOutline(const QString& planId);
    void deletePlanFromOutline(const QString& planId);
    void promptNewSuiteFromOutline(const QString& parentSuiteId = {});
    void promptRenameSuiteFromOutline(const QString& suiteId);
    void deleteSuiteFromOutline(const QString& suiteId);
    void promptNewTestCaseFromOutline(const QString& suiteId = {});
    void runSuiteFromOutline(const QString& suiteId);
    void runPlanFromOutline(const QString& planId);

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenNewArtifactEditor(const QString& artifactId);
    void requestOpenTestRunner(const QString& testCaseId,
                               const QString& planId,
                               const QString& buildId,
                               const QStringList& queueCaseIds);
    void planSelectionChanged(const QString& planId);
    void suiteSelectionChanged(const QString& suiteId);
    void testStructureChanged();

private:
    void syncFilterFieldCombo();
    void updateToolbarState();
    void updateStatusMetrics();
    void rebuildPlanFilterCombo();
    void rebuildExecBuildCombo();
    void rebuildAllViews();

    void rebuildCoverageMetrics();
    void rebuildCasesTree();
    void rebuildHistoryTable();

    void promptNewSuite(const QString& parentSuiteId = {});
    void promptRenameSuite(const QString& suiteId);
    void promptNewTestCase(const QString& suiteIdOverride = {});
    void deleteSuiteOrCase(const QString& id, bool isSuite);
    void toggleCaseInPlan(const QString& tcId, const QString& planId, bool assign);

    void promptNewPlan();
    void openPlanDialog(const QString& planId);
    void deletePlan(const QString& planId);
    void promptQuickAddBuild(const QString& planIdOverride = {});

    void reportDefectFromFailure(const QString& explicitCaseId);
    void openExecutionDetailsDialog(const QString& executionId);

    QString activePlanFilterId() const;
    QString activeBuildId() const;
    QStringList currentExecutionQueueCaseIds() const;
    QStringList caseIdsInSuite(const QString& suiteId) const;
    QSet<QString> allowedCaseIdsForPlan(const QString& planId) const;
    QSet<QString> allowedSuiteIdsForFilter() const;
    QPair<QString, QString> latestExecutionForCase(const QString& tcId,
                                                   const QString& planId = {},
                                                   const QString& buildId = {}) const;
    QString latestResultForCase(const QString& tcId,
                                const QString& planId = {},
                                const QString& buildId = {}) const;
    QMap<QString, QStringList> collectVerifiedReqsByCase() const;
    bool matchesCustomFilter(const TestCase& tc,
                             const QString& resultStatus,
                             const QString& verifiedReqsText,
                             const QSet<QString>& suspectIds,
                             const AutoTagConfig& tagCfg,
                             const LinkTagSummary& linkSummary) const;

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    bool m_refreshPending = false;

    // Shared standardized toolbar & filter bar
    QAction* m_actNewBuild = nullptr;
    QPushButton* m_btnCols = nullptr;
    CustomFilterBar* m_filterBar = nullptr;
    QComboBox* m_planFilterCombo = nullptr;
    QLineEdit* m_globalFilterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    QWidget* m_expandBar = nullptr;

    ConfigurableColumnsHelper* m_casesCols = nullptr;
    ConfigurableColumnsHelper* m_historyCols = nullptr;

    // Cached data
    QList<TestSuite> m_suites;
    QList<TestCase> m_cases;
    QList<TestPlan> m_plans;
    QList<TestExecution> m_execs;

    // Smart Unified Control & Metrics Strip
    QPushButton* m_btnRunSelected = nullptr;
    QComboBox* m_execBuildCombo = nullptr;
    QPushButton* m_btnAddBuild = nullptr;
    QPushButton* m_btnEditPlan = nullptr;
    QProgressBar* m_statusProgressBar = nullptr;
    QLabel* m_statusSummaryLabel = nullptr;
    QPushButton* m_btnToggleHistory = nullptr;

    // Main Vertical Splitter (Unified Library/Execution Tree + Collapsible History Drawer)
    QSplitter* m_mainSplitter = nullptr;
    QTreeWidget* m_casesTree = nullptr;

    QWidget* m_historyPane = nullptr;
    QLabel* m_historyTitleLabel = nullptr;
    QCheckBox* m_historyAllCasesCheck = nullptr;
    QPushButton* m_btnViewExecDetails = nullptr;
    QTableWidget* m_historyTable = nullptr;

    // Selection & filter state
    QString m_selectedSuiteId;
    QString m_activeSuiteFilterId;
    QString m_selectedCaseId;

    // Cached metrics for smart status strip
    int m_totalReqs = 0;
    int m_coveredReqs = 0;
    int m_visibleCasesTotal = 0;
    int m_visibleCasesPassed = 0;
    int m_visibleCasesFailed = 0;
    int m_visibleCasesBlocked = 0;
};

} // namespace plm
