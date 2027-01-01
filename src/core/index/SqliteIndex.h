#pragma once

#include "core/model/CommonTypes.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WikiPage.h"
#include "core/model/WorkItem.h"

#include <QList>
#include <QSet>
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
    bool isFts5Enabled() const { return m_ftsAvailable; }

    bool rebuild(const RepositoryManager& repo, const ProjectNode& rootNode, QString* errorOut = nullptr);

    // Incremental index updates
    bool upsertWorkItem(const QString& projectPath, const WorkItem& item);
    bool upsertRequirementSpec(const QString& projectPath, const RequirementSpec& spec);
    bool upsertRequirement(const QString& projectPath, const Requirement& req);
    bool upsertTestSuite(const QString& projectPath, const TestSuite& suite);
    bool upsertTestCase(const QString& projectPath, const TestCase& tc);
    bool upsertTestPlan(const QString& projectPath, const TestPlan& plan);
    bool upsertTestBuild(const QString& projectPath, const TestBuild& build);
    bool upsertTestExecution(const QString& projectPath, const TestExecution& exec);
    bool upsertFmeaAnalysis(const QString& projectPath, const FmeaAnalysis& analysis);
    bool upsertFmeaItem(const QString& projectPath, const FmeaItem& item);
    bool upsertFmeaMitigation(const QString& projectPath, const FmeaMitigation& item);
    bool upsertMilestone(const QString& projectPath, const Milestone& ms);
    bool upsertSprint(const QString& projectPath, const Sprint& sp);
    bool upsertBaseline(const QString& projectPath, const Baseline& bl);
    bool upsertWikiPage(const QString& projectPath, const WikiPage& page);
    bool removeArtifact(const QString& id);
    bool refreshSuspectLinksForTarget(const QString& targetId);

    // Artifact queries
    std::optional<IndexedArtifactSummary> findArtifact(const QString& id) const;
    QList<IndexedArtifactSummary> allArtifacts(const QString& projectPathFilter = {}) const;
    QSet<QString> allArtifactIds() const;
    QList<IndexedArtifactSummary> searchArtifacts(const QString& query, int limit = 100) const;
    QList<IndexedArtifactSummary> recentActivity(int limit = 50, const QString& projectPathPrefix = {}) const;

    // Bidirectional traceability & Suspect links
    QList<IndexedLinkRecord> outgoingLinks(const QString& sourceId) const;
    QList<IndexedLinkRecord> incomingLinks(const QString& targetId) const;
    QList<IndexedLinkRecord> allLinks(const QString& projectPrefix = {}) const;
    QList<IndexedLinkRecord> allSuspectLinks() const;
    int totalSuspectLinkCount() const;
    bool hasTestCoverage(const QString& requirementId) const;

    // Wiki intelligence queries (backlinks & outgoing artifact status badges)
    QList<IndexedArtifactSummary> wikiBacklinks(const QString& targetArtifactId) const;
    QList<IndexedArtifactSummary> wikiOutgoingArtifacts(const QString& wikiArtifactId) const;

    // Live metrics for NASA SE Lifecycle Readiness & Milestones
    int countArtifactsByTypeAndStatus(const QString& projectPath,
                                      ArtifactType type,
                                      const QStringList& statuses = {}) const;
    int countOpenBlockerBugs(const QString& projectPath) const;
    int countUnmitigatedHighApFmea(const QString& projectPath) const;
    int requirementTestCoveragePercent(const QString& projectPath) const;
    MilestoneProgress milestoneProgress(const QString& milestoneId) const;

private:
    struct ArtifactRow;
    struct PreparedRebuildQueries;

    bool createSchema(QString* errorOut);
    void indexProjectRecursive(const RepositoryManager& repo,
                               const ProjectNode& node,
                               PreparedRebuildQueries& pq);
    bool upsertArtifactRow(const ArtifactRow& row);

    QString m_connectionName;
    QString m_dbPath;
    bool m_ftsAvailable = false;
};

} // namespace plm
