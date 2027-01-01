#include "ui/views/TraceabilityView.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/TraceabilityGraphWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

TraceabilityView::TraceabilityView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    // -----------------------------------------------------------------------
    // Structured 2-Row Edge-to-Edge Module Command Bar (matches ModuleToolbarHelper)
    //   Row 1: View: [Mode v] [Hops] [Clear Focus] | [🔍 Filter graph...] | Relation: [All v] <stretch> | [-] [100%] [+] [Fit]
    //   Row 2: Types: [Req] [Tasks] [Tests] [FMEA] [Wiki] | Layout: [Group v] [Labels v] [Edge Labels] <stretch> KPI
    // -----------------------------------------------------------------------
    auto* toolbarFrame = new QFrame(this);
    toolbarFrame->setObjectName(QStringLiteral("ModuleToolbarFrame"));
    toolbarFrame->setFrameShape(QFrame::NoFrame);
    toolbarFrame->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* tbOuterLay = new QVBoxLayout(toolbarFrame);
    tbOuterLay->setContentsMargins(0, 0, 0, 0);
    tbOuterLay->setSpacing(0);

    // Row 1: Primary Navigation, Search, Relation & Zoom
    auto* row1Widget = new QWidget(toolbarFrame);
    auto* row1Lay = new QHBoxLayout(row1Widget);
    row1Lay->setContentsMargins(8, 4, 8, 4);
    row1Lay->setSpacing(6);
    row1Lay->setAlignment(Qt::AlignVCenter);

    row1Lay->addWidget(makeToolbarLabel(tr("View:"), row1Widget));

    m_modeCombo = new QComboBox(row1Widget);
    m_modeCombo->setMinimumWidth(155);
    m_modeCombo->setMaximumWidth(215);
    m_modeCombo->addItem(tr("All Items"), static_cast<int>(ModeAllItems));
    m_modeCombo->addItem(tr("Connected Only"), static_cast<int>(ModeConnectedOnly));
    m_modeCombo->addItem(tr("Suspect Links Only"), static_cast<int>(ModeSuspectOnly));
    m_modeCombo->addItem(tr("Orphans Only"), static_cast<int>(ModeOrphansOnly));
    m_modeCombo->addItem(tr("Focus Selected Neighborhood"), static_cast<int>(ModeFocusNeighborhood));
    styleToolbarInput(m_modeCombo);
    row1Lay->addWidget(m_modeCombo);

    m_depthSpin = new QSpinBox(row1Widget);
    m_depthSpin->setRange(1, 4);
    m_depthSpin->setValue(2);
    m_depthSpin->setPrefix(tr("Hops: "));
    m_depthSpin->setEnabled(false);
    m_depthSpin->setToolTip(tr("Upstream/downstream hop depth in Focus Selected Neighborhood mode"));
    styleToolbarInput(m_depthSpin);
    row1Lay->addWidget(m_depthSpin);

    m_btnClearFocus = new QPushButton(tr("Clear Focus"), row1Widget);
    m_btnClearFocus->setObjectName(QStringLiteral("TraceabilityClearFocusBtn"));
    m_btnClearFocus->setAutoDefault(false);
    m_btnClearFocus->setEnabled(false);
    m_btnClearFocus->setVisible(false);
    styleToolbarButton(m_btnClearFocus);
    row1Lay->addWidget(m_btnClearFocus);

    row1Lay->addWidget(makeToolbarSeparator(row1Widget));

    m_searchEdit = new QLineEdit(row1Widget);
    m_searchEdit->setPlaceholderText(tr("Filter graph..."));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->addAction(IconProvider::search(), QLineEdit::LeadingPosition);
    m_searchEdit->setMinimumWidth(170);
    m_searchEdit->setMaximumWidth(260);
    styleToolbarInput(m_searchEdit);
    row1Lay->addWidget(m_searchEdit);

    row1Lay->addWidget(makeToolbarSeparator(row1Widget));
    row1Lay->addWidget(makeToolbarLabel(tr("Relation:"), row1Widget));

    m_relationCombo = new QComboBox(row1Widget);
    m_relationCombo->setMinimumWidth(120);
    m_relationCombo->setMaximumWidth(175);
    m_relationCombo->setToolTip(tr("Filter edges by traceability relationship"));
    m_relationCombo->addItem(tr("All Relations"), QString());
    styleToolbarInput(m_relationCombo);
    row1Lay->addWidget(m_relationCombo);

    row1Lay->addStretch(1);
    row1Lay->addWidget(makeToolbarSeparator(row1Widget));

    auto* btnZoomOut = new QPushButton(tr("-"), row1Widget);
    auto* btnResetZoom = new QPushButton(tr("100%"), row1Widget);
    auto* btnZoomIn = new QPushButton(tr("+"), row1Widget);
    auto* btnFit = new QPushButton(tr("Fit"), row1Widget);
    styleToolbarButton(btnZoomOut, true);
    styleToolbarButton(btnResetZoom);
    styleToolbarButton(btnZoomIn, true);
    styleToolbarButton(btnFit);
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

    new ToolbarSeparatorSynchronizer(row1Widget, row1Lay);
    tbOuterLay->addWidget(row1Widget);
    tbOuterLay->addWidget(makeToolbarBottomDivider(toolbarFrame));

    // Row 2: Artifact Types & Graph Layout / Display Options
    auto* row2Widget = new QWidget(toolbarFrame);
    auto* row2Lay = new QHBoxLayout(row2Widget);
    row2Lay->setContentsMargins(8, 3, 8, 4);
    row2Lay->setSpacing(6);
    row2Lay->setAlignment(Qt::AlignVCenter);

    row2Lay->addWidget(makeToolbarLabel(tr("Types:"), row2Widget));

    m_chkReq = new QCheckBox(tr("Req"), row2Widget);
    m_chkTasks = new QCheckBox(tr("Tasks"), row2Widget);
    m_chkTests = new QCheckBox(tr("Tests"), row2Widget);
    m_chkFmea = new QCheckBox(tr("FMEA"), row2Widget);
    m_chkWiki = new QCheckBox(tr("Wiki"), row2Widget);
    for (auto* cb : {m_chkReq, m_chkTasks, m_chkTests, m_chkFmea, m_chkWiki}) {
        cb->setChecked(true);
        row2Lay->addWidget(cb);
    }

    row2Lay->addWidget(makeToolbarSeparator(row2Widget));
    row2Lay->addWidget(makeToolbarLabel(tr("Layout:"), row2Widget));

    m_groupCombo = new QComboBox(row2Widget);
    m_groupCombo->setObjectName(QStringLiteral("TraceabilityGroupCombo"));
    m_groupCombo->setMinimumWidth(160);
    m_groupCombo->setMaximumWidth(210);
    m_groupCombo->setToolTip(tr("Group graph columns by project/subproject or V-Model artifact type"));
    m_groupCombo->addItem(tr("Group: Project / Subproject"),
                          static_cast<int>(TraceabilityGraphWidget::GraphGroupingMode::ByProject));
    m_groupCombo->addItem(tr("Group: Type (V-Model)"),
                          static_cast<int>(TraceabilityGraphWidget::GraphGroupingMode::ByType));
    styleToolbarInput(m_groupCombo);
    row2Lay->addWidget(m_groupCombo);

    m_labelCombo = new QComboBox(row2Widget);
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
    styleToolbarInput(m_labelCombo);
    row2Lay->addWidget(m_labelCombo);

    m_chkEdgeLabels = new QCheckBox(tr("Edge Labels"), row2Widget);
    m_chkEdgeLabels->setObjectName(QStringLiteral("TraceabilityEdgeLabelsCheck"));
    m_chkEdgeLabels->setChecked(false);
    m_chkEdgeLabels->setToolTip(
        tr("Show relation labels on all arrows (suspect, broken, and hovered edges always display labels)"));
    row2Lay->addWidget(m_chkEdgeLabels);

    row2Lay->addStretch(1);

    // Compact KPI status right-aligned on Row 2
    m_kpiLabel = new QLabel(tr("Artifacts: 0  |  Links: 0  |  Suspect: 0  |  Broken: 0  |  Orphans: 0"), row2Widget);
    m_kpiLabel->setForegroundRole(QPalette::WindowText);
    row2Lay->addWidget(m_kpiLabel);

    new ToolbarSeparatorSynchronizer(row2Widget, row2Lay);
    tbOuterLay->addWidget(row2Widget);
    tbOuterLay->addWidget(makeToolbarBottomDivider(toolbarFrame));
    rootLay->addWidget(toolbarFrame);

    // -----------------------------------------------------------------------
    // 100% Full-Width Traceability Graph (Inspector unified in right-hand dock)
    // -----------------------------------------------------------------------
    m_graph = new TraceabilityGraphWidget(this);
    m_graph->setWorkspaceService(m_ws);
    m_graph->setGroupingMode(TraceabilityGraphWidget::GraphGroupingMode::ByProject);
    m_graph->setDisplayMode(idFirstInit ? TraceabilityGraphWidget::NodeDisplayMode::IdFirst
                                        : TraceabilityGraphWidget::NodeDisplayMode::TitleFirst);
    m_graph->setShowAllEdgeLabels(false);

    auto* contentLay = new QVBoxLayout();
    contentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                   kModuleContentMargin, kModuleContentMargin);
    contentLay->setSpacing(kModuleContentMargin);
    contentLay->addWidget(m_graph, 1);
    rootLay->addLayout(contentLay, 1);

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
        bool focusUpdated = false;
        if (mode == ModeFocusNeighborhood && m_focusArtifactId.isEmpty() && !m_selectedArtifactId.isEmpty()) {
            m_focusArtifactId = m_selectedArtifactId;
            focusUpdated = true;
        }
        rebuildGraph();
        if (focusUpdated) {
            emit focusSelectionChanged(m_focusArtifactId);
        }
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

    connect(m_btnClearFocus, &QPushButton::clicked, this, &TraceabilityView::clearFocus);

    connect(m_graph, &TraceabilityGraphWidget::nodeSelected, this, [this](const QString& id) {
        m_selectedArtifactId = id;
        emit artifactSelected(id);
    });
    connect(m_graph, &TraceabilityGraphWidget::nodeFocusRequested, this, &TraceabilityView::focusArtifact);
    connect(m_graph, &TraceabilityGraphWidget::artifactMutated, this, [this](const QString&) {
        scheduleRefresh();
    });
    connect(m_graph, &TraceabilityGraphWidget::nodeActivated, this, [this](const QString& id) {
        emit openArtifactRequested(id);
    });
    connect(m_graph, &TraceabilityGraphWidget::edgeSelected, this, [this](const IndexedLinkRecord& link) {
        emit edgeSelected(link);
    });
    connect(m_graph, &TraceabilityGraphWidget::selectionCleared, this, [this]() {
        m_selectedArtifactId.clear();
        emit selectionCleared();
    });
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
    if (m_btnClearFocus) {
        m_btnClearFocus->setEnabled(true);
        m_btnClearFocus->setVisible(true);
    }
    rebuildGraph();
    m_graph->focusNode(artifactId);
    emit artifactSelected(artifactId);
    emit focusSelectionChanged(artifactId);
}

void TraceabilityView::clearFocus() {
    m_focusArtifactId.clear();
    if (m_btnClearFocus) {
        m_btnClearFocus->setEnabled(false);
        m_btnClearFocus->setVisible(false);
    }
    if (m_modeCombo) {
        const QSignalBlocker blocker(m_modeCombo);
        m_modeCombo->setCurrentIndex(0);
    }
    if (m_depthSpin) {
        m_depthSpin->setEnabled(false);
    }
    rebuildGraph();
    emit focusSelectionChanged(QString());
}

void TraceabilityView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void TraceabilityView::refresh() {
    m_refreshPending = false;
    if (!m_ws || !m_ws->isOpen()) {
        m_allArtifacts.clear();
        m_allLinks.clear();
        m_graph->clearGraph();
        updateKpiSummary({}, {});
        return;
    }

    m_allArtifacts = m_ws->allArtifacts(m_projectPath);
    m_allLinks = m_ws->allLinks(m_projectPath);
    syncProjectDisplayLabels();
    repopulateRelationCombo();
    rebuildGraph();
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
    case ArtifactType::TestBuild:
    case ArtifactType::TestExecution:
        return m_chkTests->isChecked();
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaMitigation:
    case ArtifactType::FmeaAnalysis:
        return m_chkFmea->isChecked();
    case ArtifactType::WikiPage:
    case ArtifactType::Milestone:
    case ArtifactType::Sprint:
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

    QList<IndexedLinkRecord> linksByRel;
    for (const auto& l : m_allLinks) {
        if (!relFilter.isEmpty() && l.relation != relFilter) continue;
        if (mode == ModeSuspectOnly && !l.suspect && !l.broken) continue;
        linksByRel.append(l);
    }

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
            m_graph->setLocalGraph(focusId, m_allArtifacts, linksByRel, m_depthSpin->value());
            if (m_btnClearFocus) {
                m_btnClearFocus->setEnabled(true);
                m_btnClearFocus->setVisible(true);
            }
            return;
        }
    }

    const bool hasFocus = !m_focusArtifactId.isEmpty();
    if (m_btnClearFocus) {
        m_btnClearFocus->setEnabled(hasFocus);
        m_btnClearFocus->setVisible(hasFocus);
    }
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

} // namespace plm
