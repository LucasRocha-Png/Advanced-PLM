#include "ui/docks/ArtifactInspectorDock.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagPillDelegate.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace plm {

namespace {
QLabel* makeValueLabel(QWidget* parent, bool bold = false) {
    auto* lbl = new QLabel(QStringLiteral("—"), parent);
    lbl->setWordWrap(true);
    lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (bold) {
        QFont f = lbl->font();
        f.setBold(true);
        lbl->setFont(f);
    }
    return lbl;
}

bool isImageAttachment(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("png") || ext == QLatin1String("jpg") ||
           ext == QLatin1String("jpeg") || ext == QLatin1String("bmp") || ext == QLatin1String("webp");
}
} // namespace

ArtifactInspectorDock::ArtifactInspectorDock(WorkspaceService* workspace, QWidget* parent)
    : QDockWidget(tr("Artifact Inspector"), parent),
      m_ws(workspace) {
    setObjectName(QStringLiteral("ArtifactInspectorDock"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    setMinimumWidth(310);

    auto* root = new QWidget(this);
    auto* rootLay = new QVBoxLayout(root);
    rootLay->setContentsMargins(6, 6, 6, 6);
    rootLay->setSpacing(6);

    // Header: Type Icon + Bold ID & Title + Edit button
    auto* hdrRow = new QHBoxLayout();
    hdrRow->setSpacing(6);
    m_headerIcon = new QLabel(root);
    m_headerIcon->setFixedSize(18, 18);
    m_headerLabel = new QLabel(tr("No artifact selected"), root);
    QFont hf = m_headerLabel->font();
    hf.setBold(true);
    m_headerLabel->setFont(hf);
    m_headerLabel->setWordWrap(true);
    auto* btnOpenEd = new QPushButton(IconProvider::editPage(), tr("Edit"), root);
    btnOpenEd->setToolTip(tr("Open full editor tab for this artifact"));
    hdrRow->addWidget(m_headerIcon);
    hdrRow->addWidget(m_headerLabel, 1);
    hdrRow->addWidget(btnOpenEd);
    rootLay->addLayout(hdrRow);

    m_tabs = new QTabWidget(root);
    rootLay->addWidget(m_tabs, 1);

    // -----------------------------------------------------------------------
    // Tab 0: Structured Summary (Scrollable native QGroupBoxes & QFormLayouts)
    // -----------------------------------------------------------------------
    auto* scroll = new QScrollArea(m_tabs);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* sumContent = new QWidget(scroll);
    auto* sumLay = new QVBoxLayout(sumContent);
    sumLay->setContentsMargins(4, 4, 4, 4);
    sumLay->setSpacing(8);

    // Group 1: Identification & Status
    auto* idBox = new QGroupBox(tr("Identification && Status"), sumContent);
    auto* idForm = new QFormLayout(idBox);
    idForm->setSpacing(5);
    idForm->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    m_valId = makeValueLabel(idBox, true);
    m_valType = makeValueLabel(idBox);
    m_valProject = makeValueLabel(idBox);
    m_valStatus = makeValueLabel(idBox, true);
    m_valVersion = makeValueLabel(idBox);
    m_valPriority = makeValueLabel(idBox);
    m_valOwner = makeValueLabel(idBox);

    idForm->addRow(tr("ID:"), m_valId);
    idForm->addRow(tr("Type:"), m_valType);
    idForm->addRow(tr("Project:"), m_valProject);
    idForm->addRow(tr("Status:"), m_valStatus);
    idForm->addRow(tr("Version:"), m_valVersion);
    idForm->addRow(tr("Priority / Risk:"), m_valPriority);
    idForm->addRow(tr("Owner:"), m_valOwner);
    sumLay->addWidget(idBox);

    // Group 2: Engineering Details (Dynamic per artifact type + Content preview)
    auto* detBox = new QGroupBox(tr("Engineering Details"), sumContent);
    auto* detLay = new QVBoxLayout(detBox);
    detLay->setSpacing(6);
    m_detailsForm = new QFormLayout();
    m_detailsForm->setSpacing(4);
    m_detailsForm->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    detLay->addLayout(m_detailsForm);

    m_bodyLabel = new QLabel(tr("Content:"), detBox);
    QFont bf = m_bodyLabel->font(); bf.setBold(true); m_bodyLabel->setFont(bf);
    m_bodyPreview = new QPlainTextEdit(detBox);
    m_bodyPreview->setReadOnly(true);
    m_bodyPreview->setMinimumHeight(85);
    m_bodyPreview->setMaximumHeight(160);
    detLay->addWidget(m_bodyLabel);
    detLay->addWidget(m_bodyPreview);
    sumLay->addWidget(detBox);

    // Group 3: Quick Traceability & Media Preview
    auto* quickBox = new QGroupBox(tr("Traceability && Media"), sumContent);
    auto* quickLay = new QVBoxLayout(quickBox);
    m_quickMetricsLabel = new QLabel(tr("Select an artifact to inspect links and attachments."), quickBox);
    m_quickMetricsLabel->setWordWrap(true);
    m_thumbPreview = new QLabel(quickBox);
    m_thumbPreview->setAlignment(Qt::AlignCenter);
    m_thumbPreview->setVisible(false);
    quickLay->addWidget(m_quickMetricsLabel);
    quickLay->addWidget(m_thumbPreview);
    sumLay->addWidget(quickBox);

    sumLay->addStretch();
    scroll->setWidget(sumContent);
    m_tabs->addTab(scroll, IconProvider::reqItem(), tr("Summary"));

    // -----------------------------------------------------------------------
    // Tab 1: Bidirectional Traceability Links
    // -----------------------------------------------------------------------
    auto* linksTab = new QWidget(m_tabs);
    auto* linksLay = new QVBoxLayout(linksTab);

    m_traceAlertBanner = new QLabel(linksTab);
    m_traceAlertBanner->setWordWrap(true);
    m_traceAlertBanner->setTextFormat(Qt::RichText);
    m_traceAlertBanner->setFrameShape(QFrame::StyledPanel);
    m_traceAlertBanner->setFrameShadow(QFrame::Plain);
    m_traceAlertBanner->setMargin(6);
    m_traceAlertBanner->setVisible(false);
    linksLay->addWidget(m_traceAlertBanner);

    auto* linkBtnRow = new QHBoxLayout();
    auto* btnAddLink = new QPushButton(IconProvider::add(), tr("Link"), linksTab);
    auto* btnRemLink = new QPushButton(IconProvider::del(), tr("Remove"), linksTab);
    auto* btnClearSuspect = new QPushButton(IconProvider::tests(), tr("Clear Suspect"), linksTab);
    btnClearSuspect->setToolTip(tr("Confirm impact review and clear the Suspect Link flag"));
    linkBtnRow->addWidget(btnAddLink);
    linkBtnRow->addWidget(btnRemLink);
    linkBtnRow->addWidget(btnClearSuspect);
    linksLay->addLayout(linkBtnRow);

    auto* outGroup = new QGroupBox(tr("Outgoing Links (this -> target)"), linksTab);
    auto* outLay = new QVBoxLayout(outGroup);
    m_outgoingTable = new QTableWidget(0, 4, outGroup);
    m_outgoingTable->setHorizontalHeaderLabels({tr("Relation"), tr("Target"), tr("Title"), tr("Status")});
    styleCompactTable(m_outgoingTable);
    configureInteractiveHeader(m_outgoingTable->horizontalHeader(), 36);
    m_outgoingTable->setItemDelegateForColumn(3, new BeveledBadgeDelegate(BadgeMode::Status, m_outgoingTable));
    m_outgoingTable->setColumnWidth(0, 95);
    m_outgoingTable->setColumnWidth(1, 95);
    m_outgoingTable->setColumnWidth(2, 150);
    m_outgoingTable->setColumnWidth(3, 80);
    m_outgoingTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_outgoingTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    outLay->addWidget(m_outgoingTable);
    linksLay->addWidget(outGroup);

    auto* inGroup = new QGroupBox(tr("Incoming Links (source -> this)"), linksTab);
    auto* inLay = new QVBoxLayout(inGroup);
    m_incomingTable = new QTableWidget(0, 4, inGroup);
    m_incomingTable->setHorizontalHeaderLabels({tr("Source"), tr("Relation"), tr("Title"), tr("Status")});
    styleCompactTable(m_incomingTable);
    configureInteractiveHeader(m_incomingTable->horizontalHeader(), 36);
    m_incomingTable->setItemDelegateForColumn(3, new BeveledBadgeDelegate(BadgeMode::Status, m_incomingTable));
    m_incomingTable->setColumnWidth(0, 95);
    m_incomingTable->setColumnWidth(1, 95);
    m_incomingTable->setColumnWidth(2, 150);
    m_incomingTable->setColumnWidth(3, 80);
    m_incomingTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_incomingTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    inLay->addWidget(m_incomingTable);
    linksLay->addWidget(inGroup);

    m_tabs->addTab(linksTab, IconProvider::link(), tr("Traceability"));

    // -----------------------------------------------------------------------
    // Tab 2: Attachments
    // -----------------------------------------------------------------------
    auto* attTab = new QWidget(m_tabs);
    auto* attLay = new QVBoxLayout(attTab);

    auto* attBtnRow = new QHBoxLayout();
    auto* btnCopyAtt = new QPushButton(IconProvider::attachment(), tr("Attach"), attTab);
    auto* btnRefAtt = new QPushButton(IconProvider::link(), tr("Reference"), attTab);
    auto* btnOpenAtt = new QPushButton(tr("Open"), attTab);
    auto* btnRemAtt = new QPushButton(IconProvider::del(), tr("Remove"), attTab);
    attBtnRow->addWidget(btnCopyAtt);
    attBtnRow->addWidget(btnRefAtt);
    attBtnRow->addWidget(btnOpenAtt);
    attBtnRow->addWidget(btnRemAtt);
    attLay->addLayout(attBtnRow);

    m_attachmentsTable = new QTableWidget(0, 4, attTab);
    m_attachmentsTable->setHorizontalHeaderLabels({tr("File"), tr("Mode"), tr("Relative Path"), tr("Description")});
    m_attachmentsTable->setAlternatingRowColors(true);
    configureInteractiveHeader(m_attachmentsTable->horizontalHeader(), 36);
    m_attachmentsTable->setColumnWidth(0, 130);
    m_attachmentsTable->setColumnWidth(1, 75);
    m_attachmentsTable->setColumnWidth(2, 75);
    m_attachmentsTable->setColumnWidth(3, 140);
    m_attachmentsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_attachmentsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    attLay->addWidget(m_attachmentsTable);

    m_tabs->addTab(attTab, IconProvider::attachment(), tr("Attachments"));
    setWidget(root);

    connect(btnOpenEd, &QPushButton::clicked, this, [this]() {
        if (!m_artifactId.isEmpty()) emit requestOpenArtifactEditor(m_artifactId);
    });
    connect(btnAddLink, &QPushButton::clicked, this, &ArtifactInspectorDock::onAddLink);
    connect(btnRemLink, &QPushButton::clicked, this, &ArtifactInspectorDock::onRemoveSelectedLink);
    connect(btnClearSuspect, &QPushButton::clicked, this, &ArtifactInspectorDock::onClearSelectedSuspect);
    connect(btnCopyAtt, &QPushButton::clicked, this, [this]() { onAttachFile(true); });
    connect(btnRefAtt, &QPushButton::clicked, this, [this]() { onAttachFile(false); });
    connect(btnOpenAtt, &QPushButton::clicked, this, &ArtifactInspectorDock::onOpenSelectedAttachment);
    connect(btnRemAtt, &QPushButton::clicked, this, &ArtifactInspectorDock::onRemoveSelectedAttachment);

    connect(m_outgoingTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (auto* item = m_outgoingTable->item(row, 1)) {
            const QString rawId = item->data(Qt::UserRole).toString();
            emit navigateToArtifact(rawId.isEmpty() ? item->text() : rawId);
        }
    });
    connect(m_incomingTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (auto* item = m_incomingTable->item(row, 0)) {
            const QString rawId = item->data(Qt::UserRole).toString();
            emit navigateToArtifact(rawId.isEmpty() ? item->text() : rawId);
        }
    });
    connect(m_attachmentsTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        onOpenSelectedAttachment();
    });
}

void ArtifactInspectorDock::setCurrentArtifact(const QString& artifactId) {
    m_artifactId = artifactId;
    refresh();
}

void ArtifactInspectorDock::clearDynamicDetailRows() {
    while (m_detailsForm->rowCount() > 0) {
        m_detailsForm->removeRow(0);
    }
}

void ArtifactInspectorDock::addDetailRow(const QString& label, const QString& value) {
    auto* valLbl = makeValueLabel(m_detailsForm->parentWidget());
    valLbl->setText(value.isEmpty() ? QStringLiteral("—") : value);
    m_detailsForm->addRow(label, valLbl);
}

void ArtifactInspectorDock::populateStructuredSummary() {
    clearDynamicDetailRows();
    m_thumbPreview->setVisible(false);
    m_thumbPreview->clear();

    const auto summary = m_ws->index().findArtifact(m_artifactId);
    if (!summary) return;

    const QString projLabel = m_ws->projectDisplayLabel(summary->projectPath);
    const QString displayId = formatArtifactDisplayId(summary->id, summary->type, projLabel, summary->projectPath);

    m_headerIcon->setPixmap(IconProvider::artifactType(summary->type, summary->subType).pixmap(16, 16));
    m_headerLabel->setText(QStringLiteral("%1 — %2").arg(displayId, summary->title));

    m_valId->setText(displayId);
    m_valType->setText(summary->subType.isEmpty()
                           ? artifactTypeDisplayName(summary->type)
                           : QStringLiteral("%1 (%2)").arg(artifactTypeDisplayName(summary->type), summary->subType));
    m_valProject->setText(projLabel);
    m_valStatus->setText(summary->status.isEmpty() ? QStringLiteral("—") : summary->status);
    m_valVersion->setText(QStringLiteral("v%1").arg(summary->version));
    m_valPriority->setText(QStringLiteral("—"));
    m_valOwner->setText(QStringLiteral("—"));

    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    const bool hasAnyLink = linkSummary.linkedIds.contains(m_artifactId);
    const bool hasSuspectLink = linkSummary.suspectIds.contains(m_artifactId);

    auto addTagsRow = [&](const QList<TagBadge>& badges) {
        if (badges.isEmpty()) return;
        QWidget* host = m_detailsForm->parentWidget();
        const QPalette pal = host ? host->palette() : palette();
        QStringList pills;
        QStringList tips;
        pills.reserve(badges.size());
        tips.reserve(badges.size());
        for (const TagBadge& b : badges) {
            const auto colors = TagPillDelegate::badgeColors(b, pal);
            const auto bevel = TagPillDelegate::badgeBevelColors(b, pal);
            pills.append(QStringLiteral(
                "<span style=\"background-color:%1; color:%2; border:1px solid %3; padding:1px 5px;\">%4</span>")
                .arg(colors.first.name(),
                     colors.second.name(),
                     bevel.second.name(),
                     b.label.toHtmlEscaped()));
            tips.append(b.tooltip.isEmpty() ? b.label : QStringLiteral("%1: %2").arg(b.label, b.tooltip));
        }
        auto* lbl = new QLabel(pills.join(QStringLiteral(" ")), host);
        lbl->setTextFormat(Qt::RichText);
        lbl->setWordWrap(true);
        lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
        lbl->setToolTip(tips.join(QLatin1Char('\n')));
        m_detailsForm->addRow(tr("Tags:"), lbl);
    };

    if (summary->type == ArtifactType::WorkItem) {
        if (const auto w = m_ws->findWorkItemById(m_artifactId)) {
            const QString t = normalizeWorkItemType(w->workItemType);
            m_valType->setText(workItemTypeDisplayName(w->workItemType));
            m_valOwner->setText(w->owner.isEmpty() ? QStringLiteral("—") : w->owner);

            if (t == QLatin1String("Epic")) {
                m_valPriority->setText(QStringLiteral("%1 | WSJF %2").arg(w->priority, QString::number(w->wsjf.value(), 'f', 1)));
                if (!w->sponsor.isEmpty()) addDetailRow(tr("Sponsor:"), w->sponsor);
                addDetailRow(tr("Cycle (PI):"), w->pi);
                addDetailRow(tr("Target Release:"), w->targetRelease);
                if (!w->budgetEstimate.isEmpty()) addDetailRow(tr("Budget:"), w->budgetEstimate);
                addDetailRow(tr("Progress:"), QStringLiteral("%1%").arg(w->percentComplete));
                m_bodyLabel->setText(tr("Business Case && Scope:"));
                QString preview = w->businessCase;
                if (!w->description.isEmpty()) {
                    if (!preview.isEmpty()) preview += QStringLiteral("\n\n");
                    preview += w->description;
                }
                m_bodyPreview->setPlainText(preview.isEmpty() ? tr("(No business case or scope)") : preview);
            } else if (t == QLatin1String("Feature")) {
                m_valPriority->setText(QStringLiteral("%1 | WSJF %2").arg(w->priority, QString::number(w->wsjf.value(), 'f', 1)));
                if (!w->parentId.isEmpty()) addDetailRow(tr("Parent Epic:"), w->parentId);
                addDetailRow(tr("Cycle (PI):"), w->pi);
                addDetailRow(tr("Target Release:"), w->targetRelease);
                if (!w->targetStakeholders.isEmpty()) addDetailRow(tr("Stakeholders:"), w->targetStakeholders);
                addDetailRow(tr("Progress:"), QStringLiteral("%1%").arg(w->percentComplete));
                m_bodyLabel->setText(tr("Benefit Hypothesis && Capability:"));
                QString preview = w->benefitHypothesis;
                if (!w->description.isEmpty()) {
                    if (!preview.isEmpty()) preview += QStringLiteral("\n\n");
                    preview += w->description;
                }
                m_bodyPreview->setPlainText(preview.isEmpty() ? tr("(No description)") : preview);
            } else if (t == QLatin1String("Story")) {
                m_valPriority->setText(w->storyPoints > 0
                                           ? QStringLiteral("%1 | %2 pts").arg(w->priority).arg(w->storyPoints)
                                           : w->priority);
                if (!w->parentId.isEmpty()) addDetailRow(tr("Parent Feature:"), w->parentId);
                addDetailRow(tr("Sprint:"), w->sprint);
                if (!w->userRole.isEmpty()) addDetailRow(tr("Persona (As a):"), w->userRole);
                addDetailRow(tr("Due Date:"), w->dueDate);
                addDetailRow(tr("Discipline:"), w->discipline);
                m_bodyLabel->setText(tr("User Story && Context:"));
                QString preview;
                if (!w->userRole.isEmpty() || !w->userBenefit.isEmpty()) {
                    preview = tr("As a %1 — So that %2").arg(w->userRole, w->userBenefit);
                }
                if (!w->description.isEmpty()) {
                    if (!preview.isEmpty()) preview += QStringLiteral("\n\n");
                    preview += w->description;
                }
                m_bodyPreview->setPlainText(preview.isEmpty() ? tr("(No description)") : preview);
            } else if (t == QLatin1String("Defect")) {
                m_valPriority->setText(QStringLiteral("%1 | %2").arg(w->priority, w->severity));
                addDetailRow(tr("Resolution:"), w->resolution);
                addDetailRow(tr("Observed In:"), w->foundIn);
                if (!w->detectionPhase.isEmpty()) addDetailRow(tr("Detection Phase:"), w->detectionPhase);
                if (!w->reproducibility.isEmpty()) addDetailRow(tr("Reproducibility:"), w->reproducibility);
                addDetailRow(tr("Sprint:"), w->sprint);
                m_bodyLabel->setText(tr("Observed Behavior && Root Cause:"));
                QString preview = w->description;
                if (!w->rootCause.isEmpty()) {
                    if (!preview.isEmpty()) preview += QStringLiteral("\n\n");
                    preview += tr("Root Cause: %1").arg(w->rootCause);
                }
                m_bodyPreview->setPlainText(preview.isEmpty() ? tr("(No defect details)") : preview);
            } else if (t == QLatin1String("ChangeRequest")) {
                m_valPriority->setText(w->changeUrgency.isEmpty() ? w->priority : QStringLiteral("%1 | %2").arg(w->priority, w->changeUrgency));
                if (!w->changeClass.isEmpty()) addDetailRow(tr("Change Class:"), w->changeClass);
                addDetailRow(tr("CCB Disposition:"), w->ccbDecision.isEmpty() ? tr("Pending Review") : w->ccbDecision);
                if (!w->affectedBaseline.isEmpty()) addDetailRow(tr("Affected Baseline:"), w->affectedBaseline);
                if (!w->costImpact.isEmpty()) addDetailRow(tr("Cost Impact:"), w->costImpact);
                if (!w->scheduleImpact.isEmpty()) addDetailRow(tr("Schedule Impact:"), w->scheduleImpact);
                m_bodyLabel->setText(tr("Reason && Proposed Solution:"));
                QString preview = w->description;
                if (!w->proposedSolution.isEmpty()) {
                    if (!preview.isEmpty()) preview += QStringLiteral("\n\n");
                    preview += tr("Proposed Solution: %1").arg(w->proposedSolution);
                }
                m_bodyPreview->setPlainText(preview.isEmpty() ? tr("(No change justification)") : preview);
            } else {
                // Task
                m_valPriority->setText(w->priority);
                if (!w->activityType.isEmpty()) addDetailRow(tr("Activity Type:"), w->activityType);
                if (!w->deliverable.isEmpty()) addDetailRow(tr("Deliverable:"), w->deliverable);
                addDetailRow(tr("Sprint:"), w->sprint);
                addDetailRow(tr("Due Date:"), w->dueDate);
                addDetailRow(tr("Effort:"), QStringLiteral("%1h est / %2h spent (%3%)")
                                                .arg(w->estimatedHours, 0, 'f', 1)
                                                .arg(w->spentHours, 0, 'f', 1)
                                                .arg(w->percentComplete));
                addDetailRow(tr("Discipline:"), w->discipline);
                m_bodyLabel->setText(tr("Execution Scope:"));
                m_bodyPreview->setPlainText(w->description.isEmpty() ? tr("(No description)") : w->description);
            }
            addTagsRow(AutoTagEngine::mergeTags(
                w->tags,
                AutoTagEngine::evaluateWorkItem(*w, tagCfg, hasAnyLink, hasSuspectLink)));
        }
    } else if (summary->type == ArtifactType::Requirement) {
        if (const auto r = m_ws->findRequirementById(m_artifactId)) {
            const bool isHeading = (r->itemKind == QLatin1String("Heading"));
            m_valType->setText(isHeading
                                   ? tr("Section Heading")
                                   : QStringLiteral("%1 Requirement").arg(r->reqType));
            m_valPriority->setText(isHeading ? QStringLiteral("—") : requirementPriorityDisplayName(r->priority));
            m_valOwner->setText(r->owner.isEmpty() ? QStringLiteral("—") : r->owner);
            if (!isHeading) {
                addDetailRow(tr("Safety Level:"), safetyLevelDisplayName(r->safetyLevel));
                addDetailRow(tr("Verification:"), r->verificationMethods.join(QStringLiteral(", ")));
                if (!r->acceptanceThreshold.target.isEmpty()) {
                    addDetailRow(tr("Threshold:"), QStringLiteral("%1 %2 %3")
                                                       .arg(r->acceptanceThreshold.target,
                                                            r->acceptanceThreshold.tolerance,
                                                            r->acceptanceThreshold.unit).trimmed());
                }
                if (!r->sourceReference.isEmpty()) addDetailRow(tr("Standard Ref:"), r->sourceReference);
                for (auto it = r->typeFields.cbegin(); it != r->typeFields.cend(); ++it) {
                    if (!it.value().isEmpty()) {
                        addDetailRow(requirementTypeFieldLabel(r->reqType, it.key()) + QLatin1Char(':'), it.value());
                    }
                }
                m_bodyLabel->setText(tr("Requirement Statement:"));
                m_bodyPreview->setPlainText(r->statement.isEmpty() ? tr("(No statement)") : r->statement);
            } else {
                addDetailRow(tr("Specification:"), r->specId);
                m_bodyLabel->setText(tr("Section Overview:"));
                m_bodyPreview->setPlainText(r->rationale.isEmpty() ? tr("(Structural section heading)") : r->rationale);
            }
            addTagsRow(AutoTagEngine::mergeTags(
                r->tags,
                AutoTagEngine::evaluateRequirement(*r, tagCfg, hasAnyLink, hasSuspectLink)));
        }
    } else if (summary->type == ArtifactType::TestCase) {
        if (const auto tc = m_ws->findTestCaseById(m_artifactId)) {
            m_valPriority->setText(tc->importance);
            m_valOwner->setText(tc->owner.isEmpty() ? QStringLiteral("—") : tc->owner);
            addDetailRow(tr("Verification Level:"), tc->testLevel);
            addDetailRow(tr("Execution Method:"), testExecutionTypeDisplayName(tc->executionType));
            addDetailRow(tr("Test Steps:"), QString::number(tc->steps.size()));
            if (!tc->testEquipment.isEmpty()) addDetailRow(tr("Equipment:"), tc->testEquipment.join(QStringLiteral(", ")));
            for (auto it = tc->typeFields.cbegin(); it != tc->typeFields.cend(); ++it) {
                if (!it.value().isEmpty()) {
                    addDetailRow(testCaseTypeFieldLabel(tc->executionType, it.key()) + QLatin1Char(':'), it.value());
                }
            }
            m_bodyLabel->setText(tr("Preconditions & First Step:"));
            QString preview = tc->preconditions;
            if (!tc->steps.isEmpty()) {
                if (!preview.isEmpty()) preview += QStringLiteral("\n\n");
                preview += tr("Step 1: %1 -> Expected: %2").arg(tc->steps[0].action, tc->steps[0].expectedResult);
            }
            m_bodyPreview->setPlainText(preview.isEmpty() ? tr("(No preconditions or steps)") : preview);
            addTagsRow(AutoTagEngine::mergeTags(
                tc->tags,
                AutoTagEngine::evaluateTestCase(*tc, tagCfg, hasAnyLink, hasSuspectLink)));
        }
    } else if (summary->type == ArtifactType::FmeaItem) {
        if (const auto f = m_ws->findFmeaItemById(m_artifactId)) {
            QString fmeaType = QStringLiteral("DFMEA");
            for (const auto& a : m_ws->collectFmeaAnalyses(QString(), true)) {
                if (a.id == f->analysisId) {
                    fmeaType = a.fmeaType;
                    break;
                }
            }
            m_valType->setText(QStringLiteral("%1 (%2)").arg(artifactTypeDisplayName(summary->type), fmeaType));
            m_valPriority->setText(QStringLiteral("RPN %1 (%2) — S:%3 O:%4 D:%5")
                                       .arg(f->rpn()).arg(f->actionPriority())
                                       .arg(f->severity).arg(f->occurrence).arg(f->detection));
            m_valOwner->setText(f->actionOwner.isEmpty() ? QStringLiteral("—") : f->actionOwner);
            const FmeaTypeProfile fProf = fmeaTypeProfile(fmeaType);
            QString compLbl = fProf.componentLabel;
            compLbl.remove(QStringLiteral(" *"));
            addDetailRow(compLbl, f->itemComponent);
            addDetailRow(tr("Function:"), f->functionDesc);
            addDetailRow(tr("Mitigation Status:"), f->actionStatus);
            for (auto it = f->typeFields.cbegin(); it != f->typeFields.cend(); ++it) {
                if (!it.value().isEmpty()) {
                    addDetailRow(fmeaTypeFieldLabel(it.key()) + QLatin1Char(':'), it.value());
                }
            }
            m_bodyLabel->setText(tr("Failure Mode & Cause:"));
            m_bodyPreview->setPlainText(
                tr("Failure Mode: %1\nRoot Cause: %2\nLocal Effect: %3")
                    .arg(f->failureMode, f->failureCause, f->effectLocal));
            addTagsRow(AutoTagEngine::mergeTags(
                f->tags,
                AutoTagEngine::evaluateFmeaItem(*f, tagCfg, hasAnyLink, hasSuspectLink)));
        }
    } else if (summary->type == ArtifactType::Milestone) {
        const auto milestones = m_ws->collectMilestones(summary->projectPath, false);
        const Milestone* foundMs = nullptr;
        for (const auto& ms : milestones) {
            if (ms.id == m_artifactId) {
                foundMs = &ms;
                break;
            }
        }
        if (foundMs) {
            m_valOwner->setText(foundMs->owner.isEmpty() ? QStringLiteral("—") : foundMs->owner);
            addDetailRow(tr("Phase:"), foundMs->phaseId);
            addDetailRow(tr("Gate Code:"), foundMs->gateCode);
            addDetailRow(tr("Target Date:"), foundMs->targetDate);
            m_bodyLabel->setText(tr("Description:"));
            m_bodyPreview->setPlainText(foundMs->description.isEmpty() ? tr("(No description)") : foundMs->description);
            addTagsRow(AutoTagEngine::mergeTags(
                foundMs->tags,
                AutoTagEngine::evaluateMilestone(*foundMs, tagCfg)));
        } else {
            m_bodyLabel->setText(tr("Summary:"));
            m_bodyPreview->setPlainText(summary->title);
        }
    } else {
        m_bodyLabel->setText(tr("Summary:"));
        m_bodyPreview->setPlainText(summary->title);
    }

    // Quick Traceability & Inline Image Preview
    const auto outgoing = m_ws->index().outgoingLinks(m_artifactId);
    const auto incoming = m_ws->index().incomingLinks(m_artifactId);
    int suspectCount = 0;
    for (const auto& l : outgoing) if (l.suspect) ++suspectCount;
    for (const auto& l : incoming) if (l.suspect) ++suspectCount;
    const auto atts = m_ws->attachmentsForArtifact(m_artifactId);

    m_quickMetricsLabel->setText(
        tr("Outgoing Links: %1  |  Incoming Links: %2  |  Suspect: %3  |  Attachments: %4")
            .arg(outgoing.size()).arg(incoming.size()).arg(suspectCount).arg(atts.size()));

    for (const auto& a : atts) {
        const QString abs = m_ws->repo().resolveAttachmentAbsPath(m_projectRelPath, a);
        if (isImageAttachment(abs) && QFileInfo::exists(abs)) {
            QPixmap pix(abs);
            if (!pix.isNull()) {
                m_thumbPreview->setPixmap(pix.scaled(260, 150, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                m_thumbPreview->setVisible(true);
                break;
            }
        }
    }
}

void ArtifactInspectorDock::refresh() {
    m_outgoingTable->setRowCount(0);
    m_incomingTable->setRowCount(0);
    m_attachmentsTable->setRowCount(0);

    if (!m_ws || !m_ws->isOpen() || m_artifactId.isEmpty()) {
        m_headerIcon->clear();
        m_headerLabel->setText(tr("No artifact selected"));
        m_valId->setText(QStringLiteral("—"));
        m_valType->setText(QStringLiteral("—"));
        m_valProject->setText(QStringLiteral("—"));
        m_valStatus->setText(QStringLiteral("—"));
        m_valVersion->setText(QStringLiteral("—"));
        m_valPriority->setText(QStringLiteral("—"));
        m_valOwner->setText(QStringLiteral("—"));
        clearDynamicDetailRows();
        m_bodyPreview->setPlainText(tr("Select any Requirement, Work Item, Test Case, or Failure Mode to inspect its details."));
        m_quickMetricsLabel->setText(tr("No artifact selected."));
        m_thumbPreview->setVisible(false);
        return;
    }

    const auto summary = m_ws->index().findArtifact(m_artifactId);
    if (!summary) {
        m_headerLabel->setText(m_artifactId);
        return;
    }
    m_projectRelPath = summary->projectPath;
    populateStructuredSummary();

    auto statusBadge = [this](const IndexedLinkRecord& r) -> QString {
        if (r.broken) return tr("BROKEN (Not Found)");
        if (r.suspect) {
            if (!r.recordedVersion.isEmpty() && !r.currentTargetVersion.isEmpty() &&
                r.recordedVersion != r.currentTargetVersion) {
                return tr("SUSPECT (v%1 → v%2)").arg(r.recordedVersion, r.currentTargetVersion);
            }
            return tr("SUSPECT (Modified)");
        }
        return tr("OK");
    };

    auto linkDiagnosisTooltip = [this](const IndexedLinkRecord& r, bool isOutgoing) -> QString {
        const QString srcProj = m_ws->projectDisplayLabel(r.sourceProject);
        const QString tgtProj = r.broken ? QString() : m_ws->projectDisplayLabel(r.targetProject);
        const QString srcDisp = formatArtifactDisplayId(r.sourceId, r.sourceType, srcProj, r.sourceProject);
        const QString tgtDisp = formatArtifactDisplayId(r.targetId, r.targetType, tgtProj, r.targetProject);
        if (r.broken) {
            return tr("Broken Link: Target '%1' does not exist in this workspace (it may have been deleted or renamed). Remove or recreate this link.")
                .arg(tgtDisp);
        }
        if (r.suspect) {
            const QString verDetail = (!r.recordedVersion.isEmpty() && !r.currentTargetVersion.isEmpty() &&
                                       r.recordedVersion != r.currentTargetVersion)
                ? tr("version changed from v%1 to v%2").arg(r.recordedVersion, r.currentTargetVersion)
                : tr("content was modified since the link was last verified");
            if (isOutgoing) {
                return tr("Suspect Outgoing Link: Target '%1' %2.\nCheck if '%3' is still valid, then select this row and click 'Clear Suspect'.")
                    .arg(tgtDisp, verDetail, srcDisp);
            }
            return tr("Suspect Incoming Link: This item ('%1') %2.\nReview dependent item '%3' (%4), then select this row and click 'Clear Suspect'.")
                .arg(tgtDisp, verDetail, srcDisp, r.relation);
        }
        return tr("Link is healthy and synchronized with target version v%1.").arg(r.currentTargetVersion);
    };

    styleCompactTable(m_outgoingTable);
    styleCompactTable(m_incomingTable);
    styleCompactTable(m_attachmentsTable);

    QStringList issueBullets;
    int suspectCount = 0;
    int brokenCount = 0;

    const auto outgoing = m_ws->index().outgoingLinks(m_artifactId);
    m_outgoingTable->setRowCount(outgoing.size());
    for (int i = 0; i < outgoing.size(); ++i) {
        const auto& r = outgoing[i];
        const QString tip = linkDiagnosisTooltip(r, true);
        const QString tgtProj = r.broken ? QString() : m_ws->projectDisplayLabel(r.targetProject);
        const QString tgtDisp = formatArtifactDisplayId(r.targetId, r.targetType, tgtProj, r.targetProject);
        auto* c0 = new QTableWidgetItem(r.relation); c0->setToolTip(tip);
        auto* c1 = new QTableWidgetItem(tgtDisp); c1->setData(Qt::UserRole, r.targetId); c1->setToolTip(tip);
        auto* c2 = new QTableWidgetItem(r.targetTitle.isEmpty() && r.broken ? tr("(Missing target)") : r.targetTitle); c2->setToolTip(tip);
        m_outgoingTable->setItem(i, 0, c0);
        m_outgoingTable->setItem(i, 1, c1);
        m_outgoingTable->setItem(i, 2, c2);
        auto* stItem = new QTableWidgetItem(statusBadge(r));
        stItem->setData(Qt::UserRole, r.suspect);
        stItem->setToolTip(tip);
        if (r.broken) {
            ++brokenCount;
            issueBullets << tr("• <b>Broken</b>: Outgoing <code>%1 → %2</code> — target not found (deleted/renamed).")
                                .arg(r.relation.toHtmlEscaped(), tgtDisp.toHtmlEscaped());
        } else if (r.suspect) {
            ++suspectCount;
            const QString vChange = (r.recordedVersion != r.currentTargetVersion && !r.currentTargetVersion.isEmpty())
                ? tr("v%1 → v%2").arg(r.recordedVersion, r.currentTargetVersion)
                : tr("content modified");
            issueBullets << tr("• <b>Suspect</b>: Outgoing <code>%1 → %2</code> — target changed (%3).")
                                .arg(r.relation.toHtmlEscaped(), tgtDisp.toHtmlEscaped(), vChange.toHtmlEscaped());
        }
        m_outgoingTable->setItem(i, 3, stItem);
    }

    const auto incoming = m_ws->index().incomingLinks(m_artifactId);
    m_incomingTable->setRowCount(incoming.size());
    for (int i = 0; i < incoming.size(); ++i) {
        const auto& r = incoming[i];
        const QString tip = linkDiagnosisTooltip(r, false);
        const QString srcProj = m_ws->projectDisplayLabel(r.sourceProject);
        const QString srcDisp = formatArtifactDisplayId(r.sourceId, r.sourceType, srcProj, r.sourceProject);
        auto* c0 = new QTableWidgetItem(srcDisp); c0->setData(Qt::UserRole, r.sourceId); c0->setToolTip(tip);
        auto* c1 = new QTableWidgetItem(r.relation); c1->setToolTip(tip);
        auto* c2 = new QTableWidgetItem(r.sourceTitle); c2->setToolTip(tip);
        m_incomingTable->setItem(i, 0, c0);
        m_incomingTable->setItem(i, 1, c1);
        m_incomingTable->setItem(i, 2, c2);
        auto* stItem = new QTableWidgetItem(statusBadge(r));
        stItem->setData(Qt::UserRole, r.suspect);
        stItem->setToolTip(tip);
        if (r.broken) {
            ++brokenCount;
        } else if (r.suspect) {
            ++suspectCount;
            const QString vChange = (r.recordedVersion != r.currentTargetVersion && !r.currentTargetVersion.isEmpty())
                ? tr("v%1 → v%2").arg(r.recordedVersion, r.currentTargetVersion)
                : tr("content modified");
            issueBullets << tr("• <b>Suspect</b>: Incoming <code>%1 (%2)</code> — this item changed (%3); review %1.")
                                .arg(srcDisp.toHtmlEscaped(), r.relation.toHtmlEscaped(), vChange.toHtmlEscaped());
        }
        m_incomingTable->setItem(i, 3, stItem);
    }

    const int totalIssues = suspectCount + brokenCount;
    if (totalIssues > 0) {
        m_tabs->setTabText(1, tr("Traceability (⚠ %1)").arg(totalIssues));
        m_tabs->setTabIcon(1, IconProvider::suspectLink());
        if (AppSettings::traceShowDiagnosticBanner()) {
            m_traceAlertBanner->setText(
                QStringLiteral("<b>%1</b><br>%2<br><i>%3</i>")
                    .arg(tr("Traceability Issues Detected (%1):").arg(totalIssues),
                         issueBullets.join(QStringLiteral("<br>")),
                         tr("Select a highlighted row below and click 'Clear Suspect' after reviewing, or 'Remove' for broken links.")));
            m_traceAlertBanner->setVisible(true);
        } else {
            m_traceAlertBanner->setVisible(false);
        }
    } else {
        m_tabs->setTabText(1, tr("Traceability"));
        m_tabs->setTabIcon(1, IconProvider::link());
        m_traceAlertBanner->setVisible(false);
    }

    const auto atts = m_ws->attachmentsForArtifact(m_artifactId);
    m_attachmentsTable->setRowCount(atts.size());
    for (int i = 0; i < atts.size(); ++i) {
        const auto& a = atts[i];
        auto* nameItem = new QTableWidgetItem(IconProvider::attachment(), a.name);
        nameItem->setData(Qt::UserRole, a.id);
        m_attachmentsTable->setItem(i, 0, nameItem);
        m_attachmentsTable->setItem(i, 1, new QTableWidgetItem(a.mode));
        m_attachmentsTable->setItem(i, 2, new QTableWidgetItem(a.path));
        m_attachmentsTable->setItem(i, 3, new QTableWidgetItem(a.description));
    }
}

void ArtifactInspectorDock::onAddLink() {
    if (!m_ws || m_artifactId.isEmpty()) return;
    const auto srcSum = m_ws->index().findArtifact(m_artifactId);
    if (!srcSum) return;
    const ArtifactType srcType = srcSum->type;

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Add Traceability Link"));
    dlg.resize(560, 440);
    auto* lay = new QVBoxLayout(&dlg);

    auto* form = new QFormLayout();
    auto* relCombo = new QComboBox(&dlg);
    relCombo->addItems(allowedLinkRelationsFor(srcType));
    auto* ruleLabel = new QLabel(&dlg);
    ruleLabel->setWordWrap(true);
    auto* searchEdit = new QLineEdit(&dlg);
    searchEdit->setPlaceholderText(tr("Filter valid targets by ID, title, or subsystem..."));
    form->addRow(tr("Relation:"), relCombo);
    form->addRow(tr("Allowed Targets:"), ruleLabel);
    form->addRow(tr("Search Target:"), searchEdit);
    lay->addLayout(form);

    auto* list = new QListWidget(&dlg);
    lay->addWidget(list);

    auto populate = [&]() {
        list->clear();
        const QString rel = relCombo->currentText();
        const QString q = searchEdit->text().trimmed();
        const QList<ArtifactType> allowed = allowedTargetTypesFor(srcType, rel);

        QStringList allowedNames;
        for (ArtifactType t : allowed) allowedNames.append(artifactTypeDisplayName(t));
        ruleLabel->setText(allowedNames.join(QStringLiteral(", ")));

        const auto items = q.isEmpty() ? m_ws->index().allArtifacts() : m_ws->index().searchArtifacts(q, 120);
        for (const auto& a : items) {
            if (a.id == m_artifactId || !allowed.contains(a.type)) continue;
            const QString projLabel = m_ws->projectDisplayLabel(a.projectPath);
            const QString dispId = formatArtifactDisplayId(a.id, a.type, projLabel, a.projectPath);
            auto* it = new QListWidgetItem(
                IconProvider::artifactType(a.type, a.subType),
                QStringLiteral("[%1] %2 — %3").arg(artifactTypeDisplayName(a.type), dispId, a.title), list);
            it->setData(Qt::UserRole, a.id);
        }
    };
    populate();
    connect(relCombo, &QComboBox::currentTextChanged, &dlg, [&](const QString&) { populate(); });
    connect(searchEdit, &QLineEdit::textChanged, &dlg, [&](const QString&) { populate(); });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    lay->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() == QDialog::Accepted && list->currentItem()) {
        const QString targetId = list->currentItem()->data(Qt::UserRole).toString();
        m_ws->addLink(m_artifactId, targetId, relCombo->currentText());
        refresh();
    }
}

void ArtifactInspectorDock::onRemoveSelectedLink() {
    if (!m_ws || m_artifactId.isEmpty()) return;
    const int row = m_outgoingTable->currentRow();
    if (row < 0) return;
    const QString rel = m_outgoingTable->item(row, 0)->text();
    const QString rawTarget = m_outgoingTable->item(row, 1)->data(Qt::UserRole).toString();
    const QString targetId = rawTarget.isEmpty() ? m_outgoingTable->item(row, 1)->text() : rawTarget;
    m_ws->removeLink(m_artifactId, targetId, rel);
    refresh();
}

void ArtifactInspectorDock::onClearSelectedSuspect() {
    if (!m_ws || m_artifactId.isEmpty()) return;

    const int outRow = m_outgoingTable->currentRow();
    if (outRow >= 0 && m_outgoingTable->item(outRow, 3)->data(Qt::UserRole).toBool()) {
        const QString rel = m_outgoingTable->item(outRow, 0)->text();
        const QString rawTarget = m_outgoingTable->item(outRow, 1)->data(Qt::UserRole).toString();
        const QString targetId = rawTarget.isEmpty() ? m_outgoingTable->item(outRow, 1)->text() : rawTarget;
        const QString reviewer = QInputDialog::getText(this, tr("Clear Suspect Link"),
                                                       tr("Impact review owner:"),
                                                       QLineEdit::Normal, tr("Engineer"));
        if (!reviewer.isEmpty()) {
            m_ws->clearSuspectLink(m_artifactId, targetId, rel, reviewer);
            refresh();
        }
        return;
    }

    const int inRow = m_incomingTable->currentRow();
    if (inRow >= 0 && m_incomingTable->item(inRow, 3)->data(Qt::UserRole).toBool()) {
        const QString rawSource = m_incomingTable->item(inRow, 0)->data(Qt::UserRole).toString();
        const QString sourceId = rawSource.isEmpty() ? m_incomingTable->item(inRow, 0)->text() : rawSource;
        const QString rel = m_incomingTable->item(inRow, 1)->text();
        const QString reviewer = QInputDialog::getText(this, tr("Clear Suspect Link"),
                                                       tr("Impact review owner:"),
                                                       QLineEdit::Normal, tr("Engineer"));
        if (!reviewer.isEmpty()) {
            m_ws->clearSuspectLink(sourceId, m_artifactId, rel, reviewer);
            refresh();
        }
        return;
    }

    QMessageBox::information(this, tr("Suspect Links"),
                             tr("Select a link marked as SUSPECT in the tables above."));
}

void ArtifactInspectorDock::onAttachFile(bool managedCopy) {
    if (!m_ws || m_artifactId.isEmpty()) return;
    const QString file = QFileDialog::getOpenFileName(
        this,
        managedCopy ? tr("Select File to Copy into Project")
                    : tr("Select Existing File to Reference"),
        m_ws->workspaceRoot());
    if (file.isEmpty()) return;

    const QString desc = QInputDialog::getText(this, tr("Attachment Description"),
                                               tr("Description (optional):"));
    m_ws->attachFileToArtifact(m_artifactId, file, managedCopy, desc);
    refresh();
}

void ArtifactInspectorDock::onOpenSelectedAttachment() {
    if (!m_ws || m_artifactId.isEmpty()) return;
    const int row = m_attachmentsTable->currentRow();
    if (row < 0) return;
    const QString attId = m_attachmentsTable->item(row, 0)->data(Qt::UserRole).toString();
    for (const auto& a : m_ws->attachmentsForArtifact(m_artifactId)) {
        if (a.id == attId) {
            const QString absPath = m_ws->repo().resolveAttachmentAbsPath(m_projectRelPath, a);
            QDesktopServices::openUrl(QUrl::fromLocalFile(absPath));
            return;
        }
    }
}

void ArtifactInspectorDock::onRemoveSelectedAttachment() {
    if (!m_ws || m_artifactId.isEmpty()) return;
    const int row = m_attachmentsTable->currentRow();
    if (row < 0) return;
    const QString attId = m_attachmentsTable->item(row, 0)->data(Qt::UserRole).toString();
    m_ws->removeAttachmentFromArtifact(m_artifactId, attId);
    refresh();
}

} // namespace plm
