#pragma once

#include "core/service/AutoTagEngine.h"

#include <QList>
#include <QStringList>
#include <QWidget>

class QCompleter;
class QEvent;
class QLabel;
class QLayout;
class QLineEdit;
class QStringListModel;

namespace plm {

class TagEditorWidget : public QWidget {
    Q_OBJECT

public:
    explicit TagEditorWidget(QWidget* parent = nullptr);

    void setManualTags(const QStringList& tags);
    QStringList manualTags() const { return m_manualTags; }

    void setAutoTags(const QList<TagBadge>& autoTags);
    QList<TagBadge> autoTags() const { return m_autoTags; }

    void setSuggestions(const QStringList& suggestions);

    void setReadOnly(bool readOnly);
    bool isReadOnly() const { return m_readOnly; }
    void commitPendingInput();

signals:
    void tagsChanged(const QStringList& manualTags);

protected:
    void changeEvent(QEvent* event) override;

private:
    void rebuildChips();
    void tryAddTag(const QString& rawTag);
    void removeManualTagAt(int index);
    static QStringList normalizeTagList(const QStringList& raw);

    QWidget* m_chipsHost = nullptr;
    QLayout* m_flowLayout = nullptr;
    QLabel* m_emptyLabel = nullptr;
    QLineEdit* m_input = nullptr;
    QCompleter* m_completer = nullptr;
    QStringListModel* m_suggestionsModel = nullptr;

    QStringList m_manualTags;
    QList<TagBadge> m_autoTags;
    QList<QWidget*> m_chipWidgets;
    bool m_readOnly = false;
    bool m_handlingCompleter = false;
};

} // namespace plm
