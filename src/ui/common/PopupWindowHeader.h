#pragma once

#include <QFrame>
#include <QPoint>
#include <QPointer>

class QCoreApplication;
class QDialog;
class QLabel;
class QToolButton;

namespace plm {

// Native-styled header bar installed automatically on popup QDialog windows
// (matching the native floating QDockWidget title bar look-and-feel: title on
// the left, compact raised Maximize/Restore and Close buttons on the right,
// click-drag to move, and double-click to maximize/restore).
class PopupWindowHeader : public QFrame {
    Q_OBJECT

public:
    explicit PopupWindowHeader(QDialog* dialog, QWidget* parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    QString title() const;
    void updateTitle();
    void updateButtons();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void toggleMaximized();
    bool isDialogResizable() const;

    QPointer<QDialog> m_dialog;
    QLabel* m_titleLabel = nullptr;
    QToolButton* m_maxBtn = nullptr;
    QToolButton* m_closeBtn = nullptr;
    bool m_dragging = false;
    QPoint m_dragOffset;
};

// Installs the PopupWindowHeader onto a single QDialog via layout()->setMenuBar().
// Safe to call repeatedly (idempotent). Returns the installed header or nullptr.
PopupWindowHeader* installPopupWindowHeader(QDialog* dialog);

// Installs an application-wide event filter that automatically attaches a
// PopupWindowHeader to every application QDialog when shown. Idempotent.
void installGlobalPopupHeaderFilter(QCoreApplication* app);

} // namespace plm
