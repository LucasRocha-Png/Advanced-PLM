#include "ui/views/RequirementsView.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/RepositoryManager.h"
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
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cmath>

namespace plm {

namespace {

constexpr int kRoleReqId        = Qt::UserRole + 1;
constexpr int kRoleItemKind     = Qt::UserRole + 2;
constexpr int kRoleStatus       = Qt::UserRole + 3;
constexpr int kRoleThumbPath    = Qt::UserRole + 4;
constexpr int kRoleAttSummary   = Qt::UserRole + 5;
constexpr int kRoleHeadingLevel = Qt::UserRole + 6;
constexpr int kRoleNavSpecId    = Qt::UserRole + 10;
constexpr int kRoleNavReqId     = Qt::UserRole + 11;

qreal headingFontDeltaPt(int level) {
    return AppSettings::reqHeadingDeltaPt(level);
}

QFont makeHeadingFont(QFont base, int level) {
    if (AppSettings::reqBoldHeadings()) {
        base = AppSettings::makeBoldFont(base);
    }
    const qreal delta = headingFontDeltaPt(level);
    if (base.pointSizeF() > 0) {
        base.setPointSizeF(base.pointSizeF() + delta);
    } else if (base.pixelSize() > 0) {
        base.setPixelSize(base.pixelSize() + static_cast<int>(std::round(delta * 1.33)));
    }
    return base;
}

int headingBandDarkness(int level) {
    if (!AppSettings::reqMarkdownHeadings()) return 108;
    switch (level) {
    case 1:  return 111;
    case 2:  return 107;
    case 3:  return 104;
    default: return 102;
    }
}

int headingVerticalPadding(int level) {
    if (!AppSettings::reqMarkdownHeadings()) return 2;
    if (level == 1) return 5;
    if (level == 2) return 4;
    return 3;
}

bool isImageFile(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("png") || ext == QLatin1String("jpg") ||
           ext == QLatin1String("jpeg") || ext == QLatin1String("bmp") || ext == QLatin1String("webp");
}

QString renderPdfCoverThumbnail(const QString& pdfAbsPath, const QString& workspaceRoot) {
    const QFileInfo fi(pdfAbsPath);
    if (!fi.exists() || fi.suffix().toLower() != QLatin1String("pdf")) return {};

    const QString cacheDir = workspaceRoot + QStringLiteral("/.plm-cache/thumbs");
    QDir().mkpath(cacheDir);
    const QByteArray key = QCryptographicHash::hash(
        (pdfAbsPath + QString::number(fi.lastModified().toSecsSinceEpoch())).toUtf8(),
        QCryptographicHash::Sha1).toHex();
    const QString outBase = cacheDir + QLatin1Char('/') + QString::fromLatin1(key);
    const QString outPng = outBase + QStringLiteral(".png");
    if (QFileInfo::exists(outPng)) return outPng;

    QProcess proc;
    proc.start(QStringLiteral("pdftoppm"), {
        QStringLiteral("-png"), QStringLiteral("-singlefile"),
        QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"), QStringLiteral("1"),
        QStringLiteral("-scale-to"), QStringLiteral("220"),
        pdfAbsPath, outBase
    });
    if (proc.waitForFinished(3000) && QFileInfo::exists(outPng)) {
        return outPng;
    }
    return {};
}

// Custom IBM DOORS-style delegate for the Primary Content column:
// draws the left vertical Change Bar, Heading typography, wrapped requirement text,
// inline image thumbnail preview, and attachment badges without ever overflowing or clipping.
class DoorsMainColumnDelegate : public QStyledItemDelegate {
public:
    explicit DoorsMainColumnDelegate(QTreeWidget* tree)
        : QStyledItemDelegate(tree),
          m_tree(tree) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        painter->save();
        painter->setClipRect(opt.rect);

        // Draw selection / alternating background cleanly
        if (opt.state & QStyle::State_Selected) {
            painter->fillRect(opt.rect, opt.palette.highlight());
        } else {
            painter->fillRect(opt.rect, opt.backgroundBrush);
        }

        const QString kind = index.data(kRoleItemKind).toString();
        const QString status = index.data(kRoleStatus).toString();
        const bool showThumb = AppSettings::reqShowThumbnails();
        const int maxThumbH = AppSettings::reqThumbMaxHeight();
        const bool showAttLine = AppSettings::reqShowAttachmentLine();
        const bool colorStatus = AppSettings::reqColorizeStatus();
        const QString thumbPath = showThumb ? index.data(kRoleThumbPath).toString() : QString();
        const QString attSummary = showAttLine ? index.data(kRoleAttSummary).toString() : QString();

        // 1. Text content area (compact padding matching TasksView row density)
        const bool isHeading = (kind == QLatin1String("Heading"));
        const int headingLevel = isHeading ? std::max(1, index.data(kRoleHeadingLevel).toInt()) : 0;
        const int vPad = isHeading ? headingVerticalPadding(headingLevel) : 2;
        const QRect contentRect = opt.rect.adjusted(4, vPad, -6, -vPad);
        QFont f = m_tree ? m_tree->font() : opt.font;
        if (isHeading) {
            f = makeHeadingFont(f, headingLevel);
        }
        painter->setFont(f);

        QColor textColor = (opt.state & QStyle::State_Selected)
            ? opt.palette.highlightedText().color()
            : opt.palette.text().color();
        if (colorStatus && !(opt.state & QStyle::State_Selected) && kind != QLatin1String("Heading")) {
            if (status == QLatin1String("Rejected") || status == QLatin1String("Obsolete")) {
                textColor = QColor(180, 45, 45);
            }
        }
        painter->setPen(textColor);

        const QString text = index.data(Qt::DisplayRole).toString();
        const int wrapFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
        const QFontMetrics fm(f);
        const QRect textBounds = fm.boundingRect(QRect(0, 0, std::max(80, contentRect.width()), 10000), wrapFlags, text);
        const bool singleTextOnly = thumbPath.isEmpty() && attSummary.isEmpty() && textBounds.height() <= fm.height() + 2;
        if (singleTextOnly) {
            painter->drawText(contentRect, Qt::AlignLeft | Qt::AlignVCenter, text);
            painter->restore();
            return;
        }

        const QRect drawTextRect(contentRect.left(), contentRect.top(), contentRect.width(), textBounds.height() + 1);
        painter->drawText(drawTextRect, wrapFlags, text);

        int yCursor = drawTextRect.bottom() + 4;

        // 2. Inline image thumbnail preview (like DOORS <Picture>), clamped to column width
        if (!thumbPath.isEmpty()) {
            QPixmap pix(thumbPath);
            if (!pix.isNull()) {
                const int maxThumbW = std::max(80, std::min(240, contentRect.width()));
                QPixmap scaled = pix.scaled(maxThumbW, maxThumbH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                painter->drawPixmap(contentRect.left(), yCursor, scaled);
                yCursor += scaled.height() + 3;
            }
        }

        // 3. Attachment badge line (single-line elided so it never wraps over next row)
        if (!attSummary.isEmpty()) {
            QFont sf = opt.font;
            if (sf.pointSize() > 8) sf.setPointSize(sf.pointSize() - 1);
            sf.setItalic(true);
            painter->setFont(sf);
            const QFontMetrics sfm(sf);
            const QString elided = sfm.elidedText(attSummary, Qt::ElideRight, std::max(60, contentRect.width()));
            painter->drawText(QRect(contentRect.left(), yCursor, contentRect.width(), 16),
                              Qt::AlignLeft | Qt::AlignVCenter, elided);
        }

        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QString kind = index.data(kRoleItemKind).toString();
        const bool showThumb = AppSettings::reqShowThumbnails();
        const int maxThumbH = AppSettings::reqThumbMaxHeight();
        const bool showAttLine = AppSettings::reqShowAttachmentLine();
        const int minRowH = AppSettings::tableRowHeight();
        const QString thumbPath = showThumb ? index.data(kRoleThumbPath).toString() : QString();
        const QString attSummary = showAttLine ? index.data(kRoleAttSummary).toString() : QString();

        const bool isHeading = (kind == QLatin1String("Heading"));
        const int headingLevel = isHeading ? std::max(1, index.data(kRoleHeadingLevel).toInt()) : 0;
        const int vPad = isHeading ? headingVerticalPadding(headingLevel) : 2;
        QFont f = m_tree ? m_tree->font() : opt.font;
        if (isHeading) {
            f = makeHeadingFont(f, headingLevel);
        }

        int rawColWidth = (m_tree && m_tree->columnWidth(index.column()) > 40)
            ? m_tree->columnWidth(index.column())
            : (option.rect.width() > 40 ? option.rect.width() : 320);
        if (m_tree && m_tree->treePosition() == index.column()) {
            int depth = 1;
            for (QModelIndex p = index.parent(); p.isValid(); p = p.parent()) ++depth;
            rawColWidth = std::max(110, rawColWidth - depth * m_tree->indentation());
        }
        const int contentWidth = std::max(100, rawColWidth - 10);

        const QFontMetrics fm(f);
        const QRect bounds = fm.boundingRect(QRect(0, 0, contentWidth, 10000),
                                             Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                                             index.data(Qt::DisplayRole).toString());
        int h = bounds.height() + (vPad * 2);
        if (!thumbPath.isEmpty()) {
            QPixmap pix(thumbPath);
            if (!pix.isNull()) {
                const int maxThumbW = std::max(80, std::min(240, contentWidth));
                h += pix.scaled(maxThumbW, maxThumbH, Qt::KeepAspectRatio).height() + 7;
            }
        }
        if (!attSummary.isEmpty()) h += 20;
        return QSize(rawColWidth, std::max(h, minRowH));
    }

private:
    QTreeWidget* m_tree = nullptr;
};

} // namespace

RequirementsView::RequirementsView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    // Calm IBM DOORS Next-style top bar (minimal buttons; rich actions live in right-click menu!)
    auto* btnNew = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnNew);
    createMenu->addAction(tr("New Requirement..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Requirement")); });
    createMenu->addAction(tr("New Section Heading..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Heading")); });
    createMenu->addSeparator();
    createMenu->addAction(tr("New Specification Module..."), this, &RequirementsView::promptNewSpec);
    btnNew->setMenu(createMenu);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("requirements"),
        {
            {QStringLiteral("id"),             tr("ID"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("title"),          tr("Title"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("statement"),      tr("Statement"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("status"),         tr("Status"),          FilterFieldDef::Kind::Enum,
                {QStringLiteral("Draft"), QStringLiteral("InReview"), QStringLiteral("Approved"),
                 QStringLiteral("Implemented"), QStringLiteral("Verified"), QStringLiteral("Rejected"),
                 QStringLiteral("Obsolete")}},
            {QStringLiteral("priority"),       tr("Priority"),        FilterFieldDef::Kind::Enum,
                {QStringLiteral("Must"), QStringLiteral("Should"), QStringLiteral("Could"), QStringLiteral("Wont")}},
            {QStringLiteral("reqType"),        tr("Type"),            FilterFieldDef::Kind::Enum,
                {QStringLiteral("Functional"), QStringLiteral("NonFunctional"), QStringLiteral("Performance"),
                 QStringLiteral("Safety"), QStringLiteral("Interface"), QStringLiteral("Environmental"),
                 QStringLiteral("Constraint")}},
            {QStringLiteral("discipline"),     tr("Discipline"),      FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("subsystem"),      tr("Subsystem"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("safetyLevel"),    tr("Safety Level"),    FilterFieldDef::Kind::Enum,
                {QStringLiteral("ASIL-D"), QStringLiteral("ASIL-C"), QStringLiteral("ASIL-B"),
                 QStringLiteral("ASIL-A"), QStringLiteral("SIL-3"), QStringLiteral("SIL-2"),
                 QStringLiteral("QM"), QStringLiteral("N/A")}},
            {QStringLiteral("riskLevel"),      tr("Risk Level"),      FilterFieldDef::Kind::Enum,
                {QStringLiteral("High"), QStringLiteral("Medium"), QStringLiteral("Low")}},
            {QStringLiteral("owner"),          tr("Owner"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),        tr("Project"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("version"),        tr("Version"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("tags"),           tr("Tags"),            FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"),     tr("Has Suspect Links"), FilterFieldDef::Kind::Bool, {}},
            {QStringLiteral("hasAttachments"), tr("Has Attachments"), FilterFieldDef::Kind::Bool, {}}
        },
        {
            {tr("Safety Critical (ASIL / SIL)"), true, true,
                {{QStringLiteral("safetyLevel"), QStringLiteral("in"),
                  QStringLiteral("ASIL-D, ASIL-C, ASIL-B, ASIL-A, SIL-4, SIL-3, SIL-2, SIL-1")}}},
            {tr("Approved Requirements"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("Approved")}}},
            {tr("Draft & In Review"), true, true,
                {{QStringLiteral("status"), QStringLiteral("in"), QStringLiteral("Draft, InReview")}}},
            {tr("With Suspect Links"), true, true,
                {{QStringLiteral("hasSuspect"), QStringLiteral("is_true"), QString()}}}
        },
        this);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(tr("Search..."));

    m_filterFieldCombo = new QComboBox(this);

    m_includeSubsCheck = new QCheckBox(tr("Include Subprojects"), this);
    m_includeSubsCheck->setChecked(true);

    m_flatListCheck = new QCheckBox(tr("Flat List"), this);
    m_flatListCheck->setToolTip(tr("Flatten parent-child hierarchy for global column sorting"));
    m_flatListCheck->setChecked(AppSettings::reqFlatList());

    auto* btnCols = new QPushButton(tr("Columns ▾"), this);

    root->addWidget(buildStandardModuleToolbar(this, {
        btnNew,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        nullptr,
        m_filterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        btnCols
    }));
    root->addWidget(m_filterBar);

    auto* mainSplit = new QSplitter(Qt::Horizontal, this);

    // 1. SINGLE Unified Left Tree (Specification Modules -> Full Requirement Outline)
    m_navTree = new ConnectedTreeWidget(mainSplit);
    m_navTree->setObjectName(QStringLiteral("RequirementsNavTree"));
    m_navTree->setMinimumWidth(220);
    m_navTree->setIndentation(18);
    m_navTree->setIconSize(QSize(16, 16));
    m_navTree->setTextElideMode(Qt::ElideRight);
    m_navTree->setUniformRowHeights(true);
    m_navTree->setHeaderLabels({tr("Modules & Outline")});
    m_navTree->setContextMenuPolicy(Qt::CustomContextMenu);
    mainSplit->addWidget(m_navTree);

    // 2. Center Requirements Table (DOORS-style QTreeWidget with crisp connected branch lines & column sorting)
    auto* doorsTree = new ConnectedTreeWidget(mainSplit);
    m_doorsGrid = doorsTree;
    m_doorsGrid->setObjectName(QStringLiteral("RequirementsDoorsGrid"));
    m_doorsGrid->setColumnCount(12);
    m_doorsGrid->setHeaderLabels({
        tr("ID"),
        tr("Title / Statement"),
        tr("Status"),
        tr("Links"),
        tr("Attachments"),
        tr("Project"),
        tr("Version"),
        tr("Importance"),
        tr("Verification"),
        tr("Safety"),
        tr("Type"),
        tr("Tags")
    });
    doorsTree->setHierarchySettingsKey(QStringLiteral("req/hierarchy_column"));
    doorsTree->applySavedHierarchyColumn();
    m_doorsGrid->setWordWrap(false); // Custom delegate wraps col 1; metadata columns stay crisp single-line
    m_doorsGrid->setTextElideMode(Qt::ElideRight);
    m_doorsGrid->setIndentation(18);
    m_doorsGrid->setIconSize(QSize(16, 16));
    m_doorsGrid->setUniformRowHeights(false);
    m_doorsGrid->setSortingEnabled(true);
    m_doorsGrid->header()->setSortIndicatorShown(true);
    m_doorsGrid->header()->setSortIndicator(-1, Qt::AscendingOrder);
    m_doorsGrid->setItemDelegateForColumn(1, new DoorsMainColumnDelegate(m_doorsGrid));
    m_doorsGrid->setItemDelegateForColumn(2, new BeveledBadgeDelegate(BadgeMode::Status, m_doorsGrid));
    m_doorsGrid->setItemDelegateForColumn(7, new BeveledBadgeDelegate(BadgeMode::Priority, m_doorsGrid));
    m_doorsGrid->setItemDelegateForColumn(11, new TagPillDelegate(m_doorsGrid));
    configureInteractiveHeader(m_doorsGrid->header(), 56);
    m_doorsGrid->setContextMenuPolicy(Qt::CustomContextMenu);
    mainSplit->addWidget(m_doorsGrid);

    // Default clean columns: ID, Title/Statement, Status, Links, Attachments visible; extra columns toggleable!
    m_colHelper = new ConfigurableColumnsHelper(
        m_doorsGrid->header(), QStringLiteral("requirements_grid_v31"), {5, 6, 7, 8, 9}, this);
    syncFilterFieldCombo();
    connect(m_colHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        syncFilterFieldCombo();
        rebuildModuleGrid();
    });

    // Recompute wrapped row heights whenever column 1 width changes (resizing, splitter move, column toggles)
    auto* relayoutTimer = new QTimer(this);
    relayoutTimer->setSingleShot(true);
    relayoutTimer->setInterval(0);
    connect(relayoutTimer, &QTimer::timeout, this, [this]() {
        if (m_doorsGrid) {
            m_doorsGrid->doItemsLayout();
            m_doorsGrid->viewport()->update();
        }
    });
    connect(m_doorsGrid->header(), &QHeaderView::sectionResized, this, [relayoutTimer](int logicalIdx, int, int) {
        if (logicalIdx == 1) relayoutTimer->start();
    });
    connect(mainSplit, &QSplitter::splitterMoved, this, [relayoutTimer]() {
        relayoutTimer->start();
    });

    mainSplit->setStretchFactor(0, 1);
    mainSplit->setStretchFactor(1, 5);
    root->addWidget(mainSplit, 1);

    // Wiring
    connect(btnCols, &QPushButton::clicked, this, [this, btnCols]() { m_colHelper->showColumnsMenuUnder(btnCols); });
    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &RequirementsView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setReqFlatList(v);
        rebuildModuleGrid();
    });
    connect(m_filterEdit, &QLineEdit::textChanged, this, &RequirementsView::rebuildModuleGrid);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &RequirementsView::rebuildModuleGrid);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &RequirementsView::rebuildModuleGrid);

    connect(m_navTree, &QTreeWidget::customContextMenuRequested, this, &RequirementsView::showTreeContextMenu);
    connect(m_doorsGrid, &QTreeWidget::customContextMenuRequested, this, &RequirementsView::showGridContextMenu);

    connect(m_navTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString specId = item->data(0, kRoleNavSpecId).toString();
        const QString reqId = item->data(0, kRoleNavReqId).toString();
        if (m_selectedSpecId != specId) {
            m_selectedSpecId = specId;
            rebuildModuleGrid();
            if (reqId.isEmpty() && !specId.isEmpty()) {
                item->setExpanded(true);
            }
        }
        if (!reqId.isEmpty()) selectArtifact(reqId);
    });

    connect(m_doorsGrid, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        m_currentReqId = cur->data(0, kRoleReqId).toString();
        syncNavTreeSelection(m_currentReqId);
        emit artifactSelected(m_currentReqId);
    });

    connect(m_doorsGrid, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString id = item->data(0, kRoleReqId).toString();
        if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
    });
}

void RequirementsView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void RequirementsView::selectArtifact(const QString& id) {
    m_currentReqId = id;
    auto findItem = [&](const auto& self, QTreeWidgetItem* p) -> QTreeWidgetItem* {
        if (p->data(0, kRoleReqId).toString() == id) return p;
        for (int i = 0; i < p->childCount(); ++i) {
            if (auto* r = self(self, p->child(i))) return r;
        }
        return nullptr;
    };
    auto trySelect = [&]() -> bool {
        for (int i = 0; i < m_doorsGrid->topLevelItemCount(); ++i) {
            if (auto* found = findItem(findItem, m_doorsGrid->topLevelItem(i))) {
                for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
                    p->setExpanded(true);
                }
                m_doorsGrid->setCurrentItem(found);
                m_doorsGrid->scrollToItem(found, QAbstractItemView::PositionAtCenter);
                m_doorsGrid->setFocus();
                return true;
            }
        }
        return false;
    };
    if (!trySelect()) {
        // Clear active module/search filter if the target requirement was filtered out
        bool changed = false;
        if (!m_selectedSpecId.isEmpty()) {
            m_selectedSpecId.clear();
            changed = true;
        }
        if (m_filterEdit && !m_filterEdit->text().isEmpty()) {
            const QSignalBlocker b(m_filterEdit);
            m_filterEdit->clear();
            changed = true;
        }
        if (m_filterBar && m_filterBar->hasActiveFilters()) {
            const QSignalBlocker b(m_filterBar);
            m_filterBar->clearFilters();
            changed = true;
        }
        if (changed) {
            rebuildModuleGrid();
            trySelect();
        }
    }
    emit artifactSelected(id);
}

void RequirementsView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::reqFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_specs = m_ws->collectRequirementSpecs(m_projectPath, incSubs);
    m_reqs = m_ws->collectRequirements(m_projectPath, incSubs);

    // Populate single unified left tree: All Modules -> Spec Module -> Full Requirement Outline
    const bool showCounts = AppSettings::reqOutlineCounts();
    const bool boldHeadings = AppSettings::reqBoldHeadings();
    const bool colorStatus = AppSettings::reqColorizeStatus();
    const QString numberingMode = AppSettings::reqNumberingMode();

    // Preserve which module nodes were expanded before rebuilding
    const bool hadNavItems = m_navTree->topLevelItemCount() > 0;
    QSet<QString> expandedSpecIds;
    if (hadNavItems) {
        auto* prevRoot = m_navTree->topLevelItem(0);
        for (int i = 0; prevRoot && i < prevRoot->childCount(); ++i) {
            auto* child = prevRoot->child(i);
            if (child->isExpanded()) {
                expandedSpecIds.insert(child->data(0, kRoleNavSpecId).toString());
            }
        }
    }

    m_navTree->blockSignals(true);
    m_navTree->clear();
    auto* allRoot = new QTreeWidgetItem(m_navTree);
    allRoot->setText(0, showCounts ? tr("All Modules (%1)").arg(m_reqs.size()) : tr("All Modules"));
    allRoot->setIcon(0, IconProvider::reqModule());
    allRoot->setData(0, kRoleNavSpecId, QString());
    const QFont bf = AppSettings::makeBoldFont(m_navTree->font());
    const QBrush headBg(m_navTree->palette().alternateBase().color().darker(108));
    allRoot->setFont(0, bf);

    QSet<QString> placedReqIds;
    auto populateSpecOutline = [&](QTreeWidgetItem* specNode, const QString& specId, const QList<Requirement>& specReqs) {
        QMap<QString, Requirement> localMap;
        for (const auto& r : specReqs) localMap.insert(r.id, r);

        QMap<QString, QStringList> childrenOf;
        QStringList roots;
        for (const auto& r : specReqs) {
            if (!r.parentReqId.isEmpty() && localMap.contains(r.parentReqId) && r.parentReqId != r.id) {
                childrenOf[r.parentReqId].append(r.id);
            } else {
                roots.append(r.id);
            }
        }

        auto addRec = [&](const auto& self, const QStringList& ids, const QString& prefix, QTreeWidgetItem* parentItem) -> void {
            int headingIdx = 0;
            int itemIdx = 0;
            for (const QString& id : ids) {
                const Requirement& r = localMap.value(id);
                placedReqIds.insert(r.id);
                const bool isH = (r.itemKind == QLatin1String("Heading"));

                QString secNum;
                if (numberingMode == QLatin1String("all")) {
                    ++itemIdx;
                    secNum = prefix.isEmpty()
                        ? QString::number(itemIdx)
                        : QStringLiteral("%1.%2").arg(prefix).arg(itemIdx);
                } else if (numberingMode == QLatin1String("headings") && isH) {
                    ++headingIdx;
                    secNum = prefix.isEmpty()
                        ? QString::number(headingIdx)
                        : QStringLiteral("%1.%2").arg(prefix).arg(headingIdx);
                }

                const QString baseLabel = r.title.trimmed().isEmpty() ? r.statement.trimmed() : r.title.trimmed();
                const QString displayLabel = secNum.isEmpty()
                    ? baseLabel
                    : QStringLiteral("%1  %2").arg(secNum, baseLabel);

                auto* rNode = new QTreeWidgetItem(parentItem);
                rNode->setText(0, displayLabel);
                rNode->setIcon(0, isH ? IconProvider::reqHeading() : IconProvider::reqItem());
                rNode->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, r.id));
                if (isH) {
                    if (boldHeadings) rNode->setFont(0, bf);
                    rNode->setBackground(0, headBg);
                } else if (colorStatus && (r.status == QLatin1String("Rejected") || r.status == QLatin1String("Obsolete"))) {
                    rNode->setForeground(0, QColor(180, 35, 24));
                }
                rNode->setData(0, kRoleNavSpecId, specId);
                rNode->setData(0, kRoleNavReqId, r.id);
                if (childrenOf.contains(r.id)) {
                    const QString childPrefix = (numberingMode == QLatin1String("all") || isH) ? secNum : prefix;
                    self(self, childrenOf.value(r.id), childPrefix, rNode);
                    rNode->setExpanded(true);
                }
            }
        };
        addRec(addRec, roots, QString(), specNode);
    };

    QTreeWidgetItem* activeNavItem = allRoot;
    for (const auto& s : m_specs) {
        QList<Requirement> specReqs;
        for (const auto& r : m_reqs) {
            if (r.specId == s.id) specReqs.append(r);
        }
        auto* sNode = new QTreeWidgetItem(allRoot);
        const QString specLabel = s.title.trimmed().isEmpty() ? s.id : s.title.trimmed();
        sNode->setText(0, showCounts
            ? QStringLiteral("%1 (%2)").arg(specLabel).arg(specReqs.size())
            : specLabel);
        sNode->setIcon(0, IconProvider::reqModule());
        sNode->setToolTip(0, QStringLiteral("%1 — %2\n%3 (%4)")
            .arg(s.id, specLabel, requirementSpecDocTypeDisplayName(s.docType), m_ws->projectDisplayLabel(s.projectPath)));
        sNode->setData(0, kRoleNavSpecId, s.id);
        sNode->setFont(0, bf);

        populateSpecOutline(sNode, s.id, specReqs);

        const bool shouldExpand = (s.id == m_selectedSpecId)
            || (hadNavItems && expandedSpecIds.contains(s.id))
            || (!hadNavItems && m_specs.size() <= 2);
        sNode->setExpanded(shouldExpand);
        if (s.id == m_selectedSpecId) {
            activeNavItem = sNode;
        }
    }

    // Any requirements not matched to a loaded spec module
    QList<Requirement> unassignedReqs;
    for (const auto& r : m_reqs) {
        if (!placedReqIds.contains(r.id)) unassignedReqs.append(r);
    }
    if (!unassignedReqs.isEmpty()) {
        auto* uNode = new QTreeWidgetItem(allRoot);
        uNode->setText(0, showCounts
            ? tr("Unassigned Requirements (%1)").arg(unassignedReqs.size())
            : tr("Unassigned Requirements"));
        uNode->setIcon(0, IconProvider::reqModule());
        uNode->setData(0, kRoleNavSpecId, QString());
        uNode->setFont(0, bf);
        populateSpecOutline(uNode, QString(), unassignedReqs);
        uNode->setExpanded(hadNavItems && expandedSpecIds.contains(QString()));
    }

    allRoot->setExpanded(true);
    m_navTree->setCurrentItem(activeNavItem);
    m_navTree->blockSignals(false);

    if (m_filterBar) {
        QMap<QString, QStringList> suggestions;
        for (const auto& r : m_reqs) {
            suggestions[QStringLiteral("id")].append(r.id);
            suggestions[QStringLiteral("title")].append(r.title);
            suggestions[QStringLiteral("statement")].append(r.statement);
            suggestions[QStringLiteral("discipline")].append(r.discipline);
            suggestions[QStringLiteral("subsystem")].append(r.subsystem);
            suggestions[QStringLiteral("owner")].append(r.owner);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(r.projectPath));
            suggestions[QStringLiteral("version")].append(r.version);
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_filterBar->setAllFieldSuggestions(suggestions);
    }

    rebuildModuleGrid();
    if (!m_currentReqId.isEmpty()) {
        syncNavTreeSelection(m_currentReqId);
    }
}

void RequirementsView::syncNavTreeSelection(const QString& reqId) {
    if (!m_navTree || reqId.isEmpty()) return;
    auto findNode = [&](const auto& self, QTreeWidgetItem* item) -> QTreeWidgetItem* {
        if (!item) return nullptr;
        if (item->data(0, kRoleNavReqId).toString() == reqId) return item;
        for (int i = 0; i < item->childCount(); ++i) {
            if (auto* found = self(self, item->child(i))) return found;
        }
        return nullptr;
    };
    for (int i = 0; i < m_navTree->topLevelItemCount(); ++i) {
        if (auto* found = findNode(findNode, m_navTree->topLevelItem(i))) {
            const QSignalBlocker b(m_navTree);
            for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
                p->setExpanded(true);
            }
            m_navTree->setCurrentItem(found);
            m_navTree->scrollToItem(found, QAbstractItemView::EnsureVisible);
            return;
        }
    }
}

void RequirementsView::syncFilterFieldCombo() {
    if (!m_filterFieldCombo || !m_doorsGrid) return;
    QHeaderView* header = m_doorsGrid->header();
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

void RequirementsView::rebuildModuleGrid() {
    const bool wasSorting = m_doorsGrid->isSortingEnabled();
    m_doorsGrid->setSortingEnabled(false);
    m_doorsGrid->clear();
    if (!m_ws || !m_ws->isOpen()) {
        m_doorsGrid->setSortingEnabled(wasSorting);
        return;
    }

    const QString q = m_filterEdit->text().trimmed().toLower();
    const int colIdx = m_filterFieldCombo ? m_filterFieldCombo->currentData().toInt() : -1;
    const QString displayMode = AppSettings::reqDisplayMode();
    const QString numberingMode = AppSettings::reqNumberingMode();
    const bool flatList = AppSettings::reqFlatList();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    auto badgesForReq = [&](const Requirement& r) -> QList<TagBadge> {
        const auto autoTags = AutoTagEngine::evaluateRequirement(
            r, tagCfg, linkSummary.linkedIds.contains(r.id), linkSummary.suspectIds.contains(r.id));
        return AutoTagEngine::mergeTags(r.tags, autoTags);
    };

    m_doorsGrid->setRootIsDecorated(!flatList);

    auto reqColumnText = [&](const Requirement& r, int col) -> QString {
        const bool isHeading = (r.itemKind == QLatin1String("Heading"));
        switch (col) {
        case 0: return r.id;
        case 1: {
            if (isHeading) return r.title;
            if (displayMode == QLatin1String("title")) return r.title;
            if (displayMode == QLatin1String("title_statement")) {
                return r.statement.trimmed().isEmpty()
                    ? r.title
                    : QStringLiteral("%1 — %2").arg(r.title, r.statement.trimmed());
            }
            return r.statement.trimmed().isEmpty() ? r.title : r.statement.trimmed();
        }
        case 2: return isHeading ? QStringLiteral("—") : r.status;
        case 3: {
            const auto inLinks = m_ws->index().incomingLinks(r.id);
            const auto outLinks = m_ws->index().outgoingLinks(r.id);
            QString linkBadge;
            if (!inLinks.isEmpty()) linkBadge += QStringLiteral("←%1").arg(inLinks.size());
            if (!outLinks.isEmpty()) {
                if (!linkBadge.isEmpty()) linkBadge += QStringLiteral("  ");
                linkBadge += QStringLiteral("→%1").arg(outLinks.size());
            }
            return linkBadge;
        }
        case 4: return r.attachments.isEmpty() ? QString() : QString::number(r.attachments.size());
        case 5: return m_ws->projectDisplayLabel(r.projectPath);
        case 6: return r.version;
        case 7: return isHeading ? QStringLiteral("—") : requirementPriorityDisplayName(r.priority);
        case 8: return isHeading ? QStringLiteral("—") : r.verificationMethods.join(QStringLiteral(", "));
        case 9: return isHeading ? QStringLiteral("—") : r.safetyLevel;
        case 10: return r.itemKind == QLatin1String("Heading")
            ? tr("Heading")
            : (r.reqType.trimmed().isEmpty() ? tr("Requirement") : r.reqType);
        case 11: return AutoTagEngine::toPlainText(badgesForReq(r));
        default: return {};
        }
    };

    QSet<QString> suspectIds;
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    if (useCustomFilter) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    QList<Requirement> specReqs;
    QMap<QString, Requirement> specReqMap;
    for (const auto& r : m_reqs) {
        if (!m_selectedSpecId.isEmpty() && r.specId != m_selectedSpecId) continue;
        specReqs.append(r);
        specReqMap.insert(r.id, r);
    }

    QSet<QString> includedIds;
    for (const auto& r : specReqs) {
        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = reqColumnText(r, colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_doorsGrid->columnCount(); ++c) {
                    if (m_doorsGrid->isColumnHidden(c)) continue;
                    if (reqColumnText(r, c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (useCustomFilter) {
            const bool isHeading = (r.itemKind == QLatin1String("Heading"));
            const bool ok = m_filterBar->matches([&](const QString& key) -> QString {
                if (key == QLatin1String("id"))             return r.id;
                if (key == QLatin1String("title"))          return r.title;
                if (key == QLatin1String("statement"))      return r.statement;
                if (key == QLatin1String("status"))         return isHeading ? QString() : r.status;
                if (key == QLatin1String("priority"))       return isHeading ? QString() : r.priority;
                if (key == QLatin1String("reqType"))        return isHeading ? QString() : r.reqType;
                if (key == QLatin1String("discipline"))     return r.discipline;
                if (key == QLatin1String("subsystem"))      return r.subsystem;
                if (key == QLatin1String("safetyLevel"))    return isHeading ? QString() : r.safetyLevel;
                if (key == QLatin1String("riskLevel"))      return isHeading ? QString() : r.riskLevel;
                if (key == QLatin1String("owner"))          return r.owner;
                if (key == QLatin1String("project"))        return m_ws->projectDisplayLabel(r.projectPath);
                if (key == QLatin1String("version"))        return r.version;
                if (key == QLatin1String("tags"))           return AutoTagEngine::toFilterText(badgesForReq(r));
                if (key == QLatin1String("hasSuspect"))     return suspectIds.contains(r.id) ? QStringLiteral("true") : QStringLiteral("false");
                if (key == QLatin1String("hasAttachments")) return !r.attachments.isEmpty() ? QStringLiteral("true") : QStringLiteral("false");
                return {};
            });
            if (!ok) continue;
        }
        includedIds.insert(r.id);
    }

    // Preserve ancestor nodes / headings when any descendant matches in tree mode
    if (!flatList && (!q.isEmpty() || useCustomFilter)) {
        const QList<QString> matchedSnapshot = includedIds.values();
        for (const QString& id : matchedSnapshot) {
            QString cur = specReqMap.value(id).parentReqId;
            QSet<QString> guard;
            while (!cur.isEmpty() && specReqMap.contains(cur) && !guard.contains(cur)) {
                guard.insert(cur);
                includedIds.insert(cur);
                cur = specReqMap.value(cur).parentReqId;
            }
        }
    }

    QList<Requirement> filtered;
    for (const auto& r : specReqs) {
        if (includedIds.contains(r.id)) {
            filtered.append(r);
        }
    }

    QMap<QString, Requirement> reqMap;
    for (const auto& r : filtered) reqMap.insert(r.id, r);

    QMap<QString, QStringList> childrenOf;
    QStringList roots;
    for (const auto& r : filtered) {
        if (!flatList && !r.parentReqId.isEmpty() && reqMap.contains(r.parentReqId) && r.parentReqId != r.id) {
            childrenOf[r.parentReqId].append(r.id);
        } else {
            roots.append(r.id);
        }
    }

    auto computeHeadingLevel = [&](const Requirement& r) -> int {
        int level = 1;
        QString cur = r.parentReqId;
        QSet<QString> guard{r.id};
        while (!cur.isEmpty() && specReqMap.contains(cur) && !guard.contains(cur)) {
            guard.insert(cur);
            const Requirement& anc = specReqMap.value(cur);
            if (anc.itemKind == QLatin1String("Heading")) {
                ++level;
            }
            cur = anc.parentReqId;
        }
        return level;
    };

    auto populate = [&](const auto& self, const QStringList& ids, const QString& prefix, QTreeWidgetItem* parentItem) -> void {
        int headingIdx = 0;
        int itemIdx = 0;
        for (int i = 0; i < ids.size(); ++i) {
            const Requirement& r = reqMap.value(ids[i]);
            const bool isHeading = (r.itemKind == QLatin1String("Heading"));
            const int headingLevel = isHeading ? computeHeadingLevel(r) : 0;
            QString secNum;
            if (numberingMode == QLatin1String("all")) {
                ++itemIdx;
                secNum = prefix.isEmpty()
                    ? QString::number(itemIdx)
                    : QStringLiteral("%1.%2").arg(prefix).arg(itemIdx);
            } else if (numberingMode == QLatin1String("headings") && isHeading) {
                ++headingIdx;
                secNum = prefix.isEmpty()
                    ? QString::number(headingIdx)
                    : QStringLiteral("%1.%2").arg(prefix).arg(headingIdx);
            }

            auto* row = parentItem ? new SortableTreeWidgetItem(parentItem) : new SortableTreeWidgetItem(m_doorsGrid);
            row->setData(0, kRoleReqId, r.id);
            row->setText(0, r.id);
            row->setIcon(0, isHeading ? IconProvider::reqHeading() : IconProvider::reqItem());

            QString reqBody;
            if (displayMode == QLatin1String("title")) {
                reqBody = r.title;
            } else if (displayMode == QLatin1String("title_statement")) {
                reqBody = r.statement.trimmed().isEmpty()
                    ? r.title
                    : QStringLiteral("%1 — %2").arg(r.title, r.statement.trimmed());
            } else {
                reqBody = r.statement.trimmed().isEmpty() ? r.title : r.statement.trimmed();
            }
            QString primaryText = isHeading ? r.title : reqBody;
            if (!secNum.isEmpty()) {
                primaryText = QStringLiteral("%1  %2").arg(secNum, primaryText);
            }
            row->setText(1, primaryText);
            if (isHeading) {
                row->setData(1, kRoleHeadingLevel, headingLevel);
                QFont metaFont = AppSettings::reqBoldHeadings()
                    ? AppSettings::makeBoldFont(m_doorsGrid->font())
                    : m_doorsGrid->font();
                const QBrush headBg(m_doorsGrid->palette().alternateBase().color().darker(headingBandDarkness(headingLevel)));
                for (int c = 0; c < m_doorsGrid->columnCount(); ++c) {
                    row->setFont(c, c == 1 ? makeHeadingFont(m_doorsGrid->font(), headingLevel) : metaFont);
                    row->setBackground(c, headBg);
                }
            }

            // Status cell rendered by BeveledBadgeDelegate (Heading rows use "—" so delegate falls back cleanly)
            row->setText(2, isHeading ? QStringLiteral("—") : r.status);

            // Links column with Silk icon
            const auto inLinks = m_ws->index().incomingLinks(r.id);
            const auto outLinks = m_ws->index().outgoingLinks(r.id);
            bool suspect = false;
            for (const auto& l : inLinks) if (l.suspect) suspect = true;
            for (const auto& l : outLinks) if (l.suspect) suspect = true;
            QString linkBadge;
            if (!inLinks.isEmpty()) linkBadge += QStringLiteral("←%1").arg(inLinks.size());
            if (!outLinks.isEmpty()) {
                if (!linkBadge.isEmpty()) linkBadge += QStringLiteral("  ");
                linkBadge += QStringLiteral("→%1").arg(outLinks.size());
            }
            row->setText(3, linkBadge);
            row->setData(3, kSortKeyRole, inLinks.size() + outLinks.size());
            if (suspect) {
                row->setIcon(3, IconProvider::suspectLink());
                row->setBackground(3, QColor(255, 224, 130));
                row->setForeground(3, Qt::black);
            } else if (!inLinks.isEmpty() || !outLinks.isEmpty()) {
                row->setIcon(3, IconProvider::link());
            }

            // Attachments column + inline image OR PDF cover thumbnail in Primary Content
            QString firstImgAbs;
            QStringList otherAtts;
            for (const auto& a : r.attachments) {
                const QString abs = m_ws->repo().resolveAttachmentAbsPath(r.projectPath, a);
                if (firstImgAbs.isEmpty() && isImageFile(abs) && QFileInfo::exists(abs)) {
                    firstImgAbs = abs;
                } else if (firstImgAbs.isEmpty() && QFileInfo(abs).suffix().toLower() == QLatin1String("pdf") && QFileInfo::exists(abs)) {
                    const QString pdfThumb = renderPdfCoverThumbnail(abs, m_ws->workspaceRoot());
                    if (!pdfThumb.isEmpty()) firstImgAbs = pdfThumb;
                    otherAtts.append(a.name);
                } else {
                    otherAtts.append(a.name);
                }
            }
            row->setData(1, kRoleItemKind, r.itemKind);
            row->setData(1, kRoleStatus, r.status);
            if (!firstImgAbs.isEmpty()) row->setData(1, kRoleThumbPath, firstImgAbs);
            if (!otherAtts.isEmpty()) {
                row->setData(1, kRoleAttSummary, tr("Attachments: %1").arg(otherAtts.join(QStringLiteral(", "))));
            }
            if (!r.attachments.isEmpty()) {
                row->setIcon(4, IconProvider::attachment());
                row->setText(4, QString::number(r.attachments.size()));
            }
            row->setData(4, kSortKeyRole, r.attachments.size());

            // Extra configurable columns
            row->setText(5, m_ws->projectDisplayLabel(r.projectPath));
            row->setText(6, r.version);
            row->setText(7, isHeading ? QStringLiteral("—") : requirementPriorityDisplayName(r.priority));
            row->setText(8, isHeading ? QStringLiteral("—") : r.verificationMethods.join(QStringLiteral(", ")));
            row->setText(9, isHeading ? QStringLiteral("—") : r.safetyLevel);
            row->setText(10, isHeading
                ? tr("Heading")
                : (r.reqType.trimmed().isEmpty() ? tr("Requirement") : r.reqType));
            row->setIcon(10, isHeading ? IconProvider::reqHeading() : IconProvider::reqItem());
            TagPillDelegate::setBadges(row, 11, badgesForReq(r));

            // Rich Hover tooltip on the row
            const QString hoverHtml = ArtifactHoverHelper::buildRichHoverHtml(m_ws, r.id);
            for (int c = 0; c < 5; ++c) row->setToolTip(c, hoverHtml);

            if (childrenOf.contains(r.id)) {
                const QString childPrefix = (numberingMode == QLatin1String("all") || isHeading) ? secNum : prefix;
                self(self, childrenOf.value(r.id), childPrefix, row);
            }
        }
    };

    populate(populate, roots, QString(), nullptr);
    m_doorsGrid->expandAll();
    if (m_colHelper && m_colHelper->hasSavedWidths()) {
        m_colHelper->applySavedWidths();
    } else {
        auto doFit = [&]() {
            int usedW = 0;
            auto fitCol = [&](int col, int minW, int maxW) {
                if (m_doorsGrid->isColumnHidden(col)) return;
                m_doorsGrid->resizeColumnToContents(col);
                const int w = std::clamp(m_doorsGrid->columnWidth(col) + 14, minW, maxW);
                m_doorsGrid->setColumnWidth(col, w);
                usedW += w;
            };
            fitCol(0, 120, 230); // ID (accounts for multi-level indentation + icon)
            fitCol(2, 78, 120);  // Status
            fitCol(3, 82, 120);  // Links (icon + ←N →N without bleeding into Attachments)
            fitCol(4, 78, 100);  // Attachments
            fitCol(5, 100, 150); // Project
            fitCol(6, 58, 80);   // Version
            fitCol(7, 90, 130);  // Importance
            fitCol(8, 90, 140);  // Verification
            fitCol(9, 64, 96);   // Safety
            fitCol(10, 84, 130); // Type
            fitCol(11, 100, 220); // Tags
            const int vpW = m_doorsGrid->viewport() ? m_doorsGrid->viewport()->width() : 0;
            m_doorsGrid->setColumnWidth(1, vpW > 0 ? std::max(260, vpW - usedW - 8) : 380);
        };
        if (m_colHelper) m_colHelper->runWithoutSaving(doFit);
        else doFit();
    }
    m_doorsGrid->setSortingEnabled(wasSorting);
    m_doorsGrid->doItemsLayout();
    m_doorsGrid->viewport()->update();
}

void RequirementsView::showTreeContextMenu(const QPoint& pos) {
    auto* item = m_navTree->itemAt(pos);
    const QString specId = item ? item->data(0, kRoleNavSpecId).toString() : QString();
    const QString reqId  = item ? item->data(0, kRoleNavReqId).toString() : QString();

    QMenu menu(this);
    if (!reqId.isEmpty()) {
        menu.addAction(IconProvider::editPage(), tr("Open Full Editor"), this, [this, reqId]() {
            emit requestOpenArtifactEditor(reqId);
        });
        menu.addAction(IconProvider::reqItem(), tr("Insert Child Requirement..."), this, [this, reqId]() {
            promptNewRequirement(reqId, QStringLiteral("Requirement"));
        });
        menu.addAction(IconProvider::reqHeading(), tr("Insert Child Section Heading..."), this, [this, reqId]() {
            promptNewRequirement(reqId, QStringLiteral("Heading"));
        });
        menu.addSeparator();
        menu.addAction(IconProvider::del(), tr("Delete"), this, [this, reqId]() {
            deleteRequirementById(reqId);
        });
        menu.addSeparator();
    } else if (!specId.isEmpty()) {
        menu.addAction(IconProvider::reqItem(), tr("New Requirement..."), this, [this, specId]() {
            m_selectedSpecId = specId;
            promptNewRequirement(QString(), QStringLiteral("Requirement"));
        });
        menu.addAction(IconProvider::reqHeading(), tr("New Section Heading..."), this, [this, specId]() {
            m_selectedSpecId = specId;
            promptNewRequirement(QString(), QStringLiteral("Heading"));
        });
        menu.addSeparator();
        menu.addAction(IconProvider::editPage(), tr("Rename Specification Module..."), this, [this, specId]() {
            promptRenameSpec(specId);
        });
        menu.addAction(IconProvider::del(), tr("Delete Specification Module..."), this, [this, specId]() {
            deleteSpecById(specId);
        });
        menu.addSeparator();
    }

    menu.addAction(IconProvider::reqModule(), tr("New Specification Module..."), this, &RequirementsView::promptNewSpec);
    if (reqId.isEmpty() && specId.isEmpty()) {
        menu.addAction(IconProvider::reqItem(), tr("New Requirement..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Requirement")); });
        menu.addAction(IconProvider::reqHeading(), tr("New Section Heading..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Heading")); });
    }
    menu.addSeparator();
    menu.addAction(tr("Expand All"), this, [this]() { m_navTree->expandAll(); });
    menu.addAction(tr("Collapse Modules"), this, [this]() {
        if (auto* rootItem = m_navTree->topLevelItem(0)) {
            rootItem->setExpanded(true);
            for (int i = 0; i < rootItem->childCount(); ++i) {
                rootItem->child(i)->setExpanded(false);
            }
        }
    });
    menu.addSeparator();
    menu.addAction(tr("Export Specification (.md / .html)..."), this, &RequirementsView::exportSpecification);
    menu.exec(m_navTree->viewport()->mapToGlobal(pos));
}

void RequirementsView::showGridContextMenu(const QPoint& pos) {
    auto* item = m_doorsGrid->itemAt(pos);
    const QString reqId = item ? item->data(0, kRoleReqId).toString() : QString();

    QMenu menu(this);
    if (!reqId.isEmpty()) {
        menu.addAction(tr("Open Full Editor"), this, [this, reqId]() { emit requestOpenArtifactEditor(reqId); });
        menu.addSeparator();
        menu.addAction(tr("Insert Child Requirement..."), this, [this, reqId]() { promptNewRequirement(reqId, QStringLiteral("Requirement")); });
        menu.addAction(tr("Insert Child Section Heading..."), this, [this, reqId]() { promptNewRequirement(reqId, QStringLiteral("Heading")); });
        menu.addSeparator();
        menu.addAction(tr("Attach Image / File (Copy into Project)..."), this, [this, reqId]() { attachFileToRequirement(reqId, true); });
        menu.addAction(tr("Reference Existing Repo File..."), this, [this, reqId]() { attachFileToRequirement(reqId, false); });
        menu.addSeparator();
        menu.addAction(tr("Delete"), this, [this, reqId]() { deleteRequirementById(reqId); });
    } else {
        menu.addAction(tr("New Requirement..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Requirement")); });
        menu.addAction(tr("New Section Heading..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Heading")); });
    }
    menu.addSeparator();
    menu.addAction(tr("Configure Columns..."), this, [this, pos]() {
        m_colHelper->showColumnsMenu(m_doorsGrid->viewport()->mapToGlobal(pos));
    });
    menu.addAction(tr("Export Specification (.md / .html)..."), this, &RequirementsView::exportSpecification);
    menu.exec(m_doorsGrid->viewport()->mapToGlobal(pos));
}

void RequirementsView::attachFileToRequirement(const QString& reqId, bool managedCopy) {
    if (!m_ws || reqId.isEmpty()) return;
    const QString file = QFileDialog::getOpenFileName(
        this,
        managedCopy ? tr("Select Image or File to Attach") : tr("Select File to Reference"),
        m_ws->workspaceRoot());
    if (file.isEmpty()) return;
    m_ws->attachFileToArtifact(reqId, file, managedCopy);
    refresh();
}

void RequirementsView::promptNewSpec() {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Specification Module"));
    auto* form = new QFormLayout(&dlg);
    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(tr("e.g., System Requirements Specification"));
    auto* typeCombo = new QComboBox(&dlg);
    for (const QString& code : requirementSpecDocTypes()) {
        typeCombo->addItem(requirementSpecDocTypeDisplayName(code), code);
    }
    typeCombo->setCurrentIndex(1);

    form->addRow(tr("Project *:"), projCombo);
    form->addRow(tr("Module Title *:"), titleEdit);
    form->addRow(tr("Category *:"), typeCombo);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEdit->text().trimmed().isEmpty()) return;
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetProj = projCombo->currentData().toString();
    const auto* node = m_ws->findProjectNode(targetProj);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
    RequirementSpec s;
    s.id = m_ws->repo().nextArtifactId(targetProj, prefix, QStringLiteral("RSPEC"), QStringLiteral("requirements/specs"));
    s.title = titleEdit->text().trimmed();
    s.docType = typeCombo->currentData().toString();
    m_ws->saveRequirementSpec(targetProj, s);
    m_selectedSpecId = s.id;
    refresh();
}

void RequirementsView::promptNewRequirement(const QString& parentReqId, const QString& itemKind) {
    if (!m_ws || !m_ws->isOpen()) return;
    const bool isHeading = (itemKind == QLatin1String("Heading"));

    QDialog dlg(this);
    dlg.setWindowTitle(isHeading ? tr("New Section Heading") : tr("New Requirement"));
    dlg.resize(540, isHeading ? 240 : 410);
    auto* form = new QFormLayout(&dlg);

    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* specCombo = new QComboBox(&dlg);
    specCombo->addItem(tr("(Unassigned Module)"), QString());
    for (const auto& s : m_specs) specCombo->addItem(QStringLiteral("%1 — %2").arg(s.id, s.title), s.id);
    const int sIdx = specCombo->findData(m_selectedSpecId);
    if (sIdx >= 0) specCombo->setCurrentIndex(sIdx);

    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(isHeading ? tr("e.g., 2. High-Voltage Battery Protection") : tr("Short requirement title"));

    QComboBox* catCombo = nullptr;
    QLabel* catHint = nullptr;
    QComboBox* safetyCombo = nullptr;
    QLineEdit* sourceRefEdit = nullptr;
    QLineEdit* primaryDynEdit = nullptr;
    QString primaryDynKey;
    QTextEdit* stmtEdit = nullptr;
    QTextEdit* overviewEdit = nullptr;

    form->addRow(tr("Project *:"), projCombo);
    form->addRow(tr("Module:"), specCombo);
    form->addRow(isHeading ? tr("Heading Title *:") : tr("Title *:"), titleEdit);

    if (isHeading) {
        overviewEdit = new QTextEdit(&dlg);
        overviewEdit->setMaximumHeight(75);
        overviewEdit->setPlaceholderText(tr("Optional introductory scope or summary for this specification section..."));
        form->addRow(tr("Section Overview:"), overviewEdit);
    } else {
        catCombo = new QComboBox(&dlg);
        catCombo->addItems(requirementTypes());
        catHint = new QLabel(&dlg);
        catHint->setWordWrap(true);
        catHint->setForegroundRole(QPalette::PlaceholderText);

        safetyCombo = new QComboBox(&dlg);
        for (const QString& code : safetyIntegrityLevels()) {
            safetyCombo->addItem(safetyLevelDisplayName(code), code);
        }
        sourceRefEdit = new QLineEdit(&dlg);
        sourceRefEdit->setPlaceholderText(tr("e.g., FSAE Rules 2026 §EV.7.1 / ISO 26262-6"));

        primaryDynEdit = new QLineEdit(&dlg);

        stmtEdit = new QTextEdit(&dlg);
        stmtEdit->setMaximumHeight(85);
        stmtEdit->setPlaceholderText(tr("The system SHALL ..."));

        form->addRow(tr("Category *:"), catCombo);
        form->addRow(QString(), catHint);
        form->addRow(tr("Safety Criticality:"), safetyCombo);
        form->addRow(tr("Standard / Rule Reference:"), sourceRefEdit);
        form->addRow(tr("Key Attribute:"), primaryDynEdit);
        form->addRow(tr("Statement *:"), stmtEdit);

        auto adaptCategory = [&]() {
            const QString cat = catCombo->currentText();
            catHint->setText(requirementCategoryGuidance(cat));
            form->setRowVisible(safetyCombo, cat == QLatin1String("Safety"));
            form->setRowVisible(sourceRefEdit, cat == QLatin1String("Regulatory") || cat == QLatin1String("Safety"));
            const auto defs = requirementCategoryFields(cat);
            if (!defs.isEmpty()) {
                primaryDynKey = defs.first().key;
                if (auto* lbl = qobject_cast<QLabel*>(form->labelForField(primaryDynEdit))) {
                    lbl->setText(defs.first().label);
                }
                primaryDynEdit->setPlaceholderText(
                    defs.first().placeholder.isEmpty() && !defs.first().options.isEmpty()
                        ? defs.first().options.join(QStringLiteral(" / "))
                        : defs.first().placeholder);
                form->setRowVisible(primaryDynEdit, true);
            } else {
                primaryDynKey.clear();
                form->setRowVisible(primaryDynEdit, false);
            }
        };
        connect(catCombo, &QComboBox::currentIndexChanged, &dlg, adaptCategory);
        adaptCategory();
    }

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (titleEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Title is required."));
            return;
        }
        if (stmtEdit && stmtEdit->toPlainText().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Statement is required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetProj = projCombo->currentData().toString();
    const auto* node = m_ws->findProjectNode(targetProj);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    Requirement r;
    r.id = m_ws->repo().nextArtifactId(targetProj, prefix, isHeading ? QStringLiteral("SEC") : QStringLiteral("REQ"), QStringLiteral("requirements/items"));
    r.specId = specCombo->currentData().toString();
    r.parentReqId = parentReqId;
    r.itemKind = itemKind;
    r.title = titleEdit->text().trimmed();
    if (isHeading) {
        r.rationale = overviewEdit ? overviewEdit->toPlainText().trimmed() : QString();
    } else {
        r.reqType = catCombo->currentText();
        r.safetyLevel = safetyCombo->currentData().toString();
        r.sourceReference = sourceRefEdit->text().trimmed();
        r.statement = stmtEdit->toPlainText().trimmed();
        if (!primaryDynKey.isEmpty() && !primaryDynEdit->text().trimmed().isEmpty()) {
            r.typeFields.insert(primaryDynKey, primaryDynEdit->text().trimmed());
        }
    }
    m_ws->saveRequirement(targetProj, r);
    refresh();
    selectArtifact(r.id);
    emit requestOpenNewArtifactEditor(r.id);
}

void RequirementsView::exportSpecification() {
    if (!m_ws || !m_ws->isOpen()) return;
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Specification"),
        m_ws->workspaceRoot() + QStringLiteral("/requirements-spec.md"),
        tr("Markdown (*.md);;HTML (*.html)"));
    if (path.isEmpty()) return;

    QString out;
    const bool isHtml = path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive);
    if (isHtml) out += QStringLiteral("<html><body><h1>Requirements Specification</h1>");
    else out += QStringLiteral("# Requirements Specification\n\n");

    for (const auto& r : m_reqs) {
        if (!m_selectedSpecId.isEmpty() && r.specId != m_selectedSpecId) continue;
        if (isHtml) {
            out += QStringLiteral("<h3>[%1] %2</h3><p>%3</p><hr/>")
                       .arg(r.id.toHtmlEscaped(), r.title.toHtmlEscaped(), r.statement.toHtmlEscaped());
        } else {
            out += QStringLiteral("## [%1] %2\n\n%3\n\n").arg(r.id, r.title, r.statement);
        }
    }
    if (isHtml) out += QStringLiteral("</body></html>");
    if (RepositoryManager::writeTextFileAtomic(path, out)) {
        QMessageBox::information(this, tr("Export Complete"), tr("Exported to:\n%1").arg(path));
    }
}

void RequirementsView::promptRenameSpec(const QString& specId) {
    if (!m_ws || specId.isEmpty()) return;
    for (auto s : m_specs) {
        if (s.id != specId) continue;
        bool ok = false;
        const QString title = QInputDialog::getText(
            this, tr("Rename Specification Module"), tr("Module title:"),
            QLineEdit::Normal, s.title, &ok);
        if (!ok || title.trimmed().isEmpty()) return;
        s.title = title.trimmed();
        m_ws->saveRequirementSpec(s.projectPath, s);
        refresh();
        return;
    }
}

void RequirementsView::deleteSpecById(const QString& specId) {
    if (!m_ws || specId.isEmpty()) return;
    RequirementSpec target;
    bool found = false;
    for (const auto& s : m_specs) {
        if (s.id == specId) {
            target = s;
            found = true;
            break;
        }
    }
    if (!found) return;

    QList<Requirement> childReqs;
    for (const auto& r : m_ws->collectRequirements(QString(), true)) {
        if (r.specId == specId) childReqs.append(r);
    }

    if (childReqs.isEmpty()) {
        if (QMessageBox::question(
                this, tr("Delete Specification Module"),
                tr("Delete Specification Module %1 (%2)?").arg(target.id, target.title)) != QMessageBox::Yes) {
            return;
        }
    } else {
        QMessageBox box(this);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(tr("Delete Specification Module"));
        box.setText(tr("Module %1 (%2) contains %3 item(s).").arg(target.id, target.title).arg(childReqs.size()));
        auto* btnModuleOnly = box.addButton(tr("Delete Module Only"), QMessageBox::AcceptRole);
        auto* btnModuleAndItems = box.addButton(tr("Delete Module && All Items"), QMessageBox::DestructiveRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();

        if (box.clickedButton() == btnModuleAndItems) {
            for (const auto& r : childReqs) {
                m_ws->deleteRequirement(r.projectPath, r.id);
            }
        } else if (box.clickedButton() == btnModuleOnly) {
            for (auto r : childReqs) {
                r.specId.clear();
                m_ws->saveRequirement(r.projectPath, r);
            }
        } else {
            return;
        }
    }

    m_ws->deleteRequirementSpec(target.projectPath, target.id);
    if (m_selectedSpecId == specId) m_selectedSpecId.clear();
    refresh();
}

void RequirementsView::deleteRequirementById(const QString& reqId) {
    if (!m_ws || reqId.isEmpty()) return;
    const auto r = m_ws->findRequirementById(reqId);
    if (!r) return;
    if (QMessageBox::question(this, tr("Delete"), tr("Delete %1 (%2)?").arg(r->id, r->title)) != QMessageBox::Yes) return;
    m_ws->deleteRequirement(r->projectPath, r->id);
    refresh();
}

} // namespace plm
