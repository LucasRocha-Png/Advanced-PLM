#include "ui/dashboard/DashboardWidgetFrame.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/dashboard/DashboardWidgetBase.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QEvent>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

DashboardWidgetFrame::DashboardWidgetFrame(const DashboardWidgetInstance& instance,
                                           const QString& defaultTitle,
                                           const QIcon& icon,
                                           DashboardWidgetBase* bodyWidget,
                                           int columnCount,
                                           bool readOnly,
                                           QWidget* parent)
    : QFrame(parent)
    , m_instance(instance)
    , m_defaultTitle(defaultTitle)
    , m_icon(icon)
    , m_body(bodyWidget)
    , m_columnCount(std::max(1, columnCount))
    , m_readOnly(readOnly) {
    setObjectName(QStringLiteral("DashboardWidgetFrame_%1").arg(instance.instanceId));
    // Pure native OS panel styling (NO forced QPalette::Base white background!)
    setFrameShape(QFrame::Panel);
    setFrameShadow(QFrame::Raised);
    setLineWidth(1);
    setMinimumWidth(0);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // Native Viewlet Header Bar (drag handle + title + compact controls)
    m_headerBar = new QWidget(this);
    m_headerBar->setMinimumHeight(26);
    m_headerBar->setMinimumWidth(0);
    m_headerBar->setCursor(readOnly ? Qt::ArrowCursor : Qt::OpenHandCursor);
    m_headerBar->installEventFilter(this);

    auto* hLay = new QHBoxLayout(m_headerBar);
    hLay->setContentsMargins(7, 3, 4, 3);
    hLay->setSpacing(4);

    m_gripLabel = new QLabel(QStringLiteral("⋮⋮"), m_headerBar);
    m_gripLabel->setForegroundRole(QPalette::PlaceholderText);
    m_gripLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_gripLabel->setVisible(!readOnly);
    hLay->addWidget(m_gripLabel);

    m_iconLabel = new QLabel(m_headerBar);
    m_iconLabel->setPixmap(icon.pixmap(14, 14));
    m_iconLabel->setFixedSize(16, 16);
    m_iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    hLay->addWidget(m_iconLabel);

    m_titleLabel = new QLabel(instance.title.isEmpty() ? defaultTitle : instance.title, m_headerBar);
    m_titleLabel->setFont(AppSettings::makeBoldFont(m_titleLabel->font()));
    m_titleLabel->setMinimumWidth(0);
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_headerBar->setToolTip(readOnly ? m_titleLabel->text()
                                     : tr("%1 — Drag anywhere on header to move or reorder").arg(m_titleLabel->text()));
    hLay->addWidget(m_titleLabel, 1);

    auto makeBtn = [&](const QString& txt, const QIcon& ic, const QString& tip) {
        auto* btn = new QToolButton(m_headerBar);
        btn->setAutoRaise(true);
        btn->setFixedSize(20, 20);
        if (!ic.isNull()) {
            btn->setIcon(ic);
            btn->setIconSize(QSize(13, 13));
        } else {
            btn->setText(txt);
        }
        btn->setToolTip(tip);
        return btn;
    };

    m_btnCollapse = makeBtn(QStringLiteral("▾"), QIcon(), tr("Collapse / Expand widget"));
    m_btnRefresh  = makeBtn(QString(), IconProvider::reload(), tr("Refresh widget"));
    m_btnSettings = makeBtn(QString(), IconProvider::properties(), tr("Configure widget settings"));
    m_btnMaximize = makeBtn(QStringLiteral("⤢"), QIcon(), tr("Maximize widget"));
    m_btnMenu     = makeBtn(QStringLiteral("⋯"), QIcon(), tr("Widget actions"));

    hLay->addWidget(m_btnCollapse);
    hLay->addWidget(m_btnRefresh);
    hLay->addWidget(m_btnSettings);
    hLay->addWidget(m_btnMaximize);
    hLay->addWidget(m_btnMenu);
    outer->addWidget(m_headerBar);

    auto* sep = new QFrame(this);
    sep->setFrameShape(QFrame::HLine);
    sep->setFrameShadow(QFrame::Sunken);
    outer->addWidget(sep);

    // Inline collapsible Settings drawer (native sunken frame, zero white override)
    m_settingsHost = new QFrame(this);
    m_settingsHost->setFrameShape(QFrame::StyledPanel);
    m_settingsHost->setFrameShadow(QFrame::Sunken);
    m_settingsHost->setVisible(false);
    m_settingsLay = new QVBoxLayout(m_settingsHost);
    m_settingsLay->setContentsMargins(8, 6, 8, 6);
    m_settingsLay->setSpacing(6);
    outer->addWidget(m_settingsHost);

    // Body container
    m_bodyHost = new QWidget(this);
    m_bodyHost->setMinimumWidth(0);
    auto* bodyLay = new QVBoxLayout(m_bodyHost);
    bodyLay->setContentsMargins(6, 5, 6, 4);
    bodyLay->setSpacing(4);
    if (m_body) {
        m_body->setParent(m_bodyHost);
        m_body->setMinimumWidth(0);
        bodyLay->addWidget(m_body, 1);
    }
    outer->addWidget(m_bodyHost, 1);

    // Subtle bottom vertical resize grip (double-click resets to natural height)
    m_resizeGrip = new QWidget(this);
    m_resizeGrip->setFixedHeight(5);
    m_resizeGrip->setCursor(readOnly ? Qt::ArrowCursor : Qt::SizeVerCursor);
    m_resizeGrip->setToolTip(readOnly ? QString() : tr("Drag vertically to resize widget height (double-click to reset)"));
    m_resizeGrip->installEventFilter(this);
    outer->addWidget(m_resizeGrip);

    connect(m_btnCollapse, &QToolButton::clicked, this, [this]() {
        setCollapsed(!m_instance.collapsed, true);
    });
    connect(m_btnRefresh, &QToolButton::clicked, this, [this]() {
        emit refreshRequested(m_instance.instanceId);
    });
    connect(m_btnSettings, &QToolButton::clicked, this, &DashboardWidgetFrame::toggleSettingsDrawer);
    connect(m_btnMaximize, &QToolButton::clicked, this, [this]() {
        emit maximizeRequested(m_instance.instanceId);
    });
    connect(m_btnMenu, &QToolButton::clicked, this, [this]() {
        showContextMenu(m_btnMenu->mapToGlobal(QPoint(0, m_btnMenu->height())));
    });

    setReadOnly(readOnly);
    applyCardHeight(m_instance.heightPx);
    setCollapsed(m_instance.collapsed, false);
}

void DashboardWidgetFrame::setReadOnly(bool readOnly) {
    m_readOnly = readOnly;
    m_headerBar->setCursor(readOnly ? Qt::ArrowCursor : Qt::OpenHandCursor);
    m_headerBar->setToolTip(
        readOnly ? tr("%1 — Right-click for widget actions").arg(m_titleLabel->text())
                 : tr("%1 — Drag anywhere on header to move or reorder").arg(m_titleLabel->text()));
    if (m_gripLabel) m_gripLabel->setVisible(!readOnly);
    m_resizeGrip->setCursor(readOnly ? Qt::ArrowCursor : Qt::SizeVerCursor);
    m_resizeGrip->setToolTip(readOnly ? QString()
                                      : tr("Drag vertically to resize widget height (double-click to reset)"));
    m_btnCollapse->setVisible(!readOnly);
    m_btnRefresh->setVisible(!readOnly);
    m_btnMaximize->setVisible(!readOnly);
    m_btnSettings->setVisible(!readOnly);
    m_btnMenu->setVisible(!readOnly);
    if (m_body) {
        m_body->setEditMode(!readOnly);
    }
    if (readOnly && m_settingsHost->isVisible()) {
        m_settingsHost->setVisible(false);
    }
}

void DashboardWidgetFrame::setAvailableTabTargets(const QList<QPair<QString, QString>>& tabs) {
    m_tabTargets = tabs;
}

void DashboardWidgetFrame::setSnapshotForSettings(const DashboardDataSnapshot* snap) {
    m_lastSnap = snap;
}

void DashboardWidgetFrame::setTitleText(const QString& title) {
    m_instance.title = title;
    m_titleLabel->setText(title.isEmpty() ? m_defaultTitle : title);
}

void DashboardWidgetFrame::setAccentTone(const QString& toneName) {
    m_instance.accentTone = toneName;
}

void DashboardWidgetFrame::applyCardHeight(int heightPx) {
    m_instance.heightPx = heightPx;
    if (m_instance.collapsed) return;
    if (heightPx > 0) {
        const int clamped = std::clamp(heightPx, 72, 1200);
        m_bodyHost->setMinimumHeight(clamped);
        m_bodyHost->setMaximumHeight(clamped);
    } else {
        const int defH = m_body ? m_body->defaultMinHeight() : 160;
        // Let banner/KPI/phase widgets fit their exact natural height without excess whitespace
        if (defH <= 115) {
            m_bodyHost->setMinimumHeight(0);
            m_bodyHost->setMaximumHeight(QWIDGETSIZE_MAX);
        } else {
            m_bodyHost->setMinimumHeight(defH);
            m_bodyHost->setMaximumHeight(std::max(defH + 60, 260));
        }
    }
}

void DashboardWidgetFrame::setCollapsed(bool collapsed, bool emitSignal) {
    m_instance.collapsed = collapsed;
    m_bodyHost->setVisible(!collapsed);
    m_resizeGrip->setVisible(!collapsed);
    if (collapsed) {
        m_settingsHost->setVisible(false);
    } else {
        applyCardHeight(m_instance.heightPx);
    }
    m_btnCollapse->setText(collapsed ? QStringLiteral("▸") : QStringLiteral("▾"));
    if (emitSignal) {
        emit collapsedToggled(m_instance.instanceId, collapsed);
    }
}

void DashboardWidgetFrame::toggleSettingsDrawer() {
    if (m_readOnly || !m_body) return;
    if (m_settingsHost->isVisible()) {
        m_settingsHost->setVisible(false);
        return;
    }

    while (QLayoutItem* item = m_settingsLay->takeAt(0)) {
        if (QWidget* w = item->widget()) w->deleteLater();
        delete item;
    }

    const DashboardDataSnapshot emptySnap;
    const DashboardDataSnapshot& snap = m_lastSnap ? *m_lastSnap : emptySnap;
    QWidget* editor = m_body->createSettingsEditor(
        snap,
        [this](const QVariantMap& updatedCfg) {
            m_instance.config = updatedCfg;
            m_body->applyConfig(updatedCfg);
            m_settingsHost->setVisible(false);
            emit configChanged(m_instance.instanceId, updatedCfg);
        },
        m_settingsHost);

    if (!editor) {
        auto* info = new QLabel(tr("This widget has no extra parameters. Use the menu (⋯) to rename or change accent color."), m_settingsHost);
        info->setWordWrap(true);
        info->setForegroundRole(QPalette::PlaceholderText);
        m_settingsLay->addWidget(info);
    } else {
        m_settingsLay->addWidget(editor);
    }

    if (m_instance.collapsed) {
        setCollapsed(false, true);
    }
    m_settingsHost->setVisible(true);
}

void DashboardWidgetFrame::contextMenuEvent(QContextMenuEvent* event) {
    if (!event) return;
    showContextMenu(event->globalPos());
    event->accept();
}

void DashboardWidgetFrame::showContextMenu(const QPoint& globalPos) {
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("DashboardWidgetContextMenu"));

    menu.addAction(m_instance.collapsed ? tr("Expand Widget") : tr("Collapse Widget"), this, [this]() {
        setCollapsed(!m_instance.collapsed, true);
    });
    menu.addAction(IconProvider::reload(), tr("Refresh Widget"), this, [this]() {
        emit refreshRequested(m_instance.instanceId);
    });
    menu.addAction(tr("Maximize Widget"), this, [this]() {
        emit maximizeRequested(m_instance.instanceId);
    });

    if (m_readOnly) {
        menu.exec(globalPos);
        return;
    }

    menu.addSeparator();
    menu.addAction(IconProvider::properties(), tr("Configure Settings..."), this,
                   &DashboardWidgetFrame::toggleSettingsDrawer);
    menu.addAction(IconProvider::rename(), tr("Rename Widget..."), this, [this]() {
        bool ok = false;
        const QString cur = m_instance.title.isEmpty() ? m_defaultTitle : m_instance.title;
        const QString val = QInputDialog::getText(this, tr("Rename Widget"),
                                                  tr("Widget title (leave empty for default):"),
                                                  QLineEdit::Normal, cur, &ok);
        if (ok) {
            const QString cleaned = (val.trimmed() == m_defaultTitle) ? QString() : val.trimmed();
            setTitleText(cleaned);
            emit renameRequested(m_instance.instanceId, cleaned);
        }
    });

    QMenu* moveColMenu = menu.addMenu(tr("Move to Zone / Column"));
    QAction* actTop = moveColMenu->addAction(tr("Top Full-Width Banner"), this, [this]() {
        emit moveToColumnRequested(m_instance.instanceId, kDashboardTopZoneColumn);
    });
    actTop->setCheckable(true);
    actTop->setChecked(m_instance.column == kDashboardTopZoneColumn);
    for (int c = 0; c < m_columnCount; ++c) {
        QAction* actCol = moveColMenu->addAction(tr("Column %1").arg(c + 1), this, [this, c]() {
            emit moveToColumnRequested(m_instance.instanceId, c);
        });
        actCol->setCheckable(true);
        actCol->setChecked(m_instance.column == c);
    }

    menu.addAction(IconProvider::clone(), tr("Duplicate Widget"), this, [this]() {
        emit duplicateRequested(m_instance.instanceId);
    });

    if (m_tabTargets.size() > 1) {
        QMenu* moveMenu = menu.addMenu(tr("Move to Tab"));
        for (const auto& [tid, tname] : m_tabTargets) {
            moveMenu->addAction(tname, this, [this, tid]() {
                emit moveToTabRequested(m_instance.instanceId, tid);
            });
        }
    }

    menu.addSeparator();
    menu.addAction(IconProvider::del(), tr("Remove Widget"), this, [this]() {
        emit removeRequested(m_instance.instanceId);
    });

    menu.exec(globalPos);
}

bool DashboardWidgetFrame::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_headerBar && !m_readOnly) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_dragStartPos = me->pos();
                m_dragging = true;
            }
        } else if (event->type() == QEvent::MouseMove && m_dragging) {
            auto* me = static_cast<QMouseEvent*>(event);
            if ((me->buttons() & Qt::LeftButton) &&
                (me->pos() - m_dragStartPos).manhattanLength() >= QApplication::startDragDistance()) {
                m_dragging = false;
                auto* drag = new QDrag(this);
                auto* mime = new QMimeData();
                mime->setData(QString::fromLatin1(kMimeMoveWidget), m_instance.instanceId.toUtf8());
                drag->setMimeData(mime);
                QPixmap preview = m_headerBar->grab();
                if (!preview.isNull()) {
                    drag->setPixmap(preview);
                    drag->setHotSpot(QPoint(std::min(24, preview.width() / 2), preview.height() / 2));
                }
                drag->exec(Qt::MoveAction);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_dragging = false;
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                bool ok = false;
                const QString cur = m_instance.title.isEmpty() ? m_defaultTitle : m_instance.title;
                const QString val = QInputDialog::getText(this, tr("Rename Widget"),
                                                          tr("Widget title:"),
                                                          QLineEdit::Normal, cur, &ok);
                if (ok) {
                    const QString cleaned = (val.trimmed() == m_defaultTitle) ? QString() : val.trimmed();
                    setTitleText(cleaned);
                    emit renameRequested(m_instance.instanceId, cleaned);
                }
                return true;
            }
        }
    } else if (watched == m_resizeGrip && !m_readOnly && !m_instance.collapsed) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_resizing = true;
                m_resizeStartY = me->globalPosition().toPoint().y();
                m_resizeStartH = m_bodyHost->height();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_resizing) {
            auto* me = static_cast<QMouseEvent*>(event);
            const int dy = me->globalPosition().toPoint().y() - m_resizeStartY;
            const int newH = std::clamp(m_resizeStartH + dy, 72, 1200);
            applyCardHeight(newH);
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_resizing) {
            m_resizing = false;
            emit heightResized(m_instance.instanceId, m_instance.heightPx);
            return true;
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            applyCardHeight(0);
            emit heightResized(m_instance.instanceId, 0);
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

} // namespace plm
