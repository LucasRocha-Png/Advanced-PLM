#include "ui/common/PopupWindowHeader.h"

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QMessageBox>
#include <QMouseEvent>
#include <QStyle>
#include <QToolButton>
#include <QWindow>
#include <algorithm>

namespace plm {

namespace {

constexpr const char* kHeaderInstalledProp = "_plm_popup_header_installed";
constexpr const char* kFilterInstalledProp = "_plm_popup_header_filter_installed";

bool shouldSkipDialog(QDialog* dlg) {
    if (!dlg) return true;
    if (!dlg->isWindow()) return true;
    if (dlg->windowFlags().testFlag(Qt::FramelessWindowHint)) return true;
    if (qobject_cast<QFileDialog*>(dlg)) return true;
    if (dlg->inherits("QColorDialog") ||
        dlg->inherits("QFontDialog") ||
        dlg->inherits("QPrintDialog") ||
        dlg->inherits("QPageSetupDialog")) {
        return true;
    }
    return false;
}

class GlobalPopupHeaderFilter : public QObject {
public:
    explicit GlobalPopupHeaderFilter(QObject* parent = nullptr)
        : QObject(parent) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event && event->type() == QEvent::Show) {
            if (auto* dlg = qobject_cast<QDialog*>(watched)) {
                installPopupWindowHeader(dlg);
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

} // namespace

PopupWindowHeader::PopupWindowHeader(QDialog* dialog, QWidget* parent)
    : QFrame(parent ? parent : dialog),
      m_dialog(dialog) {
    setObjectName(QStringLiteral("PopupWindowHeader"));
    setFrameShape(QFrame::Panel);
    setFrameShadow(QFrame::Raised);
    setLineWidth(1);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Window);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(6, 2, 3, 2);
    lay->setSpacing(2);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("PopupHeaderTitleLabel"));
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    lay->addWidget(m_titleLabel, 1);

    m_maxBtn = new QToolButton(this);
    m_maxBtn->setObjectName(QStringLiteral("PopupHeaderMaxButton"));
    m_maxBtn->setAutoRaise(false);
    m_maxBtn->setFocusPolicy(Qt::NoFocus);
    m_maxBtn->setIconSize(QSize(11, 11));
    m_maxBtn->setFixedSize(17, 17);
    lay->addWidget(m_maxBtn);

    m_closeBtn = new QToolButton(this);
    m_closeBtn->setObjectName(QStringLiteral("PopupHeaderCloseButton"));
    m_closeBtn->setAutoRaise(false);
    m_closeBtn->setFocusPolicy(Qt::NoFocus);
    m_closeBtn->setIconSize(QSize(11, 11));
    m_closeBtn->setFixedSize(17, 17);
    m_closeBtn->setToolTip(tr("Close"));
    lay->addWidget(m_closeBtn);

    updateTitle();
    updateButtons();

    if (m_dialog) {
        m_dialog->installEventFilter(this);
        connect(m_dialog, &QWidget::windowTitleChanged, this, &PopupWindowHeader::updateTitle);
    }

    connect(m_maxBtn, &QToolButton::clicked, this, &PopupWindowHeader::toggleMaximized);
    connect(m_closeBtn, &QToolButton::clicked, this, [this]() {
        if (m_dialog) m_dialog->close();
    });
}

QSize PopupWindowHeader::sizeHint() const {
    const QSize base = QFrame::sizeHint();
    return QSize(base.width(), std::max(23, base.height()));
}

QSize PopupWindowHeader::minimumSizeHint() const {
    return QSize(120, 23);
}

QString PopupWindowHeader::title() const {
    return m_titleLabel ? m_titleLabel->text() : QString();
}

void PopupWindowHeader::updateTitle() {
    if (!m_titleLabel) return;
    QString t = m_dialog ? m_dialog->windowTitle().trimmed() : QString();
    if (t.isEmpty()) {
        t = QApplication::applicationDisplayName();
    }
    m_titleLabel->setText(t);
}

bool PopupWindowHeader::isDialogResizable() const {
    if (!m_dialog) return false;
    if (qobject_cast<QMessageBox*>(m_dialog.data())) return false;
    const QSize minSz = m_dialog->minimumSize();
    const QSize maxSz = m_dialog->maximumSize();
    if (minSz.width() > 0 && minSz.width() == maxSz.width() &&
        minSz.height() > 0 && minSz.height() == maxSz.height()) {
        return false;
    }
    return true;
}

void PopupWindowHeader::updateButtons() {
    if (!style()) return;
    if (m_maxBtn) {
        const bool resizable = isDialogResizable();
        m_maxBtn->setVisible(resizable);
        const bool maxed = m_dialog && m_dialog->isMaximized();
        m_maxBtn->setIcon(style()->standardIcon(
            maxed ? QStyle::SP_TitleBarNormalButton : QStyle::SP_TitleBarMaxButton));
        m_maxBtn->setToolTip(maxed ? tr("Restore") : tr("Maximize"));
    }
    if (m_closeBtn) {
        m_closeBtn->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    }
}

void PopupWindowHeader::toggleMaximized() {
    if (!m_dialog || !isDialogResizable()) return;
    if (m_dialog->isMaximized()) {
        m_dialog->showNormal();
    } else {
        m_dialog->showMaximized();
    }
    updateButtons();
}

void PopupWindowHeader::mousePressEvent(QMouseEvent* event) {
    if (event && event->button() == Qt::LeftButton && m_dialog) {
        if (QWindow* wh = m_dialog->windowHandle()) {
            if (wh->startSystemMove()) {
                event->accept();
                return;
            }
        }
        m_dragging = true;
        m_dragOffset = event->globalPosition().toPoint() - m_dialog->frameGeometry().topLeft();
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void PopupWindowHeader::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragging && m_dialog && event && (event->buttons() & Qt::LeftButton)) {
        m_dialog->move(event->globalPosition().toPoint() - m_dragOffset);
        event->accept();
        return;
    }
    QFrame::mouseMoveEvent(event);
}

void PopupWindowHeader::mouseReleaseEvent(QMouseEvent* event) {
    if (m_dragging && event && event->button() == Qt::LeftButton) {
        m_dragging = false;
        event->accept();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

void PopupWindowHeader::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event && event->button() == Qt::LeftButton && isDialogResizable()) {
        toggleMaximized();
        event->accept();
        return;
    }
    QFrame::mouseDoubleClickEvent(event);
}

void PopupWindowHeader::changeEvent(QEvent* event) {
    QFrame::changeEvent(event);
    if (event && (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)) {
        updateButtons();
    }
}

bool PopupWindowHeader::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_dialog && event) {
        if (event->type() == QEvent::WindowStateChange) {
            updateButtons();
        }
    }
    return QFrame::eventFilter(watched, event);
}

PopupWindowHeader* installPopupWindowHeader(QDialog* dialog) {
    if (shouldSkipDialog(dialog)) return nullptr;
    if (dialog->property(kHeaderInstalledProp).toBool()) {
        return dialog->findChild<PopupWindowHeader*>(QStringLiteral("PopupWindowHeader"),
                                                     Qt::FindDirectChildrenOnly);
    }

    QLayout* lay = dialog->layout();
    if (!lay || lay->menuBar() != nullptr) return nullptr;

    auto* header = new PopupWindowHeader(dialog, dialog);
    lay->setMenuBar(header);
    dialog->setProperty(kHeaderInstalledProp, true);

    const int headerH = header->sizeHint().height();
    const bool fixedHeight =
        dialog->minimumHeight() == dialog->maximumHeight() &&
        dialog->minimumHeight() > 0 &&
        dialog->minimumHeight() < QWIDGETSIZE_MAX;
    if (fixedHeight) {
        dialog->setFixedHeight(dialog->height() + headerH);
    } else if (!dialog->testAttribute(Qt::WA_Resized)) {
        dialog->adjustSize();
    } else {
        const QSize minHint = dialog->minimumSizeHint();
        if (dialog->height() < minHint.height()) {
            dialog->resize(std::max(dialog->width(), minHint.width()), minHint.height());
        }
    }
    header->updateButtons();
    return header;
}

void installGlobalPopupHeaderFilter(QCoreApplication* app) {
    if (!app) return;
    if (app->property(kFilterInstalledProp).toBool()) return;
    app->setProperty(kFilterInstalledProp, true);
    auto* filter = new GlobalPopupHeaderFilter(app);
    app->installEventFilter(filter);
}

} // namespace plm
