#include "ui/common/CustomFilterBar.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"

#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QStringListModel>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace plm {

namespace {

constexpr int kViewTypeRole = Qt::UserRole + 1;
constexpr int kViewNameRole = Qt::UserRole + 2;

QString defaultOperatorForKind(FilterFieldDef::Kind kind) {
    switch (kind) {
    case FilterFieldDef::Kind::Text:   return QStringLiteral("contains");
    case FilterFieldDef::Kind::Enum:   return QStringLiteral("eq");
    case FilterFieldDef::Kind::Number: return QStringLiteral("gte");
    case FilterFieldDef::Kind::Bool:   return QStringLiteral("is_true");
    }
    return QStringLiteral("contains");
}

QStringList normalizeSuggestions(const QStringList& suggestions) {
    QStringList cleaned;
    QSet<QString> seen;
    cleaned.reserve(suggestions.size());
    seen.reserve(suggestions.size());
    for (const QString& raw : suggestions) {
        const QString t = raw.trimmed();
        if (t.isEmpty()) continue;
        const QString lower = t.toLower();
        if (seen.contains(lower)) continue;
        seen.insert(lower);
        cleaned.append(t);
    }
    std::sort(cleaned.begin(), cleaned.end(), [](const QString& a, const QString& b) {
        const int cmp = a.compare(b, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a < b);
    });
    return cleaned;
}

} // namespace

CustomFilterBar::CustomFilterBar(const QString& moduleKey,
                                 const QList<FilterFieldDef>& fields,
                                 const QList<CustomViewDef>& builtInViews,
                                 QWidget* parent)
    : QWidget(parent),
      m_moduleKey(moduleKey),
      m_fields(fields),
      m_builtInViews(builtInViews) {
    for (auto& v : m_builtInViews) {
        v.builtIn = true;
    }

    // Inline toolbar controls (parented to the host view so they remain visible while this panel is collapsed)
    m_viewCombo = new QComboBox(parent);
    m_viewCombo->setMinimumWidth(165);
    m_viewCombo->setToolTip(tr("Select a built-in or saved custom view"));

    m_toggleButton = new QPushButton(parent);
    m_toggleButton->setIcon(IconProvider::filter());
    m_toggleButton->setCheckable(true);
    m_toggleButton->setChecked(false);
    m_toggleButton->setToolTip(tr("Filters"));

    // Inline container layout (hosts m_contentFrame when floating mode is disabled)
    m_inlineLayout = new QVBoxLayout(this);
    m_inlineLayout->setContentsMargins(0, 0, 0, 0);
    m_inlineLayout->setSpacing(0);

    m_contentFrame = new QFrame(this);
    m_contentFrame->setFrameShape(QFrame::StyledPanel);
    m_contentFrame->setFrameShadow(QFrame::Plain);
    m_contentFrame->setAutoFillBackground(true);

    auto* frameLayout = new QVBoxLayout(m_contentFrame);
    frameLayout->setContentsMargins(8, 6, 8, 6);
    frameLayout->setSpacing(6);

    auto* headerBar = new QHBoxLayout();
    headerBar->setContentsMargins(0, 0, 0, 0);
    headerBar->setSpacing(6);

    auto* matchLabel = new QLabel(tr("Match:"), m_contentFrame);
    m_matchModeCombo = new QComboBox(m_contentFrame);
    m_matchModeCombo->addItem(tr("All conditions (AND)"), true);
    m_matchModeCombo->addItem(tr("Any condition (OR)"), false);

    m_addBtn = new QPushButton(tr("+ Add Filter"), m_contentFrame);
    m_clearBtn = new QPushButton(tr("Clear"), m_contentFrame);
    m_saveViewBtn = new QPushButton(tr("Save View..."), m_contentFrame);
    m_deleteViewBtn = new QPushButton(tr("Delete View"), m_contentFrame);
    m_deleteViewBtn->setEnabled(false);

    headerBar->addWidget(matchLabel);
    headerBar->addWidget(m_matchModeCombo);
    headerBar->addWidget(m_addBtn);
    headerBar->addWidget(m_clearBtn);
    headerBar->addStretch(1);
    headerBar->addWidget(m_saveViewBtn);
    headerBar->addWidget(m_deleteViewBtn);

    m_rowsLayout = new QVBoxLayout();
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(4);

    frameLayout->addLayout(headerBar);
    frameLayout->addLayout(m_rowsLayout);
    m_inlineLayout->addWidget(m_contentFrame);

    // Collapsed by default (0px height until toggled open)
    setVisible(false);

    if (parent) {
        parent->installEventFilter(this);
    }

    attachContentToMode(AppSettings::floatingFilters());

    loadUserViews();
    rebuildViewCombo();

    connect(m_toggleButton, &QPushButton::toggled, this, [this](bool checked) {
        setFilterUiOpen(checked);
    });

    connect(m_viewCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CustomFilterBar::onViewComboChanged);

    connect(m_matchModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        m_matchAll = m_matchModeCombo->currentData().toBool();
        rebuildActiveConditionsAndNotify(true);
    });

    connect(m_addBtn, &QPushButton::clicked, this, [this]() {
        addConditionRow();
    });

    connect(m_clearBtn, &QPushButton::clicked, this, &CustomFilterBar::clearFilters);
    connect(m_saveViewBtn, &QPushButton::clicked, this, &CustomFilterBar::onSaveViewClicked);
    connect(m_deleteViewBtn, &QPushButton::clicked, this, &CustomFilterBar::onDeleteViewClicked);
}

CustomFilterBar::~CustomFilterBar() {
    if (m_floatingDialog) {
        m_floatingDialog->deleteLater();
    }
}

const FilterFieldDef* CustomFilterBar::findField(const QString& key) const {
    for (const auto& f : m_fields) {
        if (f.key == key) return &f;
    }
    return nullptr;
}

QList<QPair<QString, QString>> CustomFilterBar::operatorsForKind(FilterFieldDef::Kind kind) {
    switch (kind) {
    case FilterFieldDef::Kind::Text:
        return {
            {QStringLiteral("contains"),     tr("contains")},
            {QStringLiteral("not_contains"), tr("does not contain")},
            {QStringLiteral("eq"),           tr("equals")},
            {QStringLiteral("neq"),          tr("does not equal")},
            {QStringLiteral("starts_with"),  tr("starts with")},
            {QStringLiteral("empty"),        tr("is empty")},
            {QStringLiteral("not_empty"),    tr("is not empty")}
        };
    case FilterFieldDef::Kind::Enum:
        return {
            {QStringLiteral("eq"),        tr("is")},
            {QStringLiteral("neq"),       tr("is not")},
            {QStringLiteral("in"),        tr("is any of (comma-sep)")},
            {QStringLiteral("empty"),     tr("is empty")},
            {QStringLiteral("not_empty"), tr("is not empty")}
        };
    case FilterFieldDef::Kind::Number:
        return {
            {QStringLiteral("eq"),  tr("=")},
            {QStringLiteral("neq"), tr("!=")},
            {QStringLiteral("gt"),  tr(">")},
            {QStringLiteral("gte"), tr(">=")},
            {QStringLiteral("lt"),  tr("<")},
            {QStringLiteral("lte"), tr("<=")}
        };
    case FilterFieldDef::Kind::Bool:
        return {
            {QStringLiteral("is_true"),  tr("is true")},
            {QStringLiteral("is_false"), tr("is false")}
        };
    }
    return {};
}

bool CustomFilterBar::operatorRequiresValue(const QString& op) {
    return op != QLatin1String("empty")
        && op != QLatin1String("not_empty")
        && op != QLatin1String("is_true")
        && op != QLatin1String("is_false");
}

bool CustomFilterBar::isConditionActive(const FilterCondition& cond, FilterFieldDef::Kind kind) {
    if (cond.fieldKey.isEmpty() || cond.op.isEmpty()) return false;
    if (!operatorRequiresValue(cond.op)) return true;
    const QString trimmed = cond.value.trimmed();
    if (trimmed.isEmpty()) return false;
    if (kind == FilterFieldDef::Kind::Number) {
        bool ok = false;
        trimmed.toDouble(&ok);
        return ok;
    }
    return true;
}

bool CustomFilterBar::evaluateCondition(const FilterCondition& cond,
                                        FilterFieldDef::Kind kind,
                                        const QString& rawValue) {
    const QString op = cond.op;
    const QString target = cond.value.trimmed();
    const QString val = rawValue.trimmed();

    if (kind == FilterFieldDef::Kind::Bool) {
        const bool isTrue = (val.compare(QLatin1String("1"), Qt::CaseInsensitive) == 0
                          || val.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0
                          || val.compare(QLatin1String("yes"), Qt::CaseInsensitive) == 0);
        if (op == QLatin1String("is_true"))  return isTrue;
        if (op == QLatin1String("is_false")) return !isTrue;
        return false;
    }

    if (op == QLatin1String("empty"))     return val.isEmpty();
    if (op == QLatin1String("not_empty")) return !val.isEmpty();

    if (kind == FilterFieldDef::Kind::Number) {
        bool okVal = false;
        bool okTarget = false;
        const double numVal = val.toDouble(&okVal);
        const double numTarget = target.toDouble(&okTarget);
        if (!okVal || !okTarget) return false;
        constexpr double kEps = 1e-9;
        if (op == QLatin1String("eq"))  return std::abs(numVal - numTarget) < kEps;
        if (op == QLatin1String("neq")) return std::abs(numVal - numTarget) >= kEps;
        if (op == QLatin1String("gt"))  return numVal > numTarget;
        if (op == QLatin1String("gte")) return numVal >= numTarget;
        if (op == QLatin1String("lt"))  return numVal < numTarget;
        if (op == QLatin1String("lte")) return numVal <= numTarget;
        return false;
    }

    if (kind == FilterFieldDef::Kind::Enum) {
        if (op == QLatin1String("eq"))  return val.compare(target, Qt::CaseInsensitive) == 0;
        if (op == QLatin1String("neq")) return val.compare(target, Qt::CaseInsensitive) != 0;
        if (op == QLatin1String("in")) {
            const QStringList parts = target.split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (const QString& part : parts) {
                if (val.compare(part.trimmed(), Qt::CaseInsensitive) == 0) {
                    return true;
                }
            }
            return false;
        }
        return false;
    }

    // FilterFieldDef::Kind::Text
    if (op == QLatin1String("contains"))     return val.contains(target, Qt::CaseInsensitive);
    if (op == QLatin1String("not_contains")) return !val.contains(target, Qt::CaseInsensitive);
    if (op == QLatin1String("eq"))           return val.compare(target, Qt::CaseInsensitive) == 0;
    if (op == QLatin1String("neq"))          return val.compare(target, Qt::CaseInsensitive) != 0;
    if (op == QLatin1String("starts_with"))  return val.startsWith(target, Qt::CaseInsensitive);
    return false;
}

bool CustomFilterBar::hasActiveFilters() const {
    return !m_activeConditions.isEmpty();
}

bool CustomFilterBar::matches(const std::function<QString(const QString& fieldKey)>& valueGetter) const {
    if (m_activeConditions.isEmpty()) return true;

    for (const auto& cond : m_activeConditions) {
        const FilterFieldDef* f = findField(cond.fieldKey);
        const FilterFieldDef::Kind kind = f ? f->kind : FilterFieldDef::Kind::Text;
        const QString val = valueGetter ? valueGetter(cond.fieldKey) : QString();
        const bool ok = evaluateCondition(cond, kind, val);
        if (m_matchAll && !ok) return false;
        if (!m_matchAll && ok) return true;
    }
    return m_matchAll;
}

void CustomFilterBar::clearFilters() {
    m_suppressNotify = true;
    {
        const QSignalBlocker b(m_viewCombo);
        m_viewCombo->setCurrentIndex(0);
    }
    {
        const QSignalBlocker b(m_matchModeCombo);
        m_matchModeCombo->setCurrentIndex(0);
    }
    m_matchAll = true;
    clearConditionRows();
    m_suppressNotify = false;

    updateDeleteButtonState();
    rebuildActiveConditionsAndNotify(true);
}

void CustomFilterBar::rebuildViewCombo(const QString& selectUserViewName) {
    const QSignalBlocker blocker(m_viewCombo);
    m_viewCombo->clear();

    m_viewCombo->addItem(tr("All Items (Default)"));
    m_viewCombo->setItemData(0, QStringLiteral("default"), kViewTypeRole);

    if (!m_builtInViews.isEmpty()) {
        m_viewCombo->insertSeparator(m_viewCombo->count());
        for (const auto& v : m_builtInViews) {
            const int idx = m_viewCombo->count();
            m_viewCombo->addItem(v.name);
            m_viewCombo->setItemData(idx, QStringLiteral("builtin"), kViewTypeRole);
            m_viewCombo->setItemData(idx, v.name, kViewNameRole);
        }
    }

    if (!m_userViews.isEmpty()) {
        m_viewCombo->insertSeparator(m_viewCombo->count());
        for (const auto& v : m_userViews) {
            const int idx = m_viewCombo->count();
            m_viewCombo->addItem(v.name);
            m_viewCombo->setItemData(idx, QStringLiteral("user"), kViewTypeRole);
            m_viewCombo->setItemData(idx, v.name, kViewNameRole);
        }
    }

    int targetIdx = 0;
    if (!selectUserViewName.isEmpty()) {
        for (int i = 0; i < m_viewCombo->count(); ++i) {
            if (m_viewCombo->itemData(i, kViewTypeRole).toString() == QLatin1String("user")
                && m_viewCombo->itemData(i, kViewNameRole).toString() == selectUserViewName) {
                targetIdx = i;
                break;
            }
        }
    }
    m_viewCombo->setCurrentIndex(targetIdx);
    updateDeleteButtonState();
}

void CustomFilterBar::loadUserViews() {
    m_userViews.clear();
    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    const QByteArray raw = s.value(QStringLiteral("custom_views/%1").arg(m_moduleKey)).toByteArray();
    if (raw.isEmpty()) return;

    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isArray()) return;

    const QJsonArray arr = doc.array();
    for (const QJsonValue& val : arr) {
        if (!val.isObject()) continue;
        const QJsonObject obj = val.toObject();
        CustomViewDef view;
        view.name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (view.name.isEmpty()) continue;
        view.builtIn = false;
        view.matchAll = obj.value(QStringLiteral("matchAll")).toBool(true);
        const QJsonArray condArr = obj.value(QStringLiteral("conditions")).toArray();
        for (const QJsonValue& cVal : condArr) {
            if (!cVal.isObject()) continue;
            const QJsonObject cObj = cVal.toObject();
            FilterCondition cond;
            cond.fieldKey = cObj.value(QStringLiteral("fieldKey")).toString();
            cond.op = cObj.value(QStringLiteral("op")).toString();
            cond.value = cObj.value(QStringLiteral("value")).toString();
            if (!cond.fieldKey.isEmpty() && !cond.op.isEmpty()) {
                view.conditions.append(cond);
            }
        }
        m_userViews.append(view);
    }
}

void CustomFilterBar::saveUserViews() const {
    QJsonArray arr;
    for (const auto& view : m_userViews) {
        QJsonObject obj;
        obj.insert(QStringLiteral("name"), view.name);
        obj.insert(QStringLiteral("matchAll"), view.matchAll);
        QJsonArray condArr;
        for (const auto& cond : view.conditions) {
            QJsonObject cObj;
            cObj.insert(QStringLiteral("fieldKey"), cond.fieldKey);
            cObj.insert(QStringLiteral("op"), cond.op);
            cObj.insert(QStringLiteral("value"), cond.value);
            condArr.append(cObj);
        }
        obj.insert(QStringLiteral("conditions"), condArr);
        arr.append(obj);
    }

    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    s.setValue(QStringLiteral("custom_views/%1").arg(m_moduleKey),
               QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void CustomFilterBar::addConditionRow(const FilterCondition& initial) {
    if (m_fields.isEmpty()) return;

    auto* row = new ConditionRow();
    row->container = new QWidget(this);
    auto* lay = new QHBoxLayout(row->container);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(6);

    row->fieldCombo = new QComboBox(row->container);
    row->fieldCombo->setMinimumWidth(140);
    for (const auto& f : m_fields) {
        row->fieldCombo->addItem(f.label, f.key);
    }

    row->opCombo = new QComboBox(row->container);
    row->opCombo->setMinimumWidth(145);

    row->valueEdit = new QLineEdit(row->container);
    row->valueEdit->setMinimumWidth(180);
    row->valueEdit->setPlaceholderText(tr("Value..."));

    row->valueDropBtn = new QToolButton(row->container);
    row->valueDropBtn->setText(QStringLiteral("\u25BE"));
    row->valueDropBtn->setFixedWidth(24);
    row->valueDropBtn->setAutoRaise(true);
    row->valueDropBtn->setToolTip(tr("Show suggestions"));
    row->valueDropBtn->setVisible(false);

    row->valueCombo = new QComboBox(row->container);
    row->valueCombo->setMinimumWidth(180);

    row->removeBtn = new QToolButton(row->container);
    row->removeBtn->setText(QStringLiteral("\u00D7"));
    row->removeBtn->setFixedWidth(24);
    row->removeBtn->setAutoRaise(true);
    row->removeBtn->setToolTip(tr("Remove filter condition"));

    lay->addWidget(row->fieldCombo);
    lay->addWidget(row->opCombo);
    lay->addWidget(row->valueEdit, 1);
    lay->addWidget(row->valueDropBtn);
    lay->addWidget(row->valueCombo, 1);
    lay->addWidget(row->removeBtn);

    if (!initial.fieldKey.isEmpty()) {
        const int fIdx = row->fieldCombo->findData(initial.fieldKey);
        if (fIdx >= 0) {
            row->fieldCombo->setCurrentIndex(fIdx);
        }
    }

    m_rows.append(row);
    m_rowsLayout->addWidget(row->container);

    syncRowWidgetsForFieldAndOp(row, initial.op, initial.value);

    connect(row->fieldCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, row]() {
        syncRowWidgetsForFieldAndOp(row);
        rebuildActiveConditionsAndNotify(true);
    });
    connect(row->opCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, row]() {
        const QString curOp = row->opCombo->currentData().toString();
        const QString curVal = row->valueCombo->isVisible() ? row->valueCombo->currentText() : row->valueEdit->text();
        syncRowWidgetsForFieldAndOp(row, curOp, curVal);
        rebuildActiveConditionsAndNotify(true);
    });
    connect(row->valueEdit, &QLineEdit::textChanged, this, [this]() {
        rebuildActiveConditionsAndNotify(true);
    });
    connect(row->valueDropBtn, &QToolButton::clicked, this, [row]() {
        if (!row || !row->valueCompleter || !row->valueEdit || !row->valueDropBtn) return;
        if (row->valueEdit->completer() != row->valueCompleter) return;
        QAbstractItemView* popup = row->valueCompleter->popup();
        if (popup && popup->isVisible()) {
            popup->hide();
            return;
        }
        row->valueEdit->setFocus();
        row->valueCompleter->setCompletionPrefix(QString());
        const int width = std::max(row->valueEdit->width() + row->valueDropBtn->width(), 220);
        row->valueCompleter->complete(QRect(0, 0, width, row->valueEdit->height()));
    });
    connect(row->valueCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        rebuildActiveConditionsAndNotify(true);
    });
    connect(row->removeBtn, &QToolButton::clicked, this, [this, row]() {
        removeConditionRow(row);
    });

    if (!m_suppressNotify) {
        rebuildActiveConditionsAndNotify(true);
    }
}

void CustomFilterBar::removeConditionRow(ConditionRow* row) {
    const int idx = m_rows.indexOf(row);
    if (idx < 0) return;
    m_rows.removeAt(idx);
    m_rowsLayout->removeWidget(row->container);
    row->container->deleteLater();
    delete row;
    rebuildActiveConditionsAndNotify(true);
}

void CustomFilterBar::clearConditionRows() {
    for (ConditionRow* row : m_rows) {
        m_rowsLayout->removeWidget(row->container);
        row->container->deleteLater();
        delete row;
    }
    m_rows.clear();
}

void CustomFilterBar::syncRowWidgetsForFieldAndOp(ConditionRow* row,
                                                  const QString& desiredOp,
                                                  const QString& desiredValue) {
    if (!row) return;
    const QString fieldKey = row->fieldCombo->currentData().toString();
    const FilterFieldDef* field = findField(fieldKey);
    const FilterFieldDef::Kind kind = field ? field->kind : FilterFieldDef::Kind::Text;

    // Populate operators for the selected field's kind
    const auto ops = operatorsForKind(kind);
    {
        const QSignalBlocker b(row->opCombo);
        row->opCombo->clear();
        for (const auto& pair : ops) {
            row->opCombo->addItem(pair.second, pair.first);
        }
        const QString targetOp = desiredOp.isEmpty() ? defaultOperatorForKind(kind) : desiredOp;
        const int opIdx = row->opCombo->findData(targetOp);
        row->opCombo->setCurrentIndex(opIdx >= 0 ? opIdx : 0);
    }

    const QString activeOp = row->opCombo->currentData().toString();
    const bool needsVal = operatorRequiresValue(activeOp);
    const bool useEnumCombo = needsVal
        && kind == FilterFieldDef::Kind::Enum
        && (activeOp == QLatin1String("eq") || activeOp == QLatin1String("neq"))
        && field && !field->enumOptions.isEmpty();

    if (!needsVal) {
        row->valueEdit->setVisible(false);
        row->valueCombo->setVisible(false);
    } else if (useEnumCombo) {
        row->valueEdit->setVisible(false);
        row->valueCombo->setVisible(true);
        const QSignalBlocker b(row->valueCombo);
        row->valueCombo->clear();
        for (const QString& opt : field->enumOptions) {
            row->valueCombo->addItem(opt, opt);
        }
        if (!desiredValue.isEmpty()) {
            int optIdx = row->valueCombo->findText(desiredValue, Qt::MatchFixedString);
            if (optIdx < 0) {
                row->valueCombo->addItem(desiredValue, desiredValue);
                optIdx = row->valueCombo->count() - 1;
            }
            row->valueCombo->setCurrentIndex(optIdx);
        }
    } else {
        row->valueCombo->setVisible(false);
        row->valueEdit->setVisible(true);
        const QSignalBlocker b(row->valueEdit);
        if (kind == FilterFieldDef::Kind::Enum && activeOp == QLatin1String("in")) {
            row->valueEdit->setPlaceholderText(tr("Comma-separated values (e.g. A, B)"));
        } else if (kind == FilterFieldDef::Kind::Number) {
            row->valueEdit->setPlaceholderText(tr("Numeric value..."));
        } else {
            row->valueEdit->setPlaceholderText(tr("Value..."));
        }
        row->valueEdit->setText(desiredValue);
    }

    syncRowSuggestions(row);
}

void CustomFilterBar::syncRowSuggestions(ConditionRow* row) {
    if (!row || !row->valueEdit || !row->valueDropBtn || !row->fieldCombo || !row->opCombo) return;
    const QString fieldKey = row->fieldCombo->currentData().toString();
    const FilterFieldDef* field = findField(fieldKey);
    const FilterFieldDef::Kind kind = field ? field->kind : FilterFieldDef::Kind::Text;
    const QString activeOp = row->opCombo->currentData().toString();
    const bool showSuggestions = (kind == FilterFieldDef::Kind::Text || kind == FilterFieldDef::Kind::Number)
                              && operatorRequiresValue(activeOp)
                              && !row->valueEdit->isHidden();
    const QStringList suggestions = showSuggestions
        ? m_fieldSuggestions.value(fieldKey)
        : QStringList{};

    if (!suggestions.isEmpty()) {
        if (!row->valueCompleter) {
            auto* model = new QStringListModel(suggestions, row->container);
            row->valueCompleter = new QCompleter(model, row->container);
            row->valueCompleter->setCompletionMode(QCompleter::PopupCompletion);
            row->valueCompleter->setCaseSensitivity(Qt::CaseInsensitive);
            row->valueCompleter->setFilterMode(Qt::MatchContains);
            row->valueCompleter->setMaxVisibleItems(10);
            if (QAbstractItemView* popup = row->valueCompleter->popup()) {
                popup->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
                popup->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
                if (auto* lv = qobject_cast<QListView*>(popup)) {
                    lv->setUniformItemSizes(true);
                }
            }
        } else if (auto* model = qobject_cast<QStringListModel*>(row->valueCompleter->model())) {
            model->setStringList(suggestions);
        } else {
            row->valueCompleter->setModel(new QStringListModel(suggestions, row->valueCompleter));
        }
        if (row->valueEdit->completer() != row->valueCompleter) {
            row->valueEdit->setCompleter(row->valueCompleter);
        }
        row->valueDropBtn->setVisible(true);
    } else {
        if (row->valueCompleter && row->valueCompleter->popup()) {
            row->valueCompleter->popup()->hide();
        }
        row->valueDropBtn->setVisible(false);
        if (row->valueEdit->completer()) {
            row->valueEdit->setCompleter(nullptr);
        }
    }
}

void CustomFilterBar::setFieldSuggestions(const QString& fieldKey, const QStringList& suggestions) {
    const QStringList cleaned = normalizeSuggestions(suggestions);
    if (cleaned.isEmpty()) {
        m_fieldSuggestions.remove(fieldKey);
    } else {
        m_fieldSuggestions.insert(fieldKey, cleaned);
    }
    for (ConditionRow* row : m_rows) {
        if (row && row->fieldCombo && row->fieldCombo->currentData().toString() == fieldKey) {
            syncRowSuggestions(row);
        }
    }
}

void CustomFilterBar::setAllFieldSuggestions(const QMap<QString, QStringList>& suggestionsByField) {
    m_fieldSuggestions.clear();
    for (auto it = suggestionsByField.cbegin(); it != suggestionsByField.cend(); ++it) {
        const QStringList cleaned = normalizeSuggestions(it.value());
        if (!cleaned.isEmpty()) {
            m_fieldSuggestions.insert(it.key(), cleaned);
        }
    }
    for (ConditionRow* row : m_rows) {
        syncRowSuggestions(row);
    }
}

void CustomFilterBar::rebuildActiveConditionsAndNotify(bool emitSignal) {
    m_activeConditions.clear();
    for (const ConditionRow* row : m_rows) {
        FilterCondition cond;
        cond.fieldKey = row->fieldCombo->currentData().toString();
        cond.op = row->opCombo->currentData().toString();
        if (operatorRequiresValue(cond.op)) {
            cond.value = !row->valueCombo->isHidden()
                ? row->valueCombo->currentText()
                : row->valueEdit->text();
        }
        const FilterFieldDef* f = findField(cond.fieldKey);
        const FilterFieldDef::Kind kind = f ? f->kind : FilterFieldDef::Kind::Text;
        if (isConditionActive(cond, kind)) {
            m_activeConditions.append(cond);
        }
    }

    updateToggleButtonBadge();

    if (emitSignal && !m_suppressNotify) {
        emit filtersChanged();
    }
}

void CustomFilterBar::updateToggleButtonBadge() {
    const int n = m_activeConditions.size();
    if (m_toggleButton) {
        if (n > 0) {
            m_toggleButton->setText(QString::number(n));
            m_toggleButton->setToolTip(tr("Filters (%1 active)").arg(n));
        } else {
            m_toggleButton->setText(QString());
            m_toggleButton->setToolTip(tr("Filters"));
        }
    }
    if (m_floatingStatusLabel) {
        if (n > 0) {
            m_floatingStatusLabel->setText(tr("%1 active filter(s)").arg(n));
        } else {
            m_floatingStatusLabel->setText(tr("No active filters"));
        }
    }
}

QString CustomFilterBar::moduleDisplayName(const QString& moduleKey) {
    if (moduleKey == QLatin1String("requirements")) return tr("Requirements");
    if (moduleKey == QLatin1String("tasks"))        return tr("Plans & Tasks");
    if (moduleKey == QLatin1String("schedule"))     return tr("Schedule");
    if (moduleKey == QLatin1String("tests"))        return tr("Tests");
    if (moduleKey == QLatin1String("fmea"))         return tr("FMEA");
    return moduleKey;
}

void CustomFilterBar::ensureFloatingDialog() {
    if (m_floatingDialog) return;

    // Use standard Qt::Dialog parented to the main window (same as "New Requirement" dialog)
    // so tiling window managers (i3, sway, etc.) float it automatically via _NET_WM_WINDOW_TYPE_DIALOG.
    QWidget* owner = window() ? window() : static_cast<QWidget*>(this);
    m_floatingDialog = new QDialog(owner);
    m_floatingDialog->setObjectName(QStringLiteral("FloatingFilterDialog_%1").arg(m_moduleKey));
    m_floatingDialog->setWindowTitle(tr("Filters — %1").arg(moduleDisplayName(m_moduleKey)));
    m_floatingDialog->setWindowIcon(IconProvider::filter());
    m_floatingDialog->setModal(false);
    m_floatingDialog->setMinimumSize(600, 220);
    m_floatingDialog->resize(680, 270);
    m_floatingDialog->installEventFilter(this);

    auto* dlgLay = new QVBoxLayout(m_floatingDialog);
    dlgLay->setContentsMargins(8, 8, 8, 8);
    dlgLay->setSpacing(6);

    auto* scroll = new QScrollArea(m_floatingDialog);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* scrollHost = new QWidget(scroll);
    m_floatingHostLayout = new QVBoxLayout(scrollHost);
    m_floatingHostLayout->setContentsMargins(0, 0, 0, 0);
    m_floatingHostLayout->setSpacing(0);
    m_floatingHostLayout->addStretch(1);
    scroll->setWidget(scrollHost);
    dlgLay->addWidget(scroll, 1);

    auto* divider = new QFrame(m_floatingDialog);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    dlgLay->addWidget(divider);

    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(0, 0, 0, 0);
    footer->setSpacing(6);
    m_floatingStatusLabel = new QLabel(tr("No active filters"), m_floatingDialog);
    m_floatingStatusLabel->setForegroundRole(QPalette::PlaceholderText);
    auto* btnClose = new QPushButton(tr("Close"), m_floatingDialog);
    connect(btnClose, &QPushButton::clicked, m_floatingDialog, &QDialog::hide);
    footer->addWidget(m_floatingStatusLabel, 1);
    footer->addWidget(btnClose);
    dlgLay->addLayout(footer);

    updateToggleButtonBadge();
}

void CustomFilterBar::attachContentToMode(bool floating) {
    if (!m_contentFrame) return;
    m_isFloating = floating;
    if (floating) {
        setVisible(false);
        if (m_floatingDialog && m_floatingHostLayout) {
            m_inlineLayout->removeWidget(m_contentFrame);
            m_contentFrame->setFrameShape(QFrame::NoFrame);
            if (m_floatingHostLayout->indexOf(m_contentFrame) < 0) {
                m_floatingHostLayout->insertWidget(0, m_contentFrame);
            }
            m_contentFrame->show();
        }
    } else {
        if (m_floatingHostLayout) {
            m_floatingHostLayout->removeWidget(m_contentFrame);
        }
        if (m_floatingDialog) {
            m_floatingDialog->hide();
        }
        m_contentFrame->setFrameShape(QFrame::StyledPanel);
        if (m_inlineLayout->indexOf(m_contentFrame) < 0) {
            m_inlineLayout->addWidget(m_contentFrame);
        }
        m_contentFrame->show();
    }
}

void CustomFilterBar::setFilterUiOpen(bool open) {
    if (open && m_rows.isEmpty() && !m_fields.isEmpty()) {
        addConditionRow();
    }

    if (m_isFloating) {
        setVisible(false);
        if (open) {
            ensureFloatingDialog();
            if (m_contentFrame && m_floatingHostLayout && m_floatingHostLayout->indexOf(m_contentFrame) < 0) {
                m_inlineLayout->removeWidget(m_contentFrame);
                m_contentFrame->setFrameShape(QFrame::NoFrame);
                m_floatingHostLayout->insertWidget(0, m_contentFrame);
                m_contentFrame->show();
            }
            if (!m_floatingPositioned) {
                if (QWidget* win = window()) {
                    const QRect g = win->frameGeometry();
                    const QPoint pos(
                        g.center().x() - m_floatingDialog->width() / 2,
                        g.top() + qMax(80, g.height() / 5));
                    m_floatingDialog->move(pos);
                }
                m_floatingPositioned = true;
            }
            m_floatingDialog->show();
            m_floatingDialog->raise();
            m_floatingDialog->activateWindow();
        } else if (m_floatingDialog) {
            m_floatingDialog->hide();
        }
    } else {
        if (m_floatingDialog) m_floatingDialog->hide();
        setVisible(open);
    }
}

void CustomFilterBar::applySettings() {
    const bool wantFloating = AppSettings::floatingFilters();
    if (wantFloating == m_isFloating) return;
    const bool wasOpen = m_toggleButton && m_toggleButton->isChecked();
    attachContentToMode(wantFloating);
    setFilterUiOpen(wasOpen);
}

bool CustomFilterBar::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_floatingDialog && event->type() == QEvent::Hide) {
        if (m_isFloating && m_toggleButton && m_toggleButton->isChecked()) {
            const QSignalBlocker b(m_toggleButton);
            m_toggleButton->setChecked(false);
        }
    } else if (watched == parentWidget() && event->type() == QEvent::Hide) {
        if (m_isFloating && m_floatingDialog && m_floatingDialog->isVisible()) {
            m_floatingDialog->hide();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void CustomFilterBar::updateDeleteButtonState() {
    if (!m_deleteViewBtn || !m_viewCombo) return;
    const QString viewType = m_viewCombo->currentData(kViewTypeRole).toString();
    m_deleteViewBtn->setEnabled(viewType == QLatin1String("user"));
}

void CustomFilterBar::onViewComboChanged(int index) {
    if (index < 0) return;
    const QString viewType = m_viewCombo->itemData(index, kViewTypeRole).toString();
    const QString viewName = m_viewCombo->itemData(index, kViewNameRole).toString();

    m_suppressNotify = true;
    clearConditionRows();

    const CustomViewDef* selected = nullptr;
    if (viewType == QLatin1String("builtin")) {
        for (const auto& v : m_builtInViews) {
            if (v.name == viewName) {
                selected = &v;
                break;
            }
        }
    } else if (viewType == QLatin1String("user")) {
        for (const auto& v : m_userViews) {
            if (v.name == viewName) {
                selected = &v;
                break;
            }
        }
    }

    if (selected) {
        m_matchAll = selected->matchAll;
        {
            const QSignalBlocker b(m_matchModeCombo);
            m_matchModeCombo->setCurrentIndex(m_matchAll ? 0 : 1);
        }
        for (const auto& cond : selected->conditions) {
            addConditionRow(cond);
        }
    } else {
        m_matchAll = true;
        {
            const QSignalBlocker b(m_matchModeCombo);
            m_matchModeCombo->setCurrentIndex(0);
        }
    }

    m_suppressNotify = false;
    updateDeleteButtonState();
    rebuildActiveConditionsAndNotify(true);
}

void CustomFilterBar::onSaveViewClicked() {
    // Gather current conditions (only active ones)
    rebuildActiveConditionsAndNotify(false);
    if (m_activeConditions.isEmpty()) {
        QMessageBox::information(this, tr("Save Custom View"),
                                 tr("Add at least one active filter condition before saving a view."));
        return;
    }

    QString suggestedName;
    if (m_viewCombo->currentData(kViewTypeRole).toString() == QLatin1String("user")) {
        suggestedName = m_viewCombo->currentData(kViewNameRole).toString();
    }

    bool ok = false;
    const QString name = QInputDialog::getText(
        this,
        tr("Save Custom View"),
        tr("View name:"),
        QLineEdit::Normal,
        suggestedName,
        &ok).trimmed();

    if (!ok || name.isEmpty()) return;

    CustomViewDef view;
    view.name = name;
    view.builtIn = false;
    view.matchAll = m_matchAll;
    view.conditions = m_activeConditions;

    bool replaced = false;
    for (auto& existing : m_userViews) {
        if (existing.name.compare(name, Qt::CaseInsensitive) == 0) {
            existing = view;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_userViews.append(view);
    }

    saveUserViews();
    rebuildViewCombo(view.name);
}

void CustomFilterBar::onDeleteViewClicked() {
    if (m_viewCombo->currentData(kViewTypeRole).toString() != QLatin1String("user")) return;
    const QString viewName = m_viewCombo->currentData(kViewNameRole).toString();
    if (viewName.isEmpty()) return;

    for (int i = 0; i < m_userViews.size(); ++i) {
        if (m_userViews[i].name == viewName) {
            m_userViews.removeAt(i);
            break;
        }
    }
    saveUserViews();
    rebuildViewCombo();
    clearFilters();
}

} // namespace plm
