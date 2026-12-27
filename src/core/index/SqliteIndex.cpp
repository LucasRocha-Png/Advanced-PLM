#include "core/index/SqliteIndex.h"
#include "core/storage/RepositoryManager.h"
#include "core/storage/YamlSerializer.h"

#include <QCoreApplication>
#include <QDir>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace plm {

SqliteIndex::SqliteIndex()
    : m_connectionName(QStringLiteral("plm_idx_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(12))) {}

SqliteIndex::~SqliteIndex() {
    close();
}

bool SqliteIndex::open(const QString& workspaceRoot, QString* errorOut) {
    close();
    const QString cacheDir = QDir(workspaceRoot).filePath(QStringLiteral(".plm-cache"));
    QDir().mkpath(cacheDir);
    m_dbPath = QDir(cacheDir).filePath(QStringLiteral("index.sqlite"));

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(m_dbPath);
    if (!db.open()) {
        if (errorOut) *errorOut = db.lastError().text();
        return false;
    }
    return createSchema(errorOut);
}

void SqliteIndex::close() {
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen()) db.close();
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool SqliteIndex::isOpen() const {
    return QSqlDatabase::contains(m_connectionName) &&
           QSqlDatabase::database(m_connectionName, false).isOpen();
}

bool SqliteIndex::createSchema(QString* errorOut) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    const QStringList stmts = {
        QStringLiteral("PRAGMA journal_mode=WAL;"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS artifacts ("
            "  id TEXT PRIMARY KEY,"
            "  project_path TEXT NOT NULL,"
            "  type TEXT NOT NULL,"
            "  sub_type TEXT,"
            "  title TEXT NOT NULL,"
            "  status TEXT,"
            "  version TEXT,"
            "  discipline TEXT,"
            "  subsystem TEXT,"
            "  severity TEXT,"
            "  milestone_id TEXT,"
            "  extra_flag TEXT,"
            "  content_hash TEXT NOT NULL,"
            "  file_path TEXT NOT NULL,"
            "  search_text TEXT"
            ");"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS links ("
            "  source_id TEXT NOT NULL,"
            "  target_id TEXT NOT NULL,"
            "  relation TEXT NOT NULL,"
            "  recorded_version TEXT,"
            "  recorded_hash TEXT,"
            "  suspect_cleared_at TEXT,"
            "  suspect_cleared_by TEXT,"
            "  PRIMARY KEY (source_id, target_id, relation)"
            ");"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_links_target ON links(target_id);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_artifacts_project ON artifacts(project_path);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_artifacts_type ON artifacts(type);")
    };
    for (const QString& s : stmts) {
        if (!q.exec(s)) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }

    // Migrate pre-existing index.sqlite databases that lack suspect_cleared_* columns
    QStringList linkCols;
    if (q.exec(QStringLiteral("PRAGMA table_info(links);"))) {
        while (q.next()) {
            linkCols.append(q.value(1).toString());
        }
    }
    if (!linkCols.contains(QStringLiteral("suspect_cleared_at"))) {
        if (!q.exec(QStringLiteral("ALTER TABLE links ADD COLUMN suspect_cleared_at TEXT;"))) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }
    if (!linkCols.contains(QStringLiteral("suspect_cleared_by"))) {
        if (!q.exec(QStringLiteral("ALTER TABLE links ADD COLUMN suspect_cleared_by TEXT;"))) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }
    return true;
}

bool SqliteIndex::rebuild(const RepositoryManager& repo, const ProjectNode& rootNode, QString* errorOut) {
    if (!isOpen()) {
        if (errorOut) *errorOut = QCoreApplication::translate("plm::Core", "SQLite index is not open.");
        return false;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    db.transaction();
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("DELETE FROM links;")) || !q.exec(QStringLiteral("DELETE FROM artifacts;"))) {
        if (errorOut) *errorOut = q.lastError().text();
        db.rollback();
        return false;
    }

    indexProjectRecursive(repo, rootNode);

    if (!db.commit()) {
        if (errorOut) *errorOut = db.lastError().text();
        db.rollback();
        return false;
    }
    return true;
}

void SqliteIndex::indexProjectRecursive(const RepositoryManager& repo, const ProjectNode& node) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    const QString projPath = node.rawConfig.relativePath;
    const QString projPrefixDir = projPath.isEmpty() ? QString() : (projPath + QLatin1Char('/'));

    auto insertArtifact = [&](const QString& id,
                              ArtifactType type,
                              const QString& subType,
                              const QString& title,
                              const QString& status,
                              const QString& version,
                              const QString& discipline,
                              const QString& subsystem,
                              const QString& severity,
                              const QString& milestoneId,
                              const QString& extraFlag,
                              const QString& hash,
                              const QString& relFile,
                              const QString& searchText) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO artifacts "
            "(id, project_path, type, sub_type, title, status, version, discipline, subsystem, "
            " severity, milestone_id, extra_flag, content_hash, file_path, search_text) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);"));
        q.addBindValue(id);
        q.addBindValue(projPath.isEmpty() ? QStringLiteral("") : projPath);
        q.addBindValue(artifactTypeToString(type));
        q.addBindValue(subType);
        q.addBindValue(title);
        q.addBindValue(status);
        q.addBindValue(version);
        q.addBindValue(discipline);
        q.addBindValue(subsystem);
        q.addBindValue(severity);
        q.addBindValue(milestoneId);
        q.addBindValue(extraFlag);
        q.addBindValue(hash);
        q.addBindValue(projPrefixDir + relFile);
        q.addBindValue(searchText.toLower());
        if (!q.exec()) {
            qWarning("SqliteIndex insertArtifact failed: %s", qPrintable(q.lastError().text()));
        }
    };

    auto insertLinks = [&](const QString& sourceId, const QList<ArtifactLink>& links) {
        for (const auto& l : links) {
            QSqlQuery q(db);
            q.prepare(QStringLiteral(
                "INSERT OR REPLACE INTO links "
                "(source_id, target_id, relation, recorded_version, recorded_hash, suspect_cleared_at, suspect_cleared_by) "
                "VALUES (?, ?, ?, ?, ?, ?, ?);"));
            q.addBindValue(sourceId);
            q.addBindValue(l.targetId);
            q.addBindValue(l.relation);
            q.addBindValue(l.targetVersion);
            q.addBindValue(l.targetHash);
            q.addBindValue(l.suspectClearedAt);
            q.addBindValue(l.suspectClearedBy);
            if (!q.exec()) {
                qWarning("SqliteIndex insertLinks failed: %s", qPrintable(q.lastError().text()));
            }
        }
    };

    auto joinTypeFields = [](const QMap<QString, QString>& m) {
        QStringList vals;
        for (auto it = m.cbegin(); it != m.cend(); ++it) {
            if (!it.value().isEmpty()) vals.append(it.value());
        }
        return vals.join(QLatin1Char(' '));
    };

    // WorkItems
    for (const auto& w : repo.loadWorkItems(projPath)) {
        const QString extraSearch = QStringList{
            w.id, w.summary, w.description, w.subsystem,
            w.businessCase, w.benefitHypothesis, w.deliverable,
            w.proposedSolution, w.affectedItems, w.ccbDecision, w.workaround,
            w.tags.join(QLatin1Char(' '))
        }.join(QLatin1Char(' '));
        insertArtifact(w.id, ArtifactType::WorkItem, w.workItemType, w.summary, w.status, w.version,
                       w.discipline, w.subsystem, w.severity, w.milestoneId, w.sprint,
                       YamlSerializer::semanticHash(w), QStringLiteral("tasks/%1.yaml").arg(w.id),
                       extraSearch);
        insertLinks(w.id, w.links);
    }

    // RequirementSpecs & Requirements
    for (const auto& s : repo.loadRequirementSpecs(projPath)) {
        insertArtifact(s.id, ArtifactType::RequirementSpec, s.docType, s.title, QStringLiteral("Active"), s.version,
                       QStringLiteral("System"), {}, {}, {}, {},
                       YamlSerializer::semanticHash(s), QStringLiteral("requirements/specs/%1.yaml").arg(s.id),
                       s.id + QLatin1Char(' ') + s.title + QLatin1Char(' ') + s.description);
    }
    for (const auto& r : repo.loadRequirements(projPath)) {
        insertArtifact(r.id, ArtifactType::Requirement, r.reqType, r.title, r.status, r.version,
                       r.discipline, r.subsystem, r.safetyLevel, {}, r.priority,
                       YamlSerializer::semanticHash(r), QStringLiteral("requirements/items/%1.yaml").arg(r.id),
                       r.id + QLatin1Char(' ') + r.title + QLatin1Char(' ') + r.statement + QLatin1Char(' ') + r.sourceReference
                           + QLatin1Char(' ') + joinTypeFields(r.typeFields)
                           + QLatin1Char(' ') + r.tags.join(QLatin1Char(' ')));
        insertLinks(r.id, r.links);
    }

    // Tests
    for (const auto& ts : repo.loadTestSuites(projPath)) {
        insertArtifact(ts.id, ArtifactType::TestSuite, {}, ts.title, QStringLiteral("Active"), ts.version,
                       ts.discipline, {}, {}, {}, {},
                       YamlSerializer::semanticHash(ts), QStringLiteral("tests/suites/%1.yaml").arg(ts.id),
                       ts.id + QLatin1Char(' ') + ts.title);
    }
    for (const auto& tc : repo.loadTestCases(projPath)) {
        insertArtifact(tc.id, ArtifactType::TestCase, tc.testLevel, tc.title, tc.status, tc.version,
                       tc.discipline, tc.subsystem, tc.importance, {}, tc.executionType,
                       YamlSerializer::semanticHash(tc), QStringLiteral("tests/cases/%1.yaml").arg(tc.id),
                       tc.id + QLatin1Char(' ') + tc.title + QLatin1Char(' ') + tc.preconditions
                           + QLatin1Char(' ') + joinTypeFields(tc.typeFields)
                           + QLatin1Char(' ') + tc.tags.join(QLatin1Char(' ')));
        insertLinks(tc.id, tc.links);
    }
    for (const auto& tp : repo.loadTestPlans(projPath)) {
        insertArtifact(tp.id, ArtifactType::TestPlan, {}, tp.title, QStringLiteral("Active"), tp.version,
                       QStringLiteral("System"), {}, {}, tp.milestoneId, {},
                       YamlSerializer::semanticHash(tp), QStringLiteral("tests/plans/%1.yaml").arg(tp.id),
                       tp.id + QLatin1Char(' ') + tp.title);
        insertLinks(tp.id, tp.links);
    }
    for (const auto& ex : repo.loadTestExecutions(projPath)) {
        insertArtifact(ex.id, ArtifactType::TestExecution, ex.buildId,
                       QStringLiteral("%1 (%2)").arg(ex.testCaseId, ex.overallStatus),
                       ex.overallStatus, ex.version, {}, {}, {}, {}, ex.uutId,
                       YamlSerializer::semanticHash(ex), QStringLiteral("tests/executions/%1.yaml").arg(ex.id),
                       ex.id + QLatin1Char(' ') + ex.testCaseId + QLatin1Char(' ') + ex.uutId + QLatin1Char(' ') + ex.summaryNotes);
        insertLinks(ex.id, ex.links);
    }

    // FMEA
    for (const auto& fa : repo.loadFmeaAnalyses(projPath)) {
        insertArtifact(fa.id, ArtifactType::FmeaAnalysis, fa.fmeaType, fa.title, fa.status, fa.revision,
                       fa.discipline, fa.subsystem, {}, {}, fa.standard,
                       YamlSerializer::semanticHash(fa), QStringLiteral("fmea/analyses/%1.yaml").arg(fa.id),
                       fa.id + QLatin1Char(' ') + fa.title + QLatin1Char(' ') + fa.subsystem);
        insertLinks(fa.id, fa.links);
    }
    for (const auto& fi : repo.loadFmeaItems(projPath)) {
        const QString ap = fi.hasPostEvaluation() ? fi.postActionPriority() : fi.actionPriority();
        const QString mitigated = (!fi.recommendedActions.trimmed().isEmpty() || fi.actionStatus == QLatin1String("Completed") || fi.actionStatus == QLatin1String("Verified"))
            ? QStringLiteral("mitigated")
            : QStringLiteral("unmitigated");
        insertArtifact(fi.id, ArtifactType::FmeaItem, ap,
                       QStringLiteral("%1 — %2").arg(fi.itemComponent, fi.failureMode),
                       fi.actionStatus, fi.version, {}, {}, fi.classification, {}, mitigated,
                       YamlSerializer::semanticHash(fi), QStringLiteral("fmea/items/%1.yaml").arg(fi.id),
                       fi.id + QLatin1Char(' ') + fi.itemComponent + QLatin1Char(' ') + fi.failureMode + QLatin1Char(' ') + fi.failureCause
                           + QLatin1Char(' ') + joinTypeFields(fi.typeFields)
                           + QLatin1Char(' ') + fi.tags.join(QLatin1Char(' ')));
        insertLinks(fi.id, fi.links);
    }

    // Milestones
    for (const auto& ms : repo.loadMilestones(projPath)) {
        const QString msSearch = QStringList{
            ms.id, ms.title, ms.gateCode, ms.owner, ms.description,
            ms.tags.join(QLatin1Char(' '))
        }.join(QLatin1Char(' '));
        insertArtifact(ms.id, ArtifactType::Milestone, ms.gateCode, ms.title, ms.status,
                       QStringLiteral("1.0"), {}, {}, {}, ms.id, {},
                       YamlSerializer::semanticHashString(YamlSerializer::toYaml(ms)),
                       QStringLiteral("milestones/%1.yaml").arg(ms.id),
                       msSearch);
    }

    // Wiki pages (index [[ARTIFACT-ID]] references as relates_to links)
    for (const auto& wp : repo.loadWikiPages(projPath)) {
        const QString wikiId = projPath.isEmpty() ? wp.id : QStringLiteral("%1/%2").arg(projPath, wp.id);
        insertArtifact(wikiId, ArtifactType::WikiPage, QStringLiteral("Markdown"), wp.title,
                       QStringLiteral("Active"), QStringLiteral("1.0"), {}, {}, {}, {}, {},
                       YamlSerializer::semanticHashString(wp.content),
                       QStringLiteral("wiki/%1").arg(wp.relativePath),
                       wp.title + QLatin1Char(' ') + wp.content);
        QList<ArtifactLink> wikiLinks;
        for (const QString& refId : WikiPage::extractReferencedArtifactIds(wp.content)) {
            ArtifactLink l;
            l.targetId = refId;
            l.relation = QStringLiteral("references");
            wikiLinks.append(l);
        }
        insertLinks(wikiId, wikiLinks);
    }

    // Recurse into subprojects
    for (const auto& sub : node.subprojects) {
        indexProjectRecursive(repo, sub);
    }
}

static IndexedArtifactSummary readSummaryRow(const QSqlQuery& q) {
    IndexedArtifactSummary s;
    s.id = q.value(0).toString();
    s.projectPath = q.value(1).toString();
    s.type = artifactTypeFromString(q.value(2).toString());
    s.subType = q.value(3).toString();
    s.title = q.value(4).toString();
    s.status = q.value(5).toString();
    s.version = q.value(6).toString();
    s.discipline = q.value(7).toString();
    s.subsystem = q.value(8).toString();
    s.contentHash = q.value(9).toString();
    s.filePath = q.value(10).toString();
    return s;
}

std::optional<IndexedArtifactSummary> SqliteIndex::findArtifact(const QString& id) const {
    if (!isOpen()) return std::nullopt;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT id, project_path, type, sub_type, title, status, version, discipline, subsystem, content_hash, file_path "
        "FROM artifacts WHERE id = ?;"));
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        return readSummaryRow(q);
    }
    return std::nullopt;
}

QList<IndexedArtifactSummary> SqliteIndex::allArtifacts(const QString& projectPathFilter) const {
    QList<IndexedArtifactSummary> out;
    if (!isOpen()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (projectPathFilter.isNull()) {
        q.prepare(QStringLiteral(
            "SELECT id, project_path, type, sub_type, title, status, version, discipline, subsystem, content_hash, file_path "
            "FROM artifacts ORDER BY id;"));
    } else {
        q.prepare(QStringLiteral(
            "SELECT id, project_path, type, sub_type, title, status, version, discipline, subsystem, content_hash, file_path "
            "FROM artifacts WHERE project_path = ? ORDER BY id;"));
        q.addBindValue(projectPathFilter);
    }
    if (q.exec()) {
        while (q.next()) out.append(readSummaryRow(q));
    }
    return out;
}

QList<IndexedArtifactSummary> SqliteIndex::searchArtifacts(const QString& query, int limit) const {
    QList<IndexedArtifactSummary> out;
    if (!isOpen()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    const QString pat = QStringLiteral("%%1%").arg(query.trimmed().toLower());
    q.prepare(QStringLiteral(
        "SELECT id, project_path, type, sub_type, title, status, version, discipline, subsystem, content_hash, file_path "
        "FROM artifacts WHERE search_text LIKE ? OR lower(id) LIKE ? ORDER BY id LIMIT ?;"));
    q.addBindValue(pat);
    q.addBindValue(pat);
    q.addBindValue(limit);
    if (q.exec()) {
        while (q.next()) out.append(readSummaryRow(q));
    }
    return out;
}

static IndexedLinkRecord readLinkRow(const QSqlQuery& q) {
    IndexedLinkRecord r;
    r.sourceId = q.value(0).toString();
    r.sourceProject = q.value(1).toString();
    r.sourceTitle = q.value(2).toString();
    r.sourceType = artifactTypeFromString(q.value(3).toString());
    r.targetId = q.value(4).toString();
    r.targetProject = q.value(5).toString();
    r.targetTitle = q.value(6).toString();
    r.targetType = artifactTypeFromString(q.value(7).toString());
    r.relation = q.value(8).toString();
    r.recordedVersion = q.value(9).toString();
    r.recordedHash = q.value(10).toString();
    r.currentTargetVersion = q.value(11).toString();
    r.currentTargetHash = q.value(12).toString();
    r.sourceStatus = q.value(13).toString();
    r.targetStatus = q.value(14).toString();
    r.sourceVersion = q.value(15).toString();
    r.suspectClearedAt = q.value(16).toString();
    r.suspectClearedBy = q.value(17).toString();

    r.broken = r.targetTitle.isEmpty() && r.currentTargetHash.isEmpty();
    if (!r.broken && r.relation != QLatin1String("references")) {
        const bool versionChanged = !r.recordedVersion.isEmpty() && r.recordedVersion != r.currentTargetVersion;
        const bool hashChanged = !r.recordedHash.isEmpty() && r.recordedHash != r.currentTargetHash;
        r.suspect = versionChanged || hashChanged;
    }
    return r;
}

static const char* kLinkSelectSql =
    "SELECT l.source_id, COALESCE(s.project_path,''), COALESCE(s.title,''), COALESCE(s.type,'work_item'), "
    "       l.target_id, COALESCE(t.project_path,''), COALESCE(t.title,''), COALESCE(t.type,'work_item'), "
    "       l.relation, l.recorded_version, l.recorded_hash, "
    "       COALESCE(t.version,''), COALESCE(t.content_hash,''), "
    "       COALESCE(s.status,''), COALESCE(t.status,''), COALESCE(s.version,''), "
    "       COALESCE(l.suspect_cleared_at,''), COALESCE(l.suspect_cleared_by,'') "
    "FROM links l "
    "LEFT JOIN artifacts s ON s.id = l.source_id "
    "LEFT JOIN artifacts t ON t.id = l.target_id ";

QList<IndexedLinkRecord> SqliteIndex::outgoingLinks(const QString& sourceId) const {
    QList<IndexedLinkRecord> out;
    if (!isOpen()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QString::fromLatin1(kLinkSelectSql) + QStringLiteral("WHERE l.source_id = ? ORDER BY l.target_id;"));
    q.addBindValue(sourceId);
    if (q.exec()) {
        while (q.next()) out.append(readLinkRow(q));
    }
    return out;
}

QList<IndexedLinkRecord> SqliteIndex::incomingLinks(const QString& targetId) const {
    QList<IndexedLinkRecord> out;
    if (!isOpen()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QString::fromLatin1(kLinkSelectSql) + QStringLiteral("WHERE l.target_id = ? ORDER BY l.source_id;"));
    q.addBindValue(targetId);
    if (q.exec()) {
        while (q.next()) out.append(readLinkRow(q));
    }
    return out;
}

QList<IndexedLinkRecord> SqliteIndex::allLinks(const QString& projectPrefix) const {
    QList<IndexedLinkRecord> out;
    if (!isOpen()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (projectPrefix.isEmpty()) {
        q.prepare(QString::fromLatin1(kLinkSelectSql) + QStringLiteral("ORDER BY l.source_id, l.target_id;"));
    } else {
        q.prepare(QString::fromLatin1(kLinkSelectSql) + QStringLiteral(
            "WHERE COALESCE(s.project_path,'') = ? OR COALESCE(s.project_path,'') LIKE ? "
            "   OR COALESCE(t.project_path,'') = ? OR COALESCE(t.project_path,'') LIKE ? "
            "ORDER BY l.source_id, l.target_id;"));
        const QString subPat = projectPrefix + QStringLiteral("/%");
        q.addBindValue(projectPrefix);
        q.addBindValue(subPat);
        q.addBindValue(projectPrefix);
        q.addBindValue(subPat);
    }
    if (q.exec()) {
        while (q.next()) out.append(readLinkRow(q));
    }
    return out;
}

QList<IndexedLinkRecord> SqliteIndex::allSuspectLinks() const {
    QList<IndexedLinkRecord> out;
    if (!isOpen()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QString::fromLatin1(kLinkSelectSql) + QStringLiteral("ORDER BY l.source_id, l.target_id;"));
    if (q.exec()) {
        while (q.next()) {
            const auto rec = readLinkRow(q);
            if (rec.suspect) out.append(rec);
        }
    }
    return out;
}

int SqliteIndex::totalSuspectLinkCount() const {
    return static_cast<int>(allSuspectLinks().size());
}

bool SqliteIndex::hasTestCoverage(const QString& requirementId) const {
    if (!isOpen()) return false;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM links l "
        "JOIN artifacts s ON s.id = l.source_id "
        "WHERE l.target_id = ? AND s.type = 'test_case' AND l.relation = 'verifies';"));
    q.addBindValue(requirementId);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

int SqliteIndex::countArtifactsByTypeAndStatus(const QString& projectPath,
                                               ArtifactType type,
                                               const QStringList& statuses) const {
    if (!isOpen()) return 0;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    QString sql = QStringLiteral("SELECT COUNT(*) FROM artifacts WHERE type = ?");
    if (!projectPath.isEmpty()) {
        sql += QStringLiteral(" AND (project_path = ? OR project_path LIKE ?)");
    }
    if (!statuses.isEmpty()) {
        QStringList placeholders;
        for (int i = 0; i < statuses.size(); ++i) placeholders.append(QStringLiteral("?"));
        sql += QStringLiteral(" AND status IN (%1)").arg(placeholders.join(QLatin1Char(',')));
    }
    q.prepare(sql);
    q.addBindValue(artifactTypeToString(type));
    if (!projectPath.isEmpty()) {
        q.addBindValue(projectPath);
        q.addBindValue(projectPath + QStringLiteral("/%"));
    }
    for (const QString& st : statuses) q.addBindValue(st);
    return (q.exec() && q.next()) ? q.value(0).toInt() : 0;
}

int SqliteIndex::countOpenBlockerBugs(const QString& projectPath) const {
    if (!isOpen()) return 0;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    QString sql = QStringLiteral(
        "SELECT COUNT(*) FROM artifacts "
        "WHERE type = 'work_item' AND sub_type IN ('Bug', 'Defect') "
        "AND severity IN ('Blocker', 'Critical') "
        "AND status NOT IN ('Resolved', 'Verified', 'Closed', 'Deferred')");
    if (!projectPath.isEmpty()) {
        sql += QStringLiteral(" AND (project_path = ? OR project_path LIKE ?)");
    }
    q.prepare(sql);
    if (!projectPath.isEmpty()) {
        q.addBindValue(projectPath);
        q.addBindValue(projectPath + QStringLiteral("/%"));
    }
    return (q.exec() && q.next()) ? q.value(0).toInt() : 0;
}

int SqliteIndex::countUnmitigatedHighApFmea(const QString& projectPath) const {
    if (!isOpen()) return 0;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    QString sql = QStringLiteral(
        "SELECT COUNT(*) FROM artifacts "
        "WHERE type = 'fmea_item' AND sub_type = 'High' AND extra_flag = 'unmitigated'");
    if (!projectPath.isEmpty()) {
        sql += QStringLiteral(" AND (project_path = ? OR project_path LIKE ?)");
    }
    q.prepare(sql);
    if (!projectPath.isEmpty()) {
        q.addBindValue(projectPath);
        q.addBindValue(projectPath + QStringLiteral("/%"));
    }
    return (q.exec() && q.next()) ? q.value(0).toInt() : 0;
}

int SqliteIndex::requirementTestCoveragePercent(const QString& projectPath) const {
    if (!isOpen()) return 0;
    QSqlQuery qTotal(QSqlDatabase::database(m_connectionName));
    QString totalSql = QStringLiteral("SELECT id FROM artifacts WHERE type = 'requirement' AND status != 'Obsolete'");
    if (!projectPath.isEmpty()) {
        totalSql += QStringLiteral(" AND (project_path = ? OR project_path LIKE ?)");
    }
    qTotal.prepare(totalSql);
    if (!projectPath.isEmpty()) {
        qTotal.addBindValue(projectPath);
        qTotal.addBindValue(projectPath + QStringLiteral("/%"));
    }
    int total = 0;
    int covered = 0;
    if (qTotal.exec()) {
        while (qTotal.next()) {
            ++total;
            if (hasTestCoverage(qTotal.value(0).toString())) ++covered;
        }
    }
    return total > 0 ? (covered * 100) / total : 0;
}

MilestoneProgress SqliteIndex::milestoneProgress(const QString& milestoneId) const {
    MilestoneProgress p;
    if (!isOpen() || milestoneId.isEmpty()) return p;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT status FROM artifacts WHERE type = 'work_item' AND milestone_id = ?;"));
    q.addBindValue(milestoneId);
    if (q.exec()) {
        while (q.next()) {
            ++p.totalItems;
            const QString st = q.value(0).toString();
            if (st == QLatin1String("Resolved") || st == QLatin1String("Verified") || st == QLatin1String("Closed")) {
                ++p.completedItems;
            }
        }
    }
    return p;
}

} // namespace plm
