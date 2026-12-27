#pragma once

#include "core/model/CommonTypes.h"

#include <QList>
#include <QString>
#include <QWidget>

class QLabel;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

namespace plm {

class HistoryDiffWidget : public QWidget {
    Q_OBJECT

public:
    explicit HistoryDiffWidget(QWidget* parent = nullptr);

    void setArtifactHistory(const QString& artifactId, const QList<ArtifactHistoryEntry>& entries);
    void setSuspectDiff(const IndexedLinkRecord& link, const SuspectDiffResult& diff);
    void setShowReviewActions(bool show);
    void clear(const QString& placeholderMessage = {});

signals:
    void reviewRequested(const QString& sourceId, const QString& targetId, const QString& relation);
    void openArtifactRequested(const QString& artifactId);

private:
    QTreeWidget* createRevisionsTree(QWidget* parent);
    void populateRevisionsTree(QTreeWidget* tree,
                               const QList<ArtifactHistoryEntry>& entries,
                               const QString& emptyMessage);
    static QString formatTimestamp(const QString& iso);
    static QString displayValue(const QString& val);

    QStackedWidget* m_stack = nullptr;

    // Page 0: Placeholder
    QLabel* m_placeholderLabel = nullptr;

    // Page 1: Artifact History (unified Revision / Field | Before | After tree)
    QTreeWidget* m_historyTree = nullptr;

    // Page 2: Suspect Link Diff (Revisions Since Link tree — no Net Changes tab)
    QLabel* m_suspectHeaderLabel = nullptr;
    QTreeWidget* m_stepsTree = nullptr;
    QWidget* m_actionBar = nullptr;
    QPushButton* m_btnMarkReviewed = nullptr;
    QPushButton* m_btnOpenTarget = nullptr;
    IndexedLinkRecord m_currentLink;
    bool m_showReviewActions = true;
};

} // namespace plm
