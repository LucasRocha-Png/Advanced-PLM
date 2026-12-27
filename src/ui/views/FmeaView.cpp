#include "ui/views/FmeaView.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagPillDelegate.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {
constexpr int kRoleFmeaItemId    = Qt::UserRole;
constexpr int kRoleWorksheetId   = Qt::UserRole + 1;
constexpr int kRoleWorksheetProj = Qt::UserRole + 2;
constexpr int kColMitigatedBy    = 11;
constexpr int kColType           = 12;
constexpr int kColTags           = 13;

struct MitigatingArtifactEntry {
    QString id;
    QString title;
    ArtifactType type = ArtifactType::Requirement;
    QString subType;
    QString projectPath;
    QString moduleTitle;
    bool suspect = false;
    bool broken = false;
};

QColor priorityColor(const QString& ap) {
    if (ap == QLatin1String("High")) return QColor(255, 179, 179);
    if (ap == QLatin1String("Medium")) return QColor(255, 224, 130);
    if (ap == QLatin1String("Low")) return QColor(200, 230, 201);
    return {};
}

QColor emptyMatrixZoneColor(const QString& ap) {
    if (ap == QLatin1String("High")) return QColor(255, 228, 228);
    if (ap == QLatin1String("Medium")) return QColor(255, 244, 210);
    if (ap == QLatin1String("Low")) return QColor(232, 246, 232);
    return {};
}

QString formatMitigatedByPlainText(const QList<MitigatingArtifactEntry>& entries,
                                   const WorkspaceService* ws) {
    if (entries.isEmpty()) return {};
    QStringList parts;
    parts.reserve(entries.size());
    for (const auto& e : entries) {
        QString s = e.title.isEmpty() ? e.id : QStringLiteral("%1: %2").arg(e.id, e.title);
        if (!e.moduleTitle.isEmpty()) {
            s += QStringLiteral(" (In Module: %1)").arg(e.moduleTitle);
        } else if (ws && !e.projectPath.isEmpty()) {
            const QString proj = ws->projectDisplayLabel(e.projectPath);
            if (!proj.isEmpty()) {
                s += QStringLiteral(" (In Project: %1)").arg(proj);
            }
        }
        parts.append(s);
    }
    return parts.join(QStringLiteral("; "));
}

QString fmeaItemColumnText(const FmeaItem& f,
                           int col,
                           const QString& projectLabel,
                           const QString& mitigatedByText = {},
                           const QString& tagsText = {}) {
    switch (col) {
    case 0: return f.id;
    case 1: return f.failureMode;
    case 2: return projectLabel;
    case 3: return f.failureCause;
    case 4: return QString::number(f.severity);
    case 5: return QString::number(f.occurrence);
    case 6: return QString::number(f.detection);
    case 7: return QString::number(f.rpn());
    case 8: return f.actionPriority();
    case 9: return f.actionStatus;
    case 10:
        return f.hasPostEvaluation()
            ? QStringLiteral("%1 (%2)").arg(f.postRpn()).arg(f.postActionPriority())
            : QStringLiteral("—");
    case kColMitigatedBy:
        return mitigatedByText.isEmpty() ? QStringLiteral("—") : mitigatedByText;
    case kColType:
        return QObject::tr("Failure Mode");
    case kColTags:
        return tagsText;
    default: return {};
    }
}
} // namespace

FmeaView::FmeaView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    auto* btnCreate = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(tr("New Failure Mode..."), this, [this]() { promptNewFailureMode(); });
    createMenu->addAction(tr("New FMEA Worksheet..."), this, &FmeaView::promptNewWorksheet);
    btnCreate->setMenu(createMenu);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("fmea"),
        {
            {QStringLiteral("id"),             tr("ID"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("component"),      tr("Component"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("failureMode"),    tr("Failure Mode"),    FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("rootCause"),      tr("Root Cause"),      FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("actionPriority"), tr("Action Priority"), FilterFieldDef::Kind::Enum,
                {QStringLiteral("High"), QStringLiteral("Medium"), QStringLiteral("Low")}},
            {QStringLiteral("actionStatus"),   tr("Action Status"),   FilterFieldDef::Kind::Enum,
                {QStringLiteral("Open"), QStringLiteral("InProgress"),
                 QStringLiteral("Completed"), QStringLiteral("Verified")}},
            {QStringLiteral("classification"), tr("Classification"),  FilterFieldDef::Kind::Enum,
                {QStringLiteral("Safety"), QStringLiteral("SC"), QStringLiteral("CC"), QStringLiteral("None")}},
            {QStringLiteral("owner"),          tr("Owner"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),        tr("Project"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("severity"),       tr("Severity (S)"),    FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("occurrence"),     tr("Occurrence (O)"),  FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("detection"),      tr("Detection (D)"),   FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("rpn"),            tr("RPN"),             FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("mitigatedBy"),    tr("Mitigated By"),    FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("tags"),           tr("Tags"),            FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"),     tr("Has Suspect Links"), FilterFieldDef::Kind::Bool, {}}
        },
        {
            {tr("High Action Priority"), true, true,
                {{QStringLiteral("actionPriority"), QStringLiteral("eq"), QStringLiteral("High")}}},
            {tr("Unmitigated High AP"), true, true,
                {{QStringLiteral("actionPriority"), QStringLiteral("eq"), QStringLiteral("High")},
                 {QStringLiteral("actionStatus"), QStringLiteral("neq"), QStringLiteral("Completed")},
                 {QStringLiteral("actionStatus"), QStringLiteral("neq"), QStringLiteral("Verified")}}},
            {tr("Safety / Critical (SC/CC)"), true, true,
                {{QStringLiteral("classification"), QStringLiteral("in"), QStringLiteral("Safety, SC, CC")}}},
            {tr("RPN >= 150"), true, true,
                {{QStringLiteral("rpn"), QStringLiteral("gte"), QStringLiteral("150")}}}
        },
        this);

    m_analysisFilter = new QComboBox(this);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(tr("Search..."));

    m_filterFieldCombo = new QComboBox(this);

    m_includeSubsCheck = new QCheckBox(tr("Include Subprojects"), this);
    m_includeSubsCheck->setChecked(true);

    m_flatListCheck = new QCheckBox(tr("Flat List"), this);
    m_flatListCheck->setToolTip(tr("Flatten parent-child hierarchy for global column sorting"));
    m_flatListCheck->setChecked(AppSettings::fmeaFlatList());

    auto* btnCols = new QPushButton(tr("Columns ▾"), this);

    m_analysisFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_analysisFilter->setMinimumContentsLength(14);
    m_analysisFilter->setMaximumWidth(175);

    root->addWidget(buildStandardModuleToolbar(this, {
        btnCreate,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        m_analysisFilter,
        m_filterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        btnCols
    }));
    root->addWidget(m_filterBar);

    m_tabs = new QTabWidget(this);

    auto* tableTab = new QWidget(m_tabs);
    auto* tableLay = new QVBoxLayout(tableTab);
    tableLay->setContentsMargins(0, 0, 0, 0);

    auto* connTree = new ConnectedTreeWidget(tableTab);
    m_tree = connTree;
    m_tree->setIndentation(18);
    m_tree->setColumnCount(14);
    m_tree->setHeaderLabels({
        tr("ID"),
        tr("Title / Failure Mode"),
        tr("Project"),
        tr("Root Cause"),
        tr("S"),
        tr("O"),
        tr("D"),
        tr("RPN"),
        tr("Action Priority"),
        tr("Mitigation Status"),
        tr("Residual Risk"),
        tr("Mitigated By"),
        tr("Type"),
        tr("Tags")
    });
    m_tree->setItemDelegateForColumn(8, new BeveledBadgeDelegate(BadgeMode::Risk, m_tree));
    m_tree->setItemDelegateForColumn(9, new BeveledBadgeDelegate(BadgeMode::Status, m_tree));
    m_tree->setItemDelegateForColumn(10, new BeveledBadgeDelegate(BadgeMode::Risk, m_tree));
    m_tree->setItemDelegateForColumn(kColTags, new TagPillDelegate(m_tree));
    if (auto* hdrItem = m_tree->headerItem()) {
        hdrItem->setToolTip(kColMitigatedBy,
                            tr("Direct links to mitigating artifacts (outgoing mitigated_by / incoming mitigates)"));
    }
    connTree->setHierarchySettingsKey(QStringLiteral("fmea/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSortIndicatorShown(true);
    m_tree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    configureInteractiveHeader(m_tree->header(), 40);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    tableLay->addWidget(m_tree, 1);

    auto* matrixTab = new QWidget(m_tabs);
    setupMatrixTab(matrixTab);

    m_tabs->addTab(tableTab, IconProvider::fmeaWorksheet(), tr("Failure Modes (Table)"));
    m_tabs->addTab(matrixTab, IconProvider::dashboard(), tr("Risk Matrix (S × O)"));
    root->addWidget(m_tabs, 1);

    m_colHelper = new ConfigurableColumnsHelper(m_tree->header(), QStringLiteral("fmea_tree"), {2}, this);
    syncFilterFieldCombo();

    connect(m_colHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        syncFilterFieldCombo();
        rebuildTree();
    });
    connect(btnCols, &QPushButton::clicked, this, [this, btnCols]() { m_colHelper->showColumnsMenuUnder(btnCols); });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &FmeaView::showContextMenu);

    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &FmeaView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setFmeaFlatList(v);
        rebuildTree();
    });
    connect(m_analysisFilter, &QComboBox::currentIndexChanged, this, &FmeaView::rebuildTree);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &FmeaView::rebuildTree);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &FmeaView::rebuildTree);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &FmeaView::rebuildTree);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        const QString id = cur->data(0, Qt::UserRole).toString();
        if (!id.isEmpty()) {
            m_currentItemId = id;
            emit artifactSelected(id);
        }
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString id = item->data(0, Qt::UserRole).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });
}

void FmeaView::setupMatrixTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    auto* topStrip = new QHBoxLayout();
    m_matrixInitialRadio = new QRadioButton(tr("Initial Risk (Pre-Mitigation)"), tab);
    m_matrixResidualRadio = new QRadioButton(tr("Residual Risk (Post-Mitigation)"), tab);
    m_matrixInitialRadio->setChecked(true);
    topStrip->addWidget(m_matrixInitialRadio);
    topStrip->addWidget(m_matrixResidualRadio);
    topStrip->addStretch();

    auto addLegendBadge = [&](const QString& label, const QColor& color) {
        auto* swatch = new QLabel(tab);
        swatch->setFixedSize(14, 14);
        swatch->setStyleSheet(QStringLiteral("background-color: %1; border: 1px solid #888;").arg(color.name()));
        topStrip->addWidget(swatch);
        topStrip->addWidget(new QLabel(label, tab));
        topStrip->addSpacing(8);
    };
    addLegendBadge(tr("High"), priorityColor(QStringLiteral("High")));
    addLegendBadge(tr("Medium"), priorityColor(QStringLiteral("Medium")));
    addLegendBadge(tr("Low"), priorityColor(QStringLiteral("Low")));
    lay->addLayout(topStrip);

    auto* split = new QSplitter(Qt::Horizontal, tab);

    m_matrixTable = new QTableWidget(10, 10, split);
    m_matrixTable->setObjectName(QStringLiteral("FmeaRiskMatrixTable"));
    m_matrixTable->setShowGrid(true);
    m_matrixTable->setGridStyle(Qt::SolidLine);
    m_matrixTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_matrixTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_matrixTable->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_matrixTable->setWordWrap(true);

    QStringList vHeaders;
    QStringList hHeaders;
    for (int i = 0; i < 10; ++i) {
        vHeaders.append(QStringLiteral("S=%1").arg(10 - i));
        hHeaders.append(QStringLiteral("O=%1").arg(i + 1));
    }
    m_matrixTable->setVerticalHeaderLabels(vHeaders);
    m_matrixTable->setHorizontalHeaderLabels(hHeaders);
    m_matrixTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_matrixTable->horizontalHeader()->setMinimumSectionSize(48);
    m_matrixTable->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_matrixTable->verticalHeader()->setMinimumSectionSize(36);
    m_matrixTable->setStyleSheet(QStringLiteral("QTableWidget { gridline-color: #9aa0a6; }"));

    for (int r = 0; r < 10; ++r) {
        for (int c = 0; c < 10; ++c) {
            auto* it = new QTableWidgetItem();
            it->setTextAlignment(Qt::AlignCenter);
            m_matrixTable->setItem(r, c, it);
        }
    }

    auto* rightBox = new QGroupBox(tr("Failure Modes in Selected Cell"), split);
    auto* rightLay = new QVBoxLayout(rightBox);
    rightLay->setContentsMargins(8, 8, 8, 8);
    rightLay->setSpacing(6);

    m_matrixCellLabel = new QLabel(tr("Click any cell in the matrix to inspect its failure modes."), rightBox);
    m_matrixCellLabel->setWordWrap(true);
    m_matrixList = new QListWidget(rightBox);
    m_matrixList->setObjectName(QStringLiteral("FmeaRiskMatrixList"));
    m_matrixList->setAlternatingRowColors(AppSettings::alternatingRowColors());
    rightLay->addWidget(m_matrixCellLabel);
    rightLay->addWidget(m_matrixList, 1);

    split->addWidget(m_matrixTable);
    split->addWidget(rightBox);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    lay->addWidget(split, 1);

    connect(m_matrixInitialRadio, &QRadioButton::toggled, this, &FmeaView::rebuildMatrix);
    connect(m_matrixResidualRadio, &QRadioButton::toggled, this, &FmeaView::rebuildMatrix);
    connect(m_matrixTable, &QTableWidget::cellClicked, this, &FmeaView::populateMatrixCellList);
    connect(m_matrixTable, &QTableWidget::currentCellChanged, this, [this](int curRow, int curCol, int, int) {
        if (curRow >= 0 && curCol >= 0) populateMatrixCellList(curRow, curCol);
    });
    connect(m_matrixList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const QString id = item->data(Qt::UserRole).toString();
        if (!id.isEmpty()) {
            m_currentItemId = id;
            emit artifactSelected(id);
        }
    });
    connect(m_matrixList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* cur, QListWidgetItem*) {
        if (!cur) return;
        const QString id = cur->data(Qt::UserRole).toString();
        if (!id.isEmpty()) {
            m_currentItemId = id;
            emit artifactSelected(id);
        }
    });
    connect(m_matrixList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const QString id = item->data(Qt::UserRole).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });
}

void FmeaView::syncFilterFieldCombo() {
    if (!m_filterFieldCombo || !m_tree) return;
    QHeaderView* header = m_tree->header();
    if (!header || !header->model()) return;

    const int prevCol = (m_filterFieldCombo->count() > 0) ? m_filterFieldCombo->currentData().toInt() : -1;
    QSignalBlocker blocker(m_filterFieldCombo);
    m_filterFieldCombo->clear();
    m_filterFieldCombo->addItem(tr("All Visible Columns"), -1);
    for (int vis = 0; vis < header->count(); ++vis) {
        const int logicalIdx = header->logicalIndex(vis);
        if (logicalIdx < 0 || header->isSectionHidden(logicalIdx)) continue;
        const QString label = header->model()->headerData(logicalIdx, Qt::Horizontal).toString();
        m_filterFieldCombo->addItem(label.isEmpty() ? tr("Column %1").arg(logicalIdx + 1) : label, logicalIdx);
    }
    const int restoreIdx = m_filterFieldCombo->findData(prevCol);
    m_filterFieldCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
}

void FmeaView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void FmeaView::selectArtifact(const QString& id) {
    m_currentItemId = id;
    if (m_tabs) m_tabs->setCurrentIndex(0);
    auto findInTree = [&](const auto& self, QTreeWidgetItem* p) -> QTreeWidgetItem* {
        if (p->data(0, Qt::UserRole).toString() == id) return p;
        for (int i = 0; i < p->childCount(); ++i) {
            if (auto* r = self(self, p->child(i))) return r;
        }
        return nullptr;
    };
    auto trySelect = [&]() -> bool {
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            if (auto* found = findInTree(findInTree, m_tree->topLevelItem(i))) {
                for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
                    p->setExpanded(true);
                }
                m_tree->setCurrentItem(found);
                m_tree->scrollToItem(found, QAbstractItemView::PositionAtCenter);
                m_tree->setFocus();
                return true;
            }
        }
        return false;
    };
    if (!trySelect()) {
        bool changed = false;
        if (m_filterEdit && !m_filterEdit->text().isEmpty()) {
            const QSignalBlocker b(m_filterEdit);
            m_filterEdit->clear();
            changed = true;
        }
        if (m_analysisFilter && m_analysisFilter->currentIndex() != 0) {
            const QSignalBlocker b(m_analysisFilter);
            m_analysisFilter->setCurrentIndex(0);
            changed = true;
        }
        if (m_filterBar && m_filterBar->hasActiveFilters()) {
            const QSignalBlocker b(m_filterBar);
            m_filterBar->clearFilters();
            changed = true;
        }
        if (changed) {
            rebuildTree();
            trySelect();
        }
    }
}

void FmeaView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::fmeaFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_analyses = m_ws->collectFmeaAnalyses(m_projectPath, incSubs);
    m_items = m_ws->collectFmeaItems(m_projectPath, incSubs);

    const QString prev = m_analysisFilter->currentData().toString();
    m_analysisFilter->blockSignals(true);
    m_analysisFilter->clear();
    m_analysisFilter->addItem(tr("All FMEA Worksheets (%1)").arg(m_analyses.size()), QString());
    for (const auto& a : m_analyses) {
        m_analysisFilter->addItem(
            QStringLiteral("%1 — %2 [%3]").arg(a.id, a.title, m_ws->projectDisplayLabel(a.projectPath)),
            a.id);
    }
    const int idx = m_analysisFilter->findData(prev);
    if (idx >= 0) m_analysisFilter->setCurrentIndex(idx);
    m_analysisFilter->blockSignals(false);

    if (m_filterBar) {
        QMap<QString, QStringList> suggestions;
        QSet<QString> fmeaIds;
        fmeaIds.reserve(m_items.size());
        for (const auto& f : m_items) {
            fmeaIds.insert(f.id);
            suggestions[QStringLiteral("id")].append(f.id);
            suggestions[QStringLiteral("component")].append(f.itemComponent);
            suggestions[QStringLiteral("failureMode")].append(f.failureMode);
            suggestions[QStringLiteral("rootCause")].append(f.failureCause);
            suggestions[QStringLiteral("owner")].append(f.actionOwner);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(f.projectPath));
            suggestions[QStringLiteral("severity")].append(QString::number(f.severity));
            suggestions[QStringLiteral("occurrence")].append(QString::number(f.occurrence));
            suggestions[QStringLiteral("detection")].append(QString::number(f.detection));
            suggestions[QStringLiteral("rpn")].append(QString::number(f.rpn()));
        }
        auto& mitigatedSugg = suggestions[QStringLiteral("mitigatedBy")];
        for (const auto& lk : m_ws->index().allLinks()) {
            if (lk.relation == QLatin1String("mitigated_by") && fmeaIds.contains(lk.sourceId)) {
                mitigatedSugg.append(lk.targetTitle.isEmpty()
                    ? lk.targetId
                    : QStringLiteral("%1: %2").arg(lk.targetId, lk.targetTitle));
            } else if (lk.relation == QLatin1String("mitigates") && fmeaIds.contains(lk.targetId)) {
                mitigatedSugg.append(lk.sourceTitle.isEmpty()
                    ? lk.sourceId
                    : QStringLiteral("%1: %2").arg(lk.sourceId, lk.sourceTitle));
            }
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_filterBar->setAllFieldSuggestions(suggestions);
    }

    rebuildTree();
}

void FmeaView::rebuildTree() {
    const bool wasSorting = m_tree->isSortingEnabled();
    m_tree->setSortingEnabled(false);
    m_tree->clear();
    m_filteredItems.clear();
    if (!m_ws || !m_ws->isOpen()) {
        m_tree->setSortingEnabled(wasSorting);
        rebuildMatrix();
        return;
    }

    const QString wsFilter = m_analysisFilter->currentData().toString();
    const QString q = m_filterEdit->text().trimmed().toLower();
    const int colIdx = m_filterFieldCombo ? m_filterFieldCombo->currentData().toInt() : -1;
    const bool boldHeaders = AppSettings::fmeaBoldHeaders();
    const bool flatList = AppSettings::fmeaFlatList();
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const QFont boldFont = AppSettings::makeBoldFont(m_tree->font());
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    QSet<QString> suspectIds;
    if (useCustomFilter) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    // Build lookup maps for the "Mitigated By" direct-link column
    QSet<QString> visibleFmeaIds;
    visibleFmeaIds.reserve(m_items.size());
    for (const auto& f : m_items) {
        visibleFmeaIds.insert(f.id);
    }

    QHash<QString, QString> artifactSubTypes;
    for (const auto& a : m_ws->index().allArtifacts()) {
        artifactSubTypes.insert(a.id, a.subType);
    }

    QHash<QString, QString> specIdToTitle;
    for (const auto& sp : m_ws->collectRequirementSpecs(QString(), true)) {
        specIdToTitle.insert(sp.id, sp.title);
    }
    QHash<QString, QString> reqIdToModuleTitle;
    for (const auto& req : m_ws->collectRequirements(QString(), true)) {
        if (!req.specId.isEmpty()) {
            const QString modTitle = specIdToTitle.value(req.specId);
            if (!modTitle.isEmpty()) {
                reqIdToModuleTitle.insert(req.id, modTitle);
            }
        }
    }

    QHash<QString, QList<MitigatingArtifactEntry>> mitigationsByFmeaId;
    const auto addMitigation = [&](const QString& fmeaId, MitigatingArtifactEntry entry) {
        auto& list = mitigationsByFmeaId[fmeaId];
        for (auto& existing : list) {
            if (existing.id == entry.id) {
                existing.suspect = existing.suspect || entry.suspect;
                existing.broken = existing.broken || entry.broken;
                if (existing.title.isEmpty()) existing.title = entry.title;
                return;
            }
        }
        list.append(std::move(entry));
    };

    for (const auto& lk : m_ws->index().allLinks()) {
        if (lk.relation == QLatin1String("mitigated_by") && visibleFmeaIds.contains(lk.sourceId)) {
            MitigatingArtifactEntry entry;
            entry.id = lk.targetId;
            entry.title = lk.targetTitle;
            entry.type = lk.targetType;
            entry.subType = artifactSubTypes.value(lk.targetId);
            entry.projectPath = lk.targetProject;
            if (entry.type == ArtifactType::Requirement) {
                entry.moduleTitle = reqIdToModuleTitle.value(lk.targetId);
            }
            entry.suspect = lk.suspect;
            entry.broken = lk.broken;
            addMitigation(lk.sourceId, std::move(entry));
        } else if (lk.relation == QLatin1String("mitigates") && visibleFmeaIds.contains(lk.targetId)) {
            MitigatingArtifactEntry entry;
            entry.id = lk.sourceId;
            entry.title = lk.sourceTitle;
            entry.type = lk.sourceType;
            entry.subType = artifactSubTypes.value(lk.sourceId);
            entry.projectPath = lk.sourceProject;
            if (entry.type == ArtifactType::Requirement) {
                entry.moduleTitle = reqIdToModuleTitle.value(lk.sourceId);
            }
            entry.suspect = lk.suspect;
            entry.broken = lk.broken;
            addMitigation(lk.targetId, std::move(entry));
        }
    }

    const QColor linkColor = m_tree->palette().color(QPalette::Link);
    const QString linkColorHex = linkColor.isValid() ? linkColor.name() : QStringLiteral("#1565c0");

    m_tree->setRootIsDecorated(!flatList);

    QMap<QString, QTreeWidgetItem*> worksheetNodes;
    if (!flatList) {
        // Group: Worksheet -> Component -> Failure Mode rows
        for (const auto& a : m_analyses) {
            if (!wsFilter.isEmpty() && a.id != wsFilter) continue;
            auto* wNode = new SortableTreeWidgetItem(m_tree);
            wNode->setData(0, kRoleWorksheetId, a.id);
            wNode->setData(0, kRoleWorksheetProj, a.projectPath);
            wNode->setText(0, a.id);
            wNode->setIcon(0, IconProvider::fmeaWorksheet());
            wNode->setText(1, QStringLiteral("%1 (%2)").arg(a.title, a.fmeaType));
            wNode->setText(2, m_ws->projectDisplayLabel(a.projectPath));
            wNode->setText(kColType, a.fmeaType.isEmpty() ? tr("FMEA Worksheet") : a.fmeaType);
            wNode->setIcon(kColType, IconProvider::fmeaWorksheet());
            if (boldHeaders) {
                wNode->setFont(0, boldFont);
                wNode->setFont(1, boldFont);
            }
            worksheetNodes.insert(a.id, wNode);
        }
    }

    QTreeWidgetItem* unassignedWsNode = nullptr;
    QMap<QString, QTreeWidgetItem*> compNodes;

    for (const auto& f : m_items) {
        if (!wsFilter.isEmpty() && f.analysisId != wsFilter) continue;
        const QString ap = f.actionPriority();

        const QString projLabel = m_ws->projectDisplayLabel(f.projectPath);
        const QList<MitigatingArtifactEntry> mitigations = mitigationsByFmeaId.value(f.id);
        const QString mitigatedByText = formatMitigatedByPlainText(mitigations, m_ws);
        const auto autoTags = AutoTagEngine::evaluateFmeaItem(
            f, tagCfg, linkSummary.linkedIds.contains(f.id), linkSummary.suspectIds.contains(f.id));
        const QList<TagBadge> badges = AutoTagEngine::mergeTags(f.tags, autoTags);
        const QString tagsPlain = AutoTagEngine::toPlainText(badges);
        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = fmeaItemColumnText(f, colIdx, projLabel, mitigatedByText, tagsPlain).toLower().contains(q);
            } else {
                for (int c = 0; c < m_tree->columnCount(); ++c) {
                    if (m_tree->isColumnHidden(c)) continue;
                    if (fmeaItemColumnText(f, c, projLabel, mitigatedByText, tagsPlain).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (useCustomFilter) {
            const bool ok = m_filterBar->matches([&](const QString& key) -> QString {
                if (key == QLatin1String("id"))             return f.id;
                if (key == QLatin1String("component"))      return f.itemComponent;
                if (key == QLatin1String("failureMode"))    return f.failureMode;
                if (key == QLatin1String("rootCause"))      return f.failureCause;
                if (key == QLatin1String("actionPriority")) return ap;
                if (key == QLatin1String("actionStatus"))   return f.actionStatus;
                if (key == QLatin1String("classification")) return f.classification;
                if (key == QLatin1String("owner"))          return f.actionOwner;
                if (key == QLatin1String("project"))        return projLabel;
                if (key == QLatin1String("severity"))       return QString::number(f.severity);
                if (key == QLatin1String("occurrence"))     return QString::number(f.occurrence);
                if (key == QLatin1String("detection"))      return QString::number(f.detection);
                if (key == QLatin1String("rpn"))            return QString::number(f.rpn());
                if (key == QLatin1String("mitigatedBy"))    return mitigatedByText;
                if (key == QLatin1String("tags"))           return AutoTagEngine::toFilterText(badges);
                if (key == QLatin1String("hasSuspect"))     return suspectIds.contains(f.id) ? QStringLiteral("true") : QStringLiteral("false");
                return {};
            });
            if (!ok) continue;
        }

        m_filteredItems.append(f);

        SortableTreeWidgetItem* row = nullptr;
        if (flatList) {
            row = new SortableTreeWidgetItem(m_tree);
        } else {
            QTreeWidgetItem* parentWs = worksheetNodes.value(f.analysisId, nullptr);
            if (!parentWs) {
                if (!unassignedWsNode) {
                    unassignedWsNode = new QTreeWidgetItem(m_tree);
                    unassignedWsNode->setText(0, tr("General / Unassigned FMEA Worksheet"));
                    unassignedWsNode->setText(kColType, tr("FMEA Worksheet"));
                    unassignedWsNode->setIcon(kColType, IconProvider::fmeaWorksheet());
                    if (boldHeaders) {
                        unassignedWsNode->setFont(0, boldFont);
                        unassignedWsNode->setFont(1, boldFont);
                    }
                }
                parentWs = unassignedWsNode;
            }

            const QString compKey = f.analysisId + QLatin1Char('|') + f.itemComponent;
            QTreeWidgetItem* compNode = compNodes.value(compKey, nullptr);
            if (!compNode) {
                compNode = new SortableTreeWidgetItem(parentWs);
                const QString compName = f.itemComponent.isEmpty() ? tr("Unspecified Component") : f.itemComponent;
                compNode->setText(0, tr("Component"));
                compNode->setData(0, Qt::UserRole + 3, compName);
                compNode->setIcon(0, IconProvider::fmeaComponent());
                compNode->setText(1, f.functionDesc.trimmed().isEmpty()
                                         ? compName
                                         : QStringLiteral("%1 — %2").arg(compName, f.functionDesc.trimmed()));
                compNode->setText(2, projLabel);
                compNode->setText(kColType, tr("Component"));
                compNode->setIcon(kColType, IconProvider::fmeaComponent());
                if (boldHeaders) {
                    compNode->setFont(0, boldFont);
                    compNode->setFont(1, boldFont);
                }
                compNodes.insert(compKey, compNode);
            }

            row = new SortableTreeWidgetItem(compNode);
        }

        row->setData(0, Qt::UserRole, f.id);
        row->setText(0, f.id);
        row->setIcon(0, IconProvider::fmeaFailure(ap));
        row->setText(1, f.failureMode);
        row->setText(2, projLabel);
        row->setText(3, f.failureCause);
        row->setText(4, QString::number(f.severity));
        row->setData(4, kSortKeyRole, f.severity);
        row->setText(5, QString::number(f.occurrence));
        row->setData(5, kSortKeyRole, f.occurrence);
        row->setText(6, QString::number(f.detection));
        row->setData(6, kSortKeyRole, f.detection);
        row->setText(7, QString::number(f.rpn()));
        row->setData(7, kSortKeyRole, f.rpn());
        row->setText(8, ap);
        const int apRank = (ap == QLatin1String("High")) ? 3 : (ap == QLatin1String("Medium") ? 2 : 1);
        row->setData(8, kSortKeyRole, apRank);
        row->setText(9, f.actionStatus);

        if (f.hasPostEvaluation()) {
            const QString pap = f.postActionPriority();
            row->setText(10, QStringLiteral("%1 (%2)").arg(f.postRpn()).arg(pap));
            row->setData(10, kSortKeyRole, f.postRpn());
        } else {
            row->setText(10, QStringLiteral("—"));
            row->setData(10, kSortKeyRole, -1);
        }

        // Column 11: Mitigated By (direct clickable artifact links)
        row->setData(kColMitigatedBy, kSortKeyRole, mitigatedByText.toLower());
        if (mitigations.isEmpty()) {
            row->setText(kColMitigatedBy, QStringLiteral("—"));
            row->setForeground(kColMitigatedBy, m_tree->palette().color(QPalette::Disabled, QPalette::Text));
        } else {
            row->setText(kColMitigatedBy, QString());
            auto* cellWidget = new QWidget(m_tree);
            cellWidget->setObjectName(QStringLiteral("FmeaMitigatedByCell"));
            cellWidget->setAttribute(Qt::WA_TranslucentBackground);
            cellWidget->setAutoFillBackground(false);
            auto* cellLay = new QVBoxLayout(cellWidget);
            cellLay->setContentsMargins(4, 2, 4, 2);
            cellLay->setSpacing(3);

            bool anySuspectOrBroken = false;
            for (const auto& entry : mitigations) {
                anySuspectOrBroken = anySuspectOrBroken || entry.suspect || entry.broken;

                auto* lineWidget = new QWidget(cellWidget);
                lineWidget->setAttribute(Qt::WA_TranslucentBackground);
                auto* lineLay = new QHBoxLayout(lineWidget);
                lineLay->setContentsMargins(0, 0, 0, 0);
                lineLay->setSpacing(4);
                lineLay->setAlignment(Qt::AlignLeft | Qt::AlignTop);

                if (entry.suspect || entry.broken) {
                    auto* warnLbl = new QLabel(lineWidget);
                    warnLbl->setPixmap(IconProvider::suspectLink().pixmap(14, 14));
                    warnLbl->setFixedSize(16, 16);
                    warnLbl->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
                    warnLbl->setToolTip(entry.broken
                        ? tr("Broken link: target artifact not found")
                        : tr("Suspect link: target artifact changed since last review"));
                    lineLay->addWidget(warnLbl, 0, Qt::AlignTop);
                }

                auto* typeIconLbl = new QLabel(lineWidget);
                typeIconLbl->setPixmap(IconProvider::artifactType(entry.type, entry.subType).pixmap(14, 14));
                typeIconLbl->setFixedSize(16, 16);
                typeIconLbl->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
                lineLay->addWidget(typeIconLbl, 0, Qt::AlignTop);

                QString labelHtml = entry.title.isEmpty()
                    ? entry.id.toHtmlEscaped()
                    : QStringLiteral("%1: %2").arg(entry.id.toHtmlEscaped(), entry.title.toHtmlEscaped());

                if (!entry.moduleTitle.isEmpty()) {
                    labelHtml += QStringLiteral(" (<span style=\"color:#64b5f6;\">&#9632;</span> %1)")
                        .arg(tr("In Module: %1").arg(entry.moduleTitle).toHtmlEscaped());
                } else if (!entry.projectPath.isEmpty()) {
                    const QString targetProj = m_ws->projectDisplayLabel(entry.projectPath);
                    if (!targetProj.isEmpty()) {
                        labelHtml += QStringLiteral(" (%1)")
                            .arg(tr("In Project: %1").arg(targetProj).toHtmlEscaped());
                    }
                }
                if (entry.broken) {
                    labelHtml += QStringLiteral(" <span style=\"color:#c62828;\">[%1]</span>")
                        .arg(tr("Broken").toHtmlEscaped());
                }

                auto* linkLbl = new QLabel(lineWidget);
                linkLbl->setObjectName(QStringLiteral("FmeaMitigatedByLink"));
                linkLbl->setTextFormat(Qt::RichText);
                linkLbl->setWordWrap(true);
                linkLbl->setOpenExternalLinks(false);
                linkLbl->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
                linkLbl->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
                linkLbl->setText(QStringLiteral("<a href=\"plm:///%1\" style=\"color:%2; text-decoration:none;\">%3</a>")
                                     .arg(entry.id.toHtmlEscaped(), linkColorHex, labelHtml));
                if (entry.broken) {
                    linkLbl->setToolTip(tr("Broken link to %1").arg(entry.id));
                } else {
                    linkLbl->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, entry.id));
                }
                const QString targetId = entry.id;
                connect(linkLbl, &QLabel::linkActivated, this, [this, targetId](const QString&) {
                    emit navigateToArtifact(targetId);
                });

                lineLay->addWidget(linkLbl, 1);
                cellLay->addWidget(lineWidget);
            }

            if (anySuspectOrBroken && AppSettings::traceColorizeHealth()) {
                row->setBackground(kColMitigatedBy, QColor(255, 243, 205));
            }
            m_tree->setItemWidget(row, kColMitigatedBy, cellWidget);
        }
        row->setText(kColType, tr("Failure Mode"));
        row->setIcon(kColType, IconProvider::fmeaFailure(ap));
        TagPillDelegate::setBadges(row, kColTags, badges);
    }

    if (!flatList) m_tree->expandAll();
    m_tree->setSortingEnabled(wasSorting);
    if (m_colHelper && m_colHelper->hasSavedWidths()) {
        m_colHelper->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTreeColumns(m_tree, 1, 240, {{kColMitigatedBy, 280}});
        };
        if (m_colHelper) m_colHelper->runWithoutSaving(doFit);
        else doFit();
    }

    rebuildMatrix();
}

void FmeaView::rebuildMatrix() {
    if (!m_matrixTable || !m_matrixList) return;
    m_matrixList->setAlternatingRowColors(AppSettings::alternatingRowColors());

    const bool useResidual = (m_matrixResidualRadio && m_matrixResidualRadio->isChecked());
    QList<FmeaItem> buckets[10][10];
    for (const auto& f : m_filteredItems) {
        int s = f.severity;
        int o = f.occurrence;
        if (useResidual && f.hasPostEvaluation()) {
            s = f.postSeverity;
            o = f.postOccurrence;
        }
        s = std::clamp(s, 1, 10);
        o = std::clamp(o, 1, 10);
        buckets[10 - s][o - 1].append(f);
    }

    const QFont boldFont = AppSettings::makeBoldFont(m_matrixTable->font());
    const QFont normalFont = m_matrixTable->font();

    for (int r = 0; r < 10; ++r) {
        const int s = 10 - r;
        for (int c = 0; c < 10; ++c) {
            const int o = c + 1;
            const QString zoneAp = FmeaCalculator::computeActionPriority(s, o, 5);
            auto* cell = m_matrixTable->item(r, c);
            if (!cell) {
                cell = new QTableWidgetItem();
                cell->setTextAlignment(Qt::AlignCenter);
                m_matrixTable->setItem(r, c, cell);
            }
            const auto& items = buckets[r][c];
            if (items.isEmpty()) {
                cell->setText(QString());
                cell->setFont(normalFont);
                cell->setForeground(Qt::black);
                cell->setBackground(emptyMatrixZoneColor(zoneAp));
                cell->setToolTip(tr("S=%1, O=%2 (%3 Zone) — 0 failure modes").arg(s).arg(o).arg(zoneAp));
            } else {
                const QString label = (items.size() == 1)
                    ? QStringLiteral("1\n%1").arg(items.first().id)
                    : QStringLiteral("%1\n%2 (+%3)").arg(items.size()).arg(items.first().id).arg(items.size() - 1);
                cell->setText(label);
                cell->setFont(boldFont);
                cell->setForeground(Qt::black);
                cell->setBackground(priorityColor(zoneAp));

                QString html = QStringLiteral("<b>S=%1, O=%2 (%3 Zone) — %4</b><ul>")
                    .arg(s).arg(o).arg(zoneAp)
                    .arg(tr("%1 failure mode(s)").arg(items.size()));
                for (const auto& f : items) {
                    const QString itemAp = (useResidual && f.hasPostEvaluation()) ? f.postActionPriority() : f.actionPriority();
                    const int itemRpn = (useResidual && f.hasPostEvaluation()) ? f.postRpn() : f.rpn();
                    html += QStringLiteral("<li><b>%1</b> (%2): %3 — RPN %4 (%5)</li>")
                        .arg(f.id.toHtmlEscaped(),
                             f.itemComponent.toHtmlEscaped(),
                             f.failureMode.toHtmlEscaped())
                        .arg(itemRpn)
                        .arg(itemAp.toHtmlEscaped());
                }
                html += QStringLiteral("</ul>");
                cell->setToolTip(html);
            }
        }
    }

    const int curR = m_matrixTable->currentRow();
    const int curC = m_matrixTable->currentColumn();
    populateMatrixCellList(curR, curC);
}

void FmeaView::populateMatrixCellList(int row, int col) {
    if (!m_matrixList || !m_matrixCellLabel) return;
    QSignalBlocker blocker(m_matrixList);
    m_matrixList->clear();

    const bool useResidual = (m_matrixResidualRadio && m_matrixResidualRadio->isChecked());
    QList<FmeaItem> matching;
    if (row >= 0 && row < 10 && col >= 0 && col < 10) {
        const int targetS = 10 - row;
        const int targetO = col + 1;
        for (const auto& f : m_filteredItems) {
            int s = f.severity;
            int o = f.occurrence;
            if (useResidual && f.hasPostEvaluation()) {
                s = f.postSeverity;
                o = f.postOccurrence;
            }
            s = std::clamp(s, 1, 10);
            o = std::clamp(o, 1, 10);
            if (s == targetS && o == targetO) matching.append(f);
        }
        if (matching.isEmpty()) {
            m_matrixCellLabel->setText(
                tr("Cell S=%1, O=%2 has 0 items — showing all %3 filtered failure mode(s):")
                    .arg(targetS).arg(targetO).arg(m_filteredItems.size()));
            matching = m_filteredItems;
        } else {
            m_matrixCellLabel->setText(
                tr("Cell S=%1, O=%2 (%3): %4 failure mode(s)")
                    .arg(targetS).arg(targetO)
                    .arg(useResidual ? tr("Residual") : tr("Initial"))
                    .arg(matching.size()));
        }
    } else {
        m_matrixCellLabel->setText(
            tr("All filtered failure modes (%1) — click any matrix cell to filter by S × O:")
                .arg(m_filteredItems.size()));
        matching = m_filteredItems;
    }

    if (matching.isEmpty()) {
        auto* emptyIt = new QListWidgetItem(tr("No failure modes match the current filters."), m_matrixList);
        emptyIt->setFlags(Qt::NoItemFlags);
        return;
    }

    for (const auto& f : matching) {
        const bool showPost = (useResidual && f.hasPostEvaluation());
        const QString ap = showPost ? f.postActionPriority() : f.actionPriority();
        const int rpnVal = showPost ? f.postRpn() : f.rpn();
        const int sVal = showPost ? f.postSeverity : f.severity;
        const int oVal = showPost ? f.postOccurrence : f.occurrence;
        const int dVal = showPost ? f.postDetection : f.detection;
        const QString label = QStringLiteral("%1 — %2 [%3 | S:%4 O:%5 D:%6 | RPN %7, %8]")
            .arg(f.id,
                 f.failureMode,
                 f.itemComponent.isEmpty() ? tr("Unspecified") : f.itemComponent)
            .arg(sVal).arg(oVal).arg(dVal).arg(rpnVal)
            .arg(ap);
        auto* it = new QListWidgetItem(IconProvider::fmeaFailure(ap), label, m_matrixList);
        it->setData(Qt::UserRole, f.id);
        if (m_ws) it->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, f.id));
    }
}

void FmeaView::promptNewWorksheet() {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Create New FMEA Worksheet"));
    auto* form = new QFormLayout(&dlg);

    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(tr("e.g., High-Voltage Battery Pack Failure Analysis"));
    auto* typeCombo = new QComboBox(&dlg);
    for (const QString& code : fmeaTypes()) {
        typeCombo->addItem(fmeaTypeDisplayName(code), code);
    }

    form->addRow(tr("Target Project *:"), projCombo);
    form->addRow(tr("Worksheet Title *:"), titleEdit);
    form->addRow(tr("Analysis Category *:"), typeCombo);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Worksheet Title is required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetProj = projCombo->currentData().toString();
    const auto* node = m_ws->findProjectNode(targetProj);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    FmeaAnalysis a;
    a.id = m_ws->repo().nextArtifactId(targetProj, prefix, QStringLiteral("FMEA"), QStringLiteral("fmea/analyses"));
    a.title = titleEdit->text().trimmed();
    a.fmeaType = typeCombo->currentData().toString();
    m_ws->saveFmeaAnalysis(targetProj, a);
    refresh();
}

void FmeaView::promptNewFailureMode(const QString& defaultComponent, const QString& defaultAnalysisId) {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Add Failure Mode to FMEA"));
    dlg.resize(560, 380);
    auto* form = new QFormLayout(&dlg);

    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* wsCombo = new QComboBox(&dlg);
    wsCombo->addItem(tr("(General / Unassigned Worksheet)"), QString());
    for (const auto& a : m_analyses) {
        wsCombo->addItem(QStringLiteral("%1 — %2 (%3)").arg(a.id, a.title, a.fmeaType), a.id);
    }
    const QString targetWs = defaultAnalysisId.isEmpty() ? m_analysisFilter->currentData().toString() : defaultAnalysisId;
    const int wIdx = wsCombo->findData(targetWs);
    if (wIdx >= 0) wsCombo->setCurrentIndex(wIdx);

    auto* hintLbl = new QLabel(&dlg);
    hintLbl->setWordWrap(true);
    hintLbl->setForegroundRole(QPalette::PlaceholderText);

    auto* compEdit = new QLineEdit(defaultComponent, &dlg);
    auto* funcEdit = new QLineEdit(&dlg);
    auto* modeEdit = new QLineEdit(&dlg);
    auto* causeEdit = new QLineEdit(&dlg);
    auto* extraCombo = new QComboBox(&dlg);
    extraCombo->setEditable(true);
    QString activeExtraKey;

    form->addRow(tr("Target Project *:"), projCombo);
    form->addRow(tr("FMEA Worksheet:"), wsCombo);
    form->addRow(QString(), hintLbl);
    form->addRow(tr("Component / Item *:"), compEdit);
    form->addRow(tr("Intended Function *:"), funcEdit);
    form->addRow(tr("Failure Mode *:"), modeEdit);
    form->addRow(tr("Root Cause *:"), causeEdit);
    form->addRow(tr("Methodology Attribute:"), extraCombo);

    auto adaptForWorksheet = [&]() {
        QString fmeaType = QStringLiteral("DFMEA");
        const QString aid = wsCombo->currentData().toString();
        for (const auto& a : m_analyses) {
            if (a.id == aid) { fmeaType = a.fmeaType; break; }
        }
        const FmeaTypeProfile prof = fmeaTypeProfile(fmeaType);
        dlg.setWindowTitle(tr("Add Failure Mode (%1)").arg(prof.fmeaType));
        hintLbl->setText(prof.guidance);
        if (auto* l = qobject_cast<QLabel*>(form->labelForField(compEdit))) l->setText(prof.componentLabel);
        compEdit->setPlaceholderText(prof.componentPlaceholder);
        if (auto* l = qobject_cast<QLabel*>(form->labelForField(funcEdit))) l->setText(prof.functionLabel);
        funcEdit->setPlaceholderText(prof.functionPlaceholder);
        modeEdit->setPlaceholderText(prof.failureModePlaceholder);
        causeEdit->setPlaceholderText(prof.causePlaceholder);

        extraCombo->clear();
        if (!prof.extraFields.isEmpty()) {
            const auto& fd = prof.extraFields.first();
            activeExtraKey = fd.key;
            if (auto* l = qobject_cast<QLabel*>(form->labelForField(extraCombo))) l->setText(fd.label);
            extraCombo->addItem(QString());
            if (!fd.options.isEmpty()) extraCombo->addItems(fd.options);
            if (extraCombo->lineEdit()) extraCombo->lineEdit()->setPlaceholderText(fd.placeholder);
            form->setRowVisible(extraCombo, true);
        } else {
            activeExtraKey.clear();
            form->setRowVisible(extraCombo, false);
        }
    };
    connect(wsCombo, &QComboBox::currentIndexChanged, &dlg, adaptForWorksheet);
    adaptForWorksheet();

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (compEdit->text().trimmed().isEmpty() || funcEdit->text().trimmed().isEmpty() ||
            modeEdit->text().trimmed().isEmpty() || causeEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Fields"),
                                 tr("Element, Intended Function, Failure Mode, and Root Cause are all required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetProj = projCombo->currentData().toString();
    const auto* node = m_ws->findProjectNode(targetProj);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    FmeaItem f;
    f.id = m_ws->repo().nextArtifactId(targetProj, prefix, QStringLiteral("FM"), QStringLiteral("fmea/items"));
    f.analysisId = wsCombo->currentData().toString();
    f.itemComponent = compEdit->text().trimmed();
    f.functionDesc = funcEdit->text().trimmed();
    f.failureMode = modeEdit->text().trimmed();
    f.failureCause = causeEdit->text().trimmed();
    if (!activeExtraKey.isEmpty() && !extraCombo->currentText().trimmed().isEmpty()) {
        f.typeFields.insert(activeExtraKey, extraCombo->currentText().trimmed());
    }
    m_ws->saveFmeaItem(targetProj, f);
    refresh();
    m_currentItemId = f.id;
    emit requestOpenNewArtifactEditor(f.id);
}

void FmeaView::showContextMenu(const QPoint& pos) {
    auto* item = m_tree->itemAt(pos);
    const QString fmId = item ? item->data(0, kRoleFmeaItemId).toString() : QString();
    const QString wsId = item ? item->data(0, kRoleWorksheetId).toString() : QString();
    const QString wsProj = item ? item->data(0, kRoleWorksheetProj).toString() : QString();

    QMenu menu(this);
    if (!fmId.isEmpty()) {
        menu.addAction(tr("Open Guided FMEA Editor"), this, [this, fmId]() { emit requestOpenArtifactEditor(fmId); });
        menu.addAction(tr("Create Linked Mitigation Task"), this, [this, fmId]() { createMitigationTaskForFailure(fmId); });
        menu.addSeparator();
        menu.addAction(IconProvider::del(), tr("Delete Failure Mode"), this, [this, fmId]() {
            m_currentItemId = fmId;
            deleteSelectedFailureMode();
        });
    } else if (!wsId.isEmpty()) {
        menu.addAction(IconProvider::add(), tr("New Failure Mode in this Worksheet..."), this, [this, wsId]() {
            promptNewFailureMode(QString(), wsId);
        });
        menu.addAction(tr("New FMEA Worksheet..."), this, &FmeaView::promptNewWorksheet);
        menu.addSeparator();
        menu.addAction(IconProvider::del(), tr("Delete FMEA Worksheet"), this, [this, wsId, wsProj]() {
            deleteWorksheet(wsId, wsProj);
        });
    } else {
        const QString comp = item ? item->data(0, Qt::UserRole + 3).toString() : QString();
        menu.addAction(tr("New Failure Mode..."), this, [this, comp]() { promptNewFailureMode(comp); });
        menu.addAction(tr("New FMEA Worksheet..."), this, &FmeaView::promptNewWorksheet);
    }
    menu.addSeparator();
    menu.addAction(tr("Configure Columns..."), this, [this, pos]() {
        if (m_colHelper) m_colHelper->showColumnsMenu(m_tree->viewport()->mapToGlobal(pos));
    });
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

void FmeaView::createMitigationTaskForFailure(const QString& fmeaId) {
    const auto fm = m_ws->findFmeaItemById(fmeaId);
    if (!fm) return;
    const auto* node = m_ws->findProjectNode(fm->projectPath);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
    WorkItem t;
    t.id = m_ws->repo().nextArtifactId(fm->projectPath, prefix, QStringLiteral("TASK"), QStringLiteral("tasks"));
    t.workItemType = QStringLiteral("Task");
    t.summary = tr("Mitigate FMEA %1: %2 (%3)").arg(fm->id, fm->itemComponent, fm->failureMode);
    t.description = fm->recommendedActions;
    t.priority = (fm->actionPriority() == QLatin1String("High")) ? QStringLiteral("P1-Critical") : QStringLiteral("P2-High");
    m_ws->saveWorkItem(fm->projectPath, t);
    m_ws->addLink(t.id, fm->id, QStringLiteral("mitigates"));
    emit requestOpenNewArtifactEditor(t.id);
}

void FmeaView::deleteSelectedFailureMode() {
    if (!m_ws || m_currentItemId.isEmpty()) return;
    const auto f = m_ws->findFmeaItemById(m_currentItemId);
    if (!f) return;
    if (QMessageBox::question(this, tr("Delete Failure Mode"),
                              tr("Permanently delete %1 (%2)?").arg(f->id, f->failureMode)) != QMessageBox::Yes) {
        return;
    }
    m_ws->deleteFmeaItem(f->projectPath, f->id);
    m_currentItemId.clear();
    refresh();
}

void FmeaView::deleteWorksheet(const QString& analysisId, const QString& projectPath) {
    if (!m_ws || analysisId.isEmpty()) return;

    QString title = analysisId;
    for (const auto& a : m_analyses) {
        if (a.id == analysisId) {
            title = a.title;
            break;
        }
    }

    QList<FmeaItem> assigned;
    for (const auto& f : m_items) {
        if (f.analysisId == analysisId) assigned.append(f);
    }

    const QString msg = assigned.isEmpty()
        ? tr("Permanently delete FMEA Worksheet %1 (%2)?").arg(analysisId, title)
        : tr("Permanently delete FMEA Worksheet %1 (%2)?\n\n"
             "%3 failure mode(s) currently assigned to this worksheet will be kept as unassigned.")
              .arg(analysisId, title)
              .arg(assigned.size());

    if (QMessageBox::question(this, tr("Delete FMEA Worksheet"), msg) != QMessageBox::Yes) {
        return;
    }

    for (auto f : assigned) {
        f.analysisId.clear();
        m_ws->saveFmeaItem(f.projectPath, f);
    }
    m_ws->deleteFmeaAnalysis(projectPath, analysisId);
    refresh();
}

} // namespace plm
