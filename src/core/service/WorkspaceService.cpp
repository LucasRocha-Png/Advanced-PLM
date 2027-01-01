#include "core/service/WorkspaceService.h"
#include "core/model/ArtifactSchema.h"
#include "core/model/DashboardLayoutTree.h"
#include "core/service/DashboardTemplates.h"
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
    m_repo.clearParseWarnings();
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

QString WorkspaceService::nextArtifactId(const QString& projectRelPath,
                                         const QString& prefix,
                                         const QString& typeCode,
                                         const QString& subDir) const {
    return m_repo.nextArtifactId(projectRelPath, prefix, typeCode, subDir, m_index.allArtifactIds());
}

void WorkspaceService::refreshWatcher() {
    const QStringList existing = m_watcher.directories();
    if (!existing.isEmpty()) m_watcher.removePaths(existing);
    if (!m_rootNode) return;

    auto watchProject = [&](const auto& self, const ProjectNode& node) -> void {
        const QString base = node.rawConfig.absoluteDir;
        const QStringList dirs = {
            base,
            QDir(base).filePath(QStringLiteral("lifecycle")),
            QDir(base).filePath(QStringLiteral("milestones")),
            QDir(base).filePath(QStringLiteral("sprints")),
            QDir(base).filePath(QStringLiteral("baselines")),
            QDir(base).filePath(QStringLiteral("tasks")),
            QDir(base).filePath(QStringLiteral("requirements/specs")),
            QDir(base).filePath(QStringLiteral("requirements/items")),
            QDir(base).filePath(QStringLiteral("tests/suites")),
            QDir(base).filePath(QStringLiteral("tests/cases")),
            QDir(base).filePath(QStringLiteral("tests/plans")),
            QDir(base).filePath(QStringLiteral("tests/builds")),
            QDir(base).filePath(QStringLiteral("tests/executions")),
            QDir(base).filePath(QStringLiteral("fmea/analyses")),
            QDir(base).filePath(QStringLiteral("fmea/items")),
            QDir(base).filePath(QStringLiteral("fmea/mitigations")),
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

QList<TestBuild> WorkspaceService::collectTestBuilds(const QString& rootRelPath, bool includeSubprojects) const {
    QList<TestBuild> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadTestBuilds(p));
    }
    return out;
}

std::optional<TestBuild> WorkspaceService::findTestBuildById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        return m_repo.loadTestBuild(sum->projectPath, id);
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

QList<FmeaMitigation> WorkspaceService::collectFmeaMitigations(const QString& rootRelPath, bool includeSubprojects) const {
    QList<FmeaMitigation> out;
    for (const QString& p : collectProjectAndSubprojectPaths(rootRelPath, includeSubprojects)) {
        out.append(m_repo.loadFmeaMitigations(p));
    }
    return out;
}

std::optional<FmeaMitigation> WorkspaceService::findFmeaMitigationById(const QString& id) const {
    if (const auto sum = m_index.findArtifact(id)) {
        return m_repo.loadFmeaMitigation(sum->projectPath, id);
    }
    return std::nullopt;
}

QList<FmeaMitigation> WorkspaceService::mitigationsForFmeaItem(const QString& fmeaItemId) const {
    QList<FmeaMitigation> out;
    if (fmeaItemId.isEmpty()) return out;

    QSet<QString> seen;
    auto tryAdd = [&](const QString& mitId, const QString& projPath) {
        if (mitId.isEmpty() || seen.contains(mitId)) return;
        seen.insert(mitId);
        if (auto m = m_repo.loadFmeaMitigation(projPath, mitId)) {
            out.append(*m);
        } else if (auto m2 = findFmeaMitigationById(mitId)) {
            out.append(*m2);
        }
    };

    for (const auto& lk : m_index.incomingLinks(fmeaItemId)) {
        if (lk.relation == QLatin1String("mitigates") && lk.sourceType == ArtifactType::FmeaMitigation) {
            tryAdd(lk.sourceId, lk.sourceProject);
        }
    }
    for (const auto& lk : m_index.outgoingLinks(fmeaItemId)) {
        if (lk.relation == QLatin1String("mitigated_by") && lk.targetType == ArtifactType::FmeaMitigation) {
            tryAdd(lk.targetId, lk.targetProject);
        }
    }

    std::sort(out.begin(), out.end(), [](const FmeaMitigation& a, const FmeaMitigation& b) {
        return a.id < b.id;
    });
    return out;
}

QList<FmeaItem> WorkspaceService::fmeaItemsForMitigation(const QString& mitigationId) const {
    QList<FmeaItem> out;
    if (mitigationId.isEmpty()) return out;

    QSet<QString> seen;
    auto tryAdd = [&](const QString& itemId, const QString& projPath) {
        if (itemId.isEmpty() || seen.contains(itemId)) return;
        seen.insert(itemId);
        if (auto fi = m_repo.loadFmeaItem(projPath, itemId)) {
            out.append(*fi);
        } else if (auto fi2 = findFmeaItemById(itemId)) {
            out.append(*fi2);
        }
    };

    for (const auto& lk : m_index.outgoingLinks(mitigationId)) {
        if (lk.relation == QLatin1String("mitigates") && lk.targetType == ArtifactType::FmeaItem) {
            tryAdd(lk.targetId, lk.targetProject);
        }
    }
    for (const auto& lk : m_index.incomingLinks(mitigationId)) {
        if (lk.relation == QLatin1String("mitigated_by") && lk.sourceType == ArtifactType::FmeaItem) {
            tryAdd(lk.sourceId, lk.sourceProject);
        }
    }

    std::sort(out.begin(), out.end(), [](const FmeaItem& a, const FmeaItem& b) {
        return a.id < b.id;
    });
    return out;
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

bool WorkspaceService::isPrefixUnique(const QString& prefix,
                                      const QString& ignoreProjectRelPath) const {
    const QString normalized = prefix.trimmed().toUpper();
    if (normalized.isEmpty()) return false;
    if (!m_rootNode) return m_repo.isPrefixUnique(prefix, ignoreProjectRelPath);

    bool unique = true;
    auto walk = [&](const auto& self, const ProjectNode& node) -> void {
        if (!unique) return;
        if (node.rawConfig.relativePath != ignoreProjectRelPath &&
            node.rawConfig.prefix.trimmed().toUpper() == normalized) {
            unique = false;
            return;
        }
        for (const auto& sub : node.subprojects) {
            self(self, sub);
        }
    };
    walk(walk, *m_rootNode);
    return unique;
}

bool WorkspaceService::updateProjectConfig(const QString& projectRelPath,
                                           const ProjectConfig& updated,
                                           QString* errorOut) {
    if (!m_rootNode) {
        if (errorOut) *errorOut = tr("No workspace is currently open.");
        return false;
    }
    const ProjectNode* existing = findProjectNode(projectRelPath);
    if (!existing) {
        if (errorOut) *errorOut = tr("Project not found: %1").arg(projectRelPath);
        return false;
    }

    ProjectConfig cfg = updated;
    cfg.name = cfg.name.trimmed();
    cfg.prefix = cfg.prefix.trimmed().toUpper();
    if (cfg.id.isEmpty()) cfg.id = existing->rawConfig.id;
    if (projectRelPath.isEmpty()) cfg.inherits = false;

    if (cfg.name.isEmpty()) {
        if (errorOut) *errorOut = tr("Project name cannot be empty.");
        return false;
    }
    if (cfg.prefix.isEmpty() || !RepositoryManager::isSafeArtifactId(cfg.prefix)) {
        if (errorOut) *errorOut = tr("Project prefix is invalid.");
        return false;
    }
    if (!isPrefixUnique(cfg.prefix, projectRelPath)) {
        if (errorOut) *errorOut = tr("Project prefix '%1' is already in use by another project.").arg(cfg.prefix);
        return false;
    }

    m_suppressWatcher = true;
    const bool ok = m_repo.saveProjectConfig(projectRelPath, cfg, errorOut);
    m_suppressWatcher = false;
    if (!ok) return false;

    return reloadFromDisk(errorOut);
}

bool WorkspaceService::renameSubproject(const QString& projectRelPath,
                                        const QString& newName,
                                        QString* errorOut) {
    if (!m_rootNode) {
        if (errorOut) *errorOut = tr("No workspace is currently open.");
        return false;
    }
    if (projectRelPath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = tr("Cannot rename root project via renameSubproject; use updateProjectConfig.");
        return false;
    }
    if (!findProjectNode(projectRelPath)) {
        if (errorOut) *errorOut = tr("Subproject not found: %1").arg(projectRelPath);
        return false;
    }

    m_suppressWatcher = true;
    const bool ok = m_repo.renameSubproject(projectRelPath, newName, errorOut);
    m_suppressWatcher = false;
    if (!ok) return false;

    return reloadFromDisk(errorOut);
}

bool WorkspaceService::deleteSubproject(const QString& projectRelPath,
                                        QString* errorOut) {
    if (!m_rootNode) {
        if (errorOut) *errorOut = tr("No workspace is currently open.");
        return false;
    }
    if (projectRelPath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = tr("Cannot delete the root project.");
        return false;
    }
    if (!findProjectNode(projectRelPath)) {
        if (errorOut) *errorOut = tr("Subproject not found: %1").arg(projectRelPath);
        return false;
    }

    m_suppressWatcher = true;
    const QStringList existingWatched = m_watcher.directories();
    if (!existingWatched.isEmpty()) m_watcher.removePaths(existingWatched);
    const bool ok = m_repo.deleteSubproject(projectRelPath, errorOut);
    m_suppressWatcher = false;
    if (!ok) {
        refreshWatcher();
        return false;
    }

    return reloadFromDisk(errorOut);
}

namespace {

QString parentProjectRelPath(const QString& relPath) {
    QString p = relPath.trimmed();
    while (p.endsWith(QLatin1Char('/'))) p.chop(1);
    if (p.isEmpty()) return {};
    const int idx = p.lastIndexOf(QStringLiteral("/subprojects/"));
    if (idx >= 0) {
        return p.left(idx);
    }
    if (p.startsWith(QStringLiteral("subprojects/"))) {
        return {};
    }
    return {};
}

} // namespace

std::optional<DashboardConfig> WorkspaceService::loadDashboardConfig(const QString& projectRelPath) const {
    return m_repo.loadDashboardConfig(projectRelPath);
}

DashboardConfig WorkspaceService::resolveDashboardConfig(const QString& projectRelPath,
                                                         bool* isInheritedOut,
                                                         QString* sourceProjectPathOut) const {
    if (isInheritedOut) *isInheritedOut = false;
    if (sourceProjectPathOut) *sourceProjectPathOut = projectRelPath;

    const auto ownOpt = m_repo.loadDashboardConfig(projectRelPath);
    const bool isSubproject = !projectRelPath.trimmed().isEmpty();

    // Local own dashboard (either root, or subproject that explicitly opted out of inheritance)
    if (ownOpt && (!isSubproject || !ownOpt->inheritFromParent) && !ownOpt->tabs.isEmpty()) {
        DashboardConfig cfg = *ownOpt;
        for (auto& t : cfg.tabs) {
            DashboardLayoutTree::normalizeTab(t);
        }
        return cfg;
    }

    // Subproject inheritance: walk up the ancestor chain
    if (isSubproject) {
        QString cursor = parentProjectRelPath(projectRelPath);
        int safetyDepth = 0;
        while (safetyDepth++ < 16) {
            const auto ancOpt = m_repo.loadDashboardConfig(cursor);
            const bool ancIsSub = !cursor.trimmed().isEmpty();
            if (ancOpt && (!ancIsSub || !ancOpt->inheritFromParent) && !ancOpt->tabs.isEmpty()) {
                DashboardConfig cfg = *ancOpt;
                cfg.inheritFromParent = true;
                for (auto& t : cfg.tabs) {
                    DashboardLayoutTree::normalizeTab(t);
                }
                if (isInheritedOut) *isInheritedOut = true;
                if (sourceProjectPathOut) *sourceProjectPathOut = cursor;
                return cfg;
            }
            if (!ancIsSub) {
                break;
            }
            cursor = parentProjectRelPath(cursor);
        }

        const ProjectNode* rootNode = rootProject();
        DashboardConfig defCfg = DashboardTemplates::makeDefaultElmDashboard(
            rootNode ? &rootNode->effectiveConfig : nullptr);
        defCfg.inheritFromParent = true;
        if (isInheritedOut) *isInheritedOut = true;
        if (sourceProjectPathOut) *sourceProjectPathOut = QString();
        return defCfg;
    }

    // Root project without dashboard.yaml yet -> default 4-tab IBM ELM template
    const ProjectNode* node = findProjectNode(projectRelPath);
    return DashboardTemplates::makeDefaultElmDashboard(node ? &node->effectiveConfig : nullptr);
}

bool WorkspaceService::saveDashboardConfig(const QString& projectRelPath, DashboardConfig dashboard) {
    dashboard.updatedAt = RepositoryManager::currentIsoTimestamp();
    for (auto& t : dashboard.tabs) {
        DashboardLayoutTree::normalizeTab(t);
    }
    m_suppressWatcher = true;
    const bool ok = m_repo.saveDashboardConfig(projectRelPath, dashboard);
    m_suppressWatcher = false;
    if (ok) emit workspaceChanged();
    return ok;
}

bool WorkspaceService::setDashboardInheritFromParent(const QString& projectRelPath, bool inherit) {
    if (projectRelPath.trimmed().isEmpty()) {
        return false; // Root project cannot inherit from a parent
    }
    DashboardConfig cfg;
    if (inherit) {
        cfg.schemaVersion = 2;
        cfg.inheritFromParent = true;
        cfg.tabs.clear();
    } else {
        // Materialize currently inherited layout into this subproject so user can edit locally
        cfg = resolveDashboardConfig(projectRelPath);
        cfg.inheritFromParent = false;
    }
    return saveDashboardConfig(projectRelPath, std::move(cfg));
}

std::optional<QString> WorkspaceService::importDashboardImage(const QString& projectRelPath,
                                                              const QString& sourceAbsFilePath) {
    m_suppressWatcher = true;
    auto rel = m_repo.importDashboardImage(projectRelPath, sourceAbsFilePath);
    m_suppressWatcher = false;
    if (rel) emit workspaceChanged();
    return rel;
}

bool WorkspaceService::removeDashboardImage(const QString& projectRelPath,
                                            const QString& imageRelativePath) {
    m_suppressWatcher = true;
    const bool ok = m_repo.removeDashboardImage(projectRelPath, imageRelativePath);
    m_suppressWatcher = false;
    if (ok) emit workspaceChanged();
    return ok;
}

std::optional<QString> WorkspaceService::cloneArtifact(const QString& sourceId,
                                                       const QString& targetProjectPath,
                                                       bool copyLinks) {
    if (!m_rootNode || sourceId.isEmpty()) return std::nullopt;
    const auto summary = m_index.findArtifact(sourceId);
    if (!summary) return std::nullopt;

    const QString destProj = targetProjectPath.isNull() ? summary->projectPath : targetProjectPath;
    const ProjectNode* destNode = findProjectNode(destProj);
    if (!destNode) return std::nullopt;

    const QString prefix = destNode->effectiveConfig.prefix.isEmpty()
        ? QStringLiteral("PLM")
        : destNode->effectiveConfig.prefix;

    switch (summary->type) {
    case ArtifactType::WorkItem: {
        auto origOpt = m_repo.loadWorkItem(summary->projectPath, sourceId);
        if (!origOpt) return std::nullopt;
        WorkItem copy = *origOpt;
        const auto prof = workItemProfile(copy.workItemType);
        copy.id = nextArtifactId(destProj, prefix, prof.idCode, QStringLiteral("tasks"));
        copy.summary = origOpt->summary + QStringLiteral(" (Copy)");
        copy.version = QStringLiteral("1.0");
        copy.status = destNode->effectiveConfig.workItemStatuses.isEmpty()
            ? QStringLiteral("New")
            : destNode->effectiveConfig.workItemStatuses.first();
        copy.resolution = QStringLiteral("Unresolved");
        copy.percentComplete = 0;
        copy.spentHours = 0.0;
        copy.createdAt.clear();
        copy.updatedAt.clear();
        copy.comments.clear();
        copy.attachments.clear();
        if (!copyLinks) {
            copy.links.clear();
        }
        copy.projectPath = destProj;
        if (!saveWorkItem(destProj, copy)) return std::nullopt;
        return copy.id;
    }
    case ArtifactType::Requirement: {
        auto origOpt = m_repo.loadRequirement(summary->projectPath, sourceId);
        if (!origOpt) return std::nullopt;
        Requirement copy = *origOpt;
        const QString typeCode = (copy.itemKind == QLatin1String("Heading"))
            ? QStringLiteral("SEC")
            : QStringLiteral("REQ");
        copy.id = nextArtifactId(destProj, prefix, typeCode, QStringLiteral("requirements/items"));
        copy.title = origOpt->title + QStringLiteral(" (Copy)");
        copy.version = QStringLiteral("1.0");
        copy.status = QStringLiteral("Draft");
        copy.baseline.clear();
        copy.approver.clear();
        copy.approvedAt.clear();
        copy.createdAt.clear();
        copy.updatedAt.clear();
        copy.comments.clear();
        copy.attachments.clear();
        if (!copyLinks) {
            copy.links.clear();
        }
        copy.projectPath = destProj;
        if (!saveRequirement(destProj, copy)) return std::nullopt;
        return copy.id;
    }
    case ArtifactType::TestCase: {
        auto origOpt = m_repo.loadTestCase(summary->projectPath, sourceId);
        if (!origOpt) return std::nullopt;
        TestCase copy = *origOpt;
        copy.id = nextArtifactId(destProj, prefix, QStringLiteral("TC"), QStringLiteral("tests/cases"));
        copy.title = origOpt->title + QStringLiteral(" (Copy)");
        copy.version = QStringLiteral("1.0");
        copy.status = QStringLiteral("Draft");
        copy.createdAt.clear();
        copy.updatedAt.clear();
        copy.attachments.clear();
        if (!copyLinks) {
            copy.links.clear();
        }
        copy.projectPath = destProj;
        if (!saveTestCase(destProj, copy)) return std::nullopt;
        return copy.id;
    }
    case ArtifactType::TestBuild: {
        auto origOpt = m_repo.loadTestBuild(summary->projectPath, sourceId);
        if (!origOpt) return std::nullopt;
        TestBuild copy = *origOpt;
        copy.id = nextArtifactId(destProj, prefix, QStringLiteral("BLD"), QStringLiteral("tests/builds"));
        copy.name = origOpt->name.isEmpty()
            ? QStringLiteral("Build (Copy)")
            : (origOpt->name + QStringLiteral(" (Copy)"));
        copy.status = QStringLiteral("Planned");
        copy.createdAt.clear();
        copy.updatedAt.clear();
        copy.attachments.clear();
        if (!copyLinks) {
            copy.links.clear();
        }
        copy.projectPath = destProj;
        if (!saveTestBuild(destProj, copy)) return std::nullopt;
        return copy.id;
    }
    case ArtifactType::FmeaItem: {
        auto origOpt = m_repo.loadFmeaItem(summary->projectPath, sourceId);
        if (!origOpt) return std::nullopt;
        FmeaItem copy = *origOpt;
        copy.id = nextArtifactId(destProj, prefix, QStringLiteral("FM"), QStringLiteral("fmea/items"));
        if (!copy.failureMode.isEmpty()) {
            copy.failureMode = origOpt->failureMode + QStringLiteral(" (Copy)");
        } else {
            copy.itemComponent = origOpt->itemComponent + QStringLiteral(" (Copy)");
        }
        copy.version = QStringLiteral("1.0");
        copy.riskStatus = QStringLiteral("Open");
        copy.residualRiskNotes.clear();
        copy.postSeverity = 0;
        copy.postOccurrence = 0;
        copy.postDetection = 0;
        copy.createdAt.clear();
        copy.updatedAt.clear();
        copy.comments.clear();
        copy.attachments.clear();
        if (!copyLinks) {
            copy.links.clear();
        }
        copy.projectPath = destProj;
        if (!saveFmeaItem(destProj, copy)) return std::nullopt;
        return copy.id;
    }
    case ArtifactType::FmeaMitigation: {
        const auto origOpt = m_repo.loadFmeaMitigation(summary->projectPath, sourceId);
        if (!origOpt) return std::nullopt;
        FmeaMitigation copy = *origOpt;
        copy.id = nextArtifactId(destProj, prefix, QStringLiteral("MIT"), QStringLiteral("fmea/mitigations"));
        copy.title = origOpt->title.isEmpty()
            ? QStringLiteral("Mitigation (Copy)")
            : (origOpt->title + QStringLiteral(" (Copy)"));
        copy.version = QStringLiteral("1.0");
        copy.status = QStringLiteral("Open");
        copy.actionsTaken.clear();
        copy.completionDate.clear();
        copy.verificationNotes.clear();
        copy.createdAt.clear();
        copy.updatedAt.clear();
        copy.comments.clear();
        copy.attachments.clear();
        if (!copyLinks) {
            copy.links.clear();
        }
        copy.projectPath = destProj;
        if (!saveFmeaMitigation(destProj, copy)) return std::nullopt;
        return copy.id;
    }
    default:
        return std::nullopt;
    }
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
// Save & Delete wrappers (incremental SQLite index updates)
// ---------------------------------------------------------------------------
#define PLM_SAVE_IMPL(Method, Type, RepoMethod, UpsertMethod) \
bool WorkspaceService::Method(const QString& projectRelPath, Type obj) { \
    const QString now = RepositoryManager::currentIsoTimestamp(); \
    if (obj.createdAt.isEmpty()) obj.createdAt = now; \
    obj.updatedAt = now; \
    m_suppressWatcher = true; \
    const bool ok = m_repo.RepoMethod(projectRelPath, obj); \
    m_suppressWatcher = false; \
    if (ok) { \
        m_index.UpsertMethod(projectRelPath, obj); \
        emit workspaceChanged(); \
    } \
    return ok; \
}

#define PLM_DEL_IMPL(Method, RepoMethod) \
bool WorkspaceService::Method(const QString& projectRelPath, const QString& id) { \
    m_suppressWatcher = true; \
    const bool ok = m_repo.RepoMethod(projectRelPath, id); \
    m_suppressWatcher = false; \
    if (ok) { \
        m_index.removeArtifact(id); \
        emit workspaceChanged(); \
    } \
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
    if (ok) {
        m_index.upsertWorkItem(projectRelPath, item);
        emit workspaceChanged();
    }
    return ok;
}
PLM_DEL_IMPL(deleteWorkItem, deleteWorkItem)

PLM_SAVE_IMPL(saveRequirementSpec, RequirementSpec, saveRequirementSpec, upsertRequirementSpec)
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
    if (ok) {
        m_index.upsertRequirement(projectRelPath, req);
        emit workspaceChanged();
    }
    return ok;
}
PLM_DEL_IMPL(deleteRequirement, deleteRequirement)

PLM_SAVE_IMPL(saveTestSuite, TestSuite, saveTestSuite, upsertTestSuite)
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
    if (ok) {
        m_index.upsertTestCase(projectRelPath, tc);
        emit workspaceChanged();
    }
    return ok;
}
PLM_DEL_IMPL(deleteTestCase, deleteTestCase)
PLM_SAVE_IMPL(saveTestPlan, TestPlan, saveTestPlan, upsertTestPlan)
PLM_DEL_IMPL(deleteTestPlan, deleteTestPlan)

bool WorkspaceService::saveTestBuild(const QString& projectRelPath,
                                     TestBuild build,
                                     QString* errorOut) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    const auto existing = m_repo.loadTestBuild(projectRelPath, build.id);
    if (build.createdAt.isEmpty()) build.createdAt = existing ? existing->createdAt : now;
    if (build.createdAt.isEmpty()) build.createdAt = now;
    build.updatedAt = now;
    build.projectPath = projectRelPath;

    const QString newHash = YamlSerializer::semanticHash(build);
    const QString prevHash = existing ? YamlSerializer::semanticHash(*existing) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffTestBuild(*existing, build) : QList<FieldChange>{};
    const QString prevTs = existing ? (!existing->updatedAt.isEmpty() ? existing->updatedAt : existing->createdAt) : QString();

    m_suppressWatcher = true;
    const bool ok = m_repo.saveTestBuild(projectRelPath, build, errorOut);
    if (ok) {
        recordArtifactHistory(projectRelPath, build.id, now, QString(), QStringLiteral("1.0"), newHash,
                              existing.has_value(), prevTs, QString(),
                              QStringLiteral("1.0"), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) {
        m_index.upsertTestBuild(projectRelPath, build);
        emit workspaceChanged();
    }
    return ok;
}

bool WorkspaceService::deleteTestBuild(const QString& projectRelPath,
                                       const QString& id,
                                       QString* errorOut) {
    m_suppressWatcher = true;
    const bool ok = m_repo.deleteTestBuild(projectRelPath, id, errorOut);
    m_suppressWatcher = false;
    if (ok) {
        m_index.removeArtifact(id);
        emit workspaceChanged();
    }
    return ok;
}

bool WorkspaceService::saveTestExecution(const QString& projectRelPath, TestExecution exec) {
    if (exec.executedAt.isEmpty()) exec.executedAt = RepositoryManager::currentIsoTimestamp();
    m_suppressWatcher = true;
    const bool ok = m_repo.saveTestExecution(projectRelPath, exec);
    m_suppressWatcher = false;
    if (ok) {
        m_index.upsertTestExecution(projectRelPath, exec);
        emit workspaceChanged();
    }
    return ok;
}
PLM_DEL_IMPL(deleteTestExecution, deleteTestExecution)

PLM_SAVE_IMPL(saveFmeaAnalysis, FmeaAnalysis, saveFmeaAnalysis, upsertFmeaAnalysis)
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
        recordArtifactHistory(projectRelPath, item.id, now, QString(), item.version, newHash,
                              existing.has_value(), prevTs, QString(),
                              existing ? existing->version : QString(), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) {
        m_index.upsertFmeaItem(projectRelPath, item);
        emit workspaceChanged();
    }
    return ok;
}
PLM_DEL_IMPL(deleteFmeaItem, deleteFmeaItem)

bool WorkspaceService::saveFmeaMitigation(const QString& projectRelPath,
                                          FmeaMitigation item,
                                          QString* errorOut) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    const auto existing = m_repo.loadFmeaMitigation(projectRelPath, item.id);
    if (item.createdAt.isEmpty()) item.createdAt = existing ? existing->createdAt : now;
    if (item.createdAt.isEmpty()) item.createdAt = now;
    item.updatedAt = now;
    item.projectPath = projectRelPath;

    const QString newHash = YamlSerializer::semanticHash(item);
    const QString prevHash = existing ? YamlSerializer::semanticHash(*existing) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffFmeaMitigation(*existing, item) : QList<FieldChange>{};
    const QString prevTs = existing ? (!existing->updatedAt.isEmpty() ? existing->updatedAt : existing->createdAt) : QString();

    m_suppressWatcher = true;
    const bool ok = m_repo.saveFmeaMitigation(projectRelPath, item, errorOut);
    if (ok) {
        recordArtifactHistory(projectRelPath, item.id, now, item.owner, item.version, newHash,
                              existing.has_value(), prevTs, existing ? existing->owner : QString(),
                              existing ? existing->version : QString(), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) {
        m_index.upsertFmeaMitigation(projectRelPath, item);
        emit workspaceChanged();
    }
    return ok;
}

bool WorkspaceService::deleteFmeaMitigation(const QString& projectRelPath,
                                            const QString& id,
                                            QString* errorOut) {
    m_suppressWatcher = true;
    const bool ok = m_repo.deleteFmeaMitigation(projectRelPath, id, errorOut);
    m_suppressWatcher = false;
    if (ok) {
        m_index.removeArtifact(id);
        emit workspaceChanged();
    }
    return ok;
}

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
    normalized.updatedAt = now;

    const QString newHash = YamlSerializer::semanticHashString(normalized.content);
    const QString prevHash = existing ? YamlSerializer::semanticHashString(existing->content) : QString();
    const QList<FieldChange> changes = existing ? YamlSerializer::diffWikiPage(*existing, normalized) : QList<FieldChange>{};

    m_suppressWatcher = true;
    const bool ok = m_repo.saveWikiPage(projectRelPath, normalized);
    if (ok) {
        recordArtifactHistory(projectRelPath, normalized.id, now, {}, QStringLiteral("1.0"), newHash,
                              existing.has_value(), existing ? existing->updatedAt : QString(), {},
                              QStringLiteral("1.0"), prevHash, changes);
    }
    m_suppressWatcher = false;
    if (ok) {
        m_index.upsertWikiPage(projectRelPath, normalized);
        emit workspaceChanged();
    }
    return ok;
}

bool WorkspaceService::deleteWikiPage(const QString& projectRelPath, const QString& relMdPath) {
    const QString relPath = QDir::cleanPath(relMdPath);
    m_suppressWatcher = true;
    const bool ok = m_repo.deleteWikiPage(projectRelPath, relPath);
    m_suppressWatcher = false;
    if (ok) {
        const QString localId = QStringLiteral("WIKI:%1").arg(relPath);
        const QString wikiId = projectRelPath.isEmpty() ? localId : QStringLiteral("%1/%2").arg(projectRelPath, localId);
        m_index.removeArtifact(wikiId);
        emit workspaceChanged();
    }
    return ok;
}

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

PLM_SAVE_IMPL(saveMilestone, Milestone, saveMilestone, upsertMilestone)
PLM_DEL_IMPL(deleteMilestone, deleteMilestone)

bool WorkspaceService::saveSprint(const QString& projectRelPath, Sprint sp) {
    const QString now = RepositoryManager::currentIsoTimestamp();
    std::optional<Sprint> existing;
    for (const auto& s : m_repo.loadSprints(projectRelPath)) {
        if (s.id == sp.id) {
            existing = s;
            break;
        }
    }
    if (sp.createdAt.isEmpty()) sp.createdAt = existing ? existing->createdAt : now;
    if (sp.createdAt.isEmpty()) sp.createdAt = now;
    sp.updatedAt = now;
    sp.projectPath = projectRelPath;

    m_suppressWatcher = true;
    const bool ok = m_repo.saveSprint(projectRelPath, sp);
    m_suppressWatcher = false;
    if (ok) {
        m_index.upsertSprint(projectRelPath, sp);
        if (existing && !existing->name.isEmpty() && existing->name != sp.name) {
            const auto allItems = collectWorkItems(QString(), true);
            for (WorkItem w : allItems) {
                if (w.sprint == existing->name) {
                    const WorkItem before = w;
                    w.sprint = sp.name;
                    if (w.createdAt.isEmpty()) w.createdAt = now;
                    w.updatedAt = now;
                    const QString prevHash = YamlSerializer::semanticHash(before);
                    const QString newHash = YamlSerializer::semanticHash(w);
                    const QList<FieldChange> changes = YamlSerializer::diffWorkItem(before, w);
                    const QString author = !w.owner.isEmpty() ? w.owner : w.creator;
                    const QString prevTs = !before.updatedAt.isEmpty() ? before.updatedAt : before.createdAt;
                    m_suppressWatcher = true;
                    const bool wOk = m_repo.saveWorkItem(w.projectPath, w);
                    if (wOk) {
                        recordArtifactHistory(w.projectPath, w.id, now, author, w.version, newHash,
                                              true, prevTs, author, before.version, prevHash, changes);
                    }
                    m_suppressWatcher = false;
                    if (wOk) {
                        m_index.upsertWorkItem(w.projectPath, w);
                    }
                }
            }
        }
        emit workspaceChanged();
    }
    return ok;
}

bool WorkspaceService::deleteSprint(const QString& projectRelPath, const QString& id) {
    m_suppressWatcher = true;
    const bool ok = m_repo.deleteSprint(projectRelPath, id);
    m_suppressWatcher = false;
    if (ok) {
        m_index.removeArtifact(id);
        emit workspaceChanged();
    }
    return ok;
}

bool WorkspaceService::saveBaseline(const QString& projectRelPath, const Baseline& bl) {
    Baseline copy = bl;
    if (copy.createdAt.isEmpty()) copy.createdAt = RepositoryManager::currentIsoTimestamp();
    m_suppressWatcher = true;
    const bool ok = m_repo.saveBaseline(projectRelPath, copy);
    m_suppressWatcher = false;
    if (ok) {
        m_index.upsertBaseline(projectRelPath, copy);
        emit workspaceChanged();
    }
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
    case ArtifactType::TestBuild: {
        auto obj = m_repo.loadTestBuild(proj, artifactId);
        if (!obj) return false;
        if (!mutator(obj->links, obj->attachments)) return false;
        return saveTestBuild(proj, *obj);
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
    case ArtifactType::FmeaMitigation: {
        auto obj = m_repo.loadFmeaMitigation(proj, artifactId);
        if (!obj) return false;
        if (!mutator(obj->links, obj->attachments)) return false;
        return saveFmeaMitigation(proj, *obj);
    }
    case ArtifactType::Sprint: {
        const auto sprints = m_repo.loadSprints(proj);
        for (auto sp : sprints) {
            if (sp.id == artifactId) {
                QList<AttachmentRef> dummyAtts;
                if (!mutator(sp.links, dummyAtts)) return false;
                if (!dummyAtts.isEmpty()) return false;
                return saveSprint(proj, sp);
            }
        }
        return false;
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
        for (const auto& tb : m_repo.loadTestBuilds(p))  addTags(tb.tags);
        for (const auto& fi : m_repo.loadFmeaItems(p))        addTags(fi.tags);
        for (const auto& fm : m_repo.loadFmeaMitigations(p))  addTags(fm.tags);
        for (const auto& ms : m_repo.loadMilestones(p))       addTags(ms.tags);
        for (const auto& sp : m_repo.loadSprints(p))          addTags(sp.tags);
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
    case ArtifactType::FmeaMitigation:
        if (auto o = m_repo.loadFmeaMitigation(proj, artifactId)) return o->attachments;
        break;
    case ArtifactType::TestPlan:
        for (const auto& p : m_repo.loadTestPlans(proj)) if (p.id == artifactId) return p.attachments;
        break;
    case ArtifactType::TestBuild:
        if (auto o = m_repo.loadTestBuild(proj, artifactId)) return o->attachments;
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
    if (!summary || summary->type == ArtifactType::Sprint) return false;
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
