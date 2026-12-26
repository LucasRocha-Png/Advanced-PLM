#pragma once

#include "core/model/CommonTypes.h"

#include <QList>
#include <QString>
#include <QWidget>

class QGroupBox;
class QLabel;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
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
    void populateChangesTable(QTableWidget* table,
                              const QList<FieldChange>& changes,
                              const QString& emptyMessage);
    void onRevisionSelectionChanged();
    static QString formatTimestamp(const QString& iso);
    static QString displayValue(const QString& val);

    QStackedWidget* m_stack = nullptr;

    // Page 0: Placeholder
    QLabel* m_placeholderLabel = nullptr;

    // Page 1: Artifact History
    QSplitter* m_historySplitter = nullptr;
    QTableWidget* m_revTable = nullptr;
    QGroupBox* m_revChangesGroup = nullptr;
    QTableWidget* m_revChangesTable = nullptr;
    QList<ArtifactHistoryEntry> m_sortedEntries;

    // Page 2: Suspect Link Diff
    QLabel* m_suspectHeaderLabel = nullptr;
    QTabWidget* m_suspectTabs = nullptr;
    QTableWidget* m_netChangesTable = nullptr;
    QTreeWidget* m_stepsTree = nullptr;
    QWidget* m_actionBar = nullptr;
    QPushButton* m_btnMarkReviewed = nullptr;
    QPushButton* m_btnOpenTarget = nullptr;
    IndexedLinkRecord m_currentLink;
    bool m_showReviewActions = true;
};

} // namespace plm
