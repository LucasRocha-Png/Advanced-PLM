#include "ui/dashboard/widgets/AgileWorkWidgets.h"
#include "core/service/SprintMetricsService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/dashboard/DashboardChartWidgets.h"
#include "ui/dashboard/widgets/DashboardWidgetHelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace plm {

namespace {

// ===========================================================================
// 16. work_items_query — Configurable Work Items Saved Query Table (IBM EWM)
// ===========================================================================
class WorkItemsQueryWidget : public DashboardWidgetBase {
public:
    WorkItemsQueryWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("work_items_query"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* bar = new QHBoxLayout();
        bar->setSpacing(6);
        m_scopeCombo = new QComboBox(this);
        m_scopeCombo->setObjectName(QStringLiteral("DashboardWorkFilterCombo"));
        m_scopeCombo->addItem(tr("Open Items"), QStringLiteral("open"));
        m_scopeCombo->addItem(tr("Active Sprint"), QStringLiteral("sprint"));
        m_scopeCombo->addItem(tr("High Priority (P1/P2)"), QStringLiteral("high"));
        m_scopeCombo->addItem(tr("Blocked / Overdue"), QStringLiteral("attention"));
        m_scopeCombo->addItem(tr("All Items"), QStringLiteral("all"));
        bar->addWidget(m_scopeCombo);

        m_summaryLbl = new QLabel(this);
        m_summaryLbl->setForegroundRole(QPalette::PlaceholderText);
        bar->addWidget(m_summaryLbl, 1);

        auto* btnTasks = new QToolButton(this);
        btnTasks->setIcon(IconProvider::tasks());
        btnTasks->setText(tr("Open Tasks"));
        btnTasks->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btnTasks->setAutoRaise(true);
        connect(btnTasks, &QToolButton::clicked, this, [this]() {
            emit requestSwitchModule(ModuleKind::Tasks);
        });
        bar->addWidget(btnTasks);
        lay->addLayout(bar);

        m_table = new QTableWidget(this);
        m_table->setObjectName(QStringLiteral("DashboardWorkTable"));
        dash::setupCompactArtifactTable(
            m_table, {tr("ID"), tr("Type"), tr("Summary"), tr("Priority"), tr("Status"), tr("Owner"), tr("Sprint")},
            this);
        lay->addWidget(m_table, 1);

        connect(m_scopeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
            if (m_syncingCombo) return;
            QVariantMap next = m_config;
            next.insert(QStringLiteral("scope"), m_scopeCombo->currentData().toString());
            m_config = next;
            populate();
            if (m_editMode) {
                emit configModified(next);
            }
        });
    }

    int defaultMinHeight() const override { return 230; }

    void applyConfig(const QVariantMap& cfg) override {
        DashboardWidgetBase::applyConfig(cfg);
        m_syncingCombo = true;
        const int idx = m_scopeCombo->findData(m_config.value(QStringLiteral("scope"), QStringLiteral("open")).toString());
        if (idx >= 0) m_scopeCombo->setCurrentIndex(idx);
        m_syncingCombo = false;
        populate();
    }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_lastSnap = snap;
        m_syncingCombo = true;
        const int idx = m_scopeCombo->findData(m_config.value(QStringLiteral("scope"), QStringLiteral("open")).toString());
        if (idx >= 0) m_scopeCombo->setCurrentIndex(idx);
        m_syncingCombo = false;
        populate();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* typeCombo = new QComboBox(host);
        typeCombo->addItem(tr("All Types"), QString());
        for (const QString& t : {QStringLiteral("Epic"), QStringLiteral("Feature"), QStringLiteral("Story"),
                                 QStringLiteral("Task"), QStringLiteral("Defect"), QStringLiteral("ChangeRequest")}) {
            typeCombo->addItem(t, t);
        }
        int ti = typeCombo->findData(m_config.value(QStringLiteral("type_filter")).toString());
        if (ti >= 0) typeCombo->setCurrentIndex(ti);

        auto* ownerEd = new QLineEdit(m_config.value(QStringLiteral("owner_filter")).toString(), host);
        ownerEd->setPlaceholderText(tr("Any owner (or type 'me')"));

        auto* sprintCombo = new QComboBox(host);
        sprintCombo->addItem(tr("Any Sprint"), QString());
        sprintCombo->addItem(tr("Active Sprint"), QStringLiteral("@active"));
        for (const auto& sp : snap.sprints) sprintCombo->addItem(sp.name, sp.name);
        int si = sprintCombo->findData(m_config.value(QStringLiteral("sprint_filter")).toString());
        if (si >= 0) sprintCombo->setCurrentIndex(si);

        auto* textEd = new QLineEdit(m_config.value(QStringLiteral("text_filter")).toString(), host);
        textEd->setPlaceholderText(tr("Filter summary, tag, or discipline..."));

        auto* maxSpin = new QSpinBox(host);
        maxSpin->setRange(5, 200);
        maxSpin->setValue(m_config.value(QStringLiteral("max_rows"), 25).toInt());

        form->addRow(tr("Type:"), typeCombo);
        form->addRow(tr("Owner:"), ownerEd);
        form->addRow(tr("Sprint:"), sprintCombo);
        form->addRow(tr("Search:"), textEd);
        form->addRow(tr("Max Rows:"), maxSpin);

        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, typeCombo, ownerEd, sprintCombo, textEd, maxSpin, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("type_filter"), typeCombo->currentData().toString());
            next.insert(QStringLiteral("owner_filter"), ownerEd->text().trimmed());
            next.insert(QStringLiteral("sprint_filter"), sprintCombo->currentData().toString());
            next.insert(QStringLiteral("text_filter"), textEd->text().trimmed());
            next.insert(QStringLiteral("max_rows"), maxSpin->value());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    void populate() {
        const QString scope = m_config.value(QStringLiteral("scope"), QStringLiteral("open")).toString();
        const QString typeFilter = m_config.value(QStringLiteral("type_filter")).toString();
        const QString ownerFilter = m_config.value(QStringLiteral("owner_filter")).toString().trimmed();
        const QString sprintFilter = m_config.value(QStringLiteral("sprint_filter")).toString();
        const QString textFilter = m_config.value(QStringLiteral("text_filter")).toString().trimmed().toLower();
        const int maxRows = std::clamp(m_config.value(QStringLiteral("max_rows"), 25).toInt(), 5, 200);

        QList<WorkItem> rows;
        for (const auto& w : m_lastSnap.workItems) {
            if (scope == QLatin1String("open") && dash::isWorkItemDone(w.status)) continue;
            if (scope == QLatin1String("sprint") && (m_lastSnap.activeSprintName.isEmpty() || w.sprint != m_lastSnap.activeSprintName)) continue;
            if (scope == QLatin1String("high") && (dash::isWorkItemDone(w.status) || dash::priorityRank(w.priority) > 2)) continue;
            if (scope == QLatin1String("attention") && !(w.status == QLatin1String("Blocked") || (!dash::isWorkItemDone(w.status) && dash::isOverdueIsoDate(w.dueDate)))) continue;

            if (!typeFilter.isEmpty() && w.workItemType != typeFilter) continue;
            if (!ownerFilter.isEmpty()) {
                const QString want = (ownerFilter.compare(QLatin1String("me"), Qt::CaseInsensitive) == 0)
                    ? AppSettings::userName()
                    : ownerFilter;
                if (!w.owner.contains(want, Qt::CaseInsensitive)) continue;
            }
            if (!sprintFilter.isEmpty()) {
                const QString sp = (sprintFilter == QLatin1String("@active")) ? m_lastSnap.activeSprintName : sprintFilter;
                if (w.sprint != sp) continue;
            }
            if (!textFilter.isEmpty()) {
                const bool match = w.id.toLower().contains(textFilter) ||
                                   w.summary.toLower().contains(textFilter) ||
                                   w.discipline.toLower().contains(textFilter) ||
                                   w.subsystem.toLower().contains(textFilter) ||
                                   w.tags.join(QLatin1Char(' ')).toLower().contains(textFilter);
                if (!match) continue;
            }
            rows.append(w);
        }

        std::sort(rows.begin(), rows.end(), [](const WorkItem& a, const WorkItem& b) {
            const bool aBlk = (a.status == QLatin1String("Blocked"));
            const bool bBlk = (b.status == QLatin1String("Blocked"));
            if (aBlk != bBlk) return aBlk;
            const int pa = dash::priorityRank(a.priority);
            const int pb = dash::priorityRank(b.priority);
            if (pa != pb) return pa < pb;
            return a.id < b.id;
        });

        const int totalMatched = rows.size();
        if (rows.size() > maxRows) rows.resize(maxRows);
        m_summaryLbl->setText(tr("%1 item(s)").arg(totalMatched));

        if (rows.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No work items match this query."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const auto& w = rows[i];
            auto* idIt = new QTableWidgetItem(IconProvider::workItemType(w.workItemType), w.id);
            idIt->setData(dash::kRoleArtifactId, w.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(w.workItemType));
            m_table->setItem(i, 2, new QTableWidgetItem(w.summary));
            m_table->setItem(i, 3, new QTableWidgetItem(w.priority));
            auto* stIt = new QTableWidgetItem(w.status);
            if (w.status == QLatin1String("Blocked")) {
                stIt->setForeground(semanticStyle(SemanticTone::Crimson, palette()).bg);
            }
            m_table->setItem(i, 4, stIt);
            m_table->setItem(i, 5, new QTableWidgetItem(w.owner));
            m_table->setItem(i, 6, new QTableWidgetItem(w.sprint));
        }
        m_table->resizeColumnsToContents();
    }

    DashboardDataSnapshot m_lastSnap;
    QComboBox* m_scopeCombo = nullptr;
    QLabel* m_summaryLbl = nullptr;
    QTableWidget* m_table = nullptr;
    bool m_syncingCombo = false;
};

// ===========================================================================
// 17. my_work — Items Assigned to Current Local User (IBM EWM My Work)
// ===========================================================================
class MyWorkWidget : public DashboardWidgetBase {
public:
    MyWorkWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("my_work"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        m_hdr = new QLabel(this);
        m_hdr->setForegroundRole(QPalette::PlaceholderText);
        lay->addWidget(m_hdr);

        m_table = new QTableWidget(this);
        dash::setupCompactArtifactTable(m_table, {tr("ID"), tr("Kind"), tr("Title / Summary"), tr("Priority"), tr("Status")}, this);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 195; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString me = AppSettings::userName().trimmed();
        m_hdr->setText(tr("Assigned to: %1").arg(me.isEmpty() ? tr("(Set profile in Settings)") : me));

        struct Row { QString id; QString kind; QString title; QString prio; QString status; QIcon icon; };
        QList<Row> rows;
        auto matchesMe = [&](const QString& owner) {
            return !me.isEmpty() && owner.compare(me, Qt::CaseInsensitive) == 0;
        };

        for (const auto& w : snap.workItems) {
            if (!dash::isWorkItemDone(w.status) && matchesMe(w.owner)) {
                rows.append({w.id, w.workItemType, w.summary, w.priority, w.status, IconProvider::workItemType(w.workItemType)});
            }
        }
        if (m_config.value(QStringLiteral("include_reqs"), true).toBool()) {
            for (const auto& r : snap.requirements) {
                if (r.itemKind != QLatin1String("Heading") && matchesMe(r.owner)) {
                    rows.append({r.id, tr("Requirement"), r.title, r.priority, r.status, IconProvider::reqItem()});
                }
            }
        }
        if (m_config.value(QStringLiteral("include_fmea"), true).toBool()) {
            for (const auto& m : snap.fmeaMitigations) {
                if (!m.isClosed() && matchesMe(m.owner)) {
                    rows.append({m.id, tr("FMEA Mitigation"), m.title, m.mitigationType, m.status, IconProvider::fmeaMitigation()});
                }
            }
        }

        if (rows.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No open artifacts assigned to %1.").arg(me.isEmpty() ? tr("you") : me));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            auto* idIt = new QTableWidgetItem(rows[i].icon, rows[i].id);
            idIt->setData(dash::kRoleArtifactId, rows[i].id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(rows[i].kind));
            m_table->setItem(i, 2, new QTableWidgetItem(rows[i].title));
            m_table->setItem(i, 3, new QTableWidgetItem(rows[i].prio));
            m_table->setItem(i, 4, new QTableWidgetItem(rows[i].status));
        }
        m_table->resizeColumnsToContents();
    }

private:
    QLabel* m_hdr = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 18. sprint_summary — Active Sprint Banner & Progress
// ===========================================================================
class SprintSummaryWidget : public DashboardWidgetBase {
public:
    SprintSummaryWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("sprint_summary"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(2, 2, 2, 2);
        lay->setSpacing(6);

        auto* top = new QHBoxLayout();
        m_titleLbl = new QLabel(this);
        m_titleLbl->setFont(AppSettings::makeBoldFont(m_titleLbl->font()));
        top->addWidget(m_titleLbl, 1);

        auto* btnJump = new QToolButton(this);
        btnJump->setIcon(IconProvider::sprint());
        btnJump->setText(tr("Manage Sprints"));
        btnJump->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btnJump->setAutoRaise(true);
        connect(btnJump, &QToolButton::clicked, this, [this]() { emit requestJumpToSprints(); });
        top->addWidget(btnJump);
        lay->addLayout(top);

        m_bar = new QProgressBar(this);
        m_bar->setRange(0, 100);
        m_bar->setMaximumHeight(20);
        lay->addWidget(m_bar);

        m_metaLbl = new QLabel(this);
        m_metaLbl->setForegroundRole(QPalette::PlaceholderText);
        m_metaLbl->setWordWrap(true);
        lay->addWidget(m_metaLbl);
    }

    int defaultMinHeight() const override { return 96; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString want = m_config.value(QStringLiteral("sprint")).toString().trimmed();
        const Sprint* sp = nullptr;
        for (const auto& s : snap.sprints) {
            if (!want.isEmpty() && s.name == want) { sp = &s; break; }
            if (want.isEmpty() && s.name == snap.activeSprintName) { sp = &s; break; }
        }
        if (!sp && !snap.sprints.isEmpty()) sp = &snap.sprints.last();
        if (!sp) {
            m_titleLbl->setText(tr("No sprints defined"));
            m_bar->setValue(0);
            m_metaLbl->setText(tr("Create sprints in Schedule to track iteration progress."));
            return;
        }
        const SprintMetrics m = SprintMetricsService::computeSprintMetrics(*sp, snap.workItems);
        const int pct = static_cast<int>(std::round(m.completionPercent));
        m_titleLbl->setText(tr("%1  (%2 → %3)").arg(sp->name, sp->startDate, sp->endDate));
        m_bar->setValue(pct);
        m_bar->setFormat(QStringLiteral("%1%").arg(pct));
        m_metaLbl->setText(
            tr("Items: %1/%2 completed  •  Blocked: %3  •  Story Points: %4/%5  •  Hours: %6h spent / %7h rem")
                .arg(m.completedItems).arg(m.totalItems).arg(m.blockedItems)
                .arg(m.completedPoints).arg(m.totalPoints)
                .arg(m.spentHours, 0, 'f', 1).arg(m.remainingHours, 0, 'f', 1));
    }

private:
    QLabel* m_titleLbl = nullptr;
    QProgressBar* m_bar = nullptr;
    QLabel* m_metaLbl = nullptr;
};

// ===========================================================================
// 19. sprint_burndown_chart — Native QPainter Burndown Chart
// ===========================================================================
class SprintBurndownChartWidget : public DashboardWidgetBase {
public:
    SprintBurndownChartWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("sprint_burndown_chart"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);
        m_subLbl = new QLabel(this);
        m_subLbl->setForegroundRole(QPalette::PlaceholderText);
        lay->addWidget(m_subLbl);
        m_chart = new LineAreaChartWidget(this);
        lay->addWidget(m_chart, 1);
    }

    int defaultMinHeight() const override { return 230; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString want = m_config.value(QStringLiteral("sprint")).toString().trimmed();
        const Sprint* sp = nullptr;
        for (const auto& s : snap.sprints) {
            if (!want.isEmpty() && s.name == want) { sp = &s; break; }
            if (want.isEmpty() && s.name == snap.activeSprintName) { sp = &s; break; }
        }
        if (!sp && !snap.sprints.isEmpty()) sp = &snap.sprints.last();
        if (!sp) {
            m_subLbl->setText(tr("No sprint selected"));
            m_chart->setEmptyMessage(tr("Create a sprint with start & end dates to display the burndown curve."));
            m_chart->setSeries({});
            return;
        }
        const SprintMetrics m = SprintMetricsService::computeSprintMetrics(*sp, snap.workItems);
        m_subLbl->setText(tr("%1 — %2/%3 pts completed").arg(sp->name).arg(m.completedPoints).arg(m.totalPoints));
        QList<LineChartPoint> pts;
        pts.reserve(m.burndown.size());
        for (const auto& bp : m.burndown) {
            LineChartPoint pt;
            pt.label = bp.date.toString(QStringLiteral("MM-dd"));
            pt.idealValue = bp.idealRemaining;
            pt.actualValue = bp.actualRemaining;
            pt.tooltip = tr("%1\nIdeal remaining: %2\nActual remaining: %3")
                             .arg(bp.date.toString(Qt::ISODate))
                             .arg(bp.idealRemaining, 0, 'f', 1)
                             .arg(bp.actualRemaining, 0, 'f', 1);
            pts.append(pt);
        }
        m_chart->setEmptyMessage(tr("No burndown data for %1 (check sprint dates & items).").arg(sp->name));
        m_chart->setSeries(pts, tr("pts"), tr("Ideal"), tr("Actual"));
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);
        auto* combo = new QComboBox(host);
        combo->addItem(tr("Active Sprint (Auto)"), QString());
        for (const auto& s : snap.sprints) combo->addItem(s.name, s.name);
        int idx = combo->findData(m_config.value(QStringLiteral("sprint")).toString());
        if (idx >= 0) combo->setCurrentIndex(idx);
        form->addRow(tr("Sprint:"), combo);
        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, combo, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("sprint"), combo->currentData().toString());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    QLabel* m_subLbl = nullptr;
    LineAreaChartWidget* m_chart = nullptr;
};

// ===========================================================================
// 20. velocity_chart — Native QPainter Team Velocity Bar Chart
// ===========================================================================
class VelocityChartWidget : public DashboardWidgetBase {
public:
    VelocityChartWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("velocity_chart"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_chart = new BarChartWidget(BarChartWidget::Orientation::Vertical, this);
        lay->addWidget(m_chart, 1);
    }

    int defaultMinHeight() const override { return 230; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const auto velMap = SprintMetricsService::computeVelocityBySprint(snap.sprints, snap.workItems);
        const int limit = std::clamp(m_config.value(QStringLiteral("max_sprints"), 8).toInt(), 3, 24);
        QList<BarChartItem> bars;
        const int startIdx = std::max(0, static_cast<int>(snap.sprints.size()) - limit);
        const QColor barCol = semanticStyle(SemanticTone::Teal, palette()).iconFill;
        for (int i = startIdx; i < snap.sprints.size(); ++i) {
            const auto& sp = snap.sprints[i];
            const int pts = velMap.value(sp.name, 0);
            bars.append({sp.name, sp.name, static_cast<double>(pts), barCol,
                         tr("%1: %2 story points completed").arg(sp.name).arg(pts)});
        }
        m_chart->setEmptyMessage(tr("No sprints available to compute team velocity."));
        m_chart->setItems(bars, /*showAverageLine=*/true, tr(" pts"));
    }

private:
    BarChartWidget* m_chart = nullptr;
};

// ===========================================================================
// 21. work_distribution_chart — Work Item Statistics (Bar or Donut)
// ===========================================================================
class WorkDistributionChartWidget : public DashboardWidgetBase {
public:
    WorkDistributionChartWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("work_distribution_chart"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_stack = new QStackedWidget(this);
        m_bar = new BarChartWidget(BarChartWidget::Orientation::Horizontal, m_stack);
        m_donut = new DonutChartWidget(m_stack);
        m_stack->addWidget(m_bar);
        m_stack->addWidget(m_donut);
        lay->addWidget(m_stack, 1);

        connect(m_bar, &BarChartWidget::barClicked, this, [this](const QString&) {
            emit requestSwitchModule(ModuleKind::Tasks);
        });
        connect(m_donut, &DonutChartWidget::sliceClicked, this, [this](const QString&) {
            emit requestSwitchModule(ModuleKind::Tasks);
        });
    }

    int defaultMinHeight() const override { return 210; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString groupBy = m_config.value(QStringLiteral("group_by"), QStringLiteral("status")).toString();
        const QString chartType = m_config.value(QStringLiteral("chart_type"), QStringLiteral("bar")).toString();
        const bool includeDone = m_config.value(QStringLiteral("include_done"), true).toBool();

        QMap<QString, int> counts;
        int total = 0;
        for (const auto& w : snap.workItems) {
            if (!includeDone && dash::isWorkItemDone(w.status)) continue;
            QString k;
            if (groupBy == QLatin1String("priority")) k = w.priority;
            else if (groupBy == QLatin1String("type")) k = w.workItemType;
            else if (groupBy == QLatin1String("discipline")) k = w.discipline;
            else if (groupBy == QLatin1String("subsystem")) k = w.subsystem;
            else if (groupBy == QLatin1String("owner")) k = w.owner;
            else k = w.status;
            if (k.trimmed().isEmpty()) k = tr("(Unset)");
            counts[k]++;
            total++;
        }

        const QList<SemanticTone> paletteCycle = {
            SemanticTone::SteelBlue, SemanticTone::MintGreen, SemanticTone::Amber,
            SemanticTone::Crimson, SemanticTone::Teal, SemanticTone::Plum, SemanticTone::Slate
        };

        QList<QPair<QString, int>> sorted;
        for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) sorted.append({it.key(), it.value()});
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second > b.second; });

        QList<BarChartItem> bars;
        QList<DonutSlice> slices;
        for (int i = 0; i < sorted.size(); ++i) {
            const auto& [k, cnt] = sorted[i];
            SemanticTone tone = paletteCycle[i % paletteCycle.size()];
            if (k == QLatin1String("Blocked") || k.startsWith(QLatin1String("P1"))) tone = SemanticTone::Crimson;
            else if (k == QLatin1String("Resolved") || k == QLatin1String("Verified") || k == QLatin1String("Closed")) tone = SemanticTone::MintGreen;
            else if (k == QLatin1String("InProgress")) tone = SemanticTone::SteelBlue;
            else if (k == QLatin1String("InReview") || k.startsWith(QLatin1String("P2"))) tone = SemanticTone::Amber;

            const QColor col = semanticStyle(tone, palette()).bg;
            bars.append({k, k, static_cast<double>(cnt), col, {}});
            slices.append({k, k, static_cast<double>(cnt), col});
        }

        if (chartType == QLatin1String("donut")) {
            m_stack->setCurrentWidget(m_donut);
            m_donut->setSlices(slices, QString::number(total), groupBy);
        } else {
            m_stack->setCurrentWidget(m_bar);
            m_bar->setItems(bars);
        }
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* grpCombo = new QComboBox(host);
        grpCombo->addItem(tr("Status"), QStringLiteral("status"));
        grpCombo->addItem(tr("Priority"), QStringLiteral("priority"));
        grpCombo->addItem(tr("Work Item Type"), QStringLiteral("type"));
        grpCombo->addItem(tr("Discipline"), QStringLiteral("discipline"));
        grpCombo->addItem(tr("Subsystem"), QStringLiteral("subsystem"));
        grpCombo->addItem(tr("Owner"), QStringLiteral("owner"));
        int gi = grpCombo->findData(m_config.value(QStringLiteral("group_by"), QStringLiteral("status")).toString());
        if (gi >= 0) grpCombo->setCurrentIndex(gi);

        auto* typCombo = new QComboBox(host);
        typCombo->addItem(tr("Horizontal Bars"), QStringLiteral("bar"));
        typCombo->addItem(tr("Donut Chart"), QStringLiteral("donut"));
        int ti = typCombo->findData(m_config.value(QStringLiteral("chart_type"), QStringLiteral("bar")).toString());
        if (ti >= 0) typCombo->setCurrentIndex(ti);

        auto* chkDone = new QCheckBox(tr("Include Completed Items"), host);
        chkDone->setChecked(m_config.value(QStringLiteral("include_done"), true).toBool());

        form->addRow(tr("Group By:"), grpCombo);
        form->addRow(tr("Visual:"), typCombo);
        form->addRow(QString(), chkDone);

        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, grpCombo, typCombo, chkDone, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("group_by"), grpCombo->currentData().toString());
            next.insert(QStringLiteral("chart_type"), typCombo->currentData().toString());
            next.insert(QStringLiteral("include_done"), chkDone->isChecked());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    QStackedWidget* m_stack = nullptr;
    BarChartWidget* m_bar = nullptr;
    DonutChartWidget* m_donut = nullptr;
};

// ===========================================================================
// 22. wsjf_backlog — Ranked SAFe WSJF Priority Backlog
// ===========================================================================
class WsjfBacklogWidget : public DashboardWidgetBase {
public:
    WsjfBacklogWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("wsjf_backlog"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        dash::setupCompactArtifactTable(m_table, {tr("ID"), tr("Type"), tr("Summary"), tr("CoD"), tr("Size"), tr("WSJF")}, this);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 195; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        QList<WorkItem> items;
        for (const auto& w : snap.workItems) {
            if (dash::isWorkItemDone(w.status)) continue;
            if (w.wsjf.value() > 0.0) items.append(w);
        }
        std::sort(items.begin(), items.end(), [](const WorkItem& a, const WorkItem& b) {
            return a.wsjf.value() > b.wsjf.value();
        });
        if (items.size() > 20) items.resize(20);
        if (items.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No open work items with WSJF scores yet."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(items.size());
        for (int i = 0; i < items.size(); ++i) {
            const auto& w = items[i];
            const int cod = w.wsjf.businessValue + w.wsjf.timeCriticality + w.wsjf.riskReduction;
            auto* idIt = new QTableWidgetItem(IconProvider::workItemType(w.workItemType), w.id);
            idIt->setData(dash::kRoleArtifactId, w.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(w.workItemType));
            m_table->setItem(i, 2, new QTableWidgetItem(w.summary));
            m_table->setItem(i, 3, new QTableWidgetItem(QString::number(cod)));
            m_table->setItem(i, 4, new QTableWidgetItem(QString::number(w.wsjf.jobSize)));
            auto* scoreIt = new QTableWidgetItem(QString::number(w.wsjf.value(), 'f', 2));
            scoreIt->setFont(AppSettings::makeBoldFont(scoreIt->font()));
            m_table->setItem(i, 5, scoreIt);
        }
        m_table->resizeColumnsToContents();
    }

private:
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 23. ecr_defect_watch — Open Change Requests (ECR/ECO) & Defects Tracker
// ===========================================================================
class EcrDefectWatchWidget : public DashboardWidgetBase {
public:
    EcrDefectWatchWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("ecr_defect_watch"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        dash::setupCompactArtifactTable(m_table, {tr("ID"), tr("Type"), tr("Summary"), tr("Priority"), tr("Status"), tr("Owner")}, this);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 195; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString mode = m_config.value(QStringLiteral("mode"), QStringLiteral("both")).toString();
        QList<WorkItem> rows;
        for (const auto& w : snap.workItems) {
            if (dash::isWorkItemDone(w.status)) continue;
            const bool isDef = (w.workItemType == QLatin1String("Defect"));
            const bool isCr  = (w.workItemType == QLatin1String("ChangeRequest"));
            if (mode == QLatin1String("defects") && !isDef) continue;
            if (mode == QLatin1String("ecr") && !isCr) continue;
            if (mode == QLatin1String("both") && !isDef && !isCr) continue;
            rows.append(w);
        }
        std::sort(rows.begin(), rows.end(), [](const WorkItem& a, const WorkItem& b) {
            return dash::priorityRank(a.priority) < dash::priorityRank(b.priority);
        });
        if (rows.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No open Change Requests or Defects."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const auto& w = rows[i];
            auto* idIt = new QTableWidgetItem(IconProvider::workItemType(w.workItemType), w.id);
            idIt->setData(dash::kRoleArtifactId, w.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(w.workItemType));
            m_table->setItem(i, 2, new QTableWidgetItem(w.summary));
            m_table->setItem(i, 3, new QTableWidgetItem(w.priority));
            m_table->setItem(i, 4, new QTableWidgetItem(w.status));
            m_table->setItem(i, 5, new QTableWidgetItem(w.owner));
        }
        m_table->resizeColumnsToContents();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);
        auto* combo = new QComboBox(host);
        combo->addItem(tr("Both ECR/ECO & Defects"), QStringLiteral("both"));
        combo->addItem(tr("Defects Only"), QStringLiteral("defects"));
        combo->addItem(tr("Change Requests (ECR/ECO) Only"), QStringLiteral("ecr"));
        int idx = combo->findData(m_config.value(QStringLiteral("mode"), QStringLiteral("both")).toString());
        if (idx >= 0) combo->setCurrentIndex(idx);
        form->addRow(tr("Show:"), combo);
        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, combo, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("mode"), combo->currentData().toString());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    QTableWidget* m_table = nullptr;
};

} // namespace

DashboardWidgetBase* createWorkItemsQueryWidget(const QString& id, QWidget* parent)       { return new WorkItemsQueryWidget(id, parent); }
DashboardWidgetBase* createMyWorkWidget(const QString& id, QWidget* parent)               { return new MyWorkWidget(id, parent); }
DashboardWidgetBase* createSprintSummaryWidget(const QString& id, QWidget* parent)        { return new SprintSummaryWidget(id, parent); }
DashboardWidgetBase* createSprintBurndownChartWidget(const QString& id, QWidget* parent)  { return new SprintBurndownChartWidget(id, parent); }
DashboardWidgetBase* createVelocityChartWidget(const QString& id, QWidget* parent)        { return new VelocityChartWidget(id, parent); }
DashboardWidgetBase* createWorkDistributionChartWidget(const QString& id, QWidget* parent){ return new WorkDistributionChartWidget(id, parent); }
DashboardWidgetBase* createWsjfBacklogWidget(const QString& id, QWidget* parent)          { return new WsjfBacklogWidget(id, parent); }
DashboardWidgetBase* createEcrDefectWatchWidget(const QString& id, QWidget* parent)       { return new EcrDefectWatchWidget(id, parent); }

} // namespace plm
