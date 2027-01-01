#pragma once

#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WikiPage.h"
#include "core/model/WorkItem.h"
#include "core/service/GitService.h"
#include "core/service/WorkspaceService.h"

#include <QDir>
#include <QFileInfo>
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

namespace plm {

struct DashboardDataSnapshot {
    WorkspaceService* ws = nullptr;
    QString projectPath;
    QString assetFallbackProjectPath; // Parent path when inherited
    bool includeSubprojects = true;

    const ProjectNode* projectNode = nullptr;
    QStringList scopePaths;

    QList<WorkItem> workItems;
    QList<RequirementSpec> reqSpecs;
    QList<Requirement> requirements;
    QList<TestSuite> testSuites;
    QList<TestCase> testCases;
    QList<TestPlan> testPlans;
    QList<TestExecution> testExecutions;
    QList<FmeaAnalysis> fmeaAnalyses;
    QList<FmeaItem> fmeaItems;
    QList<FmeaMitigation> fmeaMitigations;
    QList<Sprint> sprints;
    QList<Milestone> milestones;
    std::optional<LifecycleConfig> lifecycleCfg;
    QList<LifecyclePhase> phases;
    QList<Baseline> baselines;
    QList<WikiPage> wikiPages;

    QList<IndexedLinkRecord> allLinks;
    QList<IndexedLinkRecord> suspectLinks;
    QList<IndexedArtifactSummary> recentActivity;
    GitStatusSummary gitStatus;

    QString activeSprintName;
    QString activePhaseId;

    // Resolves a relative image path ("home_assets/foo.png") against current project,
    // explicit fallback parent, or any ancestor project up to root.
    QString resolveAssetAbsPath(const QString& relPath) const {
        if (!ws || relPath.trimmed().isEmpty()) return {};
        const QString clean = QDir::cleanPath(relPath.trimmed());
        if (clean.startsWith(QStringLiteral("..")) || QDir::isAbsolutePath(clean)) return {};
        const QString localAbs = QDir(ws->repo().projectAbsDir(projectPath)).filePath(clean);
        if (QFileInfo::exists(localAbs)) return localAbs;
        if (projectPath != assetFallbackProjectPath) {
            const QString parentAbs = QDir(ws->repo().projectAbsDir(assetFallbackProjectPath)).filePath(clean);
            if (QFileInfo::exists(parentAbs)) return parentAbs;
        }
        QString cursor = projectPath;
        int safety = 0;
        while (!cursor.trimmed().isEmpty() && safety++ < 16) {
            const int slash = cursor.lastIndexOf(QLatin1Char('/'));
            cursor = (slash >= 0) ? cursor.left(slash) : QString();
            const QString ancAbs = QDir(ws->repo().projectAbsDir(cursor)).filePath(clean);
            if (QFileInfo::exists(ancAbs)) return ancAbs;
        }
        return localAbs;
    }

    static DashboardDataSnapshot build(WorkspaceService* ws,
                                       const QString& projectPath,
                                       bool includeSubprojects,
                                       const QString& assetFallbackPath = {},
                                       const GitStatusSummary& git = {}) {
        DashboardDataSnapshot s;
        s.ws = ws;
        s.projectPath = projectPath;
        s.assetFallbackProjectPath = assetFallbackPath;
        s.includeSubprojects = includeSubprojects;
        s.gitStatus = git;
        if (!ws || !ws->isOpen()) return s;

        s.projectNode = ws->findProjectNode(projectPath);
        s.scopePaths = ws->collectProjectAndSubprojectPaths(projectPath, includeSubprojects);
        s.workItems = ws->collectWorkItems(projectPath, includeSubprojects);
        s.reqSpecs = ws->collectRequirementSpecs(projectPath, includeSubprojects);
        s.requirements = ws->collectRequirements(projectPath, includeSubprojects);
        s.testSuites = ws->collectTestSuites(projectPath, includeSubprojects);
        s.testCases = ws->collectTestCases(projectPath, includeSubprojects);
        s.testPlans = ws->collectTestPlans(projectPath, includeSubprojects);
        s.testExecutions = ws->collectTestExecutions(projectPath, includeSubprojects);
        s.fmeaAnalyses = ws->collectFmeaAnalyses(projectPath, includeSubprojects);
        s.fmeaItems = ws->collectFmeaItems(projectPath, includeSubprojects);
        s.fmeaMitigations = ws->collectFmeaMitigations(projectPath, includeSubprojects);
        s.sprints = ws->collectSprints(projectPath, includeSubprojects);
        s.milestones = ws->collectMilestones(projectPath, includeSubprojects);

        s.lifecycleCfg = ws->repo().loadLifecycleConfig(projectPath);
        s.phases = ws->repo().loadLifecyclePhases(projectPath);
        s.baselines = ws->repo().loadBaselines(projectPath);
        s.wikiPages = ws->repo().loadWikiPages(projectPath);

        s.allLinks = ws->allLinks(projectPath);
        for (const auto& l : s.allLinks) {
            if (l.suspect) s.suspectLinks.append(l);
        }
        s.recentActivity = ws->index().recentActivity(60, projectPath);

        for (const auto& sp : s.sprints) {
            if (sp.status == QLatin1String("Active")) {
                s.activeSprintName = sp.name;
                break;
            }
        }
        if (s.activeSprintName.isEmpty() && !s.sprints.isEmpty()) {
            s.activeSprintName = s.sprints.last().name;
        }
        if (s.lifecycleCfg && !s.lifecycleCfg->currentPhaseId.isEmpty()) {
            s.activePhaseId = s.lifecycleCfg->currentPhaseId;
        } else if (!s.phases.isEmpty()) {
            s.activePhaseId = s.phases.first().id;
        }
        return s;
    }
};

} // namespace plm
