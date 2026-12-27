#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"

#include <QAbstractItemView>
#include <QColor>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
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
    // Page 1: Artifact Revision History (Revision / Field | Before | After)
    // -----------------------------------------------------------------------
    auto* historyPage = new QWidget(m_stack);
    auto* histLay = new QVBoxLayout(historyPage);
    histLay->setContentsMargins(0, 0, 0, 0);
    histLay->setSpacing(6);

    m_historyTree = createRevisionsTree(historyPage);
    histLay->addWidget(m_historyTree, 1);
    m_stack->addWidget(historyPage);

    // -----------------------------------------------------------------------
    // Page 2: Suspect Link Diff (Revisions Since Link — Revision / Field | Before | After)
    // -----------------------------------------------------------------------
    auto* suspectPage = new QWidget(m_stack);
    auto* susLay = new QVBoxLayout(suspectPage);
    susLay->setContentsMargins(0, 0, 0, 0);
    susLay->setSpacing(6);

    m_suspectHeaderLabel = new QLabel(suspectPage);
    m_suspectHeaderLabel->setWordWrap(true);
    m_suspectHeaderLabel->setTextFormat(Qt::RichText);
    susLay->addWidget(m_suspectHeaderLabel);

    m_stepsTree = createRevisionsTree(suspectPage);
    susLay->addWidget(m_stepsTree, 1);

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

QTreeWidget* HistoryDiffWidget::createRevisionsTree(QWidget* parent) {
    auto* tree = new QTreeWidget(parent);
    tree->setHeaderLabels({tr("Revision / Field"), tr("Before"), tr("After")});
    tree->setAlternatingRowColors(AppSettings::alternatingRowColors());
    tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tree->setWordWrap(true);
    configureInteractiveHeader(tree->header(), 36);
    tree->setColumnWidth(0, 220);
    tree->setColumnWidth(1, 240);
    tree->setColumnWidth(2, 240);
    return tree;
}

void HistoryDiffWidget::setShowReviewActions(bool show) {
    m_showReviewActions = show;
    if (m_actionBar) m_actionBar->setVisible(show);
}

void HistoryDiffWidget::clear(const QString& placeholderMessage) {
    m_currentLink = {};
    m_historyTree->clear();
    m_stepsTree->clear();
    m_placeholderLabel->setText(placeholderMessage.isEmpty()
                                    ? tr("No revision history available.")
                                    : placeholderMessage);
    m_stack->setCurrentIndex(0);
}

void HistoryDiffWidget::setArtifactHistory(const QString& artifactId,
                                           const QList<ArtifactHistoryEntry>& entries) {
    if (entries.isEmpty()) {
        clear(artifactId.isEmpty()
                  ? tr("No revision history recorded yet.")
                  : tr("No revision history recorded yet for %1.\nFuture edits will be tracked automatically.").arg(artifactId));
        return;
    }

    populateRevisionsTree(m_historyTree, entries, tr("No revision history recorded yet."));
    m_stack->setCurrentIndex(1);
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

    populateRevisionsTree(m_stepsTree,
                          diff.revisionsSinceLink,
                          tr("No recorded revisions since link verification."));

    m_btnMarkReviewed->setEnabled(link.suspect);
    m_actionBar->setVisible(m_showReviewActions);
    m_stack->setCurrentIndex(2);
}

void HistoryDiffWidget::populateRevisionsTree(QTreeWidget* tree,
                                              const QList<ArtifactHistoryEntry>& entries,
                                              const QString& emptyMessage) {
    tree->clear();

    QList<ArtifactHistoryEntry> steps = entries;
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
        const QString summaryText = e.changeSummary.isEmpty() ? tr("Revision saved") : e.changeSummary;
        auto* revItem = new QTreeWidgetItem(tree, {
            headerText,
            summaryText,
            QString()
        });
        revItem->setFont(0, AppSettings::makeBoldFont(revItem->font(0)));
        revItem->setToolTip(0, headerText);
        revItem->setToolTip(1, summaryText);

        if (e.changes.isEmpty()) {
            auto* emptyChild = new QTreeWidgetItem(revItem, {
                tr("(no field changes)"), QString(), QString()
            });
            emptyChild->setForeground(0, palette().placeholderText());
        } else {
            for (const auto& ch : e.changes) {
                const QString beforeText = displayValue(ch.oldValue);
                const QString afterText = displayValue(ch.newValue);
                auto* chItem = new QTreeWidgetItem(revItem, {
                    ch.field,
                    beforeText,
                    afterText
                });
                chItem->setBackground(1, kRemovedTint);
                chItem->setBackground(2, kAddedTint);
                chItem->setToolTip(1, beforeText);
                chItem->setToolTip(2, afterText);
            }
        }
        revItem->setExpanded(true);
    }

    if (steps.isEmpty()) {
        auto* noneItem = new QTreeWidgetItem(tree, {
            emptyMessage, QString(), QString()
        });
        noneItem->setForeground(0, palette().placeholderText());
    }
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
