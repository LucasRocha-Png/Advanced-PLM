#include "ui/docks/WorkbenchDockTitleBar.h"
#include "ui/common/AppSettings.h"

#include <QDockWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QStyle>
#include <QToolButton>

namespace plm {

WorkbenchDockTitleBar::WorkbenchDockTitleBar(QDockWidget* dock,
                                             Qt::DockWidgetArea defaultArea,
                                             QWidget* parent)
    : QFrame(parent ? parent : dock),
      m_dock(dock),
      m_defaultArea(defaultArea) {
    setObjectName(QStringLiteral("WorkbenchDockTitleBar"));
    setFrameShape(QFrame::Panel);
    setFrameShadow(QFrame::Raised);
    setLineWidth(1);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Window);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(6, 2, 3, 2);
    lay->setSpacing(2);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("DockTitleLabel"));
    m_titleLabel->setFont(AppSettings::makeBoldFont(m_titleLabel->font()));
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    // Let mouse drag events pass directly through the label to this title bar
    // and up to the parent QDockWidget so Qt's native drag-to-dock always works.
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    lay->addWidget(m_titleLabel, 1);

    m_floatBtn = new QToolButton(this);
    m_floatBtn->setObjectName(QStringLiteral("DockFloatButton"));
    m_floatBtn->setAutoRaise(true);
    m_floatBtn->setFocusPolicy(Qt::NoFocus);
    m_floatBtn->setIconSize(QSize(12, 12));
    m_floatBtn->setFixedSize(18, 18);
    m_floatBtn->setToolTip(tr("Dock / Float"));
    lay->addWidget(m_floatBtn);

    m_closeBtn = new QToolButton(this);
    m_closeBtn->setObjectName(QStringLiteral("DockCloseButton"));
    m_closeBtn->setAutoRaise(true);
    m_closeBtn->setFocusPolicy(Qt::NoFocus);
    m_closeBtn->setIconSize(QSize(12, 12));
    m_closeBtn->setFixedSize(18, 18);
    m_closeBtn->setToolTip(tr("Close"));
    lay->addWidget(m_closeBtn);

    updateTitle();
    updateButtonIcons();

    if (m_dock) {
        connect(m_dock, &QWidget::windowTitleChanged, this, &WorkbenchDockTitleBar::updateTitle);
        connect(m_dock, &QDockWidget::topLevelChanged, this, [this](bool) {
            updateButtonIcons();
        });
        connect(m_dock, &QDockWidget::featuresChanged, this, [this](QDockWidget::DockWidgetFeatures f) {
            if (m_floatBtn) m_floatBtn->setVisible(f.testFlag(QDockWidget::DockWidgetFloatable));
            if (m_closeBtn) m_closeBtn->setVisible(f.testFlag(QDockWidget::DockWidgetClosable));
        });
    }

    connect(m_floatBtn, &QToolButton::clicked, this, &WorkbenchDockTitleBar::toggleFloating);
    connect(m_closeBtn, &QToolButton::clicked, this, [this]() {
        if (m_dock) m_dock->close();
    });
    connect(this, &QWidget::customContextMenuRequested, this, &WorkbenchDockTitleBar::showContextMenu);
}

QSize WorkbenchDockTitleBar::sizeHint() const {
    const QSize base = QFrame::sizeHint();
    return QSize(base.width(), std::max(22, base.height()));
}

QSize WorkbenchDockTitleBar::minimumSizeHint() const {
    return QSize(120, 22);
}

void WorkbenchDockTitleBar::toggleFloating() {
    if (!m_dock) return;
    if (m_dock->isFloating()) {
        auto* mw = qobject_cast<QMainWindow*>(m_dock->parentWidget());
        if (mw && mw->dockWidgetArea(m_dock) == Qt::NoDockWidgetArea) {
            mw->addDockWidget(m_defaultArea, m_dock);
        }
        m_dock->setFloating(false);
        m_dock->show();
        m_dock->raise();
        if (mw) mw->activateWindow();
    } else {
        m_dock->setFloating(true);
    }
    updateButtonIcons();
}

void WorkbenchDockTitleBar::dockToArea(Qt::DockWidgetArea area) {
    if (!m_dock) return;
    auto* mw = qobject_cast<QMainWindow*>(m_dock->parentWidget());
    if (mw) {
        mw->addDockWidget(area, m_dock);
    }
    m_dock->setFloating(false);
    m_dock->show();
    m_dock->raise();
    if (mw) mw->activateWindow();
    updateButtonIcons();
}

void WorkbenchDockTitleBar::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event && event->button() == Qt::LeftButton) {
        toggleFloating();
        event->accept();
        return;
    }
    QFrame::mouseDoubleClickEvent(event);
}

void WorkbenchDockTitleBar::changeEvent(QEvent* event) {
    QFrame::changeEvent(event);
    if (event && (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)) {
        updateButtonIcons();
    }
}

void WorkbenchDockTitleBar::updateTitle() {
    if (!m_titleLabel || !m_dock) return;
    m_titleLabel->setText(m_dock->windowTitle());
    setToolTip(tr("%1 — Drag title bar to dock or tabify; double-click to float/dock; right-click for dock positions")
                   .arg(m_dock->windowTitle()));
}

void WorkbenchDockTitleBar::updateButtonIcons() {
    if (!style()) return;
    if (m_floatBtn) {
        const bool floating = m_dock && m_dock->isFloating();
        m_floatBtn->setIcon(style()->standardIcon(
            floating ? QStyle::SP_TitleBarNormalButton : QStyle::SP_TitleBarMaxButton));
        m_floatBtn->setToolTip(floating ? tr("Dock") : tr("Dock / Float"));
    }
    if (m_closeBtn) {
        m_closeBtn->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    }
}

void WorkbenchDockTitleBar::showContextMenu(const QPoint& pos) {
    if (!m_dock) return;
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("DockTitleBarContextMenu"));

    menu.addAction(tr("Dock Left"),   this, [this]() { dockToArea(Qt::LeftDockWidgetArea); });
    menu.addAction(tr("Dock Right"),  this, [this]() { dockToArea(Qt::RightDockWidgetArea); });
    menu.addAction(tr("Dock Bottom"), this, [this]() { dockToArea(Qt::BottomDockWidgetArea); });
    menu.addAction(tr("Dock Top"),    this, [this]() { dockToArea(Qt::TopDockWidgetArea); });
    menu.addSeparator();
    menu.addAction(m_dock->isFloating() ? tr("Re-Dock") : tr("Float / Undock"),
                   this, &WorkbenchDockTitleBar::toggleFloating);
    menu.addSeparator();
    menu.addAction(tr("Close"), this, [this]() {
        if (m_dock) m_dock->close();
    });

    menu.exec(mapToGlobal(pos));
}

WorkbenchDockTitleBar* installWorkbenchDockTitleBar(QDockWidget* dock,
                                                    Qt::DockWidgetArea defaultArea) {
    Q_UNUSED(defaultArea);
    if (!dock) return nullptr;
    // Keep Qt's 100% native built-in QDockWidget title bar so the OS/desktop
    // theme (e.g., Chicago95 / Windows 95 on X11) and native drag-dock/tabify
    // behavior work seamlessly across all dockable views.
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);
    dock->setFeatures(QDockWidget::DockWidgetClosable |
                      QDockWidget::DockWidgetMovable |
                      QDockWidget::DockWidgetFloatable);
    dock->setMinimumSize(160, 90);
    return nullptr;
}

} // namespace plm
