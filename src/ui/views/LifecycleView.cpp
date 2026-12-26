#include "ui/views/LifecycleView.h"
#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"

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
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>

namespace plm {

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
    auto* btnRow = new QHBoxLayout();
    auto* btnNew = new QPushButton(IconProvider::add(), tr("+ New Milestone..."), tab);
    auto* btnEdit = new QPushButton(IconProvider::editPage(), tr("Edit Selected..."), tab);
    auto* btnDel = new QPushButton(IconProvider::del(), tr("Delete"), tab);
    btnRow->addWidget(btnNew);
    btnRow->addWidget(btnEdit);
    btnRow->addWidget(btnDel);
    btnRow->addStretch();
    lay->addLayout(btnRow);

    m_msTable = new QTableWidget(0, 8, tab);
    m_msTable->setHorizontalHeaderLabels({
        tr("ID"), tr("Title"), tr("Phase"), tr("Gate"),
        tr("Target Date"), tr("Status"), tr("Owner"), tr("Progress")
    });
    styleCompactTable(m_msTable);
    configureInteractiveHeader(m_msTable->horizontalHeader(), 40);
    m_msTable->setColumnWidth(0, 100);
    m_msTable->setColumnWidth(1, 240);
    m_msTable->setColumnWidth(2, 110);
    m_msTable->setColumnWidth(3, 100);
    m_msTable->setColumnWidth(4, 100);
    m_msTable->setColumnWidth(5, 90);
    m_msTable->setColumnWidth(6, 90);
    m_msTable->setColumnWidth(7, 120);
    m_msTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_msTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_msTable->setContextMenuPolicy(Qt::CustomContextMenu);
    lay->addWidget(m_msTable, 1);

    auto findMilestoneForRow = [this](int row) -> const Milestone* {
        if (row < 0 || !m_msTable->item(row, 0)) return nullptr;
        const QString id = m_msTable->item(row, 0)->text();
        for (const auto& ms : m_milestones) {
            if (ms.id == id) return &ms;
        }
        return nullptr;
    };

    connect(btnNew, &QPushButton::clicked, this, [this]() { promptMilestoneDialog(nullptr); });
    connect(btnEdit, &QPushButton::clicked, this, [this, findMilestoneForRow]() {
        if (const auto* ms = findMilestoneForRow(m_msTable->currentRow())) {
            promptMilestoneDialog(ms);
        }
    });
    connect(m_msTable, &QTableWidget::cellDoubleClicked, this, [this, findMilestoneForRow](int row, int) {
        if (const auto* ms = findMilestoneForRow(row)) {
            promptMilestoneDialog(ms);
        }
    });
    connect(btnDel, &QPushButton::clicked, this, [this, findMilestoneForRow]() {
        const auto* ms = findMilestoneForRow(m_msTable->currentRow());
        if (!ms) return;
        const QString id = ms->id;
        const QString projPath = ms->projectPath;
        if (QMessageBox::question(this, tr("Delete Milestone"),
                                  tr("Delete Milestone %1?").arg(id)) != QMessageBox::Yes) return;
        m_ws->deleteMilestone(projPath, id);
        refreshMilestones();
    });
    connect(m_msTable, &QTableWidget::customContextMenuRequested, this, [this, findMilestoneForRow](const QPoint& pos) {
        const int row = m_msTable->rowAt(pos.y());
        QMenu menu(this);
        if (const auto* ms = findMilestoneForRow(row)) {
            const QString id = ms->id;
            const QString projPath = ms->projectPath;
            menu.addAction(IconProvider::editPage(), tr("Edit Milestone..."), this, [this, id]() {
                for (const auto& m : m_milestones) {
                    if (m.id == id) { promptMilestoneDialog(&m); break; }
                }
            });
            menu.addAction(IconProvider::del(), tr("Delete Milestone"), this, [this, id, projPath]() {
                if (QMessageBox::question(this, tr("Delete Milestone"),
                                          tr("Delete Milestone %1?").arg(id)) != QMessageBox::Yes) return;
                m_ws->deleteMilestone(projPath, id);
                refreshMilestones();
            });
            menu.addSeparator();
        }
        menu.addAction(IconProvider::add(), tr("New Milestone..."), this, [this]() { promptMilestoneDialog(nullptr); });
        menu.exec(m_msTable->viewport()->mapToGlobal(pos));
    });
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
    auto* descEd = new QTextEdit(&dlg);
    if (existing) descEd->setPlainText(existing->description);

    form->addRow(tr("Title *:"), titleEd);
    form->addRow(tr("Associated Phase:"), phaseCombo);
    form->addRow(tr("Gate Code:"), gateEd);
    form->addRow(tr("Target Date *:"), dateEd);
    form->addRow(tr("Status:"), statusCombo);
    form->addRow(tr("Owner:"), ownerEd);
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
    m_blTable = new QTableWidget(0, 5, splitter);
    m_blTable->setHorizontalHeaderLabels({tr("ID"), tr("Name"), tr("Phase"), tr("Date"), tr("Artifacts")});
    styleCompactTable(m_blTable);
    configureInteractiveHeader(m_blTable->horizontalHeader(), 40);
    m_blTable->setColumnWidth(0, 110);
    m_blTable->setColumnWidth(1, 240);
    m_blTable->setColumnWidth(2, 120);
    m_blTable->setColumnWidth(3, 110);
    m_blTable->setColumnWidth(4, 140);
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
    refreshMilestones();
    refreshBaselines();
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
        st->setBackground(r.met ? QColor(200, 230, 201) : QColor(255, 224, 130));
        st->setForeground(Qt::black);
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
    m_msTable->setSortingEnabled(false);
    m_milestones = m_ws->collectMilestones(m_projectPath, true);
    m_msTable->setRowCount(m_milestones.size());
    for (int i = 0; i < m_milestones.size(); ++i) {
        const auto& ms = m_milestones[i];
        const auto prog = m_ws->index().milestoneProgress(ms.id);
        m_msTable->setItem(i, 0, new QTableWidgetItem(IconProvider::lifecycle(), ms.id));
        m_msTable->setItem(i, 1, new QTableWidgetItem(ms.title));
        m_msTable->setItem(i, 2, new QTableWidgetItem(ms.phaseId));
        m_msTable->setItem(i, 3, new QTableWidgetItem(ms.gateCode));
        m_msTable->setItem(i, 4, new QTableWidgetItem(ms.targetDate));
        m_msTable->setItem(i, 5, new QTableWidgetItem(ms.status));
        m_msTable->setItem(i, 6, new QTableWidgetItem(ms.owner));
        m_msTable->setItem(i, 7, new QTableWidgetItem(
            QStringLiteral("%1% (%2/%3)").arg(prog.percent()).arg(prog.completedItems).arg(prog.totalItems)));
    }
    m_msTable->setSortingEnabled(true);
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
        if (it.changeType == QLatin1String("Added")) chg->setBackground(QColor(200, 230, 201));
        else if (it.changeType == QLatin1String("Modified")) chg->setBackground(QColor(255, 224, 130));
        else chg->setBackground(QColor(255, 179, 179));
        chg->setForeground(Qt::black);

        m_diffTable->setItem(i, 0, chg);
        m_diffTable->setItem(i, 1, new QTableWidgetItem(it.artifactId));
        m_diffTable->setItem(i, 2, new QTableWidgetItem(it.artifactType));
        m_diffTable->setItem(i, 3, new QTableWidgetItem(it.title));
        m_diffTable->setItem(i, 4, new QTableWidgetItem(QStringLiteral("%1 -> %2").arg(it.oldVersion, it.newVersion)));
        m_diffTable->setItem(i, 5, new QTableWidgetItem(QStringLiteral("%1 -> %2").arg(it.oldStatus, it.newStatus)));
    }
    m_diffTable->setSortingEnabled(true);
}

} // namespace plm
