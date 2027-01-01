#pragma once

#include <QString>
#include <QWidget>

class QCheckBox;
class QDateEdit;

namespace plm {

// Native nullable ISO date picker (YYYY-MM-DD):
// Combines a compact QCheckBox (date set / unset) with a calendar-popup QDateEdit.
// Uses 100% native Qt widgets & QPalette so OS themes (e.g. Chicago95) are inherited cleanly.
class OptionalDateEdit : public QWidget {
    Q_OBJECT

public:
    explicit OptionalDateEdit(QWidget* parent = nullptr);

    QString isoDate() const;
    void setIsoDate(const QString& iso);
    void setReadOnly(bool ro);
    bool isReadOnly() const { return m_readOnly; }
    bool hasDate() const;

    QCheckBox* checkBox() const { return m_check; }
    QDateEdit* dateEdit() const { return m_dateEdit; }

signals:
    void dateChanged();

private:
    void updateEnabledState();

    QCheckBox* m_check = nullptr;
    QDateEdit* m_dateEdit = nullptr;
    bool m_readOnly = false;
};

} // namespace plm
