#include "ui/views/LifecycleView.h"
#include "core/export/ExportService.h"
#include "core/model/ProjectConfig.h"
#include "core/model/WikiPage.h"
#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/RepositoryManager.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/IconProvider.h"
#include "ui/common/LayoutPersistence.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <optional>

namespace plm {
namespace {

struct ReadinessMetricSpec {
    QString key;
    QString displayName;
    QString defaultLabel;
    int defaultThreshold = 1;
};

QList<ReadinessMetricSpec> readinessMetricSpecs() {
    return {
        {QStringLiteral("wiki.pages_min"),
         QObject::tr("Wiki Pages (min)"),
         QObject::tr("Documentation pages in Wiki (>= 1)"),
         1},
        {QStringLiteral("requirements.approved_min"),
         QObject::tr("Approved Requirements (min)"),
         QObject::tr("Approved requirements (>= 1)"),
         1},
        {QStringLiteral("fmea.high_ap_mitigated"),
         QObject::tr("Unmitigated High-AP FMEA (max)"),
         QObject::tr("High-priority FMEA items without mitigation (0 recommended)"),
         0},
        {QStringLiteral("coverage.req_to_test_pct"),
         QObject::tr("Req-to-Test Coverage % (min)"),
         QObject::tr("Requirements covered by Test Cases (>= 80%)"),
         80},
        {QStringLiteral("links.suspect_max"),
         QObject::tr("Pending Suspect Links (max)"),
         QObject::tr("Pending suspect links (0 recommended)"),
         0},
        {QStringLiteral("tests.executed_min"),
         QObject::tr("Executed Tests (min)"),
         QObject::tr("Recorded test executions (>= 1)"),
         1},
        {QStringLiteral("tasks.open_blocker_bugs_max"),
         QObject::tr("Open Blocker Defects (max)"),
         QObject::tr("Open critical/blocker defects (0 recommended)"),
         0}
    };
}

QString friendlyTemplateLabel(const QString& key) {
    if (key == QLatin1String("nasa_se"))     return QObject::tr("NASA SE (Pre-A -> F)");
    if (key == QLatin1String("v_model"))     return QObject::tr("V-Model (Concept -> Ops)");
    if (key == QLatin1String("evt_dvt_pvt")) return QObject::tr("Hardware EVT / DVT / PVT");
    if (key == QLatin1String("fsae"))        return QObject::tr("Formula SAE / Competition");
    if (key == QLatin1String("custom"))      return QObject::tr("Custom Methodology");
    return projectTemplateDisplayName(key);
}

QString readinessMetricModuleLabel(const QString& metric) {
    if (metric == QLatin1String("requirements.approved_min")) return QObject::tr("Requirements");
    if (metric == QLatin1String("wiki.pages_min"))            return QObject::tr("Wiki");
    if (metric == QLatin1String("fmea.high_ap_mitigated"))    return QObject::tr("FMEA");
    if (metric == QLatin1String("tests.executed_min"))        return QObject::tr("Tests");
    if (metric == QLatin1String("coverage.req_to_test_pct"))  return QObject::tr("Traceability");
    if (metric == QLatin1String("links.suspect_max"))         return QObject::tr("Traceability");
    if (metric == QLatin1String("tasks.open_blocker_bugs_max")) return QObject::tr("Tasks");
    return QObject::tr("Requirements");
}

QString slugifyToken(const QString& raw, const QString& fallback = QStringLiteral("gate")) {
    QString s = raw.trimmed().toLower();
    static const QRegularExpression nonAlnum(QStringLiteral("[^a-z0-9]+"));
    s.replace(nonAlnum, QStringLiteral("-"));
    while (s.startsWith(QLatin1Char('-'))) s.remove(0, 1);
    while (s.endsWith(QLatin1Char('-'))) s.chop(1);
    return s.isEmpty() ? fallback : s;
}

int countSnapshotArtifacts(const SqliteIndex& index,
                           const QString& projectPathFilter,
                           bool includeSubprojects) {
    int count = 0;
    const QString subPrefix = projectPathFilter.isEmpty()
        ? QString()
        : (projectPathFilter + QLatin1Char('/'));
    for (const auto& a : index.allArtifacts()) {
        if (a.type == ArtifactType::Baseline || a.type == ArtifactType::Milestone) continue;
        if (includeSubprojects) {
            if (!projectPathFilter.isEmpty() &&
                a.projectPath != projectPathFilter &&
                !a.projectPath.startsWith(subPrefix)) {
                continue;
            }
        } else {
            if (a.projectPath != projectPathFilter) continue;
        }
        ++count;
    }
    return count;
}

QString formatPhaseStepperLabel(const LifecyclePhase& p, bool isCurrent) {
    const QString gate = p.gateReview.gateCode.trimmed();
    const QString star = isCurrent ? QStringLiteral(" ★") : QString();
    if (gate.isEmpty()) {
        return QStringLiteral("%1%2").arg(p.code, star);
    }
    return QStringLiteral("%1 (%2)%3").arg(p.code, gate, star);
}

QString buildPhaseStepperTooltip(const LifecyclePhase& p,
                                 bool isCurrent,
                                 const QList<ReadinessResult>& readiness) {
    int met = 0;
    for (const auto& r : readiness) {
        if (r.met) ++met;
    }
    QStringList lines;
    lines << QStringLiteral("%1 — %2%3")
                 .arg(p.code, p.name, isCurrent ? QObject::tr(" [Active Phase]") : QString());
    if (!p.objective.trimmed().isEmpty()) {
        lines << QObject::tr("Objective: %1").arg(p.objective.trimmed());
    }
    if (!p.gateReview.gateCode.isEmpty() || !p.gateReview.title.isEmpty()) {
        lines << QObject::tr("Gate: %1 — %2 (%3)")
                     .arg(p.gateReview.gateCode, p.gateReview.title, p.gateReview.status);
    } else {
        lines << QObject::tr("Gate Status: %1").arg(p.gateReview.status);
    }
    if (readiness.isEmpty()) {
        lines << QObject::tr("Readiness: No automated rules");
    } else {
        lines << QObject::tr("Readiness: %1 / %2 criteria met").arg(met).arg(readiness.size());
    }
    return lines.join(QLatin1Char('\n'));
}

QString formatTransition(const QString& changeType, const QString& oldVal, const QString& newVal) {
    if (changeType == QLatin1String("Added")) {
        return newVal.isEmpty() ? QStringLiteral("—") : newVal;
    }
    if (changeType == QLatin1String("Removed")) {
        return oldVal.isEmpty() ? QStringLiteral("—") : oldVal;
    }
    if (oldVal == newVal) {
        return newVal.isEmpty() ? QStringLiteral("—") : newVal;
    }
    return QStringLiteral("%1 -> %2")
        .arg(oldVal.isEmpty() ? QStringLiteral("—") : oldVal,
             newVal.isEmpty() ? QStringLiteral("—") : newVal);
}

} // namespace

// ---------------------------------------------------------------------------
// Constructor & Top-Level Layout
// ---------------------------------------------------------------------------
LifecycleView::LifecycleView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Page 0 Header Bar (Lifecycle Governance, Methodology Template, Enforcement Mode, Manage Phases)
    auto headerParts = createModuleCommandBar(this, QStringLiteral("LifecycleHeaderBar"), false);
    m_phasesHeaderWidget = headerParts.container;
    auto* headerRow = headerParts.rowWidget;
    auto* topRow = headerParts.rowLayout;

    m_enableCheck = new QCheckBox(tr("Enable Lifecycle Governance"), headerRow);
    m_enableCheck->setObjectName(QStringLiteral("LifecycleEnableCheck"));
    topRow->addWidget(m_enableCheck);

    topRow->addWidget(makeToolbarSeparator(headerRow));
    topRow->addWidget(makeToolbarLabel(tr("Methodology:"), headerRow));

    m_templateCombo = new QComboBox(headerRow);
    m_templateCombo->setObjectName(QStringLiteral("LifecycleTemplateCombo"));
    m_templateCombo->setMinimumWidth(185);
    styleToolbarInput(m_templateCombo);
    for (const QString& tpl : LifecycleService::availableTemplates()) {
        m_templateCombo->addItem(friendlyTemplateLabel(tpl), tpl);
    }
    topRow->addWidget(m_templateCombo);

    m_btnApplyTemplate = new QPushButton(IconProvider::reload(), tr("Apply Template..."), headerRow);
    m_btnApplyTemplate->setObjectName(QStringLiteral("LifecycleApplyTemplateBtn"));
    m_btnApplyTemplate->setToolTip(tr("Replace this project's lifecycle phases with the selected methodology template"));
    styleToolbarButton(m_btnApplyTemplate);
    topRow->addWidget(m_btnApplyTemplate);

    topRow->addWidget(makeToolbarSeparator(headerRow));
    topRow->addWidget(makeToolbarLabel(tr("Mode:"), headerRow));

    m_enforcementCombo = new QComboBox(headerRow);
    m_enforcementCombo->setObjectName(QStringLiteral("LifecycleEnforcementCombo"));
    m_enforcementCombo->addItem(tr("Advisory"), QStringLiteral("advisory"));
    m_enforcementCombo->addItem(tr("Strict Gate"), QStringLiteral("strict_gate"));
    m_enforcementCombo->setToolTip(
        tr("Advisory: guidance only, never blocks phase transitions.\n"
           "Strict Gate: blocks advancing to a later phase until readiness rules pass or the current gate is Completed / PassedWithWaivers."));
    styleToolbarInput(m_enforcementCombo);
    topRow->addWidget(m_enforcementCombo);

    topRow->addStretch(1);
    topRow->addWidget(makeToolbarSeparator(headerRow));

    m_btnManagePhases = new QPushButton(IconProvider::properties(), tr("Manage Phases..."), headerRow);
    m_btnManagePhases->setObjectName(QStringLiteral("LifecycleManagePhasesBtn"));
    m_btnManagePhases->setToolTip(tr("Add, reorder, remove, or customize lifecycle phases and readiness rules"));
    styleToolbarButton(m_btnManagePhases);
    topRow->addWidget(m_btnManagePhases);

    finalizeModuleCommandBar(headerParts);
    root->addWidget(m_phasesHeaderWidget);

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(QStringLiteral("LifecyclePagesStack"));
    auto* phasesTab = new QWidget(m_pages);
    auto* blTab = new QWidget(m_pages);
    setupPhasesTab(phasesTab);
    setupBaselinesTab(blTab);

    m_pages->addWidget(phasesTab); // 0: Lifecycle & Gates
    m_pages->addWidget(blTab);     // 1: Baselines v2
    root->addWidget(m_pages, 1);

    // Header connections
    connect(m_enableCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_updatingUi || !m_ws || !m_ws->isOpen()) return;
        if (m_lcConfig.enabled == checked) return;
        m_lcConfig.enabled = checked;
        m_ws->saveLifecycleConfig(m_projectPath, m_lcConfig);
        if (m_pages && m_pages->widget(0)) {
            m_pages->widget(0)->setEnabled(checked);
        }
        m_templateCombo->setEnabled(checked);
        m_btnApplyTemplate->setEnabled(checked);
        m_enforcementCombo->setEnabled(checked);
        m_btnManagePhases->setEnabled(checked);
        emit lifecycleToggled();
    });

    connect(m_btnApplyTemplate, &QPushButton::clicked, this, &LifecycleView::applySelectedTemplate);

    connect(m_enforcementCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (m_updatingUi || !m_ws || !m_ws->isOpen() || idx < 0) return;
        const QString mode = m_enforcementCombo->itemData(idx).toString();
        if (mode.isEmpty() || m_lcConfig.enforcementMode == mode) return;
        m_lcConfig.enforcementMode = mode;
        m_ws->saveLifecycleConfig(m_projectPath, m_lcConfig);
        updateEnforcementVisuals();
        emit lifecycleToggled();
    });

    connect(m_btnManagePhases, &QPushButton::clicked, this, &LifecycleView::openManagePhasesDialog);
}

// ---------------------------------------------------------------------------
// Page 0: Lifecycle & Gates Setup
// ---------------------------------------------------------------------------
void LifecycleView::setupPhasesTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // Phase Stepper inside a frameless horizontal scroll area so long methodologies never clip
    auto* stepperScroll = new QScrollArea(tab);
    stepperScroll->setFrameShape(QFrame::NoFrame);
    stepperScroll->setWidgetResizable(true);
    stepperScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    stepperScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    stepperScroll->setFixedHeight(42);

    m_stepperContainer = new QWidget(stepperScroll);
    m_stepperContainer->setObjectName(QStringLiteral("LifecyclePhaseStepper"));
    m_stepperLayout = new QHBoxLayout(m_stepperContainer);
    m_stepperLayout->setContentsMargins(8, 4, 8, 4);
    m_stepperLayout->setSpacing(6);
    m_stepperLayout->setAlignment(Qt::AlignVCenter);
    stepperScroll->setWidget(m_stepperContainer);
    lay->addWidget(stepperScroll, 0);
    lay->addWidget(makeToolbarBottomDivider(tab));

    auto* splitter = new QSplitter(Qt::Horizontal, tab);

    // Left: Guidance & Clickable Live Readiness
    auto* leftW = new QWidget(splitter);
    auto* leftLay = new QVBoxLayout(leftW);
    leftLay->setContentsMargins(0, 0, 4, 0);
    leftLay->setSpacing(6);

    auto* guideBox = new QGroupBox(tr("Phase Best Practices Guide"), leftW);
    auto* guideLay = new QVBoxLayout(guideBox);
    guideLay->setSpacing(4);
    m_phaseTitleLabel = new QLabel(guideBox);
    m_phaseTitleLabel->setFont(AppSettings::makeBoldFont(m_phaseTitleLabel->font()));
    m_phaseTitleLabel->setWordWrap(true);
    m_phaseObjectiveLabel = new QLabel(guideBox);
    m_phaseObjectiveLabel->setWordWrap(true);
    m_phaseGuidanceLabel = new QLabel(guideBox);
    m_phaseGuidanceLabel->setWordWrap(true);
    m_phaseActionsLabel = new QLabel(guideBox);
    m_phaseActionsLabel->setWordWrap(true);
    m_phaseActionsLabel->setForegroundRole(QPalette::PlaceholderText);
    m_phaseActionsLabel->setVisible(false);

    guideLay->addWidget(m_phaseTitleLabel);
    guideLay->addWidget(m_phaseObjectiveLabel);
    guideLay->addWidget(m_phaseGuidanceLabel);
    guideLay->addWidget(m_phaseActionsLabel);
    leftLay->addWidget(guideBox);

    m_readinessBox = new QGroupBox(tr("Live Readiness Checks (Advisory)"), leftW);
    auto* readyLay = new QVBoxLayout(m_readinessBox);
    readyLay->setSpacing(6);

    m_readinessBar = new QProgressBar(m_readinessBox);
    m_readinessBar->setObjectName(QStringLiteral("LifecycleReadinessBar"));
    m_readinessBar->setTextVisible(true);
    m_readinessBar->setMinimum(0);
    m_readinessBar->setMaximum(1);
    m_readinessBar->setValue(0);
    m_readinessBar->setFormat(tr("%v / %m criteria met (%p%)"));
    readyLay->addWidget(m_readinessBar);

    auto* readyHint = new QLabel(tr("Double-click any criterion to open its engineering module"), m_readinessBox);
    readyHint->setForegroundRole(QPalette::PlaceholderText);
    readyLay->addWidget(readyHint);

    m_readinessTable = new QTableWidget(0, 4, m_readinessBox);
    m_readinessTable->setObjectName(QStringLiteral("LifecycleReadinessTable"));
    m_readinessTable->setHorizontalHeaderLabels({
        tr("Criterion"),
        tr("Actual / Target"),
        tr("State"),
        tr("Module")
    });
    styleCompactTable(m_readinessTable);
    configureInteractiveHeader(m_readinessTable->horizontalHeader(), 40);
    m_readinessTable->setItemDelegateForColumn(2, new BeveledBadgeDelegate(BadgeMode::Status, m_readinessTable));
    m_readinessTable->setColumnWidth(0, 260);
    m_readinessTable->setColumnWidth(1, 180);
    m_readinessTable->setColumnWidth(2, 95);
    m_readinessTable->setColumnWidth(3, 105);
    m_readinessTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_readinessTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_readinessTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    readyLay->addWidget(m_readinessTable, 1);

    leftLay->addWidget(m_readinessBox, 1);

    // Right: Checklist (Entry/Exit & Evidence) + Technical Gate Review
    auto* rightW = new QWidget(splitter);
    auto* rightLay = new QVBoxLayout(rightW);
    rightLay->setContentsMargins(4, 0, 0, 0);
    rightLay->setSpacing(6);

    auto* chkBox = new QGroupBox(tr("Phase Entry / Exit Checklist"), rightW);
    auto* chkLay = new QVBoxLayout(chkBox);
    chkLay->setSpacing(6);

    m_checklistTable = new QTableWidget(0, 3, chkBox);
    m_checklistTable->setObjectName(QStringLiteral("LifecycleChecklistTable"));
    m_checklistTable->setHorizontalHeaderLabels({
        tr("Item"),
        tr("Type"),
        tr("Owner / Evidence")
    });
    styleCompactTable(m_checklistTable);
    configureInteractiveHeader(m_checklistTable->horizontalHeader(), 40);
    m_checklistTable->setColumnWidth(0, 240);
    m_checklistTable->setColumnWidth(1, 65);
    m_checklistTable->setColumnWidth(2, 130);
    m_checklistTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_checklistTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_checklistTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

    auto* chkBtns = new QHBoxLayout();
    chkBtns->setSpacing(4);
    m_btnAddChk = new QPushButton(IconProvider::add(), tr("Add Item"), chkBox);
    m_btnAddChk->setObjectName(QStringLiteral("LifecycleAddChecklistBtn"));
    m_btnEditChk = new QPushButton(IconProvider::editPage(), tr("Edit / Link Evidence..."), chkBox);
    m_btnEditChk->setObjectName(QStringLiteral("LifecycleEditChecklistBtn"));
    m_btnRemoveChk = new QPushButton(IconProvider::del(), tr("Remove"), chkBox);
    m_btnRemoveChk->setObjectName(QStringLiteral("LifecycleRemoveChecklistBtn"));
    m_btnOpenEvidence = new QPushButton(IconProvider::link(), tr("Open Evidence"), chkBox);
    m_btnOpenEvidence->setObjectName(QStringLiteral("LifecycleOpenEvidenceBtn"));

    chkBtns->addWidget(m_btnAddChk);
    chkBtns->addWidget(m_btnEditChk);
    chkBtns->addWidget(m_btnRemoveChk);
    chkBtns->addStretch(1);
    chkBtns->addWidget(m_btnOpenEvidence);

    chkLay->addWidget(m_checklistTable, 1);
    chkLay->addLayout(chkBtns);
    rightLay->addWidget(chkBox, 1);

    auto* gateBox = new QGroupBox(tr("Technical Gate Review"), rightW);
    auto* gateForm = new QFormLayout(gateBox);
    gateForm->setSpacing(6);

    m_gateStatusCombo = new QComboBox(gateBox);
    m_gateStatusCombo->setObjectName(QStringLiteral("LifecycleGateStatusCombo"));
    m_gateStatusCombo->addItems({
        QStringLiteral("NotStarted"),
        QStringLiteral("InPreparation"),
        QStringLiteral("ReadyForReview"),
        QStringLiteral("PassedWithWaivers"),
        QStringLiteral("Completed")
    });
    m_gateDateEdit = new QLineEdit(gateBox);
    m_gateDateEdit->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    m_gateReviewersEdit = new QLineEdit(gateBox);
    m_gateReviewersEdit->setPlaceholderText(tr("Comma-separated names"));

    auto* wikiRow = new QHBoxLayout();
    wikiRow->setContentsMargins(0, 0, 0, 0);
    wikiRow->setSpacing(4);
    m_gateWikiEdit = new QLineEdit(gateBox);
    m_gateWikiEdit->setPlaceholderText(tr("e.g., gates/cdr-minutes.md"));
    m_btnOpenMinutes = new QPushButton(IconProvider::wikiPage(), tr("Open"), gateBox);
    m_btnOpenMinutes->setObjectName(QStringLiteral("LifecycleOpenMinutesBtn"));
    m_btnOpenMinutes->setEnabled(false);
    wikiRow->addWidget(m_gateWikiEdit, 1);
    wikiRow->addWidget(m_btnOpenMinutes);

    m_gateWaiverEdit = new QTextEdit(gateBox);
    m_gateWaiverEdit->setMaximumHeight(68);
    m_gateWaiverEdit->setPlaceholderText(tr("Justification / waiver notes if proceeding with open items..."));

    gateForm->addRow(tr("Gate Status:"), m_gateStatusCombo);
    gateForm->addRow(tr("Review Date:"), m_gateDateEdit);
    gateForm->addRow(tr("Reviewers:"), m_gateReviewersEdit);
    gateForm->addRow(tr("Minutes (Wiki):"), wikiRow);
    gateForm->addRow(tr("Waivers / Notes:"), m_gateWaiverEdit);

    auto* gateBtns = new QHBoxLayout();
    gateBtns->setSpacing(6);
    m_btnGenMinutes = new QPushButton(IconProvider::wikiPage(), tr("Generate Gate Minutes in Wiki"), gateBox);
    m_btnGenMinutes->setObjectName(QStringLiteral("LifecycleGenGateMinutesBtn"));
    m_btnSavePhase = new QPushButton(IconProvider::save(), tr("Save Phase"), gateBox);
    m_btnSavePhase->setObjectName(QStringLiteral("LifecycleSavePhaseBtn"));
    m_btnSetActivePhase = new QPushButton(tr("Set as Active Phase"), gateBox);
    m_btnSetActivePhase->setObjectName(QStringLiteral("LifecycleSetActivePhaseBtn"));

    gateBtns->addWidget(m_btnGenMinutes);
    gateBtns->addStretch(1);
    gateBtns->addWidget(m_btnSavePhase);
    gateBtns->addWidget(m_btnSetActivePhase);
    gateForm->addRow(gateBtns);
    rightLay->addWidget(gateBox);

    splitter->addWidget(leftW);
    splitter->addWidget(rightW);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    bindPersistentSplitter(splitter, QStringLiteral("lifecycle_phase"));

    auto* phasesContentLay = new QVBoxLayout();
    phasesContentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                         kModuleContentMargin, kModuleContentMargin);
    phasesContentLay->setSpacing(kModuleContentMargin);
    phasesContentLay->addWidget(splitter, 1);
    lay->addLayout(phasesContentLay, 1);

    // Readiness clickable navigation
    connect(m_readinessTable, &QTableWidget::cellClicked, this, [this](int row, int col) {
        if (col != 3) return;
        if (auto* it = m_readinessTable->item(row, 0)) {
            const QString metric = it->data(Qt::UserRole).toString();
            if (!metric.isEmpty()) emit requestNavigateForReadinessMetric(metric);
        }
    });
    connect(m_readinessTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*col*/) {
        if (auto* it = m_readinessTable->item(row, 0)) {
            const QString metric = it->data(Qt::UserRole).toString();
            if (!metric.isEmpty()) emit requestNavigateForReadinessMetric(metric);
        }
    });

    // Checklist interactions
    connect(m_checklistTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (m_updatingUi || !item || item->column() != 0) return;
        if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
        const int row = item->row();
        auto& ph = m_phases[m_selectedPhaseIdx];
        if (row < 0 || row >= ph.checklist.size()) return;
        const bool isChecked = (item->checkState() == Qt::Checked);
        if (ph.checklist[row].checked == isChecked) return;
        ph.checklist[row].checked = isChecked;
        saveCurrentPhase();
    });

    connect(m_checklistTable, &QTableWidget::itemSelectionChanged, this, &LifecycleView::updateChecklistActionButtons);

    connect(m_checklistTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int col) {
        if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
        const auto& ph = m_phases[m_selectedPhaseIdx];
        if (row < 0 || row >= ph.checklist.size()) return;
        if (col == 2 && !ph.checklist[row].evidenceArtifactId.trimmed().isEmpty()) {
            emit requestOpenArtifactEditor(ph.checklist[row].evidenceArtifactId.trimmed());
            return;
        }
        openChecklistItemDialog(row);
    });

    ArtifactContextMenuEngine::attachToTable(
        m_checklistTable,
        this,
        m_ws,
        [this](int row) -> QString {
            if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return {};
            const auto& ph = m_phases[m_selectedPhaseIdx];
            if (row < 0 || row >= ph.checklist.size()) return {};
            return ph.checklist[row].evidenceArtifactId.trimmed();
        },
        ArtifactMenuSource::LifecycleModule,
        [this](ArtifactMenuRequest& req, int row) {
            req.showDelete = false;
            if (auto* textIt = m_checklistTable->item(row, 0)) {
                req.fallbackTitle = textIt->text();
            }
            req.onOpen = [this](const QString& id) {
                if (m_ws && m_ws->isOpen()) {
                    if (const auto sum = m_ws->index().findArtifact(id)) {
                        if (!ArtifactContextMenuEngine::supportsEditor(sum->type)) {
                            emit navigateToArtifact(id);
                            return;
                        }
                    }
                }
                emit requestOpenArtifactEditor(id);
            };
            req.onMutated = [this](const QString&) { refresh(); };
        });

    connect(m_btnAddChk, &QPushButton::clicked, this, [this]() { openChecklistItemDialog(-1); });
    connect(m_btnEditChk, &QPushButton::clicked, this, [this]() {
        const int row = m_checklistTable->currentRow();
        if (row >= 0) openChecklistItemDialog(row);
    });
    connect(m_btnRemoveChk, &QPushButton::clicked, this, &LifecycleView::removeSelectedChecklistItem);
    connect(m_btnOpenEvidence, &QPushButton::clicked, this, &LifecycleView::openSelectedEvidence);

    // Gate review actions
    connect(m_gateWikiEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (m_btnOpenMinutes) m_btnOpenMinutes->setEnabled(!text.trimmed().isEmpty());
    });
    connect(m_btnOpenMinutes, &QPushButton::clicked, this, [this]() {
        const QString ref = m_gateWikiEdit->text().trimmed();
        if (!ref.isEmpty()) emit requestOpenWikiPage(m_projectPath, ref);
    });
    connect(m_btnGenMinutes, &QPushButton::clicked, this, &LifecycleView::generateGateMinutesInWiki);
    connect(m_btnSavePhase, &QPushButton::clicked, this, &LifecycleView::saveCurrentPhase);
    connect(m_btnSetActivePhase, &QPushButton::clicked, this, &LifecycleView::setSelectedPhaseActive);

    updateChecklistActionButtons();
}

// ---------------------------------------------------------------------------
// Page 1: Baselines v2 Setup
// ---------------------------------------------------------------------------
void LifecycleView::setupBaselinesTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // Primary Baselines Command Bar
    auto blParts = createModuleCommandBar(tab, QStringLiteral("BaselinesToolbarFrame"), false);
    auto* tbRow = blParts.rowWidget;
    auto* topBtns = blParts.rowLayout;

    m_btnCreateBl = new QPushButton(IconProvider::add(), tr("Create Baseline..."), tbRow);
    m_btnCreateBl->setObjectName(QStringLiteral("BaselineCreateBtn"));
    styleToolbarButton(m_btnCreateBl);

    m_btnDeleteBl = new QPushButton(IconProvider::del(), tr("Delete"), tbRow);
    m_btnDeleteBl->setObjectName(QStringLiteral("BaselineDeleteBtn"));
    m_btnDeleteBl->setEnabled(false);
    styleToolbarButton(m_btnDeleteBl);

    m_btnExportBl = new QPushButton(IconProvider::exportDoc(), tr("Export Package..."), tbRow);
    m_btnExportBl->setObjectName(QStringLiteral("BaselineExportPackageBtn"));
    m_btnExportBl->setEnabled(false);
    styleToolbarButton(m_btnExportBl);

    topBtns->addWidget(m_btnCreateBl);
    topBtns->addWidget(m_btnDeleteBl);
    topBtns->addWidget(m_btnExportBl);
    topBtns->addWidget(makeToolbarSeparator(tbRow));

    topBtns->addWidget(makeToolbarLabel(tr("Base:"), tbRow));
    m_blBaseCombo = new QComboBox(tbRow);
    m_blBaseCombo->setObjectName(QStringLiteral("BaselineBaseCombo"));
    m_blBaseCombo->setMinimumWidth(155);
    styleToolbarInput(m_blBaseCombo);
    topBtns->addWidget(m_blBaseCombo);

    topBtns->addWidget(makeToolbarLabel(tr("Target:"), tbRow));
    m_blTargetCombo = new QComboBox(tbRow);
    m_blTargetCombo->setObjectName(QStringLiteral("BaselineTargetCombo"));
    m_blTargetCombo->setMinimumWidth(165);
    styleToolbarInput(m_blTargetCombo);
    topBtns->addWidget(m_blTargetCombo);

    m_btnDiff = new QPushButton(IconProvider::search(), tr("Compare"), tbRow);
    m_btnDiff->setObjectName(QStringLiteral("BaselineCompareBtn"));
    styleToolbarButton(m_btnDiff);
    topBtns->addWidget(m_btnDiff);
    topBtns->addStretch(1);

    finalizeModuleCommandBar(blParts);
    lay->addWidget(blParts.container);

    // Main vertical splitter: Top Baselines Table + Bottom Detail Tabs
    auto* splitter = new QSplitter(Qt::Vertical, tab);

    m_blTable = new QTableWidget(0, 7, splitter);
    m_blTable->setObjectName(QStringLiteral("BaselinesTable"));
    m_blTable->setHorizontalHeaderLabels({
        tr("ID"),
        tr("Name"),
        tr("Phase"),
        tr("Milestone"),
        tr("Created By"),
        tr("Date"),
        tr("Artifacts")
    });
    styleCompactTable(m_blTable);
    configureInteractiveHeader(m_blTable->horizontalHeader(), 40);
    m_blTable->setColumnWidth(0, 120);
    m_blTable->setColumnWidth(1, 220);
    m_blTable->setColumnWidth(2, 120);
    m_blTable->setColumnWidth(3, 140);
    m_blTable->setColumnWidth(4, 120);
    m_blTable->setColumnWidth(5, 110);
    m_blTable->setColumnWidth(6, 90);
    m_blTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_blTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_blTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_blTable->setContextMenuPolicy(Qt::CustomContextMenu);
    splitter->addWidget(m_blTable);

    // Bottom Inspection Area (2 clean North tabs)
    m_blDetailTabs = new QTabWidget(splitter);
    m_blDetailTabs->setObjectName(QStringLiteral("BaselineDetailTabs"));
    m_blDetailTabs->setTabPosition(QTabWidget::North);

    // Tab 0: Snapshot Browser
    auto* snapTab = new QWidget(m_blDetailTabs);
    auto* snapLay = new QVBoxLayout(snapTab);
    snapLay->setContentsMargins(6, 6, 6, 6);
    snapLay->setSpacing(6);

    auto* snapFilterRow = new QHBoxLayout();
    snapFilterRow->setSpacing(6);
    m_snapSearchEdit = new QLineEdit(snapTab);
    m_snapSearchEdit->setObjectName(QStringLiteral("BaselineSnapshotSearchEdit"));
    m_snapSearchEdit->setClearButtonEnabled(true);
    m_snapSearchEdit->setPlaceholderText(tr("Filter snapshot by ID, title, owner..."));
    m_snapSearchEdit->setMinimumWidth(220);
    m_snapSearchEdit->setMaximumWidth(340);

    m_snapTypeCombo = new QComboBox(snapTab);
    m_snapTypeCombo->setObjectName(QStringLiteral("BaselineSnapshotTypeCombo"));
    m_snapTypeCombo->addItem(tr("All Types"), QString());
    m_snapTypeCombo->setMinimumWidth(150);

    m_snapSummaryLabel = new QLabel(tr("Select a baseline above to inspect its frozen artifacts."), snapTab);
    m_snapSummaryLabel->setObjectName(QStringLiteral("BaselineSnapshotSummaryLabel"));
    m_snapSummaryLabel->setForegroundRole(QPalette::PlaceholderText);

    snapFilterRow->addWidget(m_snapSearchEdit);
    snapFilterRow->addWidget(m_snapTypeCombo);
    snapFilterRow->addStretch(1);
    snapFilterRow->addWidget(m_snapSummaryLabel);
    snapLay->addLayout(snapFilterRow);

    m_blSnapshotTable = new QTableWidget(0, 9, snapTab);
    m_blSnapshotTable->setObjectName(QStringLiteral("BaselineSnapshotTable"));
    m_blSnapshotTable->setHorizontalHeaderLabels({
        tr("ID"),
        tr("Type"),
        tr("Title"),
        tr("Version"),
        tr("Status"),
        tr("Priority"),
        tr("Owner"),
        tr("Links"),
        tr("SHA-256")
    });
    styleCompactTable(m_blSnapshotTable);
    configureInteractiveHeader(m_blSnapshotTable->horizontalHeader(), 40);
    m_blSnapshotTable->setItemDelegateForColumn(4, new BeveledBadgeDelegate(BadgeMode::Status, m_blSnapshotTable));
    m_blSnapshotTable->setItemDelegateForColumn(5, new BeveledBadgeDelegate(BadgeMode::Priority, m_blSnapshotTable));
    m_blSnapshotTable->setColumnWidth(0, 120);
    m_blSnapshotTable->setColumnWidth(1, 130);
    m_blSnapshotTable->setColumnWidth(2, 240);
    m_blSnapshotTable->setColumnWidth(3, 75);
    m_blSnapshotTable->setColumnWidth(4, 100);
    m_blSnapshotTable->setColumnWidth(5, 95);
    m_blSnapshotTable->setColumnWidth(6, 110);
    m_blSnapshotTable->setColumnWidth(7, 60);
    m_blSnapshotTable->setColumnWidth(8, 105);
    m_blSnapshotTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_blSnapshotTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_blSnapshotTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    snapLay->addWidget(m_blSnapshotTable, 1);

    m_blDetailTabs->addTab(snapTab, IconProvider::baselines(), tr("Snapshot Browser"));

    // Tab 1: Compare Diff
    auto* diffTab = new QWidget(m_blDetailTabs);
    auto* diffLay = new QVBoxLayout(diffTab);
    diffLay->setContentsMargins(6, 6, 6, 6);
    diffLay->setSpacing(6);

    auto* diffHeaderRow = new QHBoxLayout();
    diffHeaderRow->setSpacing(8);
    m_diffSummaryLabel = new QLabel(tr("Select Base and Target above and click Compare."), diffTab);
    m_diffSummaryLabel->setObjectName(QStringLiteral("BaselineDiffSummaryLabel"));
    m_diffShowAddedCheck = new QCheckBox(tr("Added"), diffTab);
    m_diffShowAddedCheck->setObjectName(QStringLiteral("BaselineDiffAddedCheck"));
    m_diffShowAddedCheck->setChecked(true);
    m_diffShowModifiedCheck = new QCheckBox(tr("Modified"), diffTab);
    m_diffShowModifiedCheck->setObjectName(QStringLiteral("BaselineDiffModifiedCheck"));
    m_diffShowModifiedCheck->setChecked(true);
    m_diffShowRemovedCheck = new QCheckBox(tr("Removed"), diffTab);
    m_diffShowRemovedCheck->setObjectName(QStringLiteral("BaselineDiffRemovedCheck"));
    m_diffShowRemovedCheck->setChecked(true);

    diffHeaderRow->addWidget(m_diffSummaryLabel, 1);
    diffHeaderRow->addWidget(m_diffShowAddedCheck);
    diffHeaderRow->addWidget(m_diffShowModifiedCheck);
    diffHeaderRow->addWidget(m_diffShowRemovedCheck);
    diffLay->addLayout(diffHeaderRow);

    m_diffTable = new QTableWidget(0, 7, diffTab);
    m_diffTable->setObjectName(QStringLiteral("BaselineDiffTable"));
    m_diffTable->setHorizontalHeaderLabels({
        tr("Change"),
        tr("ID"),
        tr("Type"),
        tr("Title"),
        tr("Version"),
        tr("Status"),
        tr("Changed Fields")
    });
    styleCompactTable(m_diffTable);
    configureInteractiveHeader(m_diffTable->horizontalHeader(), 40);
    m_diffTable->setItemDelegateForColumn(0, new BeveledBadgeDelegate(BadgeMode::Status, m_diffTable));
    m_diffTable->setColumnWidth(0, 95);
    m_diffTable->setColumnWidth(1, 120);
    m_diffTable->setColumnWidth(2, 130);
    m_diffTable->setColumnWidth(3, 230);
    m_diffTable->setColumnWidth(4, 110);
    m_diffTable->setColumnWidth(5, 130);
    m_diffTable->setColumnWidth(6, 190);
    m_diffTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_diffTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_diffTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    diffLay->addWidget(m_diffTable, 1);

    m_blDetailTabs->addTab(diffTab, IconProvider::traceability(), tr("Compare Diff"));

    splitter->addWidget(m_blDetailTabs);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    bindPersistentSplitter(splitter, QStringLiteral("lifecycle_baselines"));

    auto* blContentLay = new QVBoxLayout();
    blContentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                     kModuleContentMargin, kModuleContentMargin);
    blContentLay->setSpacing(kModuleContentMargin);
    blContentLay->addWidget(splitter, 1);
    lay->addLayout(blContentLay, 1);

    // Baselines signals
    connect(m_btnCreateBl, &QPushButton::clicked, this, &LifecycleView::openCreateBaselineDialog);
    connect(m_btnDeleteBl, &QPushButton::clicked, this, &LifecycleView::deleteSelectedBaseline);
    connect(m_btnExportBl, &QPushButton::clicked, this, &LifecycleView::exportSelectedBaseline);
    connect(m_btnDiff, &QPushButton::clicked, this, &LifecycleView::runBaselineDiff);

    connect(m_blTable, &QTableWidget::itemSelectionChanged, this, [this]() {
        const Baseline* bl = selectedBaseline();
        const bool hasSel = (bl != nullptr);
        m_btnDeleteBl->setEnabled(hasSel);
        m_btnExportBl->setEnabled(hasSel);
        populateSnapshotBrowser(bl);
        if (!m_updatingUi) {
            if (bl) {
                emit artifactSelected(bl->id);
                emit baselineSelectionChanged(bl->id);
            } else {
                emit baselineSelectionChanged(QString());
            }
        }
    });

    ArtifactContextMenuEngine::attachToTable(
        m_blTable,
        this,
        m_ws,
        [this](int row) -> QString {
            if (auto* it = m_blTable->item(row, 0)) {
                return it->data(Qt::UserRole).toString();
            }
            return {};
        },
        ArtifactMenuSource::LifecycleModule,
        [this](ArtifactMenuRequest& req, int row) {
            req.showOpen = false;
            if (auto* nameIt = m_blTable->item(row, 1)) {
                req.fallbackTitle = nameIt->text();
            }
            const QString blId = req.artifactId;
            req.primaryActions.append({
                QStringLiteral("lifecycle.inspectSnapshot"),
                tr("Inspect Snapshot"),
                IconProvider::baselines(),
                [this]() {
                    m_blDetailTabs->setCurrentIndex(0);
                    populateSnapshotBrowser(selectedBaseline());
                },
                true, false, false, false, false
            });
            req.primaryActions.append({
                QStringLiteral("lifecycle.compareAgainstLive"),
                tr("Compare Against Current Live"),
                IconProvider::traceability(),
                [this, blId]() {
                    const int baseIdx = m_blBaseCombo->findData(blId);
                    if (baseIdx >= 0) m_blBaseCombo->setCurrentIndex(baseIdx);
                    const int targetIdx = m_blTargetCombo->findData(QStringLiteral("__CURRENT__"));
                    if (targetIdx >= 0) m_blTargetCombo->setCurrentIndex(targetIdx);
                    runBaselineDiff();
                },
                true, false, false, false, false
            });
            req.primaryActions.append({
                QStringLiteral("lifecycle.exportReleasePackage"),
                tr("Export Release Package..."),
                IconProvider::exportDoc(),
                [this]() { exportSelectedBaseline(); },
                true, false, false, true, false
            });
            req.onDelete = [this](const QString&) { deleteSelectedBaseline(); };
            req.onMutated = [this](const QString&) { refresh(); };
        });

    auto openLiveArtifact = [this](const QString& id) {
        if (m_ws && m_ws->isOpen()) {
            if (const auto sum = m_ws->index().findArtifact(id)) {
                if (!ArtifactContextMenuEngine::supportsEditor(sum->type)) {
                    emit navigateToArtifact(id);
                    return;
                }
            }
        }
        emit requestOpenArtifactEditor(id);
    };

    connect(m_snapSearchEdit, &QLineEdit::textChanged, this, &LifecycleView::applySnapshotFilter);
    connect(m_snapTypeCombo, &QComboBox::currentIndexChanged, this, &LifecycleView::applySnapshotFilter);

    connect(m_blSnapshotTable, &QTableWidget::cellClicked, this, [this](int row, int /*col*/) {
        if (auto* it = m_blSnapshotTable->item(row, 0)) {
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) emit artifactSelected(id);
        }
    });
    connect(m_blSnapshotTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*col*/) {
        if (auto* it = m_blSnapshotTable->item(row, 0)) {
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
        }
    });

    ArtifactContextMenuEngine::attachToTable(
        m_blSnapshotTable,
        this,
        m_ws,
        [this](int row) -> QString {
            if (auto* it = m_blSnapshotTable->item(row, 0)) {
                return it->data(Qt::UserRole).toString();
            }
            return {};
        },
        ArtifactMenuSource::LifecycleModule,
        [this, openLiveArtifact](ArtifactMenuRequest& req, int row) {
            req.readOnly = true;
            if (auto* titleIt = m_blSnapshotTable->item(row, 2)) {
                req.fallbackTitle = titleIt->text();
            }
            req.onOpen = openLiveArtifact;
        });

    connect(m_diffShowAddedCheck, &QCheckBox::toggled, this, &LifecycleView::applyDiffFilter);
    connect(m_diffShowModifiedCheck, &QCheckBox::toggled, this, &LifecycleView::applyDiffFilter);
    connect(m_diffShowRemovedCheck, &QCheckBox::toggled, this, &LifecycleView::applyDiffFilter);

    connect(m_diffTable, &QTableWidget::cellClicked, this, [this](int row, int /*col*/) {
        if (auto* it = m_diffTable->item(row, 1)) {
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) emit artifactSelected(id);
        }
    });
    connect(m_diffTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*col*/) {
        if (auto* it = m_diffTable->item(row, 1)) {
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
        }
    });

    ArtifactContextMenuEngine::attachToTable(
        m_diffTable,
        this,
        m_ws,
        [this](int row) -> QString {
            if (auto* it = m_diffTable->item(row, 1)) {
                return it->data(Qt::UserRole).toString();
            }
            return {};
        },
        ArtifactMenuSource::LifecycleModule,
        [this, openLiveArtifact](ArtifactMenuRequest& req, int row) {
            req.readOnly = true;
            if (auto* titleIt = m_diffTable->item(row, 3)) {
                req.fallbackTitle = titleIt->text();
            }
            req.onOpen = openLiveArtifact;
        });
}

// ---------------------------------------------------------------------------
// Public Navigation & Scope API
// ---------------------------------------------------------------------------
void LifecycleView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void LifecycleView::setIncludeSubprojects(bool include) {
    if (m_includeSubprojects == include) return;
    m_includeSubprojects = include;
    if (m_ws && m_ws->isOpen()) {
        refreshBaselines();
    }
}

void LifecycleView::setGlobalScopeManaged(bool managed) {
    Q_UNUSED(managed);
}

void LifecycleView::refresh() {
    m_refreshPending = false;
    if (!m_ws || !m_ws->isOpen()) return;
    refreshPhases();
    refreshBaselines();
}

void LifecycleView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

int LifecycleView::currentPageIndex() const {
    return m_pages ? m_pages->currentIndex() : 0;
}

void LifecycleView::setPage(int index) {
    if (!m_pages || index < 0 || index >= m_pages->count()) return;
    m_pages->setCurrentIndex(index);
    if (m_phasesHeaderWidget) {
        m_phasesHeaderWidget->setVisible(index == 0);
    }
}

void LifecycleView::showPhasesPage() { setPage(0); }
void LifecycleView::showBaselinesPage() { setPage(1); }

void LifecycleView::selectPhase(const QString& phaseId) {
    showPhasesPage();
    if (m_phases.isEmpty() && m_ws && m_ws->isOpen()) {
        refreshPhases();
    }
    if (phaseId.isEmpty()) return;
    for (int i = 0; i < m_phases.size(); ++i) {
        if (m_phases[i].id == phaseId) {
            displayPhase(i);
            return;
        }
    }
}

void LifecycleView::selectBaseline(const QString& baselineId) {
    if (baselineId.isEmpty() || !m_pages || !m_blTable) return;
    showBaselinesPage();
    if (m_baselines.isEmpty() && m_ws && m_ws->isOpen()) {
        refreshBaselines();
    }
    for (int r = 0; r < m_blTable->rowCount(); ++r) {
        if (auto* it = m_blTable->item(r, 0)) {
            if (it->data(Qt::UserRole).toString() == baselineId || it->text() == baselineId) {
                m_blTable->selectRow(r);
                m_blTable->scrollToItem(it, QAbstractItemView::PositionAtCenter);
                m_blTable->setFocus();
                break;
            }
        }
    }
    if (m_blBaseCombo) {
        const int idx = m_blBaseCombo->findData(baselineId);
        if (idx >= 0) m_blBaseCombo->setCurrentIndex(idx);
    }
}

void LifecycleView::openManagePhasesFromOutline() {
    showPhasesPage();
    openManagePhasesDialog();
}

void LifecycleView::generateGateMinutesFromOutline(const QString& phaseId) {
    if (!phaseId.isEmpty()) {
        selectPhase(phaseId);
    } else {
        showPhasesPage();
    }
    generateGateMinutesInWiki();
}

void LifecycleView::createBaselineFromOutline() {
    showBaselinesPage();
    openCreateBaselineDialog();
}

void LifecycleView::compareBaselineVsCurrentFromOutline(const QString& baselineId) {
    selectBaseline(baselineId);
    if (m_blTargetCombo) {
        int targetIdx = m_blTargetCombo->findData(QStringLiteral("__CURRENT__"));
        if (targetIdx < 0 && m_blTargetCombo->count() > 0) {
            targetIdx = 0;
        }
        if (targetIdx >= 0) {
            m_blTargetCombo->setCurrentIndex(targetIdx);
        }
    }
    runBaselineDiff();
}

void LifecycleView::exportBaselineFromOutline(const QString& baselineId) {
    selectBaseline(baselineId);
    exportSelectedBaseline();
}

// ---------------------------------------------------------------------------
// Page 0: Lifecycle Phases & Gate Governance Logic
// ---------------------------------------------------------------------------
void LifecycleView::updateEnforcementVisuals() {
    const bool strict = (m_lcConfig.enforcementMode == QLatin1String("strict_gate"));
    if (m_readinessBox) {
        m_readinessBox->setTitle(strict
            ? tr("Live Readiness Checks (Strict Gate)")
            : tr("Live Readiness Checks (Advisory)"));
    }
}

void LifecycleView::removeStalePhaseFiles(const QList<LifecyclePhase>& nextPhases) {
    if (!m_ws || !m_ws->isOpen()) return;
    QSet<QString> keepIds;
    for (const auto& ph : nextPhases) {
        keepIds.insert(ph.id);
    }
    const QDir lcDir(QDir(m_ws->repo().projectAbsDir(m_projectPath)).filePath(QStringLiteral("lifecycle")));
    for (const auto& oldPh : m_phases) {
        if (!keepIds.contains(oldPh.id) && RepositoryManager::isSafeArtifactId(oldPh.id)) {
            QFile::remove(lcDir.filePath(QStringLiteral("%1.yaml").arg(oldPh.id)));
        }
    }
}

void LifecycleView::refreshPhases() {
    if (!m_ws || !m_ws->isOpen()) return;

    m_updatingUi = true;
    auto cfg = m_ws->repo().loadLifecycleConfig(m_projectPath);
    m_lcConfig = cfg.value_or(LifecycleConfig{});
    m_phases = m_ws->repo().loadLifecyclePhases(m_projectPath);

    m_enableCheck->setChecked(m_lcConfig.enabled);
    if (m_pages && m_pages->widget(0)) {
        m_pages->widget(0)->setEnabled(m_lcConfig.enabled);
    }
    m_templateCombo->setEnabled(m_lcConfig.enabled);
    m_btnApplyTemplate->setEnabled(m_lcConfig.enabled);
    m_enforcementCombo->setEnabled(m_lcConfig.enabled);
    m_btnManagePhases->setEnabled(m_lcConfig.enabled);

    int tplIdx = m_templateCombo->findData(m_lcConfig.templateName);
    if (tplIdx < 0 && !m_lcConfig.templateName.isEmpty()) {
        m_templateCombo->addItem(friendlyTemplateLabel(m_lcConfig.templateName), m_lcConfig.templateName);
        tplIdx = m_templateCombo->count() - 1;
    }
    if (tplIdx >= 0) m_templateCombo->setCurrentIndex(tplIdx);

    int modeIdx = m_enforcementCombo->findData(m_lcConfig.enforcementMode);
    if (modeIdx < 0) modeIdx = 0;
    m_enforcementCombo->setCurrentIndex(modeIdx);
    updateEnforcementVisuals();

    // Clear stepper buttons
    m_stepperButtons.clear();
    while (QLayoutItem* item = m_stepperLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    int activeIdx = 0;
    for (int i = 0; i < m_phases.size(); ++i) {
        const auto& p = m_phases[i];
        const bool isCurrent = (p.id == m_lcConfig.currentPhaseId);
        if (isCurrent) activeIdx = i;

        const auto readiness = LifecycleService::evaluateReadiness(p, m_ws->index(), m_projectPath);
        auto* btn = new QPushButton(formatPhaseStepperLabel(p, isCurrent), m_stepperContainer);
        btn->setObjectName(QStringLiteral("PhaseStepBtn_%1").arg(p.id));
        btn->setCheckable(true);
        btn->setChecked(i == m_selectedPhaseIdx);
        styleToolbarButton(btn);
        btn->setToolTip(buildPhaseStepperTooltip(p, isCurrent, readiness));
        connect(btn, &QPushButton::clicked, this, [this, i]() {
            displayPhase(i);
        });
        m_stepperLayout->addWidget(btn);
        m_stepperButtons.append(btn);
    }
    m_stepperLayout->addStretch(1);

    if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) {
        m_selectedPhaseIdx = activeIdx;
    }

    m_updatingUi = false;

    if (!m_phases.isEmpty()) {
        displayPhase(m_selectedPhaseIdx);
    } else {
        m_phaseTitleLabel->setText(tr("No lifecycle phases configured"));
        m_phaseObjectiveLabel->clear();
        m_phaseGuidanceLabel->setText(tr("Select a methodology template above and click Apply Template, or open Manage Phases."));
        m_phaseActionsLabel->setVisible(false);
        m_readinessBar->setMaximum(1);
        m_readinessBar->setValue(0);
        m_readinessBar->setFormat(tr("No phases configured"));
        m_readinessTable->setRowCount(0);
        m_checklistTable->setRowCount(0);
        updateChecklistActionButtons();
    }
}

void LifecycleView::displayPhase(int index) {
    if (index < 0 || index >= m_phases.size()) return;
    m_updatingUi = true;
    m_selectedPhaseIdx = index;
    const auto& p = m_phases[index];

    // Sync stepper button selection state
    for (int i = 0; i < m_stepperButtons.size(); ++i) {
        if (m_stepperButtons[i]) {
            m_stepperButtons[i]->setChecked(i == index);
        }
    }

    const QString gatePart = p.gateReview.gateCode.isEmpty()
        ? QString()
        : tr(" (Gate: %1 — %2)").arg(p.gateReview.gateCode, p.gateReview.title);
    m_phaseTitleLabel->setText(QStringLiteral("%1 — %2%3").arg(p.code, p.name, gatePart));
    m_phaseObjectiveLabel->setText(p.objective.trimmed().isEmpty()
        ? QString()
        : tr("Objective: %1").arg(p.objective));
    m_phaseObjectiveLabel->setVisible(!p.objective.trimmed().isEmpty());
    m_phaseGuidanceLabel->setText(p.guidanceNotes.trimmed().isEmpty()
        ? QString()
        : tr("Best Practices: %1").arg(p.guidanceNotes));
    m_phaseGuidanceLabel->setVisible(!p.guidanceNotes.trimmed().isEmpty());

    if (!p.recommendedActions.isEmpty()) {
        QStringList bullets;
        for (const QString& act : p.recommendedActions) {
            if (!act.trimmed().isEmpty()) {
                bullets << QStringLiteral("• %1").arg(act.trimmed());
            }
        }
        m_phaseActionsLabel->setText(tr("Recommended Actions:  %1").arg(bullets.join(QStringLiteral("   "))));
        m_phaseActionsLabel->setVisible(!bullets.isEmpty());
    } else {
        m_phaseActionsLabel->setVisible(false);
    }

    // Live Readiness evaluation
    const auto results = LifecycleService::evaluateReadiness(p, m_ws->index(), m_projectPath);
    int metCount = 0;
    for (const auto& r : results) {
        if (r.met) ++metCount;
    }
    if (results.isEmpty()) {
        m_readinessBar->setMaximum(1);
        m_readinessBar->setValue(1);
        m_readinessBar->setFormat(tr("No automated rules configured for this phase"));
    } else {
        m_readinessBar->setMaximum(results.size());
        m_readinessBar->setValue(metCount);
        m_readinessBar->setFormat(tr("%v / %m criteria met (%p%)"));
    }

    const QColor linkColor = palette().color(QPalette::Link);
    QFont linkFont = m_readinessTable->font();
    linkFont.setUnderline(true);

    m_readinessTable->setRowCount(results.size());
    for (int i = 0; i < results.size(); ++i) {
        const auto& r = results[i];
        auto* critItem = new QTableWidgetItem(r.label.isEmpty() ? r.metric : r.label);
        critItem->setData(Qt::UserRole, r.metric);
        critItem->setToolTip(tr("%1\nMetric: %2").arg(r.detail, r.metric));

        auto* detailItem = new QTableWidgetItem(r.detail);
        detailItem->setToolTip(r.detail);

        auto* stateItem = new QTableWidgetItem(r.met ? tr("Met") : tr("Pending"));
        stateItem->setToolTip(r.detail);

        const QString modLabel = readinessMetricModuleLabel(r.metric);
        auto* modItem = new QTableWidgetItem(modLabel);
        modItem->setForeground(linkColor);
        modItem->setFont(linkFont);
        modItem->setToolTip(tr("Click to open %1").arg(modLabel));

        m_readinessTable->setItem(i, 0, critItem);
        m_readinessTable->setItem(i, 1, detailItem);
        m_readinessTable->setItem(i, 2, stateItem);
        m_readinessTable->setItem(i, 3, modItem);
    }

    // Update stepper button tooltip for selected phase with fresh readiness
    if (index < m_stepperButtons.size() && m_stepperButtons[index]) {
        const bool isCurrent = (p.id == m_lcConfig.currentPhaseId);
        m_stepperButtons[index]->setToolTip(buildPhaseStepperTooltip(p, isCurrent, results));
    }

    // Manual Entry / Exit Checklist table
    m_checklistTable->setRowCount(p.checklist.size());
    for (int i = 0; i < p.checklist.size(); ++i) {
        const auto& item = p.checklist[i];
        auto* textItem = new QTableWidgetItem(item.text);
        textItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        textItem->setCheckState(item.checked ? Qt::Checked : Qt::Unchecked);
        textItem->setData(Qt::UserRole, item.id);
        if (!item.notes.trimmed().isEmpty()) {
            textItem->setToolTip(tr("Notes: %1").arg(item.notes.trimmed()));
        }

        const bool isEntry = (item.category.compare(QLatin1String("entry"), Qt::CaseInsensitive) == 0);
        auto* typeItem = new QTableWidgetItem(isEntry ? tr("Entry") : tr("Exit"));

        QString ownerEv;
        const QString owner = item.owner.trimmed();
        const QString ev = item.evidenceArtifactId.trimmed();
        if (!owner.isEmpty() && !ev.isEmpty()) {
            ownerEv = QStringLiteral("%1 · %2").arg(owner, ev);
        } else if (!ev.isEmpty()) {
            ownerEv = ev;
        } else if (!owner.isEmpty()) {
            ownerEv = owner;
        } else {
            ownerEv = QStringLiteral("—");
        }
        auto* ownerEvItem = new QTableWidgetItem(ownerEv);
        if (!ev.isEmpty()) {
            ownerEvItem->setForeground(linkColor);
            ownerEvItem->setFont(linkFont);
            ownerEvItem->setToolTip(tr("Linked evidence: %1 (double-click to open)").arg(ev));
        }

        m_checklistTable->setItem(i, 0, textItem);
        m_checklistTable->setItem(i, 1, typeItem);
        m_checklistTable->setItem(i, 2, ownerEvItem);
    }

    // Gate review form
    int gateIdx = m_gateStatusCombo->findText(p.gateReview.status);
    if (gateIdx < 0) gateIdx = 0;
    m_gateStatusCombo->setCurrentIndex(gateIdx);
    m_gateDateEdit->setText(p.gateReview.reviewDate);
    m_gateReviewersEdit->setText(p.gateReview.reviewers.join(QStringLiteral(", ")));
    m_gateWikiEdit->setText(p.gateReview.minutesWikiRef);
    m_btnOpenMinutes->setEnabled(!p.gateReview.minutesWikiRef.trimmed().isEmpty());
    m_gateWaiverEdit->setPlainText(p.gateReview.waiverNotes);

    m_updatingUi = false;
    updateChecklistActionButtons();
    emit phaseSelectionChanged(p.id);
}

void LifecycleView::saveCurrentPhase() {
    if (!m_ws || !m_ws->isOpen() || m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
    auto& p = m_phases[m_selectedPhaseIdx];
    for (int i = 0; i < m_checklistTable->rowCount() && i < p.checklist.size(); ++i) {
        if (auto* it = m_checklistTable->item(i, 0)) {
            p.checklist[i].checked = (it->checkState() == Qt::Checked);
        }
    }
    p.gateReview.status = m_gateStatusCombo->currentText();
    p.gateReview.reviewDate = m_gateDateEdit->text().trimmed();
    p.gateReview.reviewers = m_gateReviewersEdit->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (QString& s : p.gateReview.reviewers) s = s.trimmed();
    p.gateReview.minutesWikiRef = m_gateWikiEdit->text().trimmed();
    p.gateReview.waiverNotes = m_gateWaiverEdit->toPlainText();
    m_ws->saveLifecyclePhase(m_projectPath, p);

    if (m_selectedPhaseIdx < m_stepperButtons.size() && m_stepperButtons[m_selectedPhaseIdx]) {
        const auto readiness = LifecycleService::evaluateReadiness(p, m_ws->index(), m_projectPath);
        const bool isCurrent = (p.id == m_lcConfig.currentPhaseId);
        m_stepperButtons[m_selectedPhaseIdx]->setToolTip(buildPhaseStepperTooltip(p, isCurrent, readiness));
    }
}

void LifecycleView::applySelectedTemplate() {
    if (!m_ws || !m_ws->isOpen() || !m_templateCombo) return;
    const QString tpl = m_templateCombo->currentData().toString();
    if (tpl.isEmpty()) return;

    const auto ans = QMessageBox::question(
        this,
        tr("Apply Lifecycle Methodology"),
        tr("Apply the \"%1\" template to this project?\n\n"
           "This replaces the current phase definitions, checklists, and gate review fields for this project.")
            .arg(m_templateCombo->currentText()),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ans != QMessageBox::Yes) return;

    const QList<LifecyclePhase> newPhases = LifecycleService::createTemplatePhases(tpl);
    removeStalePhaseFiles(newPhases);

    m_lcConfig.templateName = tpl;
    m_lcConfig.currentPhaseId = newPhases.isEmpty() ? QString() : newPhases.first().id;
    m_ws->saveLifecycleConfig(m_projectPath, m_lcConfig);
    for (const auto& ph : newPhases) {
        m_ws->saveLifecyclePhase(m_projectPath, ph);
    }

    m_selectedPhaseIdx = 0;
    refreshPhases();
    emit lifecycleToggled();
}

void LifecycleView::openManagePhasesDialog() {
    if (!m_ws || !m_ws->isOpen()) return;

    QList<LifecyclePhase> working = m_phases;
    if (working.isEmpty()) {
        working = LifecycleService::createTemplatePhases(QStringLiteral("custom"));
    }

    QStringList initialIds;
    for (const auto& p : m_phases) initialIds.append(p.id);

    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("ManagePhasesDialog"));
    dlg.setWindowTitle(tr("Manage Lifecycle Phases & Readiness Rules"));
    dlg.resize(820, 540);

    auto* rootLay = new QVBoxLayout(&dlg);
    auto* split = new QSplitter(Qt::Horizontal, &dlg);

    // Left pane: Phase list & reorder/add/remove buttons
    auto* leftPane = new QWidget(split);
    auto* leftLay = new QVBoxLayout(leftPane);
    leftLay->setContentsMargins(0, 0, 4, 0);
    leftLay->addWidget(new QLabel(tr("Methodology Phases (in order):"), leftPane));

    auto* phaseList = new QListWidget(leftPane);
    phaseList->setObjectName(QStringLiteral("ManagePhasesList"));
    leftLay->addWidget(phaseList, 1);

    auto* leftBtns = new QHBoxLayout();
    leftBtns->setSpacing(4);
    auto* btnAddPhase = new QPushButton(IconProvider::add(), tr("Add"), leftPane);
    auto* btnRemPhase = new QPushButton(IconProvider::del(), tr("Remove"), leftPane);
    auto* btnUpPhase = new QPushButton(tr("Up"), leftPane);
    auto* btnDownPhase = new QPushButton(tr("Down"), leftPane);
    leftBtns->addWidget(btnAddPhase);
    leftBtns->addWidget(btnRemPhase);
    leftBtns->addWidget(btnUpPhase);
    leftBtns->addWidget(btnDownPhase);
    leftLay->addLayout(leftBtns);

    // Right pane: Phase properties + Readiness rules table
    auto* rightPane = new QWidget(split);
    auto* rightLay = new QVBoxLayout(rightPane);
    rightLay->setContentsMargins(4, 0, 0, 0);
    rightLay->setSpacing(6);

    auto* form = new QFormLayout();
    auto* codeEdit = new QLineEdit(rightPane);
    auto* nameEdit = new QLineEdit(rightPane);
    auto* objEdit = new QLineEdit(rightPane);
    auto* guidanceEdit = new QPlainTextEdit(rightPane);
    guidanceEdit->setMaximumHeight(68);
    auto* gateCodeEdit = new QLineEdit(rightPane);
    auto* gateTitleEdit = new QLineEdit(rightPane);

    form->addRow(tr("Code:"), codeEdit);
    form->addRow(tr("Name:"), nameEdit);
    form->addRow(tr("Objective:"), objEdit);
    form->addRow(tr("Guidance Notes:"), guidanceEdit);
    form->addRow(tr("Gate Code:"), gateCodeEdit);
    form->addRow(tr("Gate Title:"), gateTitleEdit);
    rightLay->addLayout(form);

    auto* rulesBox = new QGroupBox(tr("Automated Readiness Rules"), rightPane);
    auto* rulesLay = new QVBoxLayout(rulesBox);
    auto* rulesTable = new QTableWidget(0, 3, rulesBox);
    rulesTable->setObjectName(QStringLiteral("ManagePhaseRulesTable"));
    rulesTable->setHorizontalHeaderLabels({tr("Metric"), tr("Criterion Label"), tr("Threshold")});
    styleCompactTable(rulesTable);
    configureInteractiveHeader(rulesTable->horizontalHeader(), 40);
    rulesTable->setColumnWidth(0, 195);
    rulesTable->setColumnWidth(1, 225);
    rulesTable->setColumnWidth(2, 85);
    rulesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    rulesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    rulesLay->addWidget(rulesTable, 1);

    auto* ruleBtns = new QHBoxLayout();
    auto* btnAddRule = new QPushButton(IconProvider::add(), tr("Add Rule"), rulesBox);
    auto* btnRemRule = new QPushButton(IconProvider::del(), tr("Remove Rule"), rulesBox);
    ruleBtns->addWidget(btnAddRule);
    ruleBtns->addWidget(btnRemRule);
    ruleBtns->addStretch(1);
    rulesLay->addLayout(ruleBtns);
    rightLay->addWidget(rulesBox, 1);

    split->addWidget(leftPane);
    split->addWidget(rightPane);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 2);
    rootLay->addWidget(split, 1);

    auto* dlgButtons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    rootLay->addWidget(dlgButtons);

    const auto metricSpecs = readinessMetricSpecs();
    int currentIdx = -1;
    bool syncing = false;

    auto formatPhaseRow = [](const LifecyclePhase& p) {
        const QString g = p.gateReview.gateCode.trimmed();
        return g.isEmpty()
            ? QStringLiteral("%1 — %2").arg(p.code, p.name)
            : QStringLiteral("%1 — %2 (%3)").arg(p.code, p.name, g);
    };

    auto appendRuleRow = [&](const ReadinessRule& rule) {
        const int row = rulesTable->rowCount();
        rulesTable->insertRow(row);

        auto* metricCombo = new QComboBox(rulesTable);
        int selectedSpecIdx = -1;
        for (int i = 0; i < metricSpecs.size(); ++i) {
            metricCombo->addItem(metricSpecs[i].displayName, metricSpecs[i].key);
            if (metricSpecs[i].key == rule.metric) selectedSpecIdx = i;
        }
        if (selectedSpecIdx < 0 && !rule.metric.isEmpty()) {
            metricCombo->addItem(rule.metric, rule.metric);
            selectedSpecIdx = metricCombo->count() - 1;
        }
        metricCombo->setCurrentIndex(std::max(0, selectedSpecIdx));

        auto* labelItem = new QTableWidgetItem(rule.label);
        auto* threshSpin = new QSpinBox(rulesTable);
        threshSpin->setRange(0, 10000);
        threshSpin->setValue(rule.threshold);

        rulesTable->setCellWidget(row, 0, metricCombo);
        rulesTable->setItem(row, 1, labelItem);
        rulesTable->setCellWidget(row, 2, threshSpin);

        connect(metricCombo, &QComboBox::currentIndexChanged, rulesTable,
                [rulesTable, metricCombo, threshSpin, metricSpecs](int idx) {
                    if (idx < 0 || idx >= metricSpecs.size()) return;
                    // Locate row hosting this combo
                    int targetRow = -1;
                    for (int r = 0; r < rulesTable->rowCount(); ++r) {
                        if (rulesTable->cellWidget(r, 0) == metricCombo) {
                            targetRow = r;
                            break;
                        }
                    }
                    if (targetRow < 0) return;
                    auto* it = rulesTable->item(targetRow, 1);
                    if (!it) return;
                    const QString curText = it->text().trimmed();
                    bool isDefault = curText.isEmpty();
                    for (const auto& sp : metricSpecs) {
                        if (curText == sp.defaultLabel) {
                            isDefault = true;
                            break;
                        }
                    }
                    if (isDefault) {
                        it->setText(metricSpecs[idx].defaultLabel);
                        threshSpin->setValue(metricSpecs[idx].defaultThreshold);
                    }
                });
    };

    auto flushRightToWorking = [&]() {
        if (syncing || currentIdx < 0 || currentIdx >= working.size()) return;
        auto& ph = working[currentIdx];
        ph.code = codeEdit->text().trimmed();
        ph.name = nameEdit->text().trimmed();
        ph.objective = objEdit->text().trimmed();
        ph.guidanceNotes = guidanceEdit->toPlainText().trimmed();
        ph.gateReview.gateCode = gateCodeEdit->text().trimmed();
        ph.gateReview.title = gateTitleEdit->text().trimmed();

        QList<ReadinessRule> rules;
        for (int r = 0; r < rulesTable->rowCount(); ++r) {
            auto* combo = qobject_cast<QComboBox*>(rulesTable->cellWidget(r, 0));
            auto* spin = qobject_cast<QSpinBox*>(rulesTable->cellWidget(r, 2));
            auto* lblIt = rulesTable->item(r, 1);
            ReadinessRule rr;
            rr.id = QStringLiteral("R-%1").arg(r + 1);
            rr.metric = combo ? combo->currentData().toString() : QString();
            rr.label = lblIt ? lblIt->text().trimmed() : QString();
            if (rr.label.isEmpty() && combo) rr.label = combo->currentText();
            rr.threshold = spin ? spin->value() : 0;
            if (!rr.metric.isEmpty()) rules.append(rr);
        }
        ph.readinessRules = rules;

        if (auto* li = phaseList->item(currentIdx)) {
            li->setText(formatPhaseRow(ph));
        }
    };

    auto loadPhaseIntoRight = [&](int idx) {
        syncing = true;
        currentIdx = idx;
        const bool valid = (idx >= 0 && idx < working.size());
        rightPane->setEnabled(valid);
        btnRemPhase->setEnabled(valid && working.size() > 1);
        btnUpPhase->setEnabled(valid && idx > 0);
        btnDownPhase->setEnabled(valid && idx + 1 < working.size());
        if (valid) {
            const auto& ph = working[idx];
            codeEdit->setText(ph.code);
            nameEdit->setText(ph.name);
            objEdit->setText(ph.objective);
            guidanceEdit->setPlainText(ph.guidanceNotes);
            gateCodeEdit->setText(ph.gateReview.gateCode);
            gateTitleEdit->setText(ph.gateReview.title);

            rulesTable->setRowCount(0);
            for (const auto& rr : ph.readinessRules) {
                appendRuleRow(rr);
            }
        }
        syncing = false;
    };

    auto rebuildList = [&](int selectRow) {
        phaseList->blockSignals(true);
        phaseList->clear();
        for (const auto& ph : working) {
            phaseList->addItem(formatPhaseRow(ph));
        }
        phaseList->blockSignals(false);
        const int clamped = std::clamp(selectRow, 0, static_cast<int>(working.size()) - 1);
        phaseList->setCurrentRow(clamped);
        loadPhaseIntoRight(clamped);
    };

    auto updateCurrentListLabel = [&]() {
        if (syncing || currentIdx < 0 || currentIdx >= working.size()) return;
        working[currentIdx].code = codeEdit->text().trimmed();
        working[currentIdx].name = nameEdit->text().trimmed();
        working[currentIdx].gateReview.gateCode = gateCodeEdit->text().trimmed();
        if (auto* li = phaseList->item(currentIdx)) {
            li->setText(formatPhaseRow(working[currentIdx]));
        }
    };

    connect(codeEdit, &QLineEdit::textChanged, &dlg, updateCurrentListLabel);
    connect(nameEdit, &QLineEdit::textChanged, &dlg, updateCurrentListLabel);
    connect(gateCodeEdit, &QLineEdit::textChanged, &dlg, updateCurrentListLabel);

    connect(phaseList, &QListWidget::currentRowChanged, &dlg, [&](int newRow) {
        flushRightToWorking();
        loadPhaseIntoRight(newRow);
    });

    connect(btnAddPhase, &QPushButton::clicked, &dlg, [&]() {
        flushRightToWorking();
        QSet<QString> existingIds;
        for (const auto& ph : working) existingIds.insert(ph.id);
        int seq = working.size() + 1;
        QString newId = QStringLiteral("phase-custom-%1").arg(seq);
        while (existingIds.contains(newId)) {
            ++seq;
            newId = QStringLiteral("phase-custom-%1").arg(seq);
        }
        LifecyclePhase np;
        np.id = newId;
        np.code = tr("Stage %1").arg(working.size() + 1);
        np.name = tr("New Phase");
        np.order = working.size();
        np.gateReview.gateCode = tr("G%1").arg(working.size() + 1);
        np.gateReview.title = tr("Phase Gate Review");
        working.append(np);
        rebuildList(working.size() - 1);
    });

    connect(btnRemPhase, &QPushButton::clicked, &dlg, [&]() {
        if (working.size() <= 1 || currentIdx < 0 || currentIdx >= working.size()) return;
        const int removeIdx = currentIdx;
        currentIdx = -1;
        working.removeAt(removeIdx);
        rebuildList(std::min(removeIdx, static_cast<int>(working.size()) - 1));
    });

    connect(btnUpPhase, &QPushButton::clicked, &dlg, [&]() {
        if (currentIdx <= 0 || currentIdx >= working.size()) return;
        flushRightToWorking();
        const int target = currentIdx - 1;
        working.swapItemsAt(currentIdx, target);
        currentIdx = -1;
        rebuildList(target);
    });

    connect(btnDownPhase, &QPushButton::clicked, &dlg, [&]() {
        if (currentIdx < 0 || currentIdx + 1 >= working.size()) return;
        flushRightToWorking();
        const int target = currentIdx + 1;
        working.swapItemsAt(currentIdx, target);
        currentIdx = -1;
        rebuildList(target);
    });

    connect(btnAddRule, &QPushButton::clicked, &dlg, [&]() {
        ReadinessRule rr;
        rr.id = QStringLiteral("R-%1").arg(rulesTable->rowCount() + 1);
        rr.metric = metricSpecs.first().key;
        rr.label = metricSpecs.first().defaultLabel;
        rr.threshold = metricSpecs.first().defaultThreshold;
        appendRuleRow(rr);
    });

    connect(btnRemRule, &QPushButton::clicked, &dlg, [&]() {
        const int r = rulesTable->currentRow();
        if (r >= 0) rulesTable->removeRow(r);
    });

    connect(dlgButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(dlgButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    rebuildList(std::clamp(m_selectedPhaseIdx, 0, static_cast<int>(working.size()) - 1));

    if (dlg.exec() != QDialog::Accepted) return;

    flushRightToWorking();

    // Normalize orders and IDs
    QStringList nextIds;
    for (int i = 0; i < working.size(); ++i) {
        working[i].order = i;
        if (working[i].code.isEmpty()) working[i].code = tr("Stage %1").arg(i + 1);
        if (working[i].name.isEmpty()) working[i].name = tr("Phase %1").arg(i + 1);
        if (!RepositoryManager::isSafeArtifactId(working[i].id)) {
            working[i].id = QStringLiteral("phase-custom-%1").arg(i + 1);
        }
        nextIds.append(working[i].id);
    }

    removeStalePhaseFiles(working);

    if (nextIds != initialIds) {
        m_lcConfig.templateName = QStringLiteral("custom");
    }
    bool currentStillPresent = false;
    for (const auto& ph : working) {
        if (ph.id == m_lcConfig.currentPhaseId) {
            currentStillPresent = true;
            break;
        }
    }
    if (!currentStillPresent && !working.isEmpty()) {
        m_lcConfig.currentPhaseId = working.first().id;
    }

    for (const auto& ph : working) {
        m_ws->saveLifecyclePhase(m_projectPath, ph);
    }
    m_ws->saveLifecycleConfig(m_projectPath, m_lcConfig);

    m_selectedPhaseIdx = std::clamp(m_selectedPhaseIdx, 0, static_cast<int>(working.size()) - 1);
    refreshPhases();
    emit lifecycleToggled();
}

void LifecycleView::openChecklistItemDialog(int editRow) {
    if (!m_ws || !m_ws->isOpen() || m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
    auto& ph = m_phases[m_selectedPhaseIdx];
    const bool isEdit = (editRow >= 0 && editRow < ph.checklist.size());
    PhaseChecklistItem item = isEdit ? ph.checklist[editRow] : PhaseChecklistItem{};

    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("ChecklistItemDialog"));
    dlg.setWindowTitle(isEdit ? tr("Edit Checklist Item & Evidence") : tr("New Checklist Item"));
    dlg.resize(480, 290);

    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout();

    auto* textEdit = new QLineEdit(item.text, &dlg);
    textEdit->setPlaceholderText(tr("Checklist criterion description..."));

    auto* catCombo = new QComboBox(&dlg);
    catCombo->addItem(tr("Entry Criterion"), QStringLiteral("entry"));
    catCombo->addItem(tr("Exit Criterion"), QStringLiteral("exit"));
    catCombo->setCurrentIndex(item.category.compare(QLatin1String("entry"), Qt::CaseInsensitive) == 0 ? 0 : 1);

    auto* ownerEdit = new QLineEdit(item.owner.isEmpty() && !isEdit ? AppSettings::userName() : item.owner, &dlg);
    ownerEdit->setPlaceholderText(tr("Responsible engineer"));

    auto* evidenceCombo = new QComboBox(&dlg);
    evidenceCombo->setEditable(true);
    evidenceCombo->addItem(tr("(None)"), QString());
    for (const auto& a : m_ws->index().allArtifacts()) {
        if (a.type == ArtifactType::Baseline || a.type == ArtifactType::Milestone) continue;
        evidenceCombo->addItem(QStringLiteral("%1 — %2").arg(a.id, a.title), a.id);
    }
    if (!item.evidenceArtifactId.trimmed().isEmpty()) {
        const int idx = evidenceCombo->findData(item.evidenceArtifactId.trimmed());
        if (idx >= 0) {
            evidenceCombo->setCurrentIndex(idx);
        } else {
            evidenceCombo->setCurrentText(item.evidenceArtifactId.trimmed());
        }
    }

    auto* notesEdit = new QTextEdit(&dlg);
    notesEdit->setMaximumHeight(75);
    notesEdit->setPlainText(item.notes);
    notesEdit->setPlaceholderText(tr("Verification notes or review remarks..."));

    form->addRow(tr("Description *:"), textEdit);
    form->addRow(tr("Category:"), catCombo);
    form->addRow(tr("Owner:"), ownerEdit);
    form->addRow(tr("Evidence Artifact:"), evidenceCombo);
    form->addRow(tr("Notes:"), notesEdit);
    lay->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    lay->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (textEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Missing Description"), tr("Please enter a checklist criterion description."));
            return;
        }
        dlg.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;

    item.text = textEdit->text().trimmed();
    item.category = catCombo->currentData().toString();
    item.owner = ownerEdit->text().trimmed();
    item.notes = notesEdit->toPlainText().trimmed();

    QString evId = evidenceCombo->currentData().toString().trimmed();
    if (evId.isEmpty()) {
        const QString rawEv = evidenceCombo->currentText().trimmed();
        if (rawEv != tr("(None)") && !rawEv.isEmpty()) {
            evId = rawEv.section(QStringLiteral(" — "), 0, 0).trimmed();
        }
    }
    item.evidenceArtifactId = evId;

    if (isEdit) {
        ph.checklist[editRow] = item;
    } else {
        item.id = QStringLiteral("CHK-%1").arg(ph.checklist.size() + 1);
        ph.checklist.append(item);
    }

    saveCurrentPhase();
    displayPhase(m_selectedPhaseIdx);
}

void LifecycleView::removeSelectedChecklistItem() {
    if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
    const int row = m_checklistTable->currentRow();
    auto& ph = m_phases[m_selectedPhaseIdx];
    if (row < 0 || row >= ph.checklist.size()) return;
    ph.checklist.removeAt(row);
    saveCurrentPhase();
    displayPhase(m_selectedPhaseIdx);
}

void LifecycleView::openSelectedEvidence() {
    if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
    const int row = m_checklistTable->currentRow();
    const auto& ph = m_phases[m_selectedPhaseIdx];
    if (row < 0 || row >= ph.checklist.size()) return;
    const QString evId = ph.checklist[row].evidenceArtifactId.trimmed();
    if (!evId.isEmpty()) {
        emit requestOpenArtifactEditor(evId);
    }
}

void LifecycleView::updateChecklistActionButtons() {
    const int row = m_checklistTable ? m_checklistTable->currentRow() : -1;
    bool validRow = false;
    bool hasEvidence = false;
    if (m_selectedPhaseIdx >= 0 && m_selectedPhaseIdx < m_phases.size()) {
        const auto& ph = m_phases[m_selectedPhaseIdx];
        if (row >= 0 && row < ph.checklist.size()) {
            validRow = true;
            hasEvidence = !ph.checklist[row].evidenceArtifactId.trimmed().isEmpty();
        }
    }
    if (m_btnEditChk) m_btnEditChk->setEnabled(validRow);
    if (m_btnRemoveChk) m_btnRemoveChk->setEnabled(validRow);
    if (m_btnOpenEvidence) m_btnOpenEvidence->setEnabled(hasEvidence);
}

void LifecycleView::generateGateMinutesInWiki() {
    if (!m_ws || !m_ws->isOpen() || m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;

    // Sync any unsaved gate review fields before generating minutes
    saveCurrentPhase();
    auto& ph = m_phases[m_selectedPhaseIdx];

    const auto readiness = LifecycleService::evaluateReadiness(ph, m_ws->index(), m_projectPath);
    const QString md = LifecycleService::generateGateMinutesMarkdown(ph, readiness, m_ws->index(), m_projectPath);

    QString targetRel = m_gateWikiEdit->text().trimmed();
    if (targetRel.isEmpty()) {
        const QString slugSource = !ph.gateReview.gateCode.trimmed().isEmpty()
            ? ph.gateReview.gateCode
            : (!ph.code.trimmed().isEmpty() ? ph.code : ph.id);
        targetRel = QStringLiteral("gates/%1-minutes.md").arg(slugifyToken(slugSource, QStringLiteral("gate")));
    } else if (!targetRel.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        targetRel += QStringLiteral(".md");
    }

    WikiPage wp;
    wp.relativePath = targetRel;
    wp.content = md;
    wp.title = WikiPage::extractTitle(md, QFileInfo(targetRel).completeBaseName());

    if (!m_ws->saveWikiPage(m_projectPath, wp)) {
        QMessageBox::warning(this, tr("Gate Minutes Error"),
                             tr("Could not save gate minutes to Wiki page \"%1\".").arg(targetRel));
        return;
    }

    ph.gateReview.minutesWikiRef = wp.relativePath;
    m_gateWikiEdit->setText(wp.relativePath);
    m_ws->saveLifecyclePhase(m_projectPath, ph);
    displayPhase(m_selectedPhaseIdx);

    emit requestOpenWikiPage(m_projectPath, wp.relativePath);
}

void LifecycleView::setSelectedPhaseActive() {
    if (!m_ws || !m_ws->isOpen() || m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
    saveCurrentPhase();

    const auto& target = m_phases[m_selectedPhaseIdx];

    // Strict Gate enforcement when advancing forward
    if (m_lcConfig.enforcementMode == QLatin1String("strict_gate")) {
        const LifecyclePhase* currentPhase = nullptr;
        for (const auto& ph : m_phases) {
            if (ph.id == m_lcConfig.currentPhaseId) {
                currentPhase = &ph;
                break;
            }
        }

        if (currentPhase && target.order > currentPhase->order) {
            const bool gateCleared =
                (currentPhase->gateReview.status == QLatin1String("Completed") ||
                 currentPhase->gateReview.status == QLatin1String("PassedWithWaivers"));
            const auto curReadiness = LifecycleService::evaluateReadiness(*currentPhase, m_ws->index(), m_projectPath);

            QStringList unmetLines;
            for (const auto& r : curReadiness) {
                if (!r.met) {
                    unmetLines << QStringLiteral("• %1 — %2").arg(r.label.isEmpty() ? r.metric : r.label, r.detail);
                }
            }

            if (!unmetLines.isEmpty() && !gateCleared) {
                QMessageBox::warning(
                    this,
                    tr("Strict Gate Enforcement"),
                    tr("Cannot advance from %1 (%2) to %3 (%4) while Strict Gate mode is active.\n\n"
                       "Current gate status: %5\n"
                       "Unmet readiness criteria:\n%6\n\n"
                       "Satisfy the remaining readiness criteria, mark the current gate as Completed or PassedWithWaivers, "
                       "or switch Mode to Advisory.")
                        .arg(currentPhase->code,
                             currentPhase->name,
                             target.code,
                             target.name,
                             currentPhase->gateReview.status,
                             unmetLines.join(QLatin1Char('\n'))));
                return;
            }
        }
    }

    m_lcConfig.currentPhaseId = target.id;
    m_ws->saveLifecycleConfig(m_projectPath, m_lcConfig);
    refreshPhases();
    emit lifecycleToggled();
}

// ---------------------------------------------------------------------------
// Page 1: Baselines v2 Logic
// ---------------------------------------------------------------------------
const Baseline* LifecycleView::selectedBaseline() const {
    if (!m_blTable) return nullptr;
    const int row = m_blTable->currentRow();
    if (row < 0) return nullptr;
    auto* idItem = m_blTable->item(row, 0);
    if (!idItem) return nullptr;
    const QString blId = idItem->data(Qt::UserRole).toString();
    for (const auto& bl : m_baselines) {
        if (bl.id == blId) return &bl;
    }
    return nullptr;
}

void LifecycleView::refreshBaselines() {
    if (!m_ws || !m_ws->isOpen() || !m_blTable) return;

    const QString prevSelectedId = selectedBaseline() ? selectedBaseline()->id : m_activeSnapshotBaselineId;
    const QString prevBaseId = m_blBaseCombo ? m_blBaseCombo->currentData().toString() : QString();
    const QString prevTargetId = m_blTargetCombo ? m_blTargetCombo->currentData().toString() : QString();

    m_updatingUi = true;
    m_baselines.clear();

    if (m_includeSubprojects) {
        const QStringList paths = m_ws->collectProjectAndSubprojectPaths(m_projectPath, true);
        for (const QString& p : paths) {
            auto loaded = m_ws->repo().loadBaselines(p);
            for (auto& bl : loaded) {
                bl.projectPath = p;
                m_baselines.append(bl);
            }
        }
    } else {
        auto loaded = m_ws->repo().loadBaselines(m_projectPath);
        for (auto& bl : loaded) {
            bl.projectPath = m_projectPath;
            m_baselines.append(bl);
        }
    }

    // Sort newest-first by createdAt
    std::sort(m_baselines.begin(), m_baselines.end(), [](const Baseline& a, const Baseline& b) {
        if (a.createdAt != b.createdAt) return a.createdAt > b.createdAt;
        return a.id > b.id;
    });

    // Build friendly Phase & Milestone display maps
    QMap<QString, QString> phaseLabels;
    for (const auto& p : m_phases) {
        phaseLabels.insert(p.id, p.code.isEmpty() ? p.name : p.code);
    }
    QMap<QString, QString> milestoneLabels;
    for (const auto& ms : m_ws->collectMilestones(m_projectPath, true)) {
        milestoneLabels.insert(ms.id, ms.title.isEmpty() ? ms.id : QStringLiteral("%1 (%2)").arg(ms.id, ms.title));
    }

    m_blTable->setSortingEnabled(false);
    m_blTable->setRowCount(m_baselines.size());

    m_blBaseCombo->clear();
    m_blTargetCombo->clear();
    m_blTargetCombo->addItem(tr("Current Live Workspace"), QStringLiteral("__CURRENT__"));

    const bool showTitleIcons = AppSettings::showTitleIcons();
    int rowToSelect = -1;
    for (int i = 0; i < m_baselines.size(); ++i) {
        const auto& bl = m_baselines[i];
        if (bl.id == prevSelectedId) rowToSelect = i;

        auto* idIt = new SortableTableWidgetItem(bl.id);
        idIt->setData(Qt::UserRole, bl.id);
        if (!bl.description.trimmed().isEmpty()) {
            idIt->setToolTip(bl.description.trimmed());
        }

        auto* nameIt = new SortableTableWidgetItem(bl.name);
        if (showTitleIcons) {
            nameIt->setIcon(IconProvider::artifactType(ArtifactType::Baseline));
        }
        if (!bl.description.trimmed().isEmpty()) {
            nameIt->setToolTip(bl.description.trimmed());
        }

        const QString phaseText = bl.phaseId.isEmpty()
            ? QStringLiteral("—")
            : phaseLabels.value(bl.phaseId, bl.phaseId);
        auto* phaseIt = new SortableTableWidgetItem(phaseText);

        const QString msText = bl.milestoneId.isEmpty()
            ? QStringLiteral("—")
            : milestoneLabels.value(bl.milestoneId, bl.milestoneId);
        auto* msIt = new SortableTableWidgetItem(msText);

        auto* authorIt = new SortableTableWidgetItem(bl.createdBy.isEmpty() ? QStringLiteral("—") : bl.createdBy);

        auto* dateIt = new SortableTableWidgetItem(bl.createdAt.left(10));
        dateIt->setData(kSortKeyRole, bl.createdAt);
        dateIt->setToolTip(bl.createdAt);

        auto* countIt = new SortableTableWidgetItem(QString::number(bl.entries.size()));
        countIt->setData(kSortKeyRole, static_cast<int>(bl.entries.size()));
        countIt->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        m_blTable->setItem(i, 0, idIt);
        m_blTable->setItem(i, 1, nameIt);
        m_blTable->setItem(i, 2, phaseIt);
        m_blTable->setItem(i, 3, msIt);
        m_blTable->setItem(i, 4, authorIt);
        m_blTable->setItem(i, 5, dateIt);
        m_blTable->setItem(i, 6, countIt);

        const QString label = QStringLiteral("%1 — %2").arg(bl.id, bl.name);
        m_blBaseCombo->addItem(label, bl.id);
        m_blTargetCombo->addItem(label, bl.id);
    }
    m_blTable->setSortingEnabled(true);

    // Restore compare combo selections
    if (!prevBaseId.isEmpty()) {
        const int idx = m_blBaseCombo->findData(prevBaseId);
        if (idx >= 0) m_blBaseCombo->setCurrentIndex(idx);
    }
    if (!prevTargetId.isEmpty()) {
        const int idx = m_blTargetCombo->findData(prevTargetId);
        if (idx >= 0) m_blTargetCombo->setCurrentIndex(idx);
    }

    if (rowToSelect < 0 && !m_baselines.isEmpty()) rowToSelect = 0;
    if (rowToSelect >= 0) {
        m_blTable->selectRow(rowToSelect);
    } else {
        m_blTable->clearSelection();
    }

    const Baseline* activeBl = selectedBaseline();
    m_btnDeleteBl->setEnabled(activeBl != nullptr);
    m_btnExportBl->setEnabled(activeBl != nullptr);
    m_btnDiff->setEnabled(!m_baselines.isEmpty());
    populateSnapshotBrowser(activeBl);

    m_updatingUi = false;
    emit baselineSelectionChanged(activeBl ? activeBl->id : QString());
}

void LifecycleView::openCreateBaselineDialog() {
    if (!m_ws || !m_ws->isOpen()) return;

    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("CreateBaselineDialog"));
    dlg.setWindowTitle(tr("Create Frozen Baseline Snapshot"));
    dlg.resize(520, 360);

    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout();

    auto* nameEdit = new QLineEdit(&dlg);
    nameEdit->setObjectName(QStringLiteral("CreateBaselineNameEdit"));
    nameEdit->setPlaceholderText(tr("e.g., BL-PDR-2026"));

    auto* descEdit = new QTextEdit(&dlg);
    descEdit->setMaximumHeight(80);
    descEdit->setPlaceholderText(tr("Release scope, gate review context, or configuration notes..."));

    auto* phaseCombo = new QComboBox(&dlg);
    phaseCombo->addItem(tr("(None)"), QString());
    int defaultPhaseIdx = 0;
    for (const auto& ph : m_phases) {
        phaseCombo->addItem(QStringLiteral("%1 — %2").arg(ph.code, ph.name), ph.id);
        if (ph.id == m_lcConfig.currentPhaseId) {
            defaultPhaseIdx = phaseCombo->count() - 1;
        }
    }
    phaseCombo->setCurrentIndex(defaultPhaseIdx);

    auto* msCombo = new QComboBox(&dlg);
    msCombo->addItem(tr("(None)"), QString());
    for (const auto& ms : m_ws->collectMilestones(m_projectPath, m_includeSubprojects)) {
        msCombo->addItem(QStringLiteral("%1 — %2").arg(ms.id, ms.title), ms.id);
    }

    auto* createdByEdit = new QLineEdit(AppSettings::userName(), &dlg);

    auto* includeSubsCheck = new QCheckBox(tr("Include subprojects in snapshot"), &dlg);
    includeSubsCheck->setObjectName(QStringLiteral("CreateBaselineIncludeSubsCheck"));
    includeSubsCheck->setChecked(m_includeSubprojects);

    auto* previewLabel = new QLabel(&dlg);
    previewLabel->setObjectName(QStringLiteral("CreateBaselinePreviewLabel"));
    previewLabel->setForegroundRole(QPalette::PlaceholderText);

    auto updatePreview = [&]() {
        const int n = countSnapshotArtifacts(m_ws->index(), m_projectPath, includeSubsCheck->isChecked());
        previewLabel->setText(tr("Live snapshot preview: %1 engineering artifact(s) will be frozen.").arg(n));
    };
    updatePreview();
    connect(includeSubsCheck, &QCheckBox::toggled, &dlg, updatePreview);

    form->addRow(tr("Name *:"), nameEdit);
    form->addRow(tr("Description:"), descEdit);
    form->addRow(tr("Lifecycle Phase:"), phaseCombo);
    form->addRow(tr("Target Milestone:"), msCombo);
    form->addRow(tr("Created By:"), createdByEdit);
    form->addRow(QString(), includeSubsCheck);
    form->addRow(QString(), previewLabel);
    lay->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
        okBtn->setText(tr("Freeze Baseline"));
    }
    lay->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (nameEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Missing Baseline Name"),
                                 tr("Please enter a name for the new baseline."));
            return;
        }
        dlg.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;

    const auto* node = m_ws->findProjectNode(m_projectPath);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
    const QString id = m_ws->nextArtifactId(m_projectPath, prefix, QStringLiteral("BL"), QStringLiteral("baselines"));

    Baseline bl = LifecycleService::createBaselineSnapshot(
        id,
        nameEdit->text().trimmed(),
        descEdit->toPlainText().trimmed(),
        createdByEdit->text().trimmed().isEmpty() ? AppSettings::userName() : createdByEdit->text().trimmed(),
        phaseCombo->currentData().toString(),
        msCombo->currentData().toString(),
        m_ws->index(),
        m_projectPath,
        includeSubsCheck->isChecked());
    bl.projectPath = m_projectPath;

    m_ws->saveBaseline(m_projectPath, bl);
    refreshBaselines();
    selectBaseline(bl.id);
}

void LifecycleView::deleteSelectedBaseline() {
    if (!m_ws || !m_ws->isOpen()) return;
    const Baseline* bl = selectedBaseline();
    if (!bl) return;

    const QString blId = bl->id;
    const QString blName = bl->name;
    const QString blProject = bl->projectPath;

    const auto ans = QMessageBox::question(
        this,
        tr("Delete Baseline"),
        tr("Delete baseline %1 (%2)?\n\nThis permanently removes the frozen snapshot file from disk.")
            .arg(blId, blName),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ans != QMessageBox::Yes) return;

    m_ws->deleteBaseline(blProject, blId);
    refreshBaselines();
}

void LifecycleView::exportSelectedBaseline() {
    if (!m_ws || !m_ws->isOpen()) return;
    const Baseline* blPtr = selectedBaseline();
    if (!blPtr) return;
    const Baseline bl = *blPtr;

    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("ExportBaselineDialog"));
    dlg.setWindowTitle(tr("Export Baseline Release Package"));
    dlg.resize(480, 210);

    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout();

    auto* blInfo = new QLabel(
        tr("%1 — %2 (%3 artifacts)").arg(bl.id, bl.name).arg(bl.entries.size()), &dlg);
    blInfo->setFont(AppSettings::makeBoldFont(blInfo->font()));

    auto* formatCombo = new QComboBox(&dlg);
    formatCombo->setObjectName(QStringLiteral("ExportBaselineFormatCombo"));
    formatCombo->addItem(tr("PDF Document (.pdf)"), QStringLiteral("pdf"));
    formatCombo->addItem(tr("HTML Report (.html)"), QStringLiteral("html"));
    formatCombo->addItem(tr("Markdown (.md)"), QStringLiteral("md"));

    auto* prevCombo = new QComboBox(&dlg);
    prevCombo->setObjectName(QStringLiteral("ExportBaselinePrevCombo"));
    prevCombo->addItem(tr("None (Snapshot Only)"), QString());
    for (const auto& other : m_baselines) {
        if (other.id == bl.id) continue;
        prevCombo->addItem(QStringLiteral("%1 — %2 (%3)").arg(other.id, other.name, other.createdAt.left(10)), other.id);
    }

    form->addRow(tr("Baseline:"), blInfo);
    form->addRow(tr("Format:"), formatCombo);
    form->addRow(tr("Include Diff vs. Previous:"), prevCombo);
    lay->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
        okBtn->setText(tr("Export..."));
    }
    lay->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;

    const QString fmt = formatCombo->currentData().toString();
    const QString prevId = prevCombo->currentData().toString();
    std::optional<Baseline> prevBaseline;
    if (!prevId.isEmpty()) {
        for (const auto& other : m_baselines) {
            if (other.id == prevId) {
                prevBaseline = other;
                break;
            }
        }
    }

    QString filter;
    QString ext;
    if (fmt == QLatin1String("pdf")) {
        filter = tr("PDF Documents (*.pdf)");
        ext = QStringLiteral("pdf");
    } else if (fmt == QLatin1String("html")) {
        filter = tr("HTML Reports (*.html *.htm)");
        ext = QStringLiteral("html");
    } else {
        filter = tr("Markdown Documents (*.md)");
        ext = QStringLiteral("md");
    }

    const QString suggestedName = QStringLiteral("%1_%2.%3")
        .arg(bl.id, slugifyToken(bl.name, QStringLiteral("release")), ext);
    const QString defaultPath = QDir(m_ws->workspaceRoot()).filePath(suggestedName);

    QString filePath = QFileDialog::getSaveFileName(
        this, tr("Save Baseline Release Package"), defaultPath, filter);
    if (filePath.isEmpty()) return;

    if (!filePath.endsWith(QLatin1Char('.') + ext, Qt::CaseInsensitive)) {
        filePath += QLatin1Char('.') + ext;
    }

    QString err;
    bool ok = false;
    if (fmt == QLatin1String("pdf")) {
        const QString html = ExportService::exportBaselinePackageHtml(*m_ws, bl, prevBaseline);
        ok = ExportService::exportHtmlToPdf(html, filePath, QStringLiteral("%1 — %2").arg(bl.id, bl.name), &err);
    } else if (fmt == QLatin1String("html")) {
        const QString html = ExportService::exportBaselinePackageHtml(*m_ws, bl, prevBaseline);
        ok = ExportService::writeTextFile(filePath, html, &err);
    } else {
        const QString md = ExportService::exportBaselinePackageMarkdown(*m_ws, bl, prevBaseline);
        ok = ExportService::writeTextFile(filePath, md, &err);
    }

    if (ok) {
        QMessageBox::information(this, tr("Baseline Package Exported"),
                                 tr("Saved release package to:\n%1").arg(filePath));
    } else {
        QMessageBox::warning(this, tr("Export Failed"),
                             err.isEmpty() ? tr("Failed to write release package.") : err);
    }
}

void LifecycleView::populateSnapshotBrowser(const Baseline* baseline) {
    if (!m_blSnapshotTable || !m_snapTypeCombo || !m_snapSummaryLabel) return;

    const QString prevType = m_snapTypeCombo->currentData().toString();
    m_snapTypeCombo->blockSignals(true);
    m_snapTypeCombo->clear();
    m_snapTypeCombo->addItem(tr("All Types"), QString());

    m_blSnapshotTable->setSortingEnabled(false);
    m_blSnapshotTable->setRowCount(0);

    if (!baseline) {
        m_activeSnapshotBaselineId.clear();
        m_snapTypeCombo->blockSignals(false);
        m_blSnapshotTable->setSortingEnabled(true);
        m_snapSummaryLabel->setText(tr("Select a baseline above to inspect its frozen artifacts."));
        return;
    }

    m_activeSnapshotBaselineId = baseline->id;

    // Collect sorted unique artifact types
    QSet<QString> typeSet;
    for (const auto& e : baseline->entries) {
        if (!e.artifactType.isEmpty()) typeSet.insert(e.artifactType);
    }
    QStringList types = typeSet.values();
    std::sort(types.begin(), types.end());
    for (const QString& t : types) {
        m_snapTypeCombo->addItem(artifactTypeDisplayName(artifactTypeFromString(t)), t);
    }
    const int prevTypeIdx = m_snapTypeCombo->findData(prevType);
    m_snapTypeCombo->setCurrentIndex(prevTypeIdx >= 0 ? prevTypeIdx : 0);
    m_snapTypeCombo->blockSignals(false);

    const bool showTitleIcons = AppSettings::showTitleIcons();
    m_blSnapshotTable->setRowCount(baseline->entries.size());
    for (int i = 0; i < baseline->entries.size(); ++i) {
        const auto& e = baseline->entries[i];
        const ArtifactType at = artifactTypeFromString(e.artifactType);

        auto* idIt = new SortableTableWidgetItem(e.artifactId);
        idIt->setData(Qt::UserRole, e.artifactId);

        auto* typeIt = new SortableTableWidgetItem(IconProvider::artifactType(at), artifactTypeDisplayName(at));
        typeIt->setData(Qt::UserRole, e.artifactType);

        auto* titleIt = new SortableTableWidgetItem(e.title);
        if (showTitleIcons) {
            titleIt->setIcon(IconProvider::artifactType(at));
        }
        auto* verIt = new SortableTableWidgetItem(e.version.isEmpty() ? QStringLiteral("—") : e.version);
        auto* statusIt = new SortableTableWidgetItem(e.status.isEmpty() ? QStringLiteral("—") : e.status);
        auto* prioIt = new SortableTableWidgetItem(e.priority.isEmpty() ? QStringLiteral("—") : e.priority);
        auto* ownerIt = new SortableTableWidgetItem(e.owner.isEmpty() ? QStringLiteral("—") : e.owner);

        auto* linksIt = new SortableTableWidgetItem(QString::number(e.linkCount));
        linksIt->setData(kSortKeyRole, e.linkCount);
        linksIt->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        const QString shortSha = e.contentSha256.isEmpty() ? QStringLiteral("—") : e.contentSha256.left(10);
        auto* shaIt = new SortableTableWidgetItem(shortSha);
        if (!e.contentSha256.isEmpty()) {
            shaIt->setToolTip(e.contentSha256);
        }

        m_blSnapshotTable->setItem(i, 0, idIt);
        m_blSnapshotTable->setItem(i, 1, typeIt);
        m_blSnapshotTable->setItem(i, 2, titleIt);
        m_blSnapshotTable->setItem(i, 3, verIt);
        m_blSnapshotTable->setItem(i, 4, statusIt);
        m_blSnapshotTable->setItem(i, 5, prioIt);
        m_blSnapshotTable->setItem(i, 6, ownerIt);
        m_blSnapshotTable->setItem(i, 7, linksIt);
        m_blSnapshotTable->setItem(i, 8, shaIt);
    }

    m_blSnapshotTable->setSortingEnabled(true);
    applySnapshotFilter();
}

void LifecycleView::applySnapshotFilter() {
    if (!m_blSnapshotTable || !m_snapSummaryLabel) return;
    const QString query = m_snapSearchEdit ? m_snapSearchEdit->text().trimmed().toLower() : QString();
    const QString typeFilter = m_snapTypeCombo ? m_snapTypeCombo->currentData().toString() : QString();

    const int total = m_blSnapshotTable->rowCount();
    int shown = 0;

    for (int r = 0; r < total; ++r) {
        bool match = true;
        if (!typeFilter.isEmpty()) {
            const QString rowType = m_blSnapshotTable->item(r, 1)
                ? m_blSnapshotTable->item(r, 1)->data(Qt::UserRole).toString()
                : QString();
            if (rowType != typeFilter) match = false;
        }
        if (match && !query.isEmpty()) {
            const QString id = m_blSnapshotTable->item(r, 0) ? m_blSnapshotTable->item(r, 0)->text().toLower() : QString();
            const QString title = m_blSnapshotTable->item(r, 2) ? m_blSnapshotTable->item(r, 2)->text().toLower() : QString();
            const QString owner = m_blSnapshotTable->item(r, 6) ? m_blSnapshotTable->item(r, 6)->text().toLower() : QString();
            const QString status = m_blSnapshotTable->item(r, 4) ? m_blSnapshotTable->item(r, 4)->text().toLower() : QString();
            if (!id.contains(query) && !title.contains(query) && !owner.contains(query) && !status.contains(query)) {
                match = false;
            }
        }
        m_blSnapshotTable->setRowHidden(r, !match);
        if (match) ++shown;
    }

    if (m_activeSnapshotBaselineId.isEmpty() && total == 0) {
        m_snapSummaryLabel->setText(tr("Select a baseline above to inspect its frozen artifacts."));
    } else {
        m_snapSummaryLabel->setText(tr("Showing %1 of %2 frozen artifacts").arg(shown).arg(total));
    }
}

void LifecycleView::runBaselineDiff() {
    if (!m_ws || !m_ws->isOpen() || !m_blBaseCombo || m_blBaseCombo->currentIndex() < 0) return;
    const QString baseId = m_blBaseCombo->currentData().toString();
    const QString targetId = m_blTargetCombo->currentData().toString();

    const Baseline* base = nullptr;
    const Baseline* target = nullptr;
    for (const auto& bl : m_baselines) {
        if (bl.id == baseId) base = &bl;
        if (bl.id == targetId) target = &bl;
    }
    if (!base) return;

    const BaselineDiff diff = (targetId == QLatin1String("__CURRENT__") || !target)
        ? LifecycleService::diffBaselineAgainstCurrent(*base, m_ws->index(), m_projectPath, m_includeSubprojects)
        : LifecycleService::diffBaselines(*base, *target);

    int addedCount = 0;
    int modifiedCount = 0;
    int removedCount = 0;
    for (const auto& it : diff.items) {
        if (it.changeType == QLatin1String("Added")) ++addedCount;
        else if (it.changeType == QLatin1String("Modified")) ++modifiedCount;
        else if (it.changeType == QLatin1String("Removed")) ++removedCount;
    }

    m_diffSummaryLabel->setText(
        tr("%1  ->  %2 | +%3 Added, ~%4 Modified, -%5 Removed | %6 Unchanged")
            .arg(diff.baseLabel, diff.targetLabel)
            .arg(addedCount)
            .arg(modifiedCount)
            .arg(removedCount)
            .arg(diff.unchangedCount));

    const bool showTitleIcons = AppSettings::showTitleIcons();
    m_diffTable->setSortingEnabled(false);
    m_diffTable->setRowCount(diff.items.size());
    for (int i = 0; i < diff.items.size(); ++i) {
        const auto& it = diff.items[i];
        const ArtifactType at = artifactTypeFromString(it.artifactType);

        auto* chgItem = new SortableTableWidgetItem(it.changeType);
        chgItem->setData(Qt::UserRole, it.changeType);

        auto* idItem = new SortableTableWidgetItem(it.artifactId);
        idItem->setData(Qt::UserRole, it.artifactId);

        auto* typeItem = new SortableTableWidgetItem(IconProvider::artifactType(at), artifactTypeDisplayName(at));
        auto* titleItem = new SortableTableWidgetItem(it.title);
        if (showTitleIcons) {
            titleItem->setIcon(IconProvider::artifactType(at));
        }
        auto* verItem = new SortableTableWidgetItem(formatTransition(it.changeType, it.oldVersion, it.newVersion));
        auto* statusItem = new SortableTableWidgetItem(formatTransition(it.changeType, it.oldStatus, it.newStatus));
        const QString changedFieldsText = it.changedFields.isEmpty()
            ? QStringLiteral("—")
            : it.changedFields.join(QStringLiteral(", "));
        auto* fieldsItem = new SortableTableWidgetItem(changedFieldsText);
        if (!it.changedFields.isEmpty()) {
            fieldsItem->setToolTip(changedFieldsText);
        }

        m_diffTable->setItem(i, 0, chgItem);
        m_diffTable->setItem(i, 1, idItem);
        m_diffTable->setItem(i, 2, typeItem);
        m_diffTable->setItem(i, 3, titleItem);
        m_diffTable->setItem(i, 4, verItem);
        m_diffTable->setItem(i, 5, statusItem);
        m_diffTable->setItem(i, 6, fieldsItem);
    }
    m_diffTable->setSortingEnabled(true);
    applyDiffFilter();

    if (m_blDetailTabs) {
        m_blDetailTabs->setCurrentIndex(1);
    }
}

void LifecycleView::applyDiffFilter() {
    if (!m_diffTable) return;
    const bool showAdded = !m_diffShowAddedCheck || m_diffShowAddedCheck->isChecked();
    const bool showMod = !m_diffShowModifiedCheck || m_diffShowModifiedCheck->isChecked();
    const bool showRem = !m_diffShowRemovedCheck || m_diffShowRemovedCheck->isChecked();

    for (int r = 0; r < m_diffTable->rowCount(); ++r) {
        const QString chg = m_diffTable->item(r, 0)
            ? m_diffTable->item(r, 0)->data(Qt::UserRole).toString()
            : QString();
        bool visible = true;
        if (chg == QLatin1String("Added")) visible = showAdded;
        else if (chg == QLatin1String("Modified")) visible = showMod;
        else if (chg == QLatin1String("Removed")) visible = showRem;
        m_diffTable->setRowHidden(r, !visible);
    }
}

} // namespace plm
