#pragma once

#include "ui/common/IconProvider.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSize>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

namespace plm {

constexpr int kModuleToolbarControlHeight = 24;
constexpr int kModuleToolbarSeparatorHeight = 18;
constexpr int kModuleToolbarIconPx = 14;
constexpr int kModuleContentMargin = 6;

struct StandardModuleToolbarWidgets {
    QPushButton* createBtn = nullptr;
    QComboBox* viewCombo = nullptr;
    QPushButton* filterToggleBtn = nullptr;
    QWidget* extraContextWidget = nullptr; // optional (e.g., FMEA worksheet combo, Tests plan combo)
    QLineEdit* searchEdit = nullptr;
    QComboBox* searchFieldCombo = nullptr;
    QCheckBox* includeSubsCheck = nullptr;
    QCheckBox* flatListCheck = nullptr;
    QPushButton* columnsBtn = nullptr;
    QWidget* trailingWidget = nullptr; // optional (e.g., Requirements Export... button)
    QWidget* expandBar = nullptr;      // optional compact L1/L2/L3/All hierarchy expand bar
};

// Standardizes native button height and icon geometry across every project module bar.
inline void styleToolbarButton(QAbstractButton* btn, bool iconOnly = false) {
    if (!btn) return;
    btn->setFixedHeight(kModuleToolbarControlHeight);
    btn->setIconSize(QSize(kModuleToolbarIconPx, kModuleToolbarIconPx));
    if (iconOnly) {
        btn->setFixedWidth(26);
    }
}

// Standardizes native input/selector height across every project module bar.
inline void styleToolbarInput(QWidget* w) {
    if (!w) return;
    w->setFixedHeight(kModuleToolbarControlHeight);
}

// Crisp, high-contrast native label (uses WindowText, never washed-out PlaceholderText).
inline QLabel* makeToolbarLabel(const QString& text, QWidget* parent) {
    auto* lbl = new QLabel(text, parent);
    lbl->setForegroundRole(QPalette::WindowText);
    lbl->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    return lbl;
}

inline QFrame* makeToolbarSeparator(QWidget* parent) {
    auto* sep = new QFrame(parent);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Sunken);
    sep->setFixedHeight(kModuleToolbarSeparatorHeight);
    sep->setProperty("plmToolbarSep", true);
    return sep;
}

// Classic Win95 / Eclipse edge-to-edge engraved bottom divider separating command bar from content.
inline QFrame* makeToolbarBottomDivider(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    line->setFixedHeight(2);
    line->setProperty("plmToolbarDivider", true);
    return line;
}

// Automatically hides orphan leading/trailing or consecutive VLine separators whenever
// child controls in a toolbar row are dynamically shown or hidden (e.g. Kanban, Calendar, global scope).
class ToolbarSeparatorSynchronizer : public QObject {
public:
    explicit ToolbarSeparatorSynchronizer(QWidget* rowContainer, QHBoxLayout* layout)
        : QObject(rowContainer), m_row(rowContainer), m_layout(layout) {
        if (m_row) m_row->installEventFilter(this);
        attachChildren();
        sync();
    }

    void sync() {
        if (!m_layout || m_syncing) return;
        m_syncing = true;

        // Collect all layout widgets in left-to-right order (ignoring spacers).
        QList<QWidget*> widgets;
        widgets.reserve(m_layout->count());
        for (int i = 0; i < m_layout->count(); ++i) {
            if (QWidget* w = m_layout->itemAt(i)->widget()) {
                widgets.append(w);
            }
        }

        // First pass: check for each separator if there is a visible content widget before & after it.
        bool seenVisibleBefore = false;
        for (int i = 0; i < widgets.size(); ++i) {
            QWidget* w = widgets[i];
            if (w->property("plmToolbarSep").toBool()) {
                bool hasVisibleAfter = false;
                for (int j = i + 1; j < widgets.size(); ++j) {
                    if (widgets[j]->property("plmToolbarSep").toBool()) {
                        // Another separator before any content widget; keep scanning past it.
                        continue;
                    }
                    if (!widgets[j]->isHidden()) {
                        hasVisibleAfter = true;
                        break;
                    }
                }
                const bool shouldShow = seenVisibleBefore && hasVisibleAfter;
                if (w->isHidden() == shouldShow) {
                    w->setVisible(shouldShow);
                }
                if (shouldShow) {
                    seenVisibleBefore = false; // prevent two adjacent visible separators
                }
            } else if (!w->isHidden()) {
                seenVisibleBefore = true;
            }
        }

        m_syncing = false;
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == m_row && event->type() == QEvent::ChildAdded) {
            attachChildren();
            sync();
        } else if (event->type() == QEvent::ShowToParent ||
                   event->type() == QEvent::HideToParent ||
                   event->type() == QEvent::Show ||
                   event->type() == QEvent::Hide) {
            if (!watched->property("plmToolbarSep").toBool()) {
                sync();
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void attachChildren() {
        if (!m_layout) return;
        for (int i = 0; i < m_layout->count(); ++i) {
            if (QWidget* w = m_layout->itemAt(i)->widget()) {
                if (!w->property("plmToolbarSep").toBool()) {
                    w->installEventFilter(this);
                }
            }
        }
    }

    QWidget* m_row = nullptr;
    QHBoxLayout* m_layout = nullptr;
    bool m_syncing = false;
};

struct ModuleBarParts {
    QFrame* container = nullptr;
    QWidget* rowWidget = nullptr;
    QHBoxLayout* rowLayout = nullptr;
};

// Creates a standardized edge-to-edge command bar (primary or secondary) with uniform padding,
// automatic separator hygiene, and a crisp bottom HLine divider.
inline ModuleBarParts createModuleCommandBar(QWidget* parent,
                                             const QString& objectName = QStringLiteral("ModuleToolbarFrame"),
                                             bool compactSecondary = false) {
    auto* container = new QFrame(parent);
    if (!objectName.isEmpty()) container->setObjectName(objectName);
    container->setFrameShape(QFrame::NoFrame);
    container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* outer = new QVBoxLayout(container);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* rowWidget = new QWidget(container);
    auto* rowLay = new QHBoxLayout(rowWidget);
    rowLay->setContentsMargins(8, compactSecondary ? 3 : 4, 8, 4);
    rowLay->setSpacing(6);
    rowLay->setAlignment(Qt::AlignVCenter);

    outer->addWidget(rowWidget);
    outer->addWidget(makeToolbarBottomDivider(container));

    return {container, rowWidget, rowLay};
}

// Call after populating a custom ModuleBarParts::rowLayout so smart separators activate.
inline void finalizeModuleCommandBar(const ModuleBarParts& parts) {
    if (parts.rowWidget && parts.rowLayout) {
        new ToolbarSeparatorSynchronizer(parts.rowWidget, parts.rowLayout);
    }
}

// Builds the unified enterprise module command bar used across project views:
//   [+ Create] | View: [Preset v] [Filter] [Extra] | [🔍 Filter...] [Field v]   <stretch>   | [Subprojects] [Flat List] [Columns] [Trailing]
//   ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
inline QFrame* buildStandardModuleToolbar(QWidget* parent, const StandardModuleToolbarWidgets& w) {
    auto parts = createModuleCommandBar(parent, QStringLiteral("ModuleToolbarFrame"), false);
    auto* row = parts.rowWidget;
    auto* lay = parts.rowLayout;

    // Group 1: Create / Primary Actions
    if (w.createBtn) {
        if (w.createBtn->objectName().isEmpty()) {
            w.createBtn->setObjectName(QStringLiteral("ModuleToolbarCreateBtn"));
        }
        w.createBtn->setIcon(IconProvider::add());
        w.createBtn->setText(QObject::tr("Create"));
        styleToolbarButton(w.createBtn);
        lay->addWidget(w.createBtn);
        lay->addWidget(makeToolbarSeparator(row));
    }

    // Group 2: Saved Views, Advanced Filter & Optional Module Context Selector
    if (w.viewCombo || w.filterToggleBtn || w.extraContextWidget) {
        if (w.viewCombo) {
            if (w.viewCombo->objectName().isEmpty()) {
                w.viewCombo->setObjectName(QStringLiteral("ModuleToolbarViewCombo"));
            }
            lay->addWidget(makeToolbarLabel(QObject::tr("View:"), row));
            w.viewCombo->setMinimumWidth(145);
            w.viewCombo->setMaximumWidth(195);
            styleToolbarInput(w.viewCombo);
            lay->addWidget(w.viewCombo);
        }
        if (w.filterToggleBtn) {
            if (w.filterToggleBtn->objectName().isEmpty()) {
                w.filterToggleBtn->setObjectName(QStringLiteral("ModuleToolbarFilterBtn"));
            }
            w.filterToggleBtn->setIcon(IconProvider::filter());
            w.filterToggleBtn->setText(QString());
            if (w.filterToggleBtn->toolTip().isEmpty()) {
                w.filterToggleBtn->setToolTip(QObject::tr("Toggle Advanced Filters"));
            }
            styleToolbarButton(w.filterToggleBtn, true);
            lay->addWidget(w.filterToggleBtn);
        }
        if (w.extraContextWidget) {
            styleToolbarInput(w.extraContextWidget);
            lay->addWidget(w.extraContextWidget);
        }
        lay->addWidget(makeToolbarSeparator(row));
    }

    // Group 3: Quick Search (leading magnifier icon, matching Quick Access)
    if (w.searchEdit) {
        if (w.searchEdit->objectName().isEmpty()) {
            w.searchEdit->setObjectName(QStringLiteral("ModuleToolbarSearchEdit"));
        }
        w.searchEdit->setPlaceholderText(QObject::tr("Filter..."));
        w.searchEdit->setClearButtonEnabled(true);
        w.searchEdit->addAction(IconProvider::search(), QLineEdit::LeadingPosition);
        w.searchEdit->setMinimumWidth(155);
        w.searchEdit->setMaximumWidth(235);
        styleToolbarInput(w.searchEdit);
        lay->addWidget(w.searchEdit);

        if (w.searchFieldCombo) {
            if (w.searchFieldCombo->objectName().isEmpty()) {
                w.searchFieldCombo->setObjectName(QStringLiteral("ModuleToolbarSearchFieldCombo"));
            }
            w.searchFieldCombo->setMinimumWidth(125);
            w.searchFieldCombo->setMaximumWidth(165);
            styleToolbarInput(w.searchFieldCombo);
            lay->addWidget(w.searchFieldCombo);
        }
    }

    lay->addStretch(1);

    // Group 4: Scope & Display Controls (right-aligned; separator auto-hides if all hidden)
    if (w.includeSubsCheck || w.flatListCheck || w.expandBar || w.columnsBtn || w.trailingWidget) {
        lay->addWidget(makeToolbarSeparator(row));
        if (w.includeSubsCheck) {
            w.includeSubsCheck->setText(QObject::tr("Subprojects"));
            w.includeSubsCheck->setToolTip(QObject::tr("Include items from nested subprojects"));
            lay->addWidget(w.includeSubsCheck);
        }
        if (w.flatListCheck) {
            if (w.flatListCheck->objectName().isEmpty()) {
                w.flatListCheck->setObjectName(QStringLiteral("ModuleToolbarFlatListCheck"));
            }
            w.flatListCheck->setText(QObject::tr("Flat List"));
            w.flatListCheck->setToolTip(QObject::tr("Flatten parent-child hierarchy for global column sorting"));
            lay->addWidget(w.flatListCheck);
        }
        if (w.expandBar) {
            styleToolbarInput(w.expandBar);
            lay->addWidget(w.expandBar);
        }
        if (w.columnsBtn) {
            if (w.columnsBtn->objectName().isEmpty()) {
                w.columnsBtn->setObjectName(QStringLiteral("ModuleToolbarColumnsBtn"));
            }
            w.columnsBtn->setIcon(IconProvider::columns());
            w.columnsBtn->setText(QObject::tr("Columns"));
            w.columnsBtn->setToolTip(QObject::tr("Show, hide, or reset visible columns"));
            styleToolbarButton(w.columnsBtn);
            lay->addWidget(w.columnsBtn);
        }
        if (w.trailingWidget) {
            if (auto* btn = qobject_cast<QAbstractButton*>(w.trailingWidget)) {
                styleToolbarButton(btn);
            } else {
                styleToolbarInput(w.trailingWidget);
            }
            lay->addWidget(w.trailingWidget);
        }
    }

    finalizeModuleCommandBar(parts);
    return parts.container;
}

} // namespace plm
