#pragma once

#include "ui/common/IconProvider.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>

namespace plm {

struct StandardModuleToolbarWidgets {
    QPushButton* createBtn = nullptr;
    QComboBox* viewCombo = nullptr;
    QPushButton* filterToggleBtn = nullptr;
    QWidget* extraContextWidget = nullptr; // optional (e.g., FMEA worksheet combo)
    QLineEdit* searchEdit = nullptr;
    QComboBox* searchFieldCombo = nullptr;
    QCheckBox* includeSubsCheck = nullptr;
    QCheckBox* flatListCheck = nullptr;
    QPushButton* columnsBtn = nullptr;
};

inline QFrame* makeToolbarSeparator(QWidget* parent) {
    auto* sep = new QFrame(parent);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Sunken);
    sep->setFixedHeight(20);
    return sep;
}

// Builds a clean, standardized enterprise module toolbar with clear visual groups:
//   [+ Create] | View: [Preset v] [Filters] | Search: [Search...] [Field v]   <stretch>   | [Subprojects] [Flat List] [Columns v]
inline QFrame* buildStandardModuleToolbar(QWidget* parent, const StandardModuleToolbarWidgets& w) {
    auto* frame = new QFrame(parent);
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setFrameShadow(QFrame::Plain);

    auto* lay = new QHBoxLayout(frame);
    lay->setContentsMargins(6, 4, 6, 4);
    lay->setSpacing(6);

    // Group 1: Create / Actions
    if (w.createBtn) {
        w.createBtn->setIcon(IconProvider::add());
        w.createBtn->setText(QObject::tr("Create"));
        lay->addWidget(w.createBtn);
        lay->addWidget(makeToolbarSeparator(frame));
    }

    // Group 2: Saved Views & Multi-Variable Filters
    if (w.viewCombo || w.filterToggleBtn || w.extraContextWidget) {
        if (w.viewCombo) {
            auto* lblView = new QLabel(QObject::tr("View:"), frame);
            lblView->setForegroundRole(QPalette::PlaceholderText);
            lay->addWidget(lblView);
            w.viewCombo->setMinimumWidth(145);
            w.viewCombo->setMaximumWidth(195);
            lay->addWidget(w.viewCombo);
        }
        if (w.filterToggleBtn) {
            w.filterToggleBtn->setIcon(IconProvider::filter());
            w.filterToggleBtn->setText(QString());
            lay->addWidget(w.filterToggleBtn);
        }
        if (w.extraContextWidget) {
            lay->addWidget(w.extraContextWidget);
        }
        lay->addWidget(makeToolbarSeparator(frame));
    }

    // Group 3: Quick Search (bounded width so toolbar stays structured)
    if (w.searchEdit) {
        auto* lblSearch = new QLabel(QObject::tr("Search:"), frame);
        lblSearch->setForegroundRole(QPalette::PlaceholderText);
        lay->addWidget(lblSearch);

        w.searchEdit->setPlaceholderText(QObject::tr("Type to filter..."));
        w.searchEdit->setClearButtonEnabled(true);
        w.searchEdit->setMinimumWidth(150);
        w.searchEdit->setMaximumWidth(240);
        lay->addWidget(w.searchEdit);

        if (w.searchFieldCombo) {
            w.searchFieldCombo->setMinimumWidth(120);
            w.searchFieldCombo->setMaximumWidth(165);
            lay->addWidget(w.searchFieldCombo);
        }
    }

    lay->addStretch(1);

    // Group 4: Scope & Display Controls (right-aligned)
    if (w.includeSubsCheck || w.flatListCheck || w.columnsBtn) {
        lay->addWidget(makeToolbarSeparator(frame));
        if (w.includeSubsCheck) {
            w.includeSubsCheck->setText(QObject::tr("Subprojects"));
            w.includeSubsCheck->setToolTip(QObject::tr("Include items from nested subprojects"));
            lay->addWidget(w.includeSubsCheck);
        }
        if (w.flatListCheck) {
            w.flatListCheck->setText(QObject::tr("Flat List"));
            w.flatListCheck->setToolTip(QObject::tr("Flatten parent-child hierarchy for global column sorting"));
            lay->addWidget(w.flatListCheck);
        }
        if (w.columnsBtn) {
            w.columnsBtn->setIcon(IconProvider::fmeaWorksheet());
            w.columnsBtn->setText(QObject::tr("Columns ▾"));
            w.columnsBtn->setToolTip(QObject::tr("Show, hide, or reset visible columns"));
            lay->addWidget(w.columnsBtn);
        }
    }

    return frame;
}

} // namespace plm
