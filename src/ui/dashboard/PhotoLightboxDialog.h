#pragma once

#include <QDialog>
#include <QString>

class QLineEdit;

namespace plm {

class PhotoLightboxDialog : public QDialog {
    Q_OBJECT
public:
    enum ResultAction {
        NoAction = 0,
        CaptionSaved = 1,
        PhotoRemoved = 2
    };

    PhotoLightboxDialog(const QString& absImagePath,
                        const QString& caption,
                        bool editable = true,
                        QWidget* parent = nullptr);

    ResultAction resultAction() const { return m_action; }
    QString editedCaption() const;

private:
    QLineEdit* m_captionEdit = nullptr;
    ResultAction m_action = NoAction;
};

} // namespace plm
