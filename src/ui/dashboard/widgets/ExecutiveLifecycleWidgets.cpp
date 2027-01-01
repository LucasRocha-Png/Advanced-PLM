#include "ui/dashboard/widgets/ExecutiveLifecycleWidgets.h"
#include "core/service/LifecycleService.h"
#include "core/service/SprintMetricsService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/dashboard/widgets/DashboardWidgetHelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace plm {

namespace {

class ClickableTileFrame : public QFrame {
public:
    explicit ClickableTileFrame(QWidget* parent = nullptr)
        : QFrame(parent) {
        setFrameShape(QFrame::Panel);
        setFrameShadow(QFrame::Raised);
        setLineWidth(1);
        setCursor(Qt::PointingHandCursor);
        setMinimumWidth(0);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    std::function<void()> onClick;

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

struct ComputedKpi {
    QString title;
    QString value;
    QString detail;
    QIcon icon;
    SemanticTone tone = SemanticTone::SteelBlue;
    ModuleKind targetModule = ModuleKind::Tasks;
    bool openSuspects = false;
    int numericPct = 0;
};

ComputedKpi computeMetricByKey(const QString& key, const DashboardDataSnapshot& snap) {
    ComputedKpi k;
    int openWork = 0, blockedWork = 0, doneWork = 0;
    for (const auto& w : snap.workItems) {
        if (dash::isWorkItemDone(w.status)) doneWork++;
        else {
            openWork++;
            if (w.status == QLatin1String("Blocked")) blockedWork++;
        }
    }
    int realReqs = 0, approvedReqs = 0, coveredReqs = 0;
    for (const auto& r : snap.requirements) {
        if (r.itemKind == QLatin1String("Heading")) continue;
        realReqs++;
        if (r.status == QLatin1String("Approved") || r.status == QLatin1String("Verified")) approvedReqs++;
        if (snap.ws && snap.ws->index().hasTestCoverage(r.id)) coveredReqs++;
    }
    int passExec = 0, failExec = 0, blockedExec = 0;
    for (const auto& ex : snap.testExecutions) {
        if (ex.overallStatus == QLatin1String("Pass")) passExec++;
        else if (ex.overallStatus == QLatin1String("Fail")) failExec++;
        else if (ex.overallStatus == QLatin1String("Blocked")) blockedExec++;
    }
    int highAp = 0, unmitHighAp = 0;
    for (const auto& f : snap.fmeaItems) {
        if (f.effectiveActionPriority() == QLatin1String("High")) {
            highAp++;
            if (f.isHighRiskOpen()) unmitHighAp++;
        }
    }

    if (key == QLatin1String("work")) {
        k.title = QObject::tr("Work Items");
        k.value = QStringLiteral("%1 open").arg(openWork);
        k.detail = QObject::tr("%1 done  •  %2 blocked").arg(doneWork).arg(blockedWork);
        k.icon = IconProvider::tasks();
        k.tone = blockedWork > 0 ? SemanticTone::Crimson : SemanticTone::SteelBlue;
        k.targetModule = ModuleKind::Tasks;
        k.numericPct = snap.workItems.isEmpty() ? 100 : (doneWork * 100) / static_cast<int>(snap.workItems.size());
    } else if (key == QLatin1String("requirements")) {
        const int covPct = realReqs > 0 ? (coveredReqs * 100) / realReqs : 0;
        k.title = QObject::tr("Requirements");
        k.value = QStringLiteral("%1% cov").arg(covPct);
        k.detail = QObject::tr("%1 total  •  %2 approved").arg(realReqs).arg(approvedReqs);
        k.icon = IconProvider::requirements();
        k.tone = covPct >= 80 ? SemanticTone::MintGreen : (covPct >= 50 ? SemanticTone::Amber : SemanticTone::Crimson);
        k.targetModule = ModuleKind::Requirements;
        k.numericPct = covPct;
    } else if (key == QLatin1String("verification")) {
        const int totalExec = snap.testExecutions.size();
        const int passPct = totalExec > 0 ? (passExec * 100) / totalExec : 0;
        k.title = QObject::tr("Verification");
        k.value = totalExec > 0 ? QStringLiteral("%1% pass").arg(passPct) : QObject::tr("%1 cases").arg(snap.testCases.size());
        k.detail = QObject::tr("%1 pass  •  %2 fail  •  %3 blk").arg(passExec).arg(failExec).arg(blockedExec);
        k.icon = IconProvider::tests();
        k.tone = failExec > 0 ? SemanticTone::Crimson : (blockedExec > 0 ? SemanticTone::Amber : SemanticTone::MintGreen);
        k.targetModule = ModuleKind::Tests;
        k.numericPct = passPct;
    } else if (key == QLatin1String("fmea")) {
        k.title = QObject::tr("FMEA Risk");
        k.value = QObject::tr("%1 High AP").arg(unmitHighAp);
        k.detail = snap.fmeaMitigations.isEmpty()
            ? QObject::tr("%1 total modes  •  %2 high").arg(snap.fmeaItems.size()).arg(highAp)
            : QObject::tr("%1 modes  •  %2 high  •  %3 mitigations")
                  .arg(snap.fmeaItems.size()).arg(highAp).arg(snap.fmeaMitigations.size());
        k.icon = IconProvider::fmea();
        k.tone = unmitHighAp > 0 ? SemanticTone::Crimson : SemanticTone::MintGreen;
        k.targetModule = ModuleKind::Fmea;
        k.numericPct = highAp > 0 ? ((highAp - unmitHighAp) * 100) / highAp : 100;
    } else if (key == QLatin1String("traceability")) {
        const int susp = snap.suspectLinks.size();
        k.title = QObject::tr("Traceability");
        k.value = susp > 0 ? QObject::tr("%1 suspect").arg(susp) : QObject::tr("%1 links").arg(snap.allLinks.size());
        k.detail = susp > 0 ? QObject::tr("Review required") : QObject::tr("All links verified");
        k.icon = IconProvider::traceability();
        k.tone = susp > 0 ? SemanticTone::Plum : SemanticTone::Teal;
        k.targetModule = ModuleKind::Traceability;
        k.openSuspects = (susp > 0);
        k.numericPct = snap.allLinks.isEmpty() ? 100 : std::max(0, 100 - (susp * 100) / static_cast<int>(snap.allLinks.size()));
    } else if (key == QLatin1String("sprint")) {
        int pct = 0;
        QString sName = snap.activeSprintName;
        for (const auto& sp : snap.sprints) {
            if (sp.name == snap.activeSprintName) {
                const auto m = SprintMetricsService::computeSprintMetrics(sp, snap.workItems);
                pct = static_cast<int>(std::round(m.completionPercent));
                k.detail = QObject::tr("%1/%2 pts  •  %3/%4 items")
                               .arg(m.completedPoints).arg(m.totalPoints)
                               .arg(m.completedItems).arg(m.totalItems);
                break;
            }
        }
        k.title = sName.isEmpty() ? QObject::tr("Active Sprint") : sName;
        k.value = QStringLiteral("%1%").arg(pct);
        if (k.detail.isEmpty()) k.detail = QObject::tr("No active sprint");
        k.icon = IconProvider::sprint();
        k.tone = SemanticTone::SteelBlue;
        k.targetModule = ModuleKind::Lifecycle;
        k.numericPct = pct;
    } else {
        // gate_readiness
        int passRules = 0, totalRules = 0;
        for (const auto& ph : snap.phases) {
            if (ph.id == snap.activePhaseId && snap.ws) {
                const auto results = LifecycleService::evaluateReadiness(ph, snap.ws->index(), snap.projectPath);
                totalRules = results.size();
                for (const auto& rr : results) {
                    if (rr.met) passRules++;
                }
                break;
            }
        }
        const int pct = totalRules > 0 ? (passRules * 100) / totalRules : 100;
        k.title = QObject::tr("Gate Readiness");
        k.value = QStringLiteral("%1%").arg(pct);
        k.detail = QObject::tr("%1/%2 criteria met").arg(passRules).arg(totalRules);
        k.icon = IconProvider::lifecycle();
        k.tone = pct == 100 ? SemanticTone::MintGreen : (pct >= 60 ? SemanticTone::Amber : SemanticTone::Crimson);
        k.targetModule = ModuleKind::Lifecycle;
        k.numericPct = pct;
    }
    return k;
}

// ===========================================================================
// 8. kpi_scorecard — Multi-card Executive KPI Strip
// ===========================================================================
class KpiScorecardWidget : public DashboardWidgetBase {
public:
    KpiScorecardWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("kpi_scorecard"), parent) {
        m_layout = new QHBoxLayout(this);
        m_layout->setContentsMargins(0, 0, 0, 0);
        m_layout->setSpacing(6);
    }

    int defaultMinHeight() const override { return 84; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        while (QLayoutItem* item = m_layout->takeAt(0)) {
            if (QWidget* w = item->widget()) w->deleteLater();
            delete item;
        }

        QStringList metrics = m_config.value(QStringLiteral("metrics")).toStringList();
        if (metrics.isEmpty()) {
            const QVariantList vlist = m_config.value(QStringLiteral("metrics")).toList();
            for (const QVariant& v : vlist) metrics.append(v.toString());
        }
        if (metrics.isEmpty()) {
            metrics = {QStringLiteral("work"), QStringLiteral("requirements"),
                       QStringLiteral("verification"), QStringLiteral("fmea"),
                       QStringLiteral("traceability")};
        }

        for (const QString& key : metrics) {
            const ComputedKpi kpi = computeMetricByKey(key, snap);
            auto* card = new ClickableTileFrame(this);
            card->onClick = [this, kpi]() {
                if (kpi.openSuspects) emit requestOpenSuspectLinks();
                else emit requestSwitchModule(kpi.targetModule);
            };

            auto* cLay = new QHBoxLayout(card);
            cLay->setContentsMargins(0, 0, 8, 0);
            cLay->setSpacing(8);

            auto* bar = new QFrame(card);
            bar->setFixedWidth(4);
            bar->setAutoFillBackground(true);
            QPalette bp = bar->palette();
            bp.setColor(QPalette::Window, semanticStyle(kpi.tone, palette()).bg);
            bar->setPalette(bp);
            cLay->addWidget(bar);

            auto* col = new QVBoxLayout();
            col->setContentsMargins(0, 5, 0, 5);
            col->setSpacing(2);

            auto* top = new QHBoxLayout();
            top->setSpacing(4);
            auto* ic = new QLabel(card);
            ic->setPixmap(kpi.icon.pixmap(14, 14));
            top->addWidget(ic);
            auto* ttl = new QLabel(kpi.title, card);
            ttl->setForegroundRole(QPalette::PlaceholderText);
            top->addWidget(ttl, 1);
            col->addLayout(top);

            auto* val = new QLabel(kpi.value, card);
            QFont vf = AppSettings::makeBoldFont(val->font());
            vf.setPointSizeF(vf.pointSizeF() + 3.0);
            val->setFont(vf);
            col->addWidget(val);

            auto* det = new QLabel(kpi.detail, card);
            QFont df = det->font();
            df.setPointSizeF(std::max(7.5, df.pointSizeF() - 1.0));
            det->setFont(df);
            det->setForegroundRole(QPalette::PlaceholderText);
            col->addWidget(det);

            cLay->addLayout(col, 1);
            m_layout->addWidget(card, 1);
        }
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* lay = new QVBoxLayout(host);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        QStringList cur = m_config.value(QStringLiteral("metrics")).toStringList();
        if (cur.isEmpty()) {
            for (const QVariant& v : m_config.value(QStringLiteral("metrics")).toList()) cur.append(v.toString());
        }
        if (cur.isEmpty()) cur = {QStringLiteral("work"), QStringLiteral("requirements"), QStringLiteral("verification"), QStringLiteral("fmea"), QStringLiteral("traceability")};

        const QList<QPair<QString, QString>> all = {
            {QStringLiteral("work"), tr("Work Items")},
            {QStringLiteral("requirements"), tr("Requirements")},
            {QStringLiteral("verification"), tr("Verification / Tests")},
            {QStringLiteral("fmea"), tr("FMEA Risk")},
            {QStringLiteral("traceability"), tr("Traceability")},
            {QStringLiteral("sprint"), tr("Active Sprint")},
            {QStringLiteral("gate_readiness"), tr("Gate Readiness")}
        };
        auto* checks = new QList<QPair<QString, QCheckBox*>>();
        auto* grid = new QGridLayout();
        for (int i = 0; i < all.size(); ++i) {
            auto* cb = new QCheckBox(all[i].second, host);
            cb->setChecked(cur.contains(all[i].first));
            grid->addWidget(cb, i / 3, i % 3);
            checks->append({all[i].first, cb});
        }
        lay->addLayout(grid);

        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, checks, onApply]() {
            QStringList sel;
            for (const auto& [k, cb] : *checks) {
                if (cb->isChecked()) sel.append(k);
            }
            if (sel.isEmpty()) sel.append(QStringLiteral("work"));
            QVariantMap next = m_config;
            next.insert(QStringLiteral("metrics"), sel);
            onApply(next);
        });
        connect(host, &QObject::destroyed, [checks]() { delete checks; });
        lay->addWidget(btn);
        return host;
    }

private:
    QHBoxLayout* m_layout = nullptr;
};

// ===========================================================================
// 9. metric_tile — Standalone Focused Big Number KPI
// ===========================================================================
class MetricTileWidget : public DashboardWidgetBase {
public:
    MetricTileWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("metric_tile"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setAlignment(Qt::AlignCenter);
        lay->setSpacing(4);

        m_valLbl = new QLabel(QStringLiteral("--"), this);
        QFont vf = AppSettings::makeBoldFont(m_valLbl->font());
        vf.setPointSizeF(vf.pointSizeF() + 10.0);
        m_valLbl->setFont(vf);
        m_valLbl->setAlignment(Qt::AlignCenter);
        lay->addWidget(m_valLbl);

        m_subLbl = new QLabel(this);
        m_subLbl->setAlignment(Qt::AlignCenter);
        m_subLbl->setForegroundRole(QPalette::PlaceholderText);
        lay->addWidget(m_subLbl);

        m_bar = new QProgressBar(this);
        m_bar->setRange(0, 100);
        m_bar->setMaximumHeight(16);
        lay->addWidget(m_bar);
    }

    int defaultMinHeight() const override { return 115; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString key = m_config.value(QStringLiteral("metric"), QStringLiteral("requirements")).toString();
        const ComputedKpi kpi = computeMetricByKey(key, snap);
        m_valLbl->setText(kpi.value);
        m_subLbl->setText(kpi.detail);
        m_bar->setValue(kpi.numericPct);
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);
        auto* combo = new QComboBox(host);
        combo->addItem(tr("Requirements Coverage"), QStringLiteral("requirements"));
        combo->addItem(tr("Work Items"), QStringLiteral("work"));
        combo->addItem(tr("Verification Pass Rate"), QStringLiteral("verification"));
        combo->addItem(tr("FMEA High AP"), QStringLiteral("fmea"));
        combo->addItem(tr("Traceability Health"), QStringLiteral("traceability"));
        combo->addItem(tr("Active Sprint Progress"), QStringLiteral("sprint"));
        combo->addItem(tr("Gate Readiness"), QStringLiteral("gate_readiness"));
        const int idx = combo->findData(m_config.value(QStringLiteral("metric"), QStringLiteral("requirements")).toString());
        if (idx >= 0) combo->setCurrentIndex(idx);
        form->addRow(tr("Metric:"), combo);
        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, combo, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("metric"), combo->currentData().toString());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    QLabel* m_valLbl = nullptr;
    QLabel* m_subLbl = nullptr;
    QProgressBar* m_bar = nullptr;
};

// ===========================================================================
// 10. lifecycle_phases — Interactive Lifecycle Phase Progress Strip
// ===========================================================================
class LifecyclePhasesWidget : public DashboardWidgetBase {
public:
    LifecyclePhasesWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("lifecycle_phases"), parent) {
        setObjectName(QStringLiteral("DashboardPhaseStrip"));
        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        auto* scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        scroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

        auto* host = new QWidget(scroll);
        m_lay = new QHBoxLayout(host);
        m_lay->setContentsMargins(2, 2, 2, 2);
        m_lay->setSpacing(4);
        scroll->setWidget(host);
        outer->addWidget(scroll);
    }

    int defaultMinHeight() const override { return 48; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        while (QLayoutItem* item = m_lay->takeAt(0)) {
            if (QWidget* w = item->widget()) w->deleteLater();
            delete item;
        }
        if (snap.phases.isEmpty()) {
            auto* empty = new QLabel(tr("No lifecycle phases configured for this project."), this);
            empty->setForegroundRole(QPalette::PlaceholderText);
            m_lay->addWidget(empty);
            return;
        }
        for (int i = 0; i < snap.phases.size(); ++i) {
            const auto& ph = snap.phases[i];
            const bool isActive = (ph.id == snap.activePhaseId);
            const bool isPassed = (ph.gateReview.status == QLatin1String("Completed") ||
                                   ph.gateReview.status == QLatin1String("PassedWithWaivers"));
            const QString prefix = isActive ? QStringLiteral("★ ") : (isPassed ? QStringLiteral("✓ ") : QString());
            QString text = prefix + (ph.code.isEmpty() ? ph.name : QStringLiteral("%1 — %2").arg(ph.code, ph.name));
            text.replace(QLatin1Char('&'), QStringLiteral("&&"));
            auto* btn = new QToolButton(this);
            btn->setText(text);
            btn->setToolTip(tr("%1 (%2)\nClick to open Lifecycle & Gate Reviews").arg(ph.name, ph.gateReview.status));
            btn->setAutoRaise(!isActive);
            btn->setCursor(Qt::PointingHandCursor);
            if (isActive) {
                btn->setFont(AppSettings::makeBoldFont(btn->font()));
            }
            connect(btn, &QToolButton::clicked, this, [this]() {
                emit requestSwitchModule(ModuleKind::Lifecycle);
            });
            m_lay->addWidget(btn);
            if (i + 1 < snap.phases.size()) {
                auto* arr = new QLabel(QStringLiteral("→"), this);
                arr->setForegroundRole(QPalette::PlaceholderText);
                m_lay->addWidget(arr);
            }
        }
        m_lay->addStretch(1);
    }

private:
    QHBoxLayout* m_lay = nullptr;
};

// ===========================================================================
// 11. gate_readiness — Phase Gate Readiness Checklist
// ===========================================================================
class GateReadinessWidget : public DashboardWidgetBase {
public:
    GateReadinessWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("gate_readiness"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* top = new QHBoxLayout();
        m_hdrLbl = new QLabel(this);
        m_hdrLbl->setFont(AppSettings::makeBoldFont(m_hdrLbl->font()));
        top->addWidget(m_hdrLbl, 1);
        auto* btnGo = new QToolButton(this);
        btnGo->setIcon(IconProvider::lifecycle());
        btnGo->setText(tr("Open Lifecycle"));
        btnGo->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btnGo->setAutoRaise(true);
        connect(btnGo, &QToolButton::clicked, this, [this]() {
            emit requestSwitchModule(ModuleKind::Lifecycle);
        });
        top->addWidget(btnGo);
        lay->addLayout(top);

        m_table = new QTableWidget(this);
        m_table->setObjectName(QStringLiteral("DashboardReadinessTable"));
        m_table->setColumnCount(3);
        m_table->setHorizontalHeaderLabels({tr("Gate Criterion"), tr("Status"), tr("Observed")});
        plm::styleCompactTable(m_table);
        m_table->setMinimumWidth(0);
        m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->verticalHeader()->setVisible(false);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 190; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString targetPhaseId = m_config.value(QStringLiteral("phase_id")).toString().trimmed();
        const LifecyclePhase* chosen = nullptr;
        for (const auto& ph : snap.phases) {
            if (!targetPhaseId.isEmpty() && ph.id == targetPhaseId) { chosen = &ph; break; }
            if (targetPhaseId.isEmpty() && ph.id == snap.activePhaseId) { chosen = &ph; break; }
        }
        if (!chosen && !snap.phases.isEmpty()) chosen = &snap.phases.first();
        if (!chosen || !snap.ws) {
            m_hdrLbl->setText(tr("No active lifecycle phase"));
            dash::setSingleEmptyRow(m_table, tr("Configure lifecycle phases in Lifecycle module."));
            return;
        }
        const auto results = LifecycleService::evaluateReadiness(*chosen, snap.ws->index(), snap.projectPath);
        int pass = 0;
        for (const auto& r : results) if (r.met) pass++;
        m_hdrLbl->setText(tr("%1 — %2/%3 criteria passed").arg(chosen->name).arg(pass).arg(results.size()));

        if (results.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No automated readiness rules defined for this phase."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(results.size());
        for (int i = 0; i < results.size(); ++i) {
            const auto& r = results[i];
            m_table->setItem(i, 0, new QTableWidgetItem(r.label));
            auto* st = new QTableWidgetItem(r.met ? tr("PASS") : tr("FAIL"));
            st->setForeground(semanticStyle(r.met ? SemanticTone::MintGreen : SemanticTone::Crimson, palette()).bg);
            m_table->setItem(i, 1, st);
            m_table->setItem(i, 2, new QTableWidgetItem(r.detail));
        }
        m_table->resizeColumnsToContents();
    }

private:
    QLabel* m_hdrLbl = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 12. engineering_health — Multi-bar Engineering Health Distribution
// ===========================================================================
class EngineeringHealthWidget : public DashboardWidgetBase {
public:
    EngineeringHealthWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("engineering_health"), parent) {
        auto* grid = new QGridLayout(this);
        grid->setContentsMargins(2, 2, 2, 2);
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(6);

        const QStringList labels = {
            tr("Work Completion"),
            tr("Req Approval"),
            tr("Test Coverage"),
            tr("FMEA Mitigation"),
            tr("Gate Readiness")
        };
        for (int i = 0; i < labels.size(); ++i) {
            auto* lbl = new QLabel(labels[i], this);
            auto* bar = new QProgressBar(this);
            bar->setRange(0, 100);
            bar->setMaximumHeight(18);
            auto* det = new QLabel(this);
            det->setForegroundRole(QPalette::PlaceholderText);
            det->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            det->setMinimumWidth(68);
            grid->addWidget(lbl, i, 0);
            grid->addWidget(bar, i, 1);
            grid->addWidget(det, i, 2);
            m_bars.append(bar);
            m_details.append(det);
        }
        grid->setColumnStretch(1, 1);
    }

    int defaultMinHeight() const override { return 175; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QStringList keys = {
            QStringLiteral("work"),
            QStringLiteral("requirements"),
            QStringLiteral("verification"),
            QStringLiteral("fmea"),
            QStringLiteral("gate_readiness")
        };
        for (int i = 0; i < keys.size() && i < m_bars.size(); ++i) {
            const auto k = computeMetricByKey(keys[i], snap);
            m_bars[i]->setValue(k.numericPct);
            m_details[i]->setText(k.value);
        }
    }

private:
    QList<QProgressBar*> m_bars;
    QList<QLabel*> m_details;
};

// ===========================================================================
// 13. milestones_tracker — Milestones & Gates Table with Native Progress Bar
// ===========================================================================
class MilestonesTrackerWidget : public DashboardWidgetBase {
public:
    MilestonesTrackerWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("milestones_tracker"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        m_table->setObjectName(QStringLiteral("DashboardMilestonesTable"));
        m_table->setColumnCount(5);
        m_table->setHorizontalHeaderLabels({tr("Gate / ID"), tr("Milestone"), tr("Target"), tr("Status"), tr("Progress")});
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
            emit requestSwitchModule(ModuleKind::Lifecycle);
        });
        dash::attachArtifactTableContextMenu(m_table, this, &m_ws, ModuleKind::Lifecycle);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 190; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_ws = snap.ws;
        if (snap.milestones.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No milestones defined."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(snap.milestones.size());
        for (int i = 0; i < snap.milestones.size(); ++i) {
            const auto& ms = snap.milestones[i];
            const MilestoneProgress mp = snap.ws ? snap.ws->index().milestoneProgress(ms.id) : MilestoneProgress{};
            auto* idIt = new QTableWidgetItem(ms.gateCode.isEmpty() ? ms.id : ms.gateCode);
            idIt->setData(dash::kRoleArtifactId, ms.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(ms.title));
            auto* dt = new QTableWidgetItem(ms.targetDate);
            if (ms.status != QLatin1String("Completed") && dash::isOverdueIsoDate(ms.targetDate)) {
                dt->setForeground(semanticStyle(SemanticTone::Crimson, palette()).bg);
            }
            m_table->setItem(i, 2, dt);
            m_table->setItem(i, 3, new QTableWidgetItem(ms.status));
            auto* pg = new QTableWidgetItem();
            pg->setData(dash::kRoleProgressPct, mp.percent());
            pg->setData(dash::kRoleProgressText, QStringLiteral("%1% (%2/%3)").arg(mp.percent()).arg(mp.completedItems).arg(mp.totalItems));
            m_table->setItem(i, 4, pg);
        }
        m_table->resizeColumnsToContents();
    }

private:
    WorkspaceService* m_ws = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 14. subproject_rollup — Subproject Roll-up Hierarchy Table
// ===========================================================================
class SubprojectRollupWidget : public DashboardWidgetBase {
public:
    SubprojectRollupWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("subproject_rollup"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* top = new QHBoxLayout();
        m_hint = new QLabel(tr("Double-click a subproject to drill down."), this);
        m_hint->setForegroundRole(QPalette::PlaceholderText);
        top->addWidget(m_hint, 1);
        m_btnRoot = new QPushButton(tr("Return to Root"), this);
        m_btnRoot->setFixedHeight(22);
        m_btnRoot->setVisible(false);
        connect(m_btnRoot, &QPushButton::clicked, this, [this]() {
            emit requestSelectProject(QString());
        });
        top->addWidget(m_btnRoot);
        lay->addLayout(top);

        m_table = new QTableWidget(this);
        m_table->setObjectName(QStringLiteral("DashboardSubprojectsTable"));
        m_table->setColumnCount(5);
        m_table->setHorizontalHeaderLabels({tr("Subproject"), tr("Open Work"), tr("Reqs"), tr("Req Cov %"), tr("High FMEA")});
        plm::styleCompactTable(m_table);
        m_table->setMinimumWidth(0);
        m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setItemDelegateForColumn(3, new dash::NativeProgressBarDelegate(m_table));
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->verticalHeader()->setVisible(false);
        connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
            if (auto* it = m_table->item(row, 0)) {
                const QString path = it->data(Qt::UserRole).toString();
                if (!path.isEmpty()) emit requestSelectProject(path);
            }
        });
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 190; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_btnRoot->setVisible(!snap.projectPath.isEmpty());
        if (!snap.ws || !snap.projectNode || snap.projectNode->subprojects.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No child subprojects under this project."));
            return;
        }
        const auto& subs = snap.projectNode->subprojects;
        m_table->clearSpans();
        m_table->setRowCount(subs.size());
        for (int i = 0; i < subs.size(); ++i) {
            const QString sp = subs[i].rawConfig.relativePath;
            const auto items = snap.ws->collectWorkItems(sp, true);
            int openW = 0;
            for (const auto& w : items) if (!dash::isWorkItemDone(w.status)) openW++;
            const auto reqs = snap.ws->collectRequirements(sp, true);
            int reqCnt = 0;
            for (const auto& r : reqs) if (r.itemKind != QLatin1String("Heading")) reqCnt++;
            const int cov = snap.ws->index().requirementTestCoveragePercent(sp);
            const int hiFmea = snap.ws->index().countUnmitigatedHighApFmea(sp);

            auto* nameIt = new QTableWidgetItem(
                QStringLiteral("%1 [%2]").arg(subs[i].rawConfig.name, subs[i].rawConfig.prefix));
            nameIt->setData(Qt::UserRole, sp);
            m_table->setItem(i, 0, nameIt);
            m_table->setItem(i, 1, new QTableWidgetItem(QString::number(openW)));
            m_table->setItem(i, 2, new QTableWidgetItem(QString::number(reqCnt)));
            auto* covIt = new QTableWidgetItem();
            covIt->setData(dash::kRoleProgressPct, cov);
            covIt->setData(dash::kRoleProgressText, QStringLiteral("%1%").arg(cov));
            m_table->setItem(i, 3, covIt);
            m_table->setItem(i, 4, new QTableWidgetItem(QString::number(hiFmea)));
        }
        m_table->resizeColumnsToContents();
    }

private:
    QLabel* m_hint = nullptr;
    QPushButton* m_btnRoot = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 15. baselines_list — Project Baselines & Snapshots
// ===========================================================================
class BaselinesListWidget : public DashboardWidgetBase {
public:
    BaselinesListWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("baselines_list"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        m_table->setColumnCount(4);
        m_table->setHorizontalHeaderLabels({tr("Baseline"), tr("Phase"), tr("Created"), tr("Artifacts")});
        plm::styleCompactTable(m_table);
        m_table->setMinimumWidth(0);
        m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->setSelectionMode(QAbstractItemView::SingleSelection);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->verticalHeader()->setVisible(false);
        connect(m_table, &QTableWidget::cellDoubleClicked, this, [this]() {
            emit requestSwitchModule(ModuleKind::Lifecycle);
        });
        dash::attachArtifactTableContextMenu(m_table, this, &m_ws, ModuleKind::Lifecycle);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 165; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_ws = snap.ws;
        if (snap.baselines.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No baselines captured yet. Create one in Lifecycle."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(snap.baselines.size());
        for (int i = 0; i < snap.baselines.size(); ++i) {
            const auto& b = snap.baselines[snap.baselines.size() - 1 - i];
            auto* bIt = new QTableWidgetItem(b.name.isEmpty() ? b.id : b.name);
            bIt->setData(dash::kRoleArtifactId, b.id);
            m_table->setItem(i, 0, bIt);
            m_table->setItem(i, 1, new QTableWidgetItem(b.phaseId));
            m_table->setItem(i, 2, new QTableWidgetItem(b.createdAt.left(10)));
            m_table->setItem(i, 3, new QTableWidgetItem(QString::number(b.entries.size())));
        }
        m_table->resizeColumnsToContents();
    }

private:
    WorkspaceService* m_ws = nullptr;
    QTableWidget* m_table = nullptr;
};

} // namespace

DashboardWidgetBase* createKpiScorecardWidget(const QString& id, QWidget* parent)       { return new KpiScorecardWidget(id, parent); }
DashboardWidgetBase* createMetricTileWidget(const QString& id, QWidget* parent)         { return new MetricTileWidget(id, parent); }
DashboardWidgetBase* createLifecyclePhasesWidget(const QString& id, QWidget* parent)    { return new LifecyclePhasesWidget(id, parent); }
DashboardWidgetBase* createGateReadinessWidget(const QString& id, QWidget* parent)      { return new GateReadinessWidget(id, parent); }
DashboardWidgetBase* createEngineeringHealthWidget(const QString& id, QWidget* parent)  { return new EngineeringHealthWidget(id, parent); }
DashboardWidgetBase* createMilestonesTrackerWidget(const QString& id, QWidget* parent)  { return new MilestonesTrackerWidget(id, parent); }
DashboardWidgetBase* createSubprojectRollupWidget(const QString& id, QWidget* parent)   { return new SubprojectRollupWidget(id, parent); }
DashboardWidgetBase* createBaselinesListWidget(const QString& id, QWidget* parent)      { return new BaselinesListWidget(id, parent); }

} // namespace plm
