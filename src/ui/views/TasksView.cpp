#include "ui/views/TasksView.h"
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

#include <QApplication>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGraphicsPolygonItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {
constexpr int kRoleCardId       = Qt::UserRole;
constexpr int kRoleCardSummary  = Qt::UserRole + 1;
constexpr int kRoleCardPriority = Qt::UserRole + 2;
constexpr int kRoleCardFooter   = Qt::UserRole + 3;
constexpr int kRoleCardType     = Qt::UserRole + 4;

QStringList buildWrappedLines(const QString& text, const QFont& font, int maxWidth, int maxLines) {
    QString clean = text;
    clean.replace(QLatin1Char('\n'), QLatin1Char(' '));
    clean = clean.simplified();
    if (clean.isEmpty() || maxLines <= 0 || maxWidth <= 0) {
        return {};
    }

    QTextLayout layout(clean, font);
    QTextOption opt;
    opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(opt);

    layout.beginLayout();
    QList<QTextLine> lines;
    for (int i = 0; i < maxLines; ++i) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(maxWidth);
        lines.append(line);
    }
    layout.endLayout();

    QStringList result;
    const QFontMetrics fm(font);
    for (int i = 0; i < lines.size(); ++i) {
        const QTextLine& line = lines[i];
        const bool isLastAllowed = (i == maxLines - 1);
        const int start = line.textStart();
        const int len = line.textLength();
        if (isLastAllowed && (start + len < clean.length())) {
            const QString remainder = clean.mid(start).trimmed();
            result.append(fm.elidedText(remainder, Qt::ElideRight, maxWidth));
        } else {
            result.append(clean.mid(start, len).trimmed());
        }
    }
    return result;
}

int wrappedBlockHeight(const QStringList& lines, const QFontMetrics& fm) {
    if (lines.size() <= 1) {
        return fm.height();
    }
    return fm.lineSpacing() * (static_cast<int>(lines.size()) - 1) + fm.height();
}

// Classic precision engineering desktop PLM Kanban card renderer (0px sharp corners, 3D raised bevel)
class KanbanCardDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    static int availableCardWidth(const QStyleOptionViewItem& opt) {
        if (const auto* view = qobject_cast<const QAbstractItemView*>(opt.widget)) {
            if (view->viewport() && view->viewport()->width() > 60) {
                return view->viewport()->width();
            }
        }
        return opt.rect.width() > 60 ? opt.rect.width() : 180;
    }

    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        p->save();
        p->setClipRect(opt.rect);
        p->setRenderHint(QPainter::Antialiasing, false);

        const QRect card = opt.rect.adjusted(2, 3, -3, -3);
        const bool selected = (opt.state & QStyle::State_Selected);
        const bool dark = opt.palette.color(QPalette::Base).lightness() < 128;

        const QColor surface = dark ? QColor(0x2B, 0x2A, 0x24) : QColor(0xFA, 0xF8, 0xDF);
        const QColor bevelHighlight = dark ? QColor(0x4D, 0x4B, 0x40) : QColor(0xFF, 0xFF, 0xFF);
        const QColor bevelShadow = dark ? QColor(0x14, 0x13, 0x10) : QColor(0x6E, 0x6E, 0x68);
        const QColor divider = dark ? QColor(0x44, 0x42, 0x38) : QColor(0xDB, 0xD7, 0xBA);
        const QColor fg = opt.palette.color(QPalette::Text);
        const QColor muted = dark ? QColor(0xAA, 0xA6, 0x94) : QColor(0x62, 0x5E, 0x4E);

        // Card fill + classic 3D QFrame::Raised bevel (0px corners)
        p->fillRect(card, surface);

        p->setPen(bevelHighlight);
        p->drawLine(card.left(), card.top(), card.right() - 1, card.top());
        p->drawLine(card.left(), card.top(), card.left(), card.bottom() - 1);

        p->setPen(bevelShadow);
        p->drawLine(card.left(), card.bottom(), card.right(), card.bottom());
        p->drawLine(card.right(), card.top(), card.right(), card.bottom());

        // Subtle outer border when selected
        if (selected) {
            const QRect selRect = card.adjusted(-1, -1, 1, 1);
            p->setPen(opt.palette.highlight().color());
            p->drawLine(selRect.left(), selRect.top(), selRect.right(), selRect.top());
            p->drawLine(selRect.left(), selRect.bottom(), selRect.right(), selRect.bottom());
            p->drawLine(selRect.left(), selRect.top(), selRect.left(), selRect.bottom());
            p->drawLine(selRect.right(), selRect.top(), selRect.right(), selRect.bottom());
        }

        const int innerLeft = card.left() + 7;
        const int innerRight = card.right() - 7;
        const int innerW = std::max(40, innerRight - innerLeft + 1);
        constexpr int kHeaderH = 24;

        // Top header row: 16x16 icon + bold ID on left, 3D beveled Priority badge on right
        const QIcon ic = qvariant_cast<QIcon>(idx.data(Qt::DecorationRole));
        if (!ic.isNull()) {
            ic.paint(p, QRect(innerLeft, card.top() + (kHeaderH - 16) / 2, 16, 16));
        }

        QFont badgeFont = AppSettings::makeBoldFont(opt.font);
        if (badgeFont.pointSizeF() > 8.0) {
            badgeFont.setPointSizeF(std::max(8.0, badgeFont.pointSizeF() - 0.5));
        }
        const QFontMetrics bfm(badgeFont);
        const QString prio = idx.data(kRoleCardPriority).toString().trimmed();
        const int prioW = prio.isEmpty() ? 0 : std::min(104, bfm.horizontalAdvance(prio) + 12);
        const int prioH = std::min(18, bfm.height() + 4);

        const QFont idFont = AppSettings::makeBoldFont(opt.font);
        const QFontMetrics idFm(idFont);
        const int idAvailW = std::max(36, innerW - 20 - (prioW > 0 ? prioW + 6 : 0));
        p->setRenderHint(QPainter::TextAntialiasing, true);
        p->setFont(idFont);
        p->setPen(fg);
        const QString idText = idx.data(kRoleCardId).toString();
        p->drawText(QRect(innerLeft + 20, card.top() + 2, idAvailW, kHeaderH - 4),
                    Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                    idFm.elidedText(idText, Qt::ElideRight, idAvailW));

        if (!prio.isEmpty() && prioW > 0) {
            const QRect prioRect(innerRight - prioW + 1, card.top() + (kHeaderH - prioH) / 2, prioW, prioH);
            BeveledBadgeDelegate::drawBeveledBadge(
                p, prioRect, prio, opt.font, opt.palette, BadgeMode::Priority);
        }

        // Subtle 1px horizontal divider below header row
        p->setRenderHint(QPainter::Antialiasing, false);
        p->setPen(divider);
        p->drawLine(card.left() + 1, card.top() + kHeaderH, card.right() - 1, card.top() + kHeaderH);

        // Middle body: wrapped title (2 lines, clean elision) in high-contrast QPalette::Text
        p->setRenderHint(QPainter::TextAntialiasing, true);
        p->setFont(opt.font);
        p->setPen(fg);
        const QFontMetrics fm(opt.font);
        const QString summary = idx.data(kRoleCardSummary).toString();
        const QStringList bodyLines = buildWrappedLines(summary, opt.font, innerW, 2);
        const int bodyTop = card.top() + kHeaderH + 5;
        for (int i = 0; i < bodyLines.size(); ++i) {
            p->drawText(QRect(innerLeft, bodyTop + i * fm.lineSpacing(), innerW, fm.height()),
                        Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                        bodyLines[i]);
        }
        const int bodyH = wrappedBlockHeight(bodyLines, fm);

        // Footer row (when enabled): 1px horizontal divider above + compact muted metadata
        const QString footer = AppSettings::kanbanShowFooter() ? idx.data(kRoleCardFooter).toString().trimmed() : QString();
        if (!footer.isEmpty()) {
            const int footDividerY = bodyTop + bodyH + 5;
            p->setRenderHint(QPainter::Antialiasing, false);
            p->setPen(divider);
            p->drawLine(card.left() + 1, footDividerY, card.right() - 1, footDividerY);

            QFont smallFont = opt.font;
            smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
            const QFontMetrics sfm(smallFont);
            const QStringList footLines = buildWrappedLines(footer, smallFont, innerW, 2);
            const int footTop = footDividerY + 4;
            p->setRenderHint(QPainter::TextAntialiasing, true);
            p->setFont(smallFont);
            p->setPen(muted);
            for (int i = 0; i < footLines.size(); ++i) {
                p->drawText(QRect(innerLeft, footTop + i * sfm.lineSpacing(), innerW, sfm.height()),
                            Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                            footLines[i]);
            }
        }
        p->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        const int availW = availableCardWidth(opt);
        const int innerW = std::max(40, availW - 19);
        constexpr int kHeaderH = 24;

        const QFontMetrics fm(opt.font);
        const QString summary = idx.data(kRoleCardSummary).toString();
        const QStringList bodyLines = buildWrappedLines(summary, opt.font, innerW, 2);
        const int bodyH = wrappedBlockHeight(bodyLines, fm);

        int cardH = kHeaderH + 5 + bodyH;
        const QString footer = AppSettings::kanbanShowFooter() ? idx.data(kRoleCardFooter).toString().trimmed() : QString();
        if (!footer.isEmpty()) {
            QFont smallFont = opt.font;
            smallFont.setPointSizeF(std::max(7.5, smallFont.pointSizeF() - 1.0));
            const QFontMetrics sfm(smallFont);
            const QStringList footLines = buildWrappedLines(footer, smallFont, innerW, 2);
            const int footH = wrappedBlockHeight(footLines, sfm);
            cardH += 5 + 1 + 4 + footH + 5;
        } else {
            cardH += 6;
        }
        return QSize(availW, std::max(64, 3 + cardH + 3));
    }
};
} // namespace

TasksView::TasksView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    // Calm top bar (minimal controls + right-click context menus)
    auto* btnCreate = new QPushButton(tr("Create"), this);
    auto* createMenu = new QMenu(btnCreate);
    createMenu->addAction(tr("New Work Item (Task / Defect / Story / Epic)..."), this, [this]() { promptNewWorkItem(); });
    createMenu->addAction(tr("New Sprint..."), this, &TasksView::promptNewSprint);
    btnCreate->setMenu(createMenu);

    m_filterBar = new CustomFilterBar(
        QStringLiteral("tasks"),
        {
            {QStringLiteral("id"),              tr("ID"),              FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("summary"),         tr("Summary"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("type"),            tr("Type"),            FilterFieldDef::Kind::Enum,
                {QStringLiteral("PortfolioEpic"), QStringLiteral("Epic"), QStringLiteral("Feature"),
                 QStringLiteral("Story"), QStringLiteral("Task"), QStringLiteral("Defect"),
                 QStringLiteral("Bug"), QStringLiteral("ECR"), QStringLiteral("ChangeRequest")}},
            {QStringLiteral("status"),          tr("Status"),          FilterFieldDef::Kind::Enum,
                {QStringLiteral("New"), QStringLiteral("Triaged"), QStringLiteral("Ready"),
                 QStringLiteral("InProgress"), QStringLiteral("InReview"), QStringLiteral("Blocked"),
                 QStringLiteral("Resolved"), QStringLiteral("Verified"), QStringLiteral("Closed"),
                 QStringLiteral("Deferred")}},
            {QStringLiteral("priority"),        tr("Priority"),        FilterFieldDef::Kind::Enum,
                {QStringLiteral("P1-Critical"), QStringLiteral("P2-High"),
                 QStringLiteral("P3-Medium"), QStringLiteral("P4-Low")}},
            {QStringLiteral("severity"),        tr("Severity"),        FilterFieldDef::Kind::Enum,
                {QStringLiteral("Blocker"), QStringLiteral("Critical"), QStringLiteral("Major"),
                 QStringLiteral("Minor"), QStringLiteral("Trivial")}},
            {QStringLiteral("discipline"),      tr("Discipline"),      FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("subsystem"),       tr("Subsystem"),       FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("sprint"),          tr("Sprint"),          FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("owner"),           tr("Owner"),           FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("project"),         tr("Project"),         FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("storyPoints"),     tr("Story Points"),    FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("percentComplete"), tr("% Complete"),      FilterFieldDef::Kind::Number, {}},
            {QStringLiteral("tags"),            tr("Tags"),            FilterFieldDef::Kind::Text, {}},
            {QStringLiteral("hasSuspect"),      tr("Has Suspect Links"), FilterFieldDef::Kind::Bool, {}}
        },
        {
            {tr("Critical & High Priority"), true, true,
                {{QStringLiteral("priority"), QStringLiteral("in"), QStringLiteral("P1-Critical, P2-High")}}},
            {tr("Open Defects & Bugs"), true, true,
                {{QStringLiteral("type"), QStringLiteral("in"), QStringLiteral("Defect, Bug")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Closed")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Resolved")},
                 {QStringLiteral("status"), QStringLiteral("neq"), QStringLiteral("Verified")}}},
            {tr("Blocked Items"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("Blocked")}}},
            {tr("In Progress"), true, true,
                {{QStringLiteral("status"), QStringLiteral("eq"), QStringLiteral("InProgress")}}}
        },
        this);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(tr("Search..."));

    m_filterFieldCombo = new QComboBox(this);

    m_includeSubsCheck = new QCheckBox(tr("Include Subprojects"), this);
    m_includeSubsCheck->setChecked(true);

    m_flatListCheck = new QCheckBox(tr("Flat List"), this);
    m_flatListCheck->setToolTip(tr("Flatten parent-child hierarchy for global column sorting"));
    m_flatListCheck->setChecked(AppSettings::tasksFlatList());

    auto* btnCols = new QPushButton(tr("Columns ▾"), this);

    root->addWidget(buildStandardModuleToolbar(this, {
        btnCreate,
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

    // 3 Focused Work Views (Gantt & Calendar live in the dedicated Schedule module)
    m_planTabs = new QTabWidget(this);
    auto* treeTab = new QWidget(m_planTabs);
    auto* spTab = new QWidget(m_planTabs);
    auto* kbTab = new QWidget(m_planTabs);

    setupTreeTab(treeTab);
    setupSprintsTab(spTab);
    setupKanbanTab(kbTab);

    m_planTabs->addTab(treeTab, IconProvider::tasks(), tr("Work Breakdown (Tree)"));
    m_planTabs->addTab(spTab, IconProvider::sprint(), tr("Sprints && Backlog"));
    m_planTabs->addTab(kbTab, IconProvider::fmeaWorksheet(), tr("Kanban Board"));
    root->addWidget(m_planTabs, 1);

    loadKanbanVisibleColumns();

    connect(btnCols, &QPushButton::clicked, this, [this, btnCols]() {
        if (m_planTabs && m_planTabs->currentIndex() == 2) {
            showKanbanColumnsMenu(btnCols->mapToGlobal(QPoint(0, btnCols->height())));
        } else if (m_colHelper) {
            m_colHelper->showColumnsMenuUnder(btnCols);
        }
    });
    connect(m_includeSubsCheck, &QCheckBox::toggled, this, &TasksView::refresh);
    connect(m_flatListCheck, &QCheckBox::toggled, this, [this](bool v) {
        AppSettings::setTasksFlatList(v);
        rebuildAllViews();
    });
    connect(m_filterEdit, &QLineEdit::textChanged, this, &TasksView::rebuildAllViews);
    connect(m_filterFieldCombo, &QComboBox::currentIndexChanged, this, &TasksView::rebuildAllViews);
    connect(m_filterBar, &CustomFilterBar::filtersChanged, this, &TasksView::rebuildAllViews);
}

void TasksView::setupSprintsTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);

    auto* spHeader = new QHBoxLayout();
    m_activeSprintCombo = new QComboBox(tab);
    m_activeSprintCombo->setMinimumWidth(240);
    auto* btnNewSp = new QPushButton(tr("+ New Sprint"), tab);
    auto* btnEditSp = new QPushButton(tr("Edit Sprint"), tab);
    m_sprintInfoLabel = new QLabel(tab);
    m_sprintCapBar = new QProgressBar(tab);
    m_sprintCapBar->setMaximumWidth(180);
    m_sprintCapBar->setFormat(tr("%p% planned"));

    spHeader->addWidget(new QLabel(tr("Sprint:"), tab));
    spHeader->addWidget(m_activeSprintCombo);
    spHeader->addWidget(btnNewSp);
    spHeader->addWidget(btnEditSp);
    spHeader->addSpacing(10);
    spHeader->addWidget(m_sprintInfoLabel, 1);
    spHeader->addWidget(m_sprintCapBar);
    lay->addLayout(spHeader);

    auto* split = new QSplitter(Qt::Horizontal, tab);

    auto* leftBox = new QGroupBox(tr("Product Backlog (Unassigned to Sprint)"), split);
    auto* leftLay = new QVBoxLayout(leftBox);
    m_backlogList = new QListWidget(leftBox);
    m_backlogList->setContextMenuPolicy(Qt::CustomContextMenu);
    auto* btnMoveIn = new QPushButton(tr("Assign Selected to Sprint ->"), leftBox);
    leftLay->addWidget(m_backlogList, 1);
    leftLay->addWidget(btnMoveIn);

    auto* rightBox = new QGroupBox(tr("Selected Sprint Backlog"), split);
    auto* rightLay = new QVBoxLayout(rightBox);
    m_sprintItemsList = new QListWidget(rightBox);
    m_sprintItemsList->setContextMenuPolicy(Qt::CustomContextMenu);
    auto* btnMoveOut = new QPushButton(tr("<- Return Selected to Backlog"), rightBox);
    rightLay->addWidget(m_sprintItemsList, 1);
    rightLay->addWidget(btnMoveOut);

    split->addWidget(leftBox);
    split->addWidget(rightBox);
    lay->addWidget(split, 1);

    connect(btnNewSp, &QPushButton::clicked, this, &TasksView::promptNewSprint);
    connect(btnEditSp, &QPushButton::clicked, this, &TasksView::editSelectedSprint);
    connect(m_activeSprintCombo, &QComboBox::currentIndexChanged, this, &TasksView::rebuildSprintsView);

    connect(btnMoveIn, &QPushButton::clicked, this, [this]() {
        if (!m_backlogList->currentItem() || m_activeSprintCombo->currentData().toString().isEmpty()) return;
        assignItemToSprint(m_backlogList->currentItem()->data(Qt::UserRole).toString(),
                           m_activeSprintCombo->currentData().toString());
    });
    connect(btnMoveOut, &QPushButton::clicked, this, [this]() {
        if (!m_sprintItemsList->currentItem()) return;
        assignItemToSprint(m_sprintItemsList->currentItem()->data(Qt::UserRole).toString(), QString());
    });

    auto wireList = [this](QListWidget* list) {
        connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
            if (it) emit requestOpenArtifactEditor(it->data(Qt::UserRole).toString());
        });
        connect(list, &QListWidget::customContextMenuRequested, this, [this, list](const QPoint& pos) {
            if (auto* it = list->itemAt(pos)) {
                showItemContextMenu(it->data(Qt::UserRole).toString(), list->viewport()->mapToGlobal(pos));
            }
        });
    };
    wireList(m_backlogList);
    wireList(m_sprintItemsList);
}

void TasksView::setupTreeTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    auto* connTree = new ConnectedTreeWidget(tab);
    m_tree = connTree;
    m_tree->setIndentation(18);
    m_tree->setColumnCount(11);
    m_tree->setHeaderLabels({
        tr("ID"), tr("Title / Summary"), tr("Type"), tr("Status"), tr("Priority"),
        tr("Sprint"), tr("Owner"), tr("Dependencies"), tr("Due Date"), tr("Project"),
        tr("Tags")
    });
    m_tree->setItemDelegateForColumn(3, new BeveledBadgeDelegate(BadgeMode::Status, m_tree));
    m_tree->setItemDelegateForColumn(4, new BeveledBadgeDelegate(BadgeMode::Priority, m_tree));
    m_tree->setItemDelegateForColumn(10, new TagPillDelegate(m_tree));
    connTree->setHierarchySettingsKey(QStringLiteral("tasks/hierarchy_column"));
    connTree->applySavedHierarchyColumn();
    m_tree->setUniformRowHeights(true);
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSortIndicatorShown(true);
    m_tree->header()->setSortIndicator(-1, Qt::AscendingOrder);
    configureInteractiveHeader(m_tree->header(), 40);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    lay->addWidget(m_tree);

    m_colHelper = new ConfigurableColumnsHelper(m_tree->header(), QStringLiteral("tasks_tree"), {9}, this);
    syncFilterFieldCombo();
    connect(m_colHelper, &ConfigurableColumnsHelper::columnsChanged, this, [this]() {
        syncFilterFieldCombo();
        rebuildAllViews();
    });

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        if (!cur) return;
        m_currentId = cur->text(0);
        emit artifactSelected(m_currentId);
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (item) emit requestOpenArtifactEditor(item->text(0));
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* it = m_tree->itemAt(pos);
        showItemContextMenu(it ? it->text(0) : QString(), m_tree->viewport()->mapToGlobal(pos));
    });
}

void TasksView::setupKanbanTab(QWidget* tab) {
    auto* lay = new QVBoxLayout(tab);
    auto* scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    m_kanbanContainer = new QWidget(scroll);
    scroll->setWidget(m_kanbanContainer);
    lay->addWidget(scroll);
}

void TasksView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    refresh();
}

void TasksView::selectArtifact(const QString& id) {
    m_currentId = id;
    if (m_planTabs) m_planTabs->setCurrentIndex(0);
    auto trySelect = [&]() -> bool {
        const auto matches = m_tree->findItems(id, Qt::MatchExactly | Qt::MatchRecursive, 0);
        if (matches.isEmpty()) return false;
        QTreeWidgetItem* found = matches.first();
        for (QTreeWidgetItem* p = found->parent(); p; p = p->parent()) {
            p->setExpanded(true);
        }
        m_tree->setCurrentItem(found);
        m_tree->scrollToItem(found, QAbstractItemView::PositionAtCenter);
        m_tree->setFocus();
        return true;
    };
    if (!trySelect()) {
        bool changed = false;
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
            rebuildAllViews();
            trySelect();
        }
    }
}

void TasksView::showSprintsTab() {
    m_planTabs->setCurrentIndex(1);
}

void TasksView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_flatListCheck) {
        const QSignalBlocker blocker(m_flatListCheck);
        m_flatListCheck->setChecked(AppSettings::tasksFlatList());
    }
    const bool incSubs = m_includeSubsCheck->isChecked();
    m_items = m_ws->collectWorkItems(m_projectPath, incSubs);
    m_sprints = m_ws->collectSprints(m_projectPath, incSubs);
    m_milestones = m_ws->collectMilestones(m_projectPath, incSubs);

    // Populate Active Sprint selector
    const QString prevActive = m_activeSprintCombo->currentData().toString();
    m_activeSprintCombo->blockSignals(true);
    m_activeSprintCombo->clear();

    QStringList sprintNames;
    for (const auto& sp : m_sprints) {
        const QString lbl = QStringLiteral("%1 [%2] (%3 -> %4)").arg(sp.name, sp.status, sp.startDate, sp.endDate);
        m_activeSprintCombo->addItem(lbl, sp.name);
        sprintNames.append(sp.name);
    }
    // Also include legacy sprint strings from project config if not yet created as Sprint files
    if (const auto* node = m_ws->findProjectNode(m_projectPath)) {
        for (const QString& sName : node->effectiveConfig.sprints) {
            if (!sprintNames.contains(sName)) {
                m_activeSprintCombo->addItem(sName, sName);
            }
        }
    }

    const int aIdx = m_activeSprintCombo->findData(prevActive);
    if (aIdx >= 0) m_activeSprintCombo->setCurrentIndex(aIdx);
    m_activeSprintCombo->blockSignals(false);

    if (m_filterBar) {
        QMap<QString, QStringList> suggestions;
        for (const auto& w : m_items) {
            suggestions[QStringLiteral("id")].append(w.id);
            suggestions[QStringLiteral("summary")].append(w.summary);
            suggestions[QStringLiteral("discipline")].append(w.discipline);
            suggestions[QStringLiteral("subsystem")].append(w.subsystem);
            suggestions[QStringLiteral("sprint")].append(w.sprint);
            suggestions[QStringLiteral("owner")].append(w.owner);
            suggestions[QStringLiteral("project")].append(m_ws->projectDisplayLabel(w.projectPath));
            suggestions[QStringLiteral("storyPoints")].append(QString::number(w.storyPoints));
            suggestions[QStringLiteral("percentComplete")].append(QString::number(w.percentComplete));
        }
        suggestions[QStringLiteral("tags")] =
            TagPillDelegate::combinedTagSuggestions(AppSettings::autoTagConfig(),
                                                    m_ws->collectAllManualTags());
        m_filterBar->setAllFieldSuggestions(suggestions);
    }

    rebuildAllViews();
}

void TasksView::syncFilterFieldCombo() {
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

void TasksView::rebuildAllViews() {
    if (!m_ws || !m_ws->isOpen()) return;
    const QString q = m_filterEdit->text().trimmed().toLower();
    const int colIdx = m_filterFieldCombo ? m_filterFieldCombo->currentData().toInt() : -1;
    const bool showDeps = AppSettings::tasksShowDependencies();
    const bool flatList = AppSettings::tasksFlatList();
    const bool useCustomFilter = m_filterBar && m_filterBar->hasActiveFilters();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();

    auto badgesForWorkItem = [&](const WorkItem& w) -> QList<TagBadge> {
        const auto autoTags = AutoTagEngine::evaluateWorkItem(
            w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id));
        return AutoTagEngine::mergeTags(w.tags, autoTags);
    };

    QSet<QString> suspectIds;
    if (useCustomFilter) {
        for (const auto& sl : m_ws->index().allSuspectLinks()) {
            suspectIds.insert(sl.sourceId);
            suspectIds.insert(sl.targetId);
        }
    }

    auto depsStringFor = [&](const QString& id) -> QString {
        if (!showDeps) return {};
        QStringList deps;
        for (const auto& o : m_ws->index().outgoingLinks(id)) {
            if (o.relation == QLatin1String("blocks")) deps.append(tr("Blocks %1").arg(o.targetId));
        }
        for (const auto& in : m_ws->index().incomingLinks(id)) {
            if (in.relation == QLatin1String("blocks")) deps.append(tr("Blocked by %1").arg(in.sourceId));
        }
        return deps.join(QStringLiteral(", "));
    };

    auto taskColumnText = [&](const WorkItem& w, int col) -> QString {
        switch (col) {
        case 0: return w.id;
        case 1: return w.summary;
        case 2: return workItemTypeDisplayName(w.workItemType);
        case 3: return w.status;
        case 4: return w.priority;
        case 5: return w.sprint;
        case 6: return w.owner;
        case 7: return depsStringFor(w.id);
        case 8: return w.dueDate;
        case 9: return m_ws->projectDisplayLabel(w.projectPath);
        case 10: return AutoTagEngine::toPlainText(badgesForWorkItem(w));
        default: return {};
        }
    };

    QMap<QString, WorkItem> allById;
    for (const auto& w : m_items) allById.insert(w.id, w);

    m_filteredItems.clear();
    QSet<QString> treeIncludedIds;
    for (const auto& w : m_items) {
        if (!q.isEmpty()) {
            bool match = false;
            if (colIdx >= 0) {
                match = taskColumnText(w, colIdx).toLower().contains(q);
            } else {
                for (int c = 0; c < m_tree->columnCount(); ++c) {
                    if (m_tree->isColumnHidden(c)) continue;
                    if (taskColumnText(w, c).toLower().contains(q)) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        if (useCustomFilter) {
            const bool ok = m_filterBar->matches([&](const QString& key) -> QString {
                if (key == QLatin1String("id"))              return w.id;
                if (key == QLatin1String("summary"))         return w.summary;
                if (key == QLatin1String("type"))            return w.workItemType;
                if (key == QLatin1String("status"))          return w.status;
                if (key == QLatin1String("priority"))        return w.priority;
                if (key == QLatin1String("severity"))        return w.severity;
                if (key == QLatin1String("discipline"))      return w.discipline;
                if (key == QLatin1String("subsystem"))       return w.subsystem;
                if (key == QLatin1String("sprint"))          return w.sprint;
                if (key == QLatin1String("owner"))           return w.owner;
                if (key == QLatin1String("project"))         return m_ws->projectDisplayLabel(w.projectPath);
                if (key == QLatin1String("storyPoints"))     return QString::number(w.storyPoints);
                if (key == QLatin1String("percentComplete")) return QString::number(w.percentComplete);
                if (key == QLatin1String("tags"))            return AutoTagEngine::toFilterText(badgesForWorkItem(w));
                if (key == QLatin1String("hasSuspect"))      return suspectIds.contains(w.id) ? QStringLiteral("true") : QStringLiteral("false");
                return {};
            });
            if (!ok) continue;
        }
        m_filteredItems.append(w);
        treeIncludedIds.insert(w.id);
    }

    // Preserve parent work items in Tree mode if any child matches
    QList<WorkItem> treeFiltered;
    if (!flatList && (!q.isEmpty() || useCustomFilter)) {
        const QList<QString> matchedSnapshot = treeIncludedIds.values();
        for (const QString& id : matchedSnapshot) {
            QString cur = allById.value(id).parentId;
            QSet<QString> guard;
            while (!cur.isEmpty() && allById.contains(cur) && !guard.contains(cur)) {
                guard.insert(cur);
                treeIncludedIds.insert(cur);
                cur = allById.value(cur).parentId;
            }
        }
        for (const auto& w : m_items) {
            if (treeIncludedIds.contains(w.id)) {
                treeFiltered.append(w);
            }
        }
    } else {
        treeFiltered = m_filteredItems;
    }

    rebuildTreeView(treeFiltered);
    rebuildSprintsView();
    rebuildKanbanView(m_filteredItems);
}

void TasksView::rebuildSprintsView() {
    m_backlogList->clear();
    m_sprintItemsList->clear();
    const QString activeSpName = m_activeSprintCombo->currentData().toString();

    double capacity = 40.0;
    QString goal;
    for (const auto& sp : m_sprints) {
        if (sp.name == activeSpName) {
            capacity = sp.capacityHours > 0 ? sp.capacityHours : 40.0;
            goal = sp.goal;
            break;
        }
    }

    double plannedHours = 0.0;
    for (const auto& w : m_filteredItems) {
        const QString text = QStringLiteral("[%1] %2 — %3 (%4 | %5h)")
                                 .arg(workItemTypeDisplayName(w.workItemType), w.id, w.summary, w.status)
                                 .arg(w.estimatedHours, 0, 'f', 1);
        if (w.sprint.isEmpty()) {
            auto* it = new QListWidgetItem(IconProvider::workItemType(w.workItemType), text, m_backlogList);
            it->setData(Qt::UserRole, w.id);
            it->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id));
        } else if (w.sprint == activeSpName) {
            auto* it = new QListWidgetItem(IconProvider::workItemType(w.workItemType), text, m_sprintItemsList);
            it->setData(Qt::UserRole, w.id);
            it->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id));
            plannedHours += w.estimatedHours;
        }
    }

    m_sprintInfoLabel->setText(goal.isEmpty()
                                   ? tr("Planned: %1h / %2h").arg(plannedHours, 0, 'f', 1).arg(capacity, 0, 'f', 1)
                                   : tr("Goal: %1  |  %2h / %3h").arg(goal).arg(plannedHours, 0, 'f', 1).arg(capacity, 0, 'f', 1));
    m_sprintCapBar->setValue(std::min(100, static_cast<int>((plannedHours * 100.0) / capacity)));
}

void TasksView::rebuildTreeView(const QList<WorkItem>& filtered) {
    const bool wasSorting = m_tree->isSortingEnabled();
    const bool showDeps = AppSettings::tasksShowDependencies();
    const bool flatList = AppSettings::tasksFlatList();
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    m_tree->setSortingEnabled(false);
    m_tree->setRootIsDecorated(!flatList);
    m_tree->clear();
    QMap<QString, QTreeWidgetItem*> nodeMap;

    for (const auto& w : filtered) {
        QStringList deps;
        if (showDeps) {
            for (const auto& o : m_ws->index().outgoingLinks(w.id)) {
                if (o.relation == QLatin1String("blocks")) deps.append(tr("Blocks %1").arg(o.targetId));
            }
            for (const auto& in : m_ws->index().incomingLinks(w.id)) {
                if (in.relation == QLatin1String("blocks")) deps.append(tr("Blocked by %1").arg(in.sourceId));
            }
        }

        auto* it = new SortableTreeWidgetItem();
        it->setText(0, w.id);
        it->setIcon(0, IconProvider::workItemType(w.workItemType));
        it->setText(1, w.summary);
        it->setText(2, workItemTypeDisplayName(w.workItemType));
        it->setIcon(2, IconProvider::workItemType(w.workItemType));
        it->setText(3, w.status);
        it->setText(4, w.priority);
        it->setText(5, w.sprint);
        it->setText(6, w.owner);
        it->setText(7, deps.join(QStringLiteral(", ")));
        it->setText(8, w.dueDate);
        it->setText(9, m_ws->projectDisplayLabel(w.projectPath));
        const auto autoTags = AutoTagEngine::evaluateWorkItem(
            w, tagCfg, linkSummary.linkedIds.contains(w.id), linkSummary.suspectIds.contains(w.id));
        TagPillDelegate::setBadges(it, 10, AutoTagEngine::mergeTags(w.tags, autoTags));
        const QString hover = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id);
        it->setToolTip(0, hover);
        it->setToolTip(1, hover);
        nodeMap.insert(w.id, it);
    }

    for (const auto& w : filtered) {
        auto* it = nodeMap.value(w.id);
        if (!flatList && !w.parentId.isEmpty() && nodeMap.contains(w.parentId) && w.parentId != w.id) {
            nodeMap.value(w.parentId)->addChild(it);
        } else {
            m_tree->addTopLevelItem(it);
        }
    }
    if (AppSettings::tasksBoldParents()) {
        const QFont bf = AppSettings::makeBoldFont(m_tree->font());
        for (const auto& w : filtered) {
            auto* it = nodeMap.value(w.id);
            if (!it) continue;
            if (w.workItemType == QLatin1String("Epic") ||
                w.workItemType == QLatin1String("PortfolioEpic") ||
                w.workItemType == QLatin1String("Feature") ||
                w.workItemType == QLatin1String("Capability") ||
                it->childCount() > 0) {
                it->setFont(0, bf);
                it->setFont(1, bf);
            }
        }
    }
    m_tree->expandAll();
    m_tree->setSortingEnabled(wasSorting);
    if (m_colHelper && m_colHelper->hasSavedWidths()) {
        m_colHelper->applySavedWidths();
    } else {
        auto doFit = [&]() {
            fitInteractiveTreeColumns(m_tree, 1, 260);
        };
        if (m_colHelper) m_colHelper->runWithoutSaving(doFit);
        else doFit();
    }
}

void TasksView::loadKanbanVisibleColumns() {
    static const QStringList kDefaultKanbanCols = {
        QStringLiteral("New"), QStringLiteral("Ready"), QStringLiteral("InProgress"),
        QStringLiteral("InReview"), QStringLiteral("Blocked"), QStringLiteral("Closed")
    };
    const QStringList saved = AppSettings::store().value(QStringLiteral("kanban/visible_columns")).toStringList();
    m_kanbanVisibleCols = saved.isEmpty() ? kDefaultKanbanCols : saved;
}

void TasksView::saveKanbanVisibleColumns() const {
    AppSettings::store().setValue(QStringLiteral("kanban/visible_columns"), m_kanbanVisibleCols);
}

void TasksView::showKanbanColumnsMenu(const QPoint& globalPos) {
    static const QStringList kAllKanbanStatuses = {
        QStringLiteral("New"), QStringLiteral("Triaged"), QStringLiteral("Ready"),
        QStringLiteral("InProgress"), QStringLiteral("InReview"), QStringLiteral("Blocked"),
        QStringLiteral("Resolved"), QStringLiteral("Verified"), QStringLiteral("Closed"),
        QStringLiteral("Deferred")
    };
    QMenu menu(this);
    for (const QString& st : kAllKanbanStatuses) {
        auto* act = menu.addAction(st);
        act->setCheckable(true);
        act->setChecked(m_kanbanVisibleCols.contains(st));
        connect(act, &QAction::toggled, this, [this, st](bool checked) {
            if (checked) {
                if (!m_kanbanVisibleCols.contains(st)) {
                    // Keep canonical workflow order
                    QStringList ordered;
                    for (const QString& s : kAllKanbanStatuses) {
                        if (m_kanbanVisibleCols.contains(s) || s == st) ordered.append(s);
                    }
                    m_kanbanVisibleCols = ordered;
                }
            } else if (m_kanbanVisibleCols.size() > 1) {
                m_kanbanVisibleCols.removeAll(st);
            }
            saveKanbanVisibleColumns();
            rebuildKanbanView(m_filteredItems);
        });
    }
    menu.addSeparator();
    menu.addAction(tr("Show All Columns"), this, [this]() {
        m_kanbanVisibleCols = kAllKanbanStatuses;
        saveKanbanVisibleColumns();
        rebuildKanbanView(m_filteredItems);
    });
    menu.addAction(tr("Reset Default Columns"), this, [this]() {
        m_kanbanVisibleCols = {
            QStringLiteral("New"), QStringLiteral("Ready"), QStringLiteral("InProgress"),
            QStringLiteral("InReview"), QStringLiteral("Blocked"), QStringLiteral("Closed")
        };
        saveKanbanVisibleColumns();
        rebuildKanbanView(m_filteredItems);
    });
    menu.exec(globalPos);
}

void TasksView::rebuildKanbanView(const QList<WorkItem>& filtered) {
    if (m_kanbanContainer->layout()) {
        QLayoutItem* child;
        while ((child = m_kanbanContainer->layout()->takeAt(0)) != nullptr) {
            delete child->widget();
            delete child;
        }
        delete m_kanbanContainer->layout();
    }

    const bool showFooter = AppSettings::kanbanShowFooter();
    auto* kLay = new QHBoxLayout(m_kanbanContainer);
    kLay->setContentsMargins(4, 4, 4, 4);
    kLay->setSpacing(6);

    const QStringList cols = m_kanbanVisibleCols.isEmpty()
        ? QStringList{QStringLiteral("New"), QStringLiteral("Ready"), QStringLiteral("InProgress"),
                      QStringLiteral("InReview"), QStringLiteral("Blocked"), QStringLiteral("Closed")}
        : m_kanbanVisibleCols;

    for (const QString& colSt : cols) {
        QList<WorkItem> colItems;
        for (const auto& w : filtered) if (w.status == colSt) colItems.append(w);

        auto* box = new QGroupBox(QStringLiteral("%1 (%2)").arg(colSt).arg(colItems.size()), m_kanbanContainer);
        box->setMinimumWidth(140);
        auto* bLay = new QVBoxLayout(box);
        bLay->setContentsMargins(4, 6, 4, 4);
        auto* list = new QListWidget(box);
        list->setItemDelegate(new KanbanCardDelegate(list));
        list->setFrameShape(QFrame::NoFrame);
        list->setAutoFillBackground(true);
        QPalette lpal = list->palette();
        lpal.setColor(QPalette::Base, palette().window().color());
        list->setPalette(lpal);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setResizeMode(QListView::Adjust);
        list->setWordWrap(true);
        list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list->setContextMenuPolicy(Qt::CustomContextMenu);
        for (const auto& w : colItems) {
            QStringList footerParts;
            if (showFooter) {
                if (!w.owner.isEmpty()) footerParts.append(w.owner);
                if (!w.sprint.isEmpty()) footerParts.append(w.sprint);
                if (!w.dueDate.isEmpty()) footerParts.append(w.dueDate);
                if (w.estimatedHours > 0.0) footerParts.append(QStringLiteral("%1h").arg(w.estimatedHours, 0, 'f', 1));
            }

            auto* li = new QListWidgetItem(list);
            li->setIcon(IconProvider::workItemType(w.workItemType));
            li->setData(kRoleCardId, w.id);
            li->setData(kRoleCardSummary, w.summary);
            li->setData(kRoleCardPriority, w.priority);
            li->setData(kRoleCardFooter, showFooter ? footerParts.join(QStringLiteral(" • ")) : QString());
            li->setData(kRoleCardType, w.workItemType);
            li->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id));
        }
        connect(list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* cur, QListWidgetItem*) {
            if (cur) emit artifactSelected(cur->data(kRoleCardId).toString());
        });
        connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
            if (it) emit requestOpenArtifactEditor(it->data(kRoleCardId).toString());
        });
        connect(list, &QListWidget::customContextMenuRequested, this, [this, list](const QPoint& pos) {
            if (auto* it = list->itemAt(pos)) {
                showItemContextMenu(it->data(kRoleCardId).toString(), list->viewport()->mapToGlobal(pos));
            }
        });
        bLay->addWidget(list);
        kLay->addWidget(box, 1);
    }
}

void TasksView::showItemContextMenu(const QString& id, const QPoint& globalPos) {
    QMenu menu(this);
    if (!id.isEmpty()) {
        menu.addAction(tr("Open Full Editor"), this, [this, id]() { emit requestOpenArtifactEditor(id); });
        menu.addAction(tr("Add Child Work Item..."), this, [this, id]() { promptNewWorkItem(id); });
        menu.addSeparator();

        auto* spMenu = menu.addMenu(tr("Assign to Sprint"));
        spMenu->addAction(tr("(Backlog / None)"), this, [this, id]() { assignItemToSprint(id, QString()); });
        for (const auto& sp : m_sprints) {
            spMenu->addAction(sp.name, this, [this, id, name = sp.name]() { assignItemToSprint(id, name); });
        }

        auto* stMenu = menu.addMenu(tr("Change Status"));
        for (const QString& st : {QStringLiteral("New"), QStringLiteral("Ready"), QStringLiteral("InProgress"),
                                  QStringLiteral("InReview"), QStringLiteral("Blocked"), QStringLiteral("Resolved"), QStringLiteral("Closed")}) {
            stMenu->addAction(st, this, [this, id, st]() { changeItemStatus(id, st); });
        }
        menu.addSeparator();
        menu.addAction(tr("Delete"), this, [this, id]() { deleteWorkItemById(id); });
    } else {
        menu.addAction(tr("New Work Item..."), this, [this]() { promptNewWorkItem(); });
        menu.addAction(tr("New Sprint..."), this, &TasksView::promptNewSprint);
    }
    menu.addSeparator();
    menu.addAction(tr("Configure Columns..."), this, [this, globalPos]() {
        if (m_planTabs && m_planTabs->currentIndex() == 2) {
            showKanbanColumnsMenu(globalPos);
        } else if (m_colHelper) {
            m_colHelper->showColumnsMenu(globalPos);
        }
    });
    menu.exec(globalPos);
}

void TasksView::assignItemToSprint(const QString& id, const QString& sprintName) {
    if (auto w = m_ws->findWorkItemById(id)) {
        w->sprint = sprintName;
        m_ws->saveWorkItem(w->projectPath, *w);
        refresh();
    }
}

void TasksView::changeItemStatus(const QString& id, const QString& status) {
    if (auto w = m_ws->findWorkItemById(id)) {
        w->status = status;
        m_ws->saveWorkItem(w->projectPath, *w);
        refresh();
    }
}

void TasksView::promptNewSprint() {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Create New Sprint"));
    auto* form = new QFormLayout(&dlg);
    auto* nameEdit = new QLineEdit(QStringLiteral("Sprint-%1").arg(m_sprints.size() + 1, 2, 10, QLatin1Char('0')), &dlg);
    auto* goalEdit = new QLineEdit(&dlg);
    goalEdit->setPlaceholderText(tr("Sprint objective / deliverable"));
    auto* startEdit = new QLineEdit(QDate::currentDate().toString(Qt::ISODate), &dlg);
    auto* endEdit = new QLineEdit(QDate::currentDate().addDays(14).toString(Qt::ISODate), &dlg);
    auto* capSpin = new QDoubleSpinBox(&dlg); capSpin->setRange(1, 5000); capSpin->setValue(40.0); capSpin->setSuffix(tr(" h"));
    auto* stCombo = new QComboBox(&dlg); stCombo->addItems({QStringLiteral("Active"), QStringLiteral("Planned"), QStringLiteral("Closed")});

    form->addRow(tr("Sprint Name *:"), nameEdit);
    form->addRow(tr("Goal:"), goalEdit);
    form->addRow(tr("Start Date *:"), startEdit);
    form->addRow(tr("End Date *:"), endEdit);
    form->addRow(tr("Team Capacity:"), capSpin);
    form->addRow(tr("Status:"), stCombo);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (nameEdit->text().trimmed().isEmpty()) return;
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const auto* node = m_ws->findProjectNode(m_projectPath);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");
    Sprint sp;
    sp.id = m_ws->repo().nextArtifactId(m_projectPath, prefix, QStringLiteral("SPRINT"), QStringLiteral("sprints"));
    sp.name = nameEdit->text().trimmed();
    sp.goal = goalEdit->text().trimmed();
    sp.startDate = startEdit->text().trimmed();
    sp.endDate = endEdit->text().trimmed();
    sp.capacityHours = capSpin->value();
    sp.status = stCombo->currentText();
    m_ws->saveSprint(m_projectPath, sp);
    refresh();
}

void TasksView::editSelectedSprint() {
    const QString spName = m_activeSprintCombo->currentData().toString();
    for (auto sp : m_sprints) {
        if (sp.name == spName) {
            QDialog dlg(this);
            dlg.setWindowTitle(tr("Edit Sprint %1").arg(sp.id));
            auto* form = new QFormLayout(&dlg);
            auto* nameEdit = new QLineEdit(sp.name, &dlg);
            auto* goalEdit = new QLineEdit(sp.goal, &dlg);
            auto* startEdit = new QLineEdit(sp.startDate, &dlg);
            auto* endEdit = new QLineEdit(sp.endDate, &dlg);
            auto* capSpin = new QDoubleSpinBox(&dlg); capSpin->setRange(1, 5000); capSpin->setValue(sp.capacityHours); capSpin->setSuffix(tr(" h"));
            auto* stCombo = new QComboBox(&dlg); stCombo->addItems({QStringLiteral("Planned"), QStringLiteral("Active"), QStringLiteral("Closed")});
            stCombo->setCurrentText(sp.status);

            form->addRow(tr("Sprint Name *:"), nameEdit);
            form->addRow(tr("Goal:"), goalEdit);
            form->addRow(tr("Start Date:"), startEdit);
            form->addRow(tr("End Date:"), endEdit);
            form->addRow(tr("Capacity:"), capSpin);
            form->addRow(tr("Status:"), stCombo);

            auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
            form->addRow(btns);
            connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
            connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
            if (dlg.exec() == QDialog::Accepted) {
                sp.name = nameEdit->text().trimmed();
                sp.goal = goalEdit->text().trimmed();
                sp.startDate = startEdit->text().trimmed();
                sp.endDate = endEdit->text().trimmed();
                sp.capacityHours = capSpin->value();
                sp.status = stCombo->currentText();
                m_ws->saveSprint(sp.projectPath, sp);
                refresh();
            }
            return;
        }
    }
}

void TasksView::promptNewWorkItem(const QString& defaultParentId, const QString& defaultSprint) {
    if (!m_ws || !m_ws->isOpen()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Work Item"));
    dlg.resize(560, 400);
    auto* form = new QFormLayout(&dlg);

    auto* projCombo = new QComboBox(&dlg);
    for (const QString& p : m_ws->collectProjectAndSubprojectPaths(QString(), true)) {
        projCombo->addItem(m_ws->projectDisplayLabel(p), p);
    }
    const int pIdx = projCombo->findData(m_projectPath);
    if (pIdx >= 0) projCombo->setCurrentIndex(pIdx);

    auto* typeCombo = new QComboBox(&dlg);
    for (const QString& code : safeWorkItemTypes()) {
        typeCombo->addItem(IconProvider::workItemType(code), workItemTypeDisplayName(code), code);
    }
    typeCombo->setCurrentIndex(3); // Task

    auto* guidanceLbl = new QLabel(&dlg);
    guidanceLbl->setWordWrap(true);
    guidanceLbl->setForegroundRole(QPalette::PlaceholderText);
    QFont gf = guidanceLbl->font();
    gf.setPointSizeF(std::max(8.0, gf.pointSizeF() - 0.5));
    guidanceLbl->setFont(gf);

    auto* summaryEdit = new QLineEdit(&dlg);

    auto* parentCombo = new QComboBox(&dlg);
    parentCombo->setEditable(true);
    const auto allItems = m_ws->collectWorkItems(QString(), true);

    // Type-specific creation inputs
    auto* sponsorEdit = new QLineEdit(&dlg);
    sponsorEdit->setPlaceholderText(tr("Executive sponsor or program lead"));
    auto* businessCaseEdit = new QLineEdit(&dlg);
    businessCaseEdit->setPlaceholderText(tr("Core value hypothesis or strategic business driver"));

    auto* benefitEdit = new QLineEdit(&dlg);
    benefitEdit->setPlaceholderText(tr("Measurable benefit delivered by this feature"));
    auto* targetRelEdit = new QLineEdit(&dlg);
    targetRelEdit->setPlaceholderText(tr("e.g., Release v2.0 / Proto Batch 2"));

    auto* userRoleEdit = new QLineEdit(&dlg);
    userRoleEdit->setPlaceholderText(tr("e.g., Controls Engineer, Driver, QA Technician"));
    auto* pointsSpin = new QSpinBox(&dlg);
    pointsSpin->setRange(0, 100);

    auto* activityCombo = new QComboBox(&dlg);
    activityCombo->setEditable(true);
    activityCombo->addItems(workItemActivityTypes());
    auto* deliverableEdit = new QLineEdit(&dlg);
    deliverableEdit->setPlaceholderText(tr("e.g., CAD Rev B, Schematic PDF, Bench Report"));
    auto* estHoursSpin = new QDoubleSpinBox(&dlg);
    estHoursSpin->setRange(0, 2000);
    estHoursSpin->setSuffix(tr(" h"));

    auto* severityCombo = new QComboBox(&dlg);
    severityCombo->addItems(workItemSeverities());
    severityCombo->setCurrentText(QStringLiteral("Major"));
    auto* foundInEdit = new QLineEdit(&dlg);
    foundInEdit->setPlaceholderText(tr("Build version or HW revision where defect occurred"));
    auto* detPhaseCombo = new QComboBox(&dlg);
    detPhaseCombo->setEditable(true);
    detPhaseCombo->addItems(workItemDetectionPhases());

    auto* changeClassCombo = new QComboBox(&dlg);
    changeClassCombo->addItems(workItemChangeClasses());
    auto* changeUrgCombo = new QComboBox(&dlg);
    changeUrgCombo->addItems(workItemChangeUrgencies());
    changeUrgCombo->setCurrentText(QStringLiteral("Standard (Planned Release)"));
    auto* affectedBlEdit = new QLineEdit(&dlg);
    affectedBlEdit->setPlaceholderText(tr("e.g., BL-CDR-2026 / PCB Rev B / FW v1.2"));

    form->addRow(tr("Project *:"), projCombo);
    form->addRow(tr("Work Item Type *:"), typeCombo);
    form->addRow(QString(), guidanceLbl);
    form->addRow(tr("Summary *:"), summaryEdit);
    form->addRow(tr("Parent Item:"), parentCombo);
    form->addRow(tr("Executive Sponsor:"), sponsorEdit);
    form->addRow(tr("Business Case:"), businessCaseEdit);
    form->addRow(tr("Benefit Hypothesis:"), benefitEdit);
    form->addRow(tr("Target Release:"), targetRelEdit);
    form->addRow(tr("As a (Role / Persona):"), userRoleEdit);
    form->addRow(tr("Story Points:"), pointsSpin);
    form->addRow(tr("Activity Type:"), activityCombo);
    form->addRow(tr("Expected Deliverable:"), deliverableEdit);
    form->addRow(tr("Estimated Effort:"), estHoursSpin);
    form->addRow(tr("Impact Severity *:"), severityCombo);
    form->addRow(tr("Observed in Build/Rev:"), foundInEdit);
    form->addRow(tr("Detection Phase:"), detPhaseCombo);
    form->addRow(tr("Change Class *:"), changeClassCombo);
    form->addRow(tr("Change Urgency:"), changeUrgCombo);
    form->addRow(tr("Affected Baseline / Rev:"), affectedBlEdit);

    auto adaptDialogForType = [&]() {
        const QString t = normalizeWorkItemType(typeCombo->currentData().toString());
        const WorkItemTypeProfile prof = workItemProfile(t);
        const bool isEpic = (t == QLatin1String("Epic"));
        const bool isFeature = (t == QLatin1String("Feature"));
        const bool isStory = (t == QLatin1String("Story"));
        const bool isTask = (t == QLatin1String("Task"));
        const bool isDefect = (t == QLatin1String("Defect"));
        const bool isCr = (t == QLatin1String("ChangeRequest"));

        dlg.setWindowTitle(tr("New %1").arg(prof.displayName));
        guidanceLbl->setText(prof.guidance);
        if (auto* lbl = qobject_cast<QLabel*>(form->labelForField(summaryEdit))) lbl->setText(prof.summaryLabel);
        summaryEdit->setPlaceholderText(prof.summaryPlaceholder);
        if (auto* lbl = qobject_cast<QLabel*>(form->labelForField(parentCombo))) lbl->setText(prof.parentLabel);

        const QString curParent = parentCombo->currentData().isValid() && !parentCombo->currentData().toString().isEmpty()
            ? parentCombo->currentData().toString()
            : (parentCombo->currentText().isEmpty() ? defaultParentId : parentCombo->currentText().section(QStringLiteral(" — "), 0, 0).trimmed());
        parentCombo->clear();
        parentCombo->addItem(QString());
        // Preferred parent types first, then remaining items
        for (const auto& item : allItems) {
            if (prof.preferredParentTypes.contains(normalizeWorkItemType(item.workItemType))) {
                parentCombo->addItem(QStringLiteral("%1 — %2 [%3]").arg(item.id, item.summary, workItemTypeDisplayName(item.workItemType)), item.id);
            }
        }
        for (const auto& item : allItems) {
            if (!prof.preferredParentTypes.contains(normalizeWorkItemType(item.workItemType))) {
                parentCombo->addItem(QStringLiteral("%1 — %2 [%3]").arg(item.id, item.summary, workItemTypeDisplayName(item.workItemType)), item.id);
            }
        }
        const int idx = parentCombo->findData(curParent);
        if (idx >= 0) parentCombo->setCurrentIndex(idx);
        else parentCombo->setCurrentText(curParent);

        form->setRowVisible(sponsorEdit, isEpic);
        form->setRowVisible(businessCaseEdit, isEpic);
        form->setRowVisible(benefitEdit, isFeature);
        form->setRowVisible(targetRelEdit, isEpic || isFeature);
        form->setRowVisible(userRoleEdit, isStory);
        form->setRowVisible(pointsSpin, isStory || isFeature);
        form->setRowVisible(activityCombo, isTask);
        form->setRowVisible(deliverableEdit, isTask);
        form->setRowVisible(estHoursSpin, isTask);
        form->setRowVisible(severityCombo, isDefect);
        form->setRowVisible(foundInEdit, isDefect);
        form->setRowVisible(detPhaseCombo, isDefect);
        form->setRowVisible(changeClassCombo, isCr);
        form->setRowVisible(changeUrgCombo, isCr);
        form->setRowVisible(affectedBlEdit, isCr);
    };
    connect(typeCombo, &QComboBox::currentIndexChanged, &dlg, adaptDialogForType);
    adaptDialogForType();

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (summaryEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Required Field"), tr("Summary is required."));
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    const QString targetProj = projCombo->currentData().toString();
    const QString type = typeCombo->currentData().toString();
    const WorkItemTypeProfile prof = workItemProfile(type);
    const auto* node = m_ws->findProjectNode(targetProj);
    const QString prefix = node ? node->effectiveConfig.prefix : QStringLiteral("SYS");

    WorkItem w;
    w.id = m_ws->repo().nextArtifactId(targetProj, prefix, prof.idCode, QStringLiteral("tasks"));
    w.workItemType = type;
    w.summary = summaryEdit->text().trimmed();
    w.parentId = parentCombo->currentData().isValid() && !parentCombo->currentData().toString().isEmpty()
        ? parentCombo->currentData().toString()
        : parentCombo->currentText().section(QStringLiteral(" — "), 0, 0).trimmed();
    w.startDate = QDate::currentDate().toString(Qt::ISODate);
    w.dueDate = QDate::currentDate().addDays(7).toString(Qt::ISODate);

    if (type == QLatin1String("Epic")) {
        w.status = QStringLiteral("Funnel");
        w.sponsor = sponsorEdit->text().trimmed();
        w.businessCase = businessCaseEdit->text().trimmed();
        w.targetRelease = targetRelEdit->text().trimmed();
    } else if (type == QLatin1String("Feature")) {
        w.benefitHypothesis = benefitEdit->text().trimmed();
        w.targetRelease = targetRelEdit->text().trimmed();
        w.storyPoints = pointsSpin->value();
    } else if (type == QLatin1String("Story")) {
        w.sprint = defaultSprint;
        w.userRole = userRoleEdit->text().trimmed();
        w.storyPoints = pointsSpin->value();
    } else if (type == QLatin1String("Task")) {
        w.sprint = defaultSprint;
        w.activityType = activityCombo->currentText().trimmed();
        w.deliverable = deliverableEdit->text().trimmed();
        w.estimatedHours = estHoursSpin->value();
        w.remainingHours = estHoursSpin->value();
    } else if (type == QLatin1String("Defect")) {
        w.sprint = defaultSprint;
        w.severity = severityCombo->currentText();
        w.foundIn = foundInEdit->text().trimmed();
        w.detectionPhase = detPhaseCombo->currentText().trimmed();
        w.reproducibility = QStringLiteral("Always (100%)");
    } else if (type == QLatin1String("ChangeRequest")) {
        w.status = QStringLiteral("Submitted");
        w.changeClass = changeClassCombo->currentText().trimmed();
        w.changeUrgency = changeUrgCombo->currentText().trimmed();
        w.affectedBaseline = affectedBlEdit->text().trimmed();
        w.ccbDecision = QStringLiteral("Pending Review");
    }

    m_ws->saveWorkItem(targetProj, w);
    refresh();
    selectArtifact(w.id);
    emit requestOpenNewArtifactEditor(w.id);
}

void TasksView::deleteWorkItemById(const QString& id) {
    if (!m_ws || id.isEmpty()) return;
    const auto w = m_ws->findWorkItemById(id);
    if (!w) return;
    if (QMessageBox::question(this, tr("Delete Work Item"), tr("Delete %1 (%2)?").arg(w->id, w->summary)) != QMessageBox::Yes) return;
    m_ws->deleteWorkItem(w->projectPath, w->id);
    refresh();
}

} // namespace plm
