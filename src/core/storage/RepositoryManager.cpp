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
namespace {

QString sanitizeHistoryArtifactId(const QString& artifactId) {
    QString safe = artifactId.trimmed();
    safe.replace(QLatin1Char(':'), QLatin1Char('_'));
    safe.replace(QLatin1Char('/'), QLatin1Char('_'));
    safe.replace(QLatin1Char('\\'), QLatin1Char('_'));
    while (safe.contains(QStringLiteral(".."))) {
        safe.replace(QStringLiteral(".."), QStringLiteral("_"));
    }
    if (safe == QLatin1String(".")) safe.clear();
    return safe;
}

bool isSafeRelativeWikiPath(const QString& relMdPath) {
    if (relMdPath.trimmed().isEmpty()) return false;
    if (relMdPath.contains(QLatin1Char('\\')) || relMdPath.contains(QLatin1Char('\0'))) return false;
    const QString cleaned = QDir::cleanPath(relMdPath);
    if (cleaned.isEmpty() || cleaned == QLatin1String(".") || cleaned == QLatin1String("..")) return false;
    if (QDir::isAbsolutePath(cleaned)) return false;
    if (cleaned.startsWith(QStringLiteral("../")) || cleaned.contains(QStringLiteral("/../")) || cleaned.endsWith(QStringLiteral("/.."))) {
        return false;
    }
    return true;
}

QString sanitizeAssetFileName(const QString& originalFileName, QString& outStem, QString& outExt) {
    QString name = QFileInfo(originalFileName).fileName();
    name.remove(QLatin1Char('\0'));
    const int lastDot = name.lastIndexOf(QLatin1Char('.'));
    QString rawStem;
    QString rawExt;
    if (lastDot > 0) {
        rawStem = name.left(lastDot);
        rawExt = name.mid(lastDot + 1);
    } else {
        rawStem = name;
    }

    static const QRegularExpression kBadStemChars(QStringLiteral("[^A-Za-z0-9_-]+"));
    static const QRegularExpression kBadExtChars(QStringLiteral("[^A-Za-z0-9]+"));

    QString safeStem = rawStem;
    safeStem.replace(kBadStemChars, QStringLiteral("_"));
    while (safeStem.startsWith(QLatin1Char('_')) || safeStem.startsWith(QLatin1Char('-'))) {
        safeStem.remove(0, 1);
    }
    while (safeStem.endsWith(QLatin1Char('_')) || safeStem.endsWith(QLatin1Char('-'))) {
        safeStem.chop(1);
    }
    if (safeStem.isEmpty()) {
        safeStem = QStringLiteral("photo");
    }

    QString safeExt = rawExt;
    safeExt.remove(kBadExtChars);
    safeExt = safeExt.toLower();

    outStem = safeStem;
    outExt = safeExt;
    return safeExt.isEmpty() ? safeStem : QStringLiteral("%1.%2").arg(safeStem, safeExt);
}

bool isSafeSubprojectRelPath(const QString& relPath) {
    if (relPath.trimmed().isEmpty()) return false;
    if (relPath.contains(QLatin1Char('\\')) || relPath.contains(QLatin1Char('\0'))) return false;
    const QString cleaned = QDir::cleanPath(relPath);
    if (cleaned.isEmpty() || cleaned == QLatin1String(".") || cleaned == QLatin1String("..")) return false;
    if (QDir::isAbsolutePath(cleaned)) return false;
    if (cleaned.startsWith(QStringLiteral("../")) || cleaned.contains(QStringLiteral("/../")) || cleaned.endsWith(QStringLiteral("/.."))) {
        return false;
    }
    return true;
}

} // namespace

RepositoryManager::RepositoryManager(QString workspaceRoot)
    : m_root(std::move(workspaceRoot)) {}

void RepositoryManager::setWorkspaceRoot(const QString& root) {
    m_root = QDir::cleanPath(root);
    m_parseWarnings.clear();
}

bool RepositoryManager::isSafeArtifactId(const QString& id) {
    const QString trimmed = id.trimmed();
    if (trimmed.isEmpty() || trimmed == QLatin1String(".") || trimmed == QLatin1String("..")) {
        return false;
    }
    if (trimmed.contains(QLatin1Char('/')) ||
        trimmed.contains(QLatin1Char('\\')) ||
        trimmed.contains(QStringLiteral("..")) ||
        trimmed.contains(QLatin1Char('\0'))) {
        return false;
    }
    return true;
}

QString RepositoryManager::sanitizeArtifactId(const QString& id) {
    QString safe = id.trimmed();
    safe.remove(QLatin1Char('\0'));
    safe.remove(QLatin1Char('/'));
    safe.remove(QLatin1Char('\\'));
    while (safe.contains(QStringLiteral(".."))) {
        safe.remove(QStringLiteral(".."));
    }
    safe = safe.trimmed();
    if (safe == QLatin1String(".")) safe.clear();
    return safe;
}

void RepositoryManager::recordParseWarning(const QString& filePath, const QString& message) const {
    const QString msg = message.isEmpty() ? QStringLiteral("Failed to parse YAML file") : message;
    for (const auto& existing : m_parseWarnings) {
        if (existing.filePath == filePath && existing.message == msg) {
            return;
        }
    }
    m_parseWarnings.append(ParseWarning{filePath, msg});
}

void RepositoryManager::cleanupArtifactSidecars(const QString& projectRelPath, const QString& id) const {
    if (id.isEmpty()) return;
    const QDir projDir(projectAbsDir(projectRelPath));

    if (isSafeArtifactId(id)) {
        const QString attDirPath = projDir.filePath(QStringLiteral("attachments/%1").arg(id));
        QDir attDir(attDirPath);
        if (attDir.exists()) {
            attDir.removeRecursively();
        }
    }

    const QString safeHist = sanitizeHistoryArtifactId(id);
    if (!safeHist.isEmpty()) {
        const QString histFile = projDir.filePath(QStringLiteral("history/%1.yaml").arg(safeHist));
        if (QFileInfo::exists(histFile)) {
            QFile::remove(histFile);
        }
    }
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
        QStringLiteral("tests/builds"),
        QStringLiteral("tests/executions"),
        QStringLiteral("fmea/analyses"),
        QStringLiteral("fmea/items"),
        QStringLiteral("fmea/mitigations"),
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

    QString parseErr;
    auto cfg = YamlSerializer::projectConfigFromYaml(*content, &parseErr);
    if (!cfg) {
        recordParseWarning(yamlPath, parseErr);
        return std::nullopt;
    }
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

bool RepositoryManager::isPrefixUnique(const QString& prefix,
                                       const QString& ignoreProjectRelPath) const {
    const QString normalized = prefix.trimmed().toUpper();
    if (normalized.isEmpty()) return false;

    const auto rootOpt = loadProjectTree();
    if (!rootOpt) return true;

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
    walk(walk, *rootOpt);
    return unique;
}

bool RepositoryManager::renameSubproject(const QString& projectRelPath,
                                         const QString& newName,
                                         QString* errorOut) const {
    if (!isSafeSubprojectRelPath(projectRelPath)) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Invalid subproject path.");
        return false;
    }
    const QString trimmedName = newName.trimmed();
    if (trimmedName.isEmpty()) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Subproject name cannot be empty.");
        return false;
    }
    const QString yamlPath = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("project.yaml"));
    const auto txt = readTextFile(yamlPath);
    if (!txt) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Subproject not found: %1").arg(projectRelPath);
        return false;
    }
    QString parseErr;
    auto cfg = YamlSerializer::projectConfigFromYaml(*txt, &parseErr);
    if (!cfg) {
        if (errorOut) *errorOut = parseErr.isEmpty()
            ? QCoreApplication::translate("plm::Core", "Invalid subproject project.yaml.")
            : parseErr;
        return false;
    }
    cfg->name = trimmedName;
    return saveProjectConfig(projectRelPath, *cfg, errorOut);
}

bool RepositoryManager::deleteSubproject(const QString& projectRelPath,
                                         QString* errorOut) const {
    if (projectRelPath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Cannot delete the root project.");
        return false;
    }
    if (!isSafeSubprojectRelPath(projectRelPath)) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Invalid subproject path: %1").arg(projectRelPath);
        return false;
    }
    const QString cleanRoot = QDir::cleanPath(m_root);
    const QString cleanAbs = QDir::cleanPath(projectAbsDir(projectRelPath));
    if (cleanRoot.isEmpty() || cleanAbs == cleanRoot || !cleanAbs.startsWith(cleanRoot + QLatin1Char('/'))) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Subproject path escapes workspace root.");
        return false;
    }
    if (!QFileInfo::exists(QDir(cleanAbs).filePath(QStringLiteral("project.yaml")))) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Subproject does not exist: %1").arg(projectRelPath);
        return false;
    }
    QDir dir(cleanAbs);
    if (!dir.removeRecursively()) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "Failed to remove subproject directory: %1").arg(cleanAbs);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Project Home / Dashboard (dashboard.yaml + home_assets/)
// ---------------------------------------------------------------------------
bool RepositoryManager::hasDashboardConfig(const QString& projectRelPath) const {
    const QDir projDir(projectAbsDir(projectRelPath));
    return QFileInfo::exists(projDir.filePath(QStringLiteral("dashboard.yaml")));
}

std::optional<DashboardConfig> RepositoryManager::loadDashboardConfig(const QString& projectRelPath) const {
    const QDir projDir(projectAbsDir(projectRelPath));
    const QString yamlPath = projDir.filePath(QStringLiteral("dashboard.yaml"));
    const auto txt = readTextFile(yamlPath);
    if (!txt) {
        return std::nullopt;
    }
    QString parseErr;
    auto parsed = YamlSerializer::dashboardConfigFromYaml(*txt, &parseErr);
    if (!parsed) {
        recordParseWarning(yamlPath, parseErr);
        return std::nullopt;
    }
    return parsed;
}

bool RepositoryManager::saveDashboardConfig(const QString& projectRelPath,
                                            const DashboardConfig& dashboard) const {
    const QDir projDir(projectAbsDir(projectRelPath));
    DashboardConfig copy = dashboard;
    if (copy.updatedAt.isEmpty()) {
        copy.updatedAt = currentIsoTimestamp();
    }
    const QString yamlPath = projDir.filePath(QStringLiteral("dashboard.yaml"));
    return writeTextFileAtomic(yamlPath, YamlSerializer::toYaml(copy));
}

std::optional<QString> RepositoryManager::importDashboardImage(const QString& projectRelPath,
                                                               const QString& sourceAbsFilePath) const {
    QFileInfo srcInfo(sourceAbsFilePath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        return std::nullopt;
    }

    const QString projDir = projectAbsDir(projectRelPath);
    const QString assetsDir = QDir(projDir).filePath(QStringLiteral("home_assets"));
    if (!QDir().mkpath(assetsDir)) {
        return std::nullopt;
    }

    QString safeStem;
    QString safeExt;
    QString destName = sanitizeAssetFileName(srcInfo.fileName(), safeStem, safeExt);
    QString destPath = QDir(assetsDir).filePath(destName);
    int suffix = 1;
    while (QFileInfo::exists(destPath)) {
        destName = safeExt.isEmpty()
            ? QStringLiteral("%1_%2").arg(safeStem).arg(suffix++)
            : QStringLiteral("%1_%2.%3").arg(safeStem).arg(suffix++).arg(safeExt);
        destPath = QDir(assetsDir).filePath(destName);
    }

    if (!QFile::copy(sourceAbsFilePath, destPath)) {
        return std::nullopt;
    }

    return QStringLiteral("home_assets/%1").arg(destName);
}

bool RepositoryManager::removeDashboardImage(const QString& projectRelPath,
                                             const QString& imageRelativePath) const {
    QString normalized = imageRelativePath.trimmed();
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (normalized.isEmpty() || normalized.contains(QLatin1Char('\0'))) {
        return false;
    }
    const QString cleaned = QDir::cleanPath(normalized);
    if (cleaned.isEmpty() || cleaned == QLatin1String(".") || cleaned == QLatin1String("..") ||
        QDir::isAbsolutePath(cleaned) ||
        cleaned.startsWith(QStringLiteral("../")) ||
        cleaned.contains(QStringLiteral("/../")) ||
        cleaned.endsWith(QStringLiteral("/.."))) {
        return false;
    }

    const QString projDir = projectAbsDir(projectRelPath);
    const QString cleanAssetsDir = QDir::cleanPath(QDir(projDir).filePath(QStringLiteral("home_assets")));
    const QString cleanTarget = QDir::cleanPath(QDir(projDir).filePath(cleaned));
    if (!cleanTarget.startsWith(cleanAssetsDir + QLatin1Char('/')) || !QFileInfo::exists(cleanTarget)) {
        return false;
    }
    return QFile::remove(cleanTarget);
}

QStringList RepositoryManager::listYamlFiles(const QString& dirPath) const {
    QDir d(dirPath);
    if (!d.exists()) return {};
    return d.entryList({QStringLiteral("*.yaml"), QStringLiteral("*.yml")}, QDir::Files, QDir::Name);
}

QStringList RepositoryManager::collectAllProjectDirs(const QString& includeProjectRelPath) const {
    QStringList dirs;
    QSet<QString> seen;
    auto addUnique = [&](const QString& absPath) {
        const QString cleaned = QDir::cleanPath(absPath);
        if (!cleaned.isEmpty() && !seen.contains(cleaned) && QDir(cleaned).exists()) {
            seen.insert(cleaned);
            dirs.append(cleaned);
        }
    };

    auto walk = [&](const auto& self, const QString& absDir) -> void {
        if (absDir.isEmpty() || !QDir(absDir).exists()) return;
        addUnique(absDir);
        QDir subRoot(QDir(absDir).filePath(QStringLiteral("subprojects")));
        if (!subRoot.exists()) return;
        const QStringList entries = subRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString& entry : entries) {
            const QString childDir = subRoot.filePath(entry);
            self(self, childDir);
        }
    };

    if (!m_root.isEmpty()) {
        walk(walk, m_root);
    }
    if (!includeProjectRelPath.isEmpty()) {
        addUnique(projectAbsDir(includeProjectRelPath));
    }
    return dirs;
}

QString RepositoryManager::nextArtifactId(const QString& projectRelPath,
                                          const QString& prefix,
                                          const QString& typeCode,
                                          const QString& subDir) const {
    return nextArtifactId(projectRelPath, prefix, typeCode, subDir, {});
}

QString RepositoryManager::nextArtifactId(const QString& projectRelPath,
                                          const QString& prefix,
                                          const QString& typeCode,
                                          const QString& subDir,
                                          const QSet<QString>& extraExistingIds) const {
    const QString base = QStringLiteral("%1-%2-").arg(prefix.toUpper(), typeCode.toUpper());
    int maxNum = 0;

    auto considerId = [&](const QString& stem) {
        if (stem.startsWith(base, Qt::CaseInsensitive)) {
            bool ok = false;
            const int n = stem.mid(base.size()).toInt(&ok);
            if (ok && n > maxNum) maxNum = n;
        }
    };

    for (const QString& projDir : collectAllProjectDirs(projectRelPath)) {
        const QString dirPath = QDir(projDir).filePath(subDir);
        for (const QString& fname : listYamlFiles(dirPath)) {
            considerId(QFileInfo(fname).completeBaseName());
        }
    }
    for (const QString& id : extraExistingIds) {
        considerId(id);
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
    QString parseErr;
    auto cfg = YamlSerializer::lifecycleConfigFromYaml(*text, &parseErr);
    if (!cfg) recordParseWarning(p, parseErr);
    return cfg;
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
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto ph = YamlSerializer::lifecyclePhaseFromYaml(*txt, &parseErr)) {
                out.append(*ph);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const LifecyclePhase& a, const LifecyclePhase& b) {
        return a.order < b.order;
    });
    return out;
}

bool RepositoryManager::saveLifecyclePhase(const QString& projectRelPath, const LifecyclePhase& phase) const {
    if (!isSafeArtifactId(phase.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("lifecycle/%1.yaml").arg(phase.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(phase));
}

QList<Milestone> RepositoryManager::loadMilestones(const QString& projectRelPath) const {
    QList<Milestone> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("milestones"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto ms = YamlSerializer::milestoneFromYaml(*txt, &parseErr)) {
                ms->projectPath = projectRelPath;
                out.append(*ms);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveMilestone(const QString& projectRelPath, const Milestone& ms) const {
    if (!isSafeArtifactId(ms.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("milestones/%1.yaml").arg(ms.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(ms));
}

bool RepositoryManager::deleteMilestone(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    const bool ok = QFile::remove(QDir(projectAbsDir(projectRelPath))
                                      .filePath(QStringLiteral("milestones/%1.yaml").arg(id)));
    if (ok) cleanupArtifactSidecars(projectRelPath, id);
    return ok;
}

QList<Sprint> RepositoryManager::loadSprints(const QString& projectRelPath) const {
    QList<Sprint> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("sprints"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto sp = YamlSerializer::sprintFromYaml(*txt, &parseErr)) {
                sp->projectPath = projectRelPath;
                out.append(*sp);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveSprint(const QString& projectRelPath, const Sprint& sp) const {
    if (!isSafeArtifactId(sp.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("sprints/%1.yaml").arg(sp.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(sp));
}

bool RepositoryManager::deleteSprint(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("sprints/%1.yaml").arg(id)));
}

QList<Baseline> RepositoryManager::loadBaselines(const QString& projectRelPath) const {
    QList<Baseline> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("baselines"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto bl = YamlSerializer::baselineFromYaml(*txt, &parseErr)) {
                bl->projectPath = projectRelPath;
                out.append(*bl);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveBaseline(const QString& projectRelPath, const Baseline& bl) const {
    if (!isSafeArtifactId(bl.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("baselines/%1.yaml").arg(bl.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(bl));
}

bool RepositoryManager::deleteBaseline(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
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
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto item = YamlSerializer::workItemFromYaml(*txt, &parseErr)) {
                item->projectPath = projectRelPath;
                out.append(*item);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

std::optional<WorkItem> RepositoryManager::loadWorkItem(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return std::nullopt;
    const QString p = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tasks/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    QString parseErr;
    auto res = YamlSerializer::workItemFromYaml(*txt, &parseErr);
    if (res) {
        res->projectPath = projectRelPath;
    } else {
        recordParseWarning(p, parseErr);
    }
    return res;
}

bool RepositoryManager::saveWorkItem(const QString& projectRelPath, const WorkItem& item) const {
    if (!isSafeArtifactId(item.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tasks/%1.yaml").arg(item.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(item));
}

bool RepositoryManager::deleteWorkItem(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    const bool ok = QFile::remove(QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tasks/%1.yaml").arg(id)));
    if (ok) cleanupArtifactSidecars(projectRelPath, id);
    return ok;
}

// ---------------------------------------------------------------------------
// Requirements
// ---------------------------------------------------------------------------
QList<RequirementSpec> RepositoryManager::loadRequirementSpecs(const QString& projectRelPath) const {
    QList<RequirementSpec> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("requirements/specs"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto s = YamlSerializer::requirementSpecFromYaml(*txt, &parseErr)) {
                s->projectPath = projectRelPath;
                out.append(*s);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveRequirementSpec(const QString& projectRelPath, const RequirementSpec& spec) const {
    if (!isSafeArtifactId(spec.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("requirements/specs/%1.yaml").arg(spec.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(spec));
}

bool RepositoryManager::deleteRequirementSpec(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("requirements/specs/%1.yaml").arg(id)));
}

QList<Requirement> RepositoryManager::loadRequirements(const QString& projectRelPath) const {
    QList<Requirement> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("requirements/items"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto r = YamlSerializer::requirementFromYaml(*txt, &parseErr)) {
                r->projectPath = projectRelPath;
                out.append(*r);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

std::optional<Requirement> RepositoryManager::loadRequirement(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return std::nullopt;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("requirements/items/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    QString parseErr;
    auto res = YamlSerializer::requirementFromYaml(*txt, &parseErr);
    if (res) {
        res->projectPath = projectRelPath;
    } else {
        recordParseWarning(p, parseErr);
    }
    return res;
}

bool RepositoryManager::saveRequirement(const QString& projectRelPath, const Requirement& req) const {
    if (!isSafeArtifactId(req.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("requirements/items/%1.yaml").arg(req.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(req));
}

bool RepositoryManager::deleteRequirement(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    const bool ok = QFile::remove(QDir(projectAbsDir(projectRelPath))
                                      .filePath(QStringLiteral("requirements/items/%1.yaml").arg(id)));
    if (ok) cleanupArtifactSidecars(projectRelPath, id);
    return ok;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------
QList<TestSuite> RepositoryManager::loadTestSuites(const QString& projectRelPath) const {
    QList<TestSuite> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/suites"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto s = YamlSerializer::testSuiteFromYaml(*txt, &parseErr)) {
                s->projectPath = projectRelPath;
                out.append(*s);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveTestSuite(const QString& projectRelPath, const TestSuite& suite) const {
    if (!isSafeArtifactId(suite.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/suites/%1.yaml").arg(suite.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(suite));
}

bool RepositoryManager::deleteTestSuite(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("tests/suites/%1.yaml").arg(id)));
}

QList<TestCase> RepositoryManager::loadTestCases(const QString& projectRelPath) const {
    QList<TestCase> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/cases"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto tc = YamlSerializer::testCaseFromYaml(*txt, &parseErr)) {
                tc->projectPath = projectRelPath;
                out.append(*tc);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

std::optional<TestCase> RepositoryManager::loadTestCase(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return std::nullopt;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/cases/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    QString parseErr;
    auto res = YamlSerializer::testCaseFromYaml(*txt, &parseErr);
    if (res) {
        res->projectPath = projectRelPath;
    } else {
        recordParseWarning(p, parseErr);
    }
    return res;
}

bool RepositoryManager::saveTestCase(const QString& projectRelPath, const TestCase& tc) const {
    if (!isSafeArtifactId(tc.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/cases/%1.yaml").arg(tc.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(tc));
}

bool RepositoryManager::deleteTestCase(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    const bool ok = QFile::remove(QDir(projectAbsDir(projectRelPath))
                                      .filePath(QStringLiteral("tests/cases/%1.yaml").arg(id)));
    if (ok) cleanupArtifactSidecars(projectRelPath, id);
    return ok;
}

QList<TestPlan> RepositoryManager::loadTestPlans(const QString& projectRelPath) const {
    QList<TestPlan> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/plans"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto pl = YamlSerializer::testPlanFromYaml(*txt, &parseErr)) {
                pl->projectPath = projectRelPath;
                out.append(*pl);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveTestPlan(const QString& projectRelPath, const TestPlan& plan) const {
    if (!isSafeArtifactId(plan.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/plans/%1.yaml").arg(plan.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(plan));
}

bool RepositoryManager::deleteTestPlan(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("tests/plans/%1.yaml").arg(id)));
}

QList<TestBuild> RepositoryManager::loadTestBuilds(const QString& projectRelPath) const {
    QList<TestBuild> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/builds"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto b = YamlSerializer::testBuildFromYaml(*txt, &parseErr)) {
                b->projectPath = projectRelPath;
                out.append(*b);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

std::optional<TestBuild> RepositoryManager::loadTestBuild(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return std::nullopt;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/builds/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    QString parseErr;
    auto res = YamlSerializer::testBuildFromYaml(*txt, &parseErr);
    if (res) {
        res->projectPath = projectRelPath;
    } else {
        recordParseWarning(p, parseErr);
    }
    return res;
}

bool RepositoryManager::saveTestBuild(const QString& projectRelPath,
                                      const TestBuild& build,
                                      QString* errorOut) const {
    if (!isSafeArtifactId(build.id)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid test build ID: %1").arg(build.id);
        return false;
    }
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/builds/%1.yaml").arg(build.id));
    const bool ok = writeTextFileAtomic(p, YamlSerializer::toYaml(build));
    if (!ok && errorOut) {
        *errorOut = QStringLiteral("Failed to write test build file: %1").arg(p);
    }
    return ok;
}

bool RepositoryManager::deleteTestBuild(const QString& projectRelPath,
                                        const QString& id,
                                        QString* errorOut) const {
    if (!isSafeArtifactId(id)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid test build ID: %1").arg(id);
        return false;
    }
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/builds/%1.yaml").arg(id));
    const bool ok = QFile::remove(p);
    if (ok) {
        cleanupArtifactSidecars(projectRelPath, id);
    } else if (errorOut) {
        *errorOut = QStringLiteral("Failed to delete test build file: %1").arg(p);
    }
    return ok;
}

QList<TestExecution> RepositoryManager::loadTestExecutions(const QString& projectRelPath) const {
    QList<TestExecution> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("tests/executions"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto ex = YamlSerializer::testExecutionFromYaml(*txt, &parseErr)) {
                ex->projectPath = projectRelPath;
                out.append(*ex);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveTestExecution(const QString& projectRelPath, const TestExecution& exec) const {
    if (!isSafeArtifactId(exec.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("tests/executions/%1.yaml").arg(exec.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(exec));
}

bool RepositoryManager::deleteTestExecution(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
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
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto a = YamlSerializer::fmeaAnalysisFromYaml(*txt, &parseErr)) {
                a->projectPath = projectRelPath;
                out.append(*a);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

bool RepositoryManager::saveFmeaAnalysis(const QString& projectRelPath, const FmeaAnalysis& analysis) const {
    if (!isSafeArtifactId(analysis.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/analyses/%1.yaml").arg(analysis.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(analysis));
}

bool RepositoryManager::deleteFmeaAnalysis(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    return QFile::remove(QDir(projectAbsDir(projectRelPath))
                             .filePath(QStringLiteral("fmea/analyses/%1.yaml").arg(id)));
}

QList<FmeaItem> RepositoryManager::loadFmeaItems(const QString& projectRelPath) const {
    QList<FmeaItem> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("fmea/items"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto it = YamlSerializer::fmeaItemFromYaml(*txt, &parseErr)) {
                it->projectPath = projectRelPath;
                out.append(*it);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

std::optional<FmeaItem> RepositoryManager::loadFmeaItem(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return std::nullopt;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/items/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    QString parseErr;
    auto res = YamlSerializer::fmeaItemFromYaml(*txt, &parseErr);
    if (res) {
        res->projectPath = projectRelPath;
    } else {
        recordParseWarning(p, parseErr);
    }
    return res;
}

bool RepositoryManager::saveFmeaItem(const QString& projectRelPath, const FmeaItem& item) const {
    if (!isSafeArtifactId(item.id)) return false;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/items/%1.yaml").arg(item.id));
    return writeTextFileAtomic(p, YamlSerializer::toYaml(item));
}

bool RepositoryManager::deleteFmeaItem(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return false;
    const bool ok = QFile::remove(QDir(projectAbsDir(projectRelPath))
                                      .filePath(QStringLiteral("fmea/items/%1.yaml").arg(id)));
    if (ok) cleanupArtifactSidecars(projectRelPath, id);
    return ok;
}

QList<FmeaMitigation> RepositoryManager::loadFmeaMitigations(const QString& projectRelPath) const {
    QList<FmeaMitigation> out;
    const QString dir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("fmea/mitigations"));
    for (const QString& f : listYamlFiles(dir)) {
        const QString absPath = QDir(dir).filePath(f);
        if (auto txt = readTextFile(absPath)) {
            QString parseErr;
            if (auto m = YamlSerializer::fmeaMitigationFromYaml(*txt, &parseErr)) {
                m->projectPath = projectRelPath;
                out.append(*m);
            } else {
                recordParseWarning(absPath, parseErr);
            }
        }
    }
    return out;
}

std::optional<FmeaMitigation> RepositoryManager::loadFmeaMitigation(const QString& projectRelPath, const QString& id) const {
    if (!isSafeArtifactId(id)) return std::nullopt;
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/mitigations/%1.yaml").arg(id));
    const auto txt = readTextFile(p);
    if (!txt) return std::nullopt;
    QString parseErr;
    auto res = YamlSerializer::fmeaMitigationFromYaml(*txt, &parseErr);
    if (res) {
        res->projectPath = projectRelPath;
    } else {
        recordParseWarning(p, parseErr);
    }
    return res;
}

bool RepositoryManager::saveFmeaMitigation(const QString& projectRelPath,
                                           const FmeaMitigation& item,
                                           QString* errorOut) const {
    if (!isSafeArtifactId(item.id)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid FMEA mitigation ID: %1").arg(item.id);
        return false;
    }
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/mitigations/%1.yaml").arg(item.id));
    const bool ok = writeTextFileAtomic(p, YamlSerializer::toYaml(item));
    if (!ok && errorOut) {
        *errorOut = QStringLiteral("Failed to write FMEA mitigation file: %1").arg(p);
    }
    return ok;
}

bool RepositoryManager::deleteFmeaMitigation(const QString& projectRelPath,
                                             const QString& id,
                                             QString* errorOut) const {
    if (!isSafeArtifactId(id)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid FMEA mitigation ID: %1").arg(id);
        return false;
    }
    const QString p = QDir(projectAbsDir(projectRelPath))
                          .filePath(QStringLiteral("fmea/mitigations/%1.yaml").arg(id));
    const bool ok = QFile::remove(p);
    if (ok) {
        cleanupArtifactSidecars(projectRelPath, id);
    } else if (errorOut) {
        *errorOut = QStringLiteral("Failed to delete FMEA mitigation file: %1").arg(p);
    }
    return ok;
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
    if (!isSafeRelativeWikiPath(relMdPath)) return std::nullopt;
    const QString cleanRel = QDir::cleanPath(relMdPath);
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("wiki/%1").arg(cleanRel));
    const auto content = readTextFile(absPath);
    if (!content) return std::nullopt;
    QFileInfo fi(absPath);
    WikiPage p;
    p.relativePath = cleanRel;
    p.id = QStringLiteral("WIKI:%1").arg(p.relativePath);
    p.content = *content;
    p.title = WikiPage::extractTitle(*content, fi.completeBaseName());
    p.updatedAt = fi.lastModified().toUTC().toString(Qt::ISODate);
    return p;
}

bool RepositoryManager::saveWikiPage(const QString& projectRelPath, const WikiPage& page) const {
    if (!isSafeRelativeWikiPath(page.relativePath)) return false;
    const QString cleanRel = QDir::cleanPath(page.relativePath);
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("wiki/%1").arg(cleanRel));
    return writeTextFileAtomic(absPath, page.content);
}

bool RepositoryManager::deleteWikiPage(const QString& projectRelPath, const QString& relMdPath) const {
    if (!isSafeRelativeWikiPath(relMdPath)) return false;
    const QString cleanRel = QDir::cleanPath(relMdPath);
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("wiki/%1").arg(cleanRel));
    const bool ok = QFile::remove(absPath);
    if (ok) {
        cleanupArtifactSidecars(projectRelPath, QStringLiteral("WIKI:%1").arg(cleanRel));
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Artifact Revision History
// ---------------------------------------------------------------------------
QList<ArtifactHistoryEntry> RepositoryManager::loadArtifactHistory(const QString& projectRelPath,
                                                                   const QString& artifactId) const {
    const QString safeId = sanitizeHistoryArtifactId(artifactId);
    if (safeId.isEmpty()) return {};
    const QString absPath = QDir(projectAbsDir(projectRelPath))
                                .filePath(QStringLiteral("history/%1.yaml").arg(safeId));
    const auto txt = readTextFile(absPath);
    if (!txt) return {};
    QString parseErr;
    auto entries = YamlSerializer::deserializeHistory(*txt, &parseErr);
    if (!parseErr.isEmpty()) recordParseWarning(absPath, parseErr);
    return entries;
}

bool RepositoryManager::saveArtifactHistory(const QString& projectRelPath,
                                            const QString& artifactId,
                                            const QList<ArtifactHistoryEntry>& entries) const {
    const QString safeId = sanitizeHistoryArtifactId(artifactId);
    if (safeId.isEmpty()) return false;
    const QString historyDir = QDir(projectAbsDir(projectRelPath)).filePath(QStringLiteral("history"));
    QDir().mkpath(historyDir);
    const QString absPath = QDir(historyDir).filePath(QStringLiteral("%1.yaml").arg(safeId));
    return writeTextFileAtomic(absPath, YamlSerializer::serializeHistory(entries));
}

// ---------------------------------------------------------------------------
// Redmine-style Attachments
// ---------------------------------------------------------------------------
std::optional<AttachmentRef> RepositoryManager::attachManagedFile(const QString& projectRelPath,
                                                                  const QString& artifactId,
                                                                  const QString& sourceAbsFilePath,
                                                                  const QString& description) const {
    if (!isSafeArtifactId(artifactId)) return std::nullopt;
    QFileInfo srcInfo(sourceAbsFilePath);
    if (!srcInfo.exists() || !srcInfo.isFile()) return std::nullopt;

    const QString projDir = projectAbsDir(projectRelPath);
    const QString destDir = QDir(projDir).filePath(QStringLiteral("attachments/%1").arg(artifactId));
    QDir().mkpath(destDir);

    QString destName = srcInfo.fileName();
    QString destPath = QDir(destDir).filePath(destName);
    const QString ext = srcInfo.suffix();
    const QString baseName = ext.isEmpty() ? srcInfo.fileName() : srcInfo.completeBaseName();
    int suffix = 1;
    while (QFileInfo::exists(destPath)) {
        destName = ext.isEmpty()
            ? QStringLiteral("%1_%2").arg(baseName).arg(suffix++)
            : QStringLiteral("%1_%2.%3").arg(baseName).arg(suffix++).arg(ext);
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
