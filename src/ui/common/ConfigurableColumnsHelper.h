#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <functional>

class QHeaderView;
class QTimer;
class QWidget;

namespace plm {

class ConfigurableColumnsHelper : public QObject {
    Q_OBJECT

public:
    explicit ConfigurableColumnsHelper(QHeaderView* header,
                                       const QString& settingsKey,
                                       const QList<int>& defaultHiddenCols = {},
                                       QObject* parent = nullptr);

    void applySavedState();
    bool hasSavedWidths() const;
    void applySavedWidths();
    void runWithoutSaving(const std::function<void()>& fn);
    void showColumnsMenu(const QPoint& globalPos);
    void showColumnsMenuUnder(QWidget* anchor);

signals:
    void columnsChanged();

private:
    void saveState() const;
    void saveWidths() const;

    QHeaderView* m_header = nullptr;
    QString m_settingsKey;
    QList<int> m_defaultHidden;
    QTimer* m_saveWidthsTimer = nullptr;
    bool m_suppressSave = false;
};

} // namespace plm
