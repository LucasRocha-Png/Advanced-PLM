#include "ui/docks/WorkbenchBottomDock.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/IconProvider.h"
#include "ui/common/LayoutPersistence.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/docks/WorkbenchDockTitleBar.h"

#include <QComboBox>
#include <QDockWidget>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace plm {

namespace {
constexpr int kRoleArtifactId = Qt::UserRole + 1;
constexpr int kRoleCategory   = Qt::UserRole + 2;
constexpr int kRoleSeverity   = Qt::UserRole + 3;
constexpr int kRoleFilePath   = Qt::UserRole + 4;
constexpr int kRoleIsSuspect  = Qt::UserRole + 5;

QString formatTimestampShort(QString iso) {
    iso = iso.trimmed();
    if (iso.isEmpty()) return {};
    iso.replace(QLatin1Char('T'), QLatin1Char(' '));
    if (iso.endsWith(QLatin1Char('Z'))) iso.chop(1);
    const int dot = iso.indexOf(QLatin1Char('.'));
    if (dot > 0) iso = iso.left(dot);
    return iso;
}
} // namespace

WorkbenchBottomDock::WorkbenchBottomDock(WorkspaceService* workspace, QMainWindow* mainWindow)
    : QObject(mainWindow),
      m_ws(workspace),
      m_mainWindow(mainWindow) {
    setObjectName(QStringLiteral("WorkbenchBottomDock"));

    // ---------------------------------------------------------------------
    // Dock 0: Problems & Warnings
    // ---------------------------------------------------------------------
    m_problemsDock = new QDockWidget(tr("Problems && Warnings (0)"), mainWindow);
    m_problemsDock->setObjectName(QStringLiteral("ProblemsDock"));
    installWorkbenchDockTitleBar(m_problemsDock, Qt::BottomDockWidgetArea);

    auto* problemsPage = new QWidget(m_problemsDock);
    auto* problemsLay = new QVBoxLayout(problemsPage);
    problemsLay->setContentsMargins(4, 4, 4, 4);
    problemsLay->setSpacing(4);

    auto* probBar = new QHBoxLayout();
    probBar->setContentsMargins(0, 0, 0, 0);
    probBar->setSpacing(6);
    probBar->addWidget(new QLabel(tr("Category:"), problemsPage));

    m_problemsFilterCombo = new QComboBox(problemsPage);
    m_problemsFilterCombo->setObjectName(QStringLiteral("ProblemsFilterCombo"));
    m_problemsFilterCombo->addItem(tr("All"), QString());
    m_problemsFilterCombo->addItem(tr("YAML Errors"), QStringLiteral("yaml"));
    m_problemsFilterCombo->addItem(tr("Suspect Links"), QStringLiteral("suspect"));
    m_problemsFilterCombo->addItem(tr("High-AP FMEA"), QStringLiteral("fmea"));
    m_problemsFilterCombo->addItem(tr("Uncovered Requirements"), QStringLiteral("coverage"));
    m_problemsFilterCombo->addItem(tr("Failed / Blocked Tests"), QStringLiteral("tests"));
    probBar->addWidget(m_problemsFilterCombo);
    probBar->addStretch(1);

    m_problemsSummaryLabel = new QLabel(tr("0 items"), problemsPage);
    m_problemsSummaryLabel->setObjectName(QStringLiteral("ProblemsSummaryLabel"));
    m_problemsSummaryLabel->setForegroundRole(QPalette::PlaceholderText);
    probBar->addWidget(m_problemsSummaryLabel);
    problemsLay->addLayout(probBar);

    m_problemsTree = new QTreeWidget(problemsPage);
    m_problemsTree->setObjectName(QStringLiteral("ProblemsTree"));
    m_problemsTree->setColumnCount(5);
    m_problemsTree->setHeaderLabels({
        tr("Severity"), tr("Category"), tr("Description"), tr("Resource / ID"), tr("Project")
    });
    m_problemsTree->setRootIsDecorated(false);
    m_problemsTree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_problemsTree->setUniformRowHeights(true);
    m_problemsTree->setSortingEnabled(true);
    configureInteractiveHeader(m_problemsTree->header(), 50);
    m_problemsTree->setColumnWidth(0, 88);
    m_problemsTree->setColumnWidth(1, 115);
    m_problemsTree->setColumnWidth(2, 420);
    m_problemsTree->setColumnWidth(3, 150);
    ensureGridlineOverlay(m_problemsTree);
    problemsLay->addWidget(m_problemsTree, 1);
    m_problemsDock->setWidget(problemsPage);

    // ---------------------------------------------------------------------
    // Dock 1: Activity Feed
    // ---------------------------------------------------------------------
    m_activityDock = new QDockWidget(tr("Activity Feed"), mainWindow);
    m_activityDock->setObjectName(QStringLiteral("ActivityFeedDock"));
    installWorkbenchDockTitleBar(m_activityDock, Qt::BottomDockWidgetArea);

    auto* activityPage = new QWidget(m_activityDock);
    auto* activityLay = new QVBoxLayout(activityPage);
    activityLay->setContentsMargins(4, 4, 4, 4);
    activityLay->setSpacing(4);

    m_activityTree = new QTreeWidget(activityPage);
    m_activityTree->setObjectName(QStringLiteral("ActivityFeedTree"));
    m_activityTree->setColumnCount(6);
    m_activityTree->setHeaderLabels({
        tr("Updated"), tr("ID"), tr("Title"), tr("Type"), tr("Status"), tr("Project")
    });
    m_activityTree->setRootIsDecorated(false);
    m_activityTree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_activityTree->setUniformRowHeights(true);
    m_activityTree->setSortingEnabled(true);
    configureInteractiveHeader(m_activityTree->header(), 50);
    m_activityTree->setColumnWidth(0, 145);
    m_activityTree->setColumnWidth(1, 130);
    m_activityTree->setColumnWidth(2, 320);
    m_activityTree->setColumnWidth(3, 120);
    m_activityTree->setColumnWidth(4, 100);
    ensureGridlineOverlay(m_activityTree);
    activityLay->addWidget(m_activityTree, 1);
    m_activityDock->setWidget(activityPage);

    // ---------------------------------------------------------------------
    // Dock 2: Traceability
    // ---------------------------------------------------------------------
    m_traceDock = new QDockWidget(tr("Traceability"), mainWindow);
    m_traceDock->setObjectName(QStringLiteral("TraceabilityDock"));
    installWorkbenchDockTitleBar(m_traceDock, Qt::BottomDockWidgetArea);

    auto* tracePage = new QWidget(m_traceDock);
    auto* traceLay = new QVBoxLayout(tracePage);
    traceLay->setContentsMargins(4, 4, 4, 4);
    traceLay->setSpacing(4);

    m_traceHeaderLabel = new QLabel(tr("Select an artifact to inspect its connections."), tracePage);
    m_traceHeaderLabel->setObjectName(QStringLiteral("BottomTraceHeaderLabel"));
    m_traceHeaderLabel->setFont(AppSettings::makeBoldFont(m_traceHeaderLabel->font()));
    m_traceHeaderLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    traceLay->addWidget(m_traceHeaderLabel);

    m_traceTree = new QTreeWidget(tracePage);
    m_traceTree->setObjectName(QStringLiteral("BottomTraceTree"));
    m_traceTree->setColumnCount(5);
    m_traceTree->setHeaderLabels({
        tr("Direction"), tr("Relation"), tr("Linked ID"), tr("Title"), tr("Link Health")
    });
    m_traceTree->setRootIsDecorated(false);
    m_traceTree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_traceTree->setUniformRowHeights(true);
    m_traceTree->setSortingEnabled(true);
    configureInteractiveHeader(m_traceTree->header(), 50);
    m_traceTree->setColumnWidth(0, 100);
    m_traceTree->setColumnWidth(1, 125);
    m_traceTree->setColumnWidth(2, 145);
    m_traceTree->setColumnWidth(3, 340);
    ensureGridlineOverlay(m_traceTree);
    traceLay->addWidget(m_traceTree, 1);
    m_traceDock->setWidget(tracePage);

    // ---------------------------------------------------------------------
    // Dock 3: Git / Status
    // ---------------------------------------------------------------------
    m_gitDock = new QDockWidget(tr("Git / Status"), mainWindow);
    m_gitDock->setObjectName(QStringLiteral("GitStatusDock"));
    installWorkbenchDockTitleBar(m_gitDock, Qt::BottomDockWidgetArea);

    auto* gitPage = new QWidget(m_gitDock);
    auto* gitLay = new QVBoxLayout(gitPage);
    gitLay->setContentsMargins(4, 4, 4, 4);
    gitLay->setSpacing(4);

    auto* gitSplit = new QSplitter(Qt::Horizontal, gitPage);
    gitSplit->setChildrenCollapsible(false);

    auto* gitLeft = new QWidget(gitSplit);
    auto* gitLeftLay = new QVBoxLayout(gitLeft);
    gitLeftLay->setContentsMargins(0, 0, 0, 0);
    gitLeftLay->setSpacing(4);

    auto* gitTopRow = new QHBoxLayout();
    gitTopRow->setContentsMargins(0, 0, 0, 0);
    gitTopRow->setSpacing(6);

    m_gitStatusLabel = new QLabel(tr("Not a Git repository"), gitLeft);
    m_gitStatusLabel->setObjectName(QStringLiteral("BottomGitStatusLabel"));
    m_gitStatusLabel->setFont(AppSettings::makeBoldFont(m_gitStatusLabel->font()));
    m_gitStatusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    gitTopRow->addWidget(m_gitStatusLabel, 1);

    m_gitRefreshBtn = new QPushButton(IconProvider::reload(), tr("Refresh"), gitLeft);
    m_gitRefreshBtn->setObjectName(QStringLiteral("BottomGitRefreshBtn"));
    gitTopRow->addWidget(m_gitRefreshBtn);
    gitLeftLay->addLayout(gitTopRow);

    m_gitFilesTree = new QTreeWidget(gitLeft);
    m_gitFilesTree->setObjectName(QStringLiteral("BottomGitFilesTree"));
    m_gitFilesTree->setColumnCount(2);
    m_gitFilesTree->setHeaderLabels({tr("Status"), tr("File")});
    m_gitFilesTree->setRootIsDecorated(false);
    m_gitFilesTree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_gitFilesTree->setUniformRowHeights(true);
    configureInteractiveHeader(m_gitFilesTree->header(), 50);
    m_gitFilesTree->setColumnWidth(0, 86);
    ensureGridlineOverlay(m_gitFilesTree);
    gitLeftLay->addWidget(m_gitFilesTree, 1);

    m_gitDiffEdit = new QPlainTextEdit(gitSplit);
    m_gitDiffEdit->setObjectName(QStringLiteral("BottomGitDiffEdit"));
    m_gitDiffEdit->setReadOnly(true);
    m_gitDiffEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_gitDiffEdit->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_gitDiffEdit->setPlainText(tr("Select a changed file to inspect its unified Git diff."));

    gitSplit->addWidget(gitLeft);
    gitSplit->addWidget(m_gitDiffEdit);
    gitSplit->setStretchFactor(0, 2);
    gitSplit->setStretchFactor(1, 3);
    bindPersistentSplitter(gitSplit, QStringLiteral("bottom_git"));
    gitLay->addWidget(gitSplit, 1);
    m_gitDock->setWidget(gitPage);

    // Track active tab & emit visibility change notifications
    auto wireDock = [this](QDockWidget* dock, Tab tab) {
        connect(dock, &QDockWidget::visibilityChanged, this, [this, tab](bool visible) {
            if (!m_batchVisibility && visible) {
                m_activeTab = tab;
            }
            if (!m_batchVisibility) {
                emit dockVisibilityChanged();
            }
        });
    };
    wireDock(m_problemsDock, Tab::Problems);
    connect(m_problemsDock, &QDockWidget::topLevelChanged, this, [this](bool) {
        if (!m_problemsDock || !m_problemsTree) return;
        const int total = m_problemsTree->topLevelItemCount();
        m_problemsDock->setWindowTitle(m_problemsDock->isFloating()
            ? tr("Problems & Warnings (%1)").arg(total)
            : tr("Problems && Warnings (%1)").arg(total));
    });
    wireDock(m_activityDock, Tab::Activity);
    wireDock(m_traceDock, Tab::Traceability);
    wireDock(m_gitDock, Tab::Git);

    // Interactive wiring
    connect(m_problemsFilterCombo, &QComboBox::currentIndexChanged, this, &WorkbenchBottomDock::applyProblemsFilter);

    connect(m_problemsTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString id = item->data(0, kRoleArtifactId).toString();
        if (!id.isEmpty()) {
            emit navigateToArtifact(id);
        }
    });

    connect(m_activityTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString id = item->data(0, kRoleArtifactId).toString();
        if (!id.isEmpty()) {
            emit navigateToArtifact(id);
        }
    });

    connect(m_traceTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString id = item->data(0, kRoleArtifactId).toString();
        if (!id.isEmpty()) {
            emit navigateToArtifact(id);
        }
    });

    ArtifactContextMenuEngine::attachToTree(
        m_problemsTree, this, m_ws,
        [](QTreeWidgetItem* item) {
            return item ? item->data(0, kRoleArtifactId).toString() : QString();
        },
        ArtifactMenuSource::BottomDock,
        [this](ArtifactMenuRequest& req, QTreeWidgetItem* item) {
            if (item && item->data(0, kRoleCategory).toString() == QLatin1String("suspect")) {
                req.forceSuspectAction = true;
            }
            req.onMutated = [this](const QString&) { scheduleRefresh(); };
        });

    ArtifactContextMenuEngine::attachToTree(
        m_activityTree, this, m_ws,
        [](QTreeWidgetItem* item) {
            return item ? item->data(0, kRoleArtifactId).toString() : QString();
        },
        ArtifactMenuSource::BottomDock,
        [this](ArtifactMenuRequest& req, QTreeWidgetItem*) {
            req.onMutated = [this](const QString&) { scheduleRefresh(); };
        });

    ArtifactContextMenuEngine::attachToTree(
        m_traceTree, this, m_ws,
        [](QTreeWidgetItem* item) {
            return item ? item->data(0, kRoleArtifactId).toString() : QString();
        },
        ArtifactMenuSource::BottomDock,
        [this](ArtifactMenuRequest& req, QTreeWidgetItem* item) {
            if (item && item->data(0, kRoleIsSuspect).toBool()) {
                req.forceSuspectAction = true;
            }
            req.onMutated = [this](const QString&) { scheduleRefresh(); };
        });

    connect(m_gitRefreshBtn, &QPushButton::clicked, this, &WorkbenchBottomDock::requestGitRefresh);
    connect(m_gitFilesTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        updateGitDiffForItem(item);
    });
    connect(m_gitFilesTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        updateGitDiffForItem(cur);
    });
}

QList<QDockWidget*> WorkbenchBottomDock::allDocks() const {
    return {m_problemsDock, m_activityDock, m_traceDock, m_gitDock};
}

QDockWidget* WorkbenchBottomDock::dockForTab(Tab tab) const {
    switch (tab) {
    case Tab::Problems:     return m_problemsDock;
    case Tab::Activity:     return m_activityDock;
    case Tab::Traceability: return m_traceDock;
    case Tab::Git:          return m_gitDock;
    }
    return m_problemsDock;
}

void WorkbenchBottomDock::dockAndTabifyDefault(QMainWindow* mainWindow) {
    dockAndTabifyBelow(mainWindow, nullptr);
}

void WorkbenchBottomDock::dockAndTabifyBelow(QMainWindow* mainWindow, QDockWidget* anchorDock) {
    if (!mainWindow) mainWindow = m_mainWindow;
    if (!mainWindow) return;

    m_batchVisibility = true;
    for (QDockWidget* d : allDocks()) {
        if (!d) continue;
        d->setFloating(false);
    }
    if (anchorDock && !anchorDock->isFloating()) {
        mainWindow->splitDockWidget(anchorDock, m_problemsDock, Qt::Vertical);
    } else {
        mainWindow->addDockWidget(Qt::BottomDockWidgetArea, m_problemsDock);
    }
    mainWindow->tabifyDockWidget(m_problemsDock, m_activityDock);
    mainWindow->tabifyDockWidget(m_activityDock, m_traceDock);
    mainWindow->tabifyDockWidget(m_traceDock, m_gitDock);
    m_batchVisibility = false;

    if (QDockWidget* active = dockForTab(m_activeTab)) {
        active->raise();
    } else if (m_problemsDock) {
        m_problemsDock->raise();
    }
}

void WorkbenchBottomDock::setScope(const QString& projectPath, bool includeSubprojects) {
    m_projectPath = projectPath;
    m_includeSubs = includeSubprojects;
    refresh();
}

void WorkbenchBottomDock::setCurrentArtifact(const QString& artifactId) {
    m_currentArtifactId = artifactId;
    rebuildTraceabilityTab();
}

void WorkbenchBottomDock::showTab(Tab tab) {
    m_activeTab = tab;
    if (QDockWidget* d = dockForTab(tab)) {
        d->show();
        d->raise();
    }
}

void WorkbenchBottomDock::syncActiveTab(Tab tab) {
    if (QDockWidget* d = dockForTab(tab); d && !d->isHidden()) {
        m_activeTab = tab;
        d->raise();
        return;
    }
    constexpr Tab order[] = {Tab::Problems, Tab::Activity, Tab::Traceability, Tab::Git};
    for (Tab candidate : order) {
        if (QDockWidget* d = dockForTab(candidate); d && !d->isHidden()) {
            m_activeTab = candidate;
            return;
        }
    }
    m_activeTab = tab;
}

bool WorkbenchBottomDock::isAnyVisible() const {
    for (QDockWidget* d : allDocks()) {
        if (d && !d->isHidden()) {
            return true;
        }
    }
    return false;
}

void WorkbenchBottomDock::showAll(Tab raiseTab) {
    m_activeTab = raiseTab;
    m_batchVisibility = true;
    for (QDockWidget* d : allDocks()) {
        if (d) d->show();
    }
    if (QDockWidget* target = dockForTab(raiseTab)) {
        target->raise();
    }
    m_batchVisibility = false;
    emit dockVisibilityChanged();
}

void WorkbenchBottomDock::showAll() {
    showAll(m_activeTab);
}

void WorkbenchBottomDock::hideAll() {
    m_batchVisibility = true;
    for (QDockWidget* d : allDocks()) {
        if (d) d->hide();
    }
    m_batchVisibility = false;
    emit dockVisibilityChanged();
}

void WorkbenchBottomDock::toggleGroupVisibility() {
    if (isAnyVisible()) {
        hideAll();
    } else {
        showAll(m_activeTab);
    }
}

void WorkbenchBottomDock::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void WorkbenchBottomDock::refresh() {
    m_refreshPending = false;
    rebuildProblemsTab();
    rebuildActivityTab();
    rebuildTraceabilityTab();
}

bool WorkbenchBottomDock::isInScope(const QString& projPath) const {
    if (m_projectPath.isEmpty()) {
        return m_includeSubs ? true : projPath.isEmpty();
    }
    if (projPath == m_projectPath) return true;
    return m_includeSubs && projPath.startsWith(m_projectPath + QLatin1Char('/'));
}

void WorkbenchBottomDock::rebuildProblemsTab() {
    if (!m_problemsTree) return;
    const bool wasSorting = m_problemsTree->isSortingEnabled();
    m_problemsTree->setSortingEnabled(false);
    m_problemsTree->clear();

    if (!m_ws || !m_ws->isOpen()) {
        if (m_problemsDock) {
            m_problemsDock->setWindowTitle(m_problemsDock->isFloating()
                ? tr("Problems & Warnings (0)")
                : tr("Problems && Warnings (0)"));
        }
        if (m_problemsSummaryLabel) m_problemsSummaryLabel->setText(tr("0 items"));
        m_problemsTree->setSortingEnabled(wasSorting);
        return;
    }

    auto addRow = [&](const QString& severity,
                      const QIcon& icon,
                      const QString& categoryLabel,
                      const QString& categoryKey,
                      const QString& description,
                      const QString& resourceOrId,
                      const QString& projectLabel,
                      const QString& artifactId) {
        auto* row = new QTreeWidgetItem(m_problemsTree);
        row->setText(0, severity);
        row->setIcon(0, icon);
        row->setText(1, categoryLabel);
        row->setText(2, description);
        row->setText(3, resourceOrId);
        row->setText(4, projectLabel);
        row->setData(0, kRoleCategory, categoryKey);
        row->setData(0, kRoleSeverity, severity);
        row->setData(0, kRoleArtifactId, artifactId);
        row->setToolTip(2, description);
        if (severity == QLatin1String("Error")) {
            row->setForeground(0, QColor(180, 35, 24));
        }
    };

    // 1. YAML Parse Warnings
    for (const auto& pw : m_ws->parseWarnings()) {
        addRow(tr("Error"),
               IconProvider::testResult(QStringLiteral("Fail")),
               tr("YAML"),
               QStringLiteral("yaml"),
               pw.message,
               pw.filePath,
               tr("Workspace"),
               QString());
    }

    // 2. Suspect Traceability Links
    for (const auto& s : m_ws->index().allSuspectLinks()) {
        if (!isInScope(s.sourceProject) && !isInScope(s.targetProject)) continue;
        const QString desc = tr("%1 (%2) → %3 — target changed (v%4 → v%5)")
                                 .arg(s.sourceId, s.relation, s.targetId,
                                      s.recordedVersion, s.currentTargetVersion);
        addRow(tr("Warning"),
               IconProvider::suspectLink(),
               tr("Suspect Link"),
               QStringLiteral("suspect"),
               desc,
               s.sourceId,
               m_ws->projectDisplayLabel(s.sourceProject),
               s.sourceId);
    }

    // 3. Open High-AP FMEA Risks
    for (const auto& f : m_ws->collectFmeaItems(m_projectPath, m_includeSubs)) {
        if (!f.isHighRiskOpen()) continue;
        const int effRpn = f.hasPostEvaluation() ? f.postRpn() : f.rpn();
        const QString desc = tr("%1 — %2 (RPN %3 | %4)")
                                 .arg(f.itemComponent, f.failureMode)
                                 .arg(effRpn)
                                 .arg(f.riskStatus);
        addRow(tr("Warning"),
               IconProvider::fmeaFailure(QStringLiteral("High")),
               tr("FMEA High-AP"),
               QStringLiteral("fmea"),
               desc,
               f.id,
               m_ws->projectDisplayLabel(f.projectPath),
               f.id);
    }

    // 4. Uncovered Non-Heading Requirements
    for (const auto& r : m_ws->collectRequirements(m_projectPath, m_includeSubs)) {
        if (r.itemKind == QLatin1String("Heading")) continue;
        if (m_ws->index().hasTestCoverage(r.id)) continue;
        const QString title = r.title.trimmed().isEmpty() ? r.statement.trimmed() : r.title.trimmed();
        addRow(tr("Info"),
               IconProvider::reqItem(),
               tr("Coverage"),
               QStringLiteral("coverage"),
               tr("Requirement has no verifying test case: %1").arg(title),
               r.id,
               m_ws->projectDisplayLabel(r.projectPath),
               r.id);
    }

    // 5. Failed / Blocked Latest Test Cases
    {
        const auto testCases = m_ws->collectTestCases(m_projectPath, m_includeSubs);
        const auto testExecs = m_ws->collectTestExecutions(m_projectPath, m_includeSubs);
        QMap<QString, TestExecution> latestByCase;
        for (const auto& ex : testExecs) {
            auto it = latestByCase.find(ex.testCaseId);
            if (it == latestByCase.end() ||
                ex.executedAt > it->executedAt ||
                (ex.executedAt == it->executedAt && ex.id >= it->id)) {
                latestByCase.insert(ex.testCaseId, ex);
            }
        }
        for (const auto& tc : testCases) {
            const auto it = latestByCase.constFind(tc.id);
            if (it == latestByCase.cend()) continue;
            const QString st = it->overallStatus;
            if (st != QLatin1String("Fail") && st != QLatin1String("Blocked")) continue;

            const bool isFail = (st == QLatin1String("Fail"));
            const QString buildTag = it->buildId.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(it->buildId);
            const QString desc = isFail
                ? tr("Latest execution %1 failed%2: %3").arg(it->id, buildTag, tc.title)
                : tr("Latest execution %1 blocked%2: %3").arg(it->id, buildTag, tc.title);
            addRow(isFail ? tr("Error") : tr("Warning"),
                   IconProvider::testResult(st),
                   isFail ? tr("Failed Test") : tr("Blocked Test"),
                   QStringLiteral("tests"),
                   desc,
                   tc.id,
                   m_ws->projectDisplayLabel(tc.projectPath),
                   tc.id);
        }
    }

    const int total = m_problemsTree->topLevelItemCount();
    if (m_problemsDock) {
        m_problemsDock->setWindowTitle(m_problemsDock->isFloating()
            ? tr("Problems & Warnings (%1)").arg(total)
            : tr("Problems && Warnings (%1)").arg(total));
    }
    m_problemsTree->setSortingEnabled(wasSorting);
    applyProblemsFilter();
}

void WorkbenchBottomDock::applyProblemsFilter() {
    if (!m_problemsTree || !m_problemsFilterCombo) return;
    const QString filterKey = m_problemsFilterCombo->currentData().toString();
    int visible = 0;
    int errCount = 0;
    int warnCount = 0;
    int infoCount = 0;

    for (int i = 0; i < m_problemsTree->topLevelItemCount(); ++i) {
        auto* item = m_problemsTree->topLevelItem(i);
        const QString cat = item->data(0, kRoleCategory).toString();
        const bool show = filterKey.isEmpty() || (cat == filterKey);
        item->setHidden(!show);
        if (show) {
            ++visible;
            const QString sev = item->data(0, kRoleSeverity).toString();
            if (sev == tr("Error")) ++errCount;
            else if (sev == tr("Warning")) ++warnCount;
            else ++infoCount;
        }
    }

    if (m_problemsSummaryLabel) {
        m_problemsSummaryLabel->setText(
            tr("%1 shown (%2 Errors, %3 Warnings, %4 Info)")
                .arg(visible).arg(errCount).arg(warnCount).arg(infoCount));
    }
}

void WorkbenchBottomDock::rebuildActivityTab() {
    if (!m_activityTree) return;
    const bool wasSorting = m_activityTree->isSortingEnabled();
    m_activityTree->setSortingEnabled(false);
    m_activityTree->clear();

    if (!m_ws || !m_ws->isOpen()) {
        m_activityTree->setSortingEnabled(wasSorting);
        return;
    }

    const int queryLimit = m_includeSubs ? 50 : 150;
    const auto recent = m_ws->index().recentActivity(queryLimit, m_projectPath);
    int added = 0;
    for (const auto& a : recent) {
        if (!m_includeSubs && a.projectPath != m_projectPath) continue;
        const QString projLabel = m_ws->projectDisplayLabel(a.projectPath);
        const QString dispId = formatArtifactDisplayId(a.id, a.type, projLabel, a.projectPath);
        auto* row = new QTreeWidgetItem(m_activityTree);
        row->setText(0, formatTimestampShort(a.updatedAt));
        row->setText(1, dispId);
        row->setIcon(1, IconProvider::artifactType(a.type, a.subType));
        row->setText(2, a.title);
        row->setText(3, artifactTypeDisplayName(a.type));
        row->setText(4, a.status);
        row->setText(5, projLabel);
        row->setData(0, kRoleArtifactId, a.id);
        if (++added >= 50) break;
    }

    m_activityTree->setSortingEnabled(wasSorting);
}

void WorkbenchBottomDock::rebuildTraceabilityTab() {
    if (!m_traceTree || !m_traceHeaderLabel) return;
    const bool wasSorting = m_traceTree->isSortingEnabled();
    m_traceTree->setSortingEnabled(false);
    m_traceTree->clear();

    if (!m_ws || !m_ws->isOpen() || m_currentArtifactId.isEmpty()) {
        m_traceHeaderLabel->setText(tr("Select an artifact to inspect its connections."));
        m_traceTree->setSortingEnabled(wasSorting);
        return;
    }

    const auto sum = m_ws->index().findArtifact(m_currentArtifactId);
    if (!sum) {
        m_traceHeaderLabel->setText(tr("Traceability for %1").arg(m_currentArtifactId));
        m_traceTree->setSortingEnabled(wasSorting);
        return;
    }

    const QString curProj = m_ws->projectDisplayLabel(sum->projectPath);
    const QString curDisp = formatArtifactDisplayId(sum->id, sum->type, curProj, sum->projectPath);
    m_traceHeaderLabel->setText(tr("Traceability for %1 — %2").arg(curDisp, sum->title));

    auto addLinkRow = [&](const QString& direction,
                          const QIcon& dirIcon,
                          const QString& relation,
                          const QString& linkedId,
                          const QString& linkedDispId,
                          const QString& linkedTitle,
                          const IndexedLinkRecord& rec) {
        auto* row = new QTreeWidgetItem(m_traceTree);
        row->setText(0, direction);
        row->setIcon(0, dirIcon);
        row->setText(1, relation);
        row->setText(2, linkedDispId);
        row->setText(3, linkedTitle);
        row->setData(0, kRoleArtifactId, linkedId);
        row->setData(0, kRoleIsSuspect, rec.suspect && !rec.broken);
        if (rec.broken) {
            row->setText(4, tr("BROKEN"));
            row->setIcon(4, IconProvider::testResult(QStringLiteral("Fail")));
            row->setForeground(4, QColor(180, 35, 24));
        } else if (rec.suspect) {
            row->setText(4, tr("SUSPECT"));
            row->setIcon(4, IconProvider::suspectLink());
            row->setBackground(4, QColor(255, 224, 130));
            row->setForeground(4, Qt::black);
        } else {
            row->setText(4, tr("OK"));
            row->setIcon(4, IconProvider::tests());
        }
    };

    for (const auto& l : m_ws->index().outgoingLinks(m_currentArtifactId)) {
        const QString proj = m_ws->projectDisplayLabel(l.targetProject);
        const QString disp = formatArtifactDisplayId(l.targetId, l.targetType, proj, l.targetProject);
        addLinkRow(tr("→ Outgoing"), IconProvider::downstream(), l.relation,
                   l.targetId, disp, l.targetTitle, l);
    }

    for (const auto& l : m_ws->index().incomingLinks(m_currentArtifactId)) {
        const QString proj = m_ws->projectDisplayLabel(l.sourceProject);
        const QString disp = formatArtifactDisplayId(l.sourceId, l.sourceType, proj, l.sourceProject);
        addLinkRow(tr("← Incoming"), IconProvider::upstream(), l.relation,
                   l.sourceId, disp, l.sourceTitle, l);
    }

    m_traceTree->setSortingEnabled(wasSorting);
}

void WorkbenchBottomDock::setGitStatus(const GitStatusSummary& summary, const QString& workspaceRoot) {
    m_gitSummary = summary;
    m_gitWorkspaceRoot = workspaceRoot;

    if (!m_gitFilesTree || !m_gitStatusLabel || !m_gitDiffEdit) return;
    const QSignalBlocker blocker(m_gitFilesTree);
    m_gitFilesTree->clear();

    if (!summary.isRepo) {
        m_gitStatusLabel->setText(summary.available
            ? tr("Workspace is not a Git repository.")
            : tr("Git executable not available."));
        m_gitDiffEdit->setPlainText(tr("Initialize a Git repository in this workspace folder to inspect live status and diffs."));
        if (m_gitDock) m_gitDock->setWindowTitle(tr("Git / Status"));
        return;
    }

    const QString branch = summary.branch.isEmpty() ? tr("HEAD") : summary.branch;
    m_gitStatusLabel->setText(
        tr("Branch: %1  |  Staged: %2  |  Modified: %3  |  Untracked: %4")
            .arg(branch)
            .arg(summary.stagedCount)
            .arg(summary.modifiedCount)
            .arg(summary.untrackedCount));

    const int changedCount = summary.changedFiles.size();
    if (m_gitDock) {
        m_gitDock->setWindowTitle(
            changedCount > 0 ? tr("Git / Status (%1)").arg(changedCount)
                             : tr("Git / Status"));
    }

    if (summary.changedFiles.isEmpty()) {
        auto* clean = new QTreeWidgetItem(m_gitFilesTree);
        clean->setText(0, tr("Clean"));
        clean->setText(1, tr("Working tree clean — no uncommitted changes."));
        clean->setFlags(Qt::NoItemFlags);
        m_gitDiffEdit->setPlainText(tr("No uncommitted file diffs in this repository."));
        return;
    }

    QString defaultStatus = tr("Modified");
    if (summary.untrackedCount > 0 && summary.modifiedCount == 0 && summary.stagedCount == 0) {
        defaultStatus = tr("Untracked");
    } else if (summary.stagedCount > 0 && summary.modifiedCount == 0 && summary.untrackedCount == 0) {
        defaultStatus = tr("Staged");
    }

    for (const QString& relPath : summary.changedFiles) {
        auto* row = new QTreeWidgetItem(m_gitFilesTree);
        row->setText(0, defaultStatus);
        row->setText(1, relPath);
        row->setData(0, kRoleFilePath, relPath);
        row->setToolTip(1, relPath);
    }

    if (m_gitFilesTree->topLevelItemCount() > 0) {
        auto* first = m_gitFilesTree->topLevelItem(0);
        m_gitFilesTree->setCurrentItem(first);
        updateGitDiffForItem(first);
    }
}

void WorkbenchBottomDock::updateGitDiffForItem(QTreeWidgetItem* item) {
    if (!m_gitDiffEdit) return;
    if (!item) {
        m_gitDiffEdit->clear();
        return;
    }
    const QString relPath = item->data(0, kRoleFilePath).toString();
    if (relPath.isEmpty() || m_gitWorkspaceRoot.isEmpty()) {
        return;
    }
    const QString diff = GitService::fileDiff(m_gitWorkspaceRoot, relPath);
    if (diff.isEmpty()) {
        m_gitDiffEdit->setPlainText(
            tr("No git diff available for '%1' (untracked or binary file).").arg(relPath));
    } else {
        m_gitDiffEdit->setPlainText(diff);
    }
}

} // namespace plm
