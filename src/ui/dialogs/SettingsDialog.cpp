#include "ui/dialogs/SettingsDialog.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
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
}

QWidget* SettingsDialog::buildGeneralPage() {
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(2, 4, 8, 4);
    lay->setSpacing(10);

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
    m_editorReadOnlyCheck = new QCheckBox(tr("Open artifact editors in Read-Only mode by default"), panelsBox);
    m_floatingFiltersCheck = new QCheckBox(tr("Open filter builder as a floating window (DOORS style)"), panelsBox);
    panelsLay->addWidget(m_hideWelcomePanelsCheck);
    panelsLay->addWidget(m_rememberPanelsCheck);
    panelsLay->addWidget(m_editorReadOnlyCheck);
    panelsLay->addWidget(m_floatingFiltersCheck);
    lay->addWidget(panelsBox);

    auto* treeBox = new QGroupBox(tr("Trees && Tables"), page);
    auto* treeForm = new QFormLayout(treeBox);

    m_branchStyleCombo = new QComboBox(treeBox);
    m_branchStyleCombo->addItem(tr("Dotted lines (Default)"), QStringLiteral("dotted"));
    m_branchStyleCombo->addItem(tr("Solid lines"), QStringLiteral("solid"));
    m_branchStyleCombo->addItem(tr("None (Expand boxes only)"), QStringLiteral("none"));

    m_rowHeightCombo = new QComboBox(treeBox);
    m_rowHeightCombo->addItem(tr("Compact (22 px — Default)"), 22);
    m_rowHeightCombo->addItem(tr("Comfortable (26 px)"), 26);
    m_rowHeightCombo->addItem(tr("Relaxed (30 px)"), 30);

    m_altRowsCheck = new QCheckBox(tr("Use alternating row background shading in tables and trees"), treeBox);

    treeForm->addRow(tr("Tree branch connectors:"), m_branchStyleCombo);
    treeForm->addRow(tr("Table row density:"), m_rowHeightCombo);
    treeForm->addRow(QString(), m_altRowsCheck);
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

    gridForm->addRow(tr("Hierarchy indentation column:"), m_reqHierColCombo);
    gridForm->addRow(tr("Requirement primary text:"), m_reqDisplayCombo);
    gridForm->addRow(tr("Outline numbering:"), m_reqNumberingCombo);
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
    treeForm->addRow(tr("Hierarchy indentation column:"), m_tasksHierColCombo);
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
    m_ganttDayWidthSpin = new QSpinBox(ganttBox);
    m_ganttDayWidthSpin->setRange(14, 40);
    m_ganttDayWidthSpin->setSuffix(tr(" px / day"));
    m_ganttShowSprintsCheck = new QCheckBox(tr("Show shaded Sprint bands and header labels"), ganttBox);
    m_ganttShowTodayCheck = new QCheckBox(tr("Show vertical \"Today\" reference line"), ganttBox);
    m_ganttShowDepsCheck = new QCheckBox(tr("Show orthogonal dependency arrows between bars"), ganttBox);
    m_ganttShowLabelsCheck = new QCheckBox(tr("Show item ID labels beside Gantt bars and milestones"), ganttBox);

    ganttForm->addRow(tr("Horizontal day scale:"), m_ganttDayWidthSpin);
    ganttForm->addRow(QString(), m_ganttShowSprintsCheck);
    ganttForm->addRow(QString(), m_ganttShowTodayCheck);
    ganttForm->addRow(QString(), m_ganttShowDepsCheck);
    ganttForm->addRow(QString(), m_ganttShowLabelsCheck);
    lay->addWidget(ganttBox);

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
    m_testsBoldSuitesCheck = new QCheckBox(tr("Bold Test Suites"), box);
    m_testsColorResultsCheck = new QCheckBox(tr("Colorize Pass / Fail / Blocked execution result cells"), box);
    m_testsShowStepCountCheck = new QCheckBox(tr("Show step count next to Test Case status in Suites tree"), box);
    m_testsFlatListCheck = new QCheckBox(tr("Flatten hierarchy (flat list for global sorting)"), box);
    boxForm->addRow(tr("Hierarchy indentation column:"), m_testsHierColCombo);
    boxForm->addRow(QString(), m_testsBoldSuitesCheck);
    boxForm->addRow(QString(), m_testsColorResultsCheck);
    boxForm->addRow(QString(), m_testsShowStepCountCheck);
    boxForm->addRow(QString(), m_testsFlatListCheck);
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
    m_fmeaBoldHeadersCheck = new QCheckBox(tr("Bold FMEA Worksheets and Components"), box);
    m_fmeaColorPrioCheck = new QCheckBox(tr("Colorize Action Priority (High / Medium / Low) cells"), box);
    m_fmeaWarnHighApCheck = new QCheckBox(tr("Include unmitigated High Action Priority items in top-bar Warnings indicator"), box);
    m_fmeaFlatListCheck = new QCheckBox(tr("Flatten hierarchy (flat list for global sorting)"), box);
    boxForm->addRow(tr("Hierarchy indentation column:"), m_fmeaHierColCombo);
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

void SettingsDialog::loadFromSettings() {
    auto selectComboData = [](QComboBox* cb, const QVariant& val) {
        const int idx = cb->findData(val);
        if (idx >= 0) cb->setCurrentIndex(idx);
    };

    // General
    selectComboData(m_langCombo, AppSettings::language());
    selectComboData(m_iconThemeCombo, AppSettings::iconThemeMode());
    m_hideWelcomePanelsCheck->setChecked(AppSettings::hidePanelsOnWelcome());
    m_rememberPanelsCheck->setChecked(AppSettings::rememberPanelVisibility());
    m_editorReadOnlyCheck->setChecked(AppSettings::editorReadOnlyDefault());
    m_floatingFiltersCheck->setChecked(AppSettings::floatingFilters());
    selectComboData(m_branchStyleCombo, AppSettings::branchLineStyle());
    selectComboData(m_rowHeightCombo, AppSettings::tableRowHeight());
    if (m_rowHeightCombo->currentIndex() < 0) m_rowHeightCombo->setCurrentIndex(0);
    m_altRowsCheck->setChecked(AppSettings::alternatingRowColors());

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

    // Plans & Tasks
    selectComboData(m_tasksHierColCombo, AppSettings::tasksHierarchyColumn());
    m_tasksBoldParentsCheck->setChecked(AppSettings::tasksBoldParents());
    m_tasksColorPrioCheck->setChecked(AppSettings::tasksColorizePriority());
    m_tasksShowDepsCheck->setChecked(AppSettings::tasksShowDependencies());
    m_tasksFlatListCheck->setChecked(AppSettings::tasksFlatList());
    m_kanbanShowFooterCheck->setChecked(AppSettings::kanbanShowFooter());
    m_kanbanColWidthSpin->setValue(AppSettings::kanbanColumnWidth());

    // Schedule
    m_ganttDayWidthSpin->setValue(AppSettings::ganttDayWidth());
    m_ganttShowSprintsCheck->setChecked(AppSettings::ganttShowSprints());
    m_ganttShowTodayCheck->setChecked(AppSettings::ganttShowTodayLine());
    m_ganttShowDepsCheck->setChecked(AppSettings::ganttShowDependencies());
    m_ganttShowLabelsCheck->setChecked(AppSettings::ganttShowLabels());

    // Tests
    selectComboData(m_testsHierColCombo, AppSettings::testsHierarchyColumn());
    m_testsBoldSuitesCheck->setChecked(AppSettings::testsBoldSuites());
    m_testsColorResultsCheck->setChecked(AppSettings::testsColorizeResults());
    m_testsShowStepCountCheck->setChecked(AppSettings::testsShowStepCount());
    m_testsFlatListCheck->setChecked(AppSettings::testsFlatList());

    // FMEA
    selectComboData(m_fmeaHierColCombo, AppSettings::fmeaHierarchyColumn());
    m_fmeaBoldHeadersCheck->setChecked(AppSettings::fmeaBoldHeaders());
    m_fmeaColorPrioCheck->setChecked(AppSettings::fmeaColorizePriority());
    m_fmeaWarnHighApCheck->setChecked(AppSettings::fmeaWarnHighAp());
    m_fmeaFlatListCheck->setChecked(AppSettings::fmeaFlatList());

    // Traceability
    m_traceShowBannerCheck->setChecked(AppSettings::traceShowDiagnosticBanner());
    m_traceColorHealthCheck->setChecked(AppSettings::traceColorizeHealth());
    m_traceWarnJumpTabCheck->setChecked(AppSettings::traceWarningJumpsToTab());
}

void SettingsDialog::applyDefaultsToUi() {
    auto selectComboData = [](QComboBox* cb, const QVariant& val) {
        const int idx = cb->findData(val);
        if (idx >= 0) cb->setCurrentIndex(idx);
    };

    // General
    selectComboData(m_langCombo, QStringLiteral("en_US"));
    selectComboData(m_iconThemeCombo, QStringLiteral("system"));
    m_hideWelcomePanelsCheck->setChecked(true);
    m_rememberPanelsCheck->setChecked(true);
    m_editorReadOnlyCheck->setChecked(true);
    m_floatingFiltersCheck->setChecked(true);
    selectComboData(m_branchStyleCombo, QStringLiteral("dotted"));
    selectComboData(m_rowHeightCombo, 22);
    m_altRowsCheck->setChecked(true);

    // Requirements
    selectComboData(m_reqHierColCombo, QStringLiteral("id"));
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

    // Plans & Tasks
    selectComboData(m_tasksHierColCombo, QStringLiteral("id"));
    m_tasksBoldParentsCheck->setChecked(true);
    m_tasksColorPrioCheck->setChecked(true);
    m_tasksShowDepsCheck->setChecked(true);
    m_tasksFlatListCheck->setChecked(false);
    m_kanbanShowFooterCheck->setChecked(true);
    m_kanbanColWidthSpin->setValue(235);

    // Schedule
    m_ganttDayWidthSpin->setValue(22);
    m_ganttShowSprintsCheck->setChecked(true);
    m_ganttShowTodayCheck->setChecked(true);
    m_ganttShowDepsCheck->setChecked(true);
    m_ganttShowLabelsCheck->setChecked(true);

    // Tests
    selectComboData(m_testsHierColCombo, QStringLiteral("id"));
    m_testsBoldSuitesCheck->setChecked(true);
    m_testsColorResultsCheck->setChecked(true);
    m_testsShowStepCountCheck->setChecked(true);
    m_testsFlatListCheck->setChecked(false);

    // FMEA
    selectComboData(m_fmeaHierColCombo, QStringLiteral("id"));
    m_fmeaBoldHeadersCheck->setChecked(true);
    m_fmeaColorPrioCheck->setChecked(true);
    m_fmeaWarnHighApCheck->setChecked(true);
    m_fmeaFlatListCheck->setChecked(false);

    // Traceability
    m_traceShowBannerCheck->setChecked(true);
    m_traceColorHealthCheck->setChecked(true);
    m_traceWarnJumpTabCheck->setChecked(true);
}

void SettingsDialog::saveAndApply(bool closeOnDone) {
    const QString newLang = m_langCombo->currentData().toString();
    const bool langChanged = (newLang != m_appliedLanguage);

    AppSettings::setLanguage(newLang);
    AppSettings::setIconThemeMode(m_iconThemeCombo->currentData().toString());
    AppSettings::setHidePanelsOnWelcome(m_hideWelcomePanelsCheck->isChecked());
    AppSettings::setRememberPanelVisibility(m_rememberPanelsCheck->isChecked());
    AppSettings::setEditorReadOnlyDefault(m_editorReadOnlyCheck->isChecked());
    AppSettings::setFloatingFilters(m_floatingFiltersCheck->isChecked());
    AppSettings::setBranchLineStyle(m_branchStyleCombo->currentData().toString());
    AppSettings::setTableRowHeight(m_rowHeightCombo->currentData().toInt());
    AppSettings::setAlternatingRowColors(m_altRowsCheck->isChecked());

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

    AppSettings::setTasksHierarchyColumn(m_tasksHierColCombo->currentData().toString());
    AppSettings::setTasksBoldParents(m_tasksBoldParentsCheck->isChecked());
    AppSettings::setTasksColorizePriority(m_tasksColorPrioCheck->isChecked());
    AppSettings::setTasksShowDependencies(m_tasksShowDepsCheck->isChecked());
    AppSettings::setTasksFlatList(m_tasksFlatListCheck->isChecked());
    AppSettings::setKanbanShowFooter(m_kanbanShowFooterCheck->isChecked());
    AppSettings::setKanbanColumnWidth(m_kanbanColWidthSpin->value());

    AppSettings::setGanttDayWidth(m_ganttDayWidthSpin->value());
    AppSettings::setGanttShowSprints(m_ganttShowSprintsCheck->isChecked());
    AppSettings::setGanttShowTodayLine(m_ganttShowTodayCheck->isChecked());
    AppSettings::setGanttShowDependencies(m_ganttShowDepsCheck->isChecked());
    AppSettings::setGanttShowLabels(m_ganttShowLabelsCheck->isChecked());

    AppSettings::setTestsHierarchyColumn(m_testsHierColCombo->currentData().toString());
    AppSettings::setTestsBoldSuites(m_testsBoldSuitesCheck->isChecked());
    AppSettings::setTestsColorizeResults(m_testsColorResultsCheck->isChecked());
    AppSettings::setTestsShowStepCount(m_testsShowStepCountCheck->isChecked());
    AppSettings::setTestsFlatList(m_testsFlatListCheck->isChecked());

    AppSettings::setFmeaHierarchyColumn(m_fmeaHierColCombo->currentData().toString());
    AppSettings::setFmeaBoldHeaders(m_fmeaBoldHeadersCheck->isChecked());
    AppSettings::setFmeaColorizePriority(m_fmeaColorPrioCheck->isChecked());
    AppSettings::setFmeaWarnHighAp(m_fmeaWarnHighApCheck->isChecked());
    AppSettings::setFmeaFlatList(m_fmeaFlatListCheck->isChecked());

    AppSettings::setTraceShowDiagnosticBanner(m_traceShowBannerCheck->isChecked());
    AppSettings::setTraceColorizeHealth(m_traceColorHealthCheck->isChecked());
    AppSettings::setTraceWarningJumpsToTab(m_traceWarnJumpTabCheck->isChecked());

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
