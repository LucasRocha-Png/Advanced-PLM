#pragma once

#include "ui/docks/ProjectExplorerDock.h"

#include <QList>
#include <QString>
#include <QWidget>
#include <memory>

class QComboBox;
class QGroupBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSplitter;
class QTabWidget;
class QTableWidget;

namespace plm {

class WorkspaceService;
struct WorkItem;

class DashboardView : public QWidget {
    Q_OBJECT

public:
    explicit DashboardView(WorkspaceService* workspace, QWidget* parent = nullptr);
    ~DashboardView() override;

    void setProject(const QString& projectRelPath);
    void refresh();

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenSuspectLinks();
    void requestJumpToSprints();
    void requestSwitchModule(ModuleKind kind);
    void requestSelectProject(const QString& projectRelPath);
    void requestLocateArtifact(const QString& artifactId);
    void requestOpenInTraceability(const QString& artifactId);

protected:
    void showEvent(QShowEvent* event) override;

private:
    struct KpiCard;

    std::unique_ptr<KpiCard> createKpiCard(const QIcon& icon,
                                           const QString& title,
                                           const QString& tooltip,
                                           QWidget* parent);
    void populateWorkTable();
    void fitAllTables();
    void showArtifactContextMenu(QTableWidget* table, const QPoint& pos, bool allowSuspectAction = false);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QString m_activeSprintName;
    QList<WorkItem> m_cachedWorkItems;
    bool m_initialLayoutApplied = false;
    bool m_needsColumnFit = true;

    // Header
    QLabel* m_projectIconLabel = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;

    // KPI Scorecard Strip (5 standard Qt QFrame cards)
    std::unique_ptr<KpiCard> m_kpiWork;
    std::unique_ptr<KpiCard> m_kpiReqs;
    std::unique_ptr<KpiCard> m_kpiTests;
    std::unique_ptr<KpiCard> m_kpiFmea;
    std::unique_ptr<KpiCard> m_kpiTrace;

    // Main Splitters
    QSplitter* m_mainSplitter = nullptr;
    QSplitter* m_leftSplitter = nullptr;
    QSplitter* m_rightSplitter = nullptr;

    // Left-Top: Active Sprint & Work Items
    QGroupBox* m_workBox = nullptr;
    QLabel* m_sprintLabel = nullptr;
    QProgressBar* m_sprintProgressBar = nullptr;
    QLabel* m_sprintPctLabel = nullptr;
    QComboBox* m_workFilterCombo = nullptr;
    QTableWidget* m_openWorkTable = nullptr;

    // Left-Bottom: Program Tracking Tabs
    QTabWidget* m_programTabs = nullptr;
    QLabel* m_milestoneSummaryLabel = nullptr;
    QTableWidget* m_milestoneTable = nullptr;
    QLabel* m_subprojectHintLabel = nullptr;
    QPushButton* m_btnShowRootProject = nullptr;
    QTableWidget* m_subprojectTable = nullptr;
    QLabel* m_phaseHeaderLabel = nullptr;
    QTableWidget* m_readinessTable = nullptr;

    // Right-Top: Engineering Health & Distribution
    QProgressBar* m_healthWorkBar = nullptr;
    QLabel* m_healthWorkPct = nullptr;
    QLabel* m_healthWorkLabel = nullptr;
    QProgressBar* m_healthReqBar = nullptr;
    QLabel* m_healthReqPct = nullptr;
    QLabel* m_healthReqLabel = nullptr;
    QProgressBar* m_healthTestBar = nullptr;
    QLabel* m_healthTestPct = nullptr;
    QLabel* m_healthTestLabel = nullptr;
    QProgressBar* m_healthFmeaBar = nullptr;
    QLabel* m_healthFmeaPct = nullptr;
    QLabel* m_healthFmeaLabel = nullptr;
    QProgressBar* m_healthGateBar = nullptr;
    QLabel* m_healthGatePct = nullptr;
    QLabel* m_healthGateLabel = nullptr;

    // Right-Middle: High-Priority FMEA
    QGroupBox* m_fmeaBox = nullptr;
    QLabel* m_fmeaSummaryLabel = nullptr;
    QTableWidget* m_highRiskTable = nullptr;

    // Right-Bottom: Traceability Attention (Suspect & Broken Links)
    QGroupBox* m_attentionBox = nullptr;
    QLabel* m_attentionSummaryLabel = nullptr;
    QPushButton* m_btnReviewSuspect = nullptr;
    QTableWidget* m_attentionTable = nullptr;
};

} // namespace plm
