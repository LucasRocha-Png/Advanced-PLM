#include "ui/dashboard/widgets/RiskTraceSystemWidgets.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/dashboard/DashboardChartWidgets.h"
#include "ui/dashboard/widgets/DashboardWidgetHelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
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
// 30. fmea_risk_matrix — Interactive 10x10 Severity x Occurrence Heatmap
// ===========================================================================
class FmeaRiskMatrixWidget : public DashboardWidgetBase {
public:
    FmeaRiskMatrixWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("fmea_risk_matrix"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        m_infoLbl = new QLabel(tr("Click any populated cell to open the highest-RPN failure mode in that cell."), this);
        m_infoLbl->setForegroundRole(QPalette::PlaceholderText);
        m_infoLbl->setWordWrap(true);
        lay->addWidget(m_infoLbl);

        m_heatmap = new RiskMatrixHeatmapWidget(this);
        lay->addWidget(m_heatmap, 1);

        connect(m_heatmap, &RiskMatrixHeatmapWidget::cellClicked, this, [this](int sev, int occ) {
            const QString id = m_topItemInCell[sev][occ];
            if (!id.isEmpty()) {
                emit requestOpenArtifactEditor(id);
            }
        });
    }

    int defaultMinHeight() const override { return 260; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const bool usePost = m_config.value(QStringLiteral("use_post_mitigation"), false).toBool();
        int counts[11][11] = {};
        QString tips[11][11];
        int topRpn[11][11] = {};
        for (int s = 0; s <= 10; ++s)
            for (int o = 0; o <= 10; ++o)
                m_topItemInCell[s][o].clear();

        for (const auto& f : snap.fmeaItems) {
            const int s = std::clamp((usePost && f.hasPostEvaluation()) ? f.postSeverity : f.severity, 1, 10);
            const int o = std::clamp((usePost && f.hasPostEvaluation()) ? f.postOccurrence : f.occurrence, 1, 10);
            const int rpn = (usePost && f.hasPostEvaluation()) ? f.postRpn() : f.rpn();
            counts[s][o]++;
            if (counts[s][o] <= 4) {
                if (!tips[s][o].isEmpty()) tips[s][o] += QLatin1Char('\n');
                tips[s][o] += QStringLiteral("• %1: %2 (RPN %3)").arg(f.id, f.failureMode).arg(rpn);
            }
            if (rpn >= topRpn[s][o]) {
                topRpn[s][o] = rpn;
                m_topItemInCell[s][o] = f.id;
            }
        }
        m_heatmap->setCellCounts(counts, tips);
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);
        auto* chkPost = new QCheckBox(tr("Plot Post-Mitigation S×O when available"), host);
        chkPost->setChecked(m_config.value(QStringLiteral("use_post_mitigation"), false).toBool());
        form->addRow(QString(), chkPost);
        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, chkPost, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("use_post_mitigation"), chkPost->isChecked());
            onApply(next);
        });
        form->addRow(QString(), btn);
        return host;
    }

private:
    QLabel* m_infoLbl = nullptr;
    RiskMatrixHeatmapWidget* m_heatmap = nullptr;
    QString m_topItemInCell[11][11];
};

// ===========================================================================
// 31. fmea_high_risk — High-Priority Failure Modes Watch Table
// ===========================================================================
class FmeaHighRiskWidget : public DashboardWidgetBase {
public:
    FmeaHighRiskWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("fmea_high_risk"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* top = new QHBoxLayout();
        m_summary = new QLabel(this);
        m_summary->setForegroundRole(QPalette::PlaceholderText);
        top->addWidget(m_summary, 1);

        auto* btnGo = new QToolButton(this);
        btnGo->setIcon(IconProvider::fmea());
        btnGo->setText(tr("Open FMEA"));
        btnGo->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btnGo->setAutoRaise(true);
        connect(btnGo, &QToolButton::clicked, this, [this]() {
            emit requestSwitchModule(ModuleKind::Fmea);
        });
        top->addWidget(btnGo);
        lay->addLayout(top);

        m_table = new QTableWidget(this);
        m_table->setObjectName(QStringLiteral("DashboardFmeaTable"));
        dash::setupCompactArtifactTable(
            m_table, {tr("ID"), tr("Component"), tr("Failure Mode"), tr("S/O/D"), tr("RPN"), tr("AP"), tr("Risk Status")},
            this);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 195; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString apFilter = m_config.value(QStringLiteral("ap_filter"), QStringLiteral("High")).toString();
        const int maxRows = std::clamp(m_config.value(QStringLiteral("max_rows"), 15).toInt(), 5, 100);
        const bool onlyOpen = m_config.value(QStringLiteral("only_open"), false).toBool();

        QList<FmeaItem> rows;
        for (const auto& f : snap.fmeaItems) {
            const QString ap = f.effectiveActionPriority();
            if (apFilter == QLatin1String("High") && ap != QLatin1String("High")) continue;
            if (apFilter == QLatin1String("HighMedium") && ap == QLatin1String("Low")) continue;
            if (onlyOpen &&
                (f.riskStatus.compare(QLatin1String("Mitigated"), Qt::CaseInsensitive) == 0 ||
                 f.riskStatus.compare(QLatin1String("Accepted"), Qt::CaseInsensitive) == 0)) {
                continue;
            }
            rows.append(f);
        }
        std::sort(rows.begin(), rows.end(), [](const FmeaItem& a, const FmeaItem& b) {
            const int ra = a.hasPostEvaluation() ? a.postRpn() : a.rpn();
            const int rb = b.hasPostEvaluation() ? b.postRpn() : b.rpn();
            return ra > rb;
        });

        const int total = rows.size();
        if (rows.size() > maxRows) rows.resize(maxRows);
        m_summary->setText(tr("%1 failure mode(s)").arg(total));

        if (rows.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No high-priority failure modes matching filter."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const auto& f = rows[i];
            const QString ap = f.effectiveActionPriority();
            const int rpn = f.hasPostEvaluation() ? f.postRpn() : f.rpn();
            auto* idIt = new QTableWidgetItem(IconProvider::fmeaFailure(ap), f.id);
            idIt->setData(dash::kRoleArtifactId, f.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(f.itemComponent));
            m_table->setItem(i, 2, new QTableWidgetItem(f.failureMode));
            m_table->setItem(i, 3, new QTableWidgetItem(QStringLiteral("%1/%2/%3").arg(f.severity).arg(f.occurrence).arg(f.detection)));
            m_table->setItem(i, 4, new QTableWidgetItem(QString::number(rpn)));
            auto* apIt = new QTableWidgetItem(ap);
            apIt->setForeground(semanticStyle(ap == QLatin1String("High") ? SemanticTone::Crimson
                                              : (ap == QLatin1String("Medium") ? SemanticTone::Amber : SemanticTone::MintGreen),
                                              palette()).bg);
            m_table->setItem(i, 5, apIt);
            m_table->setItem(i, 6, new QTableWidgetItem(f.riskStatus));
        }
        m_table->resizeColumnsToContents();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);
        auto* apCombo = new QComboBox(host);
        apCombo->addItem(tr("High AP Only"), QStringLiteral("High"));
        apCombo->addItem(tr("High + Medium AP"), QStringLiteral("HighMedium"));
        apCombo->addItem(tr("All Failure Modes"), QStringLiteral("All"));
        int idx = apCombo->findData(m_config.value(QStringLiteral("ap_filter"), QStringLiteral("High")).toString());
        if (idx >= 0) apCombo->setCurrentIndex(idx);

        auto* chkOpen = new QCheckBox(tr("Only Unmitigated / Open Actions"), host);
        chkOpen->setChecked(m_config.value(QStringLiteral("only_open"), false).toBool());

        form->addRow(tr("Action Priority:"), apCombo);
        form->addRow(QString(), chkOpen);
        auto* btn = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btn, &QPushButton::clicked, host, [this, apCombo, chkOpen, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("ap_filter"), apCombo->currentData().toString());
            next.insert(QStringLiteral("only_open"), chkOpen->isChecked());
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
// 32. traceability_attention — Suspect & Broken Traceability Links
// ===========================================================================
class TraceabilityAttentionWidget : public DashboardWidgetBase {
public:
    TraceabilityAttentionWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("traceability_attention"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* top = new QHBoxLayout();
        m_summary = new QLabel(this);
        m_summary->setForegroundRole(QPalette::PlaceholderText);
        top->addWidget(m_summary, 1);

        auto* btnReview = new QPushButton(IconProvider::suspectLink(), tr("Review Suspects..."), this);
        btnReview->setFixedHeight(22);
        connect(btnReview, &QPushButton::clicked, this, [this]() { emit requestOpenSuspectLinks(); });
        top->addWidget(btnReview);
        lay->addLayout(top);

        m_table = new QTableWidget(this);
        m_table->setObjectName(QStringLiteral("DashboardAttentionTable"));
        dash::setupCompactArtifactTable(
            m_table, {tr("Source"), tr("Relation"), tr("Target"), tr("Issue")}, this, /*allowSuspectAction=*/true);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 185; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        QSet<QString> existingIds;
        if (snap.ws) existingIds = snap.ws->index().allArtifactIds();

        struct Row { QString src; QString rel; QString tgt; QString issue; bool broken; };
        QList<Row> rows;
        for (const auto& l : snap.allLinks) {
            const bool broken = !existingIds.isEmpty() && !existingIds.contains(l.targetId);
            if (l.suspect || broken) {
                rows.append({l.sourceId, l.relation, l.targetId,
                             broken ? tr("Broken Target") : tr("Suspect (Modified)"), broken});
            }
        }
        m_summary->setText(tr("%1 link issue(s)").arg(rows.size()));
        if (rows.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("All traceability links are clean and verified."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            auto* sIt = new QTableWidgetItem(IconProvider::suspectLink(), rows[i].src);
            sIt->setData(dash::kRoleArtifactId, rows[i].src);
            m_table->setItem(i, 0, sIt);
            m_table->setItem(i, 1, new QTableWidgetItem(rows[i].rel));
            m_table->setItem(i, 2, new QTableWidgetItem(rows[i].tgt));
            auto* iss = new QTableWidgetItem(rows[i].issue);
            iss->setForeground(semanticStyle(rows[i].broken ? SemanticTone::Crimson : SemanticTone::Plum, palette()).bg);
            m_table->setItem(i, 3, iss);
        }
        m_table->resizeColumnsToContents();
    }

private:
    QLabel* m_summary = nullptr;
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 33. traceability_summary — V-Model Traceability Coverage Funnel
// ===========================================================================
class TraceabilitySummaryWidget : public DashboardWidgetBase {
public:
    TraceabilitySummaryWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("traceability_summary"), parent) {
        auto* grid = new QGridLayout(this);
        grid->setContentsMargins(2, 2, 2, 2);
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(6);

        const QStringList labels = {
            tr("Reqs → Tests"),
            tr("Reqs → Traced (Any)"),
            tr("Test Cases → Executed"),
            tr("Work Items → Linked"),
            tr("Clean Links (Non-Suspect)")
        };
        for (int i = 0; i < labels.size(); ++i) {
            auto* lbl = new QLabel(labels[i], this);
            auto* bar = new QProgressBar(this);
            bar->setRange(0, 100);
            bar->setMaximumHeight(18);
            auto* det = new QLabel(this);
            det->setForegroundRole(QPalette::PlaceholderText);
            det->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            det->setMinimumWidth(62);
            grid->addWidget(lbl, i, 0);
            grid->addWidget(bar, i, 1);
            grid->addWidget(det, i, 2);
            m_bars.append(bar);
            m_dets.append(det);
        }
        grid->setColumnStretch(1, 1);
    }

    int defaultMinHeight() const override { return 180; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        QSet<QString> linkedIds;
        for (const auto& l : snap.allLinks) {
            linkedIds.insert(l.sourceId);
            linkedIds.insert(l.targetId);
        }
        int totalReqs = 0, reqTested = 0, reqTraced = 0;
        for (const auto& r : snap.requirements) {
            if (r.itemKind == QLatin1String("Heading")) continue;
            totalReqs++;
            if (snap.ws && snap.ws->index().hasTestCoverage(r.id)) reqTested++;
            if (linkedIds.contains(r.id)) reqTraced++;
        }
        QSet<QString> execTc;
        for (const auto& ex : snap.testExecutions) execTc.insert(ex.testCaseId);
        int tcExec = 0;
        for (const auto& tc : snap.testCases) if (execTc.contains(tc.id)) tcExec++;

        int workLinked = 0;
        for (const auto& w : snap.workItems) if (linkedIds.contains(w.id)) workLinked++;

        const int totalLinks = snap.allLinks.size();
        const int cleanLinks = std::max(0, totalLinks - static_cast<int>(snap.suspectLinks.size()));

        auto setRow = [&](int i, int num, int den) {
            const int pct = den > 0 ? (num * 100) / den : 0;
            m_bars[i]->setValue(pct);
            m_dets[i]->setText(QStringLiteral("%1/%2").arg(num).arg(den));
        };
        setRow(0, reqTested, totalReqs);
        setRow(1, reqTraced, totalReqs);
        setRow(2, tcExec, snap.testCases.size());
        setRow(3, workLinked, snap.workItems.size());
        setRow(4, cleanLinks, totalLinks);
    }

private:
    QList<QProgressBar*> m_bars;
    QList<QLabel*> m_dets;
};

// ===========================================================================
// 34. activity_feed — Recent Activity / Team Event Stream
// ===========================================================================
class ActivityFeedWidget : public DashboardWidgetBase {
public:
    ActivityFeedWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("activity_feed"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        dash::setupCompactArtifactTable(m_table, {tr("ID"), tr("Title"), tr("Status"), tr("Updated")}, this);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 195; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const int maxRows = std::clamp(m_config.value(QStringLiteral("max_rows"), 20).toInt(), 5, 60);
        const int cnt = std::min(maxRows, static_cast<int>(snap.recentActivity.size()));
        if (cnt == 0) {
            dash::setSingleEmptyRow(m_table, tr("No recent artifact activity."));
            return;
        }
        m_table->clearSpans();
        m_table->setRowCount(cnt);
        for (int i = 0; i < cnt; ++i) {
            const auto& a = snap.recentActivity[i];
            auto* idIt = new QTableWidgetItem(IconProvider::artifactType(a.type, a.subType), a.id);
            idIt->setData(dash::kRoleArtifactId, a.id);
            m_table->setItem(i, 0, idIt);
            m_table->setItem(i, 1, new QTableWidgetItem(a.title));
            m_table->setItem(i, 2, new QTableWidgetItem(a.status));
            m_table->setItem(i, 3, new QTableWidgetItem(a.updatedAt.left(16).replace(QLatin1Char('T'), QLatin1Char(' '))));
        }
        m_table->resizeColumnsToContents();
    }

private:
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 35. problems_summary — Workspace Problems, Parse Warnings & Engineering Alerts
// ===========================================================================
class ProblemsSummaryWidget : public DashboardWidgetBase {
public:
    ProblemsSummaryWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("problems_summary"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_list = new QListWidget(this);
        m_list->setFrameShape(QFrame::NoFrame);
        connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
            if (!it) return;
            const QString aid = it->data(Qt::UserRole).toString();
            const int mod = it->data(Qt::UserRole + 1).toInt();
            if (!aid.isEmpty()) emit requestOpenArtifactEditor(aid);
            else if (mod == -2) emit requestOpenSuspectLinks();
            else if (mod >= 0) emit requestSwitchModule(static_cast<ModuleKind>(mod));
        });
        ArtifactContextMenuEngine::attachToList(
            m_list, this, nullptr,
            [](QListWidgetItem* it) {
                return it ? it->data(Qt::UserRole).toString() : QString();
            },
            ArtifactMenuSource::DashboardWidget,
            [this](ArtifactMenuRequest& req, QListWidgetItem* it) {
                if (!it) return;
                const int mod = it->data(Qt::UserRole + 1).toInt();
                const bool isSuspectRow = (mod == -2);
                if (isSuspectRow && req.artifactId.isEmpty()) {
                    req.forceSuspectAction = true;
                    ExtraMenuAction rev;
                    rev.objectName = QStringLiteral("ctx.suspectLinks");
                    rev.text = tr("Review Suspect Links...");
                    rev.icon = IconProvider::suspectLink();
                    rev.triggered = [this]() { emit requestOpenSuspectLinks(); };
                    req.primaryActions.append(rev);
                    return;
                }
                if (req.artifactId.isEmpty()) return;
                req.forceSuspectAction = isSuspectRow || m_suspectArtifactIds.contains(req.artifactId);
                dash::configureDashboardArtifactMenuRequest(req, this, m_list, m_ws);
            });
        lay->addWidget(m_list, 1);
    }

    int defaultMinHeight() const override { return 185; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_ws = snap.ws;
        m_suspectArtifactIds.clear();
        for (const auto& l : snap.suspectLinks) {
            m_suspectArtifactIds.insert(l.sourceId);
            m_suspectArtifactIds.insert(l.targetId);
        }
        m_list->clear();
        auto addAlert = [&](const QIcon& ic, const QString& text, SemanticTone tone, const QString& aid, int mod) {
            auto* it = new QListWidgetItem(ic, text, m_list);
            it->setForeground(semanticStyle(tone, palette()).bg);
            it->setData(Qt::UserRole, aid);
            it->setData(Qt::UserRole + 1, mod);
        };

        if (snap.ws) {
            for (const auto& pw : snap.ws->parseWarnings()) {
                addAlert(IconProvider::fmea(), tr("YAML Parse Warning: %1 — %2").arg(pw.filePath, pw.message),
                         SemanticTone::Crimson, QString(), -1);
            }
        }
        for (const auto& w : snap.workItems) {
            if (w.status == QLatin1String("Blocked")) {
                addAlert(IconProvider::workItemType(w.workItemType),
                         tr("Blocked %1: %2 — %3").arg(w.workItemType, w.id, w.summary),
                         SemanticTone::Crimson, w.id, static_cast<int>(ModuleKind::Tasks));
            }
        }
        for (const auto& f : snap.fmeaItems) {
            if (f.isHighRiskOpen()) {
                addAlert(IconProvider::fmeaFailure(QStringLiteral("High")),
                         tr("Unmitigated High-AP FMEA: %1 — %2 (RPN %3)").arg(f.id, f.failureMode).arg(f.rpn()),
                         SemanticTone::Crimson, f.id, static_cast<int>(ModuleKind::Fmea));
            }
        }
        for (const auto& ms : snap.milestones) {
            if (ms.status != QLatin1String("Completed") && dash::isOverdueIsoDate(ms.targetDate)) {
                addAlert(IconProvider::lifecycle(),
                         tr("Overdue Milestone: %1 (%2)").arg(ms.title, ms.targetDate),
                         SemanticTone::Amber, QString(), static_cast<int>(ModuleKind::Lifecycle));
            }
        }
        if (!snap.suspectLinks.isEmpty()) {
            addAlert(IconProvider::suspectLink(),
                     tr("%1 suspect traceability link(s) require review").arg(snap.suspectLinks.size()),
                     SemanticTone::Plum, QString(), -2);
        }
        if (m_list->count() == 0) {
            auto* ok = new QListWidgetItem(IconProvider::tests(), tr("No active problems or warnings."), m_list);
            ok->setForeground(semanticStyle(SemanticTone::MintGreen, palette()).bg);
        }
    }

private:
    WorkspaceService* m_ws = nullptr;
    QSet<QString> m_suspectArtifactIds;
    QListWidget* m_list = nullptr;
};

// ===========================================================================
// 36. git_status_widget — Compact Git Repository Status Card
// ===========================================================================
class GitStatusWidget : public DashboardWidgetBase {
public:
    GitStatusWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("git_status_widget"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(2, 2, 2, 2);
        lay->setSpacing(6);

        auto* top = new QHBoxLayout();
        m_branchLbl = new QLabel(tr("Git Status"), this);
        m_branchLbl->setFont(AppSettings::makeBoldFont(m_branchLbl->font()));
        top->addWidget(m_branchLbl, 1);

        auto* btnOpen = new QPushButton(tr("Inspect Git Diff..."), this);
        btnOpen->setFixedHeight(22);
        connect(btnOpen, &QPushButton::clicked, this, [this]() { emit requestShowGitStatus(); });
        top->addWidget(btnOpen);
        lay->addLayout(top);

        m_countsLbl = new QLabel(this);
        m_countsLbl->setForegroundRole(QPalette::PlaceholderText);
        m_countsLbl->setWordWrap(true);
        lay->addWidget(m_countsLbl);

        m_filesList = new QListWidget(this);
        m_filesList->setFrameShape(QFrame::NoFrame);
        m_filesList->setMaximumHeight(90);
        lay->addWidget(m_filesList, 1);
    }

    int defaultMinHeight() const override { return 145; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_filesList->clear();
        const auto& g = snap.gitStatus;
        if (!g.available || !g.isRepo) {
            m_branchLbl->setText(tr("Not a Git repository"));
            m_countsLbl->setText(tr("Initialize Git in the workspace folder to track PLM-as-Code history."));
            m_filesList->setVisible(false);
            return;
        }
        m_branchLbl->setText(tr("Branch: %1").arg(g.branch.isEmpty() ? QStringLiteral("HEAD") : g.branch));
        const int totalDirty = g.stagedCount + g.modifiedCount + g.untrackedCount;
        m_countsLbl->setText(
            totalDirty == 0
                ? tr("Working tree clean  •  Ahead %1 / Behind %2").arg(g.aheadCount).arg(g.behindCount)
                : tr("Staged: %1  •  Modified: %2  •  Untracked: %3").arg(g.stagedCount).arg(g.modifiedCount).arg(g.untrackedCount));
        m_filesList->setVisible(!g.changedFiles.isEmpty());
        for (int i = 0; i < std::min(10, static_cast<int>(g.changedFiles.size())); ++i) {
            m_filesList->addItem(g.changedFiles[i]);
        }
    }

private:
    QLabel* m_branchLbl = nullptr;
    QLabel* m_countsLbl = nullptr;
    QListWidget* m_filesList = nullptr;
};

// ===========================================================================
// 37. quick_search_widget — Embedded FTS5 Instant Artifact Search
// ===========================================================================
class QuickSearchWidget : public DashboardWidgetBase {
public:
    QuickSearchWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("quick_search_widget"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        m_edit = new QLineEdit(this);
        m_edit->setPlaceholderText(tr("Search artifacts across workspace (ID, title, statement, tags)..."));
        m_edit->setClearButtonEnabled(true);
        lay->addWidget(m_edit);

        m_results = new QListWidget(this);
        m_results->setFrameShape(QFrame::NoFrame);
        lay->addWidget(m_results, 1);

        connect(m_edit, &QLineEdit::textChanged, this, &QuickSearchWidget::runSearch);
        connect(m_results, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
            if (!it) return;
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) emit requestOpenArtifactEditor(id);
        });
        connect(m_results, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
            if (!it) return;
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) emit artifactSelected(id);
        });
        ArtifactContextMenuEngine::attachToList(
            m_results, this, nullptr,
            [](QListWidgetItem* it) {
                return it ? it->data(Qt::UserRole).toString() : QString();
            },
            ArtifactMenuSource::DashboardWidget,
            [this](ArtifactMenuRequest& req, QListWidgetItem*) {
                if (req.artifactId.isEmpty()) return;
                dash::configureDashboardArtifactMenuRequest(req, this, m_results, m_ws);
            });
    }

    int defaultMinHeight() const override { return 165; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_ws = snap.ws;
        runSearch(m_edit->text());
    }

private:
    void runSearch(const QString& query) {
        m_results->clear();
        if (!m_ws || !m_ws->isOpen()) return;
        const QString q = query.trimmed();
        if (q.isEmpty()) {
            auto* hint = new QListWidgetItem(tr("Type keywords or an Artifact ID to search instantaneously..."), m_results);
            hint->setFlags(Qt::NoItemFlags);
            return;
        }
        const auto hits = m_ws->index().searchArtifacts(q, 25);
        if (hits.isEmpty()) {
            auto* none = new QListWidgetItem(tr("No matching artifacts for \"%1\".").arg(q), m_results);
            none->setFlags(Qt::NoItemFlags);
            return;
        }
        for (const auto& h : hits) {
            auto* it = new QListWidgetItem(
                IconProvider::artifactType(h.type, h.subType),
                QStringLiteral("%1 — %2  [%3]").arg(h.id, h.title, h.status),
                m_results);
            it->setData(Qt::UserRole, h.id);
        }
    }

    WorkspaceService* m_ws = nullptr;
    QLineEdit* m_edit = nullptr;
    QListWidget* m_results = nullptr;
};

} // namespace

DashboardWidgetBase* createFmeaRiskMatrixWidget(const QString& id, QWidget* parent)        { return new FmeaRiskMatrixWidget(id, parent); }
DashboardWidgetBase* createFmeaHighRiskWidget(const QString& id, QWidget* parent)          { return new FmeaHighRiskWidget(id, parent); }
DashboardWidgetBase* createTraceabilityAttentionWidget(const QString& id, QWidget* parent) { return new TraceabilityAttentionWidget(id, parent); }
DashboardWidgetBase* createTraceabilitySummaryWidget(const QString& id, QWidget* parent)   { return new TraceabilitySummaryWidget(id, parent); }
DashboardWidgetBase* createActivityFeedWidget(const QString& id, QWidget* parent)          { return new ActivityFeedWidget(id, parent); }
DashboardWidgetBase* createProblemsSummaryWidget(const QString& id, QWidget* parent)       { return new ProblemsSummaryWidget(id, parent); }
DashboardWidgetBase* createGitStatusWidget(const QString& id, QWidget* parent)             { return new GitStatusWidget(id, parent); }
DashboardWidgetBase* createQuickSearchWidget(const QString& id, QWidget* parent)           { return new QuickSearchWidget(id, parent); }

} // namespace plm
