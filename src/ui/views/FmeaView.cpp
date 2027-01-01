#include "ui/views/FmeaView.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/ConfigurableColumnsHelper.h"
#include "ui/common/ConnectedTreeWidget.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/common/IconProvider.h"
#include "ui/common/LayoutPersistence.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagPillDelegate.h"
#include "ui/common/TagRenderer.h"
#include "ui/common/WrappedColumnsHelper.h"
#include "ui/editors/OptionalDateEdit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGroupBox>
#include <QHash>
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
#include <QRadioButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {
constexpr int kRoleArtifactId    = Qt::UserRole;
constexpr int kRoleComponentName = Qt::UserRole + 3;
constexpr int kRoleNodeType      = Qt::UserRole + 4;

constexpr int kColId             = 0;
constexpr int kColTitle          = 1;
constexpr int kColFmeaType       = 2;
constexpr int kColComponent      = 3;
constexpr int kColSuite          = 4;
constexpr int kColProject        = 5;
constexpr int kColCauseOrAction  = 6;
constexpr int kColSeverity       = 7;
constexpr int kColOccurrence     = 8;
constexpr int kColDetection      = 9;
constexpr int kColRpn            = 10;
constexpr int kColActionPriority = 11;
constexpr int kColStatus         = 12;
constexpr int kColResidualRisk   = 13;
constexpr int kColOwner          = 14;
constexpr int kColTargetDate     = 15;
constexpr int kColLinks          = 16;
constexpr int kColType           = 17;
constexpr int kColTags           = 18;
constexpr int kColCount          = 19;

struct LinkedArtifactEntry {
    QString id;
    QString title;
    ArtifactType type = ArtifactType::Requirement;
    QString subType;
    QString status;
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

QString formatLinksPlainText(const QList<LinkedArtifactEntry>& entries,
                             const WorkspaceService* ws) {
    if (entries.isEmpty()) return {};
    QStringList parts;
    parts.reserve(entries.size());
    for (const auto& e : entries) {
        QString s = e.title.isEmpty() ? e.id : QStringLiteral("%1: %2").arg(e.id, e.title);
        if (e.type == ArtifactType::FmeaMitigation && !e.status.isEmpty()) {
            s += QStringLiteral(" [%1]").arg(e.status);
        }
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

QString mitigationActionSummary(const FmeaMitigation& m) {
    const QString rec = m.recommendedAction.trimmed();
    if (!rec.isEmpty()) {
        const int nl = rec.indexOf(QLatin1Char('\n'));
        const QString firstLine = (nl >= 0 ? rec.left(nl) : rec).simplified();
        if (!firstLine.isEmpty()) return firstLine;
    }
    return fmeaControlStrategyDisplayName(m.controlStrategy);
}

QString fmeaItemColumnText(const FmeaItem& f,
                           int col,
                           const QString& suiteTitle,
                           const QString& projectLabel,
                           const QString& ownerText,
                           const QString& targetDateText,
                           const QString& linksText,
                           const QString& typeText,
                           const QString& tagsText) {
    switch (col) {
    case kColId:             return f.id;
    case kColTitle:          return f.failureMode;
    case kColFmeaType:       return f.fmeaType.isEmpty() ? QStringLiteral("DFMEA") : f.fmeaType;
    case kColComponent:      return f.itemComponent;
    case kColSuite:          return suiteTitle;
    case kColProject:        return projectLabel;
    case kColCauseOrAction:  return f.failureCause;
    case kColSeverity:       return QString::number(f.severity);
    case kColOccurrence:     return QString::number(f.occurrence);
    case kColDetection:      return QString::number(f.detection);
    case kColRpn:            return QString::number(f.rpn());
    case kColActionPriority: return f.actionPriority();
    case kColStatus:         return f.riskStatus;
    case kColResidualRisk:
        return f.hasPostEvaluation()
            ? QStringLiteral("%1 (%2)").arg(f.postRpn()).arg(f.postActionPriority())
            : QStringLiteral("—");
    case kColOwner:          return ownerText;
    case kColTargetDate:     return targetDateText;
    case kColLinks:          return linksText.isEmpty() ? QStringLiteral("—") : linksText;
    case kColType:           return typeText;
    case kColTags:           return tagsText;
    default: return {};
    }
}

QString mitigationColumnText(const FmeaMitigation& m,
                             int col,
                             const QString& titleText,
                             const QString& projectLabel,
                             const QString& actionSummary,
                             const QString& linksText,
                             const QString& typeText,
                             const QString& tagsText) {
    switch (col) {
    case kColId:            return m.id;
    case kColTitle:         return titleText;
    case kColProject:       return projectLabel;
    case kColCauseOrAction: return actionSummary;
    case kColStatus:        return m.status;
    case kColOwner:         return m.owner.trimmed().isEmpty() ? QStringLiteral("—") : m.owner.trimmed();
    case kColTargetDate:    return m.targetDate.trimmed().isEmpty() ? QStringLiteral("—") : m.targetDate.trimmed();
    case kColLinks:         return linksText.isEmpty() ? QStringLiteral("—") : linksText;
    case kColType:          return typeText;
    case kColTags:          return tagsText;
    default: return {};
    }
}
} // namespace

FmeaView::FmeaView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* btnCreate = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(IconProvider::fmea(), tr("New Failure Mode..."), this, [this]() { promptNewFailureMode(); });
    createMenu->addAction(IconProvider::fmeaMitigation(), tr("New Mitigation Action..."), this, [this]() { promptNewMitigation(); });
    createMenu->addAction(IconProvider::fmeaWorksheet(), tr("New FMEA Suite..."), this, &FmeaView::promptNewWorksheet);
    btnCreate->setMenu(createMenu);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("fmea"),
        {
            {QStringLiteral("id"),             tr("ID"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("fmeaType"),       tr("FMEA Type"),       FilterFieldDef::Kind::Enum,
                fmeaTypes()},
            {QStringLiteral("component"),      tr("Component"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("failureMode"),    tr("Failure Mode"),    FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("rootCause"),      tr("Root Cause"),      FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("actionPriority"), tr("Action Priority"), FilterFieldDef::Kind::Enum,
                {QStringLiteral("High"), QStringLiteral("Medium"), QStringLiteral("Low")}},
            {QStringLiteral("riskStatus"),     tr("Risk Status"),     FilterFieldDef::Kind::Enum,
                fmeaRiskStatuses()},
            {QStringLiteral("classification"), tr("Classification"),  FilterFieldDef::Kind::Enum,
                {QStringLiteral("Safety"), QStringLiteral("SC"), QStringLiteral("CC"), QStringLiteral("None")}},
            {QStringLiteral("owner"),          tr("Mitigation Owner"), FilterFieldDef::Kind::Text, {}},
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
                 {QStringLiteral("riskStatus"), QStringLiteral("neq"), QStringLiteral("Mitigated")},
                 {QStringLiteral("riskStatus"), QStringLiteral("neq"), QStringLiteral("Accepted")}}},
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

    auto* contentLay = new QVBoxLayout();
    contentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                   kModuleContentMargin, kModuleContentMargin);
    contentLay->setSpacing(6);
    contentLay->addWidget(m_filterBar);

    m_tabs = new QTabWidget(this);

    auto* tableTab = new QWidget(m_tabs);
    auto* tableLay = new QVBoxLayout(tableTab);
    tableLay->setContentsMargins(0, 0, 0, 0);

    auto* connTree = new ConnectedTreeWidget(tableTab);
    m_tree = connTree;
    m_tree->setIndentation(16);

    m_expandBar = createHierarchyExpandBar(connTree, 2, QStringLiteral("FmeaExpandLevelBar"), this);
    const bool initFlat = AppSettings::fmeaFlatList();
    m_expandBar->setVisible(!initFlat);
    m_expandBar->setEnabled(!initFlat);

    root->addWidget(buildStandardModuleToolbar(this, {
        btnCreate,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        m_analysisFilter,
        m_filterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        btnCols,
        nullptr,
        m_expandBar
    }));
    m_tree->setColumnCount(kColCount);
    m_tree->setHeaderLabels({
        tr("ID"),
        tr("Title / Failure Mode"),
        tr("FMEA Type"),
        tr("Component"),
        tr("FMEA Suite"),
        tr("Project"),
        tr("Root Cause / Action"),
        tr("S"),
        tr("O"),
        tr("D"),
        tr("RPN"),
        tr("Action Priority"),
        tr("Status"),
        tr("Residual Risk"),
        tr("Owner"),
        tr("Target Date"),
        tr("Traceability / Links"),
        tr("Type"),
        tr("Tags")
    });
    registerWrappableView(QStringLiteral("fmea"), m_tree, {kColActionPriority, kColStatus, kColResidualRisk, kColLinks, kColTags});
    m_tree->setItemDelegateForColumn(kColActionPriority, new BeveledBadgeDelegate(BadgeMode::Risk, m_tree));
    m_tree->setItemDelegateForColumn(kColStatus, new BeveledBadgeDelegate(BadgeMode::Status, m_tree));
    m_tree->setItemDelegateForColumn(kColResidualRisk, new BeveledBadgeDelegate(BadgeMode::Risk, m_tree));
    m_tree->setItemDelegateForColumn(kColTags, new TagPillDelegate(m_tree));
    if (auto* hdrItem = m_tree->headerItem()) {
        hdrItem->setToolTip(kColLinks,
                            tr("Direct traceability links (mitigating artifacts for Failure Modes; implementing tasks, verification tests, and requirements for Mitigations)"));
    }
    connTree->setHierarchySettingsKey(QStringLiteral("fmea/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    applyWrappedColumns(m_tree, AppSettings::fmeaWrappedColumns(), {kColActionPriority, kColStatus, kColResidualRisk, kColLinks, kColTags}, false);
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSortIndicatorShown(true);
    m_tree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    configureInteractiveHeader(m_tree->header(), 40);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    tableLay->addWidget(m_tree, 1);

    auto* matrixTab = new QWidget(m_tabs);
    setupMatrixTab(matrixTab);

    m_tabs->addTab(tableTab, IconProvider::fmeaWorksheet(), tr("Failure Modes && Mitigations (Table)"));
    m_tabs->addTab(matrixTab, IconProvider::dashboard(), tr("Risk Matrix (S × O)"));
    contentLay->addWidget(m_tabs, 1);
    root->addLayout(contentLay, 1);

    m_colHelper = new ConfigurableColumnsHelper(
        m_tree->header(), QStringLiteral("fmea_tree_v3"), {kColComponent, kColSuite, kColProject}, this);
    m_lastGroupByComponent = AppSettings::fmeaGroupByComponent();
    if (!m_lastGroupByComponent) {
        m_colHelper->runWithoutSaving([&]() {
            m_tree->setColumnHidden(kColComponent, false);
        });
    }
    m_lastComponentColHidden = m_tree->isColumnHidden(kColComponent);
    syncFilterFieldCombo();

    connect(m_colHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        const bool nowHidden = m_tree->isColumnHidden(kColComponent);
        if (nowHidden != m_lastComponentColHidden) {
            m_userToggledComponentCol = true;
            m_lastComponentColHidden = nowHidden;
        }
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
    connect(m_analysisFilter, &QComboBox::currentIndexChanged, this, [this]() {
        m_outlineComponentFilter.clear();
        rebuildTree();
        emit analysisSelectionChanged(m_analysisFilter->currentData().toString());
    });
    connect(m_filterEdit, &QLineEdit::textChanged, this, &FmeaView::rebuildTree);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &FmeaView::rebuildTree);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &FmeaView::rebuildTree);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        const QString id = cur->data(0, kRoleArtifactId).toString();
        if (!id.isEmpty()) {
            m_currentItemId = id;
            emit artifactSelected(id);
        }
    });
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString id = item->data(0, kRoleArtifactId).toString();
        if (!id.isEmpty()) {
            m_currentItemId = id;
            emit artifactSelected(id);
        }
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString id = item->data(0, kRoleArtifactId).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });
}

void FmeaView::setupMatrixTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    lay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                            kModuleContentMargin, kModuleContentMargin);
    lay->setSpacing(6);

    auto* topStrip = new QHBoxLayout();
    topStrip->setContentsMargins(0, 0, 0, 0);
    topStrip->setSpacing(6);
    topStrip->setAlignment(Qt::AlignVCenter);
    m_matrixInitialRadio = new QRadioButton(tr("Initial Risk (Pre-Mitigation)"), tab);
    m_matrixResidualRadio = new QRadioButton(tr("Residual Risk (Post-Mitigation)"), tab);
    m_matrixInitialRadio->setFixedHeight(kModuleToolbarControlHeight);
    m_matrixResidualRadio->setFixedHeight(kModuleToolbarControlHeight);
    m_matrixInitialRadio->setChecked(true);
    topStrip->addWidget(m_matrixInitialRadio);
    topStrip->addWidget(m_matrixResidualRadio);
    topStrip->addStretch();

    auto addLegendBadge = [&](const QString& label, const QColor& color) {
        auto* swatch = new QLabel(tab);
        swatch->setFixedSize(14, 14);
        swatch->setStyleSheet(QStringLiteral("background-color: %1; border: 1px solid #888;").arg(color.name()));
        topStrip->addWidget(swatch, 0, Qt::AlignVCenter);
        auto* badgeLbl = makeToolbarLabel(label, tab);
        badgeLbl->setFixedHeight(kModuleToolbarControlHeight);
        topStrip->addWidget(badgeLbl, 0, Qt::AlignVCenter);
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
    bindPersistentSplitter(split, QStringLiteral("fmea_matrix"));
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
    ArtifactContextMenuEngine::attachToList(
        m_matrixList,
        this,
        m_ws,
        [](QListWidgetItem* item) {
            return item ? item->data(Qt::UserRole).toString() : QString();
        },
        ArtifactMenuSource::FmeaModule,
        [this](ArtifactMenuRequest& req, QListWidgetItem* item) {
            Q_UNUSED(item);
            if (req.artifactId.isEmpty()) return;
            const QString fmId = req.artifactId;
            ExtraMenuAction mitigateAct;
            mitigateAct.objectName = QStringLiteral("ctx.createLinkedMitigation");
            mitigateAct.text = tr("Create Linked Mitigation...");
            mitigateAct.icon = IconProvider::fmeaMitigation();
            mitigateAct.triggered = [this, fmId]() { createMitigationForFailure(fmId); };
            req.primaryActions.append(mitigateAct);
            req.onOpen = [this](const QString& id) { emit requestOpenArtifactEditor(id); };
            req.onDelete = [this](const QString& id) {
                m_currentItemId = id;
                deleteSelectedFailureMode();
            };
            req.onMutated = [this](const QString&) { refresh(); };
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
    if (m_projectPath != projectRelPath) {
        m_outlineComponentFilter.clear();
    }
    m_projectPath = projectRelPath;
    refresh();
}

void FmeaView::setIncludeSubprojects(bool include) {
    if (!m_includeSubsCheck || m_includeSubsCheck->isChecked() == include) return;
    m_includeSubsCheck->setChecked(include);
}

void FmeaView::setGlobalScopeManaged(bool managed) {
    if (m_includeSubsCheck) {
        m_includeSubsCheck->setVisible(!managed);
    }
}

void FmeaView::selectAllFromOutline() {
    m_outlineComponentFilter.clear();
    if (m_analysisFilter && m_analysisFilter->currentIndex() != 0) {
        const QSignalBlocker b(m_analysisFilter);
        m_analysisFilter->setCurrentIndex(0);
    }
    rebuildTree();
}

void FmeaView::selectAnalysisFromOutline(const QString& analysisId) {
    m_outlineComponentFilter.clear();
    if (m_analysisFilter) {
        const int idx = analysisId.isEmpty() ? 0 : m_analysisFilter->findData(analysisId);
        if (idx >= 0) {
            const QSignalBlocker b(m_analysisFilter);
            m_analysisFilter->setCurrentIndex(idx);
        }
    }
    if (m_tabs && m_tabs->currentIndex() != 0) {
        m_tabs->setCurrentIndex(0);
    }
    rebuildTree();
}

void FmeaView::selectComponentFromOutline(const QString& analysisId, const QString& componentName) {
    if (!analysisId.isEmpty() && m_analysisFilter) {
        const int idx = m_analysisFilter->findData(analysisId);
        if (idx >= 0) {
            const QSignalBlocker b(m_analysisFilter);
            m_analysisFilter->setCurrentIndex(idx);
        }
    }
    m_outlineComponentFilter = componentName;
    if (m_tabs && m_tabs->currentIndex() != 0) {
        m_tabs->setCurrentIndex(0);
    }
    rebuildTree();
}

void FmeaView::showMitigationsTab() {
    if (m_tabs) {
        m_tabs->setCurrentIndex(0);
    }
    bool needRebuild = false;
    if (!m_outlineComponentFilter.isEmpty()) {
        m_outlineComponentFilter.clear();
        needRebuild = true;
    }
    if (m_analysisFilter && m_analysisFilter->currentIndex() != 0) {
        const QSignalBlocker b(m_analysisFilter);
        m_analysisFilter->setCurrentIndex(0);
        needRebuild = true;
    }
    if (m_filterEdit && !m_filterEdit->text().isEmpty()) {
        const QSignalBlocker b(m_filterEdit);
        m_filterEdit->clear();
        needRebuild = true;
    }
    if (m_filterBar && m_filterBar->hasActiveFilters()) {
        const QSignalBlocker b(m_filterBar);
        m_filterBar->clearFilters();
        needRebuild = true;
    }
    if (m_flatListCheck && m_flatListCheck->isChecked()) {
        const QSignalBlocker b(m_flatListCheck);
        m_flatListCheck->setChecked(false);
        AppSettings::setFmeaFlatList(false);
        needRebuild = true;
    }
    if (needRebuild) {
        rebuildTree();
    }
    if (!m_tree) return;
    m_tree->expandAll();

    auto findFirstMitigation = [&](const auto& self, QTreeWidgetItem* item) -> QTreeWidgetItem* {
        if (!item) return nullptr;
        if (item->data(0, kRoleNodeType).toString() == QLatin1String("mitigation")) {
            return item;
        }
        for (int i = 0; i < item->childCount(); ++i) {
            if (auto* found = self(self, item->child(i))) return found;
        }
        return nullptr;
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        if (auto* firstMit = findFirstMitigation(findFirstMitigation, m_tree->topLevelItem(i))) {
            for (QTreeWidgetItem* p = firstMit->parent(); p; p = p->parent()) {
                p->setExpanded(true);
            }
            m_tree->setCurrentItem(firstMit);
            m_tree->scrollToItem(firstMit, QAbstractItemView::PositionAtCenter);
            m_tree->setFocus();
            return;
        }
    }
}

void FmeaView::promptNewWorksheetFromOutline() {
    promptNewWorksheet();
}

void FmeaView::promptRenameAnalysisFromOutline(const QString& analysisId) {
    if (!m_ws || !m_ws->isOpen() || analysisId.isEmpty()) return;
    FmeaAnalysis target;
    bool found = false;
    for (const auto& a : m_analyses) {
        if (a.id == analysisId) {
            target = a;
            found = true;
            break;
        }
    }
    if (!found) {
        for (const auto& a : m_ws->collectFmeaAnalyses(QString(), true)) {
            if (a.id == analysisId) {
                target = a;
                found = true;
                break;
            }
        }
    }
    if (!found) return;

    bool ok = false;
    const QString title = QInputDialog::getText(
        this, tr("Rename FMEA Suite"), tr("Suite title:"), QLineEdit::Normal, target.title, &ok);
    if (!ok || title.trimmed().isEmpty()) return;
    target.title = title.trimmed();
    m_ws->saveFmeaAnalysis(target.projectPath, target);
    refresh();
}

void FmeaView::deleteAnalysisFromOutline(const QString& analysisId) {
    if (!m_ws || !m_ws->isOpen() || analysisId.isEmpty()) return;
    QString projPath;
    bool found = false;
    for (const auto& a : m_analyses) {
        if (a.id == analysisId) {
            projPath = a.projectPath;
            found = true;
            break;
        }
    }
    if (!found) {
        for (const auto& a : m_ws->collectFmeaAnalyses(QString(), true)) {
            if (a.id == analysisId) {
                projPath = a.projectPath;
                found = true;
                break;
            }
        }
    }
    if (!found) return;
    deleteWorksheet(analysisId, projPath);
}

void FmeaView::promptNewFailureModeFromOutline(const QString& analysisId) {
    if (!analysisId.isEmpty() && m_analysisFilter) {
        const int idx = m_analysisFilter->findData(analysisId);
        if (idx >= 0 && m_analysisFilter->currentIndex() != idx) {
            m_analysisFilter->setCurrentIndex(idx);
        }
    }
    promptNewFailureMode(QString(), analysisId);
}

void FmeaView::promptNewMitigationFromOutline() {
    promptNewMitigation();
}

void FmeaView::selectArtifact(const QString& id) {
    m_currentItemId = id;
    if (m_tabs) m_tabs->setCurrentIndex(0);

    bool isMitigation = false;
    if (m_ws && m_ws->isOpen()) {
        if (const auto sum = m_ws->index().findArtifact(id)) {
            isMitigation = (sum->type == ArtifactType::FmeaMitigation);
        }
    }
    if (!isMitigation) {
        for (const auto& m : m_mitigations) {
            if (m.id == id) {
                isMitigation = true;
                break;
            }
        }
    }
    if (isMitigation && m_flatListCheck && m_flatListCheck->isChecked()) {
        m_flatListCheck->setChecked(false);
    }

    auto findInTree = [&](const auto& self, QTreeWidgetItem* p) -> QTreeWidgetItem* {
        if (!p) return nullptr;
        if (p->data(0, kRoleArtifactId).toString() == id) {
            return p;
        }
        for (int i = 0; i < p->childCount(); ++i) {
            if (auto* r = self(self, p->child(i))) return r;
        }
        return nullptr;
    };
    auto trySelect = [&]() -> bool {
        if (!m_tree) return false;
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
        if (!m_outlineComponentFilter.isEmpty()) {
            m_outlineComponentFilter.clear();
            changed = true;
        }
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
            if (trySelect()) return;
        }
        for (const auto& a : m_analyses) {
            if (a.id == id) {
                selectAnalysisFromOutline(id);
                return;
            }
        }
    }
}

void FmeaView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void FmeaView::refresh() {
    m_refreshPending = false;
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::fmeaFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_analyses = m_ws->collectFmeaAnalyses(m_projectPath, incSubs);
    m_items = m_ws->collectFmeaItems(m_projectPath, incSubs);
    m_mitigations = m_ws->collectFmeaMitigations(m_projectPath, incSubs);

    const QString prev = m_analysisFilter->currentData().toString();
    m_analysisFilter->blockSignals(true);
    m_analysisFilter->clear();
    m_analysisFilter->addItem(tr("All FMEA Suites (%1)").arg(m_analyses.size()), QString());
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
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(f.projectPath));
            suggestions[QStringLiteral("severity")].append(QString::number(f.severity));
            suggestions[QStringLiteral("occurrence")].append(QString::number(f.occurrence));
            suggestions[QStringLiteral("detection")].append(QString::number(f.detection));
            suggestions[QStringLiteral("rpn")].append(QString::number(f.rpn()));
        }
        for (const auto& m : m_mitigations) {
            if (!m.owner.trimmed().isEmpty()) {
                suggestions[QStringLiteral("owner")].append(m.owner.trimmed());
            }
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
    const bool groupByComponent = AppSettings::fmeaGroupByComponent();
    if (groupByComponent != m_lastGroupByComponent) {
        m_lastGroupByComponent = groupByComponent;
        if (!groupByComponent) {
            if (m_tree->isColumnHidden(kColComponent)) {
                if (m_colHelper) {
                    m_colHelper->runWithoutSaving([&]() { m_tree->setColumnHidden(kColComponent, false); });
                } else {
                    m_tree->setColumnHidden(kColComponent, false);
                }
                m_lastComponentColHidden = false;
                syncFilterFieldCombo();
            }
        } else if (!m_userToggledComponentCol) {
            if (!m_tree->isColumnHidden(kColComponent)) {
                if (m_colHelper) {
                    m_colHelper->runWithoutSaving([&]() { m_tree->setColumnHidden(kColComponent, true); });
                } else {
                    m_tree->setColumnHidden(kColComponent, true);
                }
                m_lastComponentColHidden = true;
                syncFilterFieldCombo();
            }
        }
    }
    const bool highlightAutoTags = AppSettings::highlightAutoTagText();
    const bool showTitleIcons = AppSettings::showTitleIcons();
    const QPalette treePal = m_tree->palette();
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    const QColor disabledTextColor = treePal.color(QPalette::Disabled, QPalette::Text);

    QSet<QString> suspectIds;
    if (useCustomFilter) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    QSet<QString> visibleFmeaIds;
    visibleFmeaIds.reserve(m_items.size());
    for (const auto& f : m_items) {
        visibleFmeaIds.insert(f.id);
    }

    QHash<QString, QString> artifactSubTypes;
    QHash<QString, QString> artifactStatuses;
    QHash<QString, QString> artifactTitles;
    for (const auto& a : m_ws->index().allArtifacts()) {
        artifactSubTypes.insert(a.id, a.subType);
        artifactStatuses.insert(a.id, a.status);
        artifactTitles.insert(a.id, a.title);
    }

    QHash<QString, FmeaMitigation> mitById;
    mitById.reserve(m_mitigations.size());
    for (const auto& m : m_mitigations) {
        mitById.insert(m.id, m);
        artifactStatuses.insert(m.id, m.status);
        if (!m.title.isEmpty()) artifactTitles.insert(m.id, m.title);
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

    QHash<QString, QList<LinkedArtifactEntry>> mitigationsByFmeaId;
    QHash<QString, QStringList> fmLinkedMitIds;
    QHash<QString, QSet<QString>> mitTargetFmIds;
    QHash<QString, QList<LinkedArtifactEntry>> mitDownstreamLinksByMitId;

    const auto appendUniqueEntry = [](QHash<QString, QList<LinkedArtifactEntry>>& map,
                                      const QString& ownerId,
                                      LinkedArtifactEntry entry) {
        auto& list = map[ownerId];
        for (auto& existing : list) {
            if (existing.id == entry.id) {
                existing.suspect = existing.suspect || entry.suspect;
                existing.broken = existing.broken || entry.broken;
                if (existing.title.isEmpty()) existing.title = entry.title;
                if (existing.status.isEmpty()) existing.status = entry.status;
                return;
            }
        }
        list.append(std::move(entry));
    };

    const auto makeEntry = [&](const QString& id,
                               const QString& title,
                               ArtifactType type,
                               const QString& fallbackStatus,
                               const QString& projectPath,
                               bool suspect,
                               bool broken) -> LinkedArtifactEntry {
        LinkedArtifactEntry entry;
        entry.id = id;
        entry.title = title.isEmpty() ? artifactTitles.value(id) : title;
        entry.type = type;
        entry.subType = artifactSubTypes.value(id);
        entry.status = artifactStatuses.value(id, fallbackStatus);
        entry.projectPath = projectPath;
        if (entry.type == ArtifactType::Requirement) {
            entry.moduleTitle = reqIdToModuleTitle.value(id);
        }
        entry.suspect = suspect;
        entry.broken = broken;
        return entry;
    };

    for (const auto& lk : m_ws->index().allLinks()) {
        // 1. Failure Mode <-> Mitigating artifacts (Mitigations, Requirements, etc.)
        if (lk.relation == QLatin1String("mitigated_by")) {
            if (visibleFmeaIds.contains(lk.sourceId)) {
                appendUniqueEntry(mitigationsByFmeaId, lk.sourceId,
                                  makeEntry(lk.targetId, lk.targetTitle, lk.targetType,
                                            lk.targetStatus, lk.targetProject, lk.suspect, lk.broken));
            }
            if (lk.targetType == ArtifactType::FmeaMitigation || mitById.contains(lk.targetId)) {
                mitTargetFmIds[lk.targetId].insert(lk.sourceId);
                if (visibleFmeaIds.contains(lk.sourceId)) {
                    auto& ids = fmLinkedMitIds[lk.sourceId];
                    if (!ids.contains(lk.targetId)) ids.append(lk.targetId);
                }
            }
        } else if (lk.relation == QLatin1String("mitigates")) {
            if (visibleFmeaIds.contains(lk.targetId)) {
                appendUniqueEntry(mitigationsByFmeaId, lk.targetId,
                                  makeEntry(lk.sourceId, lk.sourceTitle, lk.sourceType,
                                            lk.sourceStatus, lk.sourceProject, lk.suspect, lk.broken));
            }
            if (lk.sourceType == ArtifactType::FmeaMitigation || mitById.contains(lk.sourceId)) {
                mitTargetFmIds[lk.sourceId].insert(lk.targetId);
                if (visibleFmeaIds.contains(lk.targetId)) {
                    auto& ids = fmLinkedMitIds[lk.targetId];
                    if (!ids.contains(lk.sourceId)) ids.append(lk.sourceId);
                }
            }
        }

        // 2. Mitigation <-> Downstream/related artifacts (WorkItem, TestCase, Requirement)
        if (lk.sourceType == ArtifactType::FmeaMitigation || mitById.contains(lk.sourceId)) {
            const bool matchTarget =
                (lk.targetType == ArtifactType::WorkItem && lk.relation == QLatin1String("implemented_by")) ||
                (lk.targetType == ArtifactType::TestCase &&
                 (lk.relation == QLatin1String("verified_by") || lk.relation == QLatin1String("tests"))) ||
                (lk.targetType == ArtifactType::Requirement &&
                 (lk.relation == QLatin1String("implements") || lk.relation == QLatin1String("derives_from")));
            if (matchTarget) {
                appendUniqueEntry(mitDownstreamLinksByMitId, lk.sourceId,
                                  makeEntry(lk.targetId, lk.targetTitle, lk.targetType,
                                            lk.targetStatus, lk.targetProject, lk.suspect, lk.broken));
            }
        }
        if (lk.targetType == ArtifactType::FmeaMitigation || mitById.contains(lk.targetId)) {
            const bool matchSource =
                (lk.sourceType == ArtifactType::WorkItem && lk.relation == QLatin1String("implements")) ||
                (lk.sourceType == ArtifactType::TestCase &&
                 (lk.relation == QLatin1String("verifies") || lk.relation == QLatin1String("tests"))) ||
                (lk.sourceType == ArtifactType::Requirement &&
                 (lk.relation == QLatin1String("implements") || lk.relation == QLatin1String("derives_from")));
            if (matchSource) {
                appendUniqueEntry(mitDownstreamLinksByMitId, lk.targetId,
                                  makeEntry(lk.sourceId, lk.sourceTitle, lk.sourceType,
                                            lk.sourceStatus, lk.sourceProject, lk.suspect, lk.broken));
            }
        }
    }

    // Resolve any cross-project mitigations linked to visible failure modes
    for (auto it = fmLinkedMitIds.constBegin(); it != fmLinkedMitIds.constEnd(); ++it) {
        for (const QString& mid : it.value()) {
            if (!mitById.contains(mid)) {
                if (const auto found = m_ws->findFmeaMitigationById(mid)) {
                    mitById.insert(mid, *found);
                }
            }
        }
    }

    const QColor linkColor = treePal.color(QPalette::Link);
    const QString linkColorHex = linkColor.isValid() ? linkColor.name() : QStringLiteral("#1565c0");

    auto populateLinksCell = [&](QTreeWidgetItem* row,
                                 const QList<LinkedArtifactEntry>& entries,
                                 const QString& plainText,
                                 const QString& cellObjName,
                                 const QString& linkObjName) {
        row->setData(kColLinks, kSortKeyRole, plainText.toLower());
        if (entries.isEmpty()) {
            row->setText(kColLinks, QStringLiteral("—"));
            row->setForeground(kColLinks, disabledTextColor);
            return;
        }
        row->setText(kColLinks, QString());
        auto* cellWidget = new QWidget(m_tree);
        cellWidget->setObjectName(cellObjName);
        cellWidget->setAttribute(Qt::WA_TranslucentBackground);
        cellWidget->setAutoFillBackground(false);
        auto* cellLay = new QVBoxLayout(cellWidget);
        cellLay->setContentsMargins(4, 2, 4, 2);
        cellLay->setSpacing(3);

        bool anySuspectOrBroken = false;
        for (const auto& entry : entries) {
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

            if (entry.type == ArtifactType::FmeaMitigation && !entry.status.isEmpty()) {
                labelHtml += QStringLiteral(" <span style=\"opacity:0.8;\">[%1]</span>")
                    .arg(entry.status.toHtmlEscaped());
            }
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
            linkLbl->setObjectName(linkObjName);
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
            row->setBackground(kColLinks, QColor(255, 243, 205));
        }
        m_tree->setItemWidget(row, kColLinks, cellWidget);
    };

    auto mitigationMatchesQuery = [&](const FmeaMitigation& m) -> bool {
        if (q.isEmpty()) return true;
        const QString mitProj = m_ws->projectDisplayLabel(m.projectPath);
        const int targetCount = mitTargetFmIds.value(m.id).size();
        const QString titleText = (targetCount > 1)
            ? QStringLiteral("%1 %2").arg(m.title, tr("[shared · %1 modes]").arg(targetCount))
            : m.title;
        const QString actionSum = mitigationActionSummary(m);
        const QString downPlain = formatLinksPlainText(mitDownstreamLinksByMitId.value(m.id), m_ws);
        const QString typeText = tr("Mitigation (%1)").arg(m.mitigationType);
        const auto mAutoTags = AutoTagEngine::evaluateFmeaMitigation(
            m, tagCfg, linkSummary.linkedIds.contains(m.id), linkSummary.suspectIds.contains(m.id));
        const QString mTagsPlain = AutoTagEngine::toPlainText(AutoTagEngine::mergeTags(m.tags, mAutoTags));

        if (colIdx >= 0) {
            return mitigationColumnText(m, colIdx, titleText, mitProj, actionSum, downPlain, typeText, mTagsPlain)
                .toLower().contains(q);
        }
        for (int c = 0; c < m_tree->columnCount(); ++c) {
            if (m_tree->isColumnHidden(c)) continue;
            if (mitigationColumnText(m, c, titleText, mitProj, actionSum, downPlain, typeText, mTagsPlain)
                    .toLower().contains(q)) {
                return true;
            }
        }
        return false;
    };

    auto populateMitigationRow = [&](QTreeWidgetItem* parentItem, const FmeaMitigation& m) {
        auto* mitRow = new SortableTreeWidgetItem(parentItem);
        mitRow->setData(0, kRoleArtifactId, m.id);
        mitRow->setData(0, kRoleNodeType, QStringLiteral("mitigation"));

        const QString mitProj = m_ws->projectDisplayLabel(m.projectPath);
        const QSet<QString> targetFmSet = mitTargetFmIds.value(m.id);
        const int targetCount = targetFmSet.size();
        const QString titleText = (targetCount > 1)
            ? QStringLiteral("%1 %2").arg(m.title, tr("[shared · %1 modes]").arg(targetCount))
            : m.title;
        const QString actionSum = mitigationActionSummary(m);
        const QList<LinkedArtifactEntry> downEntries = mitDownstreamLinksByMitId.value(m.id);
        const QString downPlain = formatLinksPlainText(downEntries, m_ws);
        const QString typeText = tr("Mitigation (%1)").arg(m.mitigationType);
        const auto mAutoTags = AutoTagEngine::evaluateFmeaMitigation(
            m, tagCfg, linkSummary.linkedIds.contains(m.id), linkSummary.suspectIds.contains(m.id));
        const QList<TagBadge> mBadges = AutoTagEngine::mergeTags(m.tags, mAutoTags);

        mitRow->setText(kColId, m.id);
        mitRow->setText(kColTitle, titleText);
        if (showTitleIcons) {
            mitRow->setIcon(kColTitle, IconProvider::fmeaMitigation());
        }
        if (targetCount > 1) {
            QStringList sharedLines;
            QStringList sortedFmIds = targetFmSet.values();
            sortedFmIds.sort();
            for (const QString& fid : sortedFmIds) {
                const QString fTitle = artifactTitles.value(fid);
                sharedLines.append(fTitle.isEmpty() ? fid : QStringLiteral("%1 — %2").arg(fid, fTitle));
            }
            mitRow->setToolTip(kColTitle,
                               tr("Shared mitigation linked to %1 failure modes:\n• %2")
                                   .arg(targetCount)
                                   .arg(sharedLines.join(QStringLiteral("\n• "))));
        }

        mitRow->setText(kColProject, mitProj);
        mitRow->setText(kColCauseOrAction, actionSum);
        {
            QStringList actionTips;
            actionTips.append(tr("Control Strategy: %1").arg(fmeaControlStrategyDisplayName(m.controlStrategy)));
            if (!m.recommendedAction.trimmed().isEmpty()) {
                actionTips.append(tr("Recommended Action:\n%1").arg(m.recommendedAction.trimmed()));
            }
            if (!m.actionsTaken.trimmed().isEmpty()) {
                actionTips.append(tr("Actions Taken:\n%1").arg(m.actionsTaken.trimmed()));
            }
            mitRow->setToolTip(kColCauseOrAction, actionTips.join(QStringLiteral("\n\n")));
        }

        for (int c : {kColSeverity, kColOccurrence, kColDetection, kColRpn, kColActionPriority, kColResidualRisk}) {
            mitRow->setText(c, QString());
            mitRow->setData(c, kSortKeyRole, -1);
        }

        mitRow->setText(kColStatus, m.status);
        mitRow->setToolTip(kColStatus, fmeaMitigationStatusDisplayName(m.status));

        const QString ownerStr = m.owner.trimmed();
        if (ownerStr.isEmpty()) {
            mitRow->setText(kColOwner, QStringLiteral("—"));
            mitRow->setForeground(kColOwner, disabledTextColor);
        } else {
            mitRow->setText(kColOwner, ownerStr);
        }

        const QString targetStr = m.targetDate.trimmed();
        if (targetStr.isEmpty()) {
            mitRow->setText(kColTargetDate, QStringLiteral("—"));
            mitRow->setForeground(kColTargetDate, disabledTextColor);
        } else {
            mitRow->setText(kColTargetDate, targetStr);
        }
        const QString compStr = m.completionDate.trimmed();
        if (!compStr.isEmpty()) {
            mitRow->setToolTip(kColTargetDate,
                               targetStr.isEmpty()
                                   ? tr("Completed: %1").arg(compStr)
                                   : tr("Target Date: %1\nCompleted: %2").arg(targetStr, compStr));
        }

        populateLinksCell(mitRow, downEntries, downPlain,
                          QStringLiteral("FmeaMitigationLinksCell"),
                          QStringLiteral("FmeaMitigationLink"));

        mitRow->setText(kColType, typeText);
        mitRow->setIcon(kColType, IconProvider::fmeaMitigation());
        mitRow->setToolTip(kColType, fmeaMitigationTypeDisplayName(m.mitigationType));
        TagPillDelegate::setBadges(mitRow, kColTags, mBadges);

        if (highlightAutoTags) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(mBadges, treePal)) {
                const QBrush tagBrush(*tagColor);
                mitRow->setForeground(kColId, tagBrush);
                mitRow->setForeground(kColTitle, tagBrush);
            }
        }
    };

    m_tree->setRootIsDecorated(!flatList);
    m_tree->setUniformRowHeights(flatList && AppSettings::fmeaWrappedColumns().isEmpty());
    if (m_expandBar) {
        m_expandBar->setVisible(!flatList);
        m_expandBar->setEnabled(!flatList);
    }

    QHash<QString, QString> analysisIdToTitle;
    analysisIdToTitle.reserve(m_analyses.size());
    for (const auto& a : m_analyses) {
        analysisIdToTitle.insert(a.id, a.title.trimmed().isEmpty() ? a.id : a.title.trimmed());
    }

    struct FmeaRollupStats {
        int modeCount = 0;
        int verifiedCount = 0;
        int maxS = 0;
        int maxO = 0;
        int maxD = 0;
        int maxRpn = 0;
        int maxApRank = 0;
        QSet<QString> mitigationIds;
    };
    QHash<QTreeWidgetItem*, FmeaRollupStats> compStats;
    QMap<QString, QTreeWidgetItem*> compNodes;
    int nextCompIdx = 1;
    const QString fmTypeLabel = tr("Failure Mode");

    for (const auto& f : m_items) {
        if (!wsFilter.isEmpty() && f.analysisId != wsFilter) continue;
        if (!m_outlineComponentFilter.isEmpty()) {
            const QString effectiveComp = f.itemComponent.isEmpty() ? tr("Unspecified Component") : f.itemComponent;
            if (f.itemComponent != m_outlineComponentFilter && effectiveComp != m_outlineComponentFilter) {
                continue;
            }
        }
        const QString ap = f.actionPriority();
        const QString fmeaTypeCode = f.fmeaType.trimmed().isEmpty() ? QStringLiteral("DFMEA") : f.fmeaType.trimmed();
        const QString suiteTitle = f.analysisId.isEmpty()
            ? QStringLiteral("—")
            : analysisIdToTitle.value(f.analysisId, f.analysisId);

        const QString projLabel = m_ws->projectDisplayLabel(f.projectPath);
        const QList<LinkedArtifactEntry> mitEntries = mitigationsByFmeaId.value(f.id);
        const QString mitigatedByText = formatLinksPlainText(mitEntries, m_ws);

        // In tree mode, exclude child FmeaMitigation links from the Failure Mode Links cell to avoid duplication
        QList<LinkedArtifactEntry> treeNonMitEntries;
        if (!flatList) {
            for (const auto& e : mitEntries) {
                if (e.type == ArtifactType::FmeaMitigation || mitById.contains(e.id)) continue;
                treeNonMitEntries.append(e);
            }
        }
        const QString treeLinksPlain = flatList ? mitigatedByText : formatLinksPlainText(treeNonMitEntries, m_ws);

        // Gather linked FmeaMitigation child objects (sorted deterministically by ID)
        QList<FmeaMitigation> childMits;
        QStringList linkedMitIdList = fmLinkedMitIds.value(f.id);
        linkedMitIdList.sort();
        childMits.reserve(linkedMitIdList.size());
        QStringList uniqueOwners;
        QString earliestOpenDate;
        QString earliestAnyDate;
        for (const QString& mid : linkedMitIdList) {
            const auto itMit = mitById.constFind(mid);
            if (itMit == mitById.constEnd()) continue;
            const FmeaMitigation& m = itMit.value();
            childMits.append(m);
            const QString ow = m.owner.trimmed();
            if (!ow.isEmpty() && !uniqueOwners.contains(ow)) {
                uniqueOwners.append(ow);
            }
            const QString td = m.targetDate.trimmed();
            if (!td.isEmpty()) {
                if (earliestAnyDate.isEmpty() || td < earliestAnyDate) {
                    earliestAnyDate = td;
                }
                const bool closed =
                    m.status.compare(QLatin1String("Completed"), Qt::CaseInsensitive) == 0 ||
                    m.status.compare(QLatin1String("Verified"), Qt::CaseInsensitive) == 0 ||
                    m.status.compare(QLatin1String("Rejected"), Qt::CaseInsensitive) == 0;
                if (!closed && (earliestOpenDate.isEmpty() || td < earliestOpenDate)) {
                    earliestOpenDate = td;
                }
            }
        }
        const QString ownersJoined = uniqueOwners.join(QStringLiteral(", "));
        const QString fmOwnerText = ownersJoined.isEmpty() ? QStringLiteral("—") : ownersJoined;
        const QString fmTargetDateText = !earliestOpenDate.isEmpty()
            ? earliestOpenDate
            : (!earliestAnyDate.isEmpty() ? earliestAnyDate : QStringLiteral("—"));

        const auto autoTags = AutoTagEngine::evaluateFmeaItem(
            f, tagCfg, linkSummary.linkedIds.contains(f.id), linkSummary.suspectIds.contains(f.id));
        const QList<TagBadge> badges = AutoTagEngine::mergeTags(f.tags, autoTags);
        const QString tagsPlain = AutoTagEngine::toPlainText(badges);

        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = fmeaItemColumnText(f, colIdx, suiteTitle, projLabel, fmOwnerText, fmTargetDateText,
                                           mitigatedByText, fmTypeLabel, tagsPlain)
                            .toLower().contains(q);
            } else {
                for (int c = 0; c < m_tree->columnCount(); ++c) {
                    if (m_tree->isColumnHidden(c)) continue;
                    if (fmeaItemColumnText(f, c, suiteTitle, projLabel, fmOwnerText, fmTargetDateText,
                                           mitigatedByText, fmTypeLabel, tagsPlain)
                            .toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) {
                for (const auto& m : childMits) {
                    if (mitigationMatchesQuery(m)) {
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
                if (key == QLatin1String("fmeaType"))       return fmeaTypeCode;
                if (key == QLatin1String("component"))      return f.itemComponent;
                if (key == QLatin1String("failureMode"))    return f.failureMode;
                if (key == QLatin1String("rootCause"))      return f.failureCause;
                if (key == QLatin1String("actionPriority")) return ap;
                if (key == QLatin1String("riskStatus"))     return f.riskStatus;
                if (key == QLatin1String("classification")) return f.classification;
                if (key == QLatin1String("owner"))          return ownersJoined;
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
        const int apRank = (ap == QLatin1String("High")) ? 3 : (ap == QLatin1String("Medium") ? 2 : 1);
        if (flatList || !groupByComponent) {
            row = new SortableTreeWidgetItem(m_tree);
        } else {
            const QString compName = f.itemComponent.trimmed().isEmpty()
                ? tr("Unspecified Component")
                : f.itemComponent.trimmed();
            QTreeWidgetItem* compNode = compNodes.value(compName, nullptr);
            if (!compNode) {
                compNode = new SortableTreeWidgetItem(m_tree);
                const int compIdx = nextCompIdx++;
                compNode->setData(0, kRoleNodeType, QStringLiteral("component"));
                compNode->setText(kColId, QString::number(compIdx));
                compNode->setData(kColId, kSortKeyRole, compIdx);
                compNode->setData(0, kRoleComponentName, compName);
                compNode->setText(kColTitle, f.functionDesc.trimmed().isEmpty()
                                         ? compName
                                         : QStringLiteral("%1 — %2").arg(compName, f.functionDesc.trimmed()));
                if (showTitleIcons) {
                    compNode->setIcon(kColTitle, IconProvider::fmeaComponent());
                }
                compNode->setText(kColComponent, compName);
                compNode->setText(kColProject, projLabel);
                compNode->setText(kColType, tr("Component"));
                compNode->setIcon(kColType, IconProvider::fmeaComponent());
                compNodes.insert(compName, compNode);
            }

            FmeaRollupStats& st = compStats[compNode];
            ++st.modeCount;
            if (f.riskStatus.compare(QLatin1String("Mitigated"), Qt::CaseInsensitive) == 0 ||
                f.riskStatus.compare(QLatin1String("Accepted"), Qt::CaseInsensitive) == 0) {
                ++st.verifiedCount;
            }
            st.maxS = std::max(st.maxS, f.severity);
            st.maxO = std::max(st.maxO, f.occurrence);
            st.maxD = std::max(st.maxD, f.detection);
            st.maxRpn = std::max(st.maxRpn, f.rpn());
            st.maxApRank = std::max(st.maxApRank, apRank);
            for (const auto& m : childMits) {
                st.mitigationIds.insert(m.id);
            }

            row = new SortableTreeWidgetItem(compNode);
        }

        row->setData(0, kRoleArtifactId, f.id);
        row->setData(0, kRoleNodeType, QStringLiteral("failure_mode"));
        row->setText(kColId, f.id);
        row->setText(kColTitle, f.failureMode);
        if (showTitleIcons) {
            row->setIcon(kColTitle, IconProvider::fmeaFailure(ap));
        }
        row->setText(kColFmeaType, fmeaTypeCode);
        row->setToolTip(kColFmeaType, fmeaTypeDisplayName(fmeaTypeCode));
        row->setText(kColComponent, f.itemComponent);
        row->setText(kColSuite, suiteTitle);
        row->setText(kColProject, projLabel);
        row->setText(kColCauseOrAction, f.failureCause);
        row->setText(kColSeverity, QString::number(f.severity));
        row->setData(kColSeverity, kSortKeyRole, f.severity);
        row->setText(kColOccurrence, QString::number(f.occurrence));
        row->setData(kColOccurrence, kSortKeyRole, f.occurrence);
        row->setText(kColDetection, QString::number(f.detection));
        row->setData(kColDetection, kSortKeyRole, f.detection);
        row->setText(kColRpn, QString::number(f.rpn()));
        row->setData(kColRpn, kSortKeyRole, f.rpn());
        row->setText(kColActionPriority, ap);
        row->setData(kColActionPriority, kSortKeyRole, apRank);
        row->setText(kColStatus, f.riskStatus);

        if (highlightAutoTags) {
            if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(badges, treePal)) {
                const QBrush tagBrush(*tagColor);
                row->setForeground(kColId, tagBrush);
                row->setForeground(kColTitle, tagBrush);
            }
        }

        if (f.hasPostEvaluation()) {
            const QString pap = f.postActionPriority();
            row->setText(kColResidualRisk, QStringLiteral("%1 (%2)").arg(f.postRpn()).arg(pap));
            row->setData(kColResidualRisk, kSortKeyRole, f.postRpn());
        } else {
            row->setText(kColResidualRisk, QStringLiteral("—"));
            row->setData(kColResidualRisk, kSortKeyRole, -1);
        }

        if (flatList) {
            row->setText(kColOwner, fmOwnerText);
            if (ownersJoined.isEmpty()) {
                row->setForeground(kColOwner, disabledTextColor);
            }
            row->setText(kColTargetDate, fmTargetDateText);
            if (fmTargetDateText == QLatin1String("—")) {
                row->setForeground(kColTargetDate, disabledTextColor);
            }
            populateLinksCell(row, mitEntries, mitigatedByText,
                              QStringLiteral("FmeaMitigatedByCell"),
                              QStringLiteral("FmeaMitigatedByLink"));
        } else {
            row->setText(kColOwner, QString());
            row->setText(kColTargetDate, QString());
            populateLinksCell(row, treeNonMitEntries, treeLinksPlain,
                              QStringLiteral("FmeaMitigatedByCell"),
                              QStringLiteral("FmeaMitigatedByLink"));
        }

        row->setText(kColType, fmTypeLabel);
        row->setIcon(kColType, IconProvider::fmeaFailure(ap));
        TagPillDelegate::setBadges(row, kColTags, badges);

        // Linked FmeaMitigation child rows under this Failure Mode in tree mode
        if (!flatList) {
            for (const auto& m : childMits) {
                populateMitigationRow(row, m);
            }
        }
    }

    if (!flatList) {
        const QPalette pal = m_tree->palette();
        const QFont baseFont = m_tree->font();
        const QColor mutedColor = pal.color(QPalette::PlaceholderText);
        const bool showRollups = AppSettings::hierarchyShowRollups();

        // Bottom group for orphan/unlinked mitigations (no linked Failure Mode anywhere in workspace)
        if (wsFilter.isEmpty() && m_outlineComponentFilter.isEmpty() && !useCustomFilter) {
            QList<FmeaMitigation> unlinkedMits;
            for (const auto& m : m_mitigations) {
                if (!mitTargetFmIds.value(m.id).isEmpty()) continue;
                if (!q.isEmpty() && !mitigationMatchesQuery(m)) continue;
                unlinkedMits.append(m);
            }
            if (!unlinkedMits.isEmpty()) {
                auto* unlinkedNode = new SortableTreeWidgetItem(m_tree);
                unlinkedNode->setData(0, kRoleNodeType, QStringLiteral("unlinked_group"));
                unlinkedNode->setText(kColId, tr("Unlinked"));
                unlinkedNode->setText(kColTitle, tr("Unlinked Mitigations"));
                if (showTitleIcons) {
                    unlinkedNode->setIcon(kColTitle, IconProvider::fmeaMitigation());
                }
                unlinkedNode->setText(
                    kColCauseOrAction,
                    (unlinkedMits.size() == 1)
                        ? tr("1 mitigation")
                        : tr("%1 mitigations").arg(unlinkedMits.size()));
                unlinkedNode->setForeground(kColCauseOrAction, mutedColor);
                unlinkedNode->setText(kColType, tr("Mitigations"));
                unlinkedNode->setIcon(kColType, IconProvider::fmeaMitigation());
                for (int c : {kColSeverity, kColOccurrence, kColDetection, kColRpn, kColActionPriority, kColResidualRisk}) {
                    unlinkedNode->setData(c, kSortKeyRole, -1);
                }
                applyHierarchyRowStyle(unlinkedNode, m_tree->columnCount(), 0, pal, baseFont, boldHeaders);
                for (const auto& m : unlinkedMits) {
                    populateMitigationRow(unlinkedNode, m);
                }
            }
        }

        auto applyRollupAndStyle = [&](QTreeWidgetItem* node,
                                       int level,
                                       const FmeaRollupStats& st) {
            if (!node) return;
            applyHierarchyRowStyle(node, m_tree->columnCount(), level, pal, baseFont, boldHeaders);
            node->setData(kColResidualRisk, kSortKeyRole, -1);
            if (!showRollups) {
                for (int c = kColSeverity; c <= kColActionPriority; ++c) {
                    node->setData(c, kSortKeyRole, -1);
                }
                return;
            }
            const QString modesStr = (st.modeCount == 1) ? tr("1 mode") : tr("%1 modes").arg(st.modeCount);
            node->setText(kColCauseOrAction, modesStr);
            if (!st.mitigationIds.isEmpty()) {
                const int mc = st.mitigationIds.size();
                const QString mitsStr = (mc == 1) ? tr("1 mitigation") : tr("%1 mitigations").arg(mc);
                node->setToolTip(kColCauseOrAction, QStringLiteral("%1 · %2").arg(node->text(kColCauseOrAction), mitsStr));
            }
            node->setForeground(kColCauseOrAction, mutedColor);

            if (st.modeCount > 0) {
                node->setText(kColSeverity, QString::number(st.maxS));
                node->setData(kColSeverity, kSortKeyRole, st.maxS);
                node->setText(kColOccurrence, QString::number(st.maxO));
                node->setData(kColOccurrence, kSortKeyRole, st.maxO);
                node->setText(kColDetection, QString::number(st.maxD));
                node->setData(kColDetection, kSortKeyRole, st.maxD);
                node->setText(kColRpn, tr("max %1").arg(st.maxRpn));
                node->setData(kColRpn, kSortKeyRole, st.maxRpn);
                const QString worstAp = (st.maxApRank >= 3)
                    ? QStringLiteral("High")
                    : (st.maxApRank == 2 ? QStringLiteral("Medium") : QStringLiteral("Low"));
                node->setText(kColActionPriority, worstAp);
                node->setData(kColActionPriority, kSortKeyRole, st.maxApRank);
                node->setText(kColStatus, tr("%1/%2 Mitigated").arg(st.verifiedCount).arg(st.modeCount));
            } else {
                for (int c = kColSeverity; c <= kColActionPriority; ++c) {
                    node->setData(c, kSortKeyRole, -1);
                }
            }
        };

        for (auto it = compNodes.begin(); it != compNodes.end(); ++it) {
            applyRollupAndStyle(it.value(), 0, compStats.value(it.value()));
        }
        m_tree->expandAll();
    }
    m_tree->setSortingEnabled(wasSorting);
    if (m_colHelper && m_colHelper->hasSavedWidths()) {
        m_colHelper->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTreeColumns(m_tree, kColTitle, 240, {{kColLinks, 280}});
        };
        if (m_colHelper) m_colHelper->runWithoutSaving(doFit);
        else doFit();
    }
    applyWrappedColumns(m_tree, AppSettings::fmeaWrappedColumns(),
                        {kColActionPriority, kColStatus, kColResidualRisk, kColLinks, kColTags}, false);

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
    dlg.setWindowTitle(tr("Create New FMEA Suite"));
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
    auto* typeDescLbl = new QLabel(fmeaTypeShortDescription(typeCombo->currentData().toString()), &dlg);
    typeDescLbl->setWordWrap(true);
    typeDescLbl->setForegroundRole(QPalette::PlaceholderText);
    connect(typeCombo, &QComboBox::currentIndexChanged, &dlg, [typeCombo, typeDescLbl]() {
        typeDescLbl->setText(fmeaTypeShortDescription(typeCombo->currentData().toString()));
    });

    form->addRow(tr("Target Project *:"), projCombo);
    form->addRow(tr("Suite Title *:"), titleEdit);
    form->addRow(tr("Default FMEA Type *:"), typeCombo);
    form->addRow(QString(), typeDescLbl);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Suite Title is required."));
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
    dlg.resize(580, 430);
    auto* form = new QFormLayout(&dlg);

    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* wsCombo = new QComboBox(&dlg);
    wsCombo->addItem(tr("(General / Unassigned FMEA Suite)"), QString());
    for (const auto& a : m_analyses) {
        wsCombo->addItem(QStringLiteral("%1 — %2 (%3)").arg(a.id, a.title, a.fmeaType), a.id);
    }
    const QString targetWs = defaultAnalysisId.isEmpty() ? m_analysisFilter->currentData().toString() : defaultAnalysisId;
    const int wIdx = wsCombo->findData(targetWs);
    if (wIdx >= 0) wsCombo->setCurrentIndex(wIdx);

    auto* fmeaTypeCombo = new QComboBox(&dlg);
    fmeaTypeCombo->setObjectName(QStringLiteral("FmeaTypeCombo"));
    for (const QString& code : fmeaTypes()) {
        fmeaTypeCombo->addItem(fmeaTypeDisplayName(code), code);
    }
    auto* typeDescLbl = new QLabel(&dlg);
    typeDescLbl->setObjectName(QStringLiteral("FmeaTypeDescLabel"));
    typeDescLbl->setWordWrap(true);
    typeDescLbl->setForegroundRole(QPalette::PlaceholderText);

    auto* compEdit = new QLineEdit(defaultComponent, &dlg);
    auto* funcEdit = new QLineEdit(&dlg);
    auto* modeEdit = new QLineEdit(&dlg);
    auto* causeEdit = new QLineEdit(&dlg);
    auto* extraCombo = new QComboBox(&dlg);
    extraCombo->setEditable(true);
    QString activeExtraKey;

    form->addRow(tr("Target Project *:"), projCombo);
    form->addRow(tr("FMEA Suite:"), wsCombo);
    form->addRow(tr("FMEA Type *:"), fmeaTypeCombo);
    form->addRow(QString(), typeDescLbl);
    form->addRow(tr("Component / Item *:"), compEdit);
    form->addRow(tr("Intended Function *:"), funcEdit);
    form->addRow(tr("Failure Mode *:"), modeEdit);
    form->addRow(tr("Root Cause *:"), causeEdit);
    form->addRow(tr("Methodology Attribute:"), extraCombo);

    auto adaptForType = [&]() {
        QString fmeaType = fmeaTypeCombo->currentData().toString().trimmed();
        if (fmeaType.isEmpty()) fmeaType = QStringLiteral("DFMEA");
        const FmeaTypeProfile prof = fmeaTypeProfile(fmeaType);
        dlg.setWindowTitle(tr("Add Failure Mode (%1)").arg(prof.fmeaType));
        typeDescLbl->setText(fmeaTypeShortDescription(fmeaType));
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
    auto syncTypeFromSuite = [&]() {
        QString suiteType;
        const QString aid = wsCombo->currentData().toString();
        for (const auto& a : m_analyses) {
            if (a.id == aid) { suiteType = a.fmeaType; break; }
        }
        if (!suiteType.isEmpty()) {
            const int tIdx = fmeaTypeCombo->findData(suiteType);
            if (tIdx >= 0) {
                fmeaTypeCombo->setCurrentIndex(tIdx);
            }
        }
        adaptForType();
    };
    connect(wsCombo, &QComboBox::currentIndexChanged, &dlg, syncTypeFromSuite);
    connect(fmeaTypeCombo, &QComboBox::currentIndexChanged, &dlg, adaptForType);
    syncTypeFromSuite();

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
    f.fmeaType = fmeaTypeCombo->currentData().toString().trimmed();
    if (f.fmeaType.isEmpty()) f.fmeaType = QStringLiteral("DFMEA");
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
    const QString nodeType = item ? item->data(0, kRoleNodeType).toString() : QString();
    const QString artId = item ? item->data(0, kRoleArtifactId).toString() : QString();

    auto makeAct = [](const QString& objName, const QString& text, const QIcon& icon, std::function<void()> fn) {
        ExtraMenuAction ea;
        ea.objectName = objName;
        ea.text = text;
        ea.icon = icon;
        ea.triggered = std::move(fn);
        return ea;
    };

    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = this;
    req.globalPos = m_tree->viewport()->mapToGlobal(pos);
    req.source = ArtifactMenuSource::FmeaModule;
    if (m_colHelper) {
        req.onConfigureColumns = [this](const QPoint& gpos) { m_colHelper->showColumnsMenu(gpos); };
    }

    if (nodeType == QLatin1String("failure_mode") && !artId.isEmpty()) {
        req.artifactId = artId;
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.createLinkedMitigation"),
            tr("Create Linked Mitigation..."),
            IconProvider::fmeaMitigation(),
            [this, artId]() { createMitigationForFailure(artId); }));
        req.onOpen = [this](const QString& id) { emit requestOpenArtifactEditor(id); };
        req.onDelete = [this, artId](const QString&) {
            m_currentItemId = artId;
            deleteSelectedFailureMode();
        };
        req.onMutated = [this](const QString&) { refresh(); };
    } else if (nodeType == QLatin1String("mitigation") && !artId.isEmpty()) {
        req.artifactId = artId;
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.createImplementationTask"),
            tr("Create Implementation Task"),
            IconProvider::tasks(),
            [this, artId]() { createTaskForMitigation(artId); }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.createVerificationTestCase"),
            tr("Create Verification Test Case"),
            IconProvider::tests(),
            [this, artId]() { createTestCaseForMitigation(artId); }));
        req.onOpen = [this](const QString& id) { emit requestOpenArtifactEditor(id); };
        req.onDelete = [this, artId](const QString&) { deleteMitigation(artId); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else {
        const QString comp = (nodeType == QLatin1String("component") && item)
            ? item->data(0, kRoleComponentName).toString()
            : QString();
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newFailureMode"),
            tr("New Failure Mode..."),
            IconProvider::add(),
            [this, comp]() { promptNewFailureMode(comp); }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newMitigationAction"),
            tr("New Mitigation Action..."),
            IconProvider::fmeaMitigation(),
            [this]() { promptNewMitigation(); }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newWorksheet"),
            tr("New FMEA Suite..."),
            IconProvider::fmeaWorksheet(),
            [this]() { promptNewWorksheet(); }));
    }

    ArtifactContextMenuEngine::execMenu(req);
}

void FmeaView::promptNewMitigation(const QString& defaultFmeaId) {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Create New FMEA Mitigation Action"));
    dlg.resize(560, 440);
    auto* form = new QFormLayout(&dlg);

    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(tr("e.g., Add hardware over-voltage crowbar clamp circuit"));

    auto* typeCombo = new QComboBox(&dlg);
    for (const QString& c : fmeaMitigationTypes()) {
        typeCombo->addItem(fmeaMitigationTypeDisplayName(c), c);
    }
    auto* stratCombo = new QComboBox(&dlg);
    for (const QString& c : fmeaControlStrategies()) {
        stratCombo->addItem(fmeaControlStrategyDisplayName(c), c);
    }
    auto* ownerEdit = new QLineEdit(&dlg);
    ownerEdit->setPlaceholderText(AppSettings::userName());
    auto* targetDateEdit = new OptionalDateEdit(&dlg);

    auto* targetFmCombo = new QComboBox(&dlg);
    targetFmCombo->addItem(tr("(None — Link Later)"), QString());
    for (const auto& f : m_items) {
        targetFmCombo->addItem(
            QStringLiteral("%1 — %2 (%3)").arg(f.id, f.failureMode, f.itemComponent),
            f.id);
    }
    if (!defaultFmeaId.isEmpty()) {
        const int fmIdx = targetFmCombo->findData(defaultFmeaId);
        if (fmIdx >= 0) targetFmCombo->setCurrentIndex(fmIdx);
    }

    auto* recEdit = new QTextEdit(&dlg);
    recEdit->setMaximumHeight(110);
    recEdit->setPlaceholderText(tr("Describe the recommended engineering mitigation or control action..."));

    form->addRow(tr("Target Project *:"), projCombo);
    form->addRow(tr("Title *:"), titleEdit);
    form->addRow(tr("Mitigation Type:"), typeCombo);
    form->addRow(tr("Control Strategy:"), stratCombo);
    form->addRow(tr("Responsible Owner:"), ownerEdit);
    form->addRow(tr("Target Date:"), targetDateEdit);
    form->addRow(tr("Mitigates Failure Mode:"), targetFmCombo);
    form->addRow(tr("Recommended Action *:"), recEdit);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Mitigation Title is required."));
            titleEdit->setFocus();
            return;
        }
        if (recEdit->toPlainText().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Recommended Action is required."));
            recEdit->setFocus();
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetProj = projCombo->currentData().toString();
    const auto* node = m_ws->findProjectNode(targetProj);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    FmeaMitigation m;
    m.id = m_ws->nextArtifactId(targetProj, prefix, QStringLiteral("MIT"), QStringLiteral("fmea/mitigations"));
    m.title = titleEdit->text().trimmed();
    m.mitigationType = typeCombo->currentData().toString();
    m.controlStrategy = stratCombo->currentData().toString();
    m.owner = ownerEdit->text().trimmed();
    m.targetDate = targetDateEdit->isoDate();
    m.recommendedAction = recEdit->toPlainText().trimmed();
    m.status = QStringLiteral("Open");

    if (!m_ws->saveFmeaMitigation(targetProj, m)) return;

    const QString fmId = targetFmCombo->currentData().toString();
    if (!fmId.isEmpty()) {
        m_ws->addLink(m.id, fmId, QStringLiteral("mitigates"));
        if (auto fm = m_ws->findFmeaItemById(fmId)) {
            if (fm->riskStatus.compare(QLatin1String("Open"), Qt::CaseInsensitive) == 0) {
                fm->riskStatus = QStringLiteral("Mitigating");
                m_ws->saveFmeaItem(fm->projectPath, *fm);
            }
        }
    }

    refresh();
    m_currentItemId = m.id;
    emit requestOpenNewArtifactEditor(m.id);
}

void FmeaView::createMitigationForFailure(const QString& fmeaId) {
    const auto fm = m_ws->findFmeaItemById(fmeaId);
    if (!fm) return;
    const auto* node = m_ws->findProjectNode(fm->projectPath);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    FmeaMitigation m;
    m.id = m_ws->nextArtifactId(fm->projectPath, prefix, QStringLiteral("MIT"), QStringLiteral("fmea/mitigations"));
    m.title = tr("Mitigate %1: %2 (%3)").arg(fm->id, fm->itemComponent, fm->failureMode);
    m.mitigationType = QStringLiteral("Prevention");
    m.controlStrategy = QStringLiteral("InherentlySafeDesign");
    m.recommendedAction = tr("Mitigate failure mode '%1' on %2 (Cause: %3).")
                              .arg(fm->failureMode, fm->itemComponent, fm->failureCause);
    m.status = QStringLiteral("Open");

    if (!m_ws->saveFmeaMitigation(fm->projectPath, m)) return;
    m_ws->addLink(m.id, fm->id, QStringLiteral("mitigates"));

    if (fm->riskStatus.compare(QLatin1String("Open"), Qt::CaseInsensitive) == 0) {
        FmeaItem updated = *fm;
        updated.riskStatus = QStringLiteral("Mitigating");
        m_ws->saveFmeaItem(updated.projectPath, updated);
    }

    refresh();
    m_currentItemId = m.id;
    emit requestOpenNewArtifactEditor(m.id);
}

void FmeaView::createTaskForMitigation(const QString& mitigationId) {
    const auto mit = m_ws->findFmeaMitigationById(mitigationId);
    if (!mit) return;
    const auto* node = m_ws->findProjectNode(mit->projectPath);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    WorkItem t;
    t.id = m_ws->repo().nextArtifactId(mit->projectPath, prefix, QStringLiteral("TASK"), QStringLiteral("tasks"));
    t.workItemType = QStringLiteral("Task");
    t.summary = tr("Implement %1: %2").arg(mit->id, mit->title);
    t.description = mit->recommendedAction;
    t.owner = mit->owner;
    t.dueDate = mit->targetDate;
    t.priority = QStringLiteral("P2-High");

    const auto linkedModes = m_ws->fmeaItemsForMitigation(mit->id);
    for (const auto& fm : linkedModes) {
        if (fm.effectiveActionPriority() == QLatin1String("High")) {
            t.priority = QStringLiteral("P1-Critical");
            break;
        }
    }

    if (!m_ws->saveWorkItem(mit->projectPath, t)) return;
    m_ws->addLink(t.id, mit->id, QStringLiteral("implements"));
    refresh();
    emit requestOpenNewArtifactEditor(t.id);
}

void FmeaView::createTestCaseForMitigation(const QString& mitigationId) {
    const auto mit = m_ws->findFmeaMitigationById(mitigationId);
    if (!mit) return;
    const auto* node = m_ws->findProjectNode(mit->projectPath);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    TestCase tc;
    tc.id = m_ws->repo().nextArtifactId(mit->projectPath, prefix, QStringLiteral("TC"), QStringLiteral("tests/cases"));
    tc.title = tr("Verify %1: %2").arg(mit->id, mit->title);
    tc.owner = mit->owner;
    tc.preconditions = mit->recommendedAction;
    const auto suites = m_ws->collectTestSuites(mit->projectPath, false);
    if (!suites.isEmpty()) {
        tc.suiteId = suites.first().id;
    }

    if (!m_ws->saveTestCase(mit->projectPath, tc)) return;
    m_ws->addLink(tc.id, mit->id, QStringLiteral("verifies"));
    refresh();
    emit requestOpenNewArtifactEditor(tc.id);
}

void FmeaView::deleteMitigation(const QString& mitigationId) {
    if (!m_ws || mitigationId.isEmpty()) return;
    const auto m = m_ws->findFmeaMitigationById(mitigationId);
    if (!m) return;
    if (QMessageBox::question(this, tr("Delete Mitigation Action"),
                              tr("Permanently delete %1 (%2)?").arg(m->id, m->title)) != QMessageBox::Yes) {
        return;
    }
    m_ws->deleteFmeaMitigation(m->projectPath, m->id);
    if (m_currentItemId == mitigationId) m_currentItemId.clear();
    refresh();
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
        ? tr("Permanently delete FMEA Suite %1 (%2)?").arg(analysisId, title)
        : tr("Permanently delete FMEA Suite %1 (%2)?\n\n"
             "%3 failure mode(s) currently assigned to this suite will be kept as unassigned.")
              .arg(analysisId, title)
              .arg(assigned.size());

    if (QMessageBox::question(this, tr("Delete FMEA Suite"), msg) != QMessageBox::Yes) {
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
