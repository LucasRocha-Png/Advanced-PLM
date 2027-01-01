#pragma once

#include "core/model/CommonTypes.h"

#include <QList>
#include <QString>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace plm {

class WorkspaceService;
class TraceabilityGraphWidget;

class TraceabilityView : public QWidget {
    Q_OBJECT

public:
    explicit TraceabilityView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void refresh();
    void scheduleRefresh();
    void focusArtifact(const QString& artifactId);
    void clearFocus();

signals:
    void artifactSelected(const QString& artifactId);
    void focusSelectionChanged(const QString& artifactId);
    void edgeSelected(const IndexedLinkRecord& link);
    void selectionCleared();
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
    bool matchesTypeFilter(ArtifactType type) const;

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    bool m_refreshPending = false;
    QList<IndexedArtifactSummary> m_allArtifacts;
    QList<IndexedLinkRecord> m_allLinks;

    QString m_selectedArtifactId;
    QString m_focusArtifactId;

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
    QPushButton* m_btnClearFocus = nullptr;

    // KPI strip
    QLabel* m_kpiLabel = nullptr;

    // Full-width Traceability Graph (inspection unified in Properties / Inspector dock)
    TraceabilityGraphWidget* m_graph = nullptr;
};

} // namespace plm
