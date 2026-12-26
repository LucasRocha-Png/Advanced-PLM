#include "ui/views/DashboardView.h"
#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SortableItems.h"
#include "ui/common/TableStyleHelper.h"

#include <QApplication>
#include <QComboBox>
#include <QDate>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QShowEvent>
#include <QSplitter>
#include <QStyle>
#include <QStyleOptionProgressBar>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace plm {

namespace {

constexpr int kRoleArtifactId   = Qt::UserRole;
constexpr int kRoleSecondaryId  = Qt::UserRole + 1;
constexpr int kRoleProgressPct  = Qt::UserRole + 10;
constexpr int kRoleProgressText = Qt::UserRole + 11;

// Native-harmonious semantic accent colors for the thin 4px KPI indicator bar
const QColor kAccentBlue(43, 108, 176);
const QColor kAccentGreen(46, 125, 50);
const QColor kAccentAmber(198, 124, 0);
const QColor kAccentRed(198, 40, 40);
const QColor kAccentSlate(84, 110, 122);

// Established soft semantic cell tints matching TasksView / TestsView / FmeaView
const QColor kCellRed(255, 179, 179);
const QColor kCellOrange(255, 204, 153);
const QColor kCellAmber(255, 224, 130);
const QColor kCellGreen(200, 230, 201);
const QColor kCellBlue(187, 222, 251);

bool isWorkItemDone(const QString& status) {
    return status == QLatin1String("Resolved") ||
           status == QLatin1String("Verified") ||
           status == QLatin1String("Closed");
}

int priorityRank(const QString& prio) {
    if (prio.startsWith(QLatin1String("P1"))) return 1;
    if (prio.startsWith(QLatin1String("P2"))) return 2;
    if (prio.startsWith(QLatin1String("P3"))) return 3;
    if (prio.startsWith(QLatin1String("P4"))) return 4;
    return 9;
}

int statusUrgencyRank(const QString& status) {
    if (status == QLatin1String("Blocked"))    return 1;
    if (status == QLatin1String("InProgress")) return 2;
    if (status == QLatin1String("InReview"))   return 3;
    if (status == QLatin1String("Ready"))      return 4;
    if (status == QLatin1String("Triaged"))    return 5;
    if (status == QLatin1String("New"))        return 6;
    if (status == QLatin1String("Deferred"))   return 7;
    if (status == QLatin1String("Resolved"))   return 8;
    if (status == QLatin1String("Verified"))   return 9;
    if (status == QLatin1String("Closed"))     return 10;
    return 11;
}

QColor priorityBgColor(const QString& prio) {
    if (prio.startsWith(QLatin1String("P1"))) return kCellRed;
    if (prio.startsWith(QLatin1String("P2"))) return kCellOrange;
    if (prio.startsWith(QLatin1String("P3"))) return kCellAmber;
    if (prio.startsWith(QLatin1String("P4"))) return kCellGreen;
    return {};
}

QColor workStatusBgColor(const QString& status) {
    if (status == QLatin1String("Blocked")) return kCellRed;
    if (status == QLatin1String("InProgress")) return kCellBlue;
    if (status == QLatin1String("InReview")) return kCellAmber;
    if (isWorkItemDone(status)) return kCellGreen;
    return {};
}

QColor milestoneStatusBgColor(const QString& status) {
    if (status == QLatin1String("Missed")) return kCellRed;
    if (status == QLatin1String("AtRisk")) return kCellOrange;
    if (status == QLatin1String("Active")) return kCellBlue;
    if (status == QLatin1String("Completed")) return kCellGreen;
    return {};
}

QColor fmeaApBgColor(const QString& ap) {
    if (ap == QLatin1String("High")) return kCellRed;
    if (ap == QLatin1String("Medium")) return kCellAmber;
    if (ap == QLatin1String("Low")) return kCellGreen;
    return {};
}

QColor fmeaActionStatusBgColor(const QString& st) {
    if (st == QLatin1String("Verified") || st == QLatin1String("Completed")) return kCellGreen;
    if (st == QLatin1String("InProgress")) return kCellBlue;
    if (st == QLatin1String("Open")) return kCellAmber;
    return {};
}

void applyCellTint(QTableWidgetItem* item, const QColor& bg) {
    if (!item || !bg.isValid()) return;
    item->setBackground(bg);
    item->setForeground(Qt::black);
}

bool isOverdueIsoDate(const QString& isoDate) {
    if (isoDate.trimmed().isEmpty()) return false;
    const QDate d = QDate::fromString(isoDate.left(10), Qt::ISODate);
    return d.isValid() && d < QDate::currentDate();
}

// Draws a genuine native OS QProgressBar inside QTableWidget cells via QStyle::CE_ProgressBar
class NativeProgressBarDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const QVariant pctVar = index.data(kRoleProgressPct);
        if (!pctVar.isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        // Paint standard cell background/selection first
        QStyleOptionViewItem bgOpt(option);
        initStyleOption(&bgOpt, index);
        bgOpt.text.clear();
        QStyle* style = option.widget ? option.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &bgOpt, painter, option.widget);

        const int pct = std::clamp(pctVar.toInt(), 0, 100);
        const QString label = index.data(kRoleProgressText).toString();

        QStyleOptionProgressBar pbOpt;
        pbOpt.state = QStyle::State_Enabled | QStyle::State_Horizontal;
        pbOpt.direction = option.direction;
        pbOpt.rect = option.rect.adjusted(4, 3, -4, -3);
        pbOpt.fontMetrics = option.fontMetrics;
        pbOpt.palette = option.palette;
        pbOpt.minimum = 0;
        pbOpt.maximum = 100;
        pbOpt.progress = pct;
        pbOpt.text = label.isEmpty() ? QStringLiteral("%1%").arg(pct) : label;
        pbOpt.textVisible = true;
        pbOpt.textAlignment = Qt::AlignCenter;

        style->drawControl(QStyle::CE_ProgressBar, &pbOpt, painter, option.widget);
    }
};

// Native clickable QFrame KPI tile (zero QSS overrides; respects OS light/dark/classic palettes)
class ClickableKpiFrame : public QFrame {
public:
    explicit ClickableKpiFrame(QWidget* parent = nullptr)
        : QFrame(parent) {
        setFrameShape(QFrame::StyledPanel);
        setFrameShadow(QFrame::Sunken);
        setBackgroundRole(QPalette::Base);
        setAutoFillBackground(true);
        setCursor(Qt::PointingHandCursor);
    }

    std::function<void()> onClick;

    QSize minimumSizeHint() const override {
        return QSize(120, QFrame::minimumSizeHint().height());
    }
    QSize sizeHint() const override {
        return QSize(200, QFrame::sizeHint().height());
    }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && rect().contains(event->pos()) && onClick) {
            onClick();
            event->accept();
            return;
        }
        QFrame::mouseReleaseEvent(event);
    }
};

void setAccentStripColor(QFrame* strip, const QColor& color) {
    if (!strip) return;
    QPalette pal = strip->palette();
    pal.setColor(QPalette::Window, color);
    strip->setPalette(pal);
    strip->setAutoFillBackground(true);
}

void setSingleEmptyRow(QTableWidget* table, const QString& message) {
    table->setSortingEnabled(false);
    table->clearSpans();
    table->setRowCount(1);
    auto* item = new QTableWidgetItem(message);
    item->setFlags(Qt::ItemIsEnabled);
    item->setForeground(table->palette().color(QPalette::PlaceholderText));
    item->setTextAlignment(Qt::AlignCenter);
    table->setItem(0, 0, item);
    if (table->columnCount() > 1) {
        table->setSpan(0, 0, 1, table->columnCount());
    }
}

void configureDashboardTable(QTableWidget* table, const QStringList& headers) {
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    styleCompactTable(table);
    configureInteractiveHeader(table->horizontalHeader(), 38);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setWordWrap(false);
    table->setTextElideMode(Qt::ElideRight);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    table->horizontalHeader()->setHighlightSections(false);
}

} // namespace

struct DashboardView::KpiCard {
    ClickableKpiFrame* frame = nullptr;
    QFrame* accentStrip = nullptr;
    QLabel* titleLabel = nullptr;
    QLabel* valueLabel = nullptr;
    QLabel* unitLabel = nullptr;
    QProgressBar* progressBar = nullptr;
    QLabel* detailLabel = nullptr;
    QToolButton* navBtn = nullptr;

    void setData(const QString& value,
                 const QString& unit,
                 int progressPct,
                 const QString& detail,
                 const QColor& accent,
                 const QString& tooltip = {}) {
        valueLabel->setText(value);
        unitLabel->setText(unit);
        unitLabel->setVisible(!unit.isEmpty());
        progressBar->setValue(std::clamp(progressPct, 0, 100));
        detailLabel->setText(detail);
        setAccentStripColor(accentStrip, accent);
        if (!tooltip.isEmpty()) {
            frame->setToolTip(tooltip);
        }
    }
};

std::unique_ptr<DashboardView::KpiCard> DashboardView::createKpiCard(const QIcon& icon,
                                                                      const QString& title,
                                                                      const QString& tooltip,
                                                                      QWidget* parent) {
    auto card = std::make_unique<KpiCard>();
    card->frame = new ClickableKpiFrame(parent);
    card->frame->setToolTip(tooltip);
    card->frame->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    card->frame->setMinimumWidth(140);

    auto* outer = new QHBoxLayout(card->frame);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    card->accentStrip = new QFrame(card->frame);
    card->accentStrip->setFixedWidth(5);
    card->accentStrip->setFrameShape(QFrame::NoFrame);
    setAccentStripColor(card->accentStrip, kAccentSlate);
    outer->addWidget(card->accentStrip);

    auto* body = new QVBoxLayout();
    body->setContentsMargins(10, 7, 9, 7);
    body->setSpacing(4);

    // Top row: Icon + Title + small native jump arrow
    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(5);

    auto* icLbl = new QLabel(card->frame);
    icLbl->setPixmap(icon.pixmap(15, 15));
    icLbl->setFixedSize(16, 16);
    topRow->addWidget(icLbl);

    card->titleLabel = new QLabel(title, card->frame);
    QFont titleFont = AppSettings::makeBoldFont(card->titleLabel->font());
    if (titleFont.pointSizeF() > 8.5) titleFont.setPointSizeF(titleFont.pointSizeF() - 0.5);
    card->titleLabel->setFont(titleFont);
    card->titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    topRow->addWidget(card->titleLabel, 1);

    card->navBtn = new QToolButton(card->frame);
    card->navBtn->setAutoRaise(true);
    card->navBtn->setArrowType(Qt::RightArrow);
    card->navBtn->setFixedSize(18, 18);
    card->navBtn->setToolTip(tooltip);
    card->navBtn->setCursor(Qt::PointingHandCursor);
    topRow->addWidget(card->navBtn);
    body->addLayout(topRow);

    // Middle row: Big bold value + inline unit/suffix
    auto* valRow = new QHBoxLayout();
    valRow->setContentsMargins(0, 1, 0, 1);
    valRow->setSpacing(5);

    card->valueLabel = new QLabel(QStringLiteral("—"), card->frame);
    QFont valFont = AppSettings::makeBoldFont(card->valueLabel->font());
    valFont.setPointSizeF(valFont.pointSizeF() + 5.0);
    card->valueLabel->setFont(valFont);
    valRow->addWidget(card->valueLabel);

    card->unitLabel = new QLabel(card->frame);
    card->unitLabel->setForegroundRole(QPalette::PlaceholderText);
    QFont unitFont = card->unitLabel->font();
    if (unitFont.pointSizeF() > 8.5) unitFont.setPointSizeF(unitFont.pointSizeF() - 0.5);
    card->unitLabel->setFont(unitFont);
    card->unitLabel->setAlignment(Qt::AlignLeft | Qt::AlignBottom);
    card->unitLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    valRow->addWidget(card->unitLabel, 1);
    body->addLayout(valRow);

    // Slim native progress bar
    card->progressBar = new QProgressBar(card->frame);
    card->progressBar->setRange(0, 100);
    card->progressBar->setValue(0);
    card->progressBar->setTextVisible(false);
    card->progressBar->setFixedHeight(9);
    body->addWidget(card->progressBar);

    // Bottom detail line
    card->detailLabel = new QLabel(QStringLiteral("—"), card->frame);
    card->detailLabel->setForegroundRole(QPalette::PlaceholderText);
    QFont detFont = card->detailLabel->font();
    if (detFont.pointSizeF() > 8.0) detFont.setPointSizeF(detFont.pointSizeF() - 0.6);
    card->detailLabel->setFont(detFont);
    card->detailLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    body->addWidget(card->detailLabel);

    outer->addLayout(body, 1);
    return card;
}

DashboardView::~DashboardView() = default;

DashboardView::DashboardView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(8);

    // =========================================================================
    // 1. Executive Header Strip
    // =========================================================================
    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(8);

    m_projectIconLabel = new QLabel(this);
    m_projectIconLabel->setFixedSize(24, 24);
    m_projectIconLabel->setPixmap(IconProvider::project().pixmap(22, 22));
    headerRow->addWidget(m_projectIconLabel, 0, Qt::AlignVCenter);

    auto* titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 0, 0, 0);
    titleCol->setSpacing(1);

    m_titleLabel = new QLabel(tr("Project Overview"), this);
    QFont tf = AppSettings::makeBoldFont(m_titleLabel->font());
    tf.setPointSizeF(tf.pointSizeF() + 3.0);
    m_titleLabel->setFont(tf);
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    m_subtitleLabel = new QLabel(this);
    m_subtitleLabel->setForegroundRole(QPalette::PlaceholderText);
    m_subtitleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    titleCol->addWidget(m_titleLabel);
    titleCol->addWidget(m_subtitleLabel);
    headerRow->addLayout(titleCol, 1);

    auto* btnHdrRefresh = new QPushButton(IconProvider::reload(), tr("Refresh"), this);
    btnHdrRefresh->setAutoDefault(false);
    headerRow->addWidget(btnHdrRefresh);
    root->addLayout(headerRow);

    auto* headerSep = new QFrame(this);
    headerSep->setFrameShape(QFrame::HLine);
    headerSep->setFrameShadow(QFrame::Sunken);
    root->addWidget(headerSep);

    // =========================================================================
    // 2. KPI Scorecard Strip (5 Native Sunken Panels)
    // =========================================================================
    auto* kpiRow = new QHBoxLayout();
    kpiRow->setContentsMargins(0, 0, 0, 0);
    kpiRow->setSpacing(8);

    m_kpiWork = createKpiCard(IconProvider::tasks(), tr("Work Items"),
                              tr("Click to open Plans & Tasks"), this);
    m_kpiReqs = createKpiCard(IconProvider::requirements(), tr("Requirements"),
                              tr("Click to open Requirements Specifications"), this);
    m_kpiTests = createKpiCard(IconProvider::tests(), tr("Verification"),
                               tr("Click to open Test Management"), this);
    m_kpiFmea = createKpiCard(IconProvider::fmea(), tr("FMEA Risk"),
                              tr("Click to open FMEA Worksheets"), this);
    m_kpiTrace = createKpiCard(IconProvider::suspectLink(), tr("Traceability & Gate"),
                               tr("Click to review Suspect Links or Lifecycle Gates"), this);

    kpiRow->addWidget(m_kpiWork->frame, 1);
    kpiRow->addWidget(m_kpiReqs->frame, 1);
    kpiRow->addWidget(m_kpiTests->frame, 1);
    kpiRow->addWidget(m_kpiFmea->frame, 1);
    kpiRow->addWidget(m_kpiTrace->frame, 1);
    root->addLayout(kpiRow);

    auto wireKpi = [](const std::unique_ptr<KpiCard>& card, std::function<void()> cb) {
        card->frame->onClick = cb;
        QObject::connect(card->navBtn, &QToolButton::clicked, card->frame, cb);
    };
    wireKpi(m_kpiWork,  [this]() { emit requestSwitchModule(ModuleKind::Tasks); });
    wireKpi(m_kpiReqs,  [this]() { emit requestSwitchModule(ModuleKind::Requirements); });
    wireKpi(m_kpiTests, [this]() { emit requestSwitchModule(ModuleKind::Tests); });
    wireKpi(m_kpiFmea,  [this]() { emit requestSwitchModule(ModuleKind::Fmea); });
    wireKpi(m_kpiTrace, [this]() {
        if (m_attentionTable && m_attentionTable->rowCount() > 0 &&
            m_attentionTable->item(0, 0) &&
            !m_attentionTable->item(0, 0)->data(kRoleArtifactId).toString().isEmpty()) {
            emit requestOpenSuspectLinks();
        } else {
            emit requestSwitchModule(ModuleKind::Lifecycle);
        }
    });

    // =========================================================================
    // 3. Main Interactive Cockpit (Horizontal & Vertical QSplitters)
    // =========================================================================
    m_mainSplitter = new QSplitter(Qt::Horizontal, this);
    m_mainSplitter->setChildrenCollapsible(false);

    // -------------------------------------------------------------------------
    // LEFT COLUMN (~62%): Active Work Items + Program Tracking Tabs
    // -------------------------------------------------------------------------
    m_leftSplitter = new QSplitter(Qt::Vertical, m_mainSplitter);
    m_leftSplitter->setChildrenCollapsible(false);

    // Left-Top: Active Sprint & Open Work Items
    m_workBox = new QGroupBox(tr("Active Sprint && Open Work Items"), m_leftSplitter);
    auto* workLay = new QVBoxLayout(m_workBox);
    workLay->setContentsMargins(8, 8, 8, 8);
    workLay->setSpacing(6);

    auto* workToolbar = new QHBoxLayout();
    workToolbar->setContentsMargins(0, 0, 0, 0);
    workToolbar->setSpacing(6);

    m_sprintLabel = new QLabel(tr("No active sprint"), m_workBox);
    m_sprintLabel->setFont(AppSettings::makeBoldFont(m_sprintLabel->font()));
    m_sprintLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_sprintLabel->setMinimumWidth(0);
    workToolbar->addWidget(m_sprintLabel, 1);

    m_sprintProgressBar = new QProgressBar(m_workBox);
    m_sprintProgressBar->setRange(0, 100);
    m_sprintProgressBar->setFixedWidth(90);
    m_sprintProgressBar->setFixedHeight(12);
    m_sprintProgressBar->setTextVisible(false);
    workToolbar->addWidget(m_sprintProgressBar);

    m_sprintPctLabel = new QLabel(QStringLiteral("0%"), m_workBox);
    m_sprintPctLabel->setFont(AppSettings::makeBoldFont(m_sprintPctLabel->font()));
    m_sprintPctLabel->setMinimumWidth(30);
    workToolbar->addWidget(m_sprintPctLabel);

    auto* filterLbl = new QLabel(tr("Show:"), m_workBox);
    filterLbl->setForegroundRole(QPalette::PlaceholderText);
    m_workFilterCombo = new QComboBox(m_workBox);
    m_workFilterCombo->addItem(tr("Open Items"), QStringLiteral("open"));
    m_workFilterCombo->addItem(tr("Active Sprint"), QStringLiteral("sprint"));
    m_workFilterCombo->addItem(tr("P1 / P2 Priority"), QStringLiteral("high"));
    m_workFilterCombo->addItem(tr("Blocked & Defects"), QStringLiteral("attention"));
    m_workFilterCombo->addItem(tr("All Items"), QStringLiteral("all"));
    workToolbar->addWidget(filterLbl);
    workToolbar->addWidget(m_workFilterCombo);

    auto* btnWorkSprints = new QPushButton(IconProvider::sprint(), tr("Sprints..."), m_workBox);
    btnWorkSprints->setAutoDefault(false);
    workToolbar->addWidget(btnWorkSprints);
    workLay->addLayout(workToolbar);

    m_openWorkTable = new QTableWidget(0, 7, m_workBox);
    m_openWorkTable->setObjectName(QStringLiteral("DashboardWorkTable"));
    configureDashboardTable(m_openWorkTable, {
        tr("ID"), tr("Summary"), tr("Type"), tr("Priority"), tr("Status"), tr("Owner"), tr("Due")
    });
    workLay->addWidget(m_openWorkTable, 1);

    // Left-Bottom: Program Tracking TabWidget (Milestones | Subprojects | Phase Readiness)
    m_programTabs = new QTabWidget(m_leftSplitter);

    // Tab 0: Milestones & Target Dates
    auto* msTab = new QWidget(m_programTabs);
    auto* msLay = new QVBoxLayout(msTab);
    msLay->setContentsMargins(6, 6, 6, 6);
    msLay->setSpacing(5);

    auto* msBar = new QHBoxLayout();
    m_milestoneSummaryLabel = new QLabel(msTab);
    m_milestoneSummaryLabel->setForegroundRole(QPalette::PlaceholderText);
    m_milestoneSummaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* btnManageMs = new QPushButton(IconProvider::lifecycle(), tr("Manage Milestones..."), msTab);
    btnManageMs->setAutoDefault(false);
    msBar->addWidget(m_milestoneSummaryLabel, 1);
    msBar->addWidget(btnManageMs);
    msLay->addLayout(msBar);

    m_milestoneTable = new QTableWidget(0, 6, msTab);
    m_milestoneTable->setObjectName(QStringLiteral("DashboardMilestonesTable"));
    configureDashboardTable(m_milestoneTable, {
        tr("ID"), tr("Milestone"), tr("Gate"), tr("Target Date"), tr("Status"), tr("Progress")
    });
    m_milestoneTable->setItemDelegateForColumn(5, new NativeProgressBarDelegate(m_milestoneTable));
    msLay->addWidget(m_milestoneTable, 1);
    m_programTabs->addTab(msTab, IconProvider::lifecycle(), tr("Milestones && Gates"));

    // Tab 1: Subprojects Roll-up
    auto* subTab = new QWidget(m_programTabs);
    auto* subLay = new QVBoxLayout(subTab);
    subLay->setContentsMargins(6, 6, 6, 6);
    subLay->setSpacing(5);

    auto* subBar = new QHBoxLayout();
    m_subprojectHintLabel = new QLabel(tr("Double-click a project row to switch scope."), subTab);
    m_subprojectHintLabel->setForegroundRole(QPalette::PlaceholderText);
    m_subprojectHintLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_btnShowRootProject = new QPushButton(IconProvider::project(), tr("Root Project"), subTab);
    m_btnShowRootProject->setAutoDefault(false);
    subBar->addWidget(m_subprojectHintLabel, 1);
    subBar->addWidget(m_btnShowRootProject);
    subLay->addLayout(subBar);

    m_subprojectTable = new QTableWidget(0, 7, subTab);
    m_subprojectTable->setObjectName(QStringLiteral("DashboardSubprojectsTable"));
    configureDashboardTable(m_subprojectTable, {
        tr("Project"), tr("Open Work"), tr("Blocked"), tr("Reqs"), tr("Req Coverage"), tr("High FMEA"), tr("Alerts")
    });
    m_subprojectTable->setItemDelegateForColumn(4, new NativeProgressBarDelegate(m_subprojectTable));
    subLay->addWidget(m_subprojectTable, 1);
    m_programTabs->addTab(subTab, IconProvider::subproject(), tr("Subproject Roll-up"));

    // Tab 2: Active Phase Gate Readiness
    auto* phaseTab = new QWidget(m_programTabs);
    auto* phaseLay = new QVBoxLayout(phaseTab);
    phaseLay->setContentsMargins(6, 6, 6, 6);
    phaseLay->setSpacing(5);

    auto* phaseBar = new QHBoxLayout();
    m_phaseHeaderLabel = new QLabel(phaseTab);
    m_phaseHeaderLabel->setFont(AppSettings::makeBoldFont(m_phaseHeaderLabel->font()));
    m_phaseHeaderLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* btnOpenLifecycle = new QPushButton(IconProvider::lifecycle(), tr("Lifecycle Guide..."), phaseTab);
    btnOpenLifecycle->setAutoDefault(false);
    phaseBar->addWidget(m_phaseHeaderLabel, 1);
    phaseBar->addWidget(btnOpenLifecycle);
    phaseLay->addLayout(phaseBar);

    m_readinessTable = new QTableWidget(0, 3, phaseTab);
    m_readinessTable->setObjectName(QStringLiteral("DashboardReadinessTable"));
    configureDashboardTable(m_readinessTable, {
        tr("Readiness Criterion"), tr("Current / Target"), tr("State")
    });
    phaseLay->addWidget(m_readinessTable, 1);
    m_programTabs->addTab(phaseTab, IconProvider::tests(), tr("Phase Gate Readiness"));

    m_leftSplitter->setStretchFactor(0, 62);
    m_leftSplitter->setStretchFactor(1, 38);

    // -------------------------------------------------------------------------
    // RIGHT COLUMN (~38%): Health Metrics + High-Priority FMEA + Attention Queue
    // -------------------------------------------------------------------------
    m_rightSplitter = new QSplitter(Qt::Vertical, m_mainSplitter);
    m_rightSplitter->setChildrenCollapsible(false);

    // Right-Top: Engineering Health & Distribution
    auto* healthBox = new QGroupBox(tr("Engineering Health && Distribution"), m_rightSplitter);
    auto* healthOuter = new QVBoxLayout(healthBox);
    healthOuter->setContentsMargins(8, 8, 8, 6);
    healthOuter->setSpacing(6);

    auto* healthGrid = new QGridLayout();
    healthGrid->setContentsMargins(0, 0, 0, 0);
    healthGrid->setHorizontalSpacing(8);
    healthGrid->setVerticalSpacing(6);
    healthGrid->setColumnStretch(0, 0);
    healthGrid->setColumnStretch(1, 1);
    healthGrid->setColumnStretch(2, 0);
    healthGrid->setColumnStretch(3, 0);

    auto addHealthRow = [&](int row, const QString& labelText,
                            QProgressBar*& barOut, QLabel*& pctOut, QLabel*& detailOut) {
        auto* lbl = new QLabel(labelText, healthBox);
        barOut = new QProgressBar(healthBox);
        barOut->setRange(0, 100);
        barOut->setFixedHeight(12);
        barOut->setMinimumWidth(72);
        barOut->setTextVisible(false);
        pctOut = new QLabel(QStringLiteral("0%"), healthBox);
        pctOut->setFont(AppSettings::makeBoldFont(pctOut->font()));
        pctOut->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        pctOut->setMinimumWidth(36);
        detailOut = new QLabel(QStringLiteral("—"), healthBox);
        detailOut->setForegroundRole(QPalette::PlaceholderText);
        detailOut->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        healthGrid->addWidget(lbl, row, 0);
        healthGrid->addWidget(barOut, row, 1);
        healthGrid->addWidget(pctOut, row, 2);
        healthGrid->addWidget(detailOut, row, 3);
    };

    addHealthRow(0, tr("Work Completion"), m_healthWorkBar, m_healthWorkPct, m_healthWorkLabel);
    addHealthRow(1, tr("Req. Coverage"),   m_healthReqBar,  m_healthReqPct,  m_healthReqLabel);
    addHealthRow(2, tr("Test Pass Rate"),  m_healthTestBar, m_healthTestPct, m_healthTestLabel);
    addHealthRow(3, tr("FMEA Mitigated"),  m_healthFmeaBar, m_healthFmeaPct, m_healthFmeaLabel);
    addHealthRow(4, tr("Gate Readiness"),  m_healthGateBar, m_healthGatePct, m_healthGateLabel);
    healthOuter->addLayout(healthGrid);

    // Right-Middle: High-Priority Failure Modes (FMEA)
    m_fmeaBox = new QGroupBox(tr("High-Priority Failure Modes (FMEA)"), m_rightSplitter);
    auto* fmeaLay = new QVBoxLayout(m_fmeaBox);
    fmeaLay->setContentsMargins(8, 8, 8, 8);
    fmeaLay->setSpacing(5);

    auto* fmeaBar = new QHBoxLayout();
    m_fmeaSummaryLabel = new QLabel(m_fmeaBox);
    m_fmeaSummaryLabel->setForegroundRole(QPalette::PlaceholderText);
    m_fmeaSummaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* btnOpenFmea = new QPushButton(IconProvider::fmea(), tr("Open FMEA..."), m_fmeaBox);
    btnOpenFmea->setAutoDefault(false);
    fmeaBar->addWidget(m_fmeaSummaryLabel, 1);
    fmeaBar->addWidget(btnOpenFmea);
    fmeaLay->addLayout(fmeaBar);

    m_highRiskTable = new QTableWidget(0, 6, m_fmeaBox);
    m_highRiskTable->setObjectName(QStringLiteral("DashboardFmeaTable"));
    configureDashboardTable(m_highRiskTable, {
        tr("ID"), tr("Component / Failure Mode"), tr("S·O·D"), tr("RPN"), tr("AP"), tr("Status")
    });
    fmeaLay->addWidget(m_highRiskTable, 1);

    // Right-Bottom: Traceability Attention (Suspect & Broken Links)
    m_attentionBox = new QGroupBox(tr("Traceability Attention (Suspect && Broken)"), m_rightSplitter);
    auto* attLay = new QVBoxLayout(m_attentionBox);
    attLay->setContentsMargins(8, 8, 8, 8);
    attLay->setSpacing(5);

    auto* attBar = new QHBoxLayout();
    m_attentionSummaryLabel = new QLabel(m_attentionBox);
    m_attentionSummaryLabel->setForegroundRole(QPalette::PlaceholderText);
    m_attentionSummaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_btnReviewSuspect = new QPushButton(IconProvider::suspectLink(), tr("Review Suspect Links..."), m_attentionBox);
    m_btnReviewSuspect->setAutoDefault(false);
    attBar->addWidget(m_attentionSummaryLabel, 1);
    attBar->addWidget(m_btnReviewSuspect);
    attLay->addLayout(attBar);

    m_attentionTable = new QTableWidget(0, 4, m_attentionBox);
    m_attentionTable->setObjectName(QStringLiteral("DashboardAttentionTable"));
    configureDashboardTable(m_attentionTable, {
        tr("Source"), tr("Relation"), tr("Target"), tr("Issue")
    });
    attLay->addWidget(m_attentionTable, 1);

    m_rightSplitter->setStretchFactor(0, 28);
    m_rightSplitter->setStretchFactor(1, 38);
    m_rightSplitter->setStretchFactor(2, 34);

    m_mainSplitter->setStretchFactor(0, 60);
    m_mainSplitter->setStretchFactor(1, 40);
    root->addWidget(m_mainSplitter, 1);

    // =========================================================================
    // 4. Signal Wiring
    // =========================================================================
    connect(btnWorkSprints, &QPushButton::clicked, this, &DashboardView::requestJumpToSprints);
    connect(btnManageMs, &QPushButton::clicked, this, [this]() { emit requestSwitchModule(ModuleKind::Lifecycle); });
    connect(btnOpenLifecycle, &QPushButton::clicked, this, [this]() { emit requestSwitchModule(ModuleKind::Lifecycle); });
    connect(btnOpenFmea, &QPushButton::clicked, this, [this]() { emit requestSwitchModule(ModuleKind::Fmea); });
    connect(btnHdrRefresh, &QPushButton::clicked, this, &DashboardView::refresh);
    connect(m_btnReviewSuspect, &QPushButton::clicked, this, &DashboardView::requestOpenSuspectLinks);
    connect(m_btnShowRootProject, &QPushButton::clicked, this, [this]() { emit requestSelectProject(QString()); });

    connect(m_workFilterCombo, &QComboBox::currentIndexChanged, this, [this]() {
        populateWorkTable();
    });

    auto wireArtifactTable = [this](QTableWidget* tbl, bool allowSuspectAction) {
        connect(tbl, &QTableWidget::itemSelectionChanged, this, [this, tbl]() {
            const int row = tbl->currentRow();
            if (row < 0 || !tbl->item(row, 0)) return;
            const QString id = tbl->item(row, 0)->data(kRoleArtifactId).toString();
            if (!id.isEmpty()) emit artifactSelected(id);
        });
        connect(tbl, &QTableWidget::cellDoubleClicked, this, [this, tbl](int row, int) {
            if (row < 0 || !tbl->item(row, 0)) return;
            const QString id = tbl->item(row, 0)->data(kRoleArtifactId).toString();
            if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
        });
        connect(tbl, &QTableWidget::customContextMenuRequested, this, [this, tbl, allowSuspectAction](const QPoint& pos) {
            showArtifactContextMenu(tbl, pos, allowSuspectAction);
        });
    };

    wireArtifactTable(m_openWorkTable, false);
    wireArtifactTable(m_highRiskTable, false);
    wireArtifactTable(m_attentionTable, true);

    connect(m_milestoneTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || !m_milestoneTable->item(row, 0)) return;
        if (!m_milestoneTable->item(row, 0)->data(kRoleArtifactId).toString().isEmpty()) {
            emit requestSwitchModule(ModuleKind::Lifecycle);
        }
    });

    connect(m_subprojectTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || !m_subprojectTable->item(row, 0)) return;
        const QVariant pathVar = m_subprojectTable->item(row, 0)->data(kRoleArtifactId);
        if (pathVar.isValid()) {
            emit requestSelectProject(pathVar.toString());
        }
    });
}

void DashboardView::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (!m_initialLayoutApplied) {
        m_initialLayoutApplied = true;
        QTimer::singleShot(0, this, [this]() {
            const int totalW = std::max(800, m_mainSplitter->width());
            m_mainSplitter->setSizes({(totalW * 60) / 100, (totalW * 40) / 100});
            const int totalH = std::max(480, m_leftSplitter->height());
            m_leftSplitter->setSizes({(totalH * 60) / 100, (totalH * 40) / 100});
            m_rightSplitter->setSizes({(totalH * 30) / 100, (totalH * 38) / 100, (totalH * 32) / 100});
            fitAllTables();
            m_needsColumnFit = false;
        });
    } else if (m_needsColumnFit) {
        QTimer::singleShot(0, this, [this]() {
            fitAllTables();
            m_needsColumnFit = false;
        });
    }
}

void DashboardView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    m_needsColumnFit = true;
    refresh();
}

void DashboardView::fitAllTables() {
    fitInteractiveTableColumns(m_openWorkTable, 1, 200,
                               {{0, 128}, {2, 108}, {3, 86}, {4, 88}, {5, 116}, {6, 84}}, 180);
    fitInteractiveTableColumns(m_milestoneTable, 1, 180,
                               {{0, 114}, {2, 60}, {3, 90}, {4, 84}, {5, 112}}, 160);
    fitInteractiveTableColumns(m_subprojectTable, 0, 190,
                               {{1, 76}, {2, 64}, {3, 56}, {4, 112}, {5, 76}, {6, 62}}, 180);
    fitInteractiveTableColumns(m_readinessTable, 0, 240,
                               {{1, 136}, {2, 86}}, 180);
    fitInteractiveTableColumns(m_highRiskTable, 1, 140,
                               {{0, 116}, {2, 56}, {3, 46}, {4, 58}, {5, 76}}, 150);
    fitInteractiveTableColumns(m_attentionTable, 2, 140,
                               {{0, 122}, {1, 84}, {3, 106}}, 160);
}

void DashboardView::showArtifactContextMenu(QTableWidget* table, const QPoint& pos, bool allowSuspectAction) {
    if (!table) return;
    const int row = table->rowAt(pos.y());
    if (row < 0 || !table->item(row, 0)) return;
    const QString id = table->item(row, 0)->data(kRoleArtifactId).toString();
    if (id.isEmpty()) return;
    const QString targetId = table->item(row, 0)->data(kRoleSecondaryId).toString();

    QMenu menu(this);
    menu.addAction(IconProvider::editPage(), tr("Open %1 in Editor").arg(id), this, [this, id]() {
        emit requestOpenArtifactEditor(id);
    });
    if (!targetId.isEmpty() && m_ws && m_ws->index().findArtifact(targetId).has_value()) {
        menu.addAction(IconProvider::editPage(), tr("Open Target %1 in Editor").arg(targetId), this, [this, targetId]() {
            emit requestOpenArtifactEditor(targetId);
        });
    }
    menu.addAction(IconProvider::search(), tr("Locate %1 in Module").arg(id), this, [this, id]() {
        emit requestLocateArtifact(id);
    });
    menu.addAction(IconProvider::traceability(), tr("Show %1 in Traceability Graph").arg(id), this, [this, id]() {
        emit requestOpenInTraceability(id);
    });
    if (allowSuspectAction) {
        menu.addSeparator();
        menu.addAction(IconProvider::suspectLink(), tr("Review All Suspect Links..."),
                       this, &DashboardView::requestOpenSuspectLinks);
    }
    menu.exec(table->viewport()->mapToGlobal(pos));
}

void DashboardView::populateWorkTable() {
    const QString mode = m_workFilterCombo ? m_workFilterCombo->currentData().toString() : QStringLiteral("open");

    QList<WorkItem> filtered;
    filtered.reserve(m_cachedWorkItems.size());
    for (const auto& w : m_cachedWorkItems) {
        const bool done = isWorkItemDone(w.status);
        if (mode == QLatin1String("open")) {
            if (done) continue;
        } else if (mode == QLatin1String("sprint")) {
            if (m_activeSprintName.isEmpty()) {
                if (done) continue;
            } else if (w.sprint != m_activeSprintName) {
                continue;
            }
        } else if (mode == QLatin1String("high")) {
            if (done || (!w.priority.startsWith(QLatin1String("P1")) && !w.priority.startsWith(QLatin1String("P2")))) {
                continue;
            }
        } else if (mode == QLatin1String("attention")) {
            const bool isDefect = (w.workItemType == QLatin1String("Defect") || w.workItemType == QLatin1String("Bug"));
            if (done || (w.status != QLatin1String("Blocked") && !isDefect)) {
                continue;
            }
        }
        filtered.append(w);
    }

    m_openWorkTable->setSortingEnabled(false);
    m_openWorkTable->clearSpans();

    if (filtered.isEmpty()) {
        setSingleEmptyRow(m_openWorkTable, tr("No work items match the selected filter."));
        return;
    }

    m_openWorkTable->setRowCount(filtered.size());
    for (int r = 0; r < filtered.size(); ++r) {
        const auto& w = filtered[r];
        const QString hoverHtml = ArtifactHoverHelper::buildRichHoverHtml(m_ws, w.id);

        auto* idItem = new SortableTableWidgetItem(IconProvider::workItemType(w.workItemType), w.id);
        idItem->setData(kRoleArtifactId, w.id);
        idItem->setData(kSortKeyRole, w.id);
        idItem->setToolTip(hoverHtml);

        auto* sumItem = new SortableTableWidgetItem(w.summary);
        sumItem->setData(kSortKeyRole, w.summary);
        sumItem->setToolTip(hoverHtml);

        auto* typeItem = new SortableTableWidgetItem(workItemTypeDisplayName(w.workItemType));
        typeItem->setData(kSortKeyRole, workItemTypeDisplayName(w.workItemType));

        auto* prioItem = new SortableTableWidgetItem(w.priority);
        prioItem->setData(kSortKeyRole, priorityRank(w.priority) * 100 + statusUrgencyRank(w.status));
        prioItem->setTextAlignment(Qt::AlignCenter);
        applyCellTint(prioItem, priorityBgColor(w.priority));

        auto* stItem = new SortableTableWidgetItem(w.status);
        stItem->setData(kSortKeyRole, statusUrgencyRank(w.status));
        stItem->setTextAlignment(Qt::AlignCenter);
        applyCellTint(stItem, workStatusBgColor(w.status));

        auto* ownerItem = new SortableTableWidgetItem(w.owner.isEmpty() ? QStringLiteral("—") : w.owner);
        ownerItem->setData(kSortKeyRole, w.owner);

        auto* dueItem = new SortableTableWidgetItem(w.dueDate.isEmpty() ? QStringLiteral("—") : w.dueDate);
        dueItem->setData(kSortKeyRole, w.dueDate.isEmpty() ? QStringLiteral("9999-99-99") : w.dueDate);
        dueItem->setTextAlignment(Qt::AlignCenter);
        if (!isWorkItemDone(w.status) && isOverdueIsoDate(w.dueDate)) {
            applyCellTint(dueItem, kCellRed);
            dueItem->setToolTip(tr("Overdue target date"));
        }

        m_openWorkTable->setItem(r, 0, idItem);
        m_openWorkTable->setItem(r, 1, sumItem);
        m_openWorkTable->setItem(r, 2, typeItem);
        m_openWorkTable->setItem(r, 3, prioItem);
        m_openWorkTable->setItem(r, 4, stItem);
        m_openWorkTable->setItem(r, 5, ownerItem);
        m_openWorkTable->setItem(r, 6, dueItem);
    }

    m_openWorkTable->setSortingEnabled(true);
    m_openWorkTable->sortItems(3, Qt::AscendingOrder);
}

void DashboardView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;

    // -------------------------------------------------------------------------
    // 1. Gather Scope Data
    // -------------------------------------------------------------------------
    const auto scopePaths = m_ws->collectProjectAndSubprojectPaths(m_projectPath, true);
    const int subCount = std::max(0, static_cast<int>(scopePaths.size()) - 1);

    m_cachedWorkItems = m_ws->collectWorkItems(m_projectPath, true);
    const auto reqs       = m_ws->collectRequirements(m_projectPath, true);
    const auto cases      = m_ws->collectTestCases(m_projectPath, true);
    const auto execs      = m_ws->collectTestExecutions(m_projectPath, true);
    const auto fmeas      = m_ws->collectFmeaItems(m_projectPath, true);
    const auto sprints    = m_ws->collectSprints(m_projectPath, true);
    const auto milestones = m_ws->collectMilestones(m_projectPath, true);
    const auto scopedLinks = m_ws->allLinks(m_projectPath);

    // Lifecycle & active phase readiness
    const auto lcCfg = m_ws->repo().loadLifecycleConfig(m_projectPath).value_or(LifecycleConfig{});
    const auto phases = m_ws->repo().loadLifecyclePhases(m_projectPath);
    const LifecyclePhase* activePhase = nullptr;
    if (lcCfg.enabled && !phases.isEmpty()) {
        for (const auto& p : phases) {
            if (p.id == lcCfg.currentPhaseId) {
                activePhase = &p;
                break;
            }
        }
        if (!activePhase) activePhase = &phases.first();
    }
    QList<ReadinessResult> readiness;
    int readinessMet = 0;
    if (activePhase) {
        readiness = LifecycleService::evaluateReadiness(*activePhase, m_ws->index(), m_projectPath);
        for (const auto& rr : readiness) {
            if (rr.met) ++readinessMet;
        }
    }
    const int gatePct = readiness.isEmpty() ? 0 : (readinessMet * 100) / static_cast<int>(readiness.size());

    // Active sprint lookup
    m_activeSprintName.clear();
    const Sprint* activeSprint = nullptr;
    for (const auto& sp : sprints) {
        if (sp.status == QLatin1String("Active")) {
            activeSprint = &sp;
            m_activeSprintName = sp.name;
            break;
        }
    }

    // Work item stats
    int workOpen = 0, workDone = 0, workBlocked = 0, workDefects = 0, workP1 = 0;
    int sprintTotal = 0, sprintDone = 0;
    for (const auto& w : m_cachedWorkItems) {
        const bool done = isWorkItemDone(w.status);
        if (done) {
            ++workDone;
        } else {
            ++workOpen;
            if (w.status == QLatin1String("Blocked")) ++workBlocked;
            if (w.workItemType == QLatin1String("Defect") || w.workItemType == QLatin1String("Bug")) ++workDefects;
            if (w.priority.startsWith(QLatin1String("P1"))) ++workP1;
        }
        if (!m_activeSprintName.isEmpty() && w.sprint == m_activeSprintName) {
            ++sprintTotal;
            if (done) ++sprintDone;
        }
    }
    const int workTotal = static_cast<int>(m_cachedWorkItems.size());
    const int workDonePct = workTotal > 0 ? (workDone * 100) / workTotal : 0;

    // Requirement stats (exclude Heading rows & Obsolete for coverage consistency)
    int reqTotal = 0, reqApproved = 0, reqCovered = 0;
    for (const auto& r : reqs) {
        if (r.itemKind == QLatin1String("Heading")) continue;
        if (r.status == QLatin1String("Obsolete")) continue;
        ++reqTotal;
        if (r.status == QLatin1String("Approved") || r.status == QLatin1String("Verified") || r.status == QLatin1String("Baselined")) {
            ++reqApproved;
        }
        if (m_ws->index().hasTestCoverage(r.id)) {
            ++reqCovered;
        }
    }
    const int reqUncovered = std::max(0, reqTotal - reqCovered);
    const int reqCovPct = reqTotal > 0 ? (reqCovered * 100) / reqTotal : m_ws->index().requirementTestCoveragePercent(m_projectPath);

    // Latest test execution per test case
    QMap<QString, const TestExecution*> latestExecByCase;
    for (const auto& ex : execs) {
        const auto it = latestExecByCase.find(ex.testCaseId);
        if (it == latestExecByCase.end() || ex.executedAt >= it.value()->executedAt) {
            latestExecByCase.insert(ex.testCaseId, &ex);
        }
    }
    int tcPass = 0, tcFail = 0, tcBlocked = 0, tcNotRun = 0;
    for (const auto& tc : cases) {
        const auto* ex = latestExecByCase.value(tc.id, nullptr);
        const QString st = ex ? ex->overallStatus : QStringLiteral("NotRun");
        if (st == QLatin1String("Pass")) ++tcPass;
        else if (st == QLatin1String("Fail")) ++tcFail;
        else if (st == QLatin1String("Blocked") || st == QLatin1String("ConditionalPass")) ++tcBlocked;
        else ++tcNotRun;
    }
    const int tcTotal = static_cast<int>(cases.size());
    const int tcPassPct = tcTotal > 0 ? (tcPass * 100) / tcTotal : 0;

    // FMEA stats
    int fmeaHigh = 0, fmeaMed = 0, fmeaLow = 0, fmeaMitigated = 0, fmeaMaxRpn = 0;
    QList<FmeaItem> highRiskList;
    QList<FmeaItem> medRiskList;
    for (const auto& f : fmeas) {
        const QString ap = f.actionPriority();
        if (ap == QLatin1String("High")) {
            ++fmeaHigh;
            highRiskList.append(f);
        } else if (ap == QLatin1String("Medium")) {
            ++fmeaMed;
            medRiskList.append(f);
        } else {
            ++fmeaLow;
        }
        if (f.rpn() > fmeaMaxRpn) fmeaMaxRpn = f.rpn();
        if (f.actionStatus == QLatin1String("Verified") || f.actionStatus == QLatin1String("Completed")) {
            ++fmeaMitigated;
        }
    }
    const int fmeaTotal = static_cast<int>(fmeas.size());
    const int fmeaMitPct = fmeaTotal > 0 ? (fmeaMitigated * 100) / fmeaTotal : 0;
    const int fmeaUnmitHigh = m_ws->index().countUnmitigatedHighApFmea(m_projectPath);

    // Scoped Suspect & Broken Links
    QList<IndexedLinkRecord> attentionLinks;
    int suspectCount = 0;
    int brokenCount = 0;
    for (const auto& lk : scopedLinks) {
        if (lk.broken || lk.suspect) {
            attentionLinks.append(lk);
            if (lk.broken) ++brokenCount;
            if (lk.suspect) ++suspectCount;
        }
    }

    // -------------------------------------------------------------------------
    // 2. Populate Executive Header
    // -------------------------------------------------------------------------
    m_projectIconLabel->setPixmap((m_projectPath.isEmpty() ? IconProvider::project() : IconProvider::subproject()).pixmap(22, 22));
    m_titleLabel->setText(m_ws->projectDisplayLabel(m_projectPath));

    QStringList subParts;
    if (subCount > 0) {
        subParts << tr("Scope: Includes %1 subproject(s)").arg(subCount);
    } else {
        subParts << (m_projectPath.isEmpty() ? tr("Scope: Root project") : tr("Scope: %1").arg(m_projectPath));
    }
    if (activePhase) {
        subParts << tr("Active Phase: %1 — %2 (Gate %3: %4)")
                        .arg(activePhase->code, activePhase->name,
                             activePhase->gateReview.gateCode, activePhase->gateReview.status);
    }
    m_subtitleLabel->setText(subParts.join(QStringLiteral("   •   ")));

    // -------------------------------------------------------------------------
    // 3. Populate 5 KPI Cards
    // -------------------------------------------------------------------------
    const QColor workAccent = (workBlocked > 0) ? kAccentRed
                            : (workP1 > 0) ? kAccentAmber
                            : (workOpen == 0 ? kAccentGreen : kAccentBlue);
    m_kpiWork->setData(
        QString::number(workOpen),
        tr("/ %1 open").arg(workTotal),
        workDonePct,
        tr("%1 blocked • %2 defect • %3 P1").arg(workBlocked).arg(workDefects).arg(workP1),
        workAccent,
        tr("%1 of %2 work items completed (%3%). Click to open Plans & Tasks.").arg(workDone).arg(workTotal).arg(workDonePct));

    const QColor reqAccent = (reqTotal == 0) ? kAccentSlate
                           : (reqCovPct >= 80 ? kAccentGreen : (reqCovPct >= 50 ? kAccentAmber : kAccentRed));
    m_kpiReqs->setData(
        QStringLiteral("%1%").arg(reqCovPct),
        tr("covered"),
        reqCovPct,
        tr("%1 reqs • %2 approved • %3 uncovered").arg(reqTotal).arg(reqApproved).arg(reqUncovered),
        reqAccent,
        tr("%1 of %2 active requirements linked to test cases. Click to open Requirements.").arg(reqCovered).arg(reqTotal));

    const QColor testAccent = (tcTotal == 0) ? kAccentSlate
                            : (tcFail > 0 ? kAccentRed : (tcBlocked > 0 || tcNotRun > 0 ? kAccentAmber : kAccentGreen));
    const QString testDetail = (tcBlocked > 0)
        ? tr("%1 pass • %2 fail • %3 blk • %4 nr").arg(tcPass).arg(tcFail).arg(tcBlocked).arg(tcNotRun)
        : tr("%1 pass • %2 fail • %3 not run").arg(tcPass).arg(tcFail).arg(tcNotRun);
    m_kpiTests->setData(
        tcTotal > 0 ? QStringLiteral("%1%").arg(tcPassPct) : QStringLiteral("0"),
        tcTotal > 0 ? tr("pass (%1/%2)").arg(tcPass).arg(tcTotal) : tr("cases"),
        tcPassPct,
        testDetail,
        testAccent,
        tr("Latest test execution summary across %1 test cases (%2 Pass, %3 Fail, %4 Blocked/Cond, %5 Not Run). Click to open Tests.")
            .arg(tcTotal).arg(tcPass).arg(tcFail).arg(tcBlocked).arg(tcNotRun));

    const QColor fmeaAccent = (fmeaUnmitHigh > 0) ? kAccentRed
                            : (fmeaHigh > 0 || fmeaMed > 0 ? kAccentAmber : kAccentGreen);
    m_kpiFmea->setData(
        QString::number(fmeaHigh),
        tr("High AP"),
        fmeaMitPct,
        tr("Max RPN %1 • %2 unmitigated • %3 total").arg(fmeaMaxRpn).arg(fmeaUnmitHigh).arg(fmeaTotal),
        fmeaAccent,
        tr("%1 High, %2 Medium, %3 Low AP failure modes (%4% mitigated/verified). Click to open FMEA.")
            .arg(fmeaHigh).arg(fmeaMed).arg(fmeaLow).arg(fmeaMitPct));

    const int totalAlerts = suspectCount + brokenCount;
    const QColor traceAccent = (brokenCount > 0) ? kAccentRed
                             : (suspectCount > 0 ? kAccentAmber : kAccentGreen);
    m_kpiTrace->setData(
        totalAlerts > 0 ? QString::number(totalAlerts) : tr("Clean"),
        totalAlerts > 0 ? tr("link alert(s)") : tr("links"),
        activePhase ? gatePct : (totalAlerts == 0 ? 100 : 0),
        activePhase
            ? tr("%1 suspect • %2 broken • Gate %3/%4").arg(suspectCount).arg(brokenCount).arg(readinessMet).arg(readiness.size())
            : tr("%1 suspect • %2 broken links").arg(suspectCount).arg(brokenCount),
        traceAccent,
        tr("Click to review suspect traceability links or open Lifecycle Gates."));

    // -------------------------------------------------------------------------
    // 4. Populate Left-Top: Active Sprint & Open Work Table
    // -------------------------------------------------------------------------
    if (activeSprint) {
        m_sprintLabel->setText(tr("Active: %1 (%2 → %3)").arg(activeSprint->name, activeSprint->startDate, activeSprint->endDate));
        const int spPct = sprintTotal > 0 ? (sprintDone * 100) / sprintTotal : workDonePct;
        m_sprintProgressBar->setValue(spPct);
        m_sprintPctLabel->setText(QStringLiteral("%1%").arg(spPct));
        m_sprintProgressBar->setToolTip(
            sprintTotal > 0
                ? tr("Active sprint completion: %1 / %2 items done (%3%)").arg(sprintDone).arg(sprintTotal).arg(spPct)
                : tr("Overall work completion: %1 / %2 items done (%3%)").arg(workDone).arg(workTotal).arg(workDonePct));
    } else {
        m_sprintLabel->setText(tr("No active sprint defined"));
        m_sprintProgressBar->setValue(workDonePct);
        m_sprintPctLabel->setText(QStringLiteral("%1%").arg(workDonePct));
        m_sprintProgressBar->setToolTip(tr("Overall work completion: %1 / %2 items done (%3%)").arg(workDone).arg(workTotal).arg(workDonePct));
    }
    m_workBox->setTitle(tr("Active Sprint && Open Work Items (%1 open / %2 total)").arg(workOpen).arg(workTotal));
    populateWorkTable();

    // -------------------------------------------------------------------------
    // 5. Populate Left-Bottom Tab 0: Milestones & Gates
    // -------------------------------------------------------------------------
    m_milestoneTable->setSortingEnabled(false);
    m_milestoneTable->clearSpans();
    int msAtRisk = 0, msCompleted = 0;
    for (const auto& ms : milestones) {
        if (ms.status == QLatin1String("AtRisk") || ms.status == QLatin1String("Missed")) ++msAtRisk;
        if (ms.status == QLatin1String("Completed")) ++msCompleted;
    }
    m_programTabs->setTabText(0, tr("Milestones && Gates (%1)").arg(milestones.size()));
    m_milestoneSummaryLabel->setText(
        tr("%1 milestone(s) • %2 at risk/missed • %3 completed").arg(milestones.size()).arg(msAtRisk).arg(msCompleted));

    if (milestones.isEmpty()) {
        setSingleEmptyRow(m_milestoneTable, tr("No milestones scheduled in this project scope."));
    } else {
        m_milestoneTable->setRowCount(milestones.size());
        for (int r = 0; r < milestones.size(); ++r) {
            const auto& ms = milestones[r];
            const auto prog = m_ws->index().milestoneProgress(ms.id);

            auto* idItem = new SortableTableWidgetItem(IconProvider::lifecycle(), ms.id);
            idItem->setData(kRoleArtifactId, ms.id);
            idItem->setData(kSortKeyRole, ms.id);

            auto* titleItem = new SortableTableWidgetItem(ms.title);
            titleItem->setData(kSortKeyRole, ms.title);
            if (!ms.description.isEmpty()) titleItem->setToolTip(ms.description);

            auto* gateItem = new SortableTableWidgetItem(ms.gateCode.isEmpty() ? QStringLiteral("—") : ms.gateCode);
            gateItem->setData(kSortKeyRole, ms.gateCode);
            gateItem->setTextAlignment(Qt::AlignCenter);

            auto* dateItem = new SortableTableWidgetItem(ms.targetDate.isEmpty() ? QStringLiteral("—") : ms.targetDate);
            dateItem->setData(kSortKeyRole, ms.targetDate.isEmpty() ? QStringLiteral("9999-99-99") : ms.targetDate);
            dateItem->setTextAlignment(Qt::AlignCenter);
            if (ms.status != QLatin1String("Completed") && isOverdueIsoDate(ms.targetDate)) {
                applyCellTint(dateItem, kCellRed);
                dateItem->setToolTip(tr("Milestone target date is in the past"));
            }

            auto* statusItem = new SortableTableWidgetItem(ms.status);
            statusItem->setData(kSortKeyRole, ms.status);
            statusItem->setTextAlignment(Qt::AlignCenter);
            applyCellTint(statusItem, milestoneStatusBgColor(ms.status));

            auto* progItem = new SortableTableWidgetItem();
            progItem->setData(kRoleProgressPct, prog.percent());
            progItem->setData(kRoleProgressText,
                              prog.totalItems > 0
                                  ? QStringLiteral("%1% (%2/%3)").arg(prog.percent()).arg(prog.completedItems).arg(prog.totalItems)
                                  : QStringLiteral("%1%").arg(prog.percent()));
            progItem->setData(kSortKeyRole, prog.percent());
            progItem->setToolTip(tr("%1 of %2 linked work items completed").arg(prog.completedItems).arg(prog.totalItems));

            m_milestoneTable->setItem(r, 0, idItem);
            m_milestoneTable->setItem(r, 1, titleItem);
            m_milestoneTable->setItem(r, 2, gateItem);
            m_milestoneTable->setItem(r, 3, dateItem);
            m_milestoneTable->setItem(r, 4, statusItem);
            m_milestoneTable->setItem(r, 5, progItem);
        }
        m_milestoneTable->setSortingEnabled(true);
        m_milestoneTable->sortItems(3, Qt::AscendingOrder);
    }

    // -------------------------------------------------------------------------
    // 6. Populate Left-Bottom Tab 1: Subproject Roll-up
    // -------------------------------------------------------------------------
    m_btnShowRootProject->setEnabled(!m_projectPath.isEmpty());
    m_programTabs->setTabText(1, tr("Subproject Roll-up (%1)").arg(scopePaths.size()));
    m_subprojectTable->setSortingEnabled(false);
    m_subprojectTable->clearSpans();

    if (scopePaths.isEmpty()) {
        setSingleEmptyRow(m_subprojectTable, tr("No projects found in workspace."));
    } else {
        m_subprojectTable->setRowCount(scopePaths.size());
        for (int r = 0; r < scopePaths.size(); ++r) {
            const QString& relPath = scopePaths[r];
            const bool isCurrent = (relPath == m_projectPath);

            const auto pTasks = m_ws->collectWorkItems(relPath, true);
            int pOpen = 0, pBlocked = 0;
            for (const auto& w : pTasks) {
                if (!isWorkItemDone(w.status)) {
                    ++pOpen;
                    if (w.status == QLatin1String("Blocked")) ++pBlocked;
                }
            }
            const auto pReqs = m_ws->collectRequirements(relPath, true);
            int pReqCount = 0;
            for (const auto& rq : pReqs) {
                if (rq.itemKind != QLatin1String("Heading") && rq.status != QLatin1String("Obsolete")) {
                    ++pReqCount;
                }
            }
            const int pCov = m_ws->index().requirementTestCoveragePercent(relPath);
            const auto pFmeas = m_ws->collectFmeaItems(relPath, true);
            int pHighFmea = 0;
            for (const auto& f : pFmeas) {
                if (f.actionPriority() == QLatin1String("High")) ++pHighFmea;
            }
            const auto pLinks = m_ws->allLinks(relPath);
            int pAlerts = 0;
            for (const auto& lk : pLinks) {
                if (lk.suspect || lk.broken) ++pAlerts;
            }

            const QString label = m_ws->projectDisplayLabel(relPath);
            auto* nameItem = new SortableTableWidgetItem(
                relPath.isEmpty() ? IconProvider::project() : IconProvider::subproject(),
                isCurrent ? tr("%1 (Current)").arg(label) : label);
            nameItem->setData(kRoleArtifactId, relPath);
            nameItem->setData(kSortKeyRole, label);
            if (isCurrent) nameItem->setFont(AppSettings::makeBoldFont(m_subprojectTable->font()));

            auto* openItem = new SortableTableWidgetItem(QString::number(pOpen));
            openItem->setData(kSortKeyRole, pOpen);
            openItem->setTextAlignment(Qt::AlignCenter);

            auto* blkItem = new SortableTableWidgetItem(QString::number(pBlocked));
            blkItem->setData(kSortKeyRole, pBlocked);
            blkItem->setTextAlignment(Qt::AlignCenter);
            if (pBlocked > 0) applyCellTint(blkItem, kCellRed);

            auto* reqItem = new SortableTableWidgetItem(QString::number(pReqCount));
            reqItem->setData(kSortKeyRole, pReqCount);
            reqItem->setTextAlignment(Qt::AlignCenter);

            auto* covItem = new SortableTableWidgetItem();
            covItem->setData(kRoleProgressPct, pCov);
            covItem->setData(kRoleProgressText, QStringLiteral("%1%").arg(pCov));
            covItem->setData(kSortKeyRole, pCov);

            auto* fmItem = new SortableTableWidgetItem(QString::number(pHighFmea));
            fmItem->setData(kSortKeyRole, pHighFmea);
            fmItem->setTextAlignment(Qt::AlignCenter);
            if (pHighFmea > 0) applyCellTint(fmItem, kCellOrange);

            auto* alertItem = new SortableTableWidgetItem(QString::number(pAlerts));
            alertItem->setData(kSortKeyRole, pAlerts);
            alertItem->setTextAlignment(Qt::AlignCenter);
            if (pAlerts > 0) applyCellTint(alertItem, kCellAmber);

            m_subprojectTable->setItem(r, 0, nameItem);
            m_subprojectTable->setItem(r, 1, openItem);
            m_subprojectTable->setItem(r, 2, blkItem);
            m_subprojectTable->setItem(r, 3, reqItem);
            m_subprojectTable->setItem(r, 4, covItem);
            m_subprojectTable->setItem(r, 5, fmItem);
            m_subprojectTable->setItem(r, 6, alertItem);
        }
        m_subprojectTable->setSortingEnabled(true);
    }

    // -------------------------------------------------------------------------
    // 7. Populate Left-Bottom Tab 2: Phase Gate Readiness
    // -------------------------------------------------------------------------
    m_readinessTable->setSortingEnabled(false);
    m_readinessTable->clearSpans();
    if (!activePhase) {
        m_programTabs->setTabText(2, tr("Phase Gate Readiness"));
        m_phaseHeaderLabel->setText(tr("Lifecycle phase guide is disabled for this project."));
        setSingleEmptyRow(m_readinessTable, tr("Enable the Phase Guide in Milestones & Baselines to track gate readiness."));
    } else {
        m_programTabs->setTabText(2, tr("Gate Readiness (%1/%2)").arg(readinessMet).arg(readiness.size()));
        m_phaseHeaderLabel->setText(
            tr("%1 — %2  |  Gate %3: %4")
                .arg(activePhase->code, activePhase->name,
                     activePhase->gateReview.gateCode, activePhase->gateReview.status));

        if (readiness.isEmpty()) {
            setSingleEmptyRow(m_readinessTable, tr("No automated readiness criteria defined for this phase."));
        } else {
            m_readinessTable->setRowCount(readiness.size());
            for (int r = 0; r < readiness.size(); ++r) {
                const auto& rr = readiness[r];
                auto* critItem = new SortableTableWidgetItem(rr.label);
                critItem->setData(kSortKeyRole, rr.label);

                auto* measItem = new SortableTableWidgetItem(rr.detail.isEmpty()
                    ? QStringLiteral("%1 / %2").arg(rr.actualValue).arg(rr.threshold)
                    : rr.detail);
                measItem->setData(kSortKeyRole, rr.actualValue);
                measItem->setTextAlignment(Qt::AlignCenter);

                auto* stItem = new SortableTableWidgetItem(rr.met ? tr("Met") : tr("Pending"));
                stItem->setData(kSortKeyRole, rr.met ? 1 : 0);
                stItem->setTextAlignment(Qt::AlignCenter);
                applyCellTint(stItem, rr.met ? kCellGreen : kCellAmber);

                m_readinessTable->setItem(r, 0, critItem);
                m_readinessTable->setItem(r, 1, measItem);
                m_readinessTable->setItem(r, 2, stItem);
            }
            m_readinessTable->setSortingEnabled(true);
        }
    }

    // -------------------------------------------------------------------------
    // 8. Populate Right-Top: Engineering Health Bars
    // -------------------------------------------------------------------------
    m_healthWorkBar->setValue(workDonePct);
    m_healthWorkPct->setText(QStringLiteral("%1%").arg(workDonePct));
    m_healthWorkLabel->setText(tr("%1/%2 done (%3 blk)").arg(workDone).arg(workTotal).arg(workBlocked));

    m_healthReqBar->setValue(reqCovPct);
    m_healthReqPct->setText(QStringLiteral("%1%").arg(reqCovPct));
    m_healthReqLabel->setText(tr("%1/%2 cov (%3 appr)").arg(reqCovered).arg(reqTotal).arg(reqApproved));

    m_healthTestBar->setValue(tcPassPct);
    m_healthTestPct->setText(QStringLiteral("%1%").arg(tcPassPct));
    m_healthTestLabel->setText(tcBlocked > 0
        ? tr("%1P/%2F/%3B/%4NR").arg(tcPass).arg(tcFail).arg(tcBlocked).arg(tcNotRun)
        : tr("%1P / %2F / %3NR").arg(tcPass).arg(tcFail).arg(tcNotRun));
    m_healthTestLabel->setToolTip(tr("%1 Pass, %2 Fail, %3 Blocked/Cond, %4 Not Run")
                                      .arg(tcPass).arg(tcFail).arg(tcBlocked).arg(tcNotRun));

    m_healthFmeaBar->setValue(fmeaMitPct);
    m_healthFmeaPct->setText(QStringLiteral("%1%").arg(fmeaMitPct));
    m_healthFmeaLabel->setText(tr("%1H • %2M • %3L").arg(fmeaHigh).arg(fmeaMed).arg(fmeaLow));
    m_healthFmeaLabel->setToolTip(tr("%1 High AP, %2 Medium AP, %3 Low AP (%4% mitigated/verified)")
                                      .arg(fmeaHigh).arg(fmeaMed).arg(fmeaLow).arg(fmeaMitPct));

    m_healthGateBar->setValue(gatePct);
    m_healthGatePct->setText(activePhase ? QStringLiteral("%1%").arg(gatePct) : QStringLiteral("—"));
    m_healthGateLabel->setText(activePhase
        ? tr("%1/%2 (%3)").arg(readinessMet).arg(readiness.size()).arg(activePhase->gateReview.gateCode)
        : tr("Disabled"));

    // -------------------------------------------------------------------------
    // 9. Populate Right-Middle: High-Priority FMEA Table
    // -------------------------------------------------------------------------
    const bool showingMedFallback = highRiskList.isEmpty() && !medRiskList.isEmpty();
    const QList<FmeaItem>& shownFmea = showingMedFallback ? medRiskList : highRiskList;

    m_fmeaBox->setTitle(showingMedFallback
        ? tr("Top Failure Modes — Medium AP (%1)").arg(medRiskList.size())
        : tr("High-Priority Failure Modes — FMEA (%1)").arg(highRiskList.size()));
    m_fmeaSummaryLabel->setText(
        tr("%1 High • %2 Med • %3 Low  |  Max RPN: %4")
            .arg(fmeaHigh).arg(fmeaMed).arg(fmeaLow).arg(fmeaMaxRpn));

    m_highRiskTable->setSortingEnabled(false);
    m_highRiskTable->clearSpans();
    if (shownFmea.isEmpty()) {
        setSingleEmptyRow(m_highRiskTable, tr("No High or Medium Action Priority failure modes."));
    } else {
        m_highRiskTable->setRowCount(shownFmea.size());
        for (int r = 0; r < shownFmea.size(); ++r) {
            const auto& f = shownFmea[r];
            const QString ap = f.actionPriority();
            const QString hoverHtml = ArtifactHoverHelper::buildRichHoverHtml(m_ws, f.id);

            auto* idItem = new SortableTableWidgetItem(IconProvider::fmeaFailure(ap), f.id);
            idItem->setData(kRoleArtifactId, f.id);
            idItem->setData(kSortKeyRole, f.id);
            idItem->setToolTip(hoverHtml);

            const QString modeDesc = f.itemComponent.isEmpty()
                ? f.failureMode
                : QStringLiteral("%1 — %2").arg(f.itemComponent, f.failureMode);
            auto* descItem = new SortableTableWidgetItem(modeDesc);
            descItem->setData(kSortKeyRole, modeDesc);
            descItem->setToolTip(hoverHtml);

            auto* sodItem = new SortableTableWidgetItem(
                QStringLiteral("%1·%2·%3").arg(f.severity).arg(f.occurrence).arg(f.detection));
            sodItem->setData(kSortKeyRole, f.severity * 100 + f.occurrence * 10 + f.detection);
            sodItem->setTextAlignment(Qt::AlignCenter);

            auto* rpnItem = new SortableTableWidgetItem(QString::number(f.rpn()));
            rpnItem->setData(kSortKeyRole, f.rpn());
            rpnItem->setTextAlignment(Qt::AlignCenter);
            rpnItem->setFont(AppSettings::makeBoldFont(m_highRiskTable->font()));

            auto* apItem = new SortableTableWidgetItem(ap);
            apItem->setData(kSortKeyRole, ap == QLatin1String("High") ? 3 : (ap == QLatin1String("Medium") ? 2 : 1));
            apItem->setTextAlignment(Qt::AlignCenter);
            applyCellTint(apItem, fmeaApBgColor(ap));

            auto* stItem = new SortableTableWidgetItem(f.actionStatus);
            stItem->setData(kSortKeyRole, f.actionStatus);
            stItem->setTextAlignment(Qt::AlignCenter);
            applyCellTint(stItem, fmeaActionStatusBgColor(f.actionStatus));

            m_highRiskTable->setItem(r, 0, idItem);
            m_highRiskTable->setItem(r, 1, descItem);
            m_highRiskTable->setItem(r, 2, sodItem);
            m_highRiskTable->setItem(r, 3, rpnItem);
            m_highRiskTable->setItem(r, 4, apItem);
            m_highRiskTable->setItem(r, 5, stItem);
        }
        m_highRiskTable->setSortingEnabled(true);
        m_highRiskTable->sortItems(3, Qt::DescendingOrder);
    }

    // -------------------------------------------------------------------------
    // 10. Populate Right-Bottom: Traceability Attention (Suspect & Broken Links)
    // -------------------------------------------------------------------------
    m_attentionBox->setTitle(tr("Traceability Attention (%1)").arg(attentionLinks.size()));
    m_attentionSummaryLabel->setText(
        totalAlerts == 0
            ? tr("All traceability links are synchronized.")
            : tr("%1 suspect • %2 broken reference(s)").arg(suspectCount).arg(brokenCount));
    m_btnReviewSuspect->setEnabled(suspectCount > 0);

    m_attentionTable->setSortingEnabled(false);
    m_attentionTable->clearSpans();
    if (attentionLinks.isEmpty()) {
        setSingleEmptyRow(m_attentionTable, tr("No suspect or broken traceability links in this scope."));
    } else {
        m_attentionTable->setRowCount(attentionLinks.size());
        for (int r = 0; r < attentionLinks.size(); ++r) {
            const auto& lk = attentionLinks[r];
            const QString srcTip = ArtifactHoverHelper::buildRichHoverHtml(m_ws, lk.sourceId);

            auto* srcItem = new SortableTableWidgetItem(
                lk.broken ? IconProvider::fmeaFailure(QStringLiteral("High")) : IconProvider::suspectLink(),
                lk.sourceId);
            srcItem->setData(kRoleArtifactId, lk.sourceId);
            srcItem->setData(kRoleSecondaryId, lk.targetId);
            srcItem->setData(kSortKeyRole, lk.sourceId);
            srcItem->setToolTip(srcTip);

            auto* relItem = new SortableTableWidgetItem(lk.relation);
            relItem->setData(kSortKeyRole, lk.relation);
            relItem->setTextAlignment(Qt::AlignCenter);

            const QString tgtText = (!lk.broken && !lk.targetTitle.isEmpty())
                ? QStringLiteral("%1 — %2").arg(lk.targetId, lk.targetTitle)
                : lk.targetId;
            auto* tgtItem = new SortableTableWidgetItem(tgtText);
            tgtItem->setData(kSortKeyRole, lk.targetId);
            if (!lk.broken) {
                tgtItem->setToolTip(ArtifactHoverHelper::buildRichHoverHtml(m_ws, lk.targetId));
            } else {
                tgtItem->setToolTip(tr("Target artifact %1 does not exist in workspace.").arg(lk.targetId));
            }

            const QString issueText = lk.broken
                ? tr("Missing Target")
                : QStringLiteral("v%1 → v%2").arg(lk.recordedVersion, lk.currentTargetVersion);
            auto* issueItem = new SortableTableWidgetItem(issueText);
            issueItem->setData(kSortKeyRole, lk.broken ? 0 : 1);
            issueItem->setTextAlignment(Qt::AlignCenter);
            applyCellTint(issueItem, lk.broken ? kCellRed : kCellAmber);

            m_attentionTable->setItem(r, 0, srcItem);
            m_attentionTable->setItem(r, 1, relItem);
            m_attentionTable->setItem(r, 2, tgtItem);
            m_attentionTable->setItem(r, 3, issueItem);
        }
        m_attentionTable->setSortingEnabled(true);
        m_attentionTable->sortItems(3, Qt::AscendingOrder);
    }

    if (m_needsColumnFit && isVisible()) {
        fitAllTables();
        m_needsColumnFit = false;
    }
}

} // namespace plm
