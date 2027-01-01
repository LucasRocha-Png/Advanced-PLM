#pragma once

#include "ui/common/AppSettings.h"

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QSplitter>
#include <QString>
#include <QTimer>

namespace plm {

// Persists a QSplitter's user-dragged proportions in QSettings under "splitters/<key>".
// Only user drags (splitterMoved) write state, and restoration runs on the next event
// loop tick so constructor defaults (setSizes/setStretchFactor) are cleanly overridden
// when the user has previously customized the split.
inline void bindPersistentSplitter(QSplitter* splitter, const QString& key) {
    if (!splitter || key.isEmpty()) return;
    if (splitter->objectName().isEmpty()) {
        splitter->setObjectName(QStringLiteral("PersistentSplitter_%1").arg(key));
    }
    const QString settingsKey = QStringLiteral("splitters/") + key;
    const QPointer<QSplitter> guard(splitter);

    QTimer::singleShot(0, splitter, [guard, settingsKey]() {
        if (!guard) return;
        const QByteArray saved = AppSettings::store().value(settingsKey).toByteArray();
        if (!saved.isEmpty()) {
            guard->restoreState(saved);
        }
    });

    QObject::connect(splitter, &QSplitter::splitterMoved, splitter, [guard, settingsKey](int, int) {
        if (!guard) return;
        QSettings s = AppSettings::store();
        s.setValue(settingsKey, guard->saveState());
    });
}

} // namespace plm
