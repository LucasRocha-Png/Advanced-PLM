#include "ui/views/TraceabilityView.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/TraceabilityGraphWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {
QString formatVersionStr(const QString& v) {
    if (v.isEmpty()) return QStringLiteral("—");
    return v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? v : QStringLiteral("v%1").arg(v);
}
} // namespace

TraceabilityView::TraceabilityView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(6, 6, 6, 6);
    rootLay->setSpacing(6);

    // -----------------------------------------------------------------------
    // Structured 2-Row Enterprise Module Toolbar (matches ModuleToolbarHelper)
    //   Row 1: View [Mode v] [Hops] | Search [Find...] | Relation [All v]   <stretch> | [-] [100%] [+] [Fit]
    //   Row 2: Types [Req] [Tasks] [Tests] [FMEA] [Wiki] | Layout [Group v] [Labels v] [Edge Labels]
    // -----------------------------------------------------------------------
    auto* toolbarFrame = new QFrame(this);
    toolbarFrame->setFrameShape(QFrame::StyledPanel);
    toolbarFrame->setFrameShadow(QFrame::Plain);
    auto* tbOuterLay = new QVBoxLayout(toolbarFrame);
    tbOuterLay->setContentsMargins(6, 4, 6, 4);
    tbOuterLay->setSpacing(4);

    // Row 1: Primary Navigation, Search, Relation & Zoom
    auto* row1Lay = new QHBoxLayout();
    row1Lay->setContentsMargins(0, 0, 0, 0);
    row1Lay->setSpacing(6);

    auto* lblView = new QLabel(tr("View:"), toolbarFrame);
    lblView->setForegroundRole(QPalette::PlaceholderText);
    row1Lay->addWidget(lblView);

    m_modeCombo = new QComboBox(toolbarFrame);
    m_modeCombo->setMinimumWidth(155);
    m_modeCombo->setMaximumWidth(215);
    m_modeCombo->addItem(tr("All Items"), static_cast<int>(ModeAllItems));
    m_modeCombo->addItem(tr("Connected Only"), static_cast<int>(ModeConnectedOnly));
    m_modeCombo->addItem(tr("Suspect Links Only"), static_cast<int>(ModeSuspectOnly));
    m_modeCombo->addItem(tr("Orphans Only"), static_cast<int>(ModeOrphansOnly));
    m_modeCombo->addItem(tr("Focus Selected Neighborhood"), static_cast<int>(ModeFocusNeighborhood));
    row1Lay->addWidget(m_modeCombo);

    m_depthSpin = new QSpinBox(toolbarFrame);
    m_depthSpin->setRange(1, 4);
    m_depthSpin->setValue(2);
    m_depthSpin->setPrefix(tr("Hops: "));
    m_depthSpin->setEnabled(false);
    m_depthSpin->setToolTip(tr("Upstream/downstream hop depth in Focus Selected Neighborhood mode"));
    row1Lay->addWidget(m_depthSpin);

    row1Lay->addWidget(makeToolbarSeparator(toolbarFrame));

    auto* lblSearch = new QLabel(tr("Search:"), toolbarFrame);
    lblSearch->setForegroundRole(QPalette::PlaceholderText);
    row1Lay->addWidget(lblSearch);

    m_searchEdit = new QLineEdit(toolbarFrame);
    m_searchEdit->setPlaceholderText(tr("Filter / find ID or title..."));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMinimumWidth(170);
    m_searchEdit->setMaximumWidth(260);
    row1Lay->addWidget(m_searchEdit);

    row1Lay->addWidget(makeToolbarSeparator(toolbarFrame));

    auto* lblRel = new QLabel(tr("Relation:"), toolbarFrame);
    lblRel->setForegroundRole(QPalette::PlaceholderText);
    row1Lay->addWidget(lblRel);

    m_relationCombo = new QComboBox(toolbarFrame);
    m_relationCombo->setMinimumWidth(120);
    m_relationCombo->setMaximumWidth(175);
    m_relationCombo->setToolTip(tr("Filter edges by traceability relationship"));
    m_relationCombo->addItem(tr("All Relations"), QString());
    row1Lay->addWidget(m_relationCombo);

    row1Lay->addStretch(1);
    row1Lay->addWidget(makeToolbarSeparator(toolbarFrame));

    auto* btnZoomOut = new QPushButton(tr("-"), toolbarFrame);
    auto* btnResetZoom = new QPushButton(tr("100%"), toolbarFrame);
    auto* btnZoomIn = new QPushButton(tr("+"), toolbarFrame);
    auto* btnFit = new QPushButton(tr("Fit"), toolbarFrame);
    btnZoomOut->setFixedWidth(26);
    btnZoomIn->setFixedWidth(26);
    btnResetZoom->setFixedWidth(48);
    btnFit->setFixedWidth(44);
    btnZoomOut->setToolTip(tr("Zoom out"));
    btnResetZoom->setToolTip(tr("Reset zoom to 100%"));
    btnZoomIn->setToolTip(tr("Zoom in"));
    btnFit->setToolTip(tr("Fit graph to viewport"));
    row1Lay->addWidget(btnZoomOut);
    row1Lay->addWidget(btnResetZoom);
    row1Lay->addWidget(btnZoomIn);
    row1Lay->addWidget(btnFit);

    tbOuterLay->addLayout(row1Lay);

    auto* hDiv = new QFrame(toolbarFrame);
    hDiv->setFrameShape(QFrame::HLine);
    hDiv->setFrameShadow(QFrame::Sunken);
    tbOuterLay->addWidget(hDiv);

    // Row 2: Artifact Types & Graph Layout / Display Options
    auto* row2Lay = new QHBoxLayout();
    row2Lay->setContentsMargins(0, 0, 0, 0);
    row2Lay->setSpacing(6);

    auto* lblTypes = new QLabel(tr("Types:"), toolbarFrame);
    lblTypes->setForegroundRole(QPalette::PlaceholderText);
    row2Lay->addWidget(lblTypes);

    m_chkReq = new QCheckBox(tr("Req"), toolbarFrame);
    m_chkTasks = new QCheckBox(tr("Tasks"), toolbarFrame);
    m_chkTests = new QCheckBox(tr("Tests"), toolbarFrame);
    m_chkFmea = new QCheckBox(tr("FMEA"), toolbarFrame);
    m_chkWiki = new QCheckBox(tr("Wiki"), toolbarFrame);
    for (auto* cb : {m_chkReq, m_chkTasks, m_chkTests, m_chkFmea, m_chkWiki}) {
        cb->setChecked(true);
        row2Lay->addWidget(cb);
    }

    row2Lay->addWidget(makeToolbarSeparator(toolbarFrame));

    auto* lblLayout = new QLabel(tr("Layout:"), toolbarFrame);
    lblLayout->setForegroundRole(QPalette::PlaceholderText);
    row2Lay->addWidget(lblLayout);

    m_groupCombo = new QComboBox(toolbarFrame);
    m_groupCombo->setObjectName(QStringLiteral("TraceabilityGroupCombo"));
    m_groupCombo->setMinimumWidth(160);
    m_groupCombo->setMaximumWidth(210);
    m_groupCombo->setToolTip(tr("Group graph columns by project/subproject or V-Model artifact type"));
    m_groupCombo->addItem(tr("Group: Project / Subproject"),
                          static_cast<int>(TraceabilityGraphWidget::GraphGroupingMode::ByProject));
    m_groupCombo->addItem(tr("Group: Type (V-Model)"),
                          static_cast<int>(TraceabilityGraphWidget::GraphGroupingMode::ByType));
    row2Lay->addWidget(m_groupCombo);

    m_labelCombo = new QComboBox(toolbarFrame);
    m_labelCombo->setObjectName(QStringLiteral("TraceabilityLabelCombo"));
    m_labelCombo->setMinimumWidth(130);
    m_labelCombo->setMaximumWidth(170);
    m_labelCombo->setToolTip(tr("Choose whether artifact cards emphasize Title or ID first"));
    m_labelCombo->addItem(tr("Labels: Title First"),
                          static_cast<int>(TraceabilityGraphWidget::NodeDisplayMode::TitleFirst));
    m_labelCombo->addItem(tr("Labels: ID First"),
                          static_cast<int>(TraceabilityGraphWidget::NodeDisplayMode::IdFirst));
    const QString savedLabelMode = AppSettings::store()
                                       .value(QStringLiteral("traceability/labelMode"), QStringLiteral("title_first"))
                                       .toString();
    const bool idFirstInit = (savedLabelMode == QLatin1String("id_first"));
    m_labelCombo->setCurrentIndex(idFirstInit ? 1 : 0);
    row2Lay->addWidget(m_labelCombo);

    m_chkEdgeLabels = new QCheckBox(tr("Edge Labels"), toolbarFrame);
    m_chkEdgeLabels->setObjectName(QStringLiteral("TraceabilityEdgeLabelsCheck"));
    m_chkEdgeLabels->setChecked(false);
    m_chkEdgeLabels->setToolTip(
        tr("Show relation labels on all arrows (suspect, broken, and hovered edges always display labels)"));
    row2Lay->addWidget(m_chkEdgeLabels);

    row2Lay->addStretch(1);

    // Compact KPI status right-aligned on Row 2 (keeps graph viewport maximally tall)
    m_kpiLabel = new QLabel(tr("Artifacts: 0  |  Links: 0  |  Suspect: 0  |  Broken: 0  |  Orphans: 0"), toolbarFrame);
    m_kpiLabel->setForegroundRole(QPalette::PlaceholderText);
    row2Lay->addWidget(m_kpiLabel);

    tbOuterLay->addLayout(row2Lay);
    rootLay->addWidget(toolbarFrame);

    // -----------------------------------------------------------------------
    // Main Splitter (Left: Graph ~72% | Right: Inspector ~28%)
    // -----------------------------------------------------------------------
    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setChildrenCollapsible(false);

    m_graph = new TraceabilityGraphWidget(m_splitter);
    m_graph->setGroupingMode(TraceabilityGraphWidget::GraphGroupingMode::ByProject);
    m_graph->setDisplayMode(idFirstInit ? TraceabilityGraphWidget::NodeDisplayMode::IdFirst
                                        : TraceabilityGraphWidget::NodeDisplayMode::TitleFirst);
    m_graph->setShowAllEdgeLabels(false);
    m_splitter->addWidget(m_graph);

    m_inspectorGroup = new QGroupBox(tr("Traceability Inspector"), m_splitter);
    m_inspectorGroup->setMinimumWidth(290);
    auto* inspLay = new QVBoxLayout(m_inspectorGroup);
    inspLay->setContentsMargins(8, 8, 8, 8);

    m_inspectorStack = new QStackedWidget(m_inspectorGroup);
    inspLay->addWidget(m_inspectorStack);

    // Page 0: Empty instructions
    {
        auto* p0 = new QWidget(m_inspectorStack);
        auto* p0Lay = new QVBoxLayout(p0);
        auto* lbl = new QLabel(
            tr("Click a node to inspect artifact details and focus its impact chain.\n\n"
               "Click any arrow to inspect link health and Suspect Diff.\n\n"
               "Double-click a node to open its editor."),
            p0);
        lbl->setWordWrap(true);
        lbl->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        lbl->setForegroundRole(QPalette::PlaceholderText);
        p0Lay->addWidget(lbl);
        p0Lay->addStretch(1);
        m_inspectorStack->addWidget(p0);
    }

    // Page 1: Node selected
    {
        auto* p1 = new QWidget(m_inspectorStack);
        auto* p1Lay = new QVBoxLayout(p1);
        p1Lay->setContentsMargins(0, 0, 0, 0);
        p1Lay->setSpacing(8);

        auto* form = new QFormLayout();
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);

        m_nodeIdLbl = new QLabel(p1);
        m_nodeIdLbl->setFont(AppSettings::makeBoldFont(m_nodeIdLbl->font()));
        m_nodeIdLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_nodeTypeLbl = new QLabel(p1);
        m_nodeTitleLbl = new QLabel(p1);
        m_nodeTitleLbl->setWordWrap(true);
        m_nodeStatusLbl = new QLabel(p1);
        m_nodeVersionLbl = new QLabel(p1);
        m_nodeProjectLbl = new QLabel(p1);
        m_nodeOutgoingLbl = new QLabel(p1);
        m_nodeIncomingLbl = new QLabel(p1);
        m_nodeSuspectLbl = new QLabel(p1);

        form->addRow(tr("ID:"), m_nodeIdLbl);
        form->addRow(tr("Type:"), m_nodeTypeLbl);
        form->addRow(tr("Title:"), m_nodeTitleLbl);
        form->addRow(tr("Status:"), m_nodeStatusLbl);
        form->addRow(tr("Version:"), m_nodeVersionLbl);
        form->addRow(tr("Project:"), m_nodeProjectLbl);
        form->addRow(tr("Outgoing Links:"), m_nodeOutgoingLbl);
        form->addRow(tr("Incoming Links:"), m_nodeIncomingLbl);
        form->addRow(tr("Suspect Links:"), m_nodeSuspectLbl);
        p1Lay->addLayout(form);

        auto* sep = new QFrame(p1);
        sep->setFrameShape(QFrame::HLine);
        sep->setFrameShadow(QFrame::Sunken);
        p1Lay->addWidget(sep);

        m_btnOpenNode = new QPushButton(IconProvider::editPage(), tr("Open Artifact"), p1);
        m_btnFocusNeighborhood = new QPushButton(IconProvider::search(), tr("Focus Neighborhood"), p1);
        m_btnClearFocus = new QPushButton(tr("Clear Focus"), p1);
        m_btnClearFocus->setEnabled(false);

        p1Lay->addWidget(m_btnOpenNode);
        p1Lay->addWidget(m_btnFocusNeighborhood);
        p1Lay->addWidget(m_btnClearFocus);
        p1Lay->addStretch(1);

        m_inspectorStack->addWidget(p1);
    }

    // Page 2: Edge selected
    {
        auto* p2 = new QWidget(m_inspectorStack);
        auto* p2Lay = new QVBoxLayout(p2);
        p2Lay->setContentsMargins(0, 0, 0, 0);
        p2Lay->setSpacing(6);

        m_edgeSummaryLbl = new QLabel(p2);
        m_edgeSummaryLbl->setWordWrap(true);
        m_edgeSummaryLbl->setTextFormat(Qt::RichText);
        p2Lay->addWidget(m_edgeSummaryLbl);

        m_edgeHealthLbl = new QLabel(p2);
        m_edgeHealthLbl->setWordWrap(true);
        m_edgeHealthLbl->setTextFormat(Qt::RichText);
        p2Lay->addWidget(m_edgeHealthLbl);

        m_edgeDiffWidget = new HistoryDiffWidget(p2);
        m_edgeDiffWidget->setShowReviewActions(false);
        p2Lay->addWidget(m_edgeDiffWidget, 1);

        auto* btnRow = new QHBoxLayout();
        btnRow->setSpacing(6);
        m_btnOpenSource = new QPushButton(tr("Open Source"), p2);
        m_btnOpenTarget = new QPushButton(tr("Open Target"), p2);
        btnRow->addWidget(m_btnOpenSource);
        btnRow->addWidget(m_btnOpenTarget);
        p2Lay->addLayout(btnRow);

        m_btnMarkReviewed = new QPushButton(IconProvider::tests(), tr("Mark Suspect Reviewed"), p2);
        p2Lay->addWidget(m_btnMarkReviewed);

        m_inspectorStack->addWidget(p2);
    }

    m_splitter->addWidget(m_inspectorGroup);
    m_splitter->setStretchFactor(0, 72);
    m_splitter->setStretchFactor(1, 28);
    m_splitter->setSizes({900, 350});
    rootLay->addWidget(m_splitter, 1);

    // -----------------------------------------------------------------------
    // Signals
    // -----------------------------------------------------------------------
    connect(btnFit, &QPushButton::clicked, m_graph, &TraceabilityGraphWidget::fitGraphToView);
    connect(btnZoomIn, &QPushButton::clicked, m_graph, &TraceabilityGraphWidget::zoomIn);
    connect(btnZoomOut, &QPushButton::clicked, m_graph, &TraceabilityGraphWidget::zoomOut);
    connect(btnResetZoom, &QPushButton::clicked, m_graph, &TraceabilityGraphWidget::resetZoom);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &TraceabilityView::rebuildGraph);
    for (auto* cb : {m_chkReq, m_chkTasks, m_chkTests, m_chkFmea, m_chkWiki}) {
        connect(cb, &QCheckBox::toggled, this, &TraceabilityView::rebuildGraph);
    }
    connect(m_relationCombo, &QComboBox::currentIndexChanged, this, &TraceabilityView::rebuildGraph);
    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this]() {
        const int mode = m_modeCombo->currentData().toInt();
        m_depthSpin->setEnabled(mode == ModeFocusNeighborhood);
        if (mode == ModeFocusNeighborhood && m_focusArtifactId.isEmpty() && !m_selectedArtifactId.isEmpty()) {
            m_focusArtifactId = m_selectedArtifactId;
        }
        rebuildGraph();
    });
    connect(m_depthSpin, qOverload<int>(&QSpinBox::valueChanged), this, &TraceabilityView::rebuildGraph);
    connect(m_groupCombo, &QComboBox::currentIndexChanged, this, [this]() {
        const auto mode = static_cast<TraceabilityGraphWidget::GraphGroupingMode>(m_groupCombo->currentData().toInt());
        m_graph->setGroupingMode(mode);
        rebuildGraph();
    });
    connect(m_labelCombo, &QComboBox::currentIndexChanged, this, [this]() {
        const auto mode = static_cast<TraceabilityGraphWidget::NodeDisplayMode>(m_labelCombo->currentData().toInt());
        AppSettings::store().setValue(
            QStringLiteral("traceability/labelMode"),
            mode == TraceabilityGraphWidget::NodeDisplayMode::IdFirst ? QStringLiteral("id_first")
                                                                      : QStringLiteral("title_first"));
        m_graph->setDisplayMode(mode);
    });
    connect(m_chkEdgeLabels, &QCheckBox::toggled, m_graph, &TraceabilityGraphWidget::setShowAllEdgeLabels);

    connect(m_graph, &TraceabilityGraphWidget::nodeSelected, this, [this](const QString& id) {
        m_selectedArtifactId = id;
        m_hasSelectedEdge = false;
        showNodeInspector(id);
        emit artifactSelected(id);
    });
    connect(m_graph, &TraceabilityGraphWidget::nodeActivated, this, [this](const QString& id) {
        emit openArtifactRequested(id);
    });
    connect(m_graph, &TraceabilityGraphWidget::edgeSelected, this, [this](const IndexedLinkRecord& link) {
        m_selectedEdge = link;
        m_hasSelectedEdge = true;
        showEdgeInspector(link);
    });
    connect(m_graph, &TraceabilityGraphWidget::selectionCleared, this, [this]() {
        m_hasSelectedEdge = false;
        showEmptyInspector();
    });

    connect(m_btnOpenNode, &QPushButton::clicked, this, [this]() {
        if (!m_selectedArtifactId.isEmpty()) {
            emit openArtifactRequested(m_selectedArtifactId);
        }
    });
    connect(m_btnFocusNeighborhood, &QPushButton::clicked, this, [this]() {
        if (m_selectedArtifactId.isEmpty()) return;
        m_focusArtifactId = m_selectedArtifactId;
        const QSignalBlocker blocker(m_modeCombo);
        const int idx = m_modeCombo->findData(static_cast<int>(ModeFocusNeighborhood));
        if (idx >= 0) m_modeCombo->setCurrentIndex(idx);
        m_depthSpin->setEnabled(true);
        m_btnClearFocus->setEnabled(true);
        rebuildGraph();
    });
    connect(m_btnClearFocus, &QPushButton::clicked, this, [this]() {
        m_focusArtifactId.clear();
        m_btnClearFocus->setEnabled(false);
        const QSignalBlocker blocker(m_modeCombo);
        m_modeCombo->setCurrentIndex(0);
        m_depthSpin->setEnabled(false);
        rebuildGraph();
    });

    connect(m_btnOpenSource, &QPushButton::clicked, this, [this]() {
        if (m_hasSelectedEdge && !m_selectedEdge.sourceId.isEmpty()) {
            emit openArtifactRequested(m_selectedEdge.sourceId);
        }
    });
    connect(m_btnOpenTarget, &QPushButton::clicked, this, [this]() {
        if (m_hasSelectedEdge && !m_selectedEdge.targetId.isEmpty()) {
            emit openArtifactRequested(m_selectedEdge.targetId);
        }
    });
    connect(m_btnMarkReviewed, &QPushButton::clicked, this, [this]() {
        if (!m_ws || !m_hasSelectedEdge || !m_selectedEdge.suspect) return;
        const IndexedLinkRecord reviewed = m_selectedEdge;
        if (m_ws->clearSuspectLink(reviewed.sourceId, reviewed.targetId, reviewed.relation, tr("Engineer"))) {
            refresh();
            // Re-inspect the updated edge if still present
            for (const auto& l : m_allLinks) {
                if (l.sourceId == reviewed.sourceId &&
                    l.targetId == reviewed.targetId &&
                    l.relation == reviewed.relation) {
                    m_selectedEdge = l;
                    m_hasSelectedEdge = true;
                    showEdgeInspector(l);
                    break;
                }
            }
        }
    });

    showEmptyInspector();
}

void TraceabilityView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void TraceabilityView::focusArtifact(const QString& artifactId) {
    if (artifactId.isEmpty()) return;
    m_selectedArtifactId = artifactId;
    m_focusArtifactId = artifactId;
    if (m_modeCombo) {
        const QSignalBlocker blocker(m_modeCombo);
        const int idx = m_modeCombo->findData(static_cast<int>(ModeFocusNeighborhood));
        if (idx >= 0) m_modeCombo->setCurrentIndex(idx);
    }
    if (m_depthSpin) m_depthSpin->setEnabled(true);
    if (m_btnClearFocus) m_btnClearFocus->setEnabled(true);
    rebuildGraph();
    m_graph->focusNode(artifactId);
    showNodeInspector(artifactId);
}

void TraceabilityView::refresh() {
    if (!m_ws || !m_ws->isOpen()) {
        m_allArtifacts.clear();
        m_allLinks.clear();
        m_graph->clearGraph();
        updateKpiSummary({}, {});
        showEmptyInspector();
        return;
    }

    m_allArtifacts = m_ws->allArtifacts(m_projectPath);
    m_allLinks = m_ws->allLinks(m_projectPath);
    syncProjectDisplayLabels();
    repopulateRelationCombo();
    rebuildGraph();

    // Refresh inspector if an item is still valid
    if (m_hasSelectedEdge) {
        bool found = false;
        for (const auto& l : m_allLinks) {
            if (l.sourceId == m_selectedEdge.sourceId &&
                l.targetId == m_selectedEdge.targetId &&
                l.relation == m_selectedEdge.relation) {
                m_selectedEdge = l;
                showEdgeInspector(l);
                found = true;
                break;
            }
        }
        if (!found) {
            m_hasSelectedEdge = false;
            showEmptyInspector();
        }
    } else if (!m_selectedArtifactId.isEmpty()) {
        bool found = false;
        for (const auto& a : m_allArtifacts) {
            if (a.id == m_selectedArtifactId) {
                found = true;
                break;
            }
        }
        if (found) showNodeInspector(m_selectedArtifactId);
        else showEmptyInspector();
    }
}

void TraceabilityView::repopulateRelationCombo() {
    const QString prevRel = m_relationCombo->currentData().toString();
    QSet<QString> relSet;
    for (const auto& l : m_allLinks) {
        if (!l.relation.isEmpty()) relSet.insert(l.relation);
    }
    QStringList rels = relSet.values();
    std::sort(rels.begin(), rels.end());

    const QSignalBlocker blocker(m_relationCombo);
    m_relationCombo->clear();
    m_relationCombo->addItem(tr("All Relations"), QString());
    for (const QString& r : rels) {
        m_relationCombo->addItem(r, r);
    }
    const int idx = m_relationCombo->findData(prevRel);
    m_relationCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

bool TraceabilityView::matchesTypeFilter(ArtifactType type) const {
    switch (type) {
    case ArtifactType::Requirement:
    case ArtifactType::RequirementSpec:
        return m_chkReq->isChecked();
    case ArtifactType::WorkItem:
        return m_chkTasks->isChecked();
    case ArtifactType::TestCase:
    case ArtifactType::TestSuite:
    case ArtifactType::TestPlan:
    case ArtifactType::TestExecution:
        return m_chkTests->isChecked();
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaAnalysis:
        return m_chkFmea->isChecked();
    case ArtifactType::WikiPage:
    case ArtifactType::Milestone:
    case ArtifactType::Baseline:
        return m_chkWiki->isChecked();
    }
    return true;
}

void TraceabilityView::syncProjectDisplayLabels() {
    QHash<QString, QString> labels;
    if (m_ws && m_ws->isOpen()) {
        const QStringList paths = m_ws->collectProjectAndSubprojectPaths(QString(), true);
        for (const QString& p : paths) {
            labels.insert(p.trimmed(), m_ws->projectDisplayLabel(p));
        }
        if (!labels.contains(QString())) {
            labels.insert(QString(), m_ws->projectDisplayLabel(QString()));
        }
        for (const auto& a : m_allArtifacts) {
            const QString key = a.projectPath.trimmed();
            if (!labels.contains(key)) {
                labels.insert(key, m_ws->projectDisplayLabel(a.projectPath));
            }
        }
    }
    m_graph->setProjectDisplayLabels(labels);
}

void TraceabilityView::rebuildGraph() {
    if (!m_ws || !m_ws->isOpen()) {
        m_graph->clearGraph();
        updateKpiSummary({}, {});
        return;
    }

    const QString query = m_searchEdit->text().trimmed();
    const QString relFilter = m_relationCombo->currentData().toString();
    const int mode = m_modeCombo->currentData().toInt();

    // Filter links by relation
    QList<IndexedLinkRecord> linksByRel;
    for (const auto& l : m_allLinks) {
        if (!relFilter.isEmpty() && l.relation != relFilter) continue;
        if (mode == ModeSuspectOnly && !l.suspect && !l.broken) continue;
        linksByRel.append(l);
    }

    // Build connected/suspect sets from filtered links
    QSet<QString> connectedIds;
    QSet<QString> suspectIds;
    for (const auto& l : linksByRel) {
        connectedIds.insert(l.sourceId);
        connectedIds.insert(l.targetId);
        if (l.suspect || l.broken) {
            suspectIds.insert(l.sourceId);
            suspectIds.insert(l.targetId);
        }
    }

    // Filter artifacts by type, search, and mode
    QList<IndexedArtifactSummary> filteredArtifacts;
    QSet<QString> allowedIds;
    for (const auto& a : m_allArtifacts) {
        if (!matchesTypeFilter(a.type)) continue;
        const QString projLabel = m_ws->projectDisplayLabel(a.projectPath);
        const QString dispId = formatArtifactDisplayId(a.id, a.type, projLabel, a.projectPath);
        if (!query.isEmpty() &&
            !a.id.contains(query, Qt::CaseInsensitive) &&
            !dispId.contains(query, Qt::CaseInsensitive) &&
            !a.title.contains(query, Qt::CaseInsensitive) &&
            !a.projectPath.contains(query, Qt::CaseInsensitive) &&
            !projLabel.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        if (mode == ModeConnectedOnly && !connectedIds.contains(a.id)) continue;
        if (mode == ModeSuspectOnly && !suspectIds.contains(a.id)) continue;
        if (mode == ModeOrphansOnly && connectedIds.contains(a.id)) continue;

        filteredArtifacts.append(a);
        allowedIds.insert(a.id);
    }

    // Filter links to those whose source is in allowedIds (and target is in allowedIds or broken)
    QList<IndexedLinkRecord> filteredLinks;
    for (const auto& l : linksByRel) {
        if (allowedIds.contains(l.sourceId) && (allowedIds.contains(l.targetId) || l.broken)) {
            filteredLinks.append(l);
        }
    }

    updateKpiSummary(filteredArtifacts, filteredLinks);

    if (mode == ModeFocusNeighborhood) {
        QString focusId = !m_focusArtifactId.isEmpty() ? m_focusArtifactId : m_selectedArtifactId;
        if (focusId.isEmpty() && !filteredArtifacts.isEmpty()) {
            focusId = filteredArtifacts.first().id;
        }
        if (!focusId.isEmpty()) {
            // Pass all type-matched artifacts so neighborhood hops aren't clipped by search box
            m_graph->setLocalGraph(focusId, m_allArtifacts, linksByRel, m_depthSpin->value());
            m_btnClearFocus->setEnabled(true);
            return;
        }
    }

    m_btnClearFocus->setEnabled(!m_focusArtifactId.isEmpty());
    m_graph->setGlobalGraph(filteredArtifacts, filteredLinks, m_focusArtifactId);
}

void TraceabilityView::updateKpiSummary(const QList<IndexedArtifactSummary>& artifacts,
                                        const QList<IndexedLinkRecord>& links) {
    int suspectCount = 0;
    int brokenCount = 0;
    QSet<QString> linkedIds;
    for (const auto& l : links) {
        if (l.suspect) ++suspectCount;
        if (l.broken) ++brokenCount;
        linkedIds.insert(l.sourceId);
        linkedIds.insert(l.targetId);
    }
    int orphanCount = 0;
    for (const auto& a : artifacts) {
        if (!linkedIds.contains(a.id)) ++orphanCount;
    }

    m_kpiLabel->setText(
        tr("Artifacts: %1  |  Links: %2  |  Suspect: %3  |  Broken: %4  |  Orphans: %5")
            .arg(artifacts.size())
            .arg(links.size())
            .arg(suspectCount)
            .arg(brokenCount)
            .arg(orphanCount));
}

void TraceabilityView::showEmptyInspector() {
    m_inspectorGroup->setTitle(tr("Traceability Inspector"));
    m_inspectorStack->setCurrentIndex(0);
}

void TraceabilityView::showNodeInspector(const QString& artifactId) {
    if (!m_ws || !m_ws->isOpen() || artifactId.isEmpty()) {
        showEmptyInspector();
        return;
    }

    const auto sum = m_ws->index().findArtifact(artifactId);
    if (!sum) {
        const QString missingDispId = formatArtifactDisplayId(artifactId, ArtifactType::WorkItem);
        m_inspectorGroup->setTitle(tr("Missing Artifact"));
        m_nodeIdLbl->setText(missingDispId);
        m_nodeTypeLbl->setText(tr("Missing / Broken Target"));
        m_nodeTitleLbl->setText(tr("Artifact does not exist in the current workspace."));
        m_nodeStatusLbl->setText(tr("Missing"));
        m_nodeVersionLbl->setText(QStringLiteral("—"));
        m_nodeProjectLbl->setText(QStringLiteral("—"));
        m_nodeOutgoingLbl->setText(QStringLiteral("0"));
        m_nodeIncomingLbl->setText(QString::number(m_ws->index().incomingLinks(artifactId).size()));
        m_nodeSuspectLbl->setText(QStringLiteral("0"));
        m_btnOpenNode->setEnabled(false);
        m_btnFocusNeighborhood->setEnabled(false);
        m_inspectorStack->setCurrentIndex(1);
        return;
    }

    const auto outLinks = m_ws->index().outgoingLinks(artifactId);
    const auto inLinks = m_ws->index().incomingLinks(artifactId);
    int suspectCnt = 0;
    for (const auto& l : outLinks) if (l.suspect) ++suspectCnt;
    for (const auto& l : inLinks) if (l.suspect) ++suspectCnt;

    const QString projLabel = m_ws->projectDisplayLabel(sum->projectPath);
    const QString displayId = formatArtifactDisplayId(sum->id, sum->type, projLabel, sum->projectPath);
    m_inspectorGroup->setTitle(tr("Artifact: %1").arg(displayId));
    m_nodeIdLbl->setText(displayId);
    m_nodeTypeLbl->setText(artifactTypeDisplayName(sum->type));
    m_nodeTitleLbl->setText(sum->title.isEmpty() ? tr("(Untitled)") : sum->title);
    m_nodeStatusLbl->setText(sum->status.isEmpty() ? QStringLiteral("—") : sum->status);
    m_nodeVersionLbl->setText(formatVersionStr(sum->version));
    m_nodeProjectLbl->setText(projLabel);
    m_nodeOutgoingLbl->setText(QString::number(outLinks.size()));
    m_nodeIncomingLbl->setText(QString::number(inLinks.size()));
    m_nodeSuspectLbl->setText(QString::number(suspectCnt));

    m_btnOpenNode->setEnabled(true);
    m_btnFocusNeighborhood->setEnabled(true);
    m_btnClearFocus->setEnabled(!m_focusArtifactId.isEmpty() ||
                                m_modeCombo->currentData().toInt() == ModeFocusNeighborhood);
    m_inspectorStack->setCurrentIndex(1);
}

void TraceabilityView::showEdgeInspector(const IndexedLinkRecord& link) {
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

    m_inspectorGroup->setTitle(tr("Traceability Link"));
    m_edgeSummaryLbl->setText(
        QStringLiteral("<b>%1</b> — [<i>%2</i>] → <b>%3</b>")
            .arg(srcDisp.toHtmlEscaped(),
                 link.relation.toHtmlEscaped(),
                 dstDisp.toHtmlEscaped()));

    if (link.broken) {
        m_edgeHealthLbl->setText(
            tr("<b>Status:</b> Broken link — target artifact <b>%1</b> was not found in the workspace.")
                .arg(dstDisp.toHtmlEscaped()));
        m_edgeDiffWidget->clear(tr("Cannot compute diff for a broken link."));
        m_edgeDiffWidget->setVisible(false);
        m_btnMarkReviewed->setVisible(false);
        m_btnOpenTarget->setEnabled(false);
    } else if (link.suspect && m_ws) {
        m_edgeHealthLbl->setText(
            tr("<b>Status:</b> Suspect link — target changed from %1 to %2.")
                .arg(formatVersionStr(link.recordedVersion).toHtmlEscaped(),
                     formatVersionStr(link.currentTargetVersion).toHtmlEscaped()));
        const auto diff = m_ws->suspectLinkDiff(link.targetId, link.recordedHash, link.recordedVersion);
        m_edgeDiffWidget->setSuspectDiff(link, diff);
        m_edgeDiffWidget->setVisible(true);
        m_btnMarkReviewed->setVisible(true);
        m_btnMarkReviewed->setEnabled(true);
        m_btnOpenTarget->setEnabled(true);
    } else {
        QString okMsg = tr("<b>Status:</b> Link is up to date (verified at %1).")
                            .arg(formatVersionStr(link.recordedVersion).toHtmlEscaped());
        if (!link.suspectClearedAt.isEmpty()) {
            okMsg += tr("<br>Last reviewed: %1 by %2")
                         .arg(link.suspectClearedAt.toHtmlEscaped(),
                              link.suspectClearedBy.isEmpty() ? tr("Engineer") : link.suspectClearedBy.toHtmlEscaped());
        }
        m_edgeHealthLbl->setText(okMsg);
        m_edgeDiffWidget->clear(tr("No unreviewed changes on target artifact."));
        m_edgeDiffWidget->setVisible(false);
        m_btnMarkReviewed->setVisible(false);
        m_btnOpenTarget->setEnabled(true);
    }

    m_btnOpenSource->setEnabled(!link.sourceId.isEmpty());
    m_inspectorStack->setCurrentIndex(2);
}

} // namespace plm
