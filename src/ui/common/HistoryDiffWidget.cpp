#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"

#include <QAbstractItemView>
#include <QColor>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {
const QColor kRemovedTint(220, 60, 60, 38);
const QColor kAddedTint(40, 160, 70, 38);

QString formatVersionLabel(const QString& ver) {
    if (ver.isEmpty()) return QStringLiteral("—");
    return ver.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)
        ? ver
        : QStringLiteral("v%1").arg(ver);
}
} // namespace

HistoryDiffWidget::HistoryDiffWidget(QWidget* parent)
    : QWidget(parent) {
    auto* rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    m_stack = new QStackedWidget(this);
    rootLay->addWidget(m_stack);

    // -----------------------------------------------------------------------
    // Page 0: Empty / Placeholder
    // -----------------------------------------------------------------------
    auto* emptyPage = new QWidget(m_stack);
    auto* emptyLay = new QVBoxLayout(emptyPage);
    emptyLay->setContentsMargins(16, 24, 16, 24);
    m_placeholderLabel = new QLabel(tr("No revision history available."), emptyPage);
    m_placeholderLabel->setAlignment(Qt::AlignCenter);
    m_placeholderLabel->setWordWrap(true);
    m_placeholderLabel->setForegroundRole(QPalette::PlaceholderText);
    emptyLay->addStretch(1);
    emptyLay->addWidget(m_placeholderLabel);
    emptyLay->addStretch(1);
    m_stack->addWidget(emptyPage);

    // -----------------------------------------------------------------------
    // Page 1: Artifact Revision History
    // -----------------------------------------------------------------------
    auto* historyPage = new QWidget(m_stack);
    auto* histLay = new QVBoxLayout(historyPage);
    histLay->setContentsMargins(0, 0, 0, 0);
    histLay->setSpacing(6);

    m_historySplitter = new QSplitter(Qt::Vertical, historyPage);
    m_historySplitter->setChildrenCollapsible(false);

    m_revTable = new QTableWidget(0, 5, m_historySplitter);
    m_revTable->setHorizontalHeaderLabels({
        tr("Rev"), tr("Version"), tr("Timestamp"), tr("Author"), tr("Summary")
    });
    styleCompactTable(m_revTable);
    m_revTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_revTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_revTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    configureInteractiveHeader(m_revTable->horizontalHeader(), 36);
    m_revTable->setColumnWidth(0, 60);
    m_revTable->setColumnWidth(1, 140);
    m_revTable->setColumnWidth(2, 110);
    m_revTable->setColumnWidth(3, 90);
    m_revTable->setColumnWidth(4, 260);
    m_historySplitter->addWidget(m_revTable);

    m_revChangesGroup = new QGroupBox(tr("Field Changes in Selected Revision"), m_historySplitter);
    auto* grpLay = new QVBoxLayout(m_revChangesGroup);
    grpLay->setContentsMargins(6, 6, 6, 6);

    m_revChangesTable = new QTableWidget(0, 3, m_revChangesGroup);
    m_revChangesTable->setHorizontalHeaderLabels({
        tr("Field"), tr("Before (Previous)"), tr("After (New)")
    });
    styleCompactTable(m_revChangesTable);
    m_revChangesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_revChangesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_revChangesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_revChangesTable->setWordWrap(true);
    m_revChangesTable->setTextElideMode(Qt::ElideNone);
    configureInteractiveHeader(m_revChangesTable->horizontalHeader(), 36);
    m_revChangesTable->setColumnWidth(0, 140);
    m_revChangesTable->setColumnWidth(1, 240);
    m_revChangesTable->setColumnWidth(2, 240);
    grpLay->addWidget(m_revChangesTable);

    m_historySplitter->addWidget(m_revChangesGroup);
    m_historySplitter->setStretchFactor(0, 2);
    m_historySplitter->setStretchFactor(1, 3);
    histLay->addWidget(m_historySplitter);
    m_stack->addWidget(historyPage);

    connect(m_revTable, &QTableWidget::itemSelectionChanged,
            this, &HistoryDiffWidget::onRevisionSelectionChanged);

    // -----------------------------------------------------------------------
    // Page 2: Suspect Link Diff
    // -----------------------------------------------------------------------
    auto* suspectPage = new QWidget(m_stack);
    auto* susLay = new QVBoxLayout(suspectPage);
    susLay->setContentsMargins(0, 0, 0, 0);
    susLay->setSpacing(6);

    m_suspectHeaderLabel = new QLabel(suspectPage);
    m_suspectHeaderLabel->setWordWrap(true);
    m_suspectHeaderLabel->setTextFormat(Qt::RichText);
    susLay->addWidget(m_suspectHeaderLabel);

    m_suspectTabs = new QTabWidget(suspectPage);

    m_netChangesTable = new QTableWidget(0, 3, m_suspectTabs);
    m_netChangesTable->setHorizontalHeaderLabels({
        tr("Field"), tr("At Link Verification"), tr("Current Value")
    });
    styleCompactTable(m_netChangesTable);
    m_netChangesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_netChangesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_netChangesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_netChangesTable->setWordWrap(true);
    m_netChangesTable->setTextElideMode(Qt::ElideNone);
    configureInteractiveHeader(m_netChangesTable->horizontalHeader(), 36);
    m_netChangesTable->setColumnWidth(0, 140);
    m_netChangesTable->setColumnWidth(1, 240);
    m_netChangesTable->setColumnWidth(2, 240);
    m_suspectTabs->addTab(m_netChangesTable, tr("Net Changes"));

    m_stepsTree = new QTreeWidget(m_suspectTabs);
    m_stepsTree->setHeaderLabels({tr("Revision / Field"), tr("Before"), tr("After")});
    m_stepsTree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    m_stepsTree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_stepsTree->setWordWrap(true);
    configureInteractiveHeader(m_stepsTree->header(), 36);
    m_stepsTree->setColumnWidth(0, 140);
    m_stepsTree->setColumnWidth(1, 240);
    m_stepsTree->setColumnWidth(2, 240);
    m_suspectTabs->addTab(m_stepsTree, tr("Revisions Since Link (0)"));

    susLay->addWidget(m_suspectTabs, 1);

    m_actionBar = new QWidget(suspectPage);
    auto* actLay = new QHBoxLayout(m_actionBar);
    actLay->setContentsMargins(0, 2, 0, 0);
    actLay->setSpacing(6);

    m_btnMarkReviewed = new QPushButton(IconProvider::tests(), tr("Mark Suspect Link Reviewed"), m_actionBar);
    m_btnOpenTarget = new QPushButton(IconProvider::link(), tr("Open Target Artifact"), m_actionBar);
    actLay->addWidget(m_btnMarkReviewed);
    actLay->addWidget(m_btnOpenTarget);
    actLay->addStretch(1);
    susLay->addWidget(m_actionBar);

    connect(m_btnMarkReviewed, &QPushButton::clicked, this, [this]() {
        if (!m_currentLink.sourceId.isEmpty() && !m_currentLink.targetId.isEmpty()) {
            emit reviewRequested(m_currentLink.sourceId, m_currentLink.targetId, m_currentLink.relation);
        }
    });
    connect(m_btnOpenTarget, &QPushButton::clicked, this, [this]() {
        if (!m_currentLink.targetId.isEmpty()) {
            emit openArtifactRequested(m_currentLink.targetId);
        }
    });

    m_stack->addWidget(suspectPage);
    m_stack->setCurrentIndex(0);
}

void HistoryDiffWidget::setShowReviewActions(bool show) {
    m_showReviewActions = show;
    if (m_actionBar) m_actionBar->setVisible(show);
}

void HistoryDiffWidget::clear(const QString& placeholderMessage) {
    m_sortedEntries.clear();
    m_currentLink = {};
    m_revTable->setRowCount(0);
    m_revChangesTable->setRowCount(0);
    m_netChangesTable->setRowCount(0);
    m_stepsTree->clear();
    m_placeholderLabel->setText(placeholderMessage.isEmpty()
                                    ? tr("No revision history available.")
                                    : placeholderMessage);
    m_stack->setCurrentIndex(0);
}

void HistoryDiffWidget::setArtifactHistory(const QString& artifactId,
                                           const QList<ArtifactHistoryEntry>& entries) {
    m_sortedEntries = entries;
    std::sort(m_sortedEntries.begin(), m_sortedEntries.end(),
              [](const ArtifactHistoryEntry& a, const ArtifactHistoryEntry& b) {
                  return a.revision > b.revision;
              });

    if (m_sortedEntries.isEmpty()) {
        clear(artifactId.isEmpty()
                  ? tr("No revision history recorded yet.")
                  : tr("No revision history recorded yet for %1.\nFuture edits will be tracked automatically.").arg(artifactId));
        return;
    }

    m_revTable->blockSignals(true);
    m_revTable->setRowCount(m_sortedEntries.size());
    for (int i = 0; i < m_sortedEntries.size(); ++i) {
        const auto& e = m_sortedEntries[i];
        auto* revIt = new QTableWidgetItem(QStringLiteral("r%1").arg(e.revision));
        revIt->setFont(AppSettings::makeBoldFont(revIt->font()));
        revIt->setData(Qt::UserRole, i);

        auto* verIt = new QTableWidgetItem(formatVersionLabel(e.version));
        auto* tsIt = new QTableWidgetItem(formatTimestamp(e.timestamp));
        auto* authIt = new QTableWidgetItem(e.author.isEmpty() ? QStringLiteral("—") : e.author);
        auto* sumIt = new QTableWidgetItem(e.changeSummary.isEmpty() ? tr("Saved revision") : e.changeSummary);

        m_revTable->setItem(i, 0, revIt);
        m_revTable->setItem(i, 1, verIt);
        m_revTable->setItem(i, 2, tsIt);
        m_revTable->setItem(i, 3, authIt);
        m_revTable->setItem(i, 4, sumIt);
    }
    m_revTable->blockSignals(false);

    m_stack->setCurrentIndex(1);
    m_revTable->selectRow(0);
    onRevisionSelectionChanged();
}

void HistoryDiffWidget::onRevisionSelectionChanged() {
    const int row = m_revTable->currentRow();
    if (row < 0 || row >= m_sortedEntries.size()) {
        m_revChangesGroup->setTitle(tr("Field Changes in Selected Revision"));
        m_revChangesTable->setRowCount(0);
        return;
    }
    const auto& entry = m_sortedEntries[row];
    m_revChangesGroup->setTitle(
        tr("Field Changes in r%1 (%2 — %3)")
            .arg(entry.revision)
            .arg(formatVersionLabel(entry.version), formatTimestamp(entry.timestamp)));

    populateChangesTable(m_revChangesTable,
                         entry.changes,
                         tr("No tracked field-level changes in this revision (baseline or metadata snapshot)."));
}

void HistoryDiffWidget::setSuspectDiff(const IndexedLinkRecord& link, const SuspectDiffResult& diff) {
    m_currentLink = link;

    const QString targetLabel = link.targetTitle.isEmpty()
        ? diff.targetId.toHtmlEscaped()
        : QStringLiteral("%1 — %2").arg(diff.targetId.toHtmlEscaped(), link.targetTitle.toHtmlEscaped());
    const QString recVer = formatVersionLabel(diff.recordedVersion).toHtmlEscaped();
    const QString curVer = formatVersionLabel(diff.currentVersion).toHtmlEscaped();
    const int revCount = diff.revisionsSinceLink.size();

    if (diff.exactBaselineFound) {
        m_suspectHeaderLabel->setText(
            tr("<b>Target %1</b> changed from <b>%2</b> to <b>%3</b> (%4 revision(s) since link was verified).")
                .arg(targetLabel, recVer, curVer)
                .arg(revCount));
    } else if (!diff.revisionsSinceLink.isEmpty()) {
        m_suspectHeaderLabel->setText(
            tr("<b>Target %1</b> changed from <b>%2</b> to <b>%3</b>. "
               "Exact baseline revision was not found in history (pre-history change); showing %4 available revision(s).")
                .arg(targetLabel, recVer, curVer)
                .arg(revCount));
    } else {
        m_suspectHeaderLabel->setText(
            tr("<b>Target %1</b> changed from <b>%2</b> to <b>%3</b>. "
               "No field-level history was recorded prior to this change — open the target artifact to review its current content.")
                .arg(targetLabel, recVer, curVer));
    }

    populateChangesTable(m_netChangesTable,
                         diff.netChanges,
                         diff.exactBaselineFound
                             ? tr("No net field differences detected between verification and current state.")
                             : tr("Detailed net field diff is unavailable because the target was modified before history tracking began."));

    m_stepsTree->clear();
    m_suspectTabs->setTabText(1, tr("Revisions Since Link (%1)").arg(revCount));

    // Show revisions newest-first in the steps tree
    QList<ArtifactHistoryEntry> steps = diff.revisionsSinceLink;
    std::sort(steps.begin(), steps.end(),
              [](const ArtifactHistoryEntry& a, const ArtifactHistoryEntry& b) {
                  return a.revision > b.revision;
              });

    for (const auto& e : steps) {
        const QString headerText = QStringLiteral("r%1 (%2) • %3 • %4")
                                       .arg(e.revision)
                                       .arg(formatVersionLabel(e.version),
                                            formatTimestamp(e.timestamp),
                                            e.author.isEmpty() ? QStringLiteral("—") : e.author);
        auto* revItem = new QTreeWidgetItem(m_stepsTree, {
            headerText,
            e.changeSummary.isEmpty() ? tr("Revision saved") : e.changeSummary,
            QString()
        });
        revItem->setFont(0, AppSettings::makeBoldFont(revItem->font(0)));

        if (e.changes.isEmpty()) {
            auto* emptyChild = new QTreeWidgetItem(revItem, {
                tr("(no field changes)"), QString(), QString()
            });
            emptyChild->setForeground(0, palette().placeholderText());
        } else {
            for (const auto& ch : e.changes) {
                auto* chItem = new QTreeWidgetItem(revItem, {
                    ch.field,
                    displayValue(ch.oldValue),
                    displayValue(ch.newValue)
                });
                chItem->setBackground(1, kRemovedTint);
                chItem->setBackground(2, kAddedTint);
            }
        }
        revItem->setExpanded(true);
    }

    if (steps.isEmpty()) {
        auto* noneItem = new QTreeWidgetItem(m_stepsTree, {
            tr("No recorded revisions since link verification."), QString(), QString()
        });
        noneItem->setForeground(0, palette().placeholderText());
    }

    m_suspectTabs->setCurrentIndex(0);
    m_btnMarkReviewed->setEnabled(link.suspect);
    m_actionBar->setVisible(m_showReviewActions);
    m_stack->setCurrentIndex(2);
}

void HistoryDiffWidget::populateChangesTable(QTableWidget* table,
                                             const QList<FieldChange>& changes,
                                             const QString& emptyMessage) {
    table->clearSpans();
    if (changes.isEmpty()) {
        table->setRowCount(1);
        auto* item = new QTableWidgetItem(emptyMessage);
        item->setForeground(palette().placeholderText());
        table->setItem(0, 0, item);
        table->setSpan(0, 0, 1, 3);
        table->resizeRowsToContents();
        return;
    }

    table->setRowCount(changes.size());
    for (int i = 0; i < changes.size(); ++i) {
        const auto& ch = changes[i];
        auto* fieldIt = new QTableWidgetItem(ch.field);
        fieldIt->setFont(AppSettings::makeBoldFont(fieldIt->font()));

        auto* oldIt = new QTableWidgetItem(displayValue(ch.oldValue));
        oldIt->setBackground(kRemovedTint);

        auto* newIt = new QTableWidgetItem(displayValue(ch.newValue));
        newIt->setBackground(kAddedTint);

        table->setItem(i, 0, fieldIt);
        table->setItem(i, 1, oldIt);
        table->setItem(i, 2, newIt);
    }
    table->resizeRowsToContents();
}

QString HistoryDiffWidget::formatTimestamp(const QString& iso) {
    if (iso.isEmpty()) return QStringLiteral("—");
    QString s = iso;
    s.replace(QLatin1Char('T'), QLatin1Char(' '));
    if (s.endsWith(QLatin1Char('Z'))) s.chop(1);
    return s;
}

QString HistoryDiffWidget::displayValue(const QString& val) {
    return val.isEmpty() ? QObject::tr("(empty)") : val;
}

} // namespace plm
