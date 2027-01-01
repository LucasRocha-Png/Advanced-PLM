#pragma once

#include "core/index/SqliteIndex.h"
#include "core/model/DashboardConfig.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WikiPage.h"
#include "core/model/WorkItem.h"
#include "core/storage/RepositoryManager.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <optional>

namespace plm {

struct LinkTagSummary {
    QSet<QString> linkedIds;
    QSet<QString> suspectIds;
};

class WorkspaceService : public QObject {
    Q_OBJECT

public:
    explicit WorkspaceService(QObject* parent = nullptr);

    bool openWorkspace(const QString& dirPath, QString* errorOut = nullptr);
    bool createWorkspace(const QString& dirPath,
                         const ProjectConfig& rootConfig,
                         bool enableLifecycle = true,
                         const QString& lifecycleTemplate = QStringLiteral("nasa_se"),
                         QString* errorOut = nullptr);
    bool reloadFromDisk(QString* errorOut = nullptr);
    bool isOpen() const { return m_rootNode.has_value(); }

    QString workspaceRoot() const { return m_repo.workspaceRoot(); }
    const RepositoryManager& repo() const { return m_repo; }
    const SqliteIndex& index() const { return m_index; }
    const ProjectNode* rootProject() const { return m_rootNode ? &(*m_rootNode) : nullptr; }
    const ProjectNode* findProjectNode(const QString& projectRelPath) const;
    QList<ParseWarning> parseWarnings() const { return m_repo.parseWarnings(); }
    void clearParseWarnings() { m_repo.clearParseWarnings(); }

    QString nextArtifactId(const QString& projectRelPath,
                           const QString& prefix,
                           const QString& typeCode,
                           const QString& subDir) const;

    // Project scope helpers & Subproject -> Parent Roll-up Aggregation
    QString projectDisplayLabel(const QString& projectRelPath) const;
    QStringList collectProjectAndSubprojectPaths(const QString& rootRelPath, bool includeSubprojects = true) const;

    QList<WorkItem> collectWorkItems(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<WorkItem> findWorkItemById(const QString& id) const;

    QList<RequirementSpec> collectRequirementSpecs(const QString& rootRelPath, bool includeSubprojects = true) const;
    QList<Requirement> collectRequirements(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<Requirement> findRequirementById(const QString& id) const;

    QList<TestSuite> collectTestSuites(const QString& rootRelPath, bool includeSubprojects = true) const;
    QList<TestCase> collectTestCases(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<TestCase> findTestCaseById(const QString& id) const;
    QList<TestPlan> collectTestPlans(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<TestPlan> findTestPlanById(const QString& id) const;
    QList<TestBuild> collectTestBuilds(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<TestBuild> findTestBuildById(const QString& id) const;
    QList<TestExecution> collectTestExecutions(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<TestExecution> findTestExecutionById(const QString& id) const;

    QList<FmeaAnalysis> collectFmeaAnalyses(const QString& rootRelPath, bool includeSubprojects = true) const;
    QList<FmeaItem> collectFmeaItems(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<FmeaItem> findFmeaItemById(const QString& id) const;
    QList<FmeaMitigation> collectFmeaMitigations(const QString& rootRelPath, bool includeSubprojects = true) const;
    std::optional<FmeaMitigation> findFmeaMitigationById(const QString& id) const;

    // Convenience FMEA <-> Mitigation traceability helpers
    QList<FmeaMitigation> mitigationsForFmeaItem(const QString& fmeaItemId) const;
    QList<FmeaItem> fmeaItemsForMitigation(const QString& mitigationId) const;

    QList<Milestone> collectMilestones(const QString& rootRelPath, bool includeSubprojects = true) const;
    QList<Sprint> collectSprints(const QString& rootRelPath, bool includeSubprojects = true) const;

    bool createSubproject(const QString& parentRelPath,
                          const QString& slug,
                          const ProjectConfig& subConfig,
                          QString* errorOut = nullptr);
    bool isPrefixUnique(const QString& prefix, const QString& ignoreProjectRelPath = {}) const;
    bool updateProjectConfig(const QString& projectRelPath,
                             const ProjectConfig& updated,
                             QString* errorOut = nullptr);
    bool renameSubproject(const QString& projectRelPath,
                          const QString& newName,
                          QString* errorOut = nullptr);
    bool deleteSubproject(const QString& projectRelPath,
                          QString* errorOut = nullptr);

    // Project Home / Customizable Dashboard (dashboard.yaml + subproject inheritance + home_assets/)
    std::optional<DashboardConfig> loadDashboardConfig(const QString& projectRelPath) const;
    DashboardConfig resolveDashboardConfig(const QString& projectRelPath,
                                           bool* isInheritedOut = nullptr,
                                           QString* sourceProjectPathOut = nullptr) const;
    bool saveDashboardConfig(const QString& projectRelPath, DashboardConfig dashboard);
    bool setDashboardInheritFromParent(const QString& projectRelPath, bool inherit);
    std::optional<QString> importDashboardImage(const QString& projectRelPath,
                                                const QString& sourceAbsFilePath);
    bool removeDashboardImage(const QString& projectRelPath, const QString& imageRelativePath);

    // Artifact Cloning (WorkItem, Requirement, TestCase, FmeaItem, FmeaMitigation)
    std::optional<QString> cloneArtifact(const QString& sourceId,
                                         const QString& targetProjectPath = {},
                                         bool copyLinks = false);

    // Unified Save helpers (updates disk + rebuilds index + emits signals)
    bool saveWorkItem(const QString& projectRelPath, WorkItem item);
    bool deleteWorkItem(const QString& projectRelPath, const QString& id);

    bool saveRequirementSpec(const QString& projectRelPath, RequirementSpec spec);
    bool deleteRequirementSpec(const QString& projectRelPath, const QString& id);
    bool saveRequirement(const QString& projectRelPath, Requirement req);
    bool deleteRequirement(const QString& projectRelPath, const QString& id);

    bool saveTestSuite(const QString& projectRelPath, TestSuite suite);
    bool deleteTestSuite(const QString& projectRelPath, const QString& id);
    bool saveTestCase(const QString& projectRelPath, TestCase tc);
    bool deleteTestCase(const QString& projectRelPath, const QString& id);
    bool saveTestPlan(const QString& projectRelPath, TestPlan plan);
    bool deleteTestPlan(const QString& projectRelPath, const QString& id);
    bool saveTestBuild(const QString& projectRelPath, TestBuild build, QString* errorOut = nullptr);
    bool deleteTestBuild(const QString& projectRelPath, const QString& id, QString* errorOut = nullptr);
    bool saveTestExecution(const QString& projectRelPath, TestExecution exec);
    bool deleteTestExecution(const QString& projectRelPath, const QString& id);

    bool saveFmeaAnalysis(const QString& projectRelPath, FmeaAnalysis analysis);
    bool deleteFmeaAnalysis(const QString& projectRelPath, const QString& id);
    bool saveFmeaItem(const QString& projectRelPath, FmeaItem item);
    bool deleteFmeaItem(const QString& projectRelPath, const QString& id);
    bool saveFmeaMitigation(const QString& projectRelPath, FmeaMitigation item, QString* errorOut = nullptr);
    bool deleteFmeaMitigation(const QString& projectRelPath, const QString& id, QString* errorOut = nullptr);

    bool saveWikiPage(const QString& projectRelPath, const WikiPage& page);
    bool deleteWikiPage(const QString& projectRelPath, const QString& relMdPath);

    bool saveLifecycleConfig(const QString& projectRelPath, const LifecycleConfig& cfg);
    bool saveLifecyclePhase(const QString& projectRelPath, const LifecyclePhase& phase);
    bool saveMilestone(const QString& projectRelPath, Milestone ms);
    bool deleteMilestone(const QString& projectRelPath, const QString& id);
    bool saveSprint(const QString& projectRelPath, Sprint sp);
    bool deleteSprint(const QString& projectRelPath, const QString& id);
    bool saveBaseline(const QString& projectRelPath, const Baseline& bl);
    bool deleteBaseline(const QString& projectRelPath, const QString& id);

    // Cross-artifact Traceability & Suspect Link Management
    bool addLink(const QString& sourceId, const QString& targetId, const QString& relation);
    bool removeLink(const QString& sourceId, const QString& targetId, const QString& relation);
    bool clearSuspectLink(const QString& sourceId,
                          const QString& targetId,
                          const QString& relation,
                          const QString& reviewerName = QStringLiteral("Engineer"));
    QList<IndexedLinkRecord> allLinks(const QString& projectPrefix = {}) const;
    QList<IndexedArtifactSummary> allArtifacts(const QString& projectPrefix = {}) const;

    // Tag & Auto-Tag aggregation helpers
    QStringList collectAllManualTags() const;
    LinkTagSummary collectLinkTagSummary() const;

    // Revision History & Suspect Link Diff
    QList<ArtifactHistoryEntry> artifactHistory(const QString& artifactId) const;
    SuspectDiffResult suspectLinkDiff(const QString& targetId,
                                      const QString& recordedHash,
                                      const QString& recordedVersion) const;

    // Unified Attachments Management
    QList<AttachmentRef> attachmentsForArtifact(const QString& artifactId) const;
    bool attachFileToArtifact(const QString& artifactId,
                              const QString& absFilePath,
                              bool managedCopy,
                              const QString& description = {});
    bool removeAttachmentFromArtifact(const QString& artifactId, const QString& attachmentId);

signals:
    void workspaceChanged();
    void externalChangeDetected(const QString& path);

private:
    void rebuildIndexAndNotify();
    void refreshWatcher();
    const ProjectNode* findNodeRecursive(const ProjectNode& node, const QString& relPath) const;
    void recordArtifactHistory(const QString& projectRelPath,
                               const QString& artifactId,
                               const QString& timestamp,
                               const QString& author,
                               const QString& version,
                               const QString& newHash,
                               bool existed,
                               const QString& prevTimestamp,
                               const QString& prevAuthor,
                               const QString& prevVersion,
                               const QString& prevHash,
                               const QList<FieldChange>& changes);

    template <typename Fn>
    bool mutateArtifactById(const QString& artifactId, Fn&& mutator);

    RepositoryManager m_repo;
    SqliteIndex m_index;
    std::optional<ProjectNode> m_rootNode;
    QFileSystemWatcher m_watcher;
    bool m_suppressWatcher = false;
};

} // namespace plm
