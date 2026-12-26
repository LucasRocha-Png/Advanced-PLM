#pragma once

#include "core/model/CommonTypes.h"

#include <QList>
#include <QString>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QSplitter;
class QStackedWidget;

namespace plm {

class WorkspaceService;
class TraceabilityGraphWidget;
class HistoryDiffWidget;

class TraceabilityView : public QWidget {
    Q_OBJECT

public:
    explicit TraceabilityView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void refresh();
    void focusArtifact(const QString& artifactId);

signals:
    void artifactSelected(const QString& artifactId);
    void openArtifactRequested(const QString& artifactId);

private:
    enum FilterMode {
        ModeAllItems = 0,
        ModeConnectedOnly = 1,
        ModeSuspectOnly = 2,
        ModeOrphansOnly = 3,
        ModeFocusNeighborhood = 4
    };

    void syncProjectDisplayLabels();
    void rebuildGraph();
    void repopulateRelationCombo();
    void updateKpiSummary(const QList<IndexedArtifactSummary>& artifacts,
                          const QList<IndexedLinkRecord>& links);
    void showEmptyInspector();
    void showNodeInspector(const QString& artifactId);
    void showEdgeInspector(const IndexedLinkRecord& link);
    bool matchesTypeFilter(ArtifactType type) const;

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QList<IndexedArtifactSummary> m_allArtifacts;
    QList<IndexedLinkRecord> m_allLinks;

    QString m_selectedArtifactId;
    QString m_focusArtifactId;
    IndexedLinkRecord m_selectedEdge;
    bool m_hasSelectedEdge = false;

    // Toolbar controls
    QLineEdit* m_searchEdit = nullptr;
    QCheckBox* m_chkReq = nullptr;
    QCheckBox* m_chkTasks = nullptr;
    QCheckBox* m_chkTests = nullptr;
    QCheckBox* m_chkFmea = nullptr;
    QCheckBox* m_chkWiki = nullptr;
    QComboBox* m_relationCombo = nullptr;
    QComboBox* m_modeCombo = nullptr;
    QComboBox* m_groupCombo = nullptr;
    QComboBox* m_labelCombo = nullptr;
    QCheckBox* m_chkEdgeLabels = nullptr;
    QSpinBox* m_depthSpin = nullptr;

    // KPI strip
    QLabel* m_kpiLabel = nullptr;

    // Main split
    QSplitter* m_splitter = nullptr;
    TraceabilityGraphWidget* m_graph = nullptr;
    QGroupBox* m_inspectorGroup = nullptr;
    QStackedWidget* m_inspectorStack = nullptr;

    // Inspector Page 1: Node details
    QLabel* m_nodeIdLbl = nullptr;
    QLabel* m_nodeTypeLbl = nullptr;
    QLabel* m_nodeTitleLbl = nullptr;
    QLabel* m_nodeStatusLbl = nullptr;
    QLabel* m_nodeVersionLbl = nullptr;
    QLabel* m_nodeProjectLbl = nullptr;
    QLabel* m_nodeOutgoingLbl = nullptr;
    QLabel* m_nodeIncomingLbl = nullptr;
    QLabel* m_nodeSuspectLbl = nullptr;
    QPushButton* m_btnOpenNode = nullptr;
    QPushButton* m_btnFocusNeighborhood = nullptr;
    QPushButton* m_btnClearFocus = nullptr;

    // Inspector Page 2: Edge details
    QLabel* m_edgeSummaryLbl = nullptr;
    QLabel* m_edgeHealthLbl = nullptr;
    HistoryDiffWidget* m_edgeDiffWidget = nullptr;
    QPushButton* m_btnOpenSource = nullptr;
    QPushButton* m_btnOpenTarget = nullptr;
    QPushButton* m_btnMarkReviewed = nullptr;
};

} // namespace plm
