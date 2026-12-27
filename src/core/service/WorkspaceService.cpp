#include "core/service/WorkspaceService.h"
#include "core/storage/YamlSerializer.h"

#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <algorithm>

namespace plm {

WorkspaceService::WorkspaceService(QObject* parent)
    : QObject(parent) {
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString& path) {
        if (!m_suppressWatcher) {
            emit externalChangeDetected(path);
        }
    });
}

bool WorkspaceService::openWorkspace(const QString& dirPath, QString* errorOut) {
    m_repo.setWorkspaceRoot(dirPath);
    if (!m_repo.isValidWorkspace()) {
        if (errorOut) *errorOut = tr("The selected folder does not contain an Advanced-PLM project (project.yaml).");
        return false;
    }
    if (!m_index.open(m_repo.workspaceRoot(), errorOut)) {
        return false;
    }
    return reloadFromDisk(errorOut);
}

bool WorkspaceService::createWorkspace(const QString& dirPath,
                                       const ProjectConfig& rootConfig,
                                       bool enableLifecycle,
                                       const QString& lifecycleTemplate,
                                       QString* errorOut) {
    if (!m_repo.initWorkspace(dirPath, rootConfig, enableLifecycle, lifecycleTemplate, errorOut)) {
        return false;
    }
    if (!m_index.open(m_repo.workspaceRoot(), errorOut)) {
        return false;
    }
    return reloadFromDisk(errorOut);
}

bool WorkspaceService::reloadFromDisk(QString* errorOut) {
    auto tree = m_repo.loadProjectTree(errorOut);
    if (!tree) return false;
    m_rootNode = *tree;
    if (!m_index.rebuild(m_repo, *m_rootNode, errorOut)) {
        return false;
    }
    refreshWatcher();
    emit workspaceChanged();
    return true;
}

void WorkspaceService::rebuildIndexAndNotify() {
    if (!m_rootNode) return;
    m_index.rebuild(m_repo, *m_rootNode);
    emit workspaceChanged();
}

void WorkspaceService::refreshWatcher() {
    const QStringList existing = m_watcher.directories();
    if (!existing.isEmpty()) m_watcher.removePaths(existing);
    if (!m_rootNode) return;

    auto watchProject = [&](const auto& self, const ProjectNode& node) -> void {
        const QString base = node.rawConfig.absoluteDir;
        const QStringList dirs = {
            base,
            QDir(base).filePath(QStringLiteral("tasks")),
            QDir(base).filePath(QStringLiteral("requirements/items")),
            QDir(base).filePath(QStringLiteral("tests/cases")),
            QDir(base).filePath(QStringLiteral("fmea/items")),
            QDir(base).filePath(QStringLiteral("wiki"))
        };
        for (const QString& d : dirs) {
            if (QDir(d).exists()) m_watcher.addPath(d);
        }
        for (const auto& sub : node.subprojects) {
            self(self, sub);
        }
    };
    watchProject(watchProject, *m_rootNode);
}

const ProjectNode* WorkspaceService::findNodeRecursive(const ProjectNode& node, const QString& relPath) const {
    if (node.rawConfig.relativePath == relPath) return &node;
    for (const auto& sub : node.subprojects) {
        if (const auto* found = findNodeRecursive(sub, relPath)) return found;
    }
    return nullptr;
}

const ProjectNode* WorkspaceService::findProjectNode(const QString& projectRelPath) const {
    if (!m_rootNode) return nullptr;
    return findNodeRecursive(*m_rootNode, projectRelPath);
}

QString WorkspaceService::projectDisplayLabel(const QString& projectRelPath) const {
    if (const auto* n = findProjectNode(projectRelPath)) {
        return QStringLiteral("%1 [%2]").arg(n->rawConfig.name, n->rawConfig.prefix);
    }
    return projectRelPath.isEmpty() ? tr("Root Project") : projectRelPath;
}

QStringList WorkspaceService::collectProjectAndSubprojectPaths(const QString& rootRelPath,
                                                               bool includeSubprojects) const {
    QStringList out;
    const auto* startNode = findProjectNode(rootRelPath);
    if (!startNode) {
        out.append(rootRelPath);
        return out;
    }
    if (!includeSubprojects) {
        out.append(startNode->rawConfig.relativePath);
        return out;
    }
    auto walk = [&](const auto& self, const ProjectNode& n) -> void {
        out.append(n.rawConfig.relativePath);
        for (const auto& child : n.subprojects) {
            self(self, child);
        }
    };
    walk(walk, *startNode);
    return out;
}

QList<WorkItem> WorkspaceService::collectWorkItems(const QString& rootRelPath, bool includeSubprojects) const {
    QList<WorkItem> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadWorkItems(p));
    }
    return out;
}

std::optional<WorkItem> WorkspaceService::findWorkItemById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        return m_repo.loadWorkItem(sum->projectPath, id);
    }
    return std::nullopt;
}

QList<RequirementSpec> WorkspaceService::collectRequirementSpecs(const QString& rootRelPath, bool includeSubprojects) const {
    QList<RequirementSpec> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadRequirementSpecs(p));
    }
    return out;
}

QList<Requirement> WorkspaceService::collectRequirements(const QString& rootRelPath, bool includeSubprojects) const {
    QList<Requirement> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadRequirements(p));
    }
    return out;
}

std::optional<Requirement> WorkspaceService::findRequirementById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        return m_repo.loadRequirement(sum->projectPath, id);
    }
    return std::nullopt;
}

QList<TestSuite> WorkspaceService::collectTestSuites(const QString& rootRelPath, bool includeSubprojects) const {
    QList<TestSuite> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadTestSuites(p));
    }
    return out;
}

QList<TestCase> WorkspaceService::collectTestCases(const QString& rootRelPath, bool includeSubprojects) const {
    QList<TestCase> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadTestCases(p));
    }
    return out;
}

std::optional<TestCase> WorkspaceService::findTestCaseById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        return m_repo.loadTestCase(sum->projectPath, id);
    }
    return std::nullopt;
}

QList<TestPlan> WorkspaceService::collectTestPlans(const QString& rootRelPath, bool includeSubprojects) const {
    QList<TestPlan> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadTestPlans(p));
    }
    return out;
}

std::optional<TestPlan> WorkspaceService::findTestPlanById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        for (const auto& tp : m_repo.loadTestPlans(sum->projectPath)) {
            if (tp.id == id) return tp;
        }
    }
    return std::nullopt;
}

QList<TestExecution> WorkspaceService::collectTestExecutions(const QString& rootRelPath, bool includeSubprojects) const {
    QList<TestExecution> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadTestExecutions(p));
    }
    return out;
}

std::optional<TestExecution> WorkspaceService::findTestExecutionById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        for (const auto& ex : m_repo.loadTestExecutions(sum->projectPath)) {
            if (ex.id == id) return ex;
        }
    }
    return std::nullopt;
}

QList<FmeaAnalysis> WorkspaceService::collectFmeaAnalyses(const QString& rootRelPath, bool includeSubprojects) const {
    QList<FmeaAnalysis> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadFmeaAnalyses(p));
    }
    return out;
}

QList<FmeaItem> WorkspaceService::collectFmeaItems(const QString& rootRelPath, bool includeSubprojects) const {
    QList<FmeaItem> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadFmeaItems(p));
    }
    return out;
}

std::optional<FmeaItem> WorkspaceService::findFmeaItemById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        return m_repo.loadFmeaItem(sum->projectPath, id);
    }
    return std::nullopt;
}

QList<Milestone> WorkspaceService::collectMilestones(const QString& rootRelPath, bool includeSubprojects) const {
    QList<Milestone> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadMilestones(p));
    }
    return out;
}

QList<Sprint> WorkspaceService::collectSprints(const QString& rootRelPath, bool includeSubprojects) const {
    QList<Sprint> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadSprints(p));
    }
    return out;
}

bool WorkspaceService::createSubproject(const QString& parentRelPath,
                                        const QString& slug,
                                        const ProjectConfig& subConfig,
                                        QString* errorOut) {
    m_suppressWatcher = true;
    const bool ok = m_repo.createSubproject(parentRelPath, slug, subConfig, errorOut);
    m_suppressWatcher = false;
    if (ok) reloadFromDisk();
    return ok;
}

// ---------------------------------------------------------------------------
// Artifact History Tracking
// ---------------------------------------------------------------------------
void WorkspaceService::recordArtifactHistory(const QString& projectRelPath,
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
                                             const QList<FieldChange>& changes) {
    if (artifactId.isEmpty()) return;

    if (!existed) {
        ArtifactHistoryEntry entry;
        entry.revision = 1;
        entry.timestamp = timestamp;
        entry.author = author;
        entry.version = version;
        entry.contentHash = newHash;
        entry.changeSummary = QStringLiteral("Initial version");
        m_repo.saveArtifactHistory(projectRelPath, artifactId, {entry});
        return;
    }

    if (changes.isEmpty() && prevHash == newHash) {
        return;
    }

    QList<ArtifactHistoryEntry> history = m_repo.loadArtifactHistory(projectRelPath, artifactId);
    if (history.isEmpty()) {
        ArtifactHistoryEntry baseline;
        baseline.revision = 1;
        baseline.timestamp = prevTimestamp;
        baseline.author = prevAuthor;
        baseline.version = prevVersion;
        baseline.contentHash = prevHash;
        baseline.changeSummary = QStringLiteral("Baseline before tracked edit");
        history.append(baseline);
    }

    QString summary;
    if (!changes.isEmpty()) {
        QStringList fieldNames;
        const int maxShown = 4;
        for (int i = 0; i < changes.size() && i < maxShown; ++i) {
            fieldNames.append(changes[i].field);
        }
        summary = QStringLiteral("Updated %1").arg(fieldNames.join(QStringLiteral(", ")));
        if (changes.size() > maxShown) {
            summary += QStringLiteral(" (+%1 more)").arg(changes.size() - maxShown);
        }
    } else {
        summary = QStringLiteral("Updated content");
    }

    ArtifactHistoryEntry entry;
    entry.revision = history.last().revision + 1;
    entry.timestamp = timestamp;
    entry.author = author;
    entry.version = version;
    entry.contentHash = newHash;
    entry.previousHash = prevHash;
    entry.changeSummary = summary;
    entry.changes = changes;
    history.append(entry);

    m_repo.saveArtifactHistory(projectRelPath, artifactId, history);
}

// ---------------------------------------------------------------------------
// Save & Delete wrappers
// ---------------------------------------------------------------------------
#define PLM_SAVE_IMPL(Method, Type, RepoMethod) \
bool WorkspaceService::Method(const QString& projectRelPath, Type obj) { \
    const QString now = RepositoryManager::currentIsoTimestamp(); \
    if (obj.createdAt.isEmpty()) obj.createdAt = now; \
    obj.updatedAt = now; \
    m_suppressWatcher = true; \
    const bool ok = m_repo.RepoMethod(projectRelPath, obj); \
    m_suppressWatcher = false; \
    if (ok) rebuildIndexAndNotify(); \
    return ok; \
}

#define PLM_DEL_IMPL(Method, RepoMethod) \
bool WorkspaceService::Method(const QString& projectRelPath, const QString& id) { \
    m_suppressWatcher = true; \
    const bool ok = m_repo.RepoMethod(projectRelPath, id); \
    m_suppressWatcher = false; \
    if (ok) rebuildIndexAndNotify(); \
    return ok; \
}

bool WorkspaceService::saveWorkItem(const QString& projectRelPath, WorkItem item) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    const auto existing = m_repo.loadWorkItem(projectRelPath, item.id);
    if (item.createdAt.isEmpty()) item.createdAt = existing ? existing->createdAt : now;
    if (item.createdAt.isEmpty()) item.createdAt = now;
    item.updatedAt = now;

    const QString newHash = YamlSerializer::semanticHash(item);
    const QString prevHash = existing ? YamlSerializer::semanticHash(*existing) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffWorkItem(*existing, item) : QList<FieldChange>{};
    const QString author = !item.owner.isEmpty() ? item.owner : item.creator;
    const QString prevAuthor = existing ? (!existing->owner.isEmpty() ? existing->owner : existing->creator) : QString();
    const QString prevTs = existing ? (!existing->updatedAt.isEmpty() ? existing->updatedAt : existing->createdAt) : QString();

    m_suppressWatcher = true;
    const bool ok = m_repo.saveWorkItem(projectRelPath, item);
    if (ok) {
        recordArtifactHistory(projectRelPath, item.id, now, author, item.version, newHash,
                              existing.has_value(), prevTs, prevAuthor,
                              existing ? existing->version : QString(), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) rebuildIndexAndNotify();
    return ok;
}
PLM_DEL_IMPL(deleteWorkItem, deleteWorkItem)

PLM_SAVE_IMPL(saveRequirementSpec, RequirementSpec, saveRequirementSpec)
PLM_DEL_IMPL(deleteRequirementSpec, deleteRequirementSpec)

bool WorkspaceService::saveRequirement(const QString& projectRelPath, Requirement req) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    const auto existing = m_repo.loadRequirement(projectRelPath, req.id);
    if (req.createdAt.isEmpty()) req.createdAt = existing ? existing->createdAt : now;
    if (req.createdAt.isEmpty()) req.createdAt = now;
    req.updatedAt = now;

    const QString newHash = YamlSerializer::semanticHash(req);
    const QString prevHash = existing ? YamlSerializer::semanticHash(*existing) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffRequirement(*existing, req) : QList<FieldChange>{};
    const QString prevTs = existing ? (!existing->updatedAt.isEmpty() ? existing->updatedAt : existing->createdAt) : QString();

    m_suppressWatcher = true;
    const bool ok = m_repo.saveRequirement(projectRelPath, req);
    if (ok) {
        recordArtifactHistory(projectRelPath, req.id, now, req.owner, req.version, newHash,
                              existing.has_value(), prevTs, existing ? existing->owner : QString(),
                              existing ? existing->version : QString(), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) rebuildIndexAndNotify();
    return ok;
}
PLM_DEL_IMPL(deleteRequirement, deleteRequirement)

PLM_SAVE_IMPL(saveTestSuite, TestSuite, saveTestSuite)
PLM_DEL_IMPL(deleteTestSuite, deleteTestSuite)

bool WorkspaceService::saveTestCase(const QString& projectRelPath, TestCase tc) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    const auto existing = m_repo.loadTestCase(projectRelPath, tc.id);
    if (tc.createdAt.isEmpty()) tc.createdAt = existing ? existing->createdAt : now;
    if (tc.createdAt.isEmpty()) tc.createdAt = now;
    tc.updatedAt = now;

    const QString newHash = YamlSerializer::semanticHash(tc);
    const QString prevHash = existing ? YamlSerializer::semanticHash(*existing) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffTestCase(*existing, tc) : QList<FieldChange>{};
    const QString prevTs = existing ? (!existing->updatedAt.isEmpty() ? existing->updatedAt : existing->createdAt) : QString();

    m_suppressWatcher = true;
    const bool ok = m_repo.saveTestCase(projectRelPath, tc);
    if (ok) {
        recordArtifactHistory(projectRelPath, tc.id, now, tc.owner, tc.version, newHash,
                              existing.has_value(), prevTs, existing ? existing->owner : QString(),
                              existing ? existing->version : QString(), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) rebuildIndexAndNotify();
    return ok;
}
PLM_DEL_IMPL(deleteTestCase, deleteTestCase)
PLM_SAVE_IMPL(saveTestPlan, TestPlan, saveTestPlan)
PLM_DEL_IMPL(deleteTestPlan, deleteTestPlan)

bool WorkspaceService::saveTestExecution(const QString& projectRelPath, TestExecution exec) {
    if (exec.executedAt.isEmpty()) exec.executedAt = RepositoryManager::currentIsoTimestamp();
    m_suppressWatcher = true;
    const bool ok = m_repo.saveTestExecution(projectRelPath, exec);
    m_suppressWatcher = false;
    if (ok) rebuildIndexAndNotify();
    return ok;
}
PLM_DEL_IMPL(deleteTestExecution, deleteTestExecution)

PLM_SAVE_IMPL(saveFmeaAnalysis, FmeaAnalysis, saveFmeaAnalysis)
PLM_DEL_IMPL(deleteFmeaAnalysis, deleteFmeaAnalysis)

bool WorkspaceService::saveFmeaItem(const QString& projectRelPath, FmeaItem item) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    const auto existing = m_repo.loadFmeaItem(projectRelPath, item.id);
    if (item.createdAt.isEmpty()) item.createdAt = existing ? existing->createdAt : now;
    if (item.createdAt.isEmpty()) item.createdAt = now;
    item.updatedAt = now;

    const QString newHash = YamlSerializer::semanticHash(item);
    const QString prevHash = existing ? YamlSerializer::semanticHash(*existing) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffFmeaItem(*existing, item) : QList<FieldChange>{};
    const QString prevTs = existing ? (!existing->updatedAt.isEmpty() ? existing->updatedAt : existing->createdAt) : QString();

    m_suppressWatcher = true;
    const bool ok = m_repo.saveFmeaItem(projectRelPath, item);
    if (ok) {
        recordArtifactHistory(projectRelPath, item.id, now, item.actionOwner, item.version, newHash,
                              existing.has_value(), prevTs, existing ? existing->actionOwner : QString(),
                              existing ? existing->version : QString(), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) rebuildIndexAndNotify();
    return ok;
}
PLM_DEL_IMPL(deleteFmeaItem, deleteFmeaItem)

bool WorkspaceService::saveWikiPage(const QString& projectRelPath, const WikiPage& page) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    const QString relPath = QDir::cleanPath(page.relativePath);
    const auto existing = m_repo.loadWikiPage(projectRelPath, relPath);

    WikiPage normalized = page;
    normalized.relativePath = relPath;
    if (normalized.id.isEmpty()) {
        normalized.id = QStringLiteral("WIKI:%1").arg(relPath);
    }
    if (normalized.title.isEmpty()) {
        normalized.title = WikiPage::extractTitle(normalized.content, QFileInfo(relPath).completeBaseName());
    }

    const QString newHash = YamlSerializer::semanticHashString(normalized.content);
    const QString prevHash = existing ? YamlSerializer::semanticHashString(existing->content) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffWikiPage(*existing, normalized) : QList<FieldChange>{};

    m_suppressWatcher = true;
    const bool ok = m_repo.saveWikiPage(projectRelPath, page);
    if (ok) {
        recordArtifactHistory(projectRelPath, normalized.id, now, {}, QStringLiteral("1.0"), newHash,
                              existing.has_value(), existing ? existing->updatedAt : QString(), {},
                              QStringLiteral("1.0"), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) rebuildIndexAndNotify();
    return ok;
}
PLM_DEL_IMPL(deleteWikiPage, deleteWikiPage)

bool WorkspaceService::saveLifecycleConfig(const QString& projectRelPath, const LifecycleConfig& cfg) {
    m_suppressWatcher = true;
    const bool ok = m_repo.saveLifecycleConfig(projectRelPath, cfg);
    m_suppressWatcher = false;
    if (ok) emit workspaceChanged();
    return ok;
}

bool WorkspaceService::saveLifecyclePhase(const QString& projectRelPath, const LifecyclePhase& phase) {
    m_suppressWatcher = true;
    const bool ok = m_repo.saveLifecyclePhase(projectRelPath, phase);
    m_suppressWatcher = false;
    if (ok) emit workspaceChanged();
    return ok;
}

PLM_SAVE_IMPL(saveMilestone, Milestone, saveMilestone)
PLM_DEL_IMPL(deleteMilestone, deleteMilestone)
PLM_SAVE_IMPL(saveSprint, Sprint, saveSprint)
PLM_DEL_IMPL(deleteSprint, deleteSprint)

bool WorkspaceService::saveBaseline(const QString& projectRelPath, const Baseline& bl) {
    m_suppressWatcher = true;
    const bool ok = m_repo.saveBaseline(projectRelPath, bl);
    m_suppressWatcher = false;
    if (ok) emit workspaceChanged();
    return ok;
}
PLM_DEL_IMPL(deleteBaseline, deleteBaseline)

// ---------------------------------------------------------------------------
// Unified Artifact Mutation (Links & Attachments)
// ---------------------------------------------------------------------------
template <typename Fn>
bool WorkspaceService::mutateArtifactById(const QString& artifactId, Fn&& mutator) {
    const auto summary = m_index.findArtifact(artifactId);
    if (!summary) return false;
    const QString proj = summary->projectPath;

    switch (summary->type) {
    case ArtifactType::WorkItem: {
        auto obj = m_repo.loadWorkItem(proj, artifactId);
        if (!obj) return false;
        if (!mutator(obj->links, obj->attachments)) return false;
        return saveWorkItem(proj, *obj);
    }
    case ArtifactType::Requirement: {
        auto obj = m_repo.loadRequirement(proj, artifactId);
        if (!obj) return false;
        if (!mutator(obj->links, obj->attachments)) return false;
        return saveRequirement(proj, *obj);
    }
    case ArtifactType::TestCase: {
        auto obj = m_repo.loadTestCase(proj, artifactId);
        if (!obj) return false;
        if (!mutator(obj->links, obj->attachments)) return false;
        return saveTestCase(proj, *obj);
    }
    case ArtifactType::TestPlan: {
        const auto plans = m_repo.loadTestPlans(proj);
        for (auto p : plans) {
            if (p.id == artifactId) {
                if (!mutator(p.links, p.attachments)) return false;
                return saveTestPlan(proj, p);
            }
        }
        return false;
    }
    case ArtifactType::TestExecution: {
        const auto execs = m_repo.loadTestExecutions(proj);
        for (auto ex : execs) {
            if (ex.id == artifactId) {
                if (!mutator(ex.links, ex.attachments)) return false;
                return saveTestExecution(proj, ex);
            }
        }
        return false;
    }
    case ArtifactType::FmeaAnalysis: {
        const auto analyses = m_repo.loadFmeaAnalyses(proj);
        for (auto a : analyses) {
            if (a.id == artifactId) {
                if (!mutator(a.links, a.attachments)) return false;
                return saveFmeaAnalysis(proj, a);
            }
        }
        return false;
    }
    case ArtifactType::FmeaItem: {
        auto obj = m_repo.loadFmeaItem(proj, artifactId);
        if (!obj) return false;
        if (!mutator(obj->links, obj->attachments)) return false;
        return saveFmeaItem(proj, *obj);
    }
    default:
        return false;
    }
}

bool WorkspaceService::addLink(const QString& sourceId, const QString& targetId, const QString& relation) {
    if (sourceId.isEmpty() || targetId.isEmpty() || sourceId == targetId) return false;
    const auto target = m_index.findArtifact(targetId);

    return mutateArtifactById(sourceId, [&](QList<ArtifactLink>& links, QList<AttachmentRef>&) {
        for (const auto& l : links) {
            if (l.targetId == targetId && l.relation == relation) return false;
        }
        ArtifactLink link;
        link.targetId = targetId;
        link.relation = relation;
        if (target) {
            link.targetVersion = target->version;
            link.targetHash = target->contentHash;
        }
        links.append(link);
        return true;
    });
}

bool WorkspaceService::removeLink(const QString& sourceId, const QString& targetId, const QString& relation) {
    return mutateArtifactById(sourceId, [&](QList<ArtifactLink>& links, QList<AttachmentRef>&) {
        for (int i = 0; i < links.size(); ++i) {
            if (links[i].targetId == targetId && links[i].relation == relation) {
                links.removeAt(i);
                return true;
            }
        }
        return false;
    });
}

bool WorkspaceService::clearSuspectLink(const QString& sourceId,
                                        const QString& targetId,
                                        const QString& relation,
                                        const QString& reviewerName) {
    const auto target = m_index.findArtifact(targetId);
    if (!target) return false;

    return mutateArtifactById(sourceId, [&](QList<ArtifactLink>& links, QList<AttachmentRef>&) {
        for (auto& l : links) {
            if (l.targetId == targetId && l.relation == relation) {
                l.targetVersion = target->version;
                l.targetHash = target->contentHash;
                l.suspectClearedAt = RepositoryManager::currentIsoTimestamp();
                l.suspectClearedBy = reviewerName;
                return true;
            }
        }
        return false;
    });
}

QList<IndexedLinkRecord> WorkspaceService::allLinks(const QString& projectPrefix) const {
    return m_index.allLinks(projectPrefix);
}

QList<IndexedArtifactSummary> WorkspaceService::allArtifacts(const QString& projectPrefix) const {
    const auto all = m_index.allArtifacts(QString());
    if (projectPrefix.isEmpty()) return all;
    QList<IndexedArtifactSummary> filtered;
    const QString subPrefix = projectPrefix + QLatin1Char('/');
    for (const auto& a : all) {
        if (a.projectPath == projectPrefix || a.projectPath.startsWith(subPrefix)) {
            filtered.append(a);
        }
    }
    return filtered;
}

QStringList WorkspaceService::collectAllManualTags() const {
    if (!isOpen()) return {};
    QMap<QString, QString> deduped; // lower -> canonical first-seen trimmed tag
    auto addTags = [&](const QStringList& tags) {
        for (const QString& raw : tags) {
            const QString t = raw.trimmed();
            if (t.isEmpty()) continue;
            const QString key = t.toLower();
            if (!deduped.contains(key)) {
                deduped.insert(key, t);
            }
        }
    };

    for (const QString& p : collectProjectAndSubprojectPaths(QString(), true)) {
        for (const auto& w : m_repo.loadWorkItems(p))   addTags(w.tags);
        for (const auto& r : m_repo.loadRequirements(p)) addTags(r.tags);
        for (const auto& tc : m_repo.loadTestCases(p))   addTags(tc.tags);
        for (const auto& fi : m_repo.loadFmeaItems(p))   addTags(fi.tags);
        for (const auto& ms : m_repo.loadMilestones(p))  addTags(ms.tags);
    }

    QStringList out = deduped.values();
    std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
        return QString::localeAwareCompare(a.toLower(), b.toLower()) < 0;
    });
    return out;
}

LinkTagSummary WorkspaceService::collectLinkTagSummary() const {
    LinkTagSummary out;
    if (!isOpen()) return out;
    for (const auto& lk : m_index.allLinks()) {
        if (lk.relation != QLatin1String("references")) {
            out.linkedIds.insert(lk.sourceId);
            out.linkedIds.insert(lk.targetId);
        }
        if (lk.suspect) {
            out.suspectIds.insert(lk.sourceId);
            out.suspectIds.insert(lk.targetId);
        }
    }
    return out;
}

QList<ArtifactHistoryEntry> WorkspaceService::artifactHistory(const QString& artifactId) const {
    if (artifactId.isEmpty()) return {};
    if (const auto summary = m_index.findArtifact(artifactId)) {
        QString localId = artifactId;
        if (summary->type == ArtifactType::WikiPage && !summary->projectPath.isEmpty()) {
            const QString prefix = summary->projectPath + QLatin1Char('/');
            if (localId.startsWith(prefix)) {
                localId = localId.mid(prefix.size());
            }
        }
        return m_repo.loadArtifactHistory(summary->projectPath, localId);
    }
    return m_repo.loadArtifactHistory(QString(), artifactId);
}

SuspectDiffResult WorkspaceService::suspectLinkDiff(const QString& targetId,
                                                    const QString& recordedHash,
                                                    const QString& recordedVersion) const {
    SuspectDiffResult res;
    res.targetId = targetId;
    res.recordedHash = recordedHash;
    res.recordedVersion = recordedVersion;

    if (const auto summary = m_index.findArtifact(targetId)) {
        res.currentVersion = summary->version;
        res.currentHash = summary->contentHash;
    }

    const QList<ArtifactHistoryEntry> history = artifactHistory(targetId);
    int matchIdx = -1;
    for (int i = static_cast<int>(history.size()) - 1; i >= 0; --i) {
        if (!recordedHash.isEmpty()) {
            if (history[i].contentHash == recordedHash) {
                matchIdx = i;
                break;
            }
        } else if (!recordedVersion.isEmpty()) {
            if (history[i].version == recordedVersion) {
                matchIdx = i;
                break;
            }
        }
    }

    if (matchIdx < 0) {
        res.exactBaselineFound = false;
        res.revisionsSinceLink = history;
        return res;
    }

    res.exactBaselineFound = true;
    QStringList fieldOrder;
    QMap<QString, FieldChange> folded;

    for (int i = matchIdx + 1; i < history.size(); ++i) {
        const auto& rev = history[i];
        res.revisionsSinceLink.append(rev);
        for (const auto& ch : rev.changes) {
            if (!folded.contains(ch.field)) {
                fieldOrder.append(ch.field);
                folded.insert(ch.field, ch);
            } else {
                folded[ch.field].newValue = ch.newValue;
            }
        }
    }

    for (const QString& field : fieldOrder) {
        const auto& ch = folded[field];
        if (ch.oldValue != ch.newValue) {
            res.netChanges.append(ch);
        }
    }

    return res;
}

QList<AttachmentRef> WorkspaceService::attachmentsForArtifact(const QString& artifactId) const {
    const auto summary = m_index.findArtifact(artifactId);
    if (!summary) return {};
    const QString proj = summary->projectPath;

    switch (summary->type) {
    case ArtifactType::WorkItem:
        if (auto o = m_repo.loadWorkItem(proj, artifactId)) return o->attachments;
        break;
    case ArtifactType::Requirement:
        if (auto o = m_repo.loadRequirement(proj, artifactId)) return o->attachments;
        break;
    case ArtifactType::TestCase:
        if (auto o = m_repo.loadTestCase(proj, artifactId)) return o->attachments;
        break;
    case ArtifactType::FmeaItem:
        if (auto o = m_repo.loadFmeaItem(proj, artifactId)) return o->attachments;
        break;
    case ArtifactType::TestPlan:
        for (const auto& p : m_repo.loadTestPlans(proj)) if (p.id == artifactId) return p.attachments;
        break;
    case ArtifactType::TestExecution:
        for (const auto& ex : m_repo.loadTestExecutions(proj)) if (ex.id == artifactId) return ex.attachments;
        break;
    case ArtifactType::FmeaAnalysis:
        for (const auto& a : m_repo.loadFmeaAnalyses(proj)) if (a.id == artifactId) return a.attachments;
        break;
    default:
        break;
    }
    return {};
}

bool WorkspaceService::attachFileToArtifact(const QString& artifactId,
                                            const QString& absFilePath,
                                            bool managedCopy,
                                            const QString& description) {
    const auto summary = m_index.findArtifact(artifactId);
    if (!summary) return false;
    const auto att = managedCopy
        ? m_repo.attachManagedFile(summary->projectPath, artifactId, absFilePath, description)
        : m_repo.attachReferencedFile(summary->projectPath, absFilePath, description);
    if (!att) return false;

    return mutateArtifactById(artifactId, [&](QList<ArtifactLink>&, QList<AttachmentRef>& atts) {
        atts.append(*att);
        return true;
    });
}

bool WorkspaceService::removeAttachmentFromArtifact(const QString& artifactId, const QString& attachmentId) {
    return mutateArtifactById(artifactId, [&](QList<ArtifactLink>&, QList<AttachmentRef>& atts) {
        for (int i = 0; i < atts.size(); ++i) {
            if (atts[i].id == attachmentId) {
                atts.removeAt(i);
                return true;
            }
        }
        return false;
    });
}

} // namespace plm
