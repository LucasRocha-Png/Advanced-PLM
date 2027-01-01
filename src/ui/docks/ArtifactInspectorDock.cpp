#include "ui/docks/ArtifactInspectorDock.h"
#include "core/model/ArtifactSchema.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"
#include "core/service/SprintMetricsService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagRenderer.h"
#include "ui/docks/WorkbenchDockTitleBar.h"

#include <QComboBox>
#include <QDate>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {

QLabel* makeValueLabel(QWidget* parent, bool bold = false) {
    auto* lbl = new QLabel(QStringLiteral("—"), parent);
    lbl->setWordWrap(true);
    lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (bold) {
        lbl->setFont(AppSettings::makeBoldFont(lbl->font()));
    }
    return lbl;
}

bool isImageAttachment(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("png") || ext == QLatin1String("jpg") ||
           ext == QLatin1String("jpeg") || ext == QLatin1String("bmp") || ext == QLatin1String("webp");
}

QString formatVersionStr(const QString& v) {
    if (v.isEmpty()) return QStringLiteral("—");
    return v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? v : QStringLiteral("v%1").arg(v);
}

bool isOverdueIsoDate(const QString& isoDate) {
    if (isoDate.trimmed().isEmpty()) return false;
    const QDate d = QDate::fromString(isoDate.left(10), Qt::ISODate);
    return d.isValid() && d < QDate::currentDate();
}

class FlexibleInspectorStack : public QStackedWidget {
public:
    using QStackedWidget::QStackedWidget;
    QSize minimumSizeHint() const override { return QSize(160, 80); }
    QSize sizeHint() const override { return QSize(320, 480); }
};
} // namespace

ArtifactInspectorDock::ArtifactInspectorDock(WorkspaceService* workspace, QWidget* parent)
    : QDockWidget(tr("Artifact Inspector"), parent),
      m_ws(workspace) {
    setObjectName(QStringLiteral("ArtifactInspectorDock"));
    installWorkbenchDockTitleBar(this, Qt::RightDockWidgetArea);
    setMinimumSize(180, 100);

    m_stateStack = new FlexibleInspectorStack(this);
    m_stateStack->setObjectName(QStringLiteral("InspectorStateStack"));
    m_stateStack->setMinimumSize(160, 80);

    auto* page0 = new QWidget(m_stateStack);
    page0->setObjectName(QStringLiteral("InspectorContextPage"));
    buildPageContextState(page0);
    m_stateStack->addWidget(page0);

    auto* page1 = new QWidget(m_stateStack);
    page1->setObjectName(QStringLiteral("InspectorArtifactPage"));
    buildArtifactState(page1);
    m_stateStack->addWidget(page1);

    auto* page2 = new QWidget(m_stateStack);
    page2->setObjectName(QStringLiteral("InspectorEdgePage"));
    buildEdgeState(page2);
    m_stateStack->addWidget(page2);

    m_stateStack->setCurrentIndex(StatePageContext);
    setWidget(m_stateStack);
}

int ArtifactInspectorDock::currentStateIndex() const {
    return m_stateStack ? m_stateStack->currentIndex() : StatePageContext;
}

// ============================================================================
// State 0: Minimalist, Spacious Page Summary
// ============================================================================
void ArtifactInspectorDock::buildPageContextState(QWidget* parent) {
    auto* outerLay = new QVBoxLayout(parent);
    outerLay->setContentsMargins(6, 6, 6, 6);
    outerLay->setSpacing(6);

    auto* hdrRow = new QHBoxLayout();
    hdrRow->setSpacing(6);
    m_ctxHeaderIcon = new QLabel(parent);
    m_ctxHeaderIcon->setFixedSize(18, 18);
    m_ctxHeaderLabel = new QLabel(tr("Page Overview"), parent);
    m_ctxHeaderLabel->setObjectName(QStringLiteral("InspectorContextHeaderLabel"));
    m_ctxHeaderLabel->setFont(AppSettings::makeBoldFont(m_ctxHeaderLabel->font()));
    m_ctxHeaderLabel->setWordWrap(true);
    hdrRow->addWidget(m_ctxHeaderIcon);
    hdrRow->addWidget(m_ctxHeaderLabel, 1);
    outerLay->addLayout(hdrRow);

    auto* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* content = new QWidget(scroll);
    auto* contentLay = new QVBoxLayout(content);
    contentLay->setContentsMargins(4, 4, 4, 4);
    contentLay->setSpacing(8);

    auto* overviewBox = new QGroupBox(tr("Page Overview"), content);
    overviewBox->setObjectName(QStringLiteral("InspectorPageOverviewBox"));
    m_ctxForm = new QFormLayout(overviewBox);
    m_ctxForm->setObjectName(QStringLiteral("InspectorContextForm"));
    m_ctxForm->setSpacing(6);
    m_ctxForm->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    contentLay->addWidget(overviewBox);

    // Discreet Wiki-only references & backlinks box (hidden when empty or on other modules)
    m_ctxWikiLinksBox = new QGroupBox(tr("References && Backlinks"), content);
    m_ctxWikiLinksBox->setObjectName(QStringLiteral("InspectorWikiLinksBox"));
    auto* wikiLinksLay = new QVBoxLayout(m_ctxWikiLinksBox);
    wikiLinksLay->setContentsMargins(6, 6, 6, 6);
    m_ctxWikiLinksList = new QListWidget(m_ctxWikiLinksBox);
    m_ctxWikiLinksList->setObjectName(QStringLiteral("InspectorWikiLinksList"));
    m_ctxWikiLinksList->setAlternatingRowColors(true);
    m_ctxWikiLinksList->setMaximumHeight(180);
    wikiLinksLay->addWidget(m_ctxWikiLinksList);
    m_ctxWikiLinksBox->setVisible(false);
    contentLay->addWidget(m_ctxWikiLinksBox);

    auto* hintLbl = new QLabel(
        tr("Select an item to view its overview. Press Esc to return here."),
        content);
    hintLbl->setObjectName(QStringLiteral("InspectorContextHintLabel"));
    hintLbl->setWordWrap(true);
    hintLbl->setForegroundRole(QPalette::PlaceholderText);
    contentLay->addWidget(hintLbl);

    contentLay->addStretch(1);
    scroll->setWidget(content);
    outerLay->addWidget(scroll, 1);

    connect(m_ctxWikiLinksList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const QString id = item->data(Qt::UserRole).toString();
        if (!id.isEmpty()) emit navigateToArtifact(id);
    });

    ArtifactContextMenuEngine::attachToList(
        m_ctxWikiLinksList, this, m_ws,
        [](QListWidgetItem* item) {
            return item ? item->data(Qt::UserRole).toString() : QString();
        },
        ArtifactMenuSource::InspectorDock,
        [this](ArtifactMenuRequest& req, QListWidgetItem*) {
            req.onMutated = [this](const QString&) { refresh(); };
        });
}

// ============================================================================
// State 1: Clean Read-Only Artifact Overview
// ============================================================================
void ArtifactInspectorDock::buildArtifactState(QWidget* parent) {
    auto* rootLay = new QVBoxLayout(parent);
    rootLay->setContentsMargins(6, 6, 6, 6);
    rootLay->setSpacing(6);

    // Header: Type Icon + Bold ID & Title + Edit button
    auto* hdrRow = new QHBoxLayout();
    hdrRow->setSpacing(6);
    m_headerIcon = new QLabel(parent);
    m_headerIcon->setFixedSize(18, 18);
    m_headerLabel = new QLabel(tr("No artifact selected"), parent);
    m_headerLabel->setObjectName(QStringLiteral("InspectorArtifactHeaderLabel"));
    m_headerLabel->setFont(AppSettings::makeBoldFont(m_headerLabel->font()));
    m_headerLabel->setWordWrap(true);
    m_btnEdit = new QPushButton(IconProvider::editPage(), tr("Edit"), parent);
    m_btnEdit->setObjectName(QStringLiteral("InspectorEditBtn"));
    m_btnEdit->setToolTip(tr("Open full editor tab for this artifact"));
    hdrRow->addWidget(m_headerIcon);
    hdrRow->addWidget(m_headerLabel, 1);
    hdrRow->addWidget(m_btnEdit);
    rootLay->addLayout(hdrRow);

    m_tabs = new QTabWidget(parent);
    m_tabs->setObjectName(QStringLiteral("InspectorArtifactTabs"));
    rootLay->addWidget(m_tabs, 1);

    // -----------------------------------------------------------------------
    // Tab 0: Structured Summary (Read-Only Native QGroupBoxes & QFormLayouts)
    // -----------------------------------------------------------------------
    auto* scroll = new QScrollArea(m_tabs);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* sumContent = new QWidget(scroll);
    auto* sumLay = new QVBoxLayout(sumContent);
    sumLay->setContentsMargins(4, 4, 4, 4);
    sumLay->setSpacing(8);

    // Group 1: Identification & Status (clean read-only QLabels)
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

    m_bodyLabel = new QLabel(tr("Preview:"), detBox);
    m_bodyLabel->setFont(AppSettings::makeBoldFont(m_bodyLabel->font()));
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
    // Tab 1 (Contextual): Test Steps / Test Cases / Step Results
    // -----------------------------------------------------------------------
    auto* stepsTab = new QWidget(m_tabs);
    auto* stepsTabLay = new QVBoxLayout(stepsTab);
    stepsTabLay->setContentsMargins(6, 6, 6, 6);
    stepsTabLay->setSpacing(6);

    m_testStepsBox = new QGroupBox(tr("Test Steps"), stepsTab);
    m_testStepsBox->setObjectName(QStringLiteral("InspectorTestStepsBox"));
    auto* stepsLay = new QVBoxLayout(m_testStepsBox);
    stepsLay->setContentsMargins(6, 6, 6, 6);
    stepsLay->setSpacing(4);
    m_testStepsTable = new QTableWidget(0, 3, m_testStepsBox);
    m_testStepsTable->setObjectName(QStringLiteral("InspectorTestStepsTable"));
    m_testStepsTable->setHorizontalHeaderLabels({tr("#"), tr("Action"), tr("Expected Result")});
    styleCompactTable(m_testStepsTable);
    m_testStepsTable->verticalHeader()->setVisible(false);
    m_testStepsTable->setWordWrap(true);
    m_testStepsTable->setTextElideMode(Qt::ElideNone);
    m_testStepsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_testStepsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_testStepsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_testStepsTable->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_testStepsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_testStepsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_testStepsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    connect(m_testStepsTable->horizontalHeader(), &QHeaderView::sectionResized, this,
            [this](int, int, int) { fitTestStepsTableHeight(); });
    connect(m_testStepsTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (!m_testStepsTable || row < 0 || !m_testStepsTable->item(row, 1)) return;
        const QString navId = m_testStepsTable->item(row, 1)->data(Qt::UserRole).toString();
        if (!navId.isEmpty()) emit navigateToArtifact(navId);
    });
    stepsLay->addWidget(m_testStepsTable, 1);
    stepsTabLay->addWidget(m_testStepsBox, 1);
    m_testStepsTabIdx = m_tabs->addTab(stepsTab, IconProvider::tests(), tr("Test Steps"));
    m_tabs->setTabVisible(m_testStepsTabIdx, false);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int idx) {
        if (idx == m_testStepsTabIdx) {
            QTimer::singleShot(0, this, &ArtifactInspectorDock::fitTestStepsTableHeight);
        }
    });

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

    /* Read-only inspector: artifact-mutating link buttons commented out
    auto* linkBtnRow = new QHBoxLayout();
    auto* btnAddLink = new QPushButton(IconProvider::add(), tr("Link"), linksTab);
    auto* btnRemLink = new QPushButton(IconProvider::del(), tr("Remove"), linksTab);
    auto* btnClearSuspect = new QPushButton(IconProvider::tests(), tr("Clear Suspect"), linksTab);
    btnClearSuspect->setToolTip(tr("Confirm impact review and clear the Suspect Link flag"));
    linkBtnRow->addWidget(btnAddLink);
    linkBtnRow->addWidget(btnRemLink);
    linkBtnRow->addWidget(btnClearSuspect);
    linksLay->addLayout(linkBtnRow);
    */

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

    m_traceTabIdx = m_tabs->addTab(linksTab, IconProvider::link(), tr("Traceability"));

    // -----------------------------------------------------------------------
    // Tab 2: Attachments
    // -----------------------------------------------------------------------
    auto* attTab = new QWidget(m_tabs);
    auto* attLay = new QVBoxLayout(attTab);

    auto* attBtnRow = new QHBoxLayout();
    // Read-only inspector: mutating attachment buttons commented out
    // auto* btnCopyAtt = new QPushButton(IconProvider::attachment(), tr("Attach"), attTab);
    // auto* btnRefAtt = new QPushButton(IconProvider::link(), tr("Reference"), attTab);
    auto* btnOpenAtt = new QPushButton(tr("Open"), attTab);
    // auto* btnRemAtt = new QPushButton(IconProvider::del(), tr("Remove"), attTab);
    // attBtnRow->addWidget(btnCopyAtt);
    // attBtnRow->addWidget(btnRefAtt);
    attBtnRow->addWidget(btnOpenAtt);
    attBtnRow->addStretch();
    // attBtnRow->addWidget(btnRemAtt);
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

    connect(m_btnEdit, &QPushButton::clicked, this, [this]() {
        if (!m_artifactId.isEmpty()) emit requestOpenArtifactEditor(m_artifactId);
    });
    // Read-only inspector: mutating signal connections commented out
    // connect(btnAddLink, &QPushButton::clicked, this, &ArtifactInspectorDock::onAddLink);
    // connect(btnRemLink, &QPushButton::clicked, this, &ArtifactInspectorDock::onRemoveSelectedLink);
    // connect(btnClearSuspect, &QPushButton::clicked, this, &ArtifactInspectorDock::onClearSelectedSuspect);
    // connect(btnCopyAtt, &QPushButton::clicked, this, [this]() { onAttachFile(true); });
    // connect(btnRefAtt, &QPushButton::clicked, this, [this]() { onAttachFile(false); });
    connect(btnOpenAtt, &QPushButton::clicked, this, &ArtifactInspectorDock::onOpenSelectedAttachment);
    // connect(btnRemAtt, &QPushButton::clicked, this, &ArtifactInspectorDock::onRemoveSelectedAttachment);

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

    ArtifactContextMenuEngine::attachToTable(
        m_outgoingTable, this, m_ws,
        [this](int row) -> QString {
            if (row < 0 || !m_outgoingTable) return {};
            if (auto* item = m_outgoingTable->item(row, 1)) {
                const QString rawId = item->data(Qt::UserRole).toString();
                return rawId.isEmpty() ? item->text() : rawId;
            }
            return {};
        },
        ArtifactMenuSource::InspectorDock,
        [this](ArtifactMenuRequest& req, int row) {
            req.onMutated = [this](const QString&) { refresh(); };
            if (row < 0 || !m_outgoingTable) return;

            auto* relItem = m_outgoingTable->item(row, 0);
            auto* tgtItem = m_outgoingTable->item(row, 1);
            auto* titleItem = m_outgoingTable->item(row, 2);
            auto* stItem = m_outgoingTable->item(row, 3);
            if (titleItem) req.fallbackTitle = titleItem->text();

            const QString rel = relItem ? relItem->text() : QString();
            const QString rawTgt = tgtItem ? tgtItem->data(Qt::UserRole).toString() : QString();
            const QString targetId = !rawTgt.isEmpty() ? rawTgt : (tgtItem ? tgtItem->text() : QString());
            const bool isSuspect = stItem && stItem->data(Qt::UserRole).toBool();
            const bool isBroken = stItem && stItem->data(Qt::UserRole + 1).toBool();

            if (!m_artifactId.isEmpty() && !targetId.isEmpty() && !rel.isEmpty()) {
                if (isSuspect && !isBroken) {
                    req.forceSuspectAction = true;
                    ExtraMenuAction reviewAct;
                    reviewAct.objectName = QStringLiteral("ctx.inspector.reviewSuspect");
                    reviewAct.text = tr("Mark Suspect Link Reviewed");
                    reviewAct.icon = IconProvider::suspectLink();
                    reviewAct.triggered = [this, srcId = m_artifactId, targetId, rel]() {
                        if (!m_ws || !m_ws->isOpen()) return;
                        const QString reviewer = AppSettings::userName();
                        m_ws->clearSuspectLink(srcId, targetId, rel,
                                               reviewer.isEmpty() ? QStringLiteral("Reviewer") : reviewer);
                        refresh();
                    };
                    req.secondaryActions.append(reviewAct);
                }

                ExtraMenuAction remAct;
                remAct.objectName = QStringLiteral("ctx.inspector.removeOutgoingLink");
                remAct.text = tr("Remove Outgoing Link");
                remAct.icon = IconProvider::del();
                remAct.separatorBefore = (isSuspect && !isBroken);
                remAct.triggered = [this, srcId = m_artifactId, targetId, rel]() {
                    if (!m_ws || !m_ws->isOpen()) return;
                    m_ws->removeLink(srcId, targetId, rel);
                    refresh();
                };
                req.secondaryActions.append(remAct);
            }
        });

    ArtifactContextMenuEngine::attachToTable(
        m_incomingTable, this, m_ws,
        [this](int row) -> QString {
            if (row < 0 || !m_incomingTable) return {};
            if (auto* item = m_incomingTable->item(row, 0)) {
                const QString rawId = item->data(Qt::UserRole).toString();
                return rawId.isEmpty() ? item->text() : rawId;
            }
            return {};
        },
        ArtifactMenuSource::InspectorDock,
        [this](ArtifactMenuRequest& req, int row) {
            req.onMutated = [this](const QString&) { refresh(); };
            if (row < 0 || !m_incomingTable) return;

            if (auto* titleItem = m_incomingTable->item(row, 2)) {
                req.fallbackTitle = titleItem->text();
            }
            if (auto* stItem = m_incomingTable->item(row, 3)) {
                if (stItem->data(Qt::UserRole).toBool() && !stItem->data(Qt::UserRole + 1).toBool()) {
                    req.forceSuspectAction = true;
                }
            }
        });
    connect(m_attachmentsTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        onOpenSelectedAttachment();
    });
}

// ============================================================================
// State 2: Lightweight Traceability Edge Inspection
// ============================================================================
void ArtifactInspectorDock::buildEdgeState(QWidget* parent) {
    auto* lay = new QVBoxLayout(parent);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    auto* hdrRow = new QHBoxLayout();
    hdrRow->setSpacing(6);
    auto* iconLbl = new QLabel(parent);
    iconLbl->setFixedSize(18, 18);
    iconLbl->setPixmap(IconProvider::link().pixmap(16, 16));
    auto* titleLbl = new QLabel(tr("Traceability Link"), parent);
    titleLbl->setFont(AppSettings::makeBoldFont(titleLbl->font()));
    auto* btnBack = new QPushButton(tr("Back"), parent);
    btnBack->setToolTip(tr("Return to Page Overview"));
    hdrRow->addWidget(iconLbl);
    hdrRow->addWidget(titleLbl, 1);
    hdrRow->addWidget(btnBack);
    lay->addLayout(hdrRow);

    auto* edgeBox = new QGroupBox(tr("Edge Overview"), parent);
    edgeBox->setObjectName(QStringLiteral("InspectorEdgeOverviewBox"));
    auto* edgeForm = new QFormLayout(edgeBox);
    edgeForm->setSpacing(5);
    edgeForm->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    m_edgeSourceVal = makeValueLabel(edgeBox, true);
    m_edgeRelationVal = makeValueLabel(edgeBox);
    m_edgeTargetVal = makeValueLabel(edgeBox, true);
    m_edgeStatusVal = makeValueLabel(edgeBox);
    edgeForm->addRow(tr("Source:"), m_edgeSourceVal);
    edgeForm->addRow(tr("Relation:"), m_edgeRelationVal);
    edgeForm->addRow(tr("Target:"), m_edgeTargetVal);
    edgeForm->addRow(tr("Status:"), m_edgeStatusVal);
    lay->addWidget(edgeBox);

    m_edgeDiffWidget = new HistoryDiffWidget(parent);
    m_edgeDiffWidget->setObjectName(QStringLiteral("InspectorEdgeDiffWidget"));
    m_edgeDiffWidget->setShowReviewActions(false);
    lay->addWidget(m_edgeDiffWidget, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(6);
    m_btnEdgeOpenSource = new QPushButton(tr("Open Source"), parent);
    m_btnEdgeOpenTarget = new QPushButton(tr("Open Target"), parent);
    btnRow->addWidget(m_btnEdgeOpenSource);
    btnRow->addWidget(m_btnEdgeOpenTarget);
    lay->addLayout(btnRow);

    /* Read-only inspector: mutating Mark Reviewed button commented out
    m_btnEdgeMarkReviewed = new QPushButton(IconProvider::tests(), tr("Mark Reviewed"), parent);
    m_btnEdgeMarkReviewed->setObjectName(QStringLiteral("InspectorMarkEdgeReviewedBtn"));
    lay->addWidget(m_btnEdgeMarkReviewed);
    */

    connect(btnBack, &QPushButton::clicked, this, &ArtifactInspectorDock::clearSelection);
    connect(m_btnEdgeOpenSource, &QPushButton::clicked, this, [this]() {
        if (m_hasSelectedEdge && !m_selectedEdge.sourceId.isEmpty()) {
            emit navigateToArtifact(m_selectedEdge.sourceId);
        }
    });
    connect(m_btnEdgeOpenTarget, &QPushButton::clicked, this, [this]() {
        if (m_hasSelectedEdge && !m_selectedEdge.targetId.isEmpty()) {
            emit navigateToArtifact(m_selectedEdge.targetId);
        }
    });
    // connect(m_btnEdgeMarkReviewed, &QPushButton::clicked, this, &ArtifactInspectorDock::onMarkEdgeReviewed);
}

// ============================================================================
// Public Context & Selection API
// ============================================================================
void ArtifactInspectorDock::setPageContext(const QString& projectPath, ModuleKind module, bool includeSubprojects) {
    m_contextProjectPath = projectPath;
    m_contextModule = module;
    m_contextIncludeSubs = includeSubprojects;
    if (m_stateStack && m_stateStack->currentIndex() == StatePageContext) {
        populatePageContext();
    }
}

void ArtifactInspectorDock::setWikiPageContext(const QString& wikiArtifactId, const QString& pageTitle) {
    m_wikiArtifactId = wikiArtifactId;
    m_wikiPageTitle = pageTitle;
    if (m_contextModule == ModuleKind::Wiki && m_stateStack &&
        m_stateStack->currentIndex() == StatePageContext) {
        populatePageContext();
    }
}

void ArtifactInspectorDock::setCurrentArtifact(const QString& artifactId) {
    m_artifactId = artifactId;
    m_hasSelectedEdge = false;
    refresh();
}

void ArtifactInspectorDock::setSelectedEdge(const IndexedLinkRecord& link) {
    m_selectedEdge = link;
    m_hasSelectedEdge = true;
    m_artifactId.clear();
    populateEdgeState();
    if (m_stateStack) m_stateStack->setCurrentIndex(StateEdge);
}

void ArtifactInspectorDock::clearSelection() {
    m_artifactId.clear();
    m_hasSelectedEdge = false;
    if (m_stateStack) m_stateStack->setCurrentIndex(StatePageContext);
    populatePageContext();
}

// ============================================================================
// State 0: Page Summary Population
// ============================================================================
void ArtifactInspectorDock::clearContextForm() {
    if (m_ctxForm) {
        while (m_ctxForm->rowCount() > 0) {
            m_ctxForm->removeRow(0);
        }
    }
}

void ArtifactInspectorDock::addContextRow(const QString& label, const QString& value, bool bold) {
    if (!m_ctxForm) return;
    auto* lbl = makeValueLabel(m_ctxForm->parentWidget(), bold);
    lbl->setText(value.isEmpty() ? QStringLiteral("—") : value);
    m_ctxForm->addRow(label, lbl);
}

void ArtifactInspectorDock::populatePageContext() {
    clearContextForm();
    if (m_ctxWikiLinksBox) m_ctxWikiLinksBox->setVisible(false);
    if (m_ctxWikiLinksList) m_ctxWikiLinksList->clear();

    if (!m_ws || !m_ws->isOpen()) {
        m_ctxHeaderIcon->clear();
        m_ctxHeaderLabel->setText(tr("No Project Open"));
        addContextRow(tr("Workspace:"), tr("Open or create a project to inspect artifacts."));
        return;
    }

    const ProjectNode* node = m_ws->findProjectNode(m_contextProjectPath);
    if (!node) node = m_ws->rootProject();
    const QString projLabel = m_ws->projectDisplayLabel(m_contextProjectPath);

    switch (m_contextModule) {
    case ModuleKind::ProjectHome: {
        m_ctxHeaderIcon->setPixmap(IconProvider::projectHome().pixmap(16, 16));
        m_ctxHeaderLabel->setText(tr("Project Home"));
        addContextRow(tr("Project:"), node ? node->rawConfig.name : projLabel, true);
        if (node) {
            addContextRow(tr("Methodology:"), projectTemplateDisplayName(node->effectiveConfig.templateName));
        }
        const auto lc = m_ws->repo().loadLifecycleConfig(m_contextProjectPath);
        if (lc && lc->enabled) {
            QString phaseStr = lc->currentPhaseId;
            for (const auto& p : m_ws->repo().loadLifecyclePhases(m_contextProjectPath)) {
                if (p.id == lc->currentPhaseId) {
                    phaseStr = QStringLiteral("%1 — %2").arg(p.code, p.name);
                    break;
                }
            }
            addContextRow(tr("Active Phase:"), phaseStr);
        }
        const int reqs  = m_ws->collectRequirements(m_contextProjectPath, m_contextIncludeSubs).size();
        const int tasks = m_ws->collectWorkItems(m_contextProjectPath, m_contextIncludeSubs).size();
        const int tcs   = m_ws->collectTestCases(m_contextProjectPath, m_contextIncludeSubs).size();
        const int fmeas = m_ws->collectFmeaItems(m_contextProjectPath, m_contextIncludeSubs).size();
        const int mits  = m_ws->collectFmeaMitigations(m_contextProjectPath, m_contextIncludeSubs).size();
        addContextRow(tr("Requirements:"), QString::number(reqs));
        addContextRow(tr("Work / Tests / FMEA:"),
                      tr("%1 items  ·  %2 tests  ·  %3 risks  ·  %4 mitigations").arg(tasks).arg(tcs).arg(fmeas).arg(mits));
        addContextRow(tr("Suspect Links:"), QString::number(m_ws->index().totalSuspectLinkCount()), true);
        break;
    }

    case ModuleKind::Requirements: {
        m_ctxHeaderIcon->setPixmap(IconProvider::requirements().pixmap(16, 16));
        m_ctxHeaderLabel->setText(tr("Requirements"));
        const auto reqs = m_ws->collectRequirements(m_contextProjectPath, m_contextIncludeSubs);
        int total = 0, approved = 0, draft = 0, covered = 0;
        QSet<QString> reqIds;
        for (const auto& r : reqs) {
            if (r.itemKind == QLatin1String("Heading")) continue;
            ++total;
            reqIds.insert(r.id);
            if (r.status == QLatin1String("Approved") || r.status == QLatin1String("Verified") ||
                r.status == QLatin1String("Baselined")) {
                ++approved;
            } else if (r.status == QLatin1String("Draft")) {
                ++draft;
            }
            if (m_ws->index().hasTestCoverage(r.id)) ++covered;
        }
        const int covPct = total > 0 ? (covered * 100) / total : 0;
        int suspect = 0;
        for (const auto& l : m_ws->index().allSuspectLinks()) {
            if (reqIds.contains(l.sourceId) || reqIds.contains(l.targetId)) ++suspect;
        }
        addContextRow(tr("Scope:"), projLabel, true);
        addContextRow(tr("Requirements:"), QString::number(total), true);
        addContextRow(tr("Approved / Draft:"), tr("%1 approved  ·  %2 draft").arg(approved).arg(draft));
        addContextRow(tr("Test Coverage:"), tr("%1% (%2 / %3)").arg(covPct).arg(covered).arg(total));
        addContextRow(tr("Suspect Links:"), QString::number(suspect));
        break;
    }

    case ModuleKind::Tests: {
        m_ctxHeaderIcon->setPixmap(IconProvider::tests().pixmap(16, 16));
        m_ctxHeaderLabel->setText(tr("Tests"));
        const auto cases = m_ws->collectTestCases(m_contextProjectPath, m_contextIncludeSubs);
        const auto plans = m_ws->collectTestPlans(m_contextProjectPath, m_contextIncludeSubs);
        const auto execs = m_ws->collectTestExecutions(m_contextProjectPath, m_contextIncludeSubs);

        QMap<QString, const TestExecution*> latestByCase;
        for (const auto& ex : execs) {
            auto it = latestByCase.find(ex.testCaseId);
            if (it == latestByCase.end() || ex.executedAt >= it.value()->executedAt) {
                latestByCase.insert(ex.testCaseId, &ex);
            }
        }
        int pass = 0, fail = 0, blocked = 0, notRun = 0;
        for (const auto& tc : cases) {
            const auto* ex = latestByCase.value(tc.id, nullptr);
            const QString st = ex ? ex->overallStatus : QStringLiteral("NotRun");
            if (st == QLatin1String("Pass")) ++pass;
            else if (st == QLatin1String("Fail")) ++fail;
            else if (st == QLatin1String("Blocked") || st == QLatin1String("ConditionalPass")) ++blocked;
            else ++notRun;
        }
        const int total = cases.size();
        const int passPct = total > 0 ? (pass * 100) / total : 0;

        addContextRow(tr("Scope:"), projLabel, true);
        addContextRow(tr("Test Cases / Plans:"), tr("%1 cases  ·  %2 plans").arg(total).arg(plans.size()));
        addContextRow(tr("Latest Results:"), tr("%1 pass  ·  %2 fail  ·  %3 blocked").arg(pass).arg(fail).arg(blocked));
        addContextRow(tr("Not Run:"), QString::number(notRun));
        addContextRow(tr("Pass Rate:"), tr("%1%").arg(passPct), true);
        break;
    }

    case ModuleKind::Tasks:
    case ModuleKind::Kanban:
    case ModuleKind::Gantt:
    case ModuleKind::Calendar:
    case ModuleKind::Milestones:
    case ModuleKind::Sprints: {
        QIcon hdrIcon = IconProvider::tasks();
        QString hdrTitle = tr("Tasks");
        switch (m_contextModule) {
        case ModuleKind::Kanban:     hdrIcon = IconProvider::kanban();     hdrTitle = tr("Kanban Board");      break;
        case ModuleKind::Gantt:      hdrIcon = IconProvider::gantt();      hdrTitle = tr("Gantt Timeline");    break;
        case ModuleKind::Calendar:   hdrIcon = IconProvider::calendar();   hdrTitle = tr("Calendar");          break;
        case ModuleKind::Milestones: hdrIcon = IconProvider::milestones(); hdrTitle = tr("Milestones");        break;
        case ModuleKind::Sprints:    hdrIcon = IconProvider::sprint();     hdrTitle = tr("Sprints & Backlog"); break;
        default: break;
        }
        m_ctxHeaderIcon->setPixmap(hdrIcon.pixmap(16, 16));
        m_ctxHeaderLabel->setText(hdrTitle);
        const auto items = m_ws->collectWorkItems(m_contextProjectPath, m_contextIncludeSubs);
        const auto sprints = m_ws->collectSprints(m_contextProjectPath, m_contextIncludeSubs);
        const auto milestones = m_ws->collectMilestones(m_contextProjectPath, m_contextIncludeSubs);

        const Sprint* activeSprint = nullptr;
        for (const auto& sp : sprints) {
            if (sp.status.compare(QStringLiteral("Active"), Qt::CaseInsensitive) == 0) {
                activeSprint = &sp;
                break;
            }
        }
        int openCnt = 0, blockedCnt = 0, doneCnt = 0, overdueCnt = 0;
        for (const auto& w : items) {
            if (SprintMetricsService::isCompletedStatus(w.status)) {
                ++doneCnt;
            } else {
                ++openCnt;
                if (SprintMetricsService::isBlockedStatus(w.status)) ++blockedCnt;
                if (isOverdueIsoDate(w.dueDate)) ++overdueCnt;
            }
        }

        addContextRow(tr("Scope:"), projLabel, true);
        if (activeSprint) {
            const SprintMetrics sm = SprintMetricsService::computeSprintMetrics(*activeSprint, items);
            addContextRow(tr("Active Sprint:"),
                          tr("%1 (%2% — %3/%4 done)")
                              .arg(sm.sprintName)
                              .arg(qRound(sm.completionPercent))
                              .arg(sm.completedItems)
                              .arg(sm.totalItems),
                          true);
        } else {
            addContextRow(tr("Active Sprint:"), tr("None"));
        }
        addContextRow(tr("Work Items / Milestones:"),
                      tr("%1 items  ·  %2 milestones").arg(items.size()).arg(milestones.size()));
        addContextRow(tr("Status:"), tr("%1 open  ·  %2 blocked  ·  %3 done").arg(openCnt).arg(blockedCnt).arg(doneCnt));
        addContextRow(tr("Overdue:"), QString::number(overdueCnt));
        break;
    }

    case ModuleKind::Fmea: {
        m_ctxHeaderIcon->setPixmap(IconProvider::fmea().pixmap(16, 16));
        m_ctxHeaderLabel->setText(tr("FMEA"));
        const auto fmeas = m_ws->collectFmeaItems(m_contextProjectPath, m_contextIncludeSubs);
        const auto mits = m_ws->collectFmeaMitigations(m_contextProjectPath, m_contextIncludeSubs);
        int high = 0, med = 0, low = 0, unmitHigh = 0, maxRpn = 0;
        for (const auto& f : fmeas) {
            const QString ap = f.actionPriority();
            if (ap == QLatin1String("High")) ++high;
            else if (ap == QLatin1String("Medium")) ++med;
            else ++low;
            if (f.isHighRiskOpen()) ++unmitHigh;
            maxRpn = std::max(maxRpn, f.rpn());
        }
        int mitOpen = 0, mitVerified = 0;
        for (const auto& m : mits) {
            if (m.isVerified()) ++mitVerified;
            else if (!m.isClosed()) ++mitOpen;
        }
        addContextRow(tr("Scope:"), projLabel, true);
        addContextRow(tr("Failure Modes:"), QString::number(fmeas.size()), true);
        addContextRow(tr("Action Priority:"), tr("%1 high  ·  %2 med  ·  %3 low").arg(high).arg(med).arg(low));
        addContextRow(tr("Open High-AP:"), QString::number(unmitHigh), true);
        addContextRow(tr("Max RPN:"), QString::number(maxRpn));
        addContextRow(tr("Mitigations:"),
                      tr("%1 total  ·  %2 active  ·  %3 verified").arg(mits.size()).arg(mitOpen).arg(mitVerified));
        break;
    }

    case ModuleKind::Wiki: {
        m_ctxHeaderIcon->setPixmap(IconProvider::wiki().pixmap(16, 16));
        m_ctxHeaderLabel->setText(tr("Wiki"));
        const auto outgoing = m_wikiArtifactId.isEmpty()
            ? QList<IndexedArtifactSummary>{}
            : m_ws->index().wikiOutgoingArtifacts(m_wikiArtifactId);
        const auto backlinks = m_wikiArtifactId.isEmpty()
            ? QList<IndexedArtifactSummary>{}
            : m_ws->index().wikiBacklinks(m_wikiArtifactId);

        addContextRow(tr("Scope:"), projLabel, true);
        addContextRow(tr("Active Page:"), m_wikiPageTitle.isEmpty() ? tr("(None)") : m_wikiPageTitle, true);
        addContextRow(tr("Project Pages:"), QString::number(m_ws->repo().loadWikiPages(m_contextProjectPath).size()));
        addContextRow(tr("Links:"), tr("%1 references  ·  %2 backlinks").arg(outgoing.size()).arg(backlinks.size()));

        if ((!outgoing.isEmpty() || !backlinks.isEmpty()) && m_ctxWikiLinksBox && m_ctxWikiLinksList) {
            for (const auto& a : outgoing) {
                const QString disp = formatArtifactDisplayId(a.id, a.type, m_ws->projectDisplayLabel(a.projectPath), a.projectPath);
                auto* it = new QListWidgetItem(
                    IconProvider::artifactType(a.type, a.subType),
                    QStringLiteral("→ %1 — %2").arg(disp, a.title),
                    m_ctxWikiLinksList);
                it->setData(Qt::UserRole, a.id);
                it->setToolTip(tr("Referenced artifact (%1) — double-click to open").arg(a.status));
            }
            for (const auto& b : backlinks) {
                auto* it = new QListWidgetItem(
                    IconProvider::wikiPage(),
                    QStringLiteral("← %1").arg(b.title),
                    m_ctxWikiLinksList);
                it->setData(Qt::UserRole, b.id);
                it->setToolTip(tr("Backlink from %1 — double-click to open").arg(b.id));
            }
            m_ctxWikiLinksBox->setVisible(true);
        }
        break;
    }

    case ModuleKind::Lifecycle:
    case ModuleKind::Baselines: {
        m_ctxHeaderIcon->setPixmap((m_contextModule == ModuleKind::Baselines
                                        ? IconProvider::baselines()
                                        : IconProvider::lifecycle()).pixmap(16, 16));
        m_ctxHeaderLabel->setText(m_contextModule == ModuleKind::Baselines
                                      ? tr("Baselines")
                                      : tr("Lifecycle & Gates"));
        const auto lc = m_ws->repo().loadLifecycleConfig(m_contextProjectPath);
        const auto phases = m_ws->repo().loadLifecyclePhases(m_contextProjectPath);
        const auto baselines = m_ws->repo().loadBaselines(m_contextProjectPath);

        addContextRow(tr("Scope:"), projLabel, true);
        if (lc && lc->enabled && !phases.isEmpty()) {
            const LifecyclePhase* active = &phases.first();
            for (const auto& p : phases) {
                if (p.id == lc->currentPhaseId) {
                    active = &p;
                    break;
                }
            }
            int checked = 0;
            for (const auto& c : active->checklist) if (c.checked) ++checked;
            addContextRow(tr("Active Phase:"), QStringLiteral("%1 — %2").arg(active->code, active->name), true);
            addContextRow(tr("Gate Status:"), QStringLiteral("%1 (%2)").arg(active->gateReview.gateCode, active->gateReview.status));
            addContextRow(tr("Checklist:"), tr("%1 / %2 complete").arg(checked).arg(active->checklist.size()));
        } else {
            addContextRow(tr("Lifecycle Guide:"), tr("Disabled"));
        }
        addContextRow(tr("Baselines:"), QString::number(baselines.size()));
        break;
    }

    case ModuleKind::Traceability: {
        m_ctxHeaderIcon->setPixmap(IconProvider::traceability().pixmap(16, 16));
        m_ctxHeaderLabel->setText(tr("Traceability"));
        const auto artifacts = m_ws->allArtifacts(m_contextProjectPath);
        const auto links = m_ws->allLinks(m_contextProjectPath);
        int suspect = 0, broken = 0;
        QSet<QString> linkedIds;
        for (const auto& l : links) {
            if (l.suspect) ++suspect;
            if (l.broken) ++broken;
            linkedIds.insert(l.sourceId);
            linkedIds.insert(l.targetId);
        }
        int orphans = 0;
        for (const auto& a : artifacts) {
            if (!linkedIds.contains(a.id)) ++orphans;
        }
        addContextRow(tr("Scope:"), projLabel, true);
        addContextRow(tr("Nodes / Links:"), tr("%1 nodes  ·  %2 links").arg(artifacts.size()).arg(links.size()), true);
        addContextRow(tr("Suspect Links:"), QString::number(suspect));
        addContextRow(tr("Broken Links:"), QString::number(broken));
        addContextRow(tr("Orphan Nodes:"), QString::number(orphans));
        break;
    }
    }
}

// ============================================================================
// State 1: Artifact Read-Only Summary Population
// ============================================================================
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

void ArtifactInspectorDock::fitTestStepsTableHeight() {
    if (!m_testStepsTable) return;
    const int rows = m_testStepsTable->rowCount();
    if (rows <= 0) return;

    const int vpW = m_testStepsTable->viewport() ? m_testStepsTable->viewport()->width() : 0;
    const int fallbackW = std::max(260, width() - 48);
    const int effectiveW = (vpW >= 80) ? vpW : fallbackW;

    const int col0W = std::clamp(m_testStepsTable->columnWidth(0), 26, 44);
    const int remainingW = std::max(120, effectiveW - col0W);
    const int col1W = (vpW >= 80 && m_testStepsTable->columnWidth(1) >= 60)
        ? m_testStepsTable->columnWidth(1)
        : (remainingW / 2);
    const int col2W = (vpW >= 80 && m_testStepsTable->columnWidth(2) >= 60)
        ? m_testStepsTable->columnWidth(2)
        : (remainingW - col1W);

    const QFontMetrics fm(m_testStepsTable->font());
    constexpr int kMinRowH = 22;
    constexpr int kMaxRowH = 110;
    constexpr int kPadV = 6;

    for (int r = 0; r < rows; ++r) {
        int rowH = kMinRowH;
        const int colWidths[3] = {col0W, col1W, col2W};
        for (int c = 1; c < 3; ++c) {
            if (auto* it = m_testStepsTable->item(r, c)) {
                const QString txt = it->text();
                if (!txt.isEmpty()) {
                    const int iconExtra = it->icon().isNull() ? 0 : 20;
                    const int availW = std::max(40, colWidths[c] - 10 - iconExtra);
                    const QRect br = fm.boundingRect(QRect(0, 0, availW, 10000),
                                                     Qt::AlignLeft | Qt::TextWordWrap,
                                                     txt);
                    rowH = std::max(rowH, br.height() + kPadV);
                }
            }
        }
        m_testStepsTable->setRowHeight(r, std::clamp(rowH, kMinRowH, kMaxRowH));
    }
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
    m_valVersion->setText(formatVersionStr(summary->version));
    m_valPriority->setText(QStringLiteral("—"));
    m_valOwner->setText(QStringLiteral("—"));
    bool showTestStepsTab = false;
    if (m_testStepsTable) m_testStepsTable->setRowCount(0);
    if (m_bodyLabel) m_bodyLabel->setVisible(true);
    if (m_bodyPreview) m_bodyPreview->setVisible(true);

    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    const bool hasAnyLink = linkSummary.linkedIds.contains(m_artifactId);
    const bool hasSuspectLink = linkSummary.suspectIds.contains(m_artifactId);

    auto addTagsRow = [&](const QList<TagBadge>& badges) {
        if (badges.isEmpty()) return;
        QWidget* host = m_detailsForm->parentWidget();
        m_detailsForm->addRow(tr("Tags:"), new TagBadgeStripWidget(badges, host));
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
                if (!w->changeOrderKind.isEmpty()) addDetailRow(tr("Change Order Kind:"), workItemChangeOrderKindDisplayName(w->changeOrderKind));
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
                if (!r->specLevel.isEmpty()) addDetailRow(tr("Spec Level:"), requirementSpecDocTypeDisplayName(r->specLevel));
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
                addDetailRow(tr("Requirement Suite:"), r->specId);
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

            // Show ALL test steps up front in a clean native read-only table
            if (m_testStepsBox && m_testStepsTable) {
                m_testStepsBox->setTitle(tr("Test Steps (%1)").arg(tc->steps.size()));
                m_testStepsTable->setHorizontalHeaderLabels({tr("#"), tr("Action"), tr("Expected Result")});
                m_testStepsTable->setRowCount(0);
                if (tc->steps.isEmpty()) {
                    m_testStepsTable->setRowCount(1);
                    auto* numIt = new QTableWidgetItem(QStringLiteral("—"));
                    auto* emptyIt = new QTableWidgetItem(tr("No test steps defined"));
                    emptyIt->setForeground(palette().color(QPalette::PlaceholderText));
                    m_testStepsTable->setItem(0, 0, numIt);
                    m_testStepsTable->setItem(0, 1, emptyIt);
                    m_testStepsTable->setItem(0, 2, new QTableWidgetItem());
                } else {
                    m_testStepsTable->setRowCount(tc->steps.size());
                    for (int i = 0; i < tc->steps.size(); ++i) {
                        const auto& st = tc->steps[i];
                        const int stepNum = st.stepNumber > 0 ? st.stepNumber : (i + 1);
                        auto* numIt = new QTableWidgetItem(QString::number(stepNum));
                        numIt->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
                        auto* actIt = new QTableWidgetItem(st.action);
                        actIt->setToolTip(st.action);
                        auto* expIt = new QTableWidgetItem(st.expectedResult);
                        expIt->setToolTip(st.expectedResult);
                        m_testStepsTable->setItem(i, 0, numIt);
                        m_testStepsTable->setItem(i, 1, actIt);
                        m_testStepsTable->setItem(i, 2, expIt);
                    }
                }
                if (m_testStepsTabIdx >= 0 && m_tabs) {
                    m_tabs->setTabText(m_testStepsTabIdx, tr("Test Steps (%1)").arg(tc->steps.size()));
                    showTestStepsTab = true;
                }
                m_testStepsBox->setVisible(true);
                fitTestStepsTableHeight();
                QTimer::singleShot(0, this, &ArtifactInspectorDock::fitTestStepsTableHeight);
            }

            const QString pre = tc->preconditions.trimmed();
            if (!pre.isEmpty()) {
                m_bodyLabel->setText(tr("Preconditions:"));
                m_bodyPreview->setPlainText(pre);
                m_bodyLabel->setVisible(true);
                m_bodyPreview->setVisible(true);
            } else {
                m_bodyLabel->setVisible(false);
                m_bodyPreview->setVisible(false);
            }

            addTagsRow(AutoTagEngine::mergeTags(
                tc->tags,
                AutoTagEngine::evaluateTestCase(*tc, tagCfg, hasAnyLink, hasSuspectLink)));
        }
    } else if (summary->type == ArtifactType::TestSuite) {
        const auto allSuites = m_ws->collectTestSuites(QString(), true);
        const TestSuite* suitePtr = nullptr;
        QMap<QString, QStringList> suiteChildren;
        for (const auto& s : allSuites) {
            if (s.id == m_artifactId) suitePtr = &s;
            if (!s.parentSuiteId.isEmpty() && s.parentSuiteId != s.id) {
                suiteChildren[s.parentSuiteId].append(s.id);
            }
        }
        if (suitePtr) {
            m_valType->setText(tr("Test Suite"));
            m_valOwner->setText(QStringLiteral("—"));

            QSet<QString> subtreeSuites;
            QStringList bfs{suitePtr->id};
            while (!bfs.isEmpty()) {
                const QString cur = bfs.takeFirst();
                if (subtreeSuites.contains(cur)) continue;
                subtreeSuites.insert(cur);
                for (const QString& ch : suiteChildren.value(cur)) {
                    if (!subtreeSuites.contains(ch)) bfs.append(ch);
                }
            }

            const auto allCases = m_ws->collectTestCases(QString(), true);
            const auto allExecs = m_ws->collectTestExecutions(QString(), true);
            QMap<QString, TestExecution> latestByCase;
            for (const auto& ex : allExecs) {
                auto it = latestByCase.find(ex.testCaseId);
                if (it == latestByCase.end() || ex.executedAt >= it->executedAt) {
                    latestByCase.insert(ex.testCaseId, ex);
                }
            }

            QList<TestCase> suiteCases;
            int passed = 0, failed = 0, blocked = 0;
            for (const auto& tc : allCases) {
                if (!subtreeSuites.contains(tc.suiteId)) continue;
                suiteCases.append(tc);
                const QString st = latestByCase.contains(tc.id)
                    ? latestByCase.value(tc.id).overallStatus
                    : QStringLiteral("NotRun");
                if (st == QLatin1String("Pass")) ++passed;
                else if (st == QLatin1String("Fail")) ++failed;
                else if (st == QLatin1String("Blocked")) ++blocked;
            }
            const int notRun = qMax(0, static_cast<int>(suiteCases.size()) - passed - failed - blocked);

            addDetailRow(tr("Test Cases:"), QString::number(suiteCases.size()));
            addDetailRow(tr("Sub-Suites:"), QString::number(qMax(0, static_cast<int>(subtreeSuites.size()) - 1)));
            addDetailRow(tr("Results:"), tr("Pass: %1 · Fail: %2 · Blocked: %3 · Not Run: %4")
                                             .arg(passed).arg(failed).arg(blocked).arg(notRun));
            if (!suitePtr->parentSuiteId.isEmpty()) {
                addDetailRow(tr("Parent Suite:"), suitePtr->parentSuiteId);
            }

            if (m_testStepsBox && m_testStepsTable) {
                m_testStepsBox->setTitle(tr("Test Cases in Suite (%1)").arg(suiteCases.size()));
                m_testStepsTable->setHorizontalHeaderLabels({tr("#"), tr("Test Case"), tr("Last Result")});
                m_testStepsTable->setRowCount(0);
                if (suiteCases.isEmpty()) {
                    m_testStepsTable->setRowCount(1);
                    m_testStepsTable->setItem(0, 0, new QTableWidgetItem(QStringLiteral("—")));
                    auto* emptyIt = new QTableWidgetItem(tr("No test cases in this suite"));
                    emptyIt->setForeground(palette().color(QPalette::PlaceholderText));
                    m_testStepsTable->setItem(0, 1, emptyIt);
                    m_testStepsTable->setItem(0, 2, new QTableWidgetItem());
                } else {
                    m_testStepsTable->setRowCount(suiteCases.size());
                    for (int i = 0; i < suiteCases.size(); ++i) {
                        const auto& tc = suiteCases[i];
                        const QString st = latestByCase.contains(tc.id)
                            ? latestByCase.value(tc.id).overallStatus
                            : QStringLiteral("NotRun");
                        auto* numIt = new QTableWidgetItem(QString::number(i + 1));
                        numIt->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
                        auto* tcIt = new QTableWidgetItem(QStringLiteral("%1 — %2").arg(tc.id, tc.title));
                        tcIt->setData(Qt::UserRole, tc.id);
                        tcIt->setToolTip(tr("Double-click to open %1").arg(tc.id));
                        auto* resIt = new QTableWidgetItem(IconProvider::testResult(st), st);
                        m_testStepsTable->setItem(i, 0, numIt);
                        m_testStepsTable->setItem(i, 1, tcIt);
                        m_testStepsTable->setItem(i, 2, resIt);
                    }
                }
                if (m_testStepsTabIdx >= 0 && m_tabs) {
                    m_tabs->setTabText(m_testStepsTabIdx, tr("Test Cases (%1)").arg(suiteCases.size()));
                    showTestStepsTab = true;
                }
                m_testStepsBox->setVisible(true);
                fitTestStepsTableHeight();
                QTimer::singleShot(0, this, &ArtifactInspectorDock::fitTestStepsTableHeight);
            }

            const QString desc = suitePtr->scope.trimmed();
            if (!desc.isEmpty()) {
                m_bodyLabel->setText(tr("Scope:"));
                m_bodyPreview->setPlainText(desc);
                m_bodyLabel->setVisible(true);
                m_bodyPreview->setVisible(true);
            } else {
                m_bodyLabel->setVisible(false);
                m_bodyPreview->setVisible(false);
            }
        }
    } else if (summary->type == ArtifactType::TestExecution) {
        const auto allExecs = m_ws->collectTestExecutions(QString(), true);
        const TestExecution* exPtr = nullptr;
        for (const auto& ex : allExecs) {
            if (ex.id == m_artifactId) { exPtr = &ex; break; }
        }
        if (exPtr) {
            const TestExecution& ex = *exPtr;
            const auto tcOpt = m_ws->findTestCaseById(ex.testCaseId);
            m_valType->setText(tr("Test Execution"));
            m_valStatus->setText(ex.overallStatus);
            m_valPriority->setText(ex.overallStatus);
            m_valOwner->setText(ex.executedBy.isEmpty() ? QStringLiteral("—") : ex.executedBy);

            addDetailRow(tr("Test Case:"), tcOpt ? QStringLiteral("%1 — %2").arg(tcOpt->id, tcOpt->title) : ex.testCaseId);
            if (!ex.testPlanId.isEmpty()) addDetailRow(tr("Test Plan:"), ex.testPlanId);
            if (!ex.buildId.isEmpty()) addDetailRow(tr("Build:"), ex.buildId);
            if (!ex.uutId.isEmpty()) addDetailRow(tr("Unit / Serial:"), ex.uutId);
            if (!ex.environmentUsed.isEmpty()) addDetailRow(tr("Environment:"), ex.environmentUsed);
            if (ex.actualDurationMin > 0) addDetailRow(tr("Duration:"), tr("%1 min").arg(ex.actualDurationMin));
            if (!ex.executedAt.isEmpty()) addDetailRow(tr("Executed At:"), ex.executedAt.left(19));

            if (m_testStepsBox && m_testStepsTable) {
                m_testStepsBox->setTitle(tr("Step Results (%1)").arg(ex.stepResults.size()));
                m_testStepsTable->setHorizontalHeaderLabels({tr("#"), tr("Step / Actual / Comment"), tr("Verdict")});
                m_testStepsTable->setRowCount(0);
                if (ex.stepResults.isEmpty()) {
                    m_testStepsTable->setRowCount(1);
                    m_testStepsTable->setItem(0, 0, new QTableWidgetItem(QStringLiteral("—")));
                    auto* emptyIt = new QTableWidgetItem(tr("No step results recorded"));
                    emptyIt->setForeground(palette().color(QPalette::PlaceholderText));
                    m_testStepsTable->setItem(0, 1, emptyIt);
                    m_testStepsTable->setItem(0, 2, new QTableWidgetItem());
                } else {
                    m_testStepsTable->setRowCount(ex.stepResults.size());
                    for (int i = 0; i < ex.stepResults.size(); ++i) {
                        const auto& sr = ex.stepResults[i];
                        const QString actionText = (tcOpt && i < tcOpt->steps.size()) ? tcOpt->steps[i].action : QString();
                        QStringList lines;
                        if (!actionText.isEmpty()) lines.append(actionText);
                        if (!sr.actualResult.trimmed().isEmpty()) {
                            lines.append(tr("Actual: %1").arg(sr.actualResult.trimmed()));
                        }
                        if (!sr.measuredValue.trimmed().isEmpty()) {
                            lines.append(tr("Measured: %1").arg(sr.measuredValue.trimmed()));
                        }
                        if (!sr.notes.trimmed().isEmpty()) {
                            lines.append(tr("Comment: %1").arg(sr.notes.trimmed()));
                        }
                        if (!sr.attachments.isEmpty()) {
                            QStringList names;
                            for (const auto& att : sr.attachments) names.append(att.name.isEmpty() ? att.path : att.name);
                            lines.append(tr("Evidence: %1").arg(names.join(QStringLiteral(", "))));
                        }
                        auto* numIt = new QTableWidgetItem(QString::number(sr.stepNumber));
                        numIt->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
                        auto* detIt = new QTableWidgetItem(lines.join(QLatin1Char('\n')));
                        detIt->setToolTip(lines.join(QLatin1Char('\n')));
                        auto* verIt = new QTableWidgetItem(IconProvider::testResult(sr.status), sr.status);
                        m_testStepsTable->setItem(i, 0, numIt);
                        m_testStepsTable->setItem(i, 1, detIt);
                        m_testStepsTable->setItem(i, 2, verIt);
                    }
                }
                if (m_testStepsTabIdx >= 0 && m_tabs) {
                    m_tabs->setTabText(m_testStepsTabIdx, tr("Step Results (%1)").arg(ex.stepResults.size()));
                    showTestStepsTab = true;
                }
                m_testStepsBox->setVisible(true);
                fitTestStepsTableHeight();
                QTimer::singleShot(0, this, &ArtifactInspectorDock::fitTestStepsTableHeight);
            }

            m_bodyLabel->setText(tr("Final Comment:"));
            m_bodyPreview->setPlainText(ex.summaryNotes.trimmed().isEmpty()
                                            ? tr("(No final comment)")
                                            : ex.summaryNotes.trimmed());
            m_bodyLabel->setVisible(true);
            m_bodyPreview->setVisible(true);
        }
    } else if (summary->type == ArtifactType::FmeaItem) {
        if (const auto f = m_ws->findFmeaItemById(m_artifactId)) {
            const QString fmeaType = f->fmeaType.trimmed().isEmpty() ? QStringLiteral("DFMEA") : f->fmeaType.trimmed();
            QString suiteTitle;
            if (!f->analysisId.isEmpty()) {
                for (const auto& a : m_ws->collectFmeaAnalyses(QString(), true)) {
                    if (a.id == f->analysisId) {
                        suiteTitle = a.title.trimmed().isEmpty() ? a.id : QStringLiteral("%1 — %2").arg(a.id, a.title.trimmed());
                        break;
                    }
                }
            }
            const auto linkedMits = m_ws->mitigationsForFmeaItem(f->id);
            QStringList owners;
            QStringList mitSummaries;
            for (const auto& m : linkedMits) {
                if (!m.owner.trimmed().isEmpty() && !owners.contains(m.owner.trimmed())) {
                    owners.append(m.owner.trimmed());
                }
                mitSummaries.append(QStringLiteral("%1 (%2)").arg(m.id, m.status));
            }
            m_valType->setText(QStringLiteral("%1 (%2)").arg(artifactTypeDisplayName(summary->type), fmeaType));
            m_valPriority->setText(QStringLiteral("RPN %1 (%2) — S:%3 O:%4 D:%5")
                                       .arg(f->rpn()).arg(f->actionPriority())
                                       .arg(f->severity).arg(f->occurrence).arg(f->detection));
            m_valOwner->setText(owners.isEmpty() ? QStringLiteral("—") : owners.join(QStringLiteral(", ")));
            addDetailRow(tr("FMEA Type:"), fmeaTypeDisplayName(fmeaType));
            if (!suiteTitle.isEmpty()) {
                addDetailRow(tr("FMEA Suite:"), suiteTitle);
            }
            const FmeaTypeProfile fProf = fmeaTypeProfile(fmeaType);
            QString compLbl = fProf.componentLabel;
            compLbl.remove(QStringLiteral(" *"));
            addDetailRow(compLbl, f->itemComponent);
            addDetailRow(tr("Function:"), f->functionDesc);
            addDetailRow(tr("Risk Status:"), fmeaRiskStatusDisplayName(f->riskStatus));
            if (f->hasPostEvaluation()) {
                addDetailRow(tr("Residual Risk:"),
                             QStringLiteral("RPN %1 (%2) — S:%3 O:%4 D:%5")
                                 .arg(f->postRpn()).arg(f->postActionPriority())
                                 .arg(f->postSeverity).arg(f->postOccurrence).arg(f->postDetection));
            }
            addDetailRow(tr("Linked Mitigations:"),
                         linkedMits.isEmpty()
                             ? tr("None")
                             : tr("%1 (%2)").arg(linkedMits.size()).arg(mitSummaries.join(QStringLiteral(", "))));
            if (!f->residualRiskNotes.trimmed().isEmpty()) {
                addDetailRow(tr("Residual Risk Notes:"), f->residualRiskNotes.trimmed());
            }
            for (auto it = f->typeFields.cbegin(); it != f->typeFields.cend(); ++it) {
                if (!it.value().isEmpty()) {
                    addDetailRow(fmeaTypeFieldLabel(it.key()) + QLatin1Char(':'), it.value());
                }
            }
            m_bodyLabel->setText(tr("Failure Mode && Cause:"));
            m_bodyPreview->setPlainText(
                tr("Failure Mode: %1\nRoot Cause: %2\nLocal Effect: %3")
                    .arg(f->failureMode, f->failureCause, f->effectLocal));
            addTagsRow(AutoTagEngine::mergeTags(
                f->tags,
                AutoTagEngine::evaluateFmeaItem(*f, tagCfg, hasAnyLink, hasSuspectLink)));
        }
    } else if (summary->type == ArtifactType::FmeaMitigation) {
        if (const auto m = m_ws->findFmeaMitigationById(m_artifactId)) {
            m_valType->setText(QStringLiteral("%1 (%2)")
                                   .arg(artifactTypeDisplayName(summary->type),
                                        m->mitigationType));
            m_valPriority->setText(fmeaControlStrategyDisplayName(m->controlStrategy));
            m_valOwner->setText(m->owner.trimmed().isEmpty() ? QStringLiteral("—") : m->owner.trimmed());

            addDetailRow(tr("Mitigation Type:"), fmeaMitigationTypeDisplayName(m->mitigationType));
            addDetailRow(tr("Control Strategy:"), fmeaControlStrategyDisplayName(m->controlStrategy));
            addDetailRow(tr("Status:"), fmeaMitigationStatusDisplayName(m->status));
            if (!m->targetDate.trimmed().isEmpty()) {
                addDetailRow(tr("Target Date:"), m->targetDate.trimmed());
            }
            if (!m->completionDate.trimmed().isEmpty()) {
                addDetailRow(tr("Completion Date:"), m->completionDate.trimmed());
            }
            const auto linkedModes = m_ws->fmeaItemsForMitigation(m->id);
            if (!linkedModes.isEmpty()) {
                QStringList modeNames;
                for (const auto& fm : linkedModes) {
                    modeNames.append(QStringLiteral("%1: %2").arg(fm.id, fm.failureMode));
                }
                addDetailRow(tr("Mitigates:"), modeNames.join(QStringLiteral("; ")));
            } else {
                addDetailRow(tr("Mitigates:"), tr("None linked"));
            }

            QStringList bodyParts;
            if (!m->recommendedAction.trimmed().isEmpty()) {
                bodyParts.append(tr("Recommended Action:\n%1").arg(m->recommendedAction.trimmed()));
            }
            if (!m->actionsTaken.trimmed().isEmpty()) {
                bodyParts.append(tr("Actions Taken:\n%1").arg(m->actionsTaken.trimmed()));
            }
            if (!m->verificationNotes.trimmed().isEmpty()) {
                bodyParts.append(tr("Verification Notes:\n%1").arg(m->verificationNotes.trimmed()));
            }
            m_bodyLabel->setText(tr("Mitigation Plan && Verification:"));
            m_bodyPreview->setPlainText(bodyParts.isEmpty() ? tr("(No action details recorded)") : bodyParts.join(QStringLiteral("\n\n")));
            addTagsRow(AutoTagEngine::mergeTags(
                m->tags,
                AutoTagEngine::evaluateFmeaMitigation(*m, tagCfg, hasAnyLink, hasSuspectLink)));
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
            if (!foundMs->milestoneType.isEmpty()) {
                addDetailRow(tr("Milestone Type:"), milestoneTypeDisplayName(foundMs->milestoneType));
            }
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
    } else if (summary->type == ArtifactType::TestBuild) {
        if (const auto b = m_ws->findTestBuildById(m_artifactId)) {
            m_valStatus->setText(b->status.isEmpty() ? QStringLiteral("—") : b->status);
            if (!b->hardwareRev.isEmpty()) addDetailRow(tr("Hardware Rev:"), b->hardwareRev);
            if (!b->firmwareRev.isEmpty()) addDetailRow(tr("Firmware / SW Rev:"), b->firmwareRev);
            if (!b->releaseDate.isEmpty()) addDetailRow(tr("Release Date:"), b->releaseDate);
            m_bodyLabel->setText(tr("Build Notes:"));
            m_bodyPreview->setPlainText(b->notes.isEmpty() ? tr("(No build notes)") : b->notes);
            addTagsRow(AutoTagEngine::mergeTags(b->tags, {}));
        } else {
            m_bodyLabel->setText(tr("Summary:"));
            m_bodyPreview->setPlainText(summary->title);
        }
    } else if (summary->type == ArtifactType::Sprint) {
        const auto sprints = m_ws->collectSprints(summary->projectPath, false);
        const Sprint* foundSp = nullptr;
        for (const auto& sp : sprints) {
            if (sp.id == m_artifactId) {
                foundSp = &sp;
                break;
            }
        }
        if (foundSp) {
            m_valStatus->setText(foundSp->status.isEmpty() ? QStringLiteral("—") : foundSp->status);
            if (!foundSp->startDate.isEmpty() || !foundSp->endDate.isEmpty()) {
                addDetailRow(tr("Window:"), QStringLiteral("%1 → %2").arg(foundSp->startDate, foundSp->endDate));
            }
            addDetailRow(tr("Capacity:"), tr("%1 h").arg(foundSp->capacityHours, 0, 'f', 1));
            if (!foundSp->phaseId.isEmpty()) addDetailRow(tr("Phase:"), foundSp->phaseId);
            if (!foundSp->milestoneId.isEmpty()) addDetailRow(tr("Milestone:"), foundSp->milestoneId);
            m_bodyLabel->setText(tr("Sprint Goal:"));
            m_bodyPreview->setPlainText(foundSp->goal.isEmpty() ? tr("(No sprint goal)") : foundSp->goal);
            addTagsRow(AutoTagEngine::mergeTags(foundSp->tags, {}));
        } else {
            m_bodyLabel->setText(tr("Summary:"));
            m_bodyPreview->setPlainText(summary->title);
        }
    } else {
        m_bodyLabel->setText(tr("Summary:"));
        m_bodyPreview->setPlainText(summary->title);
    }

    if (m_testStepsTabIdx >= 0 && m_tabs) {
        if (showTestStepsTab) {
            m_tabs->setTabVisible(m_testStepsTabIdx, true);
        } else {
            if (m_tabs->currentIndex() == m_testStepsTabIdx) {
                m_tabs->setCurrentIndex(0);
            }
            m_tabs->setTabVisible(m_testStepsTabIdx, false);
        }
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

// ============================================================================
// State 2: Edge Overview Population
// ============================================================================
void ArtifactInspectorDock::populateEdgeState() {
    if (!m_hasSelectedEdge || !m_edgeSourceVal || !m_edgeRelationVal ||
        !m_edgeTargetVal || !m_edgeStatusVal || !m_edgeDiffWidget) {
        return;
    }

    const IndexedLinkRecord& link = m_selectedEdge;
    auto formatEndpoint = [&](const QString& id, ArtifactType fallbackType, const QString& fallbackProj) -> QString {
        if (m_ws && m_ws->isOpen()) {
            if (const auto s = m_ws->index().findArtifact(id)) {
                return formatArtifactDisplayId(s->id, s->type, m_ws->projectDisplayLabel(s->projectPath), s->projectPath);
            }
            return formatArtifactDisplayId(id, fallbackType, m_ws->projectDisplayLabel(fallbackProj), fallbackProj);
        }
        return formatArtifactDisplayId(id, fallbackType, {}, fallbackProj);
    };
    const QString srcDisp = formatEndpoint(link.sourceId, link.sourceType, link.sourceProject);
    const QString dstDisp = formatEndpoint(link.targetId, link.targetType, link.targetProject);

    m_edgeSourceVal->setText(srcDisp);
    m_edgeRelationVal->setText(link.relation);
    m_edgeTargetVal->setText(dstDisp);

    if (link.broken) {
        m_edgeStatusVal->setText(tr("BROKEN — target artifact not found in workspace"));
        m_edgeDiffWidget->clear(tr("Cannot compute diff for a broken link."));
        m_edgeDiffWidget->setVisible(false);
        // m_btnEdgeMarkReviewed->setVisible(false);
        m_btnEdgeOpenTarget->setEnabled(false);
    } else if (link.suspect && m_ws) {
        m_edgeStatusVal->setText(
            tr("SUSPECT — target changed (%1 → %2)")
                .arg(formatVersionStr(link.recordedVersion),
                     formatVersionStr(link.currentTargetVersion)));
        const auto diff = m_ws->suspectLinkDiff(link.targetId, link.recordedHash, link.recordedVersion);
        m_edgeDiffWidget->setSuspectDiff(link, diff);
        m_edgeDiffWidget->setVisible(true);
        // m_btnEdgeMarkReviewed->setVisible(true);
        // m_btnEdgeMarkReviewed->setEnabled(true);
        m_btnEdgeOpenTarget->setEnabled(true);
    } else {
        QString okMsg = tr("OK (verified at %1)").arg(formatVersionStr(link.recordedVersion));
        if (!link.suspectClearedAt.isEmpty()) {
            okMsg += tr(" — reviewed %1 by %2")
                         .arg(link.suspectClearedAt.left(10),
                              link.suspectClearedBy.isEmpty() ? AppSettings::userName() : link.suspectClearedBy);
        }
        m_edgeStatusVal->setText(okMsg);
        m_edgeDiffWidget->clear(tr("No unreviewed changes on target artifact."));
        m_edgeDiffWidget->setVisible(false);
        // m_btnEdgeMarkReviewed->setVisible(false);
        m_btnEdgeOpenTarget->setEnabled(true);
    }
}

/* Read-only inspector: mutating edge review handler commented out
void ArtifactInspectorDock::onMarkEdgeReviewed() {
    if (!m_ws || !m_hasSelectedEdge || !m_selectedEdge.suspect) return;
    const IndexedLinkRecord reviewed = m_selectedEdge;
    if (m_ws->clearSuspectLink(reviewed.sourceId, reviewed.targetId, reviewed.relation, AppSettings::userName())) {
        const auto links = m_ws->index().outgoingLinks(reviewed.sourceId);
        for (const auto& l : links) {
            if (l.sourceId == reviewed.sourceId &&
                l.targetId == reviewed.targetId &&
                l.relation == reviewed.relation) {
                m_selectedEdge = l;
                break;
            }
        }
        populateEdgeState();
    }
}
*/

// ============================================================================
// Master Refresh
// ============================================================================
void ArtifactInspectorDock::refresh() {
    if (!m_ws || !m_ws->isOpen()) {
        m_artifactId.clear();
        m_hasSelectedEdge = false;
        if (m_stateStack) m_stateStack->setCurrentIndex(StatePageContext);
        populatePageContext();
        return;
    }

    if (m_hasSelectedEdge) {
        bool found = false;
        for (const auto& l : m_ws->index().outgoingLinks(m_selectedEdge.sourceId)) {
            if (l.targetId == m_selectedEdge.targetId && l.relation == m_selectedEdge.relation) {
                m_selectedEdge = l;
                found = true;
                break;
            }
        }
        if (found) {
            if (m_stateStack) m_stateStack->setCurrentIndex(StateEdge);
            populateEdgeState();
            return;
        }
        m_hasSelectedEdge = false;
    }

    if (m_artifactId.isEmpty()) {
        if (m_stateStack) m_stateStack->setCurrentIndex(StatePageContext);
        populatePageContext();
        return;
    }

    const auto summary = m_ws->index().findArtifact(m_artifactId);
    if (!summary) {
        m_artifactId.clear();
        if (m_stateStack) m_stateStack->setCurrentIndex(StatePageContext);
        populatePageContext();
        return;
    }

    if (m_stateStack) m_stateStack->setCurrentIndex(StateArtifact);

    m_outgoingTable->setRowCount(0);
    m_incomingTable->setRowCount(0);
    m_attachmentsTable->setRowCount(0);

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
        stItem->setData(Qt::UserRole + 1, r.broken);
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
        stItem->setData(Qt::UserRole + 1, r.broken);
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
        if (m_traceTabIdx >= 0) {
            m_tabs->setTabText(m_traceTabIdx, tr("Traceability (⚠ %1)").arg(totalIssues));
            m_tabs->setTabIcon(m_traceTabIdx, IconProvider::suspectLink());
        }
        if (AppSettings::traceShowDiagnosticBanner()) {
            m_traceAlertBanner->setText(
                QStringLiteral("<b>%1</b><br>%2<br><i>%3</i>")
                    .arg(tr("Traceability Issues Detected (%1):").arg(totalIssues),
                         issueBullets.join(QStringLiteral("<br>")),
                         tr("Open the artifact editor to review suspect links or manage broken links.")));
            m_traceAlertBanner->setVisible(true);
        } else {
            m_traceAlertBanner->setVisible(false);
        }
    } else {
        if (m_traceTabIdx >= 0) {
            m_tabs->setTabText(m_traceTabIdx, tr("Traceability"));
            m_tabs->setTabIcon(m_traceTabIdx, IconProvider::link());
        }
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

// ============================================================================
// Links & Attachments Management (Read-only inspector: mutating actions commented out)
// ============================================================================
/*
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
                                                       QLineEdit::Normal, AppSettings::userName());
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
                                                       QLineEdit::Normal, AppSettings::userName());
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
*/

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

/* Read-only inspector: mutating attachment removal commented out
void ArtifactInspectorDock::onRemoveSelectedAttachment() {
    if (!m_ws || m_artifactId.isEmpty()) return;
    const int row = m_attachmentsTable->currentRow();
    if (row < 0) return;
    const QString attId = m_attachmentsTable->item(row, 0)->data(Qt::UserRole).toString();
    m_ws->removeAttachmentFromArtifact(m_artifactId, attId);
    refresh();
}
*/

} // namespace plm
