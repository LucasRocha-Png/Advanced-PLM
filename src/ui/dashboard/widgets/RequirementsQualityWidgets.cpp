#include "ui/dashboard/widgets/RequirementsQualityWidgets.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/dashboard/DashboardChartWidgets.h"
#include "ui/dashboard/widgets/DashboardWidgetHelpers.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMap>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {

// ===========================================================================
// 24. requirements_query — Configurable Requirements View (IBM DOORS Next)
// ===========================================================================
class RequirementsQueryWidget : public DashboardWidgetBase {
public:
    RequirementsQueryWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("requirements_query"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* bar = new QHBoxLayout();
        m_summary = new QLabel(this);
        m_summary->setForegroundRole(QPalette::PlaceholderText);
        bar->addWidget(m_summary, 1);

        auto* btnGo = new QToolButton(this);
        btnGo->setIcon(IconProvider::requirements());
        btnGo->setText(tr("Open Requirements"));
        btnGo->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btnGo->setAutoRaise(true);
        connect(btnGo, &QToolButton::clicked, this, [this]() {
            emit requestSwitchModule(ModuleKind::Requirements);
        });
        bar->addWidget(btnGo);
        lay->addLayout(bar);

        m_table = new QTableWidget(this);
        dash::setupCompactArtifactTable(
            m_table, {tr("ID"), tr("Title"), tr("Priority"), tr("Status"), tr("Safety"), tr("Tested")}, this);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 210; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString specId = m_config.value(QStringLiteral("spec_id")).toString();
        const QString special = m_config.value(QStringLiteral("special_filter")).toString();
        const QString statusFilter = m_config.value(QStringLiteral("status")).toString();
        const int maxRows = std::clamp(m_config.value(QStringLiteral("max_rows"), 25).toInt(), 5, 200);

        QSet<QString> suspectIds;
        for (const auto& l : snap.suspectLinks) {
            suspectIds.insert(l.sourceId);
            suspectIds.insert(l.targetId);
        }

        QList<Requirement> rows;
        for (const auto& r : snap.requirements) {
            if (r.itemKind == QLatin1String("Heading")) continue;
            if (!specId.isEmpty() && r.specId != specId) continue;
            if (!statusFilter.isEmpty() && r.status != statusFilter) continue;
            const bool covered = snap.ws && snap.ws->index().hasTestCoverage(r.id);
            if (special == QLatin1String("uncovered") && covered) continue;
            if (special == QLatin1String("suspect") && !suspectIds.contains(r.id)) continue;
            if (special == QLatin1String("safety") &&
                (r.safetyLevel.trimmed().isEmpty() || r.safetyLevel.compare(QLatin1String("QM"), Qt::CaseInsensitive) == 0 ||
                 r.safetyLevel.compare(QLatin1String("None"), Qt::CaseInsensitive) == 0)) {
                continue;
            }
            rows.append(r);
        }

        std::sort(rows.begin(), rows.end(), [](const Requirement& a, const Requirement& b) {
            const int pa = dash::priorityRank(a.priority);
            const int pb = dash::priorityRank(b.priority);
            if (pa != pb) return pa < pb;
            return a.id < b.id;
        });

        const int total = rows.size();
        if (rows.size() > maxRows) rows.resize(maxRows);
        m_summary->setText(tr("%1 requirement(s)").arg(total));

        if (rows.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No requirements match this filter."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            const bool cov = snap.ws && snap.ws->index().hasTestCoverage(r.id);
            auto* idIt = new QTableWidgetItem(IconProvider::reqItem(), r.id);
            idIt->setData(dash::kRoleArtifactId, r.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(r.title));
            m_table->setItem(i, 2, new QTableWidgetItem(r.priority));
            m_table->setItem(i, 3, new QTableWidgetItem(r.status));
            m_table->setItem(i, 4, new QTableWidgetItem(r.safetyLevel));
            auto* covIt = new QTableWidgetItem(cov ? tr("Yes") : tr("Uncovered"));
            covIt->setForeground(semanticStyle(cov ? SemanticTone::MintGreen : SemanticTone::Amber, palette()).bg);
            m_table->setItem(i, 5, covIt);
        }
        m_table->resizeColumnsToContents();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* specCombo = new QComboBox(host);
        specCombo->addItem(tr("All Specifications"), QString());
        for (const auto& sp : snap.reqSpecs) {
            specCombo->addItem(QStringLiteral("%1 — %2").arg(sp.id, sp.title), sp.id);
        }
        int si = specCombo->findData(m_config.value(QStringLiteral("spec_id")).toString());
        if (si >= 0) specCombo->setCurrentIndex(si);

        auto* modeCombo = new QComboBox(host);
        modeCombo->addItem(tr("All Requirements"), QString());
        modeCombo->addItem(tr("Uncovered by Tests"), QStringLiteral("uncovered"));
        modeCombo->addItem(tr("Safety-Critical Only"), QStringLiteral("safety"));
        modeCombo->addItem(tr("Suspect Links Only"), QStringLiteral("suspect"));
        int mi = modeCombo->findData(m_config.value(QStringLiteral("special_filter")).toString());
        if (mi >= 0) modeCombo->setCurrentIndex(mi);

        auto* maxSpin = new QSpinBox(host);
        maxSpin->setRange(5, 200);
        maxSpin->setValue(m_config.value(QStringLiteral("max_rows"), 25).toInt());

        form->addRow(tr("Specification:"), specCombo);
        form->addRow(tr("Focus Filter:"), modeCombo);
        form->addRow(tr("Max Rows:"), maxSpin);

        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, specCombo, modeCombo, maxSpin, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("spec_id"), specCombo->currentData().toString());
            next.insert(QStringLiteral("special_filter"), modeCombo->currentData().toString());
            next.insert(QStringLiteral("max_rows"), maxSpin->value());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    QLabel* m_summary = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 25. requirements_coverage_chart — Requirements Approval & Verification Chart
// ===========================================================================
class RequirementsCoverageChartWidget : public DashboardWidgetBase {
public:
    RequirementsCoverageChartWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("requirements_coverage_chart"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_chart = new BarChartWidget(BarChartWidget::Orientation::Horizontal, this);
        connect(m_chart, &BarChartWidget::barClicked, this, [this](const QString&) {
            emit requestSwitchModule(ModuleKind::Requirements);
        });
        lay->addWidget(m_chart, 1);
    }

    int defaultMinHeight() const override { return 210; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        int total = 0, approved = 0, verified = 0, draft = 0, covered = 0, uncovered = 0;
        for (const auto& r : snap.requirements) {
            if (r.itemKind == QLatin1String("Heading")) continue;
            total++;
            if (r.status == QLatin1String("Verified")) verified++;
            else if (r.status == QLatin1String("Approved")) approved++;
            else draft++;
            if (snap.ws && snap.ws->index().hasTestCoverage(r.id)) covered++;
            else uncovered++;
        }
        if (total == 0) {
            m_chart->setEmptyMessage(tr("No requirements defined yet."));
            m_chart->setItems({});
            return;
        }
        const QPalette pal = palette();
        QList<BarChartItem> bars = {
            {QStringLiteral("covered"),   tr("Test Covered"),   static_cast<double>(covered),   semanticStyle(SemanticTone::MintGreen, pal).bg, {}},
            {QStringLiteral("uncovered"), tr("Uncovered"),      static_cast<double>(uncovered), semanticStyle(SemanticTone::Crimson, pal).bg, {}},
            {QStringLiteral("verified"),  tr("Status: Verified"), static_cast<double>(verified), semanticStyle(SemanticTone::Teal, pal).bg, {}},
            {QStringLiteral("approved"),  tr("Status: Approved"), static_cast<double>(approved), semanticStyle(SemanticTone::SteelBlue, pal).bg, {}},
            {QStringLiteral("draft"),     tr("Draft / Review"), static_cast<double>(draft),     semanticStyle(SemanticTone::Amber, pal).bg, {}}
        };
        m_chart->setItems(bars);
    }

private:
    BarChartWidget* m_chart = nullptr;
};

// ===========================================================================
// 26. req_specs_overview — Requirement Specifications Summary Table
// ===========================================================================
class ReqSpecsOverviewWidget : public DashboardWidgetBase {
public:
    ReqSpecsOverviewWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("req_specs_overview"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        m_table->setColumnCount(5);
        m_table->setHorizontalHeaderLabels({tr("Spec ID"), tr("Title"), tr("Type"), tr("Reqs"), tr("Test Cov %")});
        plm::styleCompactTable(m_table);
        m_table->setMinimumWidth(0);
        m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->setSelectionMode(QAbstractItemView::SingleSelection);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setItemDelegateForColumn(4, new dash::NativeProgressBarDelegate(m_table));
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->verticalHeader()->setVisible(false);
        connect(m_table, &QTableWidget::cellDoubleClicked, this, [this]() {
            emit requestSwitchModule(ModuleKind::Requirements);
        });
        dash::attachArtifactTableContextMenu(m_table, this, &m_ws, ModuleKind::Requirements);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 185; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_ws = snap.ws;
        if (snap.reqSpecs.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No requirement specifications defined."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(snap.reqSpecs.size());
        for (int i = 0; i < snap.reqSpecs.size(); ++i) {
            const auto& sp = snap.reqSpecs[i];
            int cnt = 0, cov = 0;
            for (const auto& r : snap.requirements) {
                if (r.itemKind == QLatin1String("Heading") || r.specId != sp.id) continue;
                cnt++;
                if (snap.ws && snap.ws->index().hasTestCoverage(r.id)) cov++;
            }
            const int pct = cnt > 0 ? (cov * 100) / cnt : 0;
            auto* idIt = new QTableWidgetItem(IconProvider::reqModule(), sp.id);
            idIt->setData(dash::kRoleArtifactId, sp.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(sp.title));
            m_table->setItem(i, 2, new QTableWidgetItem(sp.docType));
            m_table->setItem(i, 3, new QTableWidgetItem(QString::number(cnt)));
            auto* pg = new QTableWidgetItem();
            pg->setData(dash::kRoleProgressPct, pct);
            pg->setData(dash::kRoleProgressText, QStringLiteral("%1% (%2/%3)").arg(pct).arg(cov).arg(cnt));
            m_table->setItem(i, 4, pg);
        }
        m_table->resizeColumnsToContents();
    }

private:
    WorkspaceService* m_ws = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 27. test_execution_chart — Native QPainter Donut Chart (IBM ETM)
// ===========================================================================
class TestExecutionChartWidget : public DashboardWidgetBase {
public:
    TestExecutionChartWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("test_execution_chart"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_donut = new DonutChartWidget(this);
        connect(m_donut, &DonutChartWidget::sliceClicked, this, [this](const QString&) {
            emit requestSwitchModule(ModuleKind::Tests);
        });
        lay->addWidget(m_donut, 1);
    }

    int defaultMinHeight() const override { return 215; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString planId = m_config.value(QStringLiteral("test_plan_id")).toString();
        int pass = 0, fail = 0, blocked = 0, cond = 0, notRun = 0;
        QSet<QString> executedCaseIds;

        for (const auto& ex : snap.testExecutions) {
            if (!planId.isEmpty() && ex.testPlanId != planId) continue;
            executedCaseIds.insert(ex.testCaseId);
            if (ex.overallStatus == QLatin1String("Pass")) pass++;
            else if (ex.overallStatus == QLatin1String("Fail")) fail++;
            else if (ex.overallStatus == QLatin1String("Blocked")) blocked++;
            else if (ex.overallStatus == QLatin1String("ConditionalPass")) cond++;
            else notRun++;
        }
        // Count test cases without any execution as NotRun
        if (planId.isEmpty()) {
            for (const auto& tc : snap.testCases) {
                if (!executedCaseIds.contains(tc.id)) notRun++;
            }
        }
        const int total = pass + fail + blocked + cond + notRun;
        if (total == 0) {
            m_donut->setEmptyMessage(tr("No test cases or executions yet."));
            m_donut->setSlices({});
            return;
        }
        const QPalette pal = palette();
        QList<DonutSlice> slices;
        if (pass > 0)    slices.append({QStringLiteral("Pass"), tr("Pass"), static_cast<double>(pass), semanticStyle(SemanticTone::MintGreen, pal).bg});
        if (fail > 0)    slices.append({QStringLiteral("Fail"), tr("Fail"), static_cast<double>(fail), semanticStyle(SemanticTone::Crimson, pal).bg});
        if (blocked > 0) slices.append({QStringLiteral("Blocked"), tr("Blocked"), static_cast<double>(blocked), semanticStyle(SemanticTone::Amber, pal).bg});
        if (cond > 0)    slices.append({QStringLiteral("ConditionalPass"), tr("Conditional"), static_cast<double>(cond), semanticStyle(SemanticTone::Yellow, pal).bg});
        if (notRun > 0)  slices.append({QStringLiteral("NotRun"), tr("Not Run"), static_cast<double>(notRun), semanticStyle(SemanticTone::MediumGray, pal).bg});

        const int passPct = (pass * 100) / total;
        m_donut->setSlices(slices, QStringLiteral("%1%").arg(passPct), tr("pass rate"));
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);
        auto* combo = new QComboBox(host);
        combo->addItem(tr("All Test Plans"), QString());
        for (const auto& tp : snap.testPlans) combo->addItem(QStringLiteral("%1 — %2").arg(tp.id, tp.title), tp.id);
        int idx = combo->findData(m_config.value(QStringLiteral("test_plan_id")).toString());
        if (idx >= 0) combo->setCurrentIndex(idx);
        form->addRow(tr("Test Plan:"), combo);
        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, combo, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("test_plan_id"), combo->currentData().toString());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    DonutChartWidget* m_donut = nullptr;
};

// ===========================================================================
// 28. test_plans_tracker — Test Plans & Builds Readiness
// ===========================================================================
class TestPlansTrackerWidget : public DashboardWidgetBase {
public:
    TestPlansTrackerWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("test_plans_tracker"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        m_table->setColumnCount(5);
        m_table->setHorizontalHeaderLabels({tr("Plan ID"), tr("Title"), tr("Builds"), tr("Fail/Blk"), tr("Pass Rate")});
        plm::styleCompactTable(m_table);
        m_table->setMinimumWidth(0);
        m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->setSelectionMode(QAbstractItemView::SingleSelection);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setItemDelegateForColumn(4, new dash::NativeProgressBarDelegate(m_table));
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->verticalHeader()->setVisible(false);
        connect(m_table, &QTableWidget::cellDoubleClicked, this, [this]() {
            emit requestSwitchModule(ModuleKind::Tests);
        });
        dash::attachArtifactTableContextMenu(m_table, this, &m_ws, ModuleKind::Tests);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 185; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_ws = snap.ws;
        if (snap.testPlans.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No test plans defined."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(snap.testPlans.size());
        for (int i = 0; i < snap.testPlans.size(); ++i) {
            const auto& tp = snap.testPlans[i];
            int total = 0, pass = 0, bad = 0;
            for (const auto& ex : snap.testExecutions) {
                if (ex.testPlanId != tp.id) continue;
                total++;
                if (ex.overallStatus == QLatin1String("Pass")) pass++;
                else if (ex.overallStatus == QLatin1String("Fail") || ex.overallStatus == QLatin1String("Blocked")) bad++;
            }
            const int pct = total > 0 ? (pass * 100) / total : 0;
            auto* idIt = new QTableWidgetItem(IconProvider::testPlan(), tp.id);
            idIt->setData(dash::kRoleArtifactId, tp.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(tp.title));
            m_table->setItem(i, 2, new QTableWidgetItem(QString::number(tp.buildIds.size())));
            auto* badIt = new QTableWidgetItem(QString::number(bad));
            if (bad > 0) badIt->setForeground(semanticStyle(SemanticTone::Crimson, palette()).bg);
            m_table->setItem(i, 3, badIt);
            auto* pg = new QTableWidgetItem();
            pg->setData(dash::kRoleProgressPct, pct);
            pg->setData(dash::kRoleProgressText, QStringLiteral("%1% (%2/%3)").arg(pct).arg(pass).arg(total));
            m_table->setItem(i, 4, pg);
        }
        m_table->resizeColumnsToContents();
    }

private:
    WorkspaceService* m_ws = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 29. failed_tests_watch — Failed & Blocked Test Executions Triage
// ===========================================================================
class FailedTestsWatchWidget : public DashboardWidgetBase {
public:
    FailedTestsWatchWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("failed_tests_watch"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        dash::setupCompactArtifactTable(
            m_table, {tr("Execution"), tr("Test Case"), tr("Status"), tr("Build / UUT"), tr("Date")}, this);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 185; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        QList<TestExecution> bad;
        for (const auto& ex : snap.testExecutions) {
            if (ex.overallStatus == QLatin1String("Fail") || ex.overallStatus == QLatin1String("Blocked")) {
                bad.append(ex);
            }
        }
        std::sort(bad.begin(), bad.end(), [](const TestExecution& a, const TestExecution& b) {
            return a.executedAt > b.executedAt;
        });
        if (bad.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No failed or blocked test executions."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(bad.size());
        for (int i = 0; i < bad.size(); ++i) {
            const auto& ex = bad[i];
            auto* idIt = new QTableWidgetItem(IconProvider::testResult(ex.overallStatus), ex.id);
            idIt->setData(dash::kRoleArtifactId, ex.testCaseId.isEmpty() ? ex.id : ex.testCaseId);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(ex.testCaseId));
            auto* stIt = new QTableWidgetItem(ex.overallStatus);
            stIt->setForeground(semanticStyle(ex.overallStatus == QLatin1String("Fail") ? SemanticTone::Crimson : SemanticTone::Amber, palette()).bg);
            m_table->setItem(i, 2, stIt);
            const QString env = ex.uutId.isEmpty() ? ex.buildId : QStringLiteral("%1 / %2").arg(ex.buildId, ex.uutId);
            m_table->setItem(i, 3, new QTableWidgetItem(env));
            m_table->setItem(i, 4, new QTableWidgetItem(ex.executedAt.left(10)));
        }
        m_table->resizeColumnsToContents();
    }

private:
    QTableWidget* m_table = nullptr;
};

} // namespace

DashboardWidgetBase* createRequirementsQueryWidget(const QString& id, QWidget* parent)        { return new RequirementsQueryWidget(id, parent); }
DashboardWidgetBase* createRequirementsCoverageChartWidget(const QString& id, QWidget* parent){ return new RequirementsCoverageChartWidget(id, parent); }
DashboardWidgetBase* createReqSpecsOverviewWidget(const QString& id, QWidget* parent)         { return new ReqSpecsOverviewWidget(id, parent); }
DashboardWidgetBase* createTestExecutionChartWidget(const QString& id, QWidget* parent)       { return new TestExecutionChartWidget(id, parent); }
DashboardWidgetBase* createTestPlansTrackerWidget(const QString& id, QWidget* parent)         { return new TestPlansTrackerWidget(id, parent); }
DashboardWidgetBase* createFailedTestsWatchWidget(const QString& id, QWidget* parent)         { return new FailedTestsWatchWidget(id, parent); }

} // namespace plm
