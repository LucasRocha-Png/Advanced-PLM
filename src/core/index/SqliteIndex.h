#pragma once

#include "core/model/CommonTypes.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <optional>

namespace plm {

class RepositoryManager;

struct MilestoneProgress {
    int totalItems = 0;
    int completedItems = 0;
    int percent() const { return totalItems > 0 ? (completedItems * 100) / totalItems : 0; }
};

class SqliteIndex {
public:
    SqliteIndex();
    ~SqliteIndex();

    bool open(const QString& workspaceRoot, QString* errorOut = nullptr);
    void close();
    bool isOpen() const;

    bool rebuild(const RepositoryManager& repo, const ProjectNode& rootNode, QString* errorOut = nullptr);

    // Artifact queries
    std::optional<IndexedArtifactSummary> findArtifact(const QString& id) const;
    QList<IndexedArtifactSummary> allArtifacts(const QString& projectPathFilter = {}) const;
    QList<IndexedArtifactSummary> searchArtifacts(const QString& query, int limit = 100) const;

    // Bidirectional traceability & Suspect links
    QList<IndexedLinkRecord> outgoingLinks(const QString& sourceId) const;
    QList<IndexedLinkRecord> incomingLinks(const QString& targetId) const;
    QList<IndexedLinkRecord> allLinks(const QString& projectPrefix = {}) const;
    QList<IndexedLinkRecord> allSuspectLinks() const;
    int totalSuspectLinkCount() const;
    bool hasTestCoverage(const QString& requirementId) const;

    // Live metrics for NASA SE Lifecycle Readiness & Milestones
    int countArtifactsByTypeAndStatus(const QString& projectPath,
                                      ArtifactType type,
                                      const QStringList& statuses = {}) const;
    int countOpenBlockerBugs(const QString& projectPath) const;
    int countUnmitigatedHighApFmea(const QString& projectPath) const;
    int requirementTestCoveragePercent(const QString& projectPath) const;
    MilestoneProgress milestoneProgress(const QString& milestoneId) const;

private:
    bool createSchema(QString* errorOut);
    void indexProjectRecursive(const RepositoryManager& repo, const ProjectNode& node);

    QString m_connectionName;
    QString m_dbPath;
};

} // namespace plm
