#include "ui/views/RequirementsView.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/RepositoryManager.h"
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
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagPillDelegate.h"
#include "ui/common/TagRenderer.h"
#include "ui/common/WrappedColumnsHelper.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <QThreadPool>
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

QString executionTypeFromVerificationMethods(const QStringList& methods) {
    for (const QString& m : methods) {
        const QString lower = m.trimmed().toLower();
        if (lower.contains(QStringLiteral("inspection")))    return QStringLiteral("Manual");
        if (lower.contains(QStringLiteral("analysis")))      return QStringLiteral("Automated");
        if (lower.contains(QStringLiteral("test")))          return QStringLiteral("HIL/Bench");
        if (lower.contains(QStringLiteral("demonstration"))) return QStringLiteral("Manual");
    }
    return QStringLiteral("Manual");
}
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

int headingVerticalPadding(int level) {
    if (!AppSettings::reqMarkdownHeadings() || !AppSettings::hierarchySteppedHeight()) return 2;
    if (level == 1) return 5;
    if (level == 2) return 4;
    return 3;
}

bool isImageFile(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("png") || ext == QLatin1String("jpg") ||
           ext == QLatin1String("jpeg") || ext == QLatin1String("bmp") || ext == QLatin1String("webp");
}

QString pdfCoverThumbnailCachePath(const QString& pdfAbsPath, const QString& workspaceRoot) {
    const QFileInfo fi(pdfAbsPath);
    if (!fi.exists() || fi.suffix().toLower() != QLatin1String("pdf")) return {};

    const QString cacheDir = workspaceRoot + QStringLiteral("/.plm-cache/thumbs");
    const QByteArray key = QCryptographicHash::hash(
        (pdfAbsPath + QString::number(fi.lastModified().toSecsSinceEpoch())).toUtf8(),
        QCryptographicHash::Sha1).toHex();
    return cacheDir + QLatin1Char('/') + QString::fromLatin1(key) + QStringLiteral(".png");
}

// Custom IBM DOORS-style delegate for the Primary Content column:
// draws the left vertical Change Bar, Heading typography, wrapped requirement text,
// inline image thumbnail preview, and attachment badges without ever overflowing or clipping.
class DoorsMainColumnDelegate : public QStyledItemDelegate {
public:
    explicit DoorsMainColumnDelegate(QTreeWidget* tree, QHash<QString, QPixmap>* thumbCache)
        : QStyledItemDelegate(tree),
          m_tree(tree),
          m_thumbCache(thumbCache) {}

    QPixmap cachedThumb(const QString& path) const {
        if (path.isEmpty()) return {};
        if (m_thumbCache) {
            const auto it = m_thumbCache->constFind(path);
            if (it != m_thumbCache->cend()) return it.value();
            if (QFileInfo::exists(path)) {
                QPixmap pix(path);
                m_thumbCache->insert(path, pix);
                return pix;
            }
            return {};
        }
        return QFileInfo::exists(path) ? QPixmap(path) : QPixmap();
    }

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
        QRect contentRect = opt.rect.adjusted(4, vPad, -6, -vPad);
        const bool hasIcon = !opt.icon.isNull();
        const int iconLeft = contentRect.left();
        if (hasIcon) {
            contentRect.setLeft(contentRect.left() + 20);
        }
        QFont f = m_tree ? m_tree->font() : opt.font;
        if (isHeading) {
            f = makeHeadingFont(f, headingLevel);
        }
        painter->setFont(f);

        QColor textColor = (opt.state & QStyle::State_Selected)
            ? opt.palette.highlightedText().color()
            : opt.palette.text().color();
        if (!(opt.state & QStyle::State_Selected)) {
            const QVariant fgVar = index.data(Qt::ForegroundRole);
            if (fgVar.canConvert<QBrush>()) {
                const QBrush fgBrush = fgVar.value<QBrush>();
                if (fgBrush.style() != Qt::NoBrush && fgBrush.color().isValid()) {
                    textColor = fgBrush.color();
                }
            }
        }
        if (colorStatus && !(opt.state & QStyle::State_Selected) && kind != QLatin1String("Heading")) {
            if (status == QLatin1String("Rejected") || status == QLatin1String("Obsolete")) {
                textColor = QColor(180, 45, 45);
            }
        }
        painter->setPen(textColor);

        const QString text = index.data(Qt::DisplayRole).toString();
        const bool wrapCol1 = AppSettings::reqWrappedColumns().contains(1);
        const int wrapFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
        const QFontMetrics fm(f);
        auto paintIcon = [&](bool vCenterInRow) {
            if (!hasIcon) return;
            const int iconY = vCenterInRow
                ? (opt.rect.top() + std::max(0, (opt.rect.height() - 16) / 2))
                : (contentRect.top() + std::max(0, (fm.height() - 16) / 2));
            const QRect iconRect(iconLeft, iconY, 16, 16);
            opt.icon.paint(painter, iconRect, Qt::AlignCenter,
                           (opt.state & QStyle::State_Selected) ? QIcon::Selected : QIcon::Normal);
        };
        QRect drawTextRect;
        if (!wrapCol1) {
            const QString elided = fm.elidedText(text, Qt::ElideRight, std::max(40, contentRect.width()));
            if (thumbPath.isEmpty() && attSummary.isEmpty()) {
                paintIcon(true);
                painter->drawText(contentRect, Qt::AlignLeft | Qt::AlignVCenter, elided);
                painter->restore();
                return;
            }
            paintIcon(false);
            drawTextRect = QRect(contentRect.left(), contentRect.top(), contentRect.width(), fm.height() + 1);
            painter->drawText(drawTextRect, Qt::AlignLeft | Qt::AlignVCenter, elided);
        } else {
            const QRect textBounds = fm.boundingRect(QRect(0, 0, std::max(80, contentRect.width()), 10000), wrapFlags, text);
            const bool singleTextOnly = thumbPath.isEmpty() && attSummary.isEmpty() && textBounds.height() <= fm.height() + 2;
            if (singleTextOnly) {
                paintIcon(true);
                painter->drawText(contentRect, Qt::AlignLeft | Qt::AlignVCenter, text);
                painter->restore();
                return;
            }

            paintIcon(false);
            drawTextRect = QRect(contentRect.left(), contentRect.top(), contentRect.width(), textBounds.height() + 1);
            painter->drawText(drawTextRect, wrapFlags, text);
        }

        int yCursor = drawTextRect.bottom() + 4;

        // 2. Inline image thumbnail preview (like DOORS <Picture>), clamped to column width
        if (!thumbPath.isEmpty()) {
            const QPixmap pix = cachedThumb(thumbPath);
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
        const int iconIndent = opt.icon.isNull() ? 0 : 20;
        const int contentWidth = std::max(100, rawColWidth - 10 - iconIndent);

        const QFontMetrics fm(f);
        const bool wrapCol1 = AppSettings::reqWrappedColumns().contains(1);
        const int textH = wrapCol1
            ? fm.boundingRect(QRect(0, 0, contentWidth, 10000),
                              Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                              index.data(Qt::DisplayRole).toString()).height()
            : fm.height();
        int h = textH + (vPad * 2);
        if (!thumbPath.isEmpty()) {
            const QPixmap pix = cachedThumb(thumbPath);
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
    QHash<QString, QPixmap>* m_thumbCache = nullptr;
};

} // namespace

RequirementsView::RequirementsView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Calm IBM DOORS Next-style top bar (minimal buttons; rich actions live in right-click menu!)
    auto* btnNew = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnNew);
    createMenu->addAction(tr("New Requirement..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Requirement")); });
    createMenu->addAction(tr("New Section Heading..."), this, [this]() { promptNewRequirement(QString(), QStringLiteral("Heading")); });
    createMenu->addSeparator();
    createMenu->addAction(IconProvider::artifactSuite(), tr("New Requirement Suite..."), this, &RequirementsView::promptNewSpec);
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
                requirementTypes()},
            {QStringLiteral("specLevel"),      tr("Spec Level"),      FilterFieldDef::Kind::Enum,
                requirementSpecDocTypes()},
            {QStringLiteral("discipline"),     tr("Discipline"),      FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("subsystem"),      tr("Subsystem"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("safetyLevel"),    tr("Safety Level"),    FilterFieldDef::Kind::Enum,
                safetyIntegrityLevels()},
            {QStringLiteral("riskLevel"),      tr("Risk Level"),      FilterFieldDef::Kind::Enum,
                {QStringLiteral("High"), QStringLiteral("Medium"), QStringLiteral("Low")}},
            {QStringLiteral("owner"),          tr("Owner"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),        tr("Project"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("version"),        tr("Version"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("tags"),           tr("Tags"),            FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"),      tr("Has Suspect Links"),  FilterFieldDef::Kind::Bool, {}},
            {QStringLiteral("hasAttachments"),  tr("Has Attachments"),    FilterFieldDef::Kind::Bool, {}},
            {QStringLiteral("hasTestCoverage"), tr("Has Test Coverage"),  FilterFieldDef::Kind::Bool, {}},
            {QStringLiteral("isHeading"),       tr("Is Section Heading"), FilterFieldDef::Kind::Bool, {}}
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
                {{QStringLiteral("hasSuspect"), QStringLiteral("is_true"), QString()}}},
            {tr("Uncovered by Tests"), true, true,
                {{QStringLiteral("isHeading"), QStringLiteral("is_false"), QString()},
                 {QStringLiteral("hasTestCoverage"), QStringLiteral("is_false"), QString()}}}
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

    m_btnExportSpec = new QPushButton(IconProvider::exportDoc(), tr("Export..."), this);
    m_btnExportSpec->setObjectName(QStringLiteral("RequirementsExportSpecBtn"));
    m_btnExportSpec->setToolTip(tr("Export active requirement suite or all requirement suites"));
    connect(m_btnExportSpec, &QPushButton::clicked, this, &RequirementsView::exportSpecification);

    auto* contentLay = new QVBoxLayout();
    contentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                   kModuleContentMargin, kModuleContentMargin);
    contentLay->setSpacing(6);
    contentLay->addWidget(m_filterBar);

    auto* mainSplit = new QSplitter(Qt::Horizontal, this);

    // 1. SINGLE Unified Left Tree (Requirement Suites -> Full Requirement Outline)
    m_navTree = new ConnectedTreeWidget(mainSplit);
    m_navTree->setObjectName(QStringLiteral("RequirementsNavTree"));
    m_navTree->setMinimumWidth(220);
    m_navTree->setIndentation(16);
    m_navTree->setIconSize(QSize(16, 16));
    m_navTree->setTextElideMode(Qt::ElideRight);
    m_navTree->setUniformRowHeights(true);
    m_navTree->setHeaderLabels({tr("Requirement Suites & Outline")});
    m_navTree->setContextMenuPolicy(Qt::CustomContextMenu);
    mainSplit->addWidget(m_navTree);

    // 2. Center Requirements Table (DOORS-style QTreeWidget with crisp connected branch lines & column sorting)
    auto* doorsTree = new ConnectedTreeWidget(mainSplit);
    m_doorsGrid = doorsTree;
    m_doorsGrid->setObjectName(QStringLiteral("RequirementsDoorsGrid"));
    m_doorsGrid->setColumnCount(14);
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
        tr("Tags"),
        tr("Spec Level"),
        tr("Requirement Suite")
    });
    registerWrappableView(QStringLiteral("req"), m_doorsGrid, {2, 7, 11});
    doorsTree->setHierarchySettingsKey(QStringLiteral("req/hierarchy_column"));
    doorsTree->applySavedHierarchyColumn();
    m_doorsGrid->setWordWrap(false); // Custom delegate wraps col 1; metadata columns stay crisp single-line
    m_doorsGrid->setTextElideMode(Qt::ElideRight);
    m_doorsGrid->setIndentation(16);
    m_doorsGrid->setIconSize(QSize(16, 16));
    m_doorsGrid->setUniformRowHeights(false);
    m_doorsGrid->setSortingEnabled(true);
    m_doorsGrid->header()->setSortIndicatorShown(true);
    m_doorsGrid->header()->setSortIndicator(-1, Qt::AscendingOrder);
    m_doorsGrid->setItemDelegateForColumn(1, new DoorsMainColumnDelegate(m_doorsGrid, &m_thumbCache));
    m_doorsGrid->setItemDelegateForColumn(2, new BeveledBadgeDelegate(BadgeMode::StatusFull, m_doorsGrid));
    m_doorsGrid->setItemDelegateForColumn(7, new BeveledBadgeDelegate(BadgeMode::Priority, m_doorsGrid));
    m_doorsGrid->setItemDelegateForColumn(11, new TagPillDelegate(m_doorsGrid));
    applyWrappedColumns(m_doorsGrid, AppSettings::reqWrappedColumns(), {1, 2, 7, 11}, false);
    configureInteractiveHeader(m_doorsGrid->header(), 56);
    m_doorsGrid->setContextMenuPolicy(Qt::CustomContextMenu);
    mainSplit->addWidget(m_doorsGrid);

    m_expandBar = createHierarchyExpandBar(doorsTree, 3, QStringLiteral("RequirementsExpandLevelBar"), this);
    const bool initFlat = AppSettings::reqFlatList();
    m_expandBar->setVisible(!initFlat);
    m_expandBar->setEnabled(!initFlat);

    root->addWidget(buildStandardModuleToolbar(this, {
        btnNew,
        m_filterBar->viewCombo(),
        m_filterBar->toggleButton(),
        nullptr,
        m_filterEdit,
        m_filterFieldCombo,
        m_includeSubsCheck,
        m_flatListCheck,
        btnCols,
        m_btnExportSpec,
        m_expandBar
    }));

    // Default clean columns: ID, Title/Statement, Status, Links, Attachments visible; extra columns toggleable!
    m_colHelper = new ConfigurableColumnsHelper(
        m_doorsGrid->header(), QStringLiteral("req_doors_grid_v2"), {5, 6, 7, 8, 9, 12, 13}, this);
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
    bindPersistentSplitter(mainSplit, QStringLiteral("requirements_main"));
    contentLay->addWidget(mainSplit, 1);
    root->addLayout(contentLay, 1);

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
            emit specSelectionChanged(m_selectedSpecId);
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

void RequirementsView::setIncludeSubprojects(bool include) {
    if (!m_includeSubsCheck || m_includeSubsCheck->isChecked() == include) return;
    m_includeSubsCheck->setChecked(include);
}

void RequirementsView::setGlobalScopeManaged(bool managed) {
    if (m_includeSubsCheck) {
        m_includeSubsCheck->setVisible(!managed);
    }
}

void RequirementsView::setExternalOutlineManaged(bool managed) {
    m_externalOutlineManaged = managed;
    if (m_navTree) {
        m_navTree->setVisible(!managed);
    }
    if (!managed && m_ws && m_ws->isOpen()) {
        refresh();
    }
}

void RequirementsView::selectSpecFromOutline(const QString& specId) {
    if (m_selectedSpecId == specId) {
        return;
    }
    m_selectedSpecId = specId;
    rebuildModuleGrid();
    emit specSelectionChanged(m_selectedSpecId);
}

void RequirementsView::selectHeadingFromOutline(const QString& specId, const QString& reqId) {
    if (m_selectedSpecId != specId) {
        m_selectedSpecId = specId;
        rebuildModuleGrid();
        emit specSelectionChanged(m_selectedSpecId);
    }
    if (!reqId.isEmpty()) {
        selectArtifact(reqId);
    }
}

void RequirementsView::openHeadingEditorFromOutline(const QString& reqId) {
    if (!reqId.isEmpty()) {
        emit requestOpenArtifactEditor(reqId);
    }
}

void RequirementsView::promptNewSpecFromOutline() {
    promptNewSpec();
}

void RequirementsView::promptRenameSpecFromOutline(const QString& specId) {
    promptRenameSpec(specId);
}

void RequirementsView::deleteSpecFromOutline(const QString& specId) {
    deleteSpecById(specId);
}

void RequirementsView::promptNewRequirementFromOutline(const QString& specId,
                                                       const QString& parentReqId,
                                                       bool isHeading) {
    if (!specId.isEmpty() && m_selectedSpecId != specId) {
        m_selectedSpecId = specId;
        emit specSelectionChanged(m_selectedSpecId);
    }
    promptNewRequirement(parentReqId, isHeading ? QStringLiteral("Heading") : QStringLiteral("Requirement"));
}

void RequirementsView::exportSpecFromOutline(const QString& specId) {
    if (!specId.isEmpty() && m_selectedSpecId != specId) {
        m_selectedSpecId = specId;
        rebuildModuleGrid();
        emit specSelectionChanged(m_selectedSpecId);
    }
    exportSpecification();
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
            emit specSelectionChanged(QString());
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
    m_refreshPending = false;
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::reqFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_specs = m_ws->collectRequirementSpecs(m_projectPath, incSubs);
    m_reqs = m_ws->collectRequirements(m_projectPath, incSubs);
    if (!m_selectedSpecId.isEmpty()) {
        bool exists = false;
        for (const auto& s : m_specs) {
            if (s.id == m_selectedSpecId) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            m_selectedSpecId.clear();
            emit specSelectionChanged(QString());
        }
    }

    // Populate standalone left tree (Modules + Section Headings only) when not managed by OutlineDock
    if (m_navTree && !m_externalOutlineManaged) {
    const bool showCounts = AppSettings::reqOutlineCounts();
    const bool boldHeadings = AppSettings::reqBoldHeadings();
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
    allRoot->setText(0, showCounts ? tr("All Requirement Suites (%1)").arg(m_reqs.size()) : tr("All Requirement Suites"));
    allRoot->setIcon(0, IconProvider::reqModule());
    allRoot->setData(0, kRoleNavSpecId, QString());
    const QFont bf = AppSettings::makeBoldFont(m_navTree->font());
    const QBrush headBg(m_navTree->palette().alternateBase().color().darker(108));
    allRoot->setFont(0, bf);

    QSet<QString> placedReqIds;
    auto populateSpecOutline = [&](QTreeWidgetItem* specNode, const QString& specId, const QList<Requirement>& specReqs) {
        QMap<QString, Requirement> localMap;
        QList<Requirement> headings;
        for (const auto& r : specReqs) {
            placedReqIds.insert(r.id);
            if (r.itemKind == QLatin1String("Heading")) {
                localMap.insert(r.id, r);
                headings.append(r);
            }
        }

        QMap<QString, QStringList> childrenOf;
        QStringList roots;
        for (const auto& r : headings) {
            if (!r.parentReqId.isEmpty() && localMap.contains(r.parentReqId) && r.parentReqId != r.id) {
                childrenOf[r.parentReqId].append(r.id);
            } else {
                roots.append(r.id);
            }
        }

        auto addRec = [&](const auto& self, const QStringList& ids, const QString& prefix, QTreeWidgetItem* parentItem) -> void {
            int headingIdx = 0;
            for (const QString& id : ids) {
                const Requirement& r = localMap.value(id);
                ++headingIdx;
                QString secNum;
                if (numberingMode != QLatin1String("none")) {
                    secNum = prefix.isEmpty()
                        ? QString::number(headingIdx)
                        : QStringLiteral("%1.%2").arg(prefix).arg(headingIdx);
                }

                const QString baseLabel = r.title.trimmed().isEmpty() ? r.id : r.title.trimmed();
                const QString displayLabel = secNum.isEmpty()
                    ? baseLabel
                    : QStringLiteral("%1  %2").arg(secNum, baseLabel);

                auto* rNode = new QTreeWidgetItem(parentItem);
                rNode->setText(0, displayLabel);
                rNode->setIcon(0, IconProvider::reqHeading());
                rNode->setToolTip(0, ArtifactHoverHelper::buildRichHoverHtml(m_ws, r.id));
                if (boldHeadings) rNode->setFont(0, bf);
                rNode->setBackground(0, headBg);
                rNode->setData(0, kRoleNavSpecId, specId);
                rNode->setData(0, kRoleNavReqId, r.id);
                if (childrenOf.contains(r.id)) {
                    self(self, childrenOf.value(r.id), secNum, rNode);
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

    // Any unassigned headings not matched to a loaded spec module
    QList<Requirement> unassignedReqs;
    for (const auto& r : m_reqs) {
        if (!placedReqIds.contains(r.id) && r.itemKind == QLatin1String("Heading")) unassignedReqs.append(r);
    }
    if (!unassignedReqs.isEmpty()) {
        auto* uNode = new QTreeWidgetItem(allRoot);
        uNode->setText(0, showCounts
            ? tr("Unassigned Section Headings (%1)").arg(unassignedReqs.size())
            : tr("Unassigned Section Headings"));
        uNode->setIcon(0, IconProvider::reqModule());
        uNode->setData(0, kRoleNavSpecId, QString());
        uNode->setFont(0, bf);
        populateSpecOutline(uNode, QString(), unassignedReqs);
        uNode->setExpanded(hadNavItems && expandedSpecIds.contains(QString()));
    }

    allRoot->setExpanded(true);
    m_navTree->setCurrentItem(activeNavItem);
    m_navTree->blockSignals(false);
    }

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

void RequirementsView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void RequirementsView::requestPdfThumbnailAsync(const QString& pdfAbsPath, const QString& outPngPath) {
    if (outPngPath.isEmpty() || m_thumbCache.contains(outPngPath) || m_pendingPdfThumbs.contains(outPngPath)) {
        return;
    }
    m_pendingPdfThumbs.insert(outPngPath);
    QPointer<RequirementsView> guard(this);
    QThreadPool::globalInstance()->start([guard, pdfAbsPath, outPngPath]() {
        QImage img;
        if (QFileInfo::exists(outPngPath)) {
            img.load(outPngPath);
        } else {
            const QFileInfo outInfo(outPngPath);
            QDir().mkpath(outInfo.absolutePath());
            QString outBase = outPngPath;
            if (outBase.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
                outBase.chop(4);
            }
            QProcess proc;
            proc.start(QStringLiteral("pdftoppm"), {
                QStringLiteral("-png"), QStringLiteral("-singlefile"),
                QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"), QStringLiteral("1"),
                QStringLiteral("-scale-to"), QStringLiteral("220"),
                pdfAbsPath, outBase
            });
            if (proc.waitForFinished(3000) && QFileInfo::exists(outPngPath)) {
                img.load(outPngPath);
            }
        }
        if (auto* app = QCoreApplication::instance()) {
            QMetaObject::invokeMethod(app, [guard, outPngPath, img]() {
                if (!guard) return;
                guard->onPdfThumbnailReady(outPngPath, img);
            }, Qt::QueuedConnection);
        }
    });
}

void RequirementsView::onPdfThumbnailReady(const QString& outPngPath, const QImage& image) {
    m_pendingPdfThumbs.remove(outPngPath);
    if (!image.isNull()) {
        m_thumbCache.insert(outPngPath, QPixmap::fromImage(image));
        if (m_doorsGrid) {
            m_doorsGrid->doItemsLayout();
            m_doorsGrid->viewport()->update();
        }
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
    const bool showTitleIcons = AppSettings::showTitleIcons();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    auto badgesForReq = [&](const Requirement& r) -> QList<TagBadge> {
        const auto autoTags = AutoTagEngine::evaluateRequirement(
            r, tagCfg, linkSummary.linkedIds.contains(r.id), linkSummary.suspectIds.contains(r.id));
        return AutoTagEngine::mergeTags(r.tags, autoTags);
    };

    m_doorsGrid->setRootIsDecorated(!flatList);
    if (m_expandBar) {
        m_expandBar->setVisible(!flatList);
        m_expandBar->setEnabled(!flatList);
    }

    QMap<QString, QString> specTitleById;
    for (const auto& sp : m_specs) {
        specTitleById.insert(sp.id, sp.title.isEmpty() ? sp.id : sp.title);
    }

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
        case 12: return r.specLevel.trimmed().isEmpty() ? QStringLiteral("—") : r.specLevel;
        case 13: return r.specId.trimmed().isEmpty() ? QStringLiteral("—") : specTitleById.value(r.specId, r.specId);
        default: return {};
        }
    };

    QSet<QString> suspectIds;
    QSet<QString> coveredReqIds;
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    if (useCustomFilter) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
        for (const auto& tc : m_ws->collectTestCases(QString(), true)) {
            for (const auto& l : m_ws->index().outgoingLinks(tc.id)) {
                if (l.relation == QLatin1String("verifies")) {
                    coveredReqIds.insert(l.targetId);
                }
            }
            for (const auto& l : m_ws->index().incomingLinks(tc.id)) {
                if (l.relation == QLatin1String("verified_by")) {
                    coveredReqIds.insert(l.sourceId);
                }
            }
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
                if (key == QLatin1String("specLevel"))      return r.specLevel;
                if (key == QLatin1String("discipline"))     return r.discipline;
                if (key == QLatin1String("subsystem"))      return r.subsystem;
                if (key == QLatin1String("safetyLevel"))    return isHeading ? QString() : r.safetyLevel;
                if (key == QLatin1String("riskLevel"))      return isHeading ? QString() : r.riskLevel;
                if (key == QLatin1String("owner"))          return r.owner;
                if (key == QLatin1String("project"))        return m_ws->projectDisplayLabel(r.projectPath);
                if (key == QLatin1String("version"))        return r.version;
                if (key == QLatin1String("tags"))           return AutoTagEngine::toFilterText(badgesForReq(r));
                if (key == QLatin1String("hasSuspect"))      return suspectIds.contains(r.id) ? QStringLiteral("true") : QStringLiteral("false");
                if (key == QLatin1String("hasAttachments"))  return !r.attachments.isEmpty() ? QStringLiteral("true") : QStringLiteral("false");
                if (key == QLatin1String("hasTestCoverage")) return coveredReqIds.contains(r.id) ? QStringLiteral("true") : QStringLiteral("false");
                if (key == QLatin1String("isHeading"))       return isHeading ? QStringLiteral("true") : QStringLiteral("false");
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
            if (showTitleIcons) {
                row->setIcon(1, isHeading ? IconProvider::reqHeading() : IconProvider::reqItem());
            }
            if (isHeading) {
                const int hierLevel = std::max(0, headingLevel - 1);
                row->setData(0, kHierarchyLevelRole, hierLevel);
                row->setData(1, kRoleHeadingLevel, headingLevel);
                const QFont baseFont = m_doorsGrid->font();
                const QFont metaFont = AppSettings::reqBoldHeadings()
                    ? AppSettings::makeBoldFont(baseFont)
                    : baseFont;
                const QColor headBg = hierarchyBandColor(m_doorsGrid->palette(), hierLevel);
                for (int c = 0; c < m_doorsGrid->columnCount(); ++c) {
                    if (c == 1) {
                        row->setFont(c, makeHeadingFont(baseFont, headingLevel));
                    } else if (c == 0 && hierLevel >= 4) {
                        row->setFont(c, baseFont);
                    } else {
                        row->setFont(c, metaFont);
                    }
                    if (headBg.isValid()) {
                        row->setBackground(c, headBg);
                    }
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
                    const QString pdfThumb = pdfCoverThumbnailCachePath(abs, m_ws->workspaceRoot());
                    if (!pdfThumb.isEmpty()) {
                        firstImgAbs = pdfThumb;
                        if (!QFileInfo::exists(pdfThumb)) {
                            requestPdfThumbnailAsync(abs, pdfThumb);
                        }
                    }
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
            const QList<TagBadge> badges = badgesForReq(r);
            TagPillDelegate::setBadges(row, 11, badges);
            row->setText(12, r.specLevel.trimmed().isEmpty() ? QStringLiteral("—") : r.specLevel);
            if (!r.specLevel.trimmed().isEmpty()) {
                row->setToolTip(12, requirementSpecDocTypeDisplayName(r.specLevel));
            }
            row->setText(13, r.specId.trimmed().isEmpty() ? QStringLiteral("—") : specTitleById.value(r.specId, r.specId));
            if (!isHeading && AppSettings::highlightAutoTagText()) {
                if (const auto tagColor = TagRenderer::dominantAutoTagTextColor(badges, m_doorsGrid->palette())) {
                    const QBrush tagBrush(*tagColor);
                    row->setForeground(0, tagBrush);
                    row->setForeground(1, tagBrush);
                }
            }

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
            fitCol(12, 74, 115); // Spec Level
            fitCol(13, 120, 220); // Requirement Suite
            const int vpW = m_doorsGrid->viewport() ? m_doorsGrid->viewport()->width() : 0;
            m_doorsGrid->setColumnWidth(1, vpW > 0 ? std::max(260, vpW - usedW - 8) : 380);
        };
        if (m_colHelper) m_colHelper->runWithoutSaving(doFit);
        else doFit();
    }
    m_doorsGrid->setSortingEnabled(wasSorting);
    applyWrappedColumns(m_doorsGrid, AppSettings::reqWrappedColumns(), {1, 2, 7, 11}, false);
}

void RequirementsView::showTreeContextMenu(const QPoint& pos) {
    auto* item = m_navTree->itemAt(pos);
    const QString specId = item ? item->data(0, kRoleNavSpecId).toString() : QString();
    const QString reqId  = item ? item->data(0, kRoleNavReqId).toString() : QString();

    auto makeAct = [](const QString& objName, const QString& text, const QIcon& icon,
                      std::function<void()> fn, bool sepBefore = false, bool sepAfter = false) {
        ExtraMenuAction ea;
        ea.objectName = objName;
        ea.text = text;
        ea.icon = icon;
        ea.triggered = std::move(fn);
        ea.separatorBefore = sepBefore;
        ea.separatorAfter = sepAfter;
        return ea;
    };

    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = this;
    req.globalPos = m_navTree->viewport()->mapToGlobal(pos);
    req.source = ArtifactMenuSource::RequirementsModule;

    auto appendCommonTreeSecondary = [&]() {
        req.secondaryActions.append(makeAct(
            QStringLiteral("ctx.newSpecModule"),
            tr("New Requirement Suite..."),
            IconProvider::reqModule(),
            [this]() { promptNewSpec(); }));
        req.secondaryActions.append(makeAct(
            QStringLiteral("ctx.expandAll"),
            tr("Expand All"),
            QIcon(),
            [this]() { m_navTree->expandAll(); },
            true,
            false));
        req.secondaryActions.append(makeAct(
            QStringLiteral("ctx.collapseModules"),
            tr("Collapse Requirement Suites"),
            QIcon(),
            [this]() {
                if (auto* rootItem = m_navTree->topLevelItem(0)) {
                    rootItem->setExpanded(true);
                    for (int i = 0; i < rootItem->childCount(); ++i) {
                        rootItem->child(i)->setExpanded(false);
                    }
                }
            },
            false,
            true));
        req.secondaryActions.append(makeAct(
            QStringLiteral("ctx.exportSpec"),
            tr("Export Requirement Suite (.md / .html)..."),
            IconProvider::exportDoc(),
            [this]() { exportSpecification(); }));
    };

    if (!reqId.isEmpty()) {
        req.artifactId = reqId;
        const auto reqOpt = m_ws ? m_ws->findRequirementById(reqId) : std::nullopt;
        if (reqOpt && reqOpt->itemKind != QLatin1String("Heading")) {
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.generateTestCase"),
                tr("Generate Test Case..."),
                IconProvider::testCase(),
                [this, reqId]() { generateTestCaseForRequirement(reqId); }));
        }
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.insertChildReq"),
            tr("Insert Child Requirement..."),
            IconProvider::reqItem(),
            [this, reqId]() { promptNewRequirement(reqId, QStringLiteral("Requirement")); }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.insertChildHeading"),
            tr("Insert Child Section Heading..."),
            IconProvider::reqHeading(),
            [this, reqId]() { promptNewRequirement(reqId, QStringLiteral("Heading")); }));

        appendCommonTreeSecondary();

        req.onOpen = [this](const QString& id) { emit requestOpenArtifactEditor(id); };
        req.onDelete = [this](const QString& id) { deleteRequirementById(id); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else if (!specId.isEmpty()) {
        req.artifactId = specId;
        req.showOpen = false;
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newReq"),
            tr("New Requirement..."),
            IconProvider::reqItem(),
            [this, specId]() {
                m_selectedSpecId = specId;
                promptNewRequirement(QString(), QStringLiteral("Requirement"));
            }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newHeading"),
            tr("New Section Heading..."),
            IconProvider::reqHeading(),
            [this, specId]() {
                m_selectedSpecId = specId;
                promptNewRequirement(QString(), QStringLiteral("Heading"));
            }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.renameSpec"),
            tr("Rename Requirement Suite..."),
            IconProvider::editPage(),
            [this, specId]() { promptRenameSpec(specId); },
            true,
            false));

        appendCommonTreeSecondary();

        req.onDelete = [this](const QString& id) { deleteSpecById(id); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else {
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newSpecModule"),
            tr("New Requirement Suite..."),
            IconProvider::reqModule(),
            [this]() { promptNewSpec(); }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newReq"),
            tr("New Requirement..."),
            IconProvider::reqItem(),
            [this]() { promptNewRequirement(QString(), QStringLiteral("Requirement")); }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newHeading"),
            tr("New Section Heading..."),
            IconProvider::reqHeading(),
            [this]() { promptNewRequirement(QString(), QStringLiteral("Heading")); }));

        req.secondaryActions.append(makeAct(
            QStringLiteral("ctx.expandAll"),
            tr("Expand All"),
            QIcon(),
            [this]() { m_navTree->expandAll(); }));
        req.secondaryActions.append(makeAct(
            QStringLiteral("ctx.collapseModules"),
            tr("Collapse Requirement Suites"),
            QIcon(),
            [this]() {
                if (auto* rootItem = m_navTree->topLevelItem(0)) {
                    rootItem->setExpanded(true);
                    for (int i = 0; i < rootItem->childCount(); ++i) {
                        rootItem->child(i)->setExpanded(false);
                    }
                }
            },
            false,
            true));
        req.secondaryActions.append(makeAct(
            QStringLiteral("ctx.exportSpec"),
            tr("Export Requirement Suite (.md / .html)..."),
            IconProvider::exportDoc(),
            [this]() { exportSpecification(); }));
    }

    ArtifactContextMenuEngine::execMenu(req);
}

void RequirementsView::showGridContextMenu(const QPoint& pos) {
    auto* item = m_doorsGrid->itemAt(pos);
    const QString reqId = item ? item->data(0, kRoleReqId).toString() : QString();

    auto makeAct = [](const QString& objName, const QString& text, const QIcon& icon,
                      std::function<void()> fn, bool sepBefore = false) {
        ExtraMenuAction ea;
        ea.objectName = objName;
        ea.text = text;
        ea.icon = icon;
        ea.triggered = std::move(fn);
        ea.separatorBefore = sepBefore;
        return ea;
    };

    ArtifactMenuRequest req;
    req.ws = m_ws;
    req.parent = this;
    req.globalPos = m_doorsGrid->viewport()->mapToGlobal(pos);
    req.source = ArtifactMenuSource::RequirementsModule;
    if (m_colHelper) {
        req.onConfigureColumns = [this](const QPoint& gpos) { m_colHelper->showColumnsMenu(gpos); };
    }

    if (!reqId.isEmpty()) {
        req.artifactId = reqId;
        if (item->data(0, kRoleItemKind).toString() != QLatin1String("Heading")) {
            req.primaryActions.append(makeAct(
                QStringLiteral("ctx.generateTestCase"),
                tr("Generate Test Case..."),
                IconProvider::testCase(),
                [this, reqId]() { generateTestCaseForRequirement(reqId); }));
        }
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.insertChildReq"),
            tr("Insert Child Requirement..."),
            IconProvider::reqItem(),
            [this, reqId]() { promptNewRequirement(reqId, QStringLiteral("Requirement")); },
            !req.primaryActions.isEmpty()));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.insertChildHeading"),
            tr("Insert Child Section Heading..."),
            IconProvider::reqHeading(),
            [this, reqId]() { promptNewRequirement(reqId, QStringLiteral("Heading")); }));

        req.onOpen = [this](const QString& id) { emit requestOpenArtifactEditor(id); };
        req.onDelete = [this](const QString& id) { deleteRequirementById(id); };
        req.onMutated = [this](const QString&) { refresh(); };
    } else {
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newReq"),
            tr("New Requirement..."),
            IconProvider::reqItem(),
            [this]() { promptNewRequirement(QString(), QStringLiteral("Requirement")); }));
        req.primaryActions.append(makeAct(
            QStringLiteral("ctx.newHeading"),
            tr("New Section Heading..."),
            IconProvider::reqHeading(),
            [this]() { promptNewRequirement(QString(), QStringLiteral("Heading")); }));
    }

    req.secondaryActions.append(makeAct(
        QStringLiteral("ctx.exportSpec"),
        tr("Export Requirement Suite (.md / .html)..."),
        IconProvider::exportDoc(),
        [this]() { exportSpecification(); }));

    ArtifactContextMenuEngine::execMenu(req);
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

QString RequirementsView::generateTestCaseForRequirement(const QString& reqId) {
    if (!m_ws || !m_ws->isOpen() || reqId.isEmpty()) return {};
    const auto req = m_ws->findRequirementById(reqId);
    if (!req || req->itemKind == QLatin1String("Heading")) return {};

    QString reqTitle = req->title.trimmed().isEmpty() ? req->statement.trimmed() : req->title.trimmed();
    if (reqTitle.size() > 80) {
        reqTitle = reqTitle.left(77).trimmed() + QStringLiteral("...");
    }

    const auto* node = m_ws->findProjectNode(req->projectPath);
    const QString prefix = (node && !node->effectiveConfig.prefix.isEmpty())
        ? node->effectiveConfig.prefix
        : QStringLiteral("PRJ");

    TestCase tc;
    tc.id = m_ws->repo().nextArtifactId(req->projectPath, prefix, QStringLiteral("TC"), QStringLiteral("tests/cases"));
    tc.title = tr("Verify %1: %2").arg(req->id, reqTitle);
    tc.importance = req->priority.trimmed().isEmpty() ? QStringLiteral("Medium") : req->priority.trimmed();
    tc.discipline = req->discipline;
    tc.testLevel = QStringLiteral("System");
    tc.executionType = executionTypeFromVerificationMethods(req->verificationMethods);
    tc.preconditions = tr("Requirement %1 (%2) configured for verification.")
        .arg(req->id, req->title.trimmed().isEmpty() ? reqTitle : req->title.trimmed());

    const QString stmt = req->statement.trimmed().isEmpty() ? reqTitle : req->statement.trimmed();
    tc.steps.append({
        1,
        tr("Verify requirement %1: %2").arg(req->id, stmt.left(180)),
        {},
        tr("System satisfies %1 within specified acceptance criteria.").arg(req->id)
    });

    if (!m_ws->saveTestCase(req->projectPath, tc)) {
        return {};
    }
    m_ws->addLink(tc.id, req->id, QStringLiteral("verifies"));

    refresh();
    emit requestOpenNewArtifactEditor(tc.id);
    return tc.id;
}

void RequirementsView::promptNewSpec() {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Requirement Suite"));
    auto* form = new QFormLayout(&dlg);
    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(tr("e.g., System Requirements Suite"));
    auto* typeCombo = new QComboBox(&dlg);
    for (const QString& code : requirementSpecDocTypes()) {
        typeCombo->addItem(requirementSpecDocTypeDisplayName(code), code);
    }
    typeCombo->setCurrentIndex(1);
    auto* typeDescLbl = new QLabel(requirementSpecDocTypeShortDescription(typeCombo->currentData().toString()), &dlg);
    typeDescLbl->setWordWrap(true);
    typeDescLbl->setForegroundRole(QPalette::PlaceholderText);
    connect(typeCombo, &QComboBox::currentIndexChanged, &dlg, [typeCombo, typeDescLbl]() {
        typeDescLbl->setText(requirementSpecDocTypeShortDescription(typeCombo->currentData().toString()));
    });

    form->addRow(tr("Project *:"), projCombo);
    form->addRow(tr("Suite Title *:"), titleEdit);
    form->addRow(tr("Category *:"), typeCombo);
    form->addRow(QString(), typeDescLbl);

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
    emit specSelectionChanged(m_selectedSpecId);
    scheduleRefresh();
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
    specCombo->addItem(tr("(Unassigned Requirement Suite)"), QString());
    QMap<QString, QString> specDocTypeById;
    for (const auto& s : m_specs) {
        specCombo->addItem(QStringLiteral("%1 — %2").arg(s.id, s.title), s.id);
        specDocTypeById.insert(s.id, s.docType);
    }
    const int sIdx = specCombo->findData(m_selectedSpecId);
    if (sIdx >= 0) specCombo->setCurrentIndex(sIdx);

    auto* specLevelCombo = new QComboBox(&dlg);
    specLevelCombo->setObjectName(QStringLiteral("NewReqSpecLevelCombo"));
    specLevelCombo->addItem(tr("(Unspecified)"), QString());
    for (const QString& code : requirementSpecDocTypes()) {
        specLevelCombo->addItem(requirementSpecDocTypeDisplayName(code), code);
    }
    auto* specLevelHint = new QLabel(&dlg);
    specLevelHint->setWordWrap(true);
    specLevelHint->setForegroundRole(QPalette::PlaceholderText);
    auto syncSpecLevelFromSuite = [&]() {
        const QString docType = specDocTypeById.value(specCombo->currentData().toString());
        const int idx = specLevelCombo->findData(docType);
        specLevelCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        specLevelHint->setText(requirementSpecDocTypeShortDescription(specLevelCombo->currentData().toString()));
    };
    syncSpecLevelFromSuite();
    connect(specCombo, &QComboBox::currentIndexChanged, &dlg, syncSpecLevelFromSuite);
    connect(specLevelCombo, &QComboBox::currentIndexChanged, &dlg, [specLevelCombo, specLevelHint]() {
        specLevelHint->setText(requirementSpecDocTypeShortDescription(specLevelCombo->currentData().toString()));
    });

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
    form->addRow(tr("Requirement Suite:"), specCombo);
    form->addRow(tr("Specification Level:"), specLevelCombo);
    form->addRow(QString(), specLevelHint);
    form->addRow(isHeading ? tr("Heading Title *:") : tr("Title *:"), titleEdit);

    if (isHeading) {
        overviewEdit = new QTextEdit(&dlg);
        overviewEdit->setMaximumHeight(75);
        overviewEdit->setPlaceholderText(tr("Optional introductory scope or summary for this specification section..."));
        form->addRow(tr("Section Overview:"), overviewEdit);
    } else {
        catCombo = new QComboBox(&dlg);
        for (const QString& code : requirementTypes()) {
            catCombo->addItem(requirementTypeDisplayName(code), code);
        }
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
            const QString cat = catCombo->currentData().toString();
            catHint->setText(requirementTypeShortDescription(cat));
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
    r.specLevel = specLevelCombo->currentData().toString();
    r.parentReqId = parentReqId;
    r.itemKind = itemKind;
    r.title = titleEdit->text().trimmed();
    if (isHeading) {
        r.rationale = overviewEdit ? overviewEdit->toPlainText().trimmed() : QString();
    } else {
        r.reqType = catCombo->currentData().toString();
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
            this, tr("Rename Requirement Suite"), tr("Suite title:"),
            QLineEdit::Normal, s.title, &ok);
        if (!ok || title.trimmed().isEmpty()) return;
        s.title = title.trimmed();
        m_ws->saveRequirementSpec(s.projectPath, s);
        scheduleRefresh();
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
                this, tr("Delete Requirement Suite"),
                tr("Delete Requirement Suite %1 (%2)?").arg(target.id, target.title)) != QMessageBox::Yes) {
            return;
        }
    } else {
        QMessageBox box(this);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(tr("Delete Requirement Suite"));
        box.setText(tr("Requirement Suite %1 (%2) contains %3 item(s).").arg(target.id, target.title).arg(childReqs.size()));
        auto* btnModuleOnly = box.addButton(tr("Delete Suite Only"), QMessageBox::AcceptRole);
        auto* btnModuleAndItems = box.addButton(tr("Delete Suite && All Items"), QMessageBox::DestructiveRole);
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
    if (m_selectedSpecId == specId) {
        m_selectedSpecId.clear();
        emit specSelectionChanged(QString());
    }
    scheduleRefresh();
}

void RequirementsView::deleteRequirementById(const QString& reqId) {
    if (!m_ws || reqId.isEmpty()) return;
    const auto r = m_ws->findRequirementById(reqId);
    if (!r) return;
    if (QMessageBox::question(this, tr("Delete"), tr("Delete %1 (%2)?").arg(r->id, r->title)) != QMessageBox::Yes) return;
    m_ws->deleteRequirement(r->projectPath, r->id);
    scheduleRefresh();
}

} // namespace plm
