#pragma once

#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WikiPage.h"
#include "core/model/WorkItem.h"

#include <QList>
#include <QString>
#include <optional>

namespace plm {

class RepositoryManager {
public:
    explicit RepositoryManager(QString workspaceRoot = {});

    void setWorkspaceRoot(const QString& root);
    QString workspaceRoot() const { return m_root; }
    bool isValidWorkspace() const;

    // Workspace & Subproject lifecycle
    bool initWorkspace(const QString& dirPath,
                       const ProjectConfig& rootConfig,
                       bool enableLifecycle = true,
                       const QString& lifecycleTemplate = QStringLiteral("nasa_se"),
                       QString* errorOut = nullptr);

    bool createSubproject(const QString& parentRelPath,
                          const QString& slug,
                          const ProjectConfig& subConfig,
                          QString* errorOut = nullptr);

    std::optional<ProjectNode> loadProjectTree(QString* errorOut = nullptr) const;
    bool saveProjectConfig(const QString& projectRelPath, const ProjectConfig& cfg, QString* errorOut = nullptr) const;

    QString projectAbsDir(const QString& projectRelPath) const;
    QString nextArtifactId(const QString& projectRelPath,
                           const QString& prefix,
                           const QString& typeCode,
                           const QString& subDir) const;

    // Lifecycle, Milestones, Baselines
    std::optional<LifecycleConfig> loadLifecycleConfig(const QString& projectRelPath) const;
    bool saveLifecycleConfig(const QString& projectRelPath, const LifecycleConfig& cfg) const;
    QList<LifecyclePhase> loadLifecyclePhases(const QString& projectRelPath) const;
    bool saveLifecyclePhase(const QString& projectRelPath, const LifecyclePhase& phase) const;

    QList<Milestone> loadMilestones(const QString& projectRelPath) const;
    bool saveMilestone(const QString& projectRelPath, const Milestone& ms) const;
    bool deleteMilestone(const QString& projectRelPath, const QString& id) const;

    QList<Sprint> loadSprints(const QString& projectRelPath) const;
    bool saveSprint(const QString& projectRelPath, const Sprint& sp) const;
    bool deleteSprint(const QString& projectRelPath, const QString& id) const;

    QList<Baseline> loadBaselines(const QString& projectRelPath) const;
    bool saveBaseline(const QString& projectRelPath, const Baseline& bl) const;
    bool deleteBaseline(const QString& projectRelPath, const QString& id) const;

    // WorkItems
    QList<WorkItem> loadWorkItems(const QString& projectRelPath) const;
    std::optional<WorkItem> loadWorkItem(const QString& projectRelPath, const QString& id) const;
    bool saveWorkItem(const QString& projectRelPath, const WorkItem& item) const;
    bool deleteWorkItem(const QString& projectRelPath, const QString& id) const;

    // Requirements
    QList<RequirementSpec> loadRequirementSpecs(const QString& projectRelPath) const;
    bool saveRequirementSpec(const QString& projectRelPath, const RequirementSpec& spec) const;
    bool deleteRequirementSpec(const QString& projectRelPath, const QString& id) const;

    QList<Requirement> loadRequirements(const QString& projectRelPath) const;
    std::optional<Requirement> loadRequirement(const QString& projectRelPath, const QString& id) const;
    bool saveRequirement(const QString& projectRelPath, const Requirement& req) const;
    bool deleteRequirement(const QString& projectRelPath, const QString& id) const;

    // Tests
    QList<TestSuite> loadTestSuites(const QString& projectRelPath) const;
    bool saveTestSuite(const QString& projectRelPath, const TestSuite& suite) const;
    bool deleteTestSuite(const QString& projectRelPath, const QString& id) const;

    QList<TestCase> loadTestCases(const QString& projectRelPath) const;
    std::optional<TestCase> loadTestCase(const QString& projectRelPath, const QString& id) const;
    bool saveTestCase(const QString& projectRelPath, const TestCase& tc) const;
    bool deleteTestCase(const QString& projectRelPath, const QString& id) const;

    QList<TestPlan> loadTestPlans(const QString& projectRelPath) const;
    bool saveTestPlan(const QString& projectRelPath, const TestPlan& plan) const;
    bool deleteTestPlan(const QString& projectRelPath, const QString& id) const;

    QList<TestExecution> loadTestExecutions(const QString& projectRelPath) const;
    bool saveTestExecution(const QString& projectRelPath, const TestExecution& exec) const;
    bool deleteTestExecution(const QString& projectRelPath, const QString& id) const;

    // FMEA
    QList<FmeaAnalysis> loadFmeaAnalyses(const QString& projectRelPath) const;
    bool saveFmeaAnalysis(const QString& projectRelPath, const FmeaAnalysis& analysis) const;
    bool deleteFmeaAnalysis(const QString& projectRelPath, const QString& id) const;

    QList<FmeaItem> loadFmeaItems(const QString& projectRelPath) const;
    std::optional<FmeaItem> loadFmeaItem(const QString& projectRelPath, const QString& id) const;
    bool saveFmeaItem(const QString& projectRelPath, const FmeaItem& item) const;
    bool deleteFmeaItem(const QString& projectRelPath, const QString& id) const;

    // Wiki (.md)
    QList<WikiPage> loadWikiPages(const QString& projectRelPath) const;
    std::optional<WikiPage> loadWikiPage(const QString& projectRelPath, const QString& relMdPath) const;
    bool saveWikiPage(const QString& projectRelPath, const WikiPage& page) const;
    bool deleteWikiPage(const QString& projectRelPath, const QString& relMdPath) const;

    // Artifact Revision History
    QList<ArtifactHistoryEntry> loadArtifactHistory(const QString& projectRelPath,
                                                    const QString& artifactId) const;
    bool saveArtifactHistory(const QString& projectRelPath,
                             const QString& artifactId,
                             const QList<ArtifactHistoryEntry>& entries) const;

    // Redmine-style Attachments
    std::optional<AttachmentRef> attachManagedFile(const QString& projectRelPath,
                                                   const QString& artifactId,
                                                   const QString& sourceAbsFilePath,
                                                   const QString& description = {}) const;
    std::optional<AttachmentRef> attachReferencedFile(const QString& projectRelPath,
                                                      const QString& existingAbsFilePath,
                                                      const QString& description = {}) const;
    QString resolveAttachmentAbsPath(const QString& projectRelPath, const AttachmentRef& att) const;

    // Helpers
    static QString currentIsoTimestamp();
    static bool writeTextFileAtomic(const QString& absPath, const QString& content);
    static std::optional<QString> readTextFile(const QString& absPath);
    static QString fileSha256(const QString& absPath);

private:
    void ensureProjectDirs(const QString& absDir) const;
    void ensureGitIgnore() const;
    std::optional<ProjectNode> loadProjectNodeRecursive(const QString& relPath) const;
    QStringList listYamlFiles(const QString& dirPath) const;

    QString m_root;
};

} // namespace plm
