#pragma once

#include "core/model/DashboardConfig.h"
#include "ui/dashboard/DashboardContext.h"
#include "ui/docks/ProjectExplorerDock.h"

#include <QList>
#include <QMap>
#include <QScrollArea>
#include <QString>

class QWidget;

namespace plm {

class DashboardWidgetBase;
class DashboardWidgetFrame;

// Classic IBM ELM (Jazz Team Server) Column-Zone Canvas:
// - Optional Full-Width Top Banner Zone (column = -1)
// - 1, 2, or 3 fluid proportional columns (QHBoxLayout stretches, minimumWidth = 0)
//   that smoothly shrink when sidebars open/resize (zero horizontal scrollbar!)
// - Native Drag & Drop insertion indicator bar between cards across zones/columns
class DashboardSplitCanvas : public QScrollArea {
    Q_OBJECT

public:
    explicit DashboardSplitCanvas(QWidget* parent = nullptr);

    void rebuildFromTab(const DashboardTab& tab,
                        bool readOnly,
                        const QList<QPair<QString, QString>>& allTabs);

    void refreshAllWidgets(const DashboardDataSnapshot& snap);
    void refreshSingleWidget(const QString& instanceId, const DashboardDataSnapshot& snap);
    void setReadOnly(bool readOnly);

    DashboardWidgetFrame* findFrame(const QString& instanceId) const { return m_frames.value(instanceId, nullptr); }
    QList<DashboardWidgetFrame*> allFrames() const { return m_frames.values(); }

signals:
    void requestDropNewWidget(const QString& widgetTypeId, int targetColumn, int insertIndex);
    void requestMoveWidget(const QString& widgetInstanceId, int targetColumn, int insertIndex);
    void requestAddWidgetToColumn(int targetColumn);

    void widgetCollapsedToggled(const QString& instanceId, bool collapsed);
    void widgetHeightResized(const QString& instanceId, int newHeightPx);
    void widgetRefreshRequested(const QString& instanceId);
    void widgetRenameRequested(const QString& instanceId, const QString& newTitle);
    void widgetAccentChanged(const QString& instanceId, const QString& toneName);
    void widgetDuplicateRequested(const QString& instanceId);
    void widgetMoveToColumnRequested(const QString& instanceId, int targetColumn);
    void widgetMoveToTabRequested(const QString& instanceId, const QString& targetTabId);
    void widgetRemoveRequested(const QString& instanceId);
    void widgetConfigChanged(const QString& instanceId, const QVariantMap& newConfig);
    void widgetMaximizeRequested(const QString& instanceId);

    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenSuspectLinks();
    void requestJumpToSprints();
    void requestSwitchModule(ModuleKind kind);
    void requestSelectProject(const QString& projectRelPath);
    void requestLocateArtifact(const QString& artifactId);
    void requestOpenInTraceability(const QString& artifactId);
    void requestOpenWikiPage(const QString& relMdPath);
    void requestShowGitStatus();

private:
    void wireWidgetSignals(DashboardWidgetBase* body, DashboardWidgetFrame* frame);

    QWidget* m_canvasRoot = nullptr;
    QMap<QString, DashboardWidgetFrame*> m_frames;
    QList<QPair<QString, QString>> m_allTabs;
    bool m_readOnly = false;
};

} // namespace plm
