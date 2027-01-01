#pragma once

#include "core/model/DashboardConfig.h"
#include "ui/dashboard/DashboardContext.h"

#include <QFrame>
#include <QIcon>
#include <QPoint>
#include <QString>
#include <QStringList>

class QLabel;
class QToolButton;
class QVBoxLayout;
class QWidget;

namespace plm {

class DashboardWidgetBase;

// Pure native-Qt dashboard widget container:
// - Inherits OS theme natively (QPalette::Window, zero forced white QPalette::Base!)
// - Shrinks smoothly when sidebars open (minimumWidth = 0)
// - Drag handle on header to move/reorder across dashboard columns
// - Bottom vertical resize grip to adjust card height freely
// - Inline collapsible Settings drawer, collapse, refresh, maximize & context menu
class DashboardWidgetFrame : public QFrame {
    Q_OBJECT

public:
    static constexpr const char* kMimeMoveWidget = "application/x-plm-dashboard-widget-move";
    static constexpr const char* kMimeNewWidget  = "application/x-plm-dashboard-widget-new";

    DashboardWidgetFrame(const DashboardWidgetInstance& instance,
                         const QString& defaultTitle,
                         const QIcon& icon,
                         DashboardWidgetBase* bodyWidget,
                         int columnCount,
                         bool readOnly,
                         QWidget* parent = nullptr);

    QString instanceId() const { return m_instance.instanceId; }
    const DashboardWidgetInstance& instance() const { return m_instance; }
    DashboardWidgetBase* bodyWidget() const { return m_body; }

    void setReadOnly(bool readOnly);
    void setAvailableTabTargets(const QList<QPair<QString, QString>>& tabs);
    void setSnapshotForSettings(const DashboardDataSnapshot* snap);
    void setTitleText(const QString& title);
    void setAccentTone(const QString& toneName);
    void setCollapsed(bool collapsed, bool emitSignal = false);
    void applyCardHeight(int heightPx);
    void toggleSettingsDrawer();

signals:
    void collapsedToggled(const QString& instanceId, bool collapsed);
    void heightResized(const QString& instanceId, int newHeightPx);
    void refreshRequested(const QString& instanceId);
    void renameRequested(const QString& instanceId, const QString& newTitle);
    void accentChanged(const QString& instanceId, const QString& toneName);
    void duplicateRequested(const QString& instanceId);
    void moveToColumnRequested(const QString& instanceId, int targetColumn);
    void moveToTabRequested(const QString& instanceId, const QString& targetTabId);
    void removeRequested(const QString& instanceId);
    void configChanged(const QString& instanceId, const QVariantMap& newConfig);
    void maximizeRequested(const QString& instanceId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void showContextMenu(const QPoint& globalPos);

    DashboardWidgetInstance m_instance;
    QString m_defaultTitle;
    QIcon m_icon;
    DashboardWidgetBase* m_body = nullptr;
    const DashboardDataSnapshot* m_lastSnap = nullptr;
    int m_columnCount = 2;
    bool m_readOnly = false;
    QList<QPair<QString, QString>> m_tabTargets;

    QWidget* m_headerBar = nullptr;
    QLabel* m_gripLabel = nullptr;
    QLabel* m_iconLabel = nullptr;
    QLabel* m_titleLabel = nullptr;
    QToolButton* m_btnCollapse = nullptr;
    QToolButton* m_btnRefresh = nullptr;
    QToolButton* m_btnSettings = nullptr;
    QToolButton* m_btnMaximize = nullptr;
    QToolButton* m_btnMenu = nullptr;

    QFrame* m_settingsHost = nullptr;
    QVBoxLayout* m_settingsLay = nullptr;
    QWidget* m_bodyHost = nullptr;
    QWidget* m_resizeGrip = nullptr;

    QPoint m_dragStartPos;
    bool m_dragging = false;
    bool m_resizing = false;
    int m_resizeStartY = 0;
    int m_resizeStartH = 0;
};

} // namespace plm
