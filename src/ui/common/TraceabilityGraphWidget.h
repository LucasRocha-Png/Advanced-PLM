#pragma once

#include "core/model/CommonTypes.h"

#include <QGraphicsView>
#include <QHash>
#include <QList>
#include <QPointF>
#include <QSet>
#include <QString>

class QEvent;
class QGraphicsScene;
class QShowEvent;
class QWheelEvent;

namespace plm {

class GraphNodeItem;
class GraphEdgeItem;
class GraphGroupItem;
class WorkspaceService;

class TraceabilityGraphWidget : public QGraphicsView {
    Q_OBJECT

public:
    enum class NodeDisplayMode {
        TitleFirst,
        IdFirst
    };

    enum class GraphGroupingMode {
        ByProject,
        ByType
    };

    enum class HeaderDirection {
        None,
        Upstream,
        Downstream
    };

    explicit TraceabilityGraphWidget(QWidget* parent = nullptr);
    ~TraceabilityGraphWidget() override;

    void setWorkspaceService(WorkspaceService* ws);
    WorkspaceService* workspaceService() const { return m_ws; }

    void setDisplayMode(NodeDisplayMode mode);
    NodeDisplayMode displayMode() const { return m_displayMode; }

    void setGroupingMode(GraphGroupingMode mode);
    GraphGroupingMode groupingMode() const { return m_groupingMode; }

    void setProjectDisplayLabels(const QHash<QString, QString>& labels);

    void setShowAllEdgeLabels(bool show);
    bool showAllEdgeLabels() const { return m_showAllEdgeLabels; }

    void setLocalGraph(const QString& focusArtifactId,
                       const QList<IndexedArtifactSummary>& artifacts,
                       const QList<IndexedLinkRecord>& links,
                       int maxHops = 2);

    void setGlobalGraph(const QList<IndexedArtifactSummary>& artifacts,
                        const QList<IndexedLinkRecord>& links,
                        const QString& focusArtifactId = {});

    void focusNode(const QString& artifactId);
    void fitGraphToView();
    void zoomIn();
    void zoomOut();
    void resetZoom();
    void clearGraph();

signals:
    void nodeSelected(const QString& artifactId);
    void nodeActivated(const QString& artifactId);
    void nodeFocusRequested(const QString& artifactId);
    void artifactMutated(const QString& artifactId);
    void edgeSelected(const IndexedLinkRecord& link);
    void selectionCleared();

protected:
    void wheelEvent(QWheelEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void drawBackground(QPainter* painter, const QRectF& rect) override;

private:
    friend class GraphNodeItem;
    friend class GraphEdgeItem;

    struct ClusterHeaderSpec {
        QString title;
        QRectF contentRect;
        bool isSectionDivider = false;
        HeaderDirection direction = HeaderDirection::None;
        int hopCount = 0;
        QString tooltip;
    };

    struct CanonicalEdge {
        QString visualSource;
        QString visualTarget;
        QString displayRelation;
        IndexedLinkRecord primaryLink;
        QList<IndexedLinkRecord> mergedLinks;
        bool anySuspect = false;
        bool anyBroken = false;
        bool isReferenceOnly = false;
    };

    QString resolveProjectLabel(const QString& projectPath) const;
    QString resolveDisplayId(const IndexedArtifactSummary& summary) const;
    QString resolveDisplayIdById(const QString& rawId,
                                 const QHash<QString, IndexedArtifactSummary>& byId,
                                 ArtifactType fallbackType = ArtifactType::WorkItem,
                                 const QString& fallbackProj = {}) const;

    QList<CanonicalEdge> buildCanonicalEdges(const QHash<QString, IndexedArtifactSummary>& byId,
                                             const QList<IndexedLinkRecord>& rawLinks) const;

    void buildScene(const QList<IndexedArtifactSummary>& visibleArtifacts,
                    const QList<CanonicalEdge>& canonicalEdges,
                    const QHash<QString, QPointF>& positions,
                    const QHash<QString, int>& columnOf,
                    const QList<ClusterHeaderSpec>& headers,
                    const QString& focusArtifactId);

    void onNodeHovered(const QString& artifactId, bool entered);
    void onNodeDoubleClicked(const QString& artifactId);
    void onNodeFocusRequested(const QString& artifactId);
    void onNodeContextMenu(const QString& artifactId, const QString& fallbackTitle, const QPoint& globalPos);
    void onSceneSelectionChanged();
    void updateSceneBackground();
    void applyZoomFactor(qreal factor);

    WorkspaceService* m_ws = nullptr;
    QGraphicsScene* m_scene = nullptr;
    QHash<QString, GraphNodeItem*> m_nodeItems;
    QList<GraphEdgeItem*> m_edgeItems;
    QList<GraphGroupItem*> m_groupItems;
    QHash<QString, QString> m_projectLabels;
    NodeDisplayMode m_displayMode = NodeDisplayMode::TitleFirst;
    GraphGroupingMode m_groupingMode = GraphGroupingMode::ByProject;
    bool m_showAllEdgeLabels = false;
    bool m_isGlobalMode = false;
    QList<IndexedArtifactSummary> m_lastArtifacts;
    QList<IndexedLinkRecord> m_lastLinks;
    QString m_focusArtifactId;
    QString m_hoveredArtifactId;
    bool m_suppressSelectionSignal = false;
    bool m_needsInitialFit = false;
};

} // namespace plm
