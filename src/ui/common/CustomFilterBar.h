#pragma once

#include <QDialog>
#include <QList>
#include <QMap>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

class QComboBox;
class QCompleter;
class QDialog;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QVBoxLayout;

namespace plm {

struct FilterFieldDef {
    enum class Kind {
        Text,
        Enum,
        Number,
        Bool
    };

    QString key;
    QString label;
    Kind kind = Kind::Text;
    QStringList enumOptions;
};

struct FilterCondition {
    QString fieldKey;
    QString op;
    QString value;
};

struct CustomViewDef {
    QString name;
    bool builtIn = false;
    bool matchAll = true; // true = AND, false = OR
    QList<FilterCondition> conditions;
};

class CustomFilterBar : public QWidget {
    Q_OBJECT

public:
    explicit CustomFilterBar(const QString& moduleKey,
                             const QList<FilterFieldDef>& fields,
                             const QList<CustomViewDef>& builtInViews,
                             QWidget* parent = nullptr);
    ~CustomFilterBar() override;

    QComboBox* viewCombo() const { return m_viewCombo; }
    QPushButton* toggleButton() const { return m_toggleButton; }
    QDialog* floatingDialog() const { return m_floatingDialog.data(); }

    bool hasActiveFilters() const;
    bool matches(const std::function<QString(const QString& fieldKey)>& valueGetter) const;
    void clearFilters();
    void applySettings();
    void setFieldSuggestions(const QString& fieldKey, const QStringList& suggestions);
    void setAllFieldSuggestions(const QMap<QString, QStringList>& suggestionsByField);

signals:
    void filtersChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct ConditionRow {
        QWidget* container = nullptr;
        QComboBox* fieldCombo = nullptr;
        QComboBox* opCombo = nullptr;
        QLineEdit* valueEdit = nullptr;
        QToolButton* valueDropBtn = nullptr;
        QCompleter* valueCompleter = nullptr;
        QComboBox* valueCombo = nullptr;
        QToolButton* removeBtn = nullptr;
    };

    const FilterFieldDef* findField(const QString& key) const;
    static QList<QPair<QString, QString>> operatorsForKind(FilterFieldDef::Kind kind);
    static bool operatorRequiresValue(const QString& op);
    static bool isConditionActive(const FilterCondition& cond, FilterFieldDef::Kind kind);
    static bool evaluateCondition(const FilterCondition& cond,
                                  FilterFieldDef::Kind kind,
                                  const QString& rawValue);

    void rebuildViewCombo(const QString& selectUserViewName = {});
    void loadUserViews();
    void saveUserViews() const;

    void addConditionRow(const FilterCondition& initial = {});
    void removeConditionRow(ConditionRow* row);
    void clearConditionRows();
    void syncRowWidgetsForFieldAndOp(ConditionRow* row, const QString& desiredOp = {}, const QString& desiredValue = {});
    void syncRowSuggestions(ConditionRow* row);
    void rebuildActiveConditionsAndNotify(bool emitSignal = true);
    void updateToggleButtonBadge();
    void updateDeleteButtonState();

    void onViewComboChanged(int index);
    void onSaveViewClicked();
    void onDeleteViewClicked();

    void ensureFloatingDialog();
    void attachContentToMode(bool floating);
    void setFilterUiOpen(bool open);
    static QString moduleDisplayName(const QString& moduleKey);

    QString m_moduleKey;
    QList<FilterFieldDef> m_fields;
    QList<CustomViewDef> m_builtInViews;
    QList<CustomViewDef> m_userViews;
    QMap<QString, QStringList> m_fieldSuggestions;

    // Inline toolbar controls (owned by parent toolbar layout, not hidden with panel)
    QComboBox* m_viewCombo = nullptr;
    QPushButton* m_toggleButton = nullptr;

    // Shared filter builder content hosted either inline or in floating dialog
    QVBoxLayout* m_inlineLayout = nullptr;
    QFrame* m_contentFrame = nullptr;
    QPointer<QDialog> m_floatingDialog;
    QVBoxLayout* m_floatingHostLayout = nullptr;
    QLabel* m_floatingStatusLabel = nullptr;
    bool m_isFloating = false;
    bool m_floatingPositioned = false;

    // Filter builder controls
    QComboBox* m_matchModeCombo = nullptr;
    QPushButton* m_addBtn = nullptr;
    QPushButton* m_clearBtn = nullptr;
    QPushButton* m_saveViewBtn = nullptr;
    QPushButton* m_deleteViewBtn = nullptr;
    QVBoxLayout* m_rowsLayout = nullptr;

    QList<ConditionRow*> m_rows;
    bool m_matchAll = true;
    QList<FilterCondition> m_activeConditions;
    bool m_suppressNotify = false;
};

} // namespace plm
