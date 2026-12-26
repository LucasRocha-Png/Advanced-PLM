#include "core/storage/RepositoryManager.h"
#include "core/service/InheritanceService.h"
#include "core/service/LifecycleService.h"
#include "core/storage/YamlSerializer.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

namespace plm {

RepositoryManager::RepositoryManager(QString workspaceRoot)
    : m_root(std::move(workspaceRoot)) {}

void RepositoryManager::setWorkspaceRoot(const QString& root) {
    m_root = QDir::cleanPath(root);
}

bool RepositoryManager::isValidWorkspace() const {
    if (m_root.isEmpty()) return false;
    return QFileInfo::exists(QDir(m_root).filePath(QStringLiteral("project.yaml")));
}

QString RepositoryManager::currentIsoTimestamp() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

bool RepositoryManager::writeTextFileAtomic(const QString& absPath, const QString& content) {
    QFileInfo fi(absPath);
    QDir().mkpath(fi.absolutePath());
    QSaveFile file(absPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

std::optional<QString> RepositoryManager::readTextFile(const QString& absPath) {
    QFile file(absPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt;
    }
    return QString::fromUtf8(file.readAll());
}

QString RepositoryManager::fileSha256(const QString& absPath) {
    QFile file(absPath);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) return {};
    return QString::fromLatin1(hash.result().toHex());
}

QString RepositoryManager::projectAbsDir(const QString& projectRelPath) const {
    if (projectRelPath.isEmpty()) return m_root;
    return QDir(m_root).filePath(projectRelPath);
}

void RepositoryManager::ensureProjectDirs(const QString& absDir) const {
    QDir d(absDir);
    const QStringList subdirs = {
        QStringLiteral("lifecycle"),
        QStringLiteral("milestones"),
        QStringLiteral("sprints"),
        QStringLiteral("baselines"),
        QStringLiteral("tasks"),
        QStringLiteral("requirements/specs"),
        QStringLiteral("requirements/items"),
        QStringLiteral("tests/suites"),
        QStringLiteral("tests/cases"),
        QStringLiteral("tests/plans"),
        QStringLiteral("tests/executions"),
        QStringLiteral("fmea/analyses"),
        QStringLiteral("fmea/items"),
        QStringLiteral("wiki"),
        QStringLiteral("history"),
        QStringLiteral("attachments"),
        QStringLiteral("subprojects")
    };
    for (const QString& sub : subdirs) {
        d.mkpath(sub);
    }
}

void RepositoryManager::ensureGitIgnore() const {
    const QString giPath = QDir(m_root).filePath(QStringLiteral(".gitignore"));
    QString existing;
    if (auto content = readTextFile(giPath)) {
        existing = *content;
    }
    if (!existing.contains(QStringLiteral(".plm-cache/"))) {
        if (!existing.isEmpty() && !existing.endsWith(QLatin1Char('\n'))) {
            existing += QLatin1Char('\n');
        }
        existing += QStringLiteral("# Advanced-PLM ephemeral local SQLite index\n.plm-cache/\n");
        writeTextFileAtomic(giPath, existing);
    }
}

bool RepositoryManager::initWorkspace(const QString& dirPath,
                                      const ProjectConfig& rootConfig,
                                      bool enableLifecycle,
                                      const QString& lifecycleTemplate,
                                      QString* errorOut) {
    m_root = QDir::cleanPath(dirPath);
    QDir().mkpath(m_root);
    ensureProjectDirs(m_root);
    ensureGitIgnore();

    ProjectConfig cfg = rootConfig;
    cfg.inherits = false;
    if (!saveProjectConfig(QString(), cfg, errorOut)) {
        return false;
    }

    // Initialize lifecycle (NASA SE / FSAE / EVT-DVT-PVT)
    const auto phases = LifecycleService::createTemplatePhases(lifecycleTemplate);
    LifecycleConfig lc;
    lc.enabled = enableLifecycle;
    lc.templateName = lifecycleTemplate;
    lc.currentPhaseId = phases.isEmpty() ? QString() : phases.first().id;
    saveLifecycleConfig(QString(), lc);
    for (const auto& p : phases) {
        saveLifecyclePhase(QString(), p);
    }

    // Initial welcome Wiki page
    WikiPage welcome;
    welcome.relativePath = QStringLiteral("index.md");
    welcome.title = cfg.name;
    welcome.content = QCoreApplication::translate(
                          "plm::Core",
                          "# %1\n\n%2\n\n## Project Structure\n\n"
                          "- Use `[[ARTIFACT-ID]]` to create clickable links to Requirements, Tasks, Tests, and FMEAs.\n"
                          "- All `.yaml` and `.md` files are directly version-controlled via Git.\n")
                          .arg(cfg.name, cfg.description);
    saveWikiPage(QString(), welcome);
    return true;
}

bool RepositoryManager::createSubproject(const QString& parentRelPath,
                                         const QString& slug,
                                         const ProjectConfig& subConfig,
                                         QString* errorOut) {
    const QString cleanSlug = slug.toLower().simplified()
                                  .replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]")), QStringLiteral("-"));
    if (cleanSlug.isEmpty()) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Invalid subproject slug.");
        return false;
    }
    const QString relPath = parentRelPath.isEmpty()
        ? QStringLiteral("subprojects/%1").arg(cleanSlug)
        : QStringLiteral("%1/subprojects/%2").arg(parentRelPath, cleanSlug);

    const QString absDir = projectAbsDir(relPath);
    if (QFileInfo::exists(QDir(absDir).filePath(QStringLiteral("project.yaml")))) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Subproject already exists at: %1").arg(relPath);
        return false;
    }

    ensureProjectDirs(absDir);
    ProjectConfig cfg = subConfig;
    if (cfg.id.isEmpty()) cfg.id = cleanSlug;
    if (!saveProjectConfig(relPath, cfg, errorOut)) {
        return false;
    }

    // Inherit lifecycle disabled by default unless user enables per subproject, or copy parent template
    LifecycleConfig lc;
    lc.enabled = false;
    lc.templateName = cfg.templateName.isEmpty() ? QStringLiteral("nasa_se") : cfg.templateName;
    const auto phases = LifecycleService::createTemplatePhases(lc.templateName);
    if (!phases.isEmpty()) lc.currentPhaseId = phases.first().id;
    saveLifecycleConfig(relPath, lc);
    for (const auto& p : phases) {
        saveLifecyclePhase(relPath, p);
    }

    WikiPage idx;
    idx.relativePath = QStringLiteral("index.md");
    idx.title = cfg.name;
    idx.content = QCoreApplication::translate("plm::Core", "# %1\n\nEngineering subproject (`%2`).\n").arg(cfg.name, cfg.prefix);
    saveWikiPage(relPath, idx);
    return true;
}

std::optional<ProjectNode> RepositoryManager::loadProjectNodeRecursive(const QString& relPath) const {
    const QString absDir = projectAbsDir(relPath);
    const QString yamlPath = QDir(absDir).filePath(QStringLiteral("project.yaml"));
    const auto content = readTextFile(yamlPath);
    if (!content) return std::nullopt;

    auto cfg = YamlSerializer::projectConfigFromYaml(*content);
    if (!cfg) return std::nullopt;
    cfg->relativePath = relPath;
    cfg->absoluteDir = absDir;

    ProjectNode node;
    node.rawConfig = *cfg;

    QDir subRoot(QDir(absDir).filePath(QStringLiteral("subprojects")));
    if (subRoot.exists()) {
        const QStringList entries = subRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString& entry : entries) {
            const QString childRel = relPath.isEmpty()
                ? QStringLiteral("subprojects/%1").arg(entry)
                : QStringLiteral("%1/subprojects/%2").arg(relPath, entry);
            if (auto childNode = loadProjectNodeRecursive(childRel)) {
                node.subprojects.append(*childNode);
            }
        }
    }
    return node;
}

std::optional<ProjectNode> RepositoryManager::loadProjectTree(QString* errorOut) const {
    auto root = loadProjectNodeRecursive(QString());
    if (!root) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "project.yaml not found or invalid at: %1").arg(m_root);
        return std::nullopt;
    }
    InheritanceService::resolveTree(*root);
    return root;
}

bool RepositoryManager::saveProjectConfig(const QString& projectRelPath,
                                          const ProjectConfig& cfg,
                                          QString* errorOut) const {
    const QString absPath = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("project.yaml"));
    if (!writeTextFileAtomic(absPath, YamlSerializer::toYaml(cfg))) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Failed to write: %1").arg(absPath);
        return false;
    }
    return true;
}

QStringList RepositoryManager::listYamlFiles(const QString& dirPath) const {
    QDir d(dirPath);
    if (!d.exists()) return {};
    return d.entryList({QStringLiteral("*.yaml"), QStringLiteral("*.yml")}, QDir::Files, QDir::Name);
}

QString RepositoryManager::nextArtifactId(const QString& projectRelPath,
                                          const QString& prefix,
                                          const QString& typeCode,
                                          const QString& subDir) const {
    const QString dirPath = QDir(projectAbsDir(projectRelPath)).filePath(subDir);
    const QString base = QStringLiteral("%1-%2-").arg(prefix.toUpper(), typeCode.toUpper());
    int maxNum = 0;
    for (const QString& fname : listYamlFiles(dirPath)) {
        const QString stem = QFileInfo(fname).completeBaseName();
        if (stem.startsWith(base, Qt::CaseInsensitive)) {
            bool ok = false;
            const int n = stem.mid(base.size()).toInt(&ok);
            if (ok && n > maxNum) maxNum = n;
        }
    }
    return QStringLiteral("%1%2").arg(base).arg(maxNum + 1, 3, 10, QLatin1Char('0'));
}

// ---------------------------------------------------------------------------
// Lifecycle, Milestones, Baselines
// ---------------------------------------------------------------------------
std::optional<LifecycleConfig> RepositoryManager::loadLifecycleConfig(const QString& projectRelPath) const {
    const QString p = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("lifecycle/config.yaml"));
    const auto text = readTextFile(p);
    if (!text) return std::nullopt;
    return YamlSerializer::lifecycleConfigFromYaml(*text);
}

bool RepositoryManager::saveLifecycleConfig(const QString& projectRelPath, const LifecycleConfig& cfg) const {
    const QString p = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("lifecycle/config.yaml"));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(cfg));
}

QList<LifecyclePhase> RepositoryManager::loadLifecyclePhases(const QString& projectRelPath) const {
    QList<LifecyclePhase> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("lifecycle"));
    for (const QString& f : listYamlFiles(dir)) {
        if (f == QLatin1String("config.yaml")) continue;
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto ph = YamlSerializer::lifecyclePhaseFromYaml(*txt)) {
                out.append(*ph);
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const LifecyclePhase& a, const LifecyclePhase& b) {
        return a.order < b.order;
    });
    return out;
}

bool RepositoryManager::saveLifecyclePhase(const QString& projectRelPath, const LifecyclePhase& phase) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("lifecycle/%1.yaml").arg(phase.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(phase));
}

QList<Milestone> RepositoryManager::loadMilestones(const QString& projectRelPath) const {
    QList<Milestone> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("milestones"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto ms = YamlSerializer::milestoneFromYaml(*txt)) {
                ms->projectPath = projectRelPath;
                out.append(*ms);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveMilestone(const QString& projectRelPath, const Milestone& ms) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("milestones/%1.yaml").arg(ms.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(ms));
}

bool RepositoryManager::deleteMilestone(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("milestones/%1.yaml").arg(id)));
}

QList<Sprint> RepositoryManager::loadSprints(const QString& projectRelPath) const {
    QList<Sprint> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("sprints"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto sp = YamlSerializer::sprintFromYaml(*txt)) {
                sp->projectPath = projectRelPath;
                out.append(*sp);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveSprint(const QString& projectRelPath, const Sprint& sp) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("sprints/%1.yaml").arg(sp.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(sp));
}

bool RepositoryManager::deleteSprint(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("sprints/%1.yaml").arg(id)));
}

QList<Baseline> RepositoryManager::loadBaselines(const QString& projectRelPath) const {
    QList<Baseline> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("baselines"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto bl = YamlSerializer::baselineFromYaml(*txt)) {
                bl->projectPath = projectRelPath;
                out.append(*bl);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveBaseline(const QString& projectRelPath, const Baseline& bl) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("baselines/%1.yaml").arg(bl.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(bl));
}

bool RepositoryManager::deleteBaseline(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("baselines/%1.yaml").arg(id)));
}

// ---------------------------------------------------------------------------
// WorkItems
// ---------------------------------------------------------------------------
QList<WorkItem> RepositoryManager::loadWorkItems(const QString& projectRelPath) const {
    QList<WorkItem> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tasks"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto item = YamlSerializer::workItemFromYaml(*txt)) {
                item->projectPath = projectRelPath;
                out.append(*item);
            }
        }
    }
    return out;
}

std::optional<WorkItem> RepositoryManager::loadWorkItem(const QString& projectRelPath, const QString& id) const {
    const QString p = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tasks/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    auto res = YamlSerializer::workItemFromYaml(*txt);
    if (res) res->projectPath = projectRelPath;
    return res;
}

bool RepositoryManager::saveWorkItem(const QString& projectRelPath, const WorkItem& item) const {
    const QString p = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tasks/%1.yaml").arg(item.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(item));
}

bool RepositoryManager::deleteWorkItem(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tasks/%1.yaml").arg(id)));
}

// ---------------------------------------------------------------------------
// Requirements
// ---------------------------------------------------------------------------
QList<RequirementSpec> RepositoryManager::loadRequirementSpecs(const QString& projectRelPath) const {
    QList<RequirementSpec> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("requirements/specs"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto s = YamlSerializer::requirementSpecFromYaml(*txt)) {
                s->projectPath = projectRelPath;
                out.append(*s);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveRequirementSpec(const QString& projectRelPath, const RequirementSpec& spec) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("requirements/specs/%1.yaml").arg(spec.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(spec));
}

bool RepositoryManager::deleteRequirementSpec(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("requirements/specs/%1.yaml").arg(id)));
}

QList<Requirement> RepositoryManager::loadRequirements(const QString& projectRelPath) const {
    QList<Requirement> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("requirements/items"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto r = YamlSerializer::requirementFromYaml(*txt)) {
                r->projectPath = projectRelPath;
                out.append(*r);
            }
        }
    }
    return out;
}

std::optional<Requirement> RepositoryManager::loadRequirement(const QString& projectRelPath, const QString& id) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("requirements/items/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    auto res = YamlSerializer::requirementFromYaml(*txt);
    if (res) res->projectPath = projectRelPath;
    return res;
}

bool RepositoryManager::saveRequirement(const QString& projectRelPath, const Requirement& req) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("requirements/items/%1.yaml").arg(req.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(req));
}

bool RepositoryManager::deleteRequirement(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("requirements/items/%1.yaml").arg(id)));
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------
QList<TestSuite> RepositoryManager::loadTestSuites(const QString& projectRelPath) const {
    QList<TestSuite> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/suites"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto s = YamlSerializer::testSuiteFromYaml(*txt)) {
                s->projectPath = projectRelPath;
                out.append(*s);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveTestSuite(const QString& projectRelPath, const TestSuite& suite) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/suites/%1.yaml").arg(suite.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(suite));
}

bool RepositoryManager::deleteTestSuite(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("tests/suites/%1.yaml").arg(id)));
}

QList<TestCase> RepositoryManager::loadTestCases(const QString& projectRelPath) const {
    QList<TestCase> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/cases"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto tc = YamlSerializer::testCaseFromYaml(*txt)) {
                tc->projectPath = projectRelPath;
                out.append(*tc);
            }
        }
    }
    return out;
}

std::optional<TestCase> RepositoryManager::loadTestCase(const QString& projectRelPath, const QString& id) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/cases/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    auto res = YamlSerializer::testCaseFromYaml(*txt);
    if (res) res->projectPath = projectRelPath;
    return res;
}

bool RepositoryManager::saveTestCase(const QString& projectRelPath, const TestCase& tc) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/cases/%1.yaml").arg(tc.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(tc));
}

bool RepositoryManager::deleteTestCase(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("tests/cases/%1.yaml").arg(id)));
}

QList<TestPlan> RepositoryManager::loadTestPlans(const QString& projectRelPath) const {
    QList<TestPlan> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/plans"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto pl = YamlSerializer::testPlanFromYaml(*txt)) {
                pl->projectPath = projectRelPath;
                out.append(*pl);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveTestPlan(const QString& projectRelPath, const TestPlan& plan) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/plans/%1.yaml").arg(plan.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(plan));
}

bool RepositoryManager::deleteTestPlan(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("tests/plans/%1.yaml").arg(id)));
}

QList<TestExecution> RepositoryManager::loadTestExecutions(const QString& projectRelPath) const {
    QList<TestExecution> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/executions"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto ex = YamlSerializer::testExecutionFromYaml(*txt)) {
                ex->projectPath = projectRelPath;
                out.append(*ex);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveTestExecution(const QString& projectRelPath, const TestExecution& exec) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/executions/%1.yaml").arg(exec.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(exec));
}

bool RepositoryManager::deleteTestExecution(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("tests/executions/%1.yaml").arg(id)));
}

// ---------------------------------------------------------------------------
// FMEA
// ---------------------------------------------------------------------------
QList<FmeaAnalysis> RepositoryManager::loadFmeaAnalyses(const QString& projectRelPath) const {
    QList<FmeaAnalysis> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("fmea/analyses"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto a = YamlSerializer::fmeaAnalysisFromYaml(*txt)) {
                a->projectPath = projectRelPath;
                out.append(*a);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveFmeaAnalysis(const QString& projectRelPath, const FmeaAnalysis& analysis) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/analyses/%1.yaml").arg(analysis.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(analysis));
}

bool RepositoryManager::deleteFmeaAnalysis(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("fmea/analyses/%1.yaml").arg(id)));
}

QList<FmeaItem> RepositoryManager::loadFmeaItems(const QString& projectRelPath) const {
    QList<FmeaItem> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("fmea/items"));
    for (const QString& f : listYamlFiles(dir)) {
        if (auto txt = readTextFile(QDir(dir).filePath(f))) {
            if (auto it = YamlSerializer::fmeaItemFromYaml(*txt)) {
                it->projectPath = projectRelPath;
                out.append(*it);
            }
        }
    }
    return out;
}

std::optional<FmeaItem> RepositoryManager::loadFmeaItem(const QString& projectRelPath, const QString& id) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/items/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    auto res = YamlSerializer::fmeaItemFromYaml(*txt);
    if (res) res->projectPath = projectRelPath;
    return res;
}

bool RepositoryManager::saveFmeaItem(const QString& projectRelPath, const FmeaItem& item) const {
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/items/%1.yaml").arg(item.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(item));
}

bool RepositoryManager::deleteFmeaItem(const QString& projectRelPath, const QString& id) const {
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("fmea/items/%1.yaml").arg(id)));
}

// ---------------------------------------------------------------------------
// Wiki
// ---------------------------------------------------------------------------
QList<WikiPage> RepositoryManager::loadWikiPages(const QString& projectRelPath) const {
    QList<WikiPage> out;
    const QString wikiDir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("wiki"));
    QDir root(wikiDir);
    if (!root.exists()) return out;

    QDirIterator it(wikiDir, {QStringLiteral("*.md")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString absPath = it.next();
        const QString relMd = root.relativeFilePath(absPath);
        if (auto page = loadWikiPage(projectRelPath, relMd)) {
            out.append(*page);
        }
    }
    std::sort(out.begin(), out.end(), [](const WikiPage& a, const WikiPage& b) {
        return a.relativePath < b.relativePath;
    });
    return out;
}

std::optional<WikiPage> RepositoryManager::loadWikiPage(const QString& projectRelPath,
                                                        const QString& relMdPath) const {
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("wiki/%1").arg(relMdPath));
    const auto content = readTextFile(absPath);
    if (!content) return std::nullopt;
    QFileInfo fi(absPath);
    WikiPage p;
    p.relativePath = QDir::cleanPath(relMdPath);
    p.id = QStringLiteral("WIKI:%1").arg(p.relativePath);
    p.content = *content;
    p.title = WikiPage::extractTitle(*content, fi.completeBaseName());
    p.updatedAt = fi.lastModified().toUTC().toString(Qt::ISODate);
    return p;
}

bool RepositoryManager::saveWikiPage(const QString& projectRelPath, const WikiPage& page) const {
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("wiki/%1").arg(page.relativePath));
    return writeTextFileAtomic(absPath, page.content);
}

bool RepositoryManager::deleteWikiPage(const QString& projectRelPath, const QString& relMdPath) const {
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("wiki/%1").arg(relMdPath));
    return QFile::remove(absPath);
}

// ---------------------------------------------------------------------------
// Artifact Revision History
// ---------------------------------------------------------------------------
namespace {

QString sanitizeHistoryArtifactId(const QString& artifactId) {
    QString safe = artifactId;
    safe.replace(QLatin1Char(':'), QLatin1Char('_'));
    safe.replace(QLatin1Char('/'), QLatin1Char('_'));
    safe.replace(QLatin1Char('\\'), QLatin1Char('_'));
    return safe;
}

} // namespace

QList<ArtifactHistoryEntry> RepositoryManager::loadArtifactHistory(const QString& projectRelPath,
                                                                   const QString& artifactId) const {
    if (artifactId.isEmpty()) return {};
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("history/%1.yaml")
                                              .arg(sanitizeHistoryArtifactId(artifactId)));
    const auto txt = readTextFile(absPath);
    if (!txt) return {};
    return YamlSerializer::deserializeHistory(*txt);
}

bool RepositoryManager::saveArtifactHistory(const QString& projectRelPath,
                                            const QString& artifactId,
                                            const QList<ArtifactHistoryEntry>& entries) const {
    if (artifactId.isEmpty()) return false;
    const QString historyDir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("history"));
    QDir().mkpath(historyDir);
    const QString absPath = QDir(historyDir).filePath(
        QStringLiteral("%1.yaml").arg(sanitizeHistoryArtifactId(artifactId)));
    return writeTextFileAtomic(absPath, YamlSerializer::serializeHistory(entries));
}

// ---------------------------------------------------------------------------
// Redmine-style Attachments
// ---------------------------------------------------------------------------
std::optional<AttachmentRef> RepositoryManager::attachManagedFile(const QString& projectRelPath,
                                                                  const QString& artifactId,
                                                                  const QString& sourceAbsFilePath,
                                                                  const QString& description) const {
    QFileInfo srcInfo(sourceAbsFilePath);
    if (!srcInfo.exists() || !srcInfo.isFile()) return std::nullopt;

    const QString projDir = projectAbsDir(projectRelPath);
    const QString destDir = QDir(projDir).filePath(QStringLiteral("attachments/%1").arg(artifactId));
    QDir().mkpath(destDir);

    QString destName = srcInfo.fileName();
    QString destPath = QDir(destDir).filePath(destName);
    int suffix = 1;
    while (QFileInfo::exists(destPath)) {
        destName = QStringLiteral("%1_%2.%3")
                       .arg(srcInfo.completeBaseName())
                       .arg(suffix++)
                       .arg(srcInfo.suffix());
        destPath = QDir(destDir).filePath(destName);
    }

    if (!QFile::copy(sourceAbsFilePath, destPath)) return std::nullopt;

    AttachmentRef ref;
    ref.id = QStringLiteral("ATT-%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8).toUpper());
    ref.name = destName;
    ref.mode = QStringLiteral("managed");
    ref.path = QDir(projDir).relativeFilePath(destPath);
    ref.sha256 = fileSha256(destPath);
    ref.sizeBytes = QFileInfo(destPath).size();
    ref.description = description;
    ref.addedAt = currentIsoTimestamp();
    return ref;
}

std::optional<AttachmentRef> RepositoryManager::attachReferencedFile(const QString& projectRelPath,
                                                                     const QString& existingAbsFilePath,
                                                                     const QString& description) const {
    QFileInfo srcInfo(existingAbsFilePath);
    if (!srcInfo.exists()) return std::nullopt;

    const QString projDir = projectAbsDir(projectRelPath);
    AttachmentRef ref;
    ref.id = QStringLiteral("ATT-%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8).toUpper());
    ref.name = srcInfo.fileName();
    ref.mode = QStringLiteral("reference");
    ref.path = QDir(projDir).relativeFilePath(srcInfo.absoluteFilePath());
    ref.sha256 = srcInfo.isFile() ? fileSha256(srcInfo.absoluteFilePath()) : QString();
    ref.sizeBytes = srcInfo.isFile() ? srcInfo.size() : 0;
    ref.description = description;
    ref.addedAt = currentIsoTimestamp();
    return ref;
}

QString RepositoryManager::resolveAttachmentAbsPath(const QString& projectRelPath,
                                                    const AttachmentRef& att) const {
    const QString projDir = projectAbsDir(projectRelPath);
    return QDir::cleanPath(QDir(projDir).filePath(att.path));
}

} // namespace plm
