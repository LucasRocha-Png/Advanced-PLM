#include "ui/editors/OptionalDateEdit.h"

#include <QCheckBox>
#include <QDate>
#include <QDateEdit>
#include <QHBoxLayout>
#include <QSignalBlocker>

namespace plm {

OptionalDateEdit::OptionalDateEdit(QWidget* parent)
    : QWidget(parent) {
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(4);

    m_check = new QCheckBox(this);
    m_check->setToolTip(tr("Check to specify a date; uncheck to leave unset"));
    lay->addWidget(m_check, 0);

    m_dateEdit = new QDateEdit(QDate::currentDate(), this);
    m_dateEdit->setCalendarPopup(true);
    m_dateEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    m_dateEdit->setEnabled(false);
    lay->addWidget(m_dateEdit, 1);

    setFocusProxy(m_dateEdit);

    connect(m_check, &QCheckBox::toggled, this, [this](bool) {
        updateEnabledState();
        emit dateChanged();
    });
    connect(m_dateEdit, &QDateEdit::dateChanged, this, [this](const QDate&) {
        if (m_check->isChecked()) {
            emit dateChanged();
        }
    });
}

QString OptionalDateEdit::isoDate() const {
    if (!m_check || !m_dateEdit || !m_check->isChecked()) {
        return {};
    }
    return m_dateEdit->date().toString(QStringLiteral("yyyy-MM-dd"));
}

void OptionalDateEdit::setIsoDate(const QString& iso) {
    if (!m_check || !m_dateEdit) return;

    const QSignalBlocker blockCheck(m_check);
    const QSignalBlocker blockDate(m_dateEdit);

    const QString trimmed = iso.trimmed();
    QDate parsed = QDate::fromString(trimmed, Qt::ISODate);
    if (!parsed.isValid() && !trimmed.isEmpty()) {
        parsed = QDate::fromString(trimmed, QStringLiteral("yyyy-MM-dd"));
    }

    if (parsed.isValid()) {
        m_dateEdit->setDate(parsed);
        m_check->setChecked(true);
    } else {
        m_check->setChecked(false);
    }
    updateEnabledState();
}

void OptionalDateEdit::setReadOnly(bool ro) {
    m_readOnly = ro;
    updateEnabledState();
}

bool OptionalDateEdit::hasDate() const {
    return m_check && m_check->isChecked();
}

void OptionalDateEdit::updateEnabledState() {
    if (!m_check || !m_dateEdit) return;
    m_check->setEnabled(!m_readOnly);
    m_dateEdit->setReadOnly(m_readOnly);
    m_dateEdit->setEnabled(!m_readOnly && m_check->isChecked());
}

} // namespace plm
