#pragma once

#include "core/model/LifecycleArtifacts.h"
#include "core/model/WorkItem.h"

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QScrollArea;

namespace plm {

class WorkspaceService;

namespace detail {
class KanbanLaneListWidget;
}

class KanbanBoardWidget : public QWidget {
    Q_OBJECT

public:
    enum class SwimlaneMode {
        None = 0,
        ByParentEpic,
        ByOwner,
        ByPriority,
        BySprint,
        ByType
    };
    Q_ENUM(SwimlaneMode)

    enum class CardDensity {
        Compact = 0,
        Standard,
        Detailed
    };
    Q_ENUM(CardDensity)

    explicit KanbanBoardWidget(WorkspaceService* ws, QWidget* parent = nullptr);

    void setWorkItems(const QList<WorkItem>& filteredItems,
                      const QList<WorkItem>& allItems,
                      const QList<Sprint>& sprints,
                      const QSet<QString>& suspectIds = {});

    void setSwimlaneMode(SwimlaneMode mode);
    SwimlaneMode swimlaneMode() const { return m_swimlaneMode; }

    void setCardDensity(CardDensity density);
    CardDensity cardDensity() const { return m_cardDensity; }

    void setVisibleColumns(const QStringList& cols);
    QStringList visibleColumns() const { return m_visibleCols; }

    void setWipLimit(const QString& status, int limit);
    int wipLimit(const QString& status) const;

    void setColumnCollapsed(const QString& status, bool collapsed);
    bool isColumnCollapsed(const QString& status) const;

    void expandAllSwimlanes();
    void collapseAllSwimlanes();

    void showColumnsAndWipMenu(const QPoint& globalPos);
    void selectCard(const QString& workItemId);

    QString kpiSummaryText() const;
    int visibleColumnCount() const;
    int visibleSwimlaneCount() const;
    bool isColumnOverWip(const QString& status) const;

signals:
    void artifactSelected(const QString& workItemId);
    void requestOpenArtifactEditor(const QString& workItemId);
    void requestContextMenu(const QString& workItemId, const QPoint& globalPos);
    void requestQuickCreate(const QString& defaultStatus,
                            plm::KanbanBoardWidget::SwimlaneMode laneMode,
                            const QString& laneKey);
    void cardMoved(const QString& workItemId,
                   const QString& newStatus,
                   plm::KanbanBoardWidget::SwimlaneMode laneMode,
                   const QString& targetLaneKey);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct SwimlaneGroup {
        QString key;
        QString title;
        QList<WorkItem> items;
    };

    void loadSettings();
    void saveSwimlaneMode() const;
    void saveCardDensity() const;
    void saveVisibleColumns() const;
    void saveWipLimit(const QString& status, int limit) const;
    void saveCollapsedColumns() const;

    void updateControlsBarState();
    void updateKpiSummary();
    void rebuildBoard();
    void buildColumnsOnlyBoard();
    void buildSwimlaneBoard();
    void syncStickyHeaderScrollbarPadding();

    QList<SwimlaneGroup> buildSwimlaneGroups() const;
    QString laneKeyForItem(const WorkItem& w, const QMap<QString, WorkItem>& allById) const;
    QString resolveEpicGroupId(const WorkItem& w, const QMap<QString, WorkItem>& allById) const;
    QSet<QString> computeBlockedByDepIds() const;

    detail::KanbanLaneListWidget* createLaneList(const QString& status,
                                                 const QString& laneKey,
                                                 const QList<WorkItem>& items,
                                                 bool compactEmptyHeight,
                                                 QWidget* parent);
    void handleLaneSelectionChanged(detail::KanbanLaneListWidget* sourceLane, const QString& workItemId);
    void handleLaneDrop(const QString& workItemId, const QString& targetStatus, const QString& targetLaneKey);
    void promptWipLimitDialog(const QString& status);
    void showEmptyLaneContextMenu(const QString& status, const QString& laneKey, const QPoint& globalPos);

    WorkspaceService* m_ws = nullptr;

    QList<WorkItem> m_filteredItems;
    QList<WorkItem> m_allItems;
    QList<Sprint> m_sprints;
    QSet<QString> m_suspectIds;
    QSet<QString> m_blockedByDepIds;

    SwimlaneMode m_swimlaneMode = SwimlaneMode::None;
    CardDensity m_cardDensity = CardDensity::Standard;
    QStringList m_visibleCols;
    QMap<QString, int> m_wipLimits;
    QSet<QString> m_collapsedCols;
    QSet<QString> m_collapsedLanes;

    QString m_selectedWorkItemId;
    int m_visibleSwimlaneCount = 0;
    bool m_syncingSelection = false;

    // Controls bar widgets
    QComboBox* m_swimlaneCombo = nullptr;
    QComboBox* m_densityCombo = nullptr;
    QPushButton* m_expandLanesBtn = nullptr;
    QPushButton* m_collapseLanesBtn = nullptr;
    QLabel* m_kpiLabel = nullptr;

    // Board viewport widgets
    QScrollArea* m_stickyHeaderScroll = nullptr;
    QWidget* m_stickyHeaderSpacer = nullptr;
    QScrollArea* m_boardScroll = nullptr;
    QList<detail::KanbanLaneListWidget*> m_allLanes;
};

} // namespace plm

Q_DECLARE_METATYPE(plm::KanbanBoardWidget::SwimlaneMode)
Q_DECLARE_METATYPE(plm::KanbanBoardWidget::CardDensity)
