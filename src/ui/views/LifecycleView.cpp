#include "ui/views/LifecycleView.h"
#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagEditorWidget.h"
#include "ui/common/TagPillDelegate.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace plm {

namespace {
constexpr int kRoleMsKind      = Qt::UserRole;     // "milestone", "work_item", "test_plan", "baseline"
constexpr int kRoleMsId        = Qt::UserRole + 1; // artifact / milestone ID
constexpr int kRoleMsParentId  = Qt::UserRole + 2; // owning milestone ID for child rows

QString milestoneColumnText(const Milestone& ms,
                            int col,
                            const QString& projectLabel,
                            const QString& progressText,
                            const QString& tagsText = {}) {
    switch (col) {
    case 0: return ms.id;
    case 1: return ms.title;
    case 2: return projectLabel;
    case 3: return ms.phaseId;
    case 4: return ms.gateCode;
    case 5: return ms.targetDate;
    case 6: return ms.status;
    case 7: return ms.owner;
    case 8: return progressText;
    case 9: return QObject::tr("Milestone");
    case 10: return tagsText;
    default: return {};
    }
}
} // namespace

LifecycleView::LifecycleView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);

    auto* topRow = new QHBoxLayout();
    m_enableCheck = new QCheckBox(
        tr("Enable Project Phase Guide (Advisory sequence of engineering best practices — never blocks your work)"), this);
    m_templateLabel = new QLabel(this);
    topRow->addWidget(m_enableCheck);
    topRow->addStretch();
    topRow->addWidget(m_templateLabel);
    root->addLayout(topRow);

    m_tabs = new QTabWidget(this);
    auto* phasesTab = new QWidget(m_tabs);
    auto* msTab = new QWidget(m_tabs);
    auto* blTab = new QWidget(m_tabs);
    setupPhasesTab(phasesTab);
    setupMilestonesTab(msTab);
    setupBaselinesTab(blTab);

    m_tabs->addTab(phasesTab, IconProvider::lifecycle(), tr("Phases && Gate Reviews"));
    m_tabs->addTab(msTab, IconProvider::calendar(), tr("Milestones"));
    m_tabs->addTab(blTab, IconProvider::fmeaFailure(QStringLiteral("Low")), tr("Baselines && Diff"));
    root->addWidget(m_tabs);

    connect(m_enableCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (!m_ws || !m_ws->isOpen()) return;
        if (m_lcConfig.enabled == checked) return;
        m_lcConfig.enabled = checked;
        m_ws->saveLifecycleConfig(m_projectPath, m_lcConfig);
        m_tabs->widget(0)->setEnabled(checked);
        if (!checked && m_tabs->currentIndex() == 0) m_tabs->setCurrentIndex(1);
        emit lifecycleToggled();
    });
}

void LifecycleView::setupPhasesTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    m_stepperContainer = new QWidget(tab);
    m_stepperContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_stepperContainer->setFixedHeight(38);
    m_stepperLayout = new QHBoxLayout(m_stepperContainer);
    m_stepperLayout->setContentsMargins(0, 2, 0, 2);
    m_stepperLayout->setSpacing(6);
    lay->addWidget(m_stepperContainer, 0);

    auto* splitter = new QSplitter(Qt::Horizontal, tab);

    // Left: Guidance & Live Readiness
    auto* leftW = new QWidget(splitter);
    auto* leftLay = new QVBoxLayout(leftW);
    leftLay->setContentsMargins(0, 0, 4, 0);

    auto* guideBox = new QGroupBox(tr("Phase Best Practices Guide"), leftW);
    auto* guideLay = new QVBoxLayout(guideBox);
    m_phaseTitleLabel = new QLabel(guideBox);
    QFont tf = m_phaseTitleLabel->font();
    tf.setBold(true);
    m_phaseTitleLabel->setFont(tf);
    m_phaseObjectiveLabel = new QLabel(guideBox);
    m_phaseObjectiveLabel->setWordWrap(true);
    m_phaseGuidanceLabel = new QLabel(guideBox);
    m_phaseGuidanceLabel->setWordWrap(true);
    guideLay->addWidget(m_phaseTitleLabel);
    guideLay->addWidget(m_phaseObjectiveLabel);
    guideLay->addWidget(m_phaseGuidanceLabel);
    leftLay->addWidget(guideBox);

    auto* readyBox = new QGroupBox(tr("Live Readiness Checks (Advisory)"), leftW);
    auto* readyLay = new QVBoxLayout(readyBox);
    m_readinessTable = new QTableWidget(0, 3, readyBox);
    m_readinessTable->setHorizontalHeaderLabels({tr("Criterion"), tr("Current Status"), tr("State")});
    styleCompactTable(m_readinessTable);
    configureInteractiveHeader(m_readinessTable->horizontalHeader(), 40);
    m_readinessTable->setItemDelegateForColumn(2, new BeveledBadgeDelegate(BadgeMode::Status, m_readinessTable));
    m_readinessTable->setColumnWidth(0, 320);
    m_readinessTable->setColumnWidth(1, 120);
    m_readinessTable->setColumnWidth(2, 120);
    m_readinessTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    readyLay->addWidget(m_readinessTable);
    leftLay->addWidget(readyBox, 1);

    // Right: Manual Checklist & Gate Review
    auto* rightW = new QWidget(splitter);
    auto* rightLay = new QVBoxLayout(rightW);
    rightLay->setContentsMargins(4, 0, 0, 0);

    auto* chkBox = new QGroupBox(tr("Phase Entry / Exit Checklist"), rightW);
    auto* chkLay = new QVBoxLayout(chkBox);
    m_checklistWidget = new QListWidget(chkBox);
    m_checklistWidget->setWordWrap(true);
    m_checklistWidget->setAlternatingRowColors(true);
    auto* chkBtns = new QHBoxLayout();
    auto* btnAddChk = new QPushButton(IconProvider::add(), tr("+ Add Item"), chkBox);
    chkBtns->addWidget(btnAddChk);
    chkBtns->addStretch();
    chkLay->addWidget(m_checklistWidget);
    chkLay->addLayout(chkBtns);
    rightLay->addWidget(chkBox);

    auto* gateBox = new QGroupBox(tr("Technical Gate Review"), rightW);
    auto* gateForm = new QFormLayout(gateBox);
    m_gateStatusCombo = new QComboBox(gateBox);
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
    m_gateWikiEdit = new QLineEdit(gateBox);
    m_gateWikiEdit->setPlaceholderText(tr("e.g., reviews/cdr-minutes.md"));
    m_gateWaiverEdit = new QTextEdit(gateBox);
    m_gateWaiverEdit->setMaximumHeight(70);
    m_gateWaiverEdit->setPlaceholderText(tr("Justification / waiver notes if proceeding with open items..."));

    gateForm->addRow(tr("Gate Status:"), m_gateStatusCombo);
    gateForm->addRow(tr("Review Date:"), m_gateDateEdit);
    gateForm->addRow(tr("Reviewers:"), m_gateReviewersEdit);
    gateForm->addRow(tr("Minutes (Wiki):"), m_gateWikiEdit);
    gateForm->addRow(tr("Waivers / Notes:"), m_gateWaiverEdit);

    auto* gateBtns = new QHBoxLayout();
    auto* btnSavePhase = new QPushButton(tr("Save Phase"), gateBox);
    m_btnSetActivePhase = new QPushButton(tr("Set as Active Phase"), gateBox);
    gateBtns->addWidget(btnSavePhase);
    gateBtns->addWidget(m_btnSetActivePhase);
    gateForm->addRow(gateBtns);
    rightLay->addWidget(gateBox);

    splitter->addWidget(leftW);
    splitter->addWidget(rightW);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    lay->addWidget(splitter, 1);

    connect(btnAddChk, &QPushButton::clicked, this, [this]() {
        if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
        const QString text = QInputDialog::getText(this, tr("New Checklist Item"),
                                                   tr("Criterion description:"));
        if (text.trimmed().isEmpty()) return;
        auto& ph = m_phases[m_selectedPhaseIdx];
        PhaseChecklistItem item;
        item.id = QStringLiteral("CHK-%1").arg(ph.checklist.size() + 1);
        item.text = text.trimmed();
        ph.checklist.append(item);
        saveCurrentPhase();
        displayPhase(m_selectedPhaseIdx);
    });

    connect(btnSavePhase, &QPushButton::clicked, this, &LifecycleView::saveCurrentPhase);

    connect(m_btnSetActivePhase, &QPushButton::clicked, this, [this]() {
        if (!m_ws || m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
        saveCurrentPhase();
        m_lcConfig.currentPhaseId = m_phases[m_selectedPhaseIdx].id;
        m_ws->saveLifecycleConfig(m_projectPath, m_lcConfig);
        refreshPhases();
        emit lifecycleToggled();
    });
}

void LifecycleView::setupMilestonesTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    auto* btnCreate = new QPushButton(tr("Create"), tab);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(IconProvider::lifecycle(), tr("New Milestone..."), this, [this]() {
        promptMilestoneDialog(nullptr);
    });
    btnCreate->setMenu(createMenu);

    m_msFilterBar = new CustomFilterBar(
        QStringLiteral("milestones"),
        {
            {QStringLiteral("id"),         tr("ID"),          FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("title"),      tr("Title"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),    tr("Project"),     FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("phase"),      tr("Phase"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("gate"),       tr("Gate"),        FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("targetDate"), tr("Target Date"), FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("status"),     tr("Status"),      FilterFieldDef::Kind::Enum,
                {QStringLiteral("Planned"), QStringLiteral("Active"), QStringLiteral("AtRisk"),
                 QStringLiteral("Completed"), QStringLiteral("Missed")}},
            {QStringLiteral("owner"),      tr("Owner"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("progress"),   tr("Progress %"),  FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("items"),      tr("Associated Items"), FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("tags"),       tr("Tags"),        FilterFieldDef::Kind::Text, {}}
        },
        {
            {tr("At Risk / Missed"), true, true,
                {{QStringLiteral("status"), QStringLiteral("in"), QStringLiteral("AtRisk, Missed")}}},
            {tr("Active & Planned"), true, true,
                {{QStringLiteral("status"), QStringLiteral("in"), QStringLiteral("Active, Planned")}}},
            {tr("Completed"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("Completed")}}}
        },
        tab);

    m_msFilterEdit = new QLineEdit(tab);
    m_msFilterEdit->setPlaceholderText(tr("Search..."));

    m_msFilterFieldCombo = new QComboBox(tab);

    m_msIncludeSubsCheck = new QCheckBox(tr("Include Subprojects"), tab);
    m_msIncludeSubsCheck->setChecked(true);

    m_msFlatListCheck = new QCheckBox(tr("Flat List"), tab);
    m_msFlatListCheck->setToolTip(tr("Flatten milestone hierarchy (hide child items for global column sorting)"));
    m_msFlatListCheck->setChecked(false);

    auto* btnCols = new QPushButton(tr("Columns ▾"), tab);

    lay->addWidget(buildStandardModuleToolbar(tab, {
        btnCreate,
        m_msFilterBar->viewCombo(),
        m_msFilterBar->toggleButton(),
        nullptr,
        m_msFilterEdit,
        m_msFilterFieldCombo,
        m_msIncludeSubsCheck,
        m_msFlatListCheck,
        btnCols
    }));
    lay->addWidget(m_msFilterBar);

    auto* connTree = new ConnectedTreeWidget(tab);
    m_msTree = connTree;
    m_msTree->setObjectName(QStringLiteral("LifecycleMilestonesTree"));
    m_msTree->setIndentation(18);
    m_msTree->setUniformRowHeights(true);
    m_msTree->setColumnCount(11);
    m_msTree->setHeaderLabels({
        tr("ID"),
        tr("Title"),
        tr("Project"),
        tr("Phase"),
        tr("Gate"),
        tr("Target Date"),
        tr("Status"),
        tr("Owner"),
        tr("Progress"),
        tr("Type"),
        tr("Tags")
    });
    m_msTree->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, m_msTree));
    m_msTree->setItemDelegateForColumn(10, new TagPillDelegate(m_msTree));
    connTree->setHierarchySettingsKey(QStringLiteral("tasks/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    m_msTree->setSortingEnabled(true);
    m_msTree->header()->setSortIndicatorShown(true);
    m_msTree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    configureInteractiveHeader(m_msTree->header(), 40);
    m_msTree->setContextMenuPolicy(Qt::CustomContextMenu);
    lay->addWidget(m_msTree, 1);

    m_msColHelper = new ConfigurableColumnsHelper(m_msTree->header(), QStringLiteral("milestones_tree"), {2}, tab);
    syncMsFilterFieldCombo();

    connect(m_msColHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        syncMsFilterFieldCombo();
        rebuildMilestonesTree();
    });
    connect(btnCols, &QPushButton::clicked, this, [this, btnCols]() {
        if (m_msColHelper) m_msColHelper->showColumnsMenuUnder(btnCols);
    });
    connect(m_msIncludeSubsCheck, &QCheckBox::toggled, this, &LifecycleView::refreshMilestones);
    connect(m_msFlatListCheck, &QCheckBox::toggled, this, &LifecycleView::rebuildMilestonesTree);
    connect(m_msFilterEdit, &QLineEdit::textChanged, this, &LifecycleView::rebuildMilestonesTree);
    connect(m_msFilterFieldCombo, &QComboBox::currentIndexChanged, this, &LifecycleView::rebuildMilestonesTree);
    connect(m_msFilterBar, &CustomFilterBar::filtersChanged, this, &LifecycleView::rebuildMilestonesTree);
    connect(m_msTree, &QTreeWidget::customContextMenuRequested, this, &LifecycleView::showMilestoneContextMenu);

    connect(m_msTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        const QString kind = cur->data(0, kRoleMsKind).toString();
        const QString id = cur->data(0, kRoleMsId).toString();
        if ((kind == QLatin1String("work_item") || kind == QLatin1String("test_plan")) && !id.isEmpty()) {
            emit artifactSelected(id);
        }
    });
    connect(m_msTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString kind = item->data(0, kRoleMsKind).toString();
        const QString id = item->data(0, kRoleMsId).toString();
        if (kind == QLatin1String("milestone")) {
            for (const auto& ms : m_milestones) {
                if (ms.id == id) {
                    promptMilestoneDialog(&ms);
                    break;
                }
            }
        } else if (kind == QLatin1String("work_item") && !id.isEmpty()) {
            emit requestOpenArtifactEditor(id);
        } else if (kind == QLatin1String("test_plan") && !id.isEmpty()) {
            emit navigateToArtifact(id);
        }
    });
}

void LifecycleView::syncMsFilterFieldCombo() {
    if (!m_msFilterFieldCombo || !m_msTree) return;
    QHeaderView* header = m_msTree->header();
    if (!header || !header->model()) return;

    const int prevCol = (m_msFilterFieldCombo->count() > 0) ? m_msFilterFieldCombo->currentData().toInt() : -1;
    QSignalBlocker blocker(m_msFilterFieldCombo);
    m_msFilterFieldCombo->clear();
    m_msFilterFieldCombo->addItem(tr("All Visible Columns"), -1);
    for (int vis = 0; vis < header->count(); ++vis) {
        const int logicalIdx = header->logicalIndex(vis);
        if (logicalIdx < 0 || header->isSectionHidden(logicalIdx)) continue;
        const QString label = header->model()->headerData(logicalIdx, Qt::Horizontal).toString();
        m_msFilterFieldCombo->addItem(label.isEmpty() ? tr("Column %1").arg(logicalIdx + 1) : label, logicalIdx);
    }
    const int restoreIdx = m_msFilterFieldCombo->findData(prevCol);
    m_msFilterFieldCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
}

void LifecycleView::showMilestoneContextMenu(const QPoint& pos) {
    auto* item = m_msTree ? m_msTree->itemAt(pos) : nullptr;
    const QString kind = item ? item->data(0, kRoleMsKind).toString() : QString();
    const QString id = item ? item->data(0, kRoleMsId).toString() : QString();
    const QString parentMsId = item ? item->data(0, kRoleMsParentId).toString() : QString();

    auto findMs = [this](const QString& msId) -> const Milestone* {
        for (const auto& m : m_milestones) {
            if (m.id == msId) return &m;
        }
        return nullptr;
    };

    QMenu menu(this);
    if (kind == QLatin1String("work_item") && !id.isEmpty()) {
        menu.addAction(IconProvider::editPage(), tr("Open Work Item Editor"), this, [this, id]() {
            emit requestOpenArtifactEditor(id);
        });
        if (!parentMsId.isEmpty()) {
            menu.addAction(IconProvider::lifecycle(), tr("Edit Parent Milestone..."), this, [this, parentMsId, findMs]() {
                if (const auto* ms = findMs(parentMsId)) promptMilestoneDialog(ms);
            });
        }
        menu.addSeparator();
    } else if (kind == QLatin1String("test_plan") && !id.isEmpty()) {
        menu.addAction(IconProvider::testPlan(), tr("Open Test Plan in Tests"), this, [this, id]() {
            emit navigateToArtifact(id);
        });
        if (!parentMsId.isEmpty()) {
            menu.addAction(IconProvider::lifecycle(), tr("Edit Parent Milestone..."), this, [this, parentMsId, findMs]() {
                if (const auto* ms = findMs(parentMsId)) promptMilestoneDialog(ms);
            });
        }
        menu.addSeparator();
    } else if (kind == QLatin1String("milestone") && !id.isEmpty()) {
        if (const auto* ms = findMs(id)) {
            const QString projPath = ms->projectPath;
            menu.addAction(IconProvider::editPage(), tr("Edit Milestone..."), this, [this, id, findMs]() {
                if (const auto* m = findMs(id)) promptMilestoneDialog(m);
            });
            menu.addAction(IconProvider::del(), tr("Delete Milestone"), this, [this, id, projPath]() {
                if (QMessageBox::question(this, tr("Delete Milestone"),
                                          tr("Delete Milestone %1?").arg(id)) != QMessageBox::Yes) return;
                m_ws->deleteMilestone(projPath, id);
                refreshMilestones();
            });
            menu.addSeparator();
        }
    }

    menu.addAction(IconProvider::add(), tr("New Milestone..."), this, [this]() { promptMilestoneDialog(nullptr); });
    menu.addSeparator();
    menu.addAction(tr("Configure Columns..."), this, [this, pos]() {
        if (m_msColHelper) m_msColHelper->showColumnsMenu(m_msTree->viewport()->mapToGlobal(pos));
    });
    menu.exec(m_msTree->viewport()->mapToGlobal(pos));
}

void LifecycleView::promptMilestoneDialog(const Milestone* existing) {
    if (!m_ws || !m_ws->isOpen()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(existing ? tr("Edit Milestone — %1").arg(existing->id) : tr("New Milestone"));
    dlg.resize(520, 400);
    auto* form = new QFormLayout(&dlg);

    auto* titleEd = new QLineEdit(existing ? existing->title : QString(), &dlg);
    titleEd->setPlaceholderText(tr("e.g., Prototype EVT Freeze / Critical Design Review"));
    auto* phaseCombo = new QComboBox(&dlg);
    phaseCombo->addItem(QString());
    for (const auto& p : m_phases) phaseCombo->addItem(p.id);
    if (existing) phaseCombo->setCurrentText(existing->phaseId);

    auto* gateEd = new QLineEdit(existing ? existing->gateCode : QString(), &dlg);
    gateEd->setPlaceholderText(tr("e.g., PDR, CDR, EVT, DVT"));
    auto* dateEd = new QLineEdit(existing ? existing->targetDate : QDate::currentDate().addDays(30).toString(Qt::ISODate), &dlg);
    dateEd->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    auto* statusCombo = new QComboBox(&dlg);
    statusCombo->addItems({QStringLiteral("Planned"), QStringLiteral("Active"), QStringLiteral("AtRisk"), QStringLiteral("Completed"), QStringLiteral("Missed")});
    if (existing) statusCombo->setCurrentText(existing->status);
    auto* ownerEd = new QLineEdit(existing ? existing->owner : QString(), &dlg);
    auto* tagEd = new TagEditorWidget(&dlg);
    if (existing) {
        tagEd->setManualTags(existing->tags);
        tagEd->setAutoTags(AutoTagEngine::evaluateMilestone(*existing, AppSettings::autoTagConfig()));
    }
    tagEd->setSuggestions(m_ws->collectAllManualTags());
    auto* descEd = new QTextEdit(&dlg);
    if (existing) descEd->setPlainText(existing->description);

    form->addRow(tr("Title *:"), titleEd);
    form->addRow(tr("Associated Phase:"), phaseCombo);
    form->addRow(tr("Gate Code:"), gateEd);
    form->addRow(tr("Target Date *:"), dateEd);
    form->addRow(tr("Status:"), statusCombo);
    form->addRow(tr("Owner:"), ownerEd);
    form->addRow(tr("Tags:"), tagEd);
    form->addRow(tr("Description:"), descEd);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEd->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Milestone Title is required."));
            titleEd->setFocus();
            return;
        }
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    Milestone ms = existing ? *existing : Milestone{};
    QString ownerProj = existing ? existing->projectPath : m_projectPath;
    if (!existing) {
        const auto* node = m_ws->findProjectNode(m_projectPath);
        const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
        ms.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("MS"), QStringLiteral("milestones"));
    }
    ms.title = titleEd->text().trimmed();
    ms.phaseId = phaseCombo->currentText();
    ms.gateCode = gateEd->text().trimmed();
    ms.targetDate = dateEd->text().trimmed();
    ms.status = statusCombo->currentText();
    ms.owner = ownerEd->text().trimmed();
    tagEd->commitPendingInput();
    ms.tags = tagEd->manualTags();
    ms.description = descEd->toPlainText();

    m_ws->saveMilestone(ownerProj, ms);
    refreshMilestones();
}

void LifecycleView::setupBaselinesTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);

    auto* topBtns = new QHBoxLayout();
    auto* btnCreateBl = new QPushButton(tr("+ Create Baseline (Freeze Snapshot)"), tab);
    m_blBaseCombo = new QComboBox(tab);
    m_blTargetCombo = new QComboBox(tab);
    auto* btnDiff = new QPushButton(tr("Compare (Baseline Diff)"), tab);
    topBtns->addWidget(btnCreateBl);
    topBtns->addSpacing(12);
    topBtns->addWidget(new QLabel(tr("Base:"), tab));
    topBtns->addWidget(m_blBaseCombo);
    topBtns->addWidget(new QLabel(tr("vs."), tab));
    topBtns->addWidget(m_blTargetCombo);
    topBtns->addWidget(btnDiff);
    topBtns->addStretch();
    lay->addLayout(topBtns);

    auto* splitter = new QSplitter(Qt::Vertical, tab);
    m_blTable = new QTableWidget(0, 6, splitter);
    m_blTable->setHorizontalHeaderLabels({tr("ID"), tr("Name"), tr("Phase"), tr("Date"), tr("Artifacts"), tr("Type")});
    styleCompactTable(m_blTable);
    configureInteractiveHeader(m_blTable->horizontalHeader(), 40);
    m_blTable->setColumnWidth(0, 110);
    m_blTable->setColumnWidth(1, 240);
    m_blTable->setColumnWidth(2, 120);
    m_blTable->setColumnWidth(3, 110);
    m_blTable->setColumnWidth(4, 140);
    m_blTable->setColumnWidth(5, 100);
    m_blTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_blTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    splitter->addWidget(m_blTable);

    auto* diffBox = new QGroupBox(tr("Comparison Result (Baseline Diff)"), splitter);
    auto* diffLay = new QVBoxLayout(diffBox);
    m_diffSummaryLabel = new QLabel(tr("Select a Baseline and click Compare."), diffBox);
    m_diffTable = new QTableWidget(0, 6, diffBox);
    m_diffTable->setHorizontalHeaderLabels({tr("Change"), tr("ID"), tr("Type"), tr("Title"), tr("Version"), tr("Status")});
    styleCompactTable(m_diffTable);
    configureInteractiveHeader(m_diffTable->horizontalHeader(), 40);
    m_diffTable->setItemDelegateForColumn(0, new BeveledBadgeDelegate(BadgeMode::Status, m_diffTable));
    m_diffTable->setColumnWidth(0, 110);
    m_diffTable->setColumnWidth(1, 110);
    m_diffTable->setColumnWidth(2, 110);
    m_diffTable->setColumnWidth(3, 280);
    m_diffTable->setColumnWidth(4, 110);
    m_diffTable->setColumnWidth(5, 110);
    m_diffTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_diffTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    diffLay->addWidget(m_diffSummaryLabel);
    diffLay->addWidget(m_diffTable);
    splitter->addWidget(diffBox);

    lay->addWidget(splitter);

    connect(btnCreateBl, &QPushButton::clicked, this, [this]() {
        if (!m_ws || !m_ws->isOpen()) return;
        const QString name = QInputDialog::getText(this, tr("New Baseline"),
                                                   tr("Baseline Name (e.g., BL-PDR-2026):"));
        if (name.trimmed().isEmpty()) return;
        const auto* node = m_ws->findProjectNode(m_projectPath);
        const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
        const QString id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("BL"), QStringLiteral("baselines"));
        Baseline bl = LifecycleService::createBaselineSnapshot(
            id, name.trimmed(), {}, tr("Engineer"), m_lcConfig.currentPhaseId, {}, m_ws->index());
        m_ws->saveBaseline(m_projectPath, bl);
        refreshBaselines();
    });

    connect(btnDiff, &QPushButton::clicked, this, &LifecycleView::runBaselineDiff);
}

void LifecycleView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void LifecycleView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    refreshPhases();
    refreshBaselines();
    refreshMilestones();
}

void LifecycleView::refreshPhases() {
    auto cfg = m_ws->repo().loadLifecycleConfig(m_projectPath);
    m_lcConfig = cfg.value_or(LifecycleConfig{});
    m_phases = m_ws->repo().loadLifecyclePhases(m_projectPath);

    m_enableCheck->blockSignals(true);
    m_enableCheck->setChecked(m_lcConfig.enabled);
    m_enableCheck->blockSignals(false);
    m_tabs->widget(0)->setEnabled(m_lcConfig.enabled);
    m_templateLabel->setText(projectTemplateDisplayName(m_lcConfig.templateName));

    // Clear stepper buttons
    while (QLayoutItem* item = m_stepperLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    int activeIdx = 0;
    for (int i = 0; i < m_phases.size(); ++i) {
        const auto& p = m_phases[i];
        const bool isCurrent = (p.id == m_lcConfig.currentPhaseId);
        if (isCurrent) activeIdx = i;
        auto* btn = new QPushButton(
            QStringLiteral("%1 (%2)%3").arg(p.code, p.gateReview.gateCode, isCurrent ? QStringLiteral(" ★") : QString()),
            m_stepperContainer);
        btn->setCheckable(true);
        btn->setChecked(i == m_selectedPhaseIdx);
        connect(btn, &QPushButton::clicked, this, [this, i]() {
            displayPhase(i);
        });
        m_stepperLayout->addWidget(btn);
    }
    m_stepperLayout->addStretch();

    if (m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) {
        m_selectedPhaseIdx = activeIdx;
    }
    if (!m_phases.isEmpty()) {
        displayPhase(m_selectedPhaseIdx);
    }
}

void LifecycleView::displayPhase(int index) {
    if (index < 0 || index >= m_phases.size()) return;
    m_selectedPhaseIdx = index;
    const auto& p = m_phases[index];

    m_phaseTitleLabel->setText(tr("%1 — %2 (Gate: %3 — %4)")
                                   .arg(p.code, p.name, p.gateReview.gateCode, p.gateReview.title));
    m_phaseObjectiveLabel->setText(tr("Objective: %1").arg(p.objective));
    m_phaseGuidanceLabel->setText(tr("Best Practices: %1").arg(p.guidanceNotes));

    // Live readiness rules
    const auto results = LifecycleService::evaluateReadiness(p, m_ws->index(), m_projectPath);
    m_readinessTable->setRowCount(results.size());
    for (int i = 0; i < results.size(); ++i) {
        const auto& r = results[i];
        m_readinessTable->setItem(i, 0, new QTableWidgetItem(r.label));
        m_readinessTable->setItem(i, 1, new QTableWidgetItem(r.detail));
        auto* st = new QTableWidgetItem(r.met ? tr("MET") : tr("PENDING (Advisory)"));
        m_readinessTable->setItem(i, 2, st);
    }

    // Manual checklist
    m_checklistWidget->clear();
    for (const auto& item : p.checklist) {
        auto* li = new QListWidgetItem(QStringLiteral("[%1] %2").arg(item.category.toUpper(), item.text), m_checklistWidget);
        li->setFlags(li->flags() | Qt::ItemIsUserCheckable);
        li->setCheckState(item.checked ? Qt::Checked : Qt::Unchecked);
    }

    m_gateStatusCombo->setCurrentText(p.gateReview.status);
    m_gateDateEdit->setText(p.gateReview.reviewDate);
    m_gateReviewersEdit->setText(p.gateReview.reviewers.join(QStringLiteral(", ")));
    m_gateWikiEdit->setText(p.gateReview.minutesWikiRef);
    m_gateWaiverEdit->setPlainText(p.gateReview.waiverNotes);
}

void LifecycleView::saveCurrentPhase() {
    if (!m_ws || m_selectedPhaseIdx < 0 || m_selectedPhaseIdx >= m_phases.size()) return;
    auto& p = m_phases[m_selectedPhaseIdx];
    for (int i = 0; i < m_checklistWidget->count() && i < p.checklist.size(); ++i) {
        p.checklist[i].checked = (m_checklistWidget->item(i)->checkState() == Qt::Checked);
    }
    p.gateReview.status = m_gateStatusCombo->currentText();
    p.gateReview.reviewDate = m_gateDateEdit->text().trimmed();
    p.gateReview.reviewers = m_gateReviewersEdit->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (QString& s : p.gateReview.reviewers) s = s.trimmed();
    p.gateReview.minutesWikiRef = m_gateWikiEdit->text().trimmed();
    p.gateReview.waiverNotes = m_gateWaiverEdit->toPlainText();
    m_ws->saveLifecyclePhase(m_projectPath, p);
}

void LifecycleView::refreshMilestones() {
    if (!m_ws || !m_ws->isOpen()) return;
    const bool incSubs = m_msIncludeSubsCheck ? m_msIncludeSubsCheck->isChecked() : true;
    m_milestones = m_ws->collectMilestones(m_projectPath, incSubs);
    m_msWorkItems = m_ws->collectWorkItems(m_projectPath, incSubs);
    m_msTestPlans = m_ws->collectTestPlans(m_projectPath, incSubs);
    if (m_msFilterBar) {
        QMap<QString, QStringList> suggestions;
        auto& itemSugg = suggestions[QStringLiteral("items")];
        for (const auto& ms : m_milestones) {
            const auto prog = m_ws->index().milestoneProgress(ms.id);
            suggestions[QStringLiteral("id")].append(ms.id);
            suggestions[QStringLiteral("title")].append(ms.title);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(ms.projectPath));
            suggestions[QStringLiteral("phase")].append(ms.phaseId);
            suggestions[QStringLiteral("gate")].append(ms.gateCode);
            suggestions[QStringLiteral("targetDate")].append(ms.targetDate);
            suggestions[QStringLiteral("owner")].append(ms.owner);
            suggestions[QStringLiteral("progress")].append(QString::number(prog.percent()));
        }
        for (const auto& w : m_msWorkItems) {
            if (!w.milestoneId.isEmpty()) {
                itemSugg.append(w.id);
                itemSugg.append(w.summary);
            }
        }
        for (const auto& tp : m_msTestPlans) {
            if (!tp.milestoneId.isEmpty()) {
                itemSugg.append(tp.id);
                itemSugg.append(tp.title);
            }
        }
        for (const auto& bl : m_baselines) {
            if (!bl.milestoneId.isEmpty()) {
                itemSugg.append(bl.id);
                itemSugg.append(bl.name);
            }
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_msFilterBar->setAllFieldSuggestions(suggestions);
    }
    rebuildMilestonesTree();
}

void LifecycleView::rebuildMilestonesTree() {
    if (!m_msTree) return;
    const bool wasSorting = m_msTree->isSortingEnabled();
    m_msTree->setSortingEnabled(false);
    m_msTree->clear();

    if (!m_ws || !m_ws->isOpen()) {
        m_msTree->setSortingEnabled(wasSorting);
        return;
    }

    const QString q = m_msFilterEdit ? m_msFilterEdit->text().trimmed().toLower() : QString();
    const int colIdx = m_msFilterFieldCombo ? m_msFilterFieldCombo->currentData().toInt() : -1;
    const bool flatList = m_msFlatListCheck && m_msFlatListCheck->isChecked();
    const bool useCustomFilter = m_msFilterBar && m_msFilterBar->hasActiveFilters();
    const QFont boldFont = AppSettings::makeBoldFont(m_msTree->font());
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    // Group associated WorkItems, TestPlans, and Baselines by milestoneId
    QHash<QString, QList<const WorkItem*>> wiByMs;
    for (const auto& w : m_msWorkItems) {
        if (!w.milestoneId.isEmpty()) wiByMs[w.milestoneId].append(&w);
    }
    QHash<QString, QList<const TestPlan*>> tpByMs;
    for (const auto& tp : m_msTestPlans) {
        if (!tp.milestoneId.isEmpty()) tpByMs[tp.milestoneId].append(&tp);
    }
    QHash<QString, QList<const Baseline*>> blByMs;
    for (const auto& bl : m_baselines) {
        if (!bl.milestoneId.isEmpty()) blByMs[bl.milestoneId].append(&bl);
    }

    m_msTree->setRootIsDecorated(!flatList);

    for (const auto& ms : m_milestones) {
        const auto prog = m_ws->index().milestoneProgress(ms.id);
        const QString projLabel = m_ws->projectDisplayLabel(ms.projectPath);
        const auto& linkedWis = wiByMs.value(ms.id);
        const auto& linkedTps = tpByMs.value(ms.id);
        const auto& linkedBls = blByMs.value(ms.id);

        QString progressText = QStringLiteral("%1% (%2/%3)")
            .arg(prog.percent())
            .arg(prog.completedItems)
            .arg(prog.totalItems);
        const int extraCount = linkedTps.size() + linkedBls.size();
        if (extraCount > 0) {
            progressText += QStringLiteral("  +%1").arg(extraCount);
        }

        // Build searchable summary of associated items
        QStringList itemTokens;
        for (const auto* w : linkedWis) itemTokens << w->id << w->summary << w->workItemType << w->status << w->owner;
        for (const auto* tp : linkedTps) itemTokens << tp->id << tp->title << tp->owner;
        for (const auto* bl : linkedBls) itemTokens << bl->id << bl->name << bl->phaseId;
        const QString itemsJoined = itemTokens.join(QLatin1Char(' '));

        const QList<TagBadge> msAutoTags = AutoTagEngine::evaluateMilestone(ms, tagCfg);
        const QList<TagBadge> msBadges = AutoTagEngine::mergeTags(ms.tags, msAutoTags);
        const QString msTagsPlain = AutoTagEngine::toPlainText(msBadges);

        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = milestoneColumnText(ms, colIdx, projLabel, progressText, msTagsPlain).toLower().contains(q);
            } else {
                for (int c = 0; c < m_msTree->columnCount(); ++c) {
                    if (m_msTree->isColumnHidden(c)) continue;
                    if (milestoneColumnText(ms, c, projLabel, progressText, msTagsPlain).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
                if (!match && !flatList && itemsJoined.toLower().contains(q)) {
                    match = true;
                }
            }
            if (!match) continue;
        }

        if (useCustomFilter) {
            const bool ok = m_msFilterBar->matches([&](const QString& key) -> QString {
                if (key == QLatin1String("id"))         return ms.id;
                if (key == QLatin1String("title"))      return ms.title;
                if (key == QLatin1String("project"))    return projLabel;
                if (key == QLatin1String("phase"))      return ms.phaseId;
                if (key == QLatin1String("gate"))       return ms.gateCode;
                if (key == QLatin1String("targetDate")) return ms.targetDate;
                if (key == QLatin1String("status"))     return ms.status;
                if (key == QLatin1String("owner"))      return ms.owner;
                if (key == QLatin1String("progress"))   return QString::number(prog.percent());
                if (key == QLatin1String("items"))      return itemsJoined;
                if (key == QLatin1String("tags"))       return AutoTagEngine::toFilterText(msBadges);
                return {};
            });
            if (!ok) continue;
        }

        auto* msNode = new SortableTreeWidgetItem(m_msTree);
        msNode->setData(0, kRoleMsKind, QStringLiteral("milestone"));
        msNode->setData(0, kRoleMsId, ms.id);
        msNode->setText(0, ms.id);
        msNode->setIcon(0, IconProvider::lifecycle());
        msNode->setText(1, ms.title);
        msNode->setText(2, projLabel);
        msNode->setText(3, ms.phaseId);
        msNode->setText(4, ms.gateCode);
        msNode->setText(5, ms.targetDate);
        msNode->setText(6, ms.status);
        msNode->setText(7, ms.owner);
        msNode->setText(8, progressText);
        msNode->setData(8, kSortKeyRole, prog.percent());
        msNode->setText(9, tr("Milestone"));
        msNode->setIcon(9, IconProvider::lifecycle());
        TagPillDelegate::setBadges(msNode, 10, msBadges);

        if (!flatList) {
            msNode->setFont(0, boldFont);
            msNode->setFont(1, boldFont);
        }
        if (!ms.description.trimmed().isEmpty()) {
            msNode->setToolTip(1, ms.description.trimmed());
        }
        if (prog.totalItems > 0 && prog.percent() == 100) {
            msNode->setBackground(8, QColor(200, 230, 201));
            msNode->setForeground(8, Qt::black);
        }

        if (!flatList) {
            // Child rows: Work Items assigned to this Milestone
            for (const auto* w : linkedWis) {
                auto* ch = new SortableTreeWidgetItem(msNode);
                ch->setData(0, kRoleMsKind, QStringLiteral("work_item"));
                ch->setData(0, kRoleMsId, w->id);
                ch->setData(0, kRoleMsParentId, ms.id);
                ch->setText(0, w->id);
                ch->setIcon(0, IconProvider::workItemType(w->workItemType));
                ch->setText(1, w->summary);
                ch->setText(2, m_ws->projectDisplayLabel(w->projectPath));
                ch->setText(3, QString());
                ch->setText(4, w->priority);
                ch->setText(5, w->dueDate);
                ch->setText(6, w->status);
                ch->setText(7, w->owner);
                const bool done = (w->status == QLatin1String("Resolved") ||
                                   w->status == QLatin1String("Verified") ||
                                   w->status == QLatin1String("Closed"));
                ch->setText(8, done ? tr("Done") : tr("Open"));
                ch->setData(8, kSortKeyRole, done ? 100 : 0);
                ch->setText(9, workItemTypeDisplayName(w->workItemType));
                ch->setIcon(9, IconProvider::workItemType(w->workItemType));
                const auto wAutoTags = AutoTagEngine::evaluateWorkItem(
                    *w, tagCfg, linkSummary.linkedIds.contains(w->id), linkSummary.suspectIds.contains(w->id));
                TagPillDelegate::setBadges(ch, 10, AutoTagEngine::mergeTags(w->tags, wAutoTags));
                const QString hover = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w->id);
                ch->setToolTip(0, hover);
                ch->setToolTip(1, hover);
            }

            // Child rows: Test Plans assigned to this Milestone
            for (const auto* tp : linkedTps) {
                auto* ch = new SortableTreeWidgetItem(msNode);
                ch->setData(0, kRoleMsKind, QStringLiteral("test_plan"));
                ch->setData(0, kRoleMsId, tp->id);
                ch->setData(0, kRoleMsParentId, ms.id);
                ch->setText(0, tp->id);
                ch->setIcon(0, IconProvider::testPlan());
                ch->setText(1, tp->title);
                ch->setText(2, m_ws->projectDisplayLabel(tp->projectPath));
                ch->setText(3, QString());
                ch->setText(4, tr("%1 build(s)").arg(tp->builds.size()));
                ch->setText(5, tp->updatedAt.left(10));
                ch->setText(6, QStringLiteral("v%1").arg(tp->version));
                ch->setText(7, tp->owner);
                ch->setText(8, tr("%1 case(s)").arg(tp->testCaseIds.size()));
                ch->setData(8, kSortKeyRole, static_cast<int>(tp->testCaseIds.size()));
                ch->setText(9, tr("Test Plan"));
                ch->setIcon(9, IconProvider::testPlan());
            }

            // Child rows: Baselines captured for this Milestone
            for (const auto* bl : linkedBls) {
                auto* ch = new SortableTreeWidgetItem(msNode);
                ch->setData(0, kRoleMsKind, QStringLiteral("baseline"));
                ch->setData(0, kRoleMsId, bl->id);
                ch->setData(0, kRoleMsParentId, ms.id);
                ch->setText(0, bl->id);
                ch->setIcon(0, IconProvider::artifactType(ArtifactType::Baseline));
                ch->setText(1, bl->name);
                ch->setText(2, projLabel);
                ch->setText(3, bl->phaseId);
                ch->setText(4, QString());
                ch->setText(5, bl->createdAt.left(10));
                ch->setText(6, tr("Frozen"));
                ch->setText(7, bl->createdBy);
                ch->setText(8, tr("%1 item(s)").arg(bl->entries.size()));
                ch->setData(8, kSortKeyRole, static_cast<int>(bl->entries.size()));
                ch->setText(9, tr("Baseline"));
                ch->setIcon(9, IconProvider::artifactType(ArtifactType::Baseline));
            }
        }
    }

    if (!flatList) m_msTree->expandAll();
    m_msTree->setSortingEnabled(wasSorting);

    if (m_msColHelper && m_msColHelper->hasSavedWidths()) {
        m_msColHelper->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTreeColumns(m_msTree, 1, 240);
        };
        if (m_msColHelper) m_msColHelper->runWithoutSaving(doFit);
        else doFit();
    }
}

void LifecycleView::refreshBaselines() {
    m_blTable->setSortingEnabled(false);
    m_baselines = m_ws->repo().loadBaselines(m_projectPath);
    m_blTable->setRowCount(m_baselines.size());
    m_blBaseCombo->clear();
    m_blTargetCombo->clear();
    m_blTargetCombo->addItem(tr("Current State"), QStringLiteral("__CURRENT__"));

    for (int i = 0; i < m_baselines.size(); ++i) {
        const auto& bl = m_baselines[i];
        m_blTable->setItem(i, 0, new QTableWidgetItem(bl.id));
        m_blTable->setItem(i, 1, new QTableWidgetItem(bl.name));
        m_blTable->setItem(i, 2, new QTableWidgetItem(bl.phaseId));
        m_blTable->setItem(i, 3, new QTableWidgetItem(bl.createdAt.left(10)));
        m_blTable->setItem(i, 4, new QTableWidgetItem(QString::number(bl.entries.size())));
        m_blTable->setItem(i, 5, new QTableWidgetItem(IconProvider::artifactType(ArtifactType::Baseline), tr("Baseline")));

        const QString label = QStringLiteral("%1 — %2").arg(bl.id, bl.name);
        m_blBaseCombo->addItem(label, bl.id);
        m_blTargetCombo->addItem(label, bl.id);
    }
    m_blTable->setSortingEnabled(true);
}

void LifecycleView::runBaselineDiff() {
    if (!m_ws || m_blBaseCombo->currentIndex() < 0) return;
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
        ? LifecycleService::diffBaselineAgainstCurrent(*base, m_ws->index())
        : LifecycleService::diffBaselines(*base, *target);

    m_diffSummaryLabel->setText(tr("Comparison: %1  ->  %2 | Changes: %3 | Unchanged: %4")
                                    .arg(diff.baseLabel, diff.targetLabel)
                                    .arg(diff.items.size())
                                    .arg(diff.unchangedCount));

    m_diffTable->setSortingEnabled(false);
    m_diffTable->setRowCount(diff.items.size());
    for (int i = 0; i < diff.items.size(); ++i) {
        const auto& it = diff.items[i];
        auto* chg = new QTableWidgetItem(it.changeType);

        m_diffTable->setItem(i, 0, chg);
        m_diffTable->setItem(i, 1, new QTableWidgetItem(it.artifactId));
        const ArtifactType at = artifactTypeFromString(it.artifactType);
        m_diffTable->setItem(i, 2, new QTableWidgetItem(IconProvider::artifactType(at), artifactTypeDisplayName(at)));
        m_diffTable->setItem(i, 3, new QTableWidgetItem(it.title));
        m_diffTable->setItem(i, 4, new QTableWidgetItem(QStringLiteral("%1 -> %2").arg(it.oldVersion, it.newVersion)));
        m_diffTable->setItem(i, 5, new QTableWidgetItem(QStringLiteral("%1 -> %2").arg(it.oldStatus, it.newStatus)));
    }
    m_diffTable->setSortingEnabled(true);
}

} // namespace plm
