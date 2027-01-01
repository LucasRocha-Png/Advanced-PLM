#include "ui/dashboard/PhotoLightboxDialog.h"
#include "ui/common/IconProvider.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace plm {

PhotoLightboxDialog::PhotoLightboxDialog(const QString& absImagePath,
                                         const QString& caption,
                                         bool editable,
                                         QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("ProjectPhotoLightboxDialog"));
    setWindowTitle(caption.isEmpty() ? QFileInfo(absImagePath).fileName() : caption);
    resize(820, 600);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setAlignment(Qt::AlignCenter);

    auto* imgLabel = new QLabel(scroll);
    imgLabel->setAlignment(Qt::AlignCenter);
    QPixmap pm(absImagePath);
    if (!pm.isNull()) {
        if (pm.width() > 1200 || pm.height() > 900) {
            pm = pm.scaled(1200, 900, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        imgLabel->setPixmap(pm);
    } else {
        imgLabel->setText(tr("Image file not found:\n%1").arg(absImagePath));
    }
    scroll->setWidget(imgLabel);
    lay->addWidget(scroll, 1);

    auto* bottom = new QHBoxLayout();
    bottom->setSpacing(6);

    auto* capLbl = new QLabel(tr("Caption:"), this);
    m_captionEdit = new QLineEdit(caption, this);
    m_captionEdit->setPlaceholderText(tr("Optional caption..."));
    m_captionEdit->setReadOnly(!editable);
    bottom->addWidget(capLbl);
    bottom->addWidget(m_captionEdit, 1);

    if (editable) {
        auto* btnSave = new QPushButton(IconProvider::save(), tr("Save Caption"), this);
        auto* btnDel  = new QPushButton(IconProvider::del(), tr("Remove Photo"), this);
        connect(btnSave, &QPushButton::clicked, this, [this]() {
            m_action = CaptionSaved;
            accept();
        });
        connect(btnDel, &QPushButton::clicked, this, [this]() {
            if (QMessageBox::question(this, tr("Remove Photo"),
                                      tr("Remove this photo from the widget?")) == QMessageBox::Yes) {
                m_action = PhotoRemoved;
                accept();
            }
        });
        bottom->addWidget(btnSave);
        bottom->addWidget(btnDel);
    }

    auto* btnClose = new QPushButton(tr("Close"), this);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::reject);
    bottom->addWidget(btnClose);
    lay->addLayout(bottom);
}

QString PhotoLightboxDialog::editedCaption() const {
    return m_captionEdit ? m_captionEdit->text().trimmed() : QString();
}

} // namespace plm
