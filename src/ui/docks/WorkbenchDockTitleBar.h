#pragma once

#include <QFrame>

class QDockWidget;
class QLabel;
class QToolButton;

namespace plm {

// Native Qt title bar installed on every QDockWidget so that dragging the dock
// inside its client area always drives Qt's native docking/tabifying engine
// (solving X11/XFCE4 window manager hijack when floating), while also providing
// double-click toggle, Float/Dock & Close buttons, and a right-click Dock menu.
class WorkbenchDockTitleBar : public QFrame {
    Q_OBJECT

public:
    explicit WorkbenchDockTitleBar(QDockWidget* dock,
                                   Qt::DockWidgetArea defaultArea = Qt::LeftDockWidgetArea,
                                   QWidget* parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    void toggleFloating();
    void dockToArea(Qt::DockWidgetArea area);

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void updateTitle();
    void updateButtonIcons();
    void showContextMenu(const QPoint& pos);

    QDockWidget* m_dock = nullptr;
    Qt::DockWidgetArea m_defaultArea = Qt::LeftDockWidgetArea;
    QLabel* m_titleLabel = nullptr;
    QToolButton* m_floatBtn = nullptr;
    QToolButton* m_closeBtn = nullptr;
};

WorkbenchDockTitleBar* installWorkbenchDockTitleBar(
    QDockWidget* dock,
    Qt::DockWidgetArea defaultArea = Qt::LeftDockWidgetArea);

} // namespace plm
