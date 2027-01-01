#include "ui/dialogs/SettingsDialog.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/WrappedColumnsHelper.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace plm {

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent),
      m_appliedLanguage(AppSettings::language()) {
    setWindowTitle(tr("Configure Advanced-PLM"));
    resize(820, 560);

    auto* rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(10, 10, 10, 10);
    rootLay->setSpacing(10);

    auto* bodyLay = new QHBoxLayout();
    bodyLay->setSpacing(12);

    // Left KDE-style category sidebar
    m_categoryList = new QListWidget(this);
    m_categoryList->setFixedWidth(185);
    m_categoryList->setIconSize(QSize(20, 20));
    m_categoryList->setSpacing(2);
    m_categoryList->setUniformItemSizes(true);
    m_categoryList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto addCategory = [&](const QIcon& icon, const QString& label) {
        auto* item = new QListWidgetItem(icon, label, m_categoryList);
        item->setSizeHint(QSize(0, 32));
    };
    addCategory(IconProvider::dashboard(),    tr("General"));
    addCategory(IconProvider::requirements(), tr("Requirements"));
    addCategory(IconProvider::tasks(),        tr("Plans & Tasks"));
    addCategory(IconProvider::calendar(),     tr("Schedule"));
    addCategory(IconProvider::tests(),        tr("Tests"));
    addCategory(IconProvider::fmea(),         tr("FMEA"));
    addCategory(IconProvider::link(),         tr("Traceability"));
    addCategory(IconProvider::themed({"tag", "mail-mark-important", "bookmark-new"}, "flag_yellow"),
                tr("Tags && Auto-Tags"));

    bodyLay->addWidget(m_categoryList);

    // Right side: Bold Page Header + HLine + Stacked Pages
    auto* rightLay = new QVBoxLayout();
    rightLay->setSpacing(8);

    m_pageHeader = new QLabel(tr("General"), this);
    QFont hf = m_pageHeader->font();
    hf.setPointSize(hf.pointSize() + 3);
    hf.setBold(true);
    m_pageHeader->setFont(hf);
    rightLay->addWidget(m_pageHeader);

    auto* divider = new QFrame(this);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    rightLay->addWidget(divider);

    m_pageStack = new QStackedWidget(this);
    buildPages();
    rightLay->addWidget(m_pageStack, 1);

    bodyLay->addLayout(rightLay, 1);
    rootLay->addLayout(bodyLay, 1);

    auto* bottomDivider = new QFrame(this);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Sunken);
    rootLay->addWidget(bottomDivider);

    m_buttonBox = new QDialogButtonBox(
        QDialogButtonBox::RestoreDefaults | QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
        this);
    rootLay->addWidget(m_buttonBox);

    connect(m_categoryList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= m_pageStack->count()) return;
        m_pageStack->setCurrentIndex(row);
        if (auto* it = m_categoryList->item(row)) {
            QString title = it->text();
            title.replace(QStringLiteral("&&"), QStringLiteral("&"));
            m_pageHeader->setText(title);
        }
    });

    connect(m_buttonBox, &QDialogButtonBox::accepted, this, [this]() {
        saveAndApply(true);
    });
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (auto* defaultsBtn = m_buttonBox->button(QDialogButtonBox::RestoreDefaults)) {
        connect(defaultsBtn, &QPushButton::clicked, this, &SettingsDialog::applyDefaultsToUi);
    }

    loadFromSettings();
    m_categoryList->setCurrentRow(0);
}

QWidget* SettingsDialog::wrapScrollPage(QWidget* content) {
    auto* scroll = new QScrollArea(m_pageStack);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    return scroll;
}

QComboBox* SettingsDialog::createHierarchyColumnCombo(QWidget* parent) {
    auto* cb = new QComboBox(parent);
    cb->addItem(tr("ID Column"), QStringLiteral("id"));
    cb->addItem(tr("Title Column"), QStringLiteral("title"));
    return cb;
}

void SettingsDialog::buildPages() {
    m_pageStack->addWidget(wrapScrollPage(buildGeneralPage()));
    m_pageStack->addWidget(wrapScrollPage(buildRequirementsPage()));
    m_pageStack->addWidget(wrapScrollPage(buildTasksPage()));
    m_pageStack->addWidget(wrapScrollPage(buildSchedulePage()));
    m_pageStack->addWidget(wrapScrollPage(buildTestsPage()));
    m_pageStack->addWidget(wrapScrollPage(buildFmeaPage()));
    m_pageStack->addWidget(wrapScrollPage(buildTraceabilityPage()));
    m_pageStack->addWidget(wrapScrollPage(buildTagsPage()));
}

QWidget* SettingsDialog::buildGeneralPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    auto* profileBox = new QGroupBox(tr("Engineer Profile"), page);
    auto* profileForm = new QFormLayout(profileBox);
    m_userNameEdit = new QLineEdit(profileBox);
    m_userNameEdit->setObjectName(QStringLiteral("SettingsUserNameEdit"));
    m_userNameEdit->setPlaceholderText(tr("Your name (used for comments, reviews, baselines, and test runs)"));
    m_userEmailEdit = new QLineEdit(profileBox);
    m_userEmailEdit->setObjectName(QStringLiteral("SettingsUserEmailEdit"));
    m_userEmailEdit->setPlaceholderText(tr("Optional email address"));
    profileForm->addRow(tr("Name:"), m_userNameEdit);
    profileForm->addRow(tr("Email:"), m_userEmailEdit);
    lay->addWidget(profileBox);

    auto* langBox = new QGroupBox(tr("Language && Desktop Icons"), page);
    auto* langForm = new QFormLayout(langBox);
    m_langCombo = new QComboBox(langBox);
    m_langCombo->addItem(QStringLiteral("English (Default)"), QStringLiteral("en_US"));
    m_langCombo->addItem(QStringLiteral("Português (Brasil)"), QStringLiteral("pt_BR"));
    langForm->addRow(tr("Interface language:"), m_langCombo);

    m_iconThemeCombo = new QComboBox(langBox);
    m_iconThemeCombo->addItem(tr("System Icon Theme"), QStringLiteral("system"));
    m_iconThemeCombo->addItem(tr("Bundled Icons"), QStringLiteral("bundled"));
    langForm->addRow(tr("Icon theme:"), m_iconThemeCombo);

    auto* langHint = new QLabel(tr("Changing language or icon theme applies fully after restarting Advanced-PLM."), langBox);
    langHint->setWordWrap(true);
    QFont hf = langHint->font();
    if (hf.pointSize() > 8) hf.setPointSize(hf.pointSize() - 1);
    hf.setItalic(true);
    langHint->setFont(hf);
    langForm->addRow(QString(), langHint);
    lay->addWidget(langBox);

    auto* panelsBox = new QGroupBox(tr("Workspace Panels && Artifact Editors"), page);
    auto* panelsLay = new QVBoxLayout(panelsBox);
    m_hideWelcomePanelsCheck = new QCheckBox(tr("Hide side docks and navigation toolbar on Welcome screen"), panelsBox);
    m_rememberPanelsCheck = new QCheckBox(tr("Remember side dock visibility across sessions"), panelsBox);
    m_showViewsInExplorerCheck = new QCheckBox(tr("Show module views inside Project Explorer tree (in addition to dedicated Views dock)"), panelsBox);
    m_showViewsInExplorerCheck->setObjectName(QStringLiteral("SettingsShowViewsInExplorerCheck"));
    m_viewsGroupByCategoryCheck = new QCheckBox(tr("Group views by category in Views dock"), panelsBox);
    m_viewsGroupByCategoryCheck->setObjectName(QStringLiteral("SettingsViewsGroupByCategoryCheck"));
    m_explorerShowPrefixCheck = new QCheckBox(tr("Show project prefix/ID badges ([PRJ]) in Project Explorer"), panelsBox);
    m_explorerShowPrefixCheck->setObjectName(QStringLiteral("SettingsExplorerShowPrefixCheck"));
    m_explorerShowInheritanceCheck = new QCheckBox(tr("Show inheritance tags ([inherits] / [custom]) in Project Explorer"), panelsBox);
    m_explorerShowInheritanceCheck->setObjectName(QStringLiteral("SettingsExplorerShowInheritanceCheck"));
    m_editorReadOnlyCheck = new QCheckBox(tr("Open artifact editors in Read-Only mode by default"), panelsBox);
    m_editorTabHideIdCheck = new QCheckBox(tr("Hide artifact IDs in open editor tabs"), panelsBox);
    m_editorTabShowIconCheck = new QCheckBox(tr("Show artifact icon in open editor tabs"), panelsBox);
    m_editorTabShowTypeCheck = new QCheckBox(tr("Show artifact / work item type in open editor tabs"), panelsBox);
    m_floatingFiltersCheck = new QCheckBox(tr("Open filter builder as a floating window"), panelsBox);
    panelsLay->addWidget(m_hideWelcomePanelsCheck);
    panelsLay->addWidget(m_rememberPanelsCheck);
    panelsLay->addWidget(m_showViewsInExplorerCheck);
    panelsLay->addWidget(m_viewsGroupByCategoryCheck);
    panelsLay->addWidget(m_explorerShowPrefixCheck);
    panelsLay->addWidget(m_explorerShowInheritanceCheck);
    panelsLay->addWidget(m_editorReadOnlyCheck);
    panelsLay->addWidget(m_editorTabHideIdCheck);
    panelsLay->addWidget(m_editorTabShowIconCheck);
    panelsLay->addWidget(m_editorTabShowTypeCheck);
    panelsLay->addWidget(m_floatingFiltersCheck);
    lay->addWidget(panelsBox);

    auto* treeBox = new QGroupBox(tr("Trees && Tables"), page);
    auto* treeForm = new QFormLayout(treeBox);

    m_branchStyleCombo = new QComboBox(treeBox);
    m_branchStyleCombo->setObjectName(QStringLiteral("SettingsBranchStyleCombo"));
    m_branchStyleCombo->addItem(tr("Dotted lines (Classic — Default)"), QStringLiteral("dotted"));
    m_branchStyleCombo->addItem(tr("Solid lines"), QStringLiteral("solid"));
    m_branchStyleCombo->addItem(tr("Modern (Chevrons + Guides)"), QStringLiteral("modern"));
    m_branchStyleCombo->addItem(tr("None (Expand boxes only)"), QStringLiteral("none"));

    m_hierarchyBandStyleCombo = new QComboBox(treeBox);
    m_hierarchyBandStyleCombo->setObjectName(QStringLiteral("SettingsHierarchyBandStyleCombo"));
    m_hierarchyBandStyleCombo->addItem(tr("Classic Gray (Windows 95 — Default)"), QStringLiteral("classic_gray"));
    m_hierarchyBandStyleCombo->addItem(tr("Classic Steel Blue"), QStringLiteral("classic_steel"));
    m_hierarchyBandStyleCombo->addItem(tr("None (Flat background)"), QStringLiteral("none"));

    m_rowHeightCombo = new QComboBox(treeBox);
    m_rowHeightCombo->addItem(tr("Compact (22 px — Default)"), 22);
    m_rowHeightCombo->addItem(tr("Comfortable (26 px)"), 26);
    m_rowHeightCombo->addItem(tr("Relaxed (30 px)"), 30);

    m_hierarchyBandShadingCheck = new QCheckBox(
        tr("Shade parent / group rows by hierarchy depth"), treeBox);
    m_hierarchyBandShadingCheck->setObjectName(QStringLiteral("SettingsHierarchyBandShadingCheck"));
    m_hierarchyBeveledHeadersCheck = new QCheckBox(
        tr("Use classic 3D beveled borders on top-level module rows"), treeBox);
    m_hierarchyBeveledHeadersCheck->setObjectName(QStringLiteral("SettingsHierarchyBeveledHeadersCheck"));
    m_hierarchySteppedHeightCheck = new QCheckBox(
        tr("Scale parent row height and typography by hierarchy level"), treeBox);
    m_hierarchySteppedHeightCheck->setObjectName(QStringLiteral("SettingsHierarchySteppedHeightCheck"));
    m_hierarchyUnbrokenGroupsCheck = new QCheckBox(
        tr("Hide vertical column separators across group header rows"), treeBox);
    m_hierarchyUnbrokenGroupsCheck->setObjectName(QStringLiteral("SettingsHierarchyUnbrokenGroupsCheck"));
    m_hierarchyShowRollupsCheck = new QCheckBox(
        tr("Show parent roll-up summaries (counts, max risk, progress)"), treeBox);
    m_hierarchyShowRollupsCheck->setObjectName(QStringLiteral("SettingsHierarchyShowRollupsCheck"));

    m_altRowsCheck = new QCheckBox(tr("Use alternating row background shading in tables and trees"), treeBox);
    m_tableRowGridCheck = new QCheckBox(tr("Show horizontal row separators in tables"), treeBox);
    m_tableColGridCheck = new QCheckBox(tr("Show vertical column separators in tables"), treeBox);
    m_tableExtendGridCheck = new QCheckBox(tr("Extend table gridlines to fill empty area"), treeBox);
    m_tableExtendAltRowsCheck = new QCheckBox(tr("Extend alternating row shading to empty area"), treeBox);
    m_highlightOverdueCheck = new QCheckBox(tr("Color item text by active Auto-Tags"), treeBox);
    m_highlightOverdueCheck->setObjectName(QStringLiteral("SettingsHighlightOverdueCheck"));
    m_highlightOverdueCheck->setToolTip(
        tr("Highlight item text with distinct colors per Auto-Tag (Overdue, Blocked, High Risk, Suspect Link, Due Soon, Untraced, Unassigned, Stale) across all views"));
    m_showTitleIconsCheck = new QCheckBox(tr("Show artifact icons in title columns"), treeBox);
    m_showTitleIconsCheck->setObjectName(QStringLiteral("ShowTitleIconsCheck"));
    m_showTitleIconsCheck->setToolTip(
        tr("Display artifact type icons beside item titles across all module tables and trees"));

    connect(m_hierarchyBandShadingCheck, &QCheckBox::toggled,
            m_hierarchyBandStyleCombo, &QComboBox::setEnabled);
    auto syncExtendGrid = [this]() {
        if (m_tableExtendGridCheck) {
            m_tableExtendGridCheck->setEnabled(
                (m_tableRowGridCheck && m_tableRowGridCheck->isChecked()) ||
                (m_tableColGridCheck && m_tableColGridCheck->isChecked()));
        }
    };
    connect(m_tableRowGridCheck, &QCheckBox::toggled, this, syncExtendGrid);
    connect(m_tableColGridCheck, &QCheckBox::toggled, this, syncExtendGrid);
    connect(m_altRowsCheck, &QCheckBox::toggled, m_tableExtendAltRowsCheck, &QCheckBox::setEnabled);

    treeForm->addRow(tr("Tree branch connectors:"), m_branchStyleCombo);
    treeForm->addRow(tr("Hierarchy band style:"), m_hierarchyBandStyleCombo);
    treeForm->addRow(tr("Table row density:"), m_rowHeightCombo);
    treeForm->addRow(QString(), m_hierarchyBandShadingCheck);
    treeForm->addRow(QString(), m_hierarchyBeveledHeadersCheck);
    treeForm->addRow(QString(), m_hierarchySteppedHeightCheck);
    treeForm->addRow(QString(), m_hierarchyUnbrokenGroupsCheck);
    treeForm->addRow(QString(), m_hierarchyShowRollupsCheck);
    treeForm->addRow(QString(), m_altRowsCheck);
    treeForm->addRow(QString(), m_tableRowGridCheck);
    treeForm->addRow(QString(), m_tableColGridCheck);
    treeForm->addRow(QString(), m_tableExtendGridCheck);
    treeForm->addRow(QString(), m_tableExtendAltRowsCheck);
    treeForm->addRow(QString(), m_highlightOverdueCheck);
    treeForm->addRow(QString(), m_showTitleIconsCheck);
    lay->addWidget(treeBox);

    lay->addStretch();
    return page;
}

QWidget* SettingsDialog::buildRequirementsPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    auto* gridBox = new QGroupBox(tr("Requirements Document Grid"), page);
    auto* gridForm = new QFormLayout(gridBox);
    m_reqHierColCombo = createHierarchyColumnCombo(gridBox);

    m_reqDisplayCombo = new QComboBox(gridBox);
    m_reqDisplayCombo->addItem(tr("Normative Statement only (Default)"), QStringLiteral("statement"));
    m_reqDisplayCombo->addItem(tr("Title — Statement"), QStringLiteral("title_statement"));
    m_reqDisplayCombo->addItem(tr("Title only"), QStringLiteral("title"));

    m_reqNumberingCombo = new QComboBox(gridBox);
    m_reqNumberingCombo->addItem(tr("Section Headings only (Default)"), QStringLiteral("headings"));
    m_reqNumberingCombo->addItem(tr("All items (1, 1.1, ...)"), QStringLiteral("all"));
    m_reqNumberingCombo->addItem(tr("None"), QStringLiteral("none"));

    m_reqBoldHeadingsCheck = new QCheckBox(tr("Bold Section Headings"), gridBox);
    m_reqMarkdownHeadingsCheck = new QCheckBox(tr("Markdown-style heading sizes (H1 > H2 > H3)"), gridBox);
    m_reqColorStatusCheck = new QCheckBox(tr("Colorize Status cells and Rejected/Obsolete text"), gridBox);
    m_reqOutlineCountsCheck = new QCheckBox(tr("Show requirement counts in left Modules && Outline tree"), gridBox);
    m_reqFlatListCheck = new QCheckBox(tr("Flatten hierarchy (flat list for global sorting)"), gridBox);
    m_reqWrapSelector = new MultiColumnSelectorButton(gridBox);
    m_reqWrapSelector->setAvailableColumns(wrappableColumnsForModule(QStringLiteral("req")));

    gridForm->addRow(tr("Hierarchy indentation column:"), m_reqHierColCombo);
    gridForm->addRow(tr("Requirement primary text:"), m_reqDisplayCombo);
    gridForm->addRow(tr("Outline numbering:"), m_reqNumberingCombo);
    gridForm->addRow(tr("Expanded (multi-line) columns:"), m_reqWrapSelector);
    gridForm->addRow(QString(), m_reqBoldHeadingsCheck);
    gridForm->addRow(QString(), m_reqMarkdownHeadingsCheck);
    gridForm->addRow(QString(), m_reqColorStatusCheck);
    gridForm->addRow(QString(), m_reqOutlineCountsCheck);
    gridForm->addRow(QString(), m_reqFlatListCheck);
    lay->addWidget(gridBox);

    auto* mediaBox = new QGroupBox(tr("Inline Thumbnails && Attachments"), page);
    auto* mediaForm = new QFormLayout(mediaBox);
    m_reqShowThumbsCheck = new QCheckBox(tr("Show inline image and PDF cover thumbnails in grid rows"), mediaBox);
    m_reqThumbHeightSpin = new QSpinBox(mediaBox);
    m_reqThumbHeightSpin->setRange(60, 220);
    m_reqThumbHeightSpin->setSingleStep(10);
    m_reqThumbHeightSpin->setSuffix(tr(" px"));
    m_reqShowAttLineCheck = new QCheckBox(tr("Show inline attachment summary line below requirement text"), mediaBox);

    connect(m_reqShowThumbsCheck, &QCheckBox::toggled, m_reqThumbHeightSpin, &QSpinBox::setEnabled);

    mediaForm->addRow(QString(), m_reqShowThumbsCheck);
    mediaForm->addRow(tr("Maximum thumbnail height:"), m_reqThumbHeightSpin);
    mediaForm->addRow(QString(), m_reqShowAttLineCheck);
    lay->addWidget(mediaBox);

    lay->addStretch();
    return page;
}

QWidget* SettingsDialog::buildTasksPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    auto* treeBox = new QGroupBox(tr("Work Breakdown Tree"), page);
    auto* treeForm = new QFormLayout(treeBox);
    m_tasksHierColCombo = createHierarchyColumnCombo(treeBox);
    m_tasksBoldParentsCheck = new QCheckBox(tr("Bold parent Work Items (Epics / Features)"), treeBox);
    m_tasksColorPrioCheck = new QCheckBox(tr("Colorize Priority cells (P1–P4)"), treeBox);
    m_tasksShowDepsCheck = new QCheckBox(tr("Show blocking dependency links in Dependencies column"), treeBox);
    m_tasksFlatListCheck = new QCheckBox(tr("Flatten hierarchy (flat list for global sorting)"), treeBox);
    m_tasksWrapSelector = new MultiColumnSelectorButton(treeBox);
    m_tasksWrapSelector->setAvailableColumns(wrappableColumnsForModule(QStringLiteral("tasks")));
    treeForm->addRow(tr("Hierarchy indentation column:"), m_tasksHierColCombo);
    treeForm->addRow(tr("Expanded (multi-line) columns:"), m_tasksWrapSelector);
    treeForm->addRow(QString(), m_tasksBoldParentsCheck);
    treeForm->addRow(QString(), m_tasksColorPrioCheck);
    treeForm->addRow(QString(), m_tasksShowDepsCheck);
    treeForm->addRow(QString(), m_tasksFlatListCheck);
    lay->addWidget(treeBox);

    auto* kanbanBox = new QGroupBox(tr("Kanban Board"), page);
    auto* kanbanForm = new QFormLayout(kanbanBox);
    m_kanbanShowFooterCheck = new QCheckBox(tr("Show card footer (owner, sprint, due date, effort)"), kanbanBox);
    m_kanbanColWidthSpin = new QSpinBox(kanbanBox);
    m_kanbanColWidthSpin->setRange(190, 320);
    m_kanbanColWidthSpin->setSingleStep(5);
    m_kanbanColWidthSpin->setSuffix(tr(" px"));
    kanbanForm->addRow(QString(), m_kanbanShowFooterCheck);
    kanbanForm->addRow(tr("Minimum column width:"), m_kanbanColWidthSpin);
    lay->addWidget(kanbanBox);

    lay->addStretch();
    return page;
}

QWidget* SettingsDialog::buildSchedulePage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    auto* ganttBox = new QGroupBox(tr("Gantt Timeline Display"), page);
    auto* ganttForm = new QFormLayout(ganttBox);
    m_scheduleHierColCombo = createHierarchyColumnCombo(ganttBox);
    m_scheduleHierColCombo->setObjectName(QStringLiteral("ScheduleHierColCombo"));
    m_scheduleFlatListCheck = new QCheckBox(tr("Flatten Gantt hierarchy (flat list)"), ganttBox);
    m_scheduleFlatListCheck->setObjectName(QStringLiteral("ScheduleFlatListCheck"));
    m_ganttDayWidthSpin = new QSpinBox(ganttBox);
    m_ganttDayWidthSpin->setRange(14, 40);
    m_ganttDayWidthSpin->setSuffix(tr(" px / day"));
    m_ganttShowSprintsCheck = new QCheckBox(tr("Show shaded Sprint bands and header labels"), ganttBox);
    m_ganttShowTodayCheck = new QCheckBox(tr("Show vertical \"Today\" reference line"), ganttBox);
    m_ganttShowDepsCheck = new QCheckBox(tr("Show orthogonal dependency arrows between bars"), ganttBox);
    m_ganttShowLabelsCheck = new QCheckBox(tr("Show item ID labels beside Gantt bars and milestones"), ganttBox);
    m_scheduleCalWrapSelector = new MultiColumnSelectorButton(ganttBox);
    m_scheduleCalWrapSelector->setAvailableColumns(wrappableColumnsForModule(QStringLiteral("schedule_cal")));
    m_scheduleCalWrapSelector->setToolTip(
        tr("Applies to Calendar List view columns; Gantt rows stay fixed-height for timeline bar alignment."));

    ganttForm->addRow(tr("Gantt hierarchy indentation column:"), m_scheduleHierColCombo);
    ganttForm->addRow(QString(), m_scheduleFlatListCheck);
    ganttForm->addRow(tr("Horizontal day scale:"), m_ganttDayWidthSpin);
    ganttForm->addRow(tr("Calendar list multi-line columns:"), m_scheduleCalWrapSelector);
    ganttForm->addRow(QString(), m_ganttShowSprintsCheck);
    ganttForm->addRow(QString(), m_ganttShowTodayCheck);
    ganttForm->addRow(QString(), m_ganttShowDepsCheck);
    ganttForm->addRow(QString(), m_ganttShowLabelsCheck);
    lay->addWidget(ganttBox);

    auto* msBox = new QGroupBox(tr("Milestones Tree Display"), page);
    auto* msForm = new QFormLayout(msBox);
    m_milestonesHierColCombo = createHierarchyColumnCombo(msBox);
    m_milestonesHierColCombo->setObjectName(QStringLiteral("MilestonesHierColCombo"));
    m_milestonesFlatListCheck = new QCheckBox(tr("Flatten Milestones hierarchy (flat list)"), msBox);
    m_milestonesFlatListCheck->setObjectName(QStringLiteral("MilestonesFlatListCheck"));
    msForm->addRow(tr("Milestones hierarchy indentation column:"), m_milestonesHierColCombo);
    msForm->addRow(QString(), m_milestonesFlatListCheck);
    lay->addWidget(msBox);

    lay->addStretch();
    return page;
}

QWidget* SettingsDialog::buildTestsPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    auto* box = new QGroupBox(tr("Test Plans, Suites && Execution"), page);
    auto* boxForm = new QFormLayout(box);
    m_testsHierColCombo = createHierarchyColumnCombo(box);
    m_testsColorResultsCheck = new QCheckBox(tr("Colorize Pass / Fail / Blocked execution result cells"), box);
    m_testsShowStepCountCheck = new QCheckBox(tr("Show step count next to Test Case status in Suites tree"), box);
    m_testsWrapSelector = new MultiColumnSelectorButton(box);
    m_testsWrapSelector->setAvailableColumns(wrappableColumnsForModule(QStringLiteral("tests")));
    boxForm->addRow(tr("Hierarchy indentation column:"), m_testsHierColCombo);
    boxForm->addRow(tr("Expanded (multi-line) columns:"), m_testsWrapSelector);
    boxForm->addRow(QString(), m_testsColorResultsCheck);
    boxForm->addRow(QString(), m_testsShowStepCountCheck);
    lay->addWidget(box);

    lay->addStretch();
    return page;
}

QWidget* SettingsDialog::buildFmeaPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    auto* box = new QGroupBox(tr("Failure Modes && Risk Alerts"), page);
    auto* boxForm = new QFormLayout(box);
    m_fmeaHierColCombo = createHierarchyColumnCombo(box);
    m_fmeaBoldHeadersCheck = new QCheckBox(tr("Bold FMEA Component group headers"), box);
    m_fmeaColorPrioCheck = new QCheckBox(tr("Colorize Action Priority (High / Medium / Low) cells"), box);
    m_fmeaWarnHighApCheck = new QCheckBox(tr("Include unmitigated High Action Priority items in top-bar Warnings indicator"), box);
    m_fmeaGroupByComponentCheck = new QCheckBox(tr("Group failure modes by Component"), box);
    m_fmeaGroupByComponentCheck->setObjectName(QStringLiteral("FmeaGroupByComponentCheck"));
    m_fmeaGroupByComponentCheck->setToolTip(
        tr("Display a Component grouping level above Failure Modes in the FMEA table"));
    m_fmeaFlatListCheck = new QCheckBox(tr("Flatten hierarchy (flat list for global sorting)"), box);
    m_fmeaWrapSelector = new MultiColumnSelectorButton(box);
    m_fmeaWrapSelector->setAvailableColumns(wrappableColumnsForModule(QStringLiteral("fmea")));
    boxForm->addRow(tr("Hierarchy indentation column:"), m_fmeaHierColCombo);
    boxForm->addRow(tr("Expanded (multi-line) columns:"), m_fmeaWrapSelector);
    boxForm->addRow(QString(), m_fmeaGroupByComponentCheck);
    boxForm->addRow(QString(), m_fmeaBoldHeadersCheck);
    boxForm->addRow(QString(), m_fmeaColorPrioCheck);
    boxForm->addRow(QString(), m_fmeaWarnHighApCheck);
    boxForm->addRow(QString(), m_fmeaFlatListCheck);
    lay->addWidget(box);

    lay->addStretch();
    return page;
}

QWidget* SettingsDialog::buildTraceabilityPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    auto* box = new QGroupBox(tr("Traceability Diagnostics && Navigation"), page);
    auto* boxLay = new QVBoxLayout(box);
    m_traceShowBannerCheck = new QCheckBox(tr("Show diagnostic alert banner for Suspect and Broken links in Inspector and Editors"), box);
    m_traceColorHealthCheck = new QCheckBox(tr("Colorize Link Health cells (OK / Suspect / Broken)"), box);
    m_traceWarnJumpTabCheck = new QCheckBox(tr("Jump directly to the Traceability tab when opening a suspect link warning"), box);
    boxLay->addWidget(m_traceShowBannerCheck);
    boxLay->addWidget(m_traceColorHealthCheck);
    boxLay->addWidget(m_traceWarnJumpTabCheck);
    lay->addWidget(box);

    lay->addStretch();
    return page;
}

QWidget* SettingsDialog::buildTagsPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

    m_tagsAutoEnabledCheck = new QCheckBox(tr("Enable automatic tags"), page);
    QFont bf = m_tagsAutoEnabledCheck->font();
    bf.setBold(true);
    m_tagsAutoEnabledCheck->setFont(bf);
    lay->addWidget(m_tagsAutoEnabledCheck);

    auto* hint = new QLabel(
        tr("Automatic tags are computed dynamically from artifact state, due dates, risk, and traceability links without modifying YAML files."),
        page);
    hint->setWordWrap(true);
    QFont hf = hint->font();
    if (hf.pointSize() > 8) hf.setPointSize(hf.pointSize() - 1);
    hf.setItalic(true);
    hint->setFont(hf);
    lay->addWidget(hint);

    m_tagsRulesGroup = new QGroupBox(tr("Automatic Tag Rules"), page);
    auto* rulesLay = new QVBoxLayout(m_tagsRulesGroup);
    rulesLay->setSpacing(6);

    m_tagsOverdueCheck = new QCheckBox(tr("Overdue — open tasks, FMEA actions, or milestones past their due/target date"), m_tagsRulesGroup);
    rulesLay->addWidget(m_tagsOverdueCheck);

    auto* dueSoonRow = new QHBoxLayout();
    m_tagsDueSoonCheck = new QCheckBox(tr("Due Soon — due/target date within the next:"), m_tagsRulesGroup);
    m_tagsDueSoonDaysSpin = new QSpinBox(m_tagsRulesGroup);
    m_tagsDueSoonDaysSpin->setRange(1, 60);
    m_tagsDueSoonDaysSpin->setSuffix(tr(" day(s)"));
    dueSoonRow->addWidget(m_tagsDueSoonCheck);
    dueSoonRow->addWidget(m_tagsDueSoonDaysSpin);
    dueSoonRow->addStretch();
    rulesLay->addLayout(dueSoonRow);

    m_tagsBlockedCheck = new QCheckBox(tr("Blocked — work items whose status is Blocked"), m_tagsRulesGroup);
    m_tagsHighRiskCheck = new QCheckBox(tr("High Risk — critical priority/severity, high safety level (ASIL-C/D, DAL-A/B, SIL-3/4), High AP / RPN >= 100, or At Risk milestone"), m_tagsRulesGroup);
    m_tagsSuspectLinkCheck = new QCheckBox(tr("Suspect Link — artifacts with unreviewed suspect traceability links"), m_tagsRulesGroup);
    m_tagsUntracedCheck = new QCheckBox(tr("Untraced — active requirements or test cases with no traceability links"), m_tagsRulesGroup);
    m_tagsUnassignedCheck = new QCheckBox(tr("Unassigned — open work items, FMEA actions, or milestones without an owner"), m_tagsRulesGroup);

    rulesLay->addWidget(m_tagsBlockedCheck);
    rulesLay->addWidget(m_tagsHighRiskCheck);
    rulesLay->addWidget(m_tagsSuspectLinkCheck);
    rulesLay->addWidget(m_tagsUntracedCheck);
    rulesLay->addWidget(m_tagsUnassignedCheck);

    auto* staleRow = new QHBoxLayout();
    m_tagsStaleCheck = new QCheckBox(tr("Stale — open/draft items with no updates for at least:"), m_tagsRulesGroup);
    m_tagsStaleDaysSpin = new QSpinBox(m_tagsRulesGroup);
    m_tagsStaleDaysSpin->setRange(1, 365);
    m_tagsStaleDaysSpin->setSuffix(tr(" day(s)"));
    staleRow->addWidget(m_tagsStaleCheck);
    staleRow->addWidget(m_tagsStaleDaysSpin);
    staleRow->addStretch();
    rulesLay->addLayout(staleRow);

    connect(m_tagsAutoEnabledCheck, &QCheckBox::toggled, m_tagsRulesGroup, &QGroupBox::setEnabled);
    connect(m_tagsDueSoonCheck, &QCheckBox::toggled, m_tagsDueSoonDaysSpin, &QSpinBox::setEnabled);
    connect(m_tagsStaleCheck, &QCheckBox::toggled, m_tagsStaleDaysSpin, &QSpinBox::setEnabled);

    lay->addWidget(m_tagsRulesGroup);
    lay->addStretch();
    return page;
}

void SettingsDialog::loadFromSettings() {
    auto selectComboData = [](QComboBox* cb, const QVariant& val) {
        const int idx = cb->findData(val);
        if (idx >= 0) cb->setCurrentIndex(idx);
    };

    // General
    m_userNameEdit->setText(AppSettings::userName());
    m_userEmailEdit->setText(AppSettings::userEmail());
    selectComboData(m_langCombo, AppSettings::language());
    selectComboData(m_iconThemeCombo, AppSettings::iconThemeMode());
    m_hideWelcomePanelsCheck->setChecked(AppSettings::hidePanelsOnWelcome());
    m_rememberPanelsCheck->setChecked(AppSettings::rememberPanelVisibility());
    m_showViewsInExplorerCheck->setChecked(AppSettings::showViewsInProjectExplorer());
    m_viewsGroupByCategoryCheck->setChecked(AppSettings::viewsDockGroupByCategory());
    m_explorerShowPrefixCheck->setChecked(AppSettings::projectExplorerShowPrefix());
    m_explorerShowInheritanceCheck->setChecked(AppSettings::projectExplorerShowInheritance());
    m_editorReadOnlyCheck->setChecked(AppSettings::editorReadOnlyDefault());
    m_editorTabHideIdCheck->setChecked(AppSettings::editorTabHideId());
    m_editorTabShowIconCheck->setChecked(AppSettings::editorTabShowIcon());
    m_editorTabShowTypeCheck->setChecked(AppSettings::editorTabShowType());
    m_floatingFiltersCheck->setChecked(AppSettings::floatingFilters());
    selectComboData(m_branchStyleCombo, AppSettings::branchLineStyle());
    selectComboData(m_hierarchyBandStyleCombo, AppSettings::hierarchyBandStyle());
    selectComboData(m_rowHeightCombo, AppSettings::tableRowHeight());
    if (m_rowHeightCombo->currentIndex() < 0) m_rowHeightCombo->setCurrentIndex(0);
    const bool bandShading = AppSettings::hierarchyBandShading();
    m_hierarchyBandShadingCheck->setChecked(bandShading);
    m_hierarchyBandStyleCombo->setEnabled(bandShading);
    m_hierarchyBeveledHeadersCheck->setChecked(AppSettings::hierarchyBeveledHeaders());
    m_hierarchySteppedHeightCheck->setChecked(AppSettings::hierarchySteppedHeight());
    m_hierarchyUnbrokenGroupsCheck->setChecked(AppSettings::hierarchyUnbrokenGroupRows());
    m_hierarchyShowRollupsCheck->setChecked(AppSettings::hierarchyShowRollups());
    const bool altRows = AppSettings::alternatingRowColors();
    const bool rowGrid = AppSettings::showTableRowGridlines();
    const bool colGrid = AppSettings::showTableColumnGridlines();
    m_altRowsCheck->setChecked(altRows);
    m_tableRowGridCheck->setChecked(rowGrid);
    m_tableColGridCheck->setChecked(colGrid);
    m_tableExtendGridCheck->setChecked(AppSettings::extendTableGridToViewport());
    m_tableExtendGridCheck->setEnabled(rowGrid || colGrid);
    m_tableExtendAltRowsCheck->setChecked(AppSettings::extendTableAltRowsToViewport());
    m_tableExtendAltRowsCheck->setEnabled(altRows);
    m_highlightOverdueCheck->setChecked(AppSettings::highlightOverdueItems());
    m_showTitleIconsCheck->setChecked(AppSettings::showTitleIcons());

    // Requirements
    selectComboData(m_reqHierColCombo, AppSettings::reqHierarchyColumn());
    selectComboData(m_reqDisplayCombo, AppSettings::reqDisplayMode());
    selectComboData(m_reqNumberingCombo, AppSettings::reqNumberingMode());
    m_reqBoldHeadingsCheck->setChecked(AppSettings::reqBoldHeadings());
    m_reqMarkdownHeadingsCheck->setChecked(AppSettings::reqMarkdownHeadings());
    m_reqShowThumbsCheck->setChecked(AppSettings::reqShowThumbnails());
    m_reqThumbHeightSpin->setValue(AppSettings::reqThumbMaxHeight());
    m_reqThumbHeightSpin->setEnabled(AppSettings::reqShowThumbnails());
    m_reqShowAttLineCheck->setChecked(AppSettings::reqShowAttachmentLine());
    m_reqColorStatusCheck->setChecked(AppSettings::reqColorizeStatus());
    m_reqOutlineCountsCheck->setChecked(AppSettings::reqOutlineCounts());
    m_reqFlatListCheck->setChecked(AppSettings::reqFlatList());
    m_reqWrapSelector->setSelectedColumns(AppSettings::reqWrappedColumns());

    // Plans & Tasks
    selectComboData(m_tasksHierColCombo, AppSettings::tasksHierarchyColumn());
    m_tasksBoldParentsCheck->setChecked(AppSettings::tasksBoldParents());
    m_tasksColorPrioCheck->setChecked(AppSettings::tasksColorizePriority());
    m_tasksShowDepsCheck->setChecked(AppSettings::tasksShowDependencies());
    m_tasksFlatListCheck->setChecked(AppSettings::tasksFlatList());
    m_kanbanShowFooterCheck->setChecked(AppSettings::kanbanShowFooter());
    m_kanbanColWidthSpin->setValue(AppSettings::kanbanColumnWidth());
    m_tasksWrapSelector->setSelectedColumns(AppSettings::tasksWrappedColumns());

    // Schedule
    selectComboData(m_scheduleHierColCombo, AppSettings::scheduleHierarchyColumn());
    m_scheduleFlatListCheck->setChecked(AppSettings::scheduleFlatList());
    selectComboData(m_milestonesHierColCombo, AppSettings::milestonesHierarchyColumn());
    m_milestonesFlatListCheck->setChecked(AppSettings::milestonesFlatList());
    m_ganttDayWidthSpin->setValue(AppSettings::ganttDayWidth());
    m_ganttShowSprintsCheck->setChecked(AppSettings::ganttShowSprints());
    m_ganttShowTodayCheck->setChecked(AppSettings::ganttShowTodayLine());
    m_ganttShowDepsCheck->setChecked(AppSettings::ganttShowDependencies());
    m_ganttShowLabelsCheck->setChecked(AppSettings::ganttShowLabels());
    m_scheduleCalWrapSelector->setSelectedColumns(AppSettings::scheduleCalWrappedColumns());

    // Tests
    selectComboData(m_testsHierColCombo, AppSettings::testsHierarchyColumn());
    m_testsColorResultsCheck->setChecked(AppSettings::testsColorizeResults());
    m_testsShowStepCountCheck->setChecked(AppSettings::testsShowStepCount());
    m_testsWrapSelector->setSelectedColumns(AppSettings::testsWrappedColumns());

    // FMEA
    selectComboData(m_fmeaHierColCombo, AppSettings::fmeaHierarchyColumn());
    m_fmeaGroupByComponentCheck->setChecked(AppSettings::fmeaGroupByComponent());
    m_fmeaBoldHeadersCheck->setChecked(AppSettings::fmeaBoldHeaders());
    m_fmeaColorPrioCheck->setChecked(AppSettings::fmeaColorizePriority());
    m_fmeaWarnHighApCheck->setChecked(AppSettings::fmeaWarnHighAp());
    m_fmeaFlatListCheck->setChecked(AppSettings::fmeaFlatList());
    m_fmeaWrapSelector->setSelectedColumns(AppSettings::fmeaWrappedColumns());

    // Traceability
    m_traceShowBannerCheck->setChecked(AppSettings::traceShowDiagnosticBanner());
    m_traceColorHealthCheck->setChecked(AppSettings::traceColorizeHealth());
    m_traceWarnJumpTabCheck->setChecked(AppSettings::traceWarningJumpsToTab());

    // Tags & Auto-Tags
    const bool tagsEnabled = AppSettings::autoTagsEnabled();
    m_tagsAutoEnabledCheck->setChecked(tagsEnabled);
    m_tagsRulesGroup->setEnabled(tagsEnabled);
    m_tagsOverdueCheck->setChecked(AppSettings::autoTagOverdue());
    m_tagsDueSoonCheck->setChecked(AppSettings::autoTagDueSoon());
    m_tagsDueSoonDaysSpin->setValue(AppSettings::autoTagDueSoonDays());
    m_tagsDueSoonDaysSpin->setEnabled(AppSettings::autoTagDueSoon());
    m_tagsBlockedCheck->setChecked(AppSettings::autoTagBlocked());
    m_tagsHighRiskCheck->setChecked(AppSettings::autoTagHighRisk());
    m_tagsSuspectLinkCheck->setChecked(AppSettings::autoTagSuspectLink());
    m_tagsUntracedCheck->setChecked(AppSettings::autoTagUntraced());
    m_tagsUnassignedCheck->setChecked(AppSettings::autoTagUnassigned());
    m_tagsStaleCheck->setChecked(AppSettings::autoTagStale());
    m_tagsStaleDaysSpin->setValue(AppSettings::autoTagStaleDays());
    m_tagsStaleDaysSpin->setEnabled(AppSettings::autoTagStale());
}

void SettingsDialog::applyDefaultsToUi() {
    auto selectComboData = [](QComboBox* cb, const QVariant& val) {
        const int idx = cb->findData(val);
        if (idx >= 0) cb->setCurrentIndex(idx);
    };

    // General
    m_userNameEdit->setText(AppSettings::defaultUserName());
    m_userEmailEdit->clear();
    selectComboData(m_langCombo, QStringLiteral("en_US"));
    selectComboData(m_iconThemeCombo, QStringLiteral("system"));
    m_hideWelcomePanelsCheck->setChecked(true);
    m_rememberPanelsCheck->setChecked(true);
    m_showViewsInExplorerCheck->setChecked(false);
    m_viewsGroupByCategoryCheck->setChecked(false);
    m_explorerShowPrefixCheck->setChecked(false);
    m_explorerShowInheritanceCheck->setChecked(false);
    m_editorReadOnlyCheck->setChecked(true);
    m_editorTabHideIdCheck->setChecked(true);
    m_editorTabShowIconCheck->setChecked(true);
    m_editorTabShowTypeCheck->setChecked(false);
    m_floatingFiltersCheck->setChecked(true);
    selectComboData(m_branchStyleCombo, QStringLiteral("dotted"));
    selectComboData(m_hierarchyBandStyleCombo, QStringLiteral("classic_gray"));
    selectComboData(m_rowHeightCombo, 22);
    m_hierarchyBandShadingCheck->setChecked(true);
    m_hierarchyBandStyleCombo->setEnabled(true);
    m_hierarchyBeveledHeadersCheck->setChecked(true);
    m_hierarchySteppedHeightCheck->setChecked(true);
    m_hierarchyUnbrokenGroupsCheck->setChecked(true);
    m_hierarchyShowRollupsCheck->setChecked(true);
    m_altRowsCheck->setChecked(true);
    m_tableRowGridCheck->setChecked(true);
    m_tableColGridCheck->setChecked(true);
    m_tableExtendGridCheck->setChecked(true);
    m_tableExtendGridCheck->setEnabled(true);
    m_tableExtendAltRowsCheck->setChecked(true);
    m_tableExtendAltRowsCheck->setEnabled(true);
    m_highlightOverdueCheck->setChecked(true);
    m_showTitleIconsCheck->setChecked(true);

    // Requirements
    selectComboData(m_reqHierColCombo, QStringLiteral("title"));
    selectComboData(m_reqDisplayCombo, QStringLiteral("statement"));
    selectComboData(m_reqNumberingCombo, QStringLiteral("headings"));
    m_reqBoldHeadingsCheck->setChecked(true);
    m_reqMarkdownHeadingsCheck->setChecked(true);
    m_reqShowThumbsCheck->setChecked(true);
    m_reqThumbHeightSpin->setValue(120);
    m_reqThumbHeightSpin->setEnabled(true);
    m_reqShowAttLineCheck->setChecked(true);
    m_reqColorStatusCheck->setChecked(true);
    m_reqOutlineCountsCheck->setChecked(true);
    m_reqFlatListCheck->setChecked(false);
    m_reqWrapSelector->setSelectedColumns({1});

    // Plans & Tasks
    selectComboData(m_tasksHierColCombo, QStringLiteral("title"));
    m_tasksBoldParentsCheck->setChecked(true);
    m_tasksColorPrioCheck->setChecked(true);
    m_tasksShowDepsCheck->setChecked(true);
    m_tasksFlatListCheck->setChecked(false);
    m_kanbanShowFooterCheck->setChecked(true);
    m_kanbanColWidthSpin->setValue(235);
    m_tasksWrapSelector->setSelectedColumns({});

    // Schedule
    selectComboData(m_scheduleHierColCombo, QStringLiteral("title"));
    m_scheduleFlatListCheck->setChecked(false);
    selectComboData(m_milestonesHierColCombo, QStringLiteral("title"));
    m_milestonesFlatListCheck->setChecked(false);
    m_ganttDayWidthSpin->setValue(22);
    m_ganttShowSprintsCheck->setChecked(true);
    m_ganttShowTodayCheck->setChecked(true);
    m_ganttShowDepsCheck->setChecked(true);
    m_ganttShowLabelsCheck->setChecked(true);
    m_scheduleCalWrapSelector->setSelectedColumns({});

    // Tests
    selectComboData(m_testsHierColCombo, QStringLiteral("title"));
    m_testsColorResultsCheck->setChecked(true);
    m_testsShowStepCountCheck->setChecked(true);
    m_testsWrapSelector->setSelectedColumns({});

    // FMEA
    selectComboData(m_fmeaHierColCombo, QStringLiteral("title"));
    m_fmeaGroupByComponentCheck->setChecked(true);
    m_fmeaBoldHeadersCheck->setChecked(true);
    m_fmeaColorPrioCheck->setChecked(true);
    m_fmeaWarnHighApCheck->setChecked(true);
    m_fmeaFlatListCheck->setChecked(false);
    m_fmeaWrapSelector->setSelectedColumns({});

    // Traceability
    m_traceShowBannerCheck->setChecked(true);
    m_traceColorHealthCheck->setChecked(true);
    m_traceWarnJumpTabCheck->setChecked(true);

    // Tags & Auto-Tags
    m_tagsAutoEnabledCheck->setChecked(true);
    m_tagsRulesGroup->setEnabled(true);
    m_tagsOverdueCheck->setChecked(true);
    m_tagsDueSoonCheck->setChecked(true);
    m_tagsDueSoonDaysSpin->setValue(3);
    m_tagsDueSoonDaysSpin->setEnabled(true);
    m_tagsBlockedCheck->setChecked(true);
    m_tagsHighRiskCheck->setChecked(true);
    m_tagsSuspectLinkCheck->setChecked(true);
    m_tagsUntracedCheck->setChecked(true);
    m_tagsUnassignedCheck->setChecked(true);
    m_tagsStaleCheck->setChecked(true);
    m_tagsStaleDaysSpin->setValue(14);
    m_tagsStaleDaysSpin->setEnabled(true);
}

void SettingsDialog::saveAndApply(bool closeOnDone) {
    const QString newLang = m_langCombo->currentData().toString();
    const bool langChanged = (newLang != m_appliedLanguage);

    AppSettings::setUserName(m_userNameEdit->text());
    AppSettings::setUserEmail(m_userEmailEdit->text());
    AppSettings::setLanguage(newLang);
    AppSettings::setIconThemeMode(m_iconThemeCombo->currentData().toString());
    AppSettings::setHidePanelsOnWelcome(m_hideWelcomePanelsCheck->isChecked());
    AppSettings::setRememberPanelVisibility(m_rememberPanelsCheck->isChecked());
    AppSettings::setShowViewsInProjectExplorer(m_showViewsInExplorerCheck->isChecked());
    AppSettings::setViewsDockGroupByCategory(m_viewsGroupByCategoryCheck->isChecked());
    AppSettings::setProjectExplorerShowPrefix(m_explorerShowPrefixCheck->isChecked());
    AppSettings::setProjectExplorerShowInheritance(m_explorerShowInheritanceCheck->isChecked());
    AppSettings::setEditorReadOnlyDefault(m_editorReadOnlyCheck->isChecked());
    AppSettings::setEditorTabHideId(m_editorTabHideIdCheck->isChecked());
    AppSettings::setEditorTabShowIcon(m_editorTabShowIconCheck->isChecked());
    AppSettings::setEditorTabShowType(m_editorTabShowTypeCheck->isChecked());
    AppSettings::setFloatingFilters(m_floatingFiltersCheck->isChecked());
    AppSettings::setBranchLineStyle(m_branchStyleCombo->currentData().toString());
    AppSettings::setHierarchyBandStyle(m_hierarchyBandStyleCombo->currentData().toString());
    AppSettings::setHierarchyBandShading(m_hierarchyBandShadingCheck->isChecked());
    AppSettings::setHierarchyBeveledHeaders(m_hierarchyBeveledHeadersCheck->isChecked());
    AppSettings::setHierarchySteppedHeight(m_hierarchySteppedHeightCheck->isChecked());
    AppSettings::setHierarchyUnbrokenGroupRows(m_hierarchyUnbrokenGroupsCheck->isChecked());
    AppSettings::setHierarchyShowRollups(m_hierarchyShowRollupsCheck->isChecked());
    AppSettings::setTableRowHeight(m_rowHeightCombo->currentData().toInt());
    AppSettings::setAlternatingRowColors(m_altRowsCheck->isChecked());
    AppSettings::setShowTableRowGridlines(m_tableRowGridCheck->isChecked());
    AppSettings::setShowTableColumnGridlines(m_tableColGridCheck->isChecked());
    AppSettings::setExtendTableGridToViewport(m_tableExtendGridCheck->isChecked());
    AppSettings::setExtendTableAltRowsToViewport(m_tableExtendAltRowsCheck->isChecked());
    AppSettings::setHighlightOverdueItems(m_highlightOverdueCheck->isChecked());
    AppSettings::setShowTitleIcons(m_showTitleIconsCheck->isChecked());

    AppSettings::setReqHierarchyColumn(m_reqHierColCombo->currentData().toString());
    AppSettings::setReqDisplayMode(m_reqDisplayCombo->currentData().toString());
    AppSettings::setReqNumberingMode(m_reqNumberingCombo->currentData().toString());
    AppSettings::setReqBoldHeadings(m_reqBoldHeadingsCheck->isChecked());
    AppSettings::setReqMarkdownHeadings(m_reqMarkdownHeadingsCheck->isChecked());
    AppSettings::setReqShowThumbnails(m_reqShowThumbsCheck->isChecked());
    AppSettings::setReqThumbMaxHeight(m_reqThumbHeightSpin->value());
    AppSettings::setReqShowAttachmentLine(m_reqShowAttLineCheck->isChecked());
    AppSettings::setReqColorizeStatus(m_reqColorStatusCheck->isChecked());
    AppSettings::setReqOutlineCounts(m_reqOutlineCountsCheck->isChecked());
    AppSettings::setReqFlatList(m_reqFlatListCheck->isChecked());
    AppSettings::setReqWrappedColumns(m_reqWrapSelector->selectedColumns());

    AppSettings::setTasksHierarchyColumn(m_tasksHierColCombo->currentData().toString());
    AppSettings::setTasksBoldParents(m_tasksBoldParentsCheck->isChecked());
    AppSettings::setTasksColorizePriority(m_tasksColorPrioCheck->isChecked());
    AppSettings::setTasksShowDependencies(m_tasksShowDepsCheck->isChecked());
    AppSettings::setTasksFlatList(m_tasksFlatListCheck->isChecked());
    AppSettings::setKanbanShowFooter(m_kanbanShowFooterCheck->isChecked());
    AppSettings::setKanbanColumnWidth(m_kanbanColWidthSpin->value());
    AppSettings::setTasksWrappedColumns(m_tasksWrapSelector->selectedColumns());

    AppSettings::setScheduleHierarchyColumn(m_scheduleHierColCombo->currentData().toString());
    AppSettings::setScheduleFlatList(m_scheduleFlatListCheck->isChecked());
    AppSettings::setMilestonesHierarchyColumn(m_milestonesHierColCombo->currentData().toString());
    AppSettings::setMilestonesFlatList(m_milestonesFlatListCheck->isChecked());
    AppSettings::setGanttDayWidth(m_ganttDayWidthSpin->value());
    AppSettings::setGanttShowSprints(m_ganttShowSprintsCheck->isChecked());
    AppSettings::setGanttShowTodayLine(m_ganttShowTodayCheck->isChecked());
    AppSettings::setGanttShowDependencies(m_ganttShowDepsCheck->isChecked());
    AppSettings::setGanttShowLabels(m_ganttShowLabelsCheck->isChecked());
    AppSettings::setScheduleCalWrappedColumns(m_scheduleCalWrapSelector->selectedColumns());

    AppSettings::setTestsHierarchyColumn(m_testsHierColCombo->currentData().toString());
    AppSettings::setTestsColorizeResults(m_testsColorResultsCheck->isChecked());
    AppSettings::setTestsShowStepCount(m_testsShowStepCountCheck->isChecked());
    AppSettings::setTestsWrappedColumns(m_testsWrapSelector->selectedColumns());

    AppSettings::setFmeaHierarchyColumn(m_fmeaHierColCombo->currentData().toString());
    AppSettings::setFmeaGroupByComponent(m_fmeaGroupByComponentCheck->isChecked());
    AppSettings::setFmeaBoldHeaders(m_fmeaBoldHeadersCheck->isChecked());
    AppSettings::setFmeaColorizePriority(m_fmeaColorPrioCheck->isChecked());
    AppSettings::setFmeaWarnHighAp(m_fmeaWarnHighApCheck->isChecked());
    AppSettings::setFmeaFlatList(m_fmeaFlatListCheck->isChecked());
    AppSettings::setFmeaWrappedColumns(m_fmeaWrapSelector->selectedColumns());

    AppSettings::setTraceShowDiagnosticBanner(m_traceShowBannerCheck->isChecked());
    AppSettings::setTraceColorizeHealth(m_traceColorHealthCheck->isChecked());
    AppSettings::setTraceWarningJumpsToTab(m_traceWarnJumpTabCheck->isChecked());

    AppSettings::setAutoTagsEnabled(m_tagsAutoEnabledCheck->isChecked());
    AppSettings::setAutoTagOverdue(m_tagsOverdueCheck->isChecked());
    AppSettings::setAutoTagDueSoon(m_tagsDueSoonCheck->isChecked());
    AppSettings::setAutoTagDueSoonDays(m_tagsDueSoonDaysSpin->value());
    AppSettings::setAutoTagBlocked(m_tagsBlockedCheck->isChecked());
    AppSettings::setAutoTagHighRisk(m_tagsHighRiskCheck->isChecked());
    AppSettings::setAutoTagSuspectLink(m_tagsSuspectLinkCheck->isChecked());
    AppSettings::setAutoTagUntraced(m_tagsUntracedCheck->isChecked());
    AppSettings::setAutoTagUnassigned(m_tagsUnassignedCheck->isChecked());
    AppSettings::setAutoTagStale(m_tagsStaleCheck->isChecked());
    AppSettings::setAutoTagStaleDays(m_tagsStaleDaysSpin->value());

    m_appliedLanguage = newLang;
    emit settingsApplied();

    if (langChanged) {
        QMessageBox::information(this, tr("Language Updated"),
                                 tr("Please restart Advanced-PLM for the new language to take full effect."));
    }

    if (closeOnDone) {
        accept();
    }
}

} // namespace plm
