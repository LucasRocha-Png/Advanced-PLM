#include "core/index/SqliteIndex.h"
#include "core/service/WikiService.h"
#include "core/storage/RepositoryManager.h"
#include "core/storage/YamlSerializer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace plm {

struct SqliteIndex::ArtifactRow {
    QString id;
    QString projectPath;
    ArtifactType type = ArtifactType::WorkItem;
    QString subType;
    QString title;
    QString status;
    QString version;
    QString discipline;
    QString subsystem;
    QString severity;
    QString milestoneId;
    QString extraFlag;
    QString contentHash;
    QString filePath;
    QString updatedAt;
    QString priority;
    QString owner;
    QString searchText;
    QList<ArtifactLink> links;

    static ArtifactRow fromWorkItem(const QString& projPath, const WorkItem& w);
    static ArtifactRow fromRequirementSpec(const QString& projPath, const RequirementSpec& s);
    static ArtifactRow fromRequirement(const QString& projPath, const Requirement& req);
    static ArtifactRow fromTestSuite(const QString& projPath, const TestSuite& ts);
    static ArtifactRow fromTestCase(const QString& projPath, const TestCase& tc);
    static ArtifactRow fromTestPlan(const QString& projPath, const TestPlan& tp);
    static ArtifactRow fromTestBuild(const QString& projPath, const TestBuild& b);
    static ArtifactRow fromTestExecution(const QString& projPath, const TestExecution& ex);
    static ArtifactRow fromFmeaAnalysis(const QString& projPath, const FmeaAnalysis& fa);
    static ArtifactRow fromFmeaItem(const QString& projPath, const FmeaItem& fi);
    static ArtifactRow fromFmeaMitigation(const QString& projPath, const FmeaMitigation& fm);
    static ArtifactRow fromMilestone(const QString& projPath, const Milestone& ms);
    static ArtifactRow fromSprint(const QString& projPath, const Sprint& sp);
    static ArtifactRow fromBaseline(const QString& projPath, const Baseline& bl);
    static ArtifactRow fromWikiPage(const QString& projPath, const WikiPage& wp);

    void execPrepared(QSqlQuery& insertArtifactQ, QSqlQuery& insertLinkQ, QSqlQuery* insertFtsQ) const;
};

struct SqliteIndex::PreparedRebuildQueries {
    QSqlQuery insertArtifact;
    QSqlQuery insertLink;
    QSqlQuery insertFts;
    bool ftsEnabled = false;
};

namespace {

QString joinTypeFields(const QMap<QString, QString>& m) {
    QStringList vals;
    for (auto it = m.cbegin(); it != m.cend(); ++it) {
        if (!it.value().isEmpty()) vals.append(it.value());
    }
    return vals.join(QLatin1Char(' '));
}

QString joinComments(const QList<CommentEntry>& comments) {
    QStringList vals;
    vals.reserve(comments.size() * 2);
    for (const auto& c : comments) {
        if (!c.author.isEmpty()) vals.append(c.author);
        if (!c.body.isEmpty()) vals.append(c.body);
    }
    return vals.join(QLatin1Char(' '));
}

QString joinTestSteps(const QList<TestStep>& steps) {
    QStringList vals;
    vals.reserve(steps.size() * 3);
    for (const auto& s : steps) {
        if (!s.action.isEmpty()) vals.append(s.action);
        if (!s.testData.isEmpty()) vals.append(s.testData);
        if (!s.expectedResult.isEmpty()) vals.append(s.expectedResult);
    }
    return vals.join(QLatin1Char(' '));
}

QString joinStepResults(const QList<TestStepResult>& results) {
    QStringList vals;
    vals.reserve(results.size() * 3);
    for (const auto& r : results) {
        if (!r.actualResult.isEmpty()) vals.append(r.actualResult);
        if (!r.measuredValue.isEmpty()) vals.append(r.measuredValue);
        if (!r.notes.isEmpty()) vals.append(r.notes);
    }
    return vals.join(QLatin1Char(' '));
}

QString joinAcceptanceCriteria(const QList<AcceptanceCriterion>& list) {
    QStringList vals;
    vals.reserve(list.size());
    for (const auto& ac : list) {
        if (!ac.text.isEmpty()) vals.append(ac.text);
    }
    return vals.join(QLatin1Char(' '));
}

QString projPrefix(const QString& projPath) {
    return projPath.isEmpty() ? QString() : (projPath + QLatin1Char('/'));
}

QString effectiveUpdatedAt(const QString& updatedAt, const QString& createdAt) {
    return !updatedAt.isEmpty() ? updatedAt : createdAt;
}

const char* kArtifactInsertSql =
    "INSERT OR REPLACE INTO artifacts "
    "(id, project_path, type, sub_type, title, status, version, discipline, subsystem, "
    " severity, milestone_id, extra_flag, content_hash, file_path, updated_at, priority, owner, search_text) "
    "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

const char* kLinkInsertSql =
    "INSERT OR REPLACE INTO links "
    "(source_id, target_id, relation, recorded_version, recorded_hash, suspect_cleared_at, suspect_cleared_by, is_suspect) "
    "VALUES (?, ?, ?, ?, ?, ?, ?, 0);";

const char* kFtsInsertSql =
    "INSERT INTO artifacts_fts (id, title, search_text) VALUES (?, ?, ?);";

const char* kRefreshSuspectBaseSql =
    "UPDATE links "
    "SET is_suspect = CASE "
    "  WHEN relation != 'references' "
    "   AND EXISTS ( "
    "     SELECT 1 FROM artifacts t "
    "     WHERE t.id = links.target_id "
    "       AND NOT (COALESCE(t.title, '') = '' AND COALESCE(t.content_hash, '') = '') "
    "       AND ( "
    "         (COALESCE(links.recorded_version, '') != '' AND links.recorded_version != COALESCE(t.version, '')) "
    "         OR "
    "         (COALESCE(links.recorded_hash, '') != '' AND links.recorded_hash != COALESCE(t.content_hash, '')) "
    "       ) "
    "   ) "
    "  THEN 1 ELSE 0 END ";

const char* kSummarySelectCols =
    "SELECT id, project_path, type, sub_type, title, status, version, discipline, subsystem, "
    "       content_hash, file_path, COALESCE(updated_at,''), COALESCE(priority,''), COALESCE(owner,'') ";

const char* kLinkSelectSql =
    "SELECT l.source_id, COALESCE(s.project_path,''), COALESCE(s.title,''), COALESCE(s.type,'work_item'), "
    "       l.target_id, COALESCE(t.project_path,''), COALESCE(t.title,''), COALESCE(t.type,'work_item'), "
    "       l.relation, l.recorded_version, l.recorded_hash, "
    "       COALESCE(t.version,''), COALESCE(t.content_hash,''), "
    "       COALESCE(s.status,''), COALESCE(t.status,''), COALESCE(s.version,''), "
    "       COALESCE(l.suspect_cleared_at,''), COALESCE(l.suspect_cleared_by,'') "
    "FROM links l "
    "LEFT JOIN artifacts s ON s.id = l.source_id "
    "LEFT JOIN artifacts t ON t.id = l.target_id ";

IndexedArtifactSummary readSummaryRow(const QSqlQuery& q) {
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
    s.updatedAt = q.value(11).toString();
    s.priority = q.value(12).toString();
    s.owner = q.value(13).toString();
    return s;
}

IndexedLinkRecord readLinkRow(const QSqlQuery& q) {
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

QString buildFts5MatchExpr(const QString& rawQuery) {
    static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));
    static const QRegularExpression kHasAlnum(QStringLiteral("[\\p{L}\\p{N}]"));
    const QStringList tokens = rawQuery.trimmed().split(kWhitespace, Qt::SkipEmptyParts);
    QStringList clauses;
    clauses.reserve(tokens.size());
    for (QString tok : tokens) {
        if (!kHasAlnum.match(tok).hasMatch()) {
            continue;
        }
        tok.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        clauses.append(QStringLiteral("\"%1\"*").arg(tok));
    }
    return clauses.join(QStringLiteral(" AND "));
}

} // namespace

// ---------------------------------------------------------------------------
// ArtifactRow builders (shared by full rebuild and incremental upsert)
// ---------------------------------------------------------------------------
SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromWorkItem(const QString& projPath, const WorkItem& w) {
    ArtifactRow r;
    r.id = w.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::WorkItem;
    r.subType = w.workItemType;
    r.title = w.summary;
    r.status = w.status;
    r.version = w.version;
    r.discipline = w.discipline;
    r.subsystem = w.subsystem;
    r.severity = w.severity;
    r.milestoneId = w.milestoneId;
    r.extraFlag = w.sprint;
    r.contentHash = YamlSerializer::semanticHash(w);
    r.filePath = projPrefix(projPath) + QStringLiteral("tasks/%1.yaml").arg(w.id);
    r.updatedAt = effectiveUpdatedAt(w.updatedAt, w.createdAt);
    r.priority = w.priority;
    r.owner = w.owner;
    r.searchText = QStringList{
        w.id, w.summary, w.description, w.technicalNotes, w.stepsToReproduce,
        w.rootCause, w.correctiveAction, w.subsystem,
        w.businessCase, w.benefitHypothesis, w.deliverable,
        w.changeOrderKind, w.proposedSolution, w.affectedItems, w.ccbDecision, w.workaround,
        joinAcceptanceCriteria(w.acceptanceCriteria),
        joinComments(w.comments),
        w.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    r.links = w.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromRequirementSpec(const QString& projPath, const RequirementSpec& s) {
    ArtifactRow r;
    r.id = s.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::RequirementSpec;
    r.subType = s.docType;
    r.title = s.title;
    r.status = QStringLiteral("Active");
    r.version = s.version;
    r.discipline = QStringLiteral("System");
    r.contentHash = YamlSerializer::semanticHash(s);
    r.filePath = projPrefix(projPath) + QStringLiteral("requirements/specs/%1.yaml").arg(s.id);
    r.updatedAt = effectiveUpdatedAt(s.updatedAt, s.createdAt);
    r.owner = s.owner;
    r.searchText = QStringList{s.id, s.title, s.description, s.owner}.join(QLatin1Char(' '));
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromRequirement(const QString& projPath, const Requirement& req) {
    ArtifactRow r;
    r.id = req.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::Requirement;
    r.subType = req.reqType;
    r.title = req.title;
    r.status = req.status;
    r.version = req.version;
    r.discipline = req.discipline;
    r.subsystem = req.subsystem;
    r.severity = req.safetyLevel;
    r.extraFlag = req.priority;
    r.contentHash = YamlSerializer::semanticHash(req);
    r.filePath = projPrefix(projPath) + QStringLiteral("requirements/items/%1.yaml").arg(req.id);
    r.updatedAt = effectiveUpdatedAt(req.updatedAt, req.createdAt);
    r.priority = req.priority;
    r.owner = req.owner;
    r.searchText = QStringList{
        req.id, req.specLevel, req.title, req.statement, req.rationale, req.assumptions,
        req.sourceReference, joinTypeFields(req.typeFields),
        joinComments(req.comments), req.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    r.links = req.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromTestSuite(const QString& projPath, const TestSuite& ts) {
    ArtifactRow r;
    r.id = ts.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::TestSuite;
    r.title = ts.title;
    r.status = QStringLiteral("Active");
    r.version = ts.version;
    r.discipline = ts.discipline;
    r.contentHash = YamlSerializer::semanticHash(ts);
    r.filePath = projPrefix(projPath) + QStringLiteral("tests/suites/%1.yaml").arg(ts.id);
    r.updatedAt = effectiveUpdatedAt(ts.updatedAt, ts.createdAt);
    r.owner = ts.owner;
    r.searchText = QStringList{ts.id, ts.title, ts.scope, ts.owner}.join(QLatin1Char(' '));
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromTestCase(const QString& projPath, const TestCase& tc) {
    ArtifactRow r;
    r.id = tc.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::TestCase;
    r.subType = tc.testLevel;
    r.title = tc.title;
    r.status = tc.status;
    r.version = tc.version;
    r.discipline = tc.discipline;
    r.subsystem = tc.subsystem;
    r.severity = tc.importance;
    r.extraFlag = tc.executionType;
    r.contentHash = YamlSerializer::semanticHash(tc);
    r.filePath = projPrefix(projPath) + QStringLiteral("tests/cases/%1.yaml").arg(tc.id);
    r.updatedAt = effectiveUpdatedAt(tc.updatedAt, tc.createdAt);
    r.priority = tc.importance;
    r.owner = tc.owner;
    r.searchText = QStringList{
        tc.id, tc.title, tc.preconditions, tc.postconditions,
        tc.environmentalConditions, tc.testEquipment.join(QLatin1Char(' ')),
        joinTestSteps(tc.steps),
        joinTypeFields(tc.typeFields),
        tc.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    r.links = tc.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromTestPlan(const QString& projPath, const TestPlan& tp) {
    ArtifactRow r;
    r.id = tp.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::TestPlan;
    r.title = tp.title;
    r.status = QStringLiteral("Active");
    r.version = tp.version;
    r.discipline = QStringLiteral("System");
    r.milestoneId = tp.milestoneId;
    r.contentHash = YamlSerializer::semanticHash(tp);
    r.filePath = projPrefix(projPath) + QStringLiteral("tests/plans/%1.yaml").arg(tp.id);
    r.updatedAt = effectiveUpdatedAt(tp.updatedAt, tp.createdAt);
    r.owner = tp.owner;
    r.searchText = QStringList{tp.id, tp.title, tp.scope, tp.entryCriteria, tp.exitCriteria}.join(QLatin1Char(' '));
    r.links = tp.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromTestBuild(const QString& projPath, const TestBuild& b) {
    ArtifactRow r;
    r.id = b.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::TestBuild;
    r.subType = b.hardwareRev;
    r.title = b.name;
    r.status = b.status.isEmpty() ? QStringLiteral("Active") : b.status;
    r.version = QStringLiteral("1.0");
    r.extraFlag = b.firmwareRev;
    r.contentHash = YamlSerializer::semanticHash(b);
    r.filePath = projPrefix(projPath) + QStringLiteral("tests/builds/%1.yaml").arg(b.id);
    r.updatedAt = effectiveUpdatedAt(b.updatedAt, b.createdAt);
    r.searchText = QStringList{
        b.id, b.name, b.hardwareRev, b.firmwareRev, b.releaseDate, b.status,
        b.notes, b.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    r.links = b.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromTestExecution(const QString& projPath, const TestExecution& ex) {
    ArtifactRow r;
    r.id = ex.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::TestExecution;
    r.subType = ex.buildId;
    r.title = QStringLiteral("%1 (%2)").arg(ex.testCaseId, ex.overallStatus);
    r.status = ex.overallStatus;
    r.version = ex.version;
    r.extraFlag = ex.uutId;
    r.contentHash = YamlSerializer::semanticHash(ex);
    r.filePath = projPrefix(projPath) + QStringLiteral("tests/executions/%1.yaml").arg(ex.id);
    r.updatedAt = ex.executedAt;
    r.owner = ex.executedBy;
    r.searchText = QStringList{
        ex.id, ex.testCaseId, ex.uutId, ex.summaryNotes, joinStepResults(ex.stepResults)
    }.join(QLatin1Char(' '));
    r.links = ex.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromFmeaAnalysis(const QString& projPath, const FmeaAnalysis& fa) {
    ArtifactRow r;
    r.id = fa.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::FmeaAnalysis;
    r.subType = fa.fmeaType;
    r.title = fa.title;
    r.status = fa.status;
    r.version = fa.revision;
    r.discipline = fa.discipline;
    r.subsystem = fa.subsystem;
    r.extraFlag = fa.standard;
    r.contentHash = YamlSerializer::semanticHash(fa);
    r.filePath = projPrefix(projPath) + QStringLiteral("fmea/analyses/%1.yaml").arg(fa.id);
    r.updatedAt = effectiveUpdatedAt(fa.updatedAt, fa.createdAt);
    r.searchText = QStringList{fa.id, fa.title, fa.subsystem, fa.scopeBoundaries}.join(QLatin1Char(' '));
    r.links = fa.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromFmeaItem(const QString& projPath, const FmeaItem& fi) {
    ArtifactRow r;
    r.id = fi.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::FmeaItem;
    r.subType = fi.effectiveActionPriority();
    r.title = QStringLiteral("%1 — %2").arg(fi.itemComponent, fi.failureMode);
    r.status = fi.riskStatus;
    r.version = fi.version;
    r.severity = fi.classification;
    r.extraFlag = fi.isHighRiskOpen() ? QStringLiteral("unmitigated") : QStringLiteral("mitigated");
    r.contentHash = YamlSerializer::semanticHash(fi);
    r.filePath = projPrefix(projPath) + QStringLiteral("fmea/items/%1.yaml").arg(fi.id);
    r.updatedAt = effectiveUpdatedAt(fi.updatedAt, fi.createdAt);
    r.priority = fi.effectiveActionPriority();
    r.owner = QString();
    r.searchText = QStringList{
        fi.id, fi.fmeaType, fi.itemComponent, fi.functionDesc, fi.failureMode,
        fi.effectLocal, fi.effectSystem, fi.effectEndUser,
        fi.failureCause, fi.failureMechanism,
        fi.preventionControls, fi.detectionControls,
        fi.riskStatus, fi.residualRiskNotes,
        joinTypeFields(fi.typeFields),
        joinComments(fi.comments),
        fi.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    r.links = fi.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromFmeaMitigation(const QString& projPath, const FmeaMitigation& m) {
    ArtifactRow r;
    r.id = m.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::FmeaMitigation;
    r.subType = m.mitigationType;
    r.title = m.title;
    r.status = m.status;
    r.version = m.version;
    r.owner = m.owner;
    r.extraFlag = m.controlStrategy;
    r.contentHash = YamlSerializer::semanticHash(m);
    r.filePath = projPrefix(projPath) + QStringLiteral("fmea/mitigations/%1.yaml").arg(m.id);
    r.updatedAt = effectiveUpdatedAt(m.updatedAt, m.createdAt);
    r.searchText = QStringList{
        m.id, m.title, m.mitigationType, m.controlStrategy,
        m.recommendedAction, m.owner, m.status,
        m.actionsTaken, m.verificationNotes,
        joinComments(m.comments),
        m.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    r.links = m.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromMilestone(const QString& projPath, const Milestone& ms) {
    ArtifactRow r;
    r.id = ms.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::Milestone;
    r.subType = ms.gateCode;
    r.title = ms.title;
    r.status = ms.status;
    r.version = QStringLiteral("1.0");
    r.milestoneId = ms.id;
    r.contentHash = YamlSerializer::semanticHashString(YamlSerializer::toYaml(ms));
    r.filePath = projPrefix(projPath) + QStringLiteral("milestones/%1.yaml").arg(ms.id);
    r.updatedAt = effectiveUpdatedAt(ms.updatedAt, ms.createdAt);
    r.owner = ms.owner;
    r.searchText = QStringList{
        ms.id, ms.title, ms.gateCode, ms.milestoneType, ms.owner, ms.description, ms.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromSprint(const QString& projPath, const Sprint& sp) {
    ArtifactRow r;
    r.id = sp.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::Sprint;
    r.subType = sp.phaseId;
    r.title = sp.name;
    r.status = sp.status.isEmpty() ? QStringLiteral("Planned") : sp.status;
    r.version = QStringLiteral("1.0");
    r.milestoneId = sp.milestoneId;
    r.extraFlag = QStringLiteral("%1..%2").arg(sp.startDate, sp.endDate);
    r.contentHash = YamlSerializer::semanticHash(sp);
    r.filePath = projPrefix(projPath) + QStringLiteral("sprints/%1.yaml").arg(sp.id);
    r.updatedAt = effectiveUpdatedAt(sp.updatedAt, sp.createdAt);
    r.searchText = QStringList{
        sp.id, sp.name, sp.goal, sp.status, sp.startDate, sp.endDate,
        sp.tags.join(QLatin1Char(' '))
    }.join(QLatin1Char(' '));
    r.links = sp.links;
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromBaseline(const QString& projPath, const Baseline& bl) {
    ArtifactRow r;
    r.id = bl.id;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::Baseline;
    r.subType = bl.phaseId;
    r.title = bl.name;
    r.status = QStringLiteral("Frozen");
    r.version = QStringLiteral("1.0");
    r.milestoneId = bl.milestoneId;
    r.extraFlag = QString::number(bl.entries.size());
    r.contentHash = YamlSerializer::semanticHashString(YamlSerializer::toYaml(bl));
    r.filePath = projPrefix(projPath) + QStringLiteral("baselines/%1.yaml").arg(bl.id);
    r.updatedAt = bl.createdAt;
    r.owner = bl.createdBy;
    r.searchText = QStringList{
        bl.id, bl.name, bl.description, bl.createdBy, bl.phaseId, bl.milestoneId
    }.join(QLatin1Char(' '));
    return r;
}

SqliteIndex::ArtifactRow SqliteIndex::ArtifactRow::fromWikiPage(const QString& projPath, const WikiPage& wp) {
    const QString relPath = QDir::cleanPath(wp.relativePath);
    const QString localId = wp.id.isEmpty() ? QStringLiteral("WIKI:%1").arg(relPath) : wp.id;
    const QString wikiId = projPath.isEmpty() ? localId : QStringLiteral("%1/%2").arg(projPath, localId);
    const QString title = wp.title.isEmpty()
        ? WikiPage::extractTitle(wp.content, QFileInfo(relPath).completeBaseName())
        : wp.title;

    ArtifactRow r;
    r.id = wikiId;
    r.projectPath = projPath.isEmpty() ? QStringLiteral("") : projPath;
    r.type = ArtifactType::WikiPage;
    r.subType = QStringLiteral("Markdown");
    r.title = title;
    r.status = QStringLiteral("Active");
    r.version = QStringLiteral("1.0");
    r.contentHash = YamlSerializer::semanticHashString(wp.content);
    r.filePath = projPrefix(projPath) + QStringLiteral("wiki/%1").arg(relPath);
    r.updatedAt = wp.updatedAt;
    r.searchText = QStringList{wikiId, title, relPath, wp.content}.join(QLatin1Char(' '));

    for (const QString& refId : WikiService::extractReferencedIds(wp.content)) {
        ArtifactLink l;
        l.targetId = refId;
        l.relation = QStringLiteral("references");
        r.links.append(l);
    }
    return r;
}

void SqliteIndex::ArtifactRow::execPrepared(QSqlQuery& insertArtifactQ,
                                            QSqlQuery& insertLinkQ,
                                            QSqlQuery* insertFtsQ) const {
    const QString lowerSearch = searchText.toLower();
    insertArtifactQ.bindValue(0, id);
    insertArtifactQ.bindValue(1, projectPath);
    insertArtifactQ.bindValue(2, artifactTypeToString(type));
    insertArtifactQ.bindValue(3, subType);
    insertArtifactQ.bindValue(4, title);
    insertArtifactQ.bindValue(5, status);
    insertArtifactQ.bindValue(6, version);
    insertArtifactQ.bindValue(7, discipline);
    insertArtifactQ.bindValue(8, subsystem);
    insertArtifactQ.bindValue(9, severity);
    insertArtifactQ.bindValue(10, milestoneId);
    insertArtifactQ.bindValue(11, extraFlag);
    insertArtifactQ.bindValue(12, contentHash);
    insertArtifactQ.bindValue(13, filePath);
    insertArtifactQ.bindValue(14, updatedAt);
    insertArtifactQ.bindValue(15, priority);
    insertArtifactQ.bindValue(16, owner);
    insertArtifactQ.bindValue(17, lowerSearch);
    if (!insertArtifactQ.exec()) {
        qWarning("SqliteIndex insertArtifact failed: %s", qPrintable(insertArtifactQ.lastError().text()));
    }

    if (insertFtsQ) {
        insertFtsQ->bindValue(0, id);
        insertFtsQ->bindValue(1, title);
        insertFtsQ->bindValue(2, lowerSearch);
        if (!insertFtsQ->exec()) {
            qWarning("SqliteIndex insertFts failed: %s", qPrintable(insertFtsQ->lastError().text()));
        }
    }

    for (const auto& l : links) {
        insertLinkQ.bindValue(0, id);
        insertLinkQ.bindValue(1, l.targetId);
        insertLinkQ.bindValue(2, l.relation);
        insertLinkQ.bindValue(3, l.targetVersion);
        insertLinkQ.bindValue(4, l.targetHash);
        insertLinkQ.bindValue(5, l.suspectClearedAt);
        insertLinkQ.bindValue(6, l.suspectClearedBy);
        if (!insertLinkQ.exec()) {
            qWarning("SqliteIndex insertLinks failed: %s", qPrintable(insertLinkQ.lastError().text()));
        }
    }
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------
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
    m_ftsAvailable = false;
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
            "  updated_at TEXT,"
            "  priority TEXT,"
            "  owner TEXT,"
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
            "  is_suspect INTEGER NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (source_id, target_id, relation)"
            ");")
    };
    for (const QString& s : stmts) {
        if (!q.exec(s)) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }

    // Migrate pre-existing artifacts table if lacking updated_at, priority, or owner
    QStringList artifactCols;
    if (q.exec(QStringLiteral("PRAGMA table_info(artifacts);"))) {
        while (q.next()) artifactCols.append(q.value(1).toString());
    }
    if (!artifactCols.contains(QStringLiteral("updated_at"))) {
        if (!q.exec(QStringLiteral("ALTER TABLE artifacts ADD COLUMN updated_at TEXT;"))) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }
    if (!artifactCols.contains(QStringLiteral("priority"))) {
        if (!q.exec(QStringLiteral("ALTER TABLE artifacts ADD COLUMN priority TEXT;"))) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }
    if (!artifactCols.contains(QStringLiteral("owner"))) {
        if (!q.exec(QStringLiteral("ALTER TABLE artifacts ADD COLUMN owner TEXT;"))) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }

    // Migrate pre-existing links table if lacking suspect_cleared_* or is_suspect
    QStringList linkCols;
    if (q.exec(QStringLiteral("PRAGMA table_info(links);"))) {
        while (q.next()) linkCols.append(q.value(1).toString());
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
    if (!linkCols.contains(QStringLiteral("is_suspect"))) {
        if (!q.exec(QStringLiteral("ALTER TABLE links ADD COLUMN is_suspect INTEGER NOT NULL DEFAULT 0;"))) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }

    const QStringList idxStmts = {
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_links_target ON links(target_id);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_links_suspect ON links(is_suspect);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_artifacts_project ON artifacts(project_path);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_artifacts_type ON artifacts(type);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_artifacts_updated ON artifacts(updated_at DESC);")
    };
    for (const QString& s : idxStmts) {
        if (!q.exec(s)) {
            if (errorOut) *errorOut = q.lastError().text();
            return false;
        }
    }

    // FTS5 virtual table with graceful fallback if SQLite was built without FTS5
    QSqlQuery ftsQ(db);
    m_ftsAvailable = ftsQ.exec(QStringLiteral(
        "CREATE VIRTUAL TABLE IF NOT EXISTS artifacts_fts USING fts5("
        "  id, title, search_text, tokenize='unicode61'"
        ");"));

    return true;
}

// ---------------------------------------------------------------------------
// Full Rebuild (prepared statements reused across all loops)
// ---------------------------------------------------------------------------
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
    if (m_ftsAvailable) {
        if (!q.exec(QStringLiteral("DELETE FROM artifacts_fts;"))) {
            m_ftsAvailable = false;
        }
    }

    PreparedRebuildQueries pq{QSqlQuery(db), QSqlQuery(db), QSqlQuery(db), m_ftsAvailable};
    if (!pq.insertArtifact.prepare(QString::fromLatin1(kArtifactInsertSql)) ||
        !pq.insertLink.prepare(QString::fromLatin1(kLinkInsertSql))) {
        if (errorOut) *errorOut = pq.insertArtifact.lastError().text();
        db.rollback();
        return false;
    }
    if (pq.ftsEnabled && !pq.insertFts.prepare(QString::fromLatin1(kFtsInsertSql))) {
        pq.ftsEnabled = false;
        m_ftsAvailable = false;
    }

    indexProjectRecursive(repo, rootNode, pq);

    // Compute is_suspect across all links once all target artifacts are populated
    if (!q.exec(QString::fromLatin1(kRefreshSuspectBaseSql) + QLatin1Char(';'))) {
        if (errorOut) *errorOut = q.lastError().text();
        db.rollback();
        return false;
    }

    if (!db.commit()) {
        if (errorOut) *errorOut = db.lastError().text();
        db.rollback();
        return false;
    }
    return true;
}

void SqliteIndex::indexProjectRecursive(const RepositoryManager& repo,
                                        const ProjectNode& node,
                                        PreparedRebuildQueries& pq) {
    const QString projPath = node.rawConfig.relativePath;
    QSqlQuery* ftsPtr = pq.ftsEnabled ? &pq.insertFts : nullptr;

    for (const auto& w : repo.loadWorkItems(projPath)) {
        ArtifactRow::fromWorkItem(projPath, w).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& s : repo.loadRequirementSpecs(projPath)) {
        ArtifactRow::fromRequirementSpec(projPath, s).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& r : repo.loadRequirements(projPath)) {
        ArtifactRow::fromRequirement(projPath, r).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& ts : repo.loadTestSuites(projPath)) {
        ArtifactRow::fromTestSuite(projPath, ts).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& tc : repo.loadTestCases(projPath)) {
        ArtifactRow::fromTestCase(projPath, tc).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& tp : repo.loadTestPlans(projPath)) {
        ArtifactRow::fromTestPlan(projPath, tp).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& tb : repo.loadTestBuilds(projPath)) {
        ArtifactRow::fromTestBuild(projPath, tb).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& ex : repo.loadTestExecutions(projPath)) {
        ArtifactRow::fromTestExecution(projPath, ex).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& fa : repo.loadFmeaAnalyses(projPath)) {
        ArtifactRow::fromFmeaAnalysis(projPath, fa).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& fi : repo.loadFmeaItems(projPath)) {
        ArtifactRow::fromFmeaItem(projPath, fi).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& fm : repo.loadFmeaMitigations(projPath)) {
        ArtifactRow::fromFmeaMitigation(projPath, fm).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& ms : repo.loadMilestones(projPath)) {
        ArtifactRow::fromMilestone(projPath, ms).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& sp : repo.loadSprints(projPath)) {
        ArtifactRow::fromSprint(projPath, sp).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& bl : repo.loadBaselines(projPath)) {
        ArtifactRow::fromBaseline(projPath, bl).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }
    for (const auto& wp : repo.loadWikiPages(projPath)) {
        ArtifactRow::fromWikiPage(projPath, wp).execPrepared(pq.insertArtifact, pq.insertLink, ftsPtr);
    }

    for (const auto& sub : node.subprojects) {
        indexProjectRecursive(repo, sub, pq);
    }
}

// ---------------------------------------------------------------------------
// Incremental Upserts & Removals
// ---------------------------------------------------------------------------
bool SqliteIndex::upsertArtifactRow(const ArtifactRow& row) {
    if (!isOpen() || row.id.isEmpty()) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    db.transaction();

    QSqlQuery insertArtifactQ(db);
    QSqlQuery insertLinkQ(db);
    QSqlQuery insertFtsQ(db);
    if (!insertArtifactQ.prepare(QString::fromLatin1(kArtifactInsertSql)) ||
        !insertLinkQ.prepare(QString::fromLatin1(kLinkInsertSql))) {
        db.rollback();
        return false;
    }

    if (m_ftsAvailable) {
        QSqlQuery delFts(db);
        delFts.prepare(QStringLiteral("DELETE FROM artifacts_fts WHERE id = ?;"));
        delFts.bindValue(0, row.id);
        delFts.exec();
        if (!insertFtsQ.prepare(QString::fromLatin1(kFtsInsertSql))) {
            m_ftsAvailable = false;
        }
    }

    // Remove previous outgoing links for this source before re-inserting
    {
        QSqlQuery delLinks(db);
        delLinks.prepare(QStringLiteral("DELETE FROM links WHERE source_id = ?;"));
        delLinks.bindValue(0, row.id);
        if (!delLinks.exec()) {
            db.rollback();
            return false;
        }
    }

    row.execPrepared(insertArtifactQ, insertLinkQ, m_ftsAvailable ? &insertFtsQ : nullptr);

    // Refresh is_suspect for both outgoing links (source_id = row.id) and incoming links (target_id = row.id)
    {
        QSqlQuery updSus(db);
        updSus.prepare(QString::fromLatin1(kRefreshSuspectBaseSql) +
                       QStringLiteral("WHERE source_id = ? OR target_id = ?;"));
        updSus.bindValue(0, row.id);
        updSus.bindValue(1, row.id);
        if (!updSus.exec()) {
            db.rollback();
            return false;
        }
    }

    if (!db.commit()) {
        db.rollback();
        return false;
    }
    return true;
}

bool SqliteIndex::upsertWorkItem(const QString& projectPath, const WorkItem& item) {
    return upsertArtifactRow(ArtifactRow::fromWorkItem(projectPath, item));
}

bool SqliteIndex::upsertRequirementSpec(const QString& projectPath, const RequirementSpec& spec) {
    return upsertArtifactRow(ArtifactRow::fromRequirementSpec(projectPath, spec));
}

bool SqliteIndex::upsertRequirement(const QString& projectPath, const Requirement& req) {
    return upsertArtifactRow(ArtifactRow::fromRequirement(projectPath, req));
}

bool SqliteIndex::upsertTestSuite(const QString& projectPath, const TestSuite& suite) {
    return upsertArtifactRow(ArtifactRow::fromTestSuite(projectPath, suite));
}

bool SqliteIndex::upsertTestCase(const QString& projectPath, const TestCase& tc) {
    return upsertArtifactRow(ArtifactRow::fromTestCase(projectPath, tc));
}

bool SqliteIndex::upsertTestPlan(const QString& projectPath, const TestPlan& plan) {
    return upsertArtifactRow(ArtifactRow::fromTestPlan(projectPath, plan));
}

bool SqliteIndex::upsertTestBuild(const QString& projectPath, const TestBuild& build) {
    return upsertArtifactRow(ArtifactRow::fromTestBuild(projectPath, build));
}

bool SqliteIndex::upsertTestExecution(const QString& projectPath, const TestExecution& exec) {
    return upsertArtifactRow(ArtifactRow::fromTestExecution(projectPath, exec));
}

bool SqliteIndex::upsertFmeaAnalysis(const QString& projectPath, const FmeaAnalysis& analysis) {
    return upsertArtifactRow(ArtifactRow::fromFmeaAnalysis(projectPath, analysis));
}

bool SqliteIndex::upsertFmeaItem(const QString& projectPath, const FmeaItem& item) {
    return upsertArtifactRow(ArtifactRow::fromFmeaItem(projectPath, item));
}

bool SqliteIndex::upsertFmeaMitigation(const QString& projectPath, const FmeaMitigation& item) {
    return upsertArtifactRow(ArtifactRow::fromFmeaMitigation(projectPath, item));
}

bool SqliteIndex::upsertMilestone(const QString& projectPath, const Milestone& ms) {
    return upsertArtifactRow(ArtifactRow::fromMilestone(projectPath, ms));
}

bool SqliteIndex::upsertSprint(const QString& projectPath, const Sprint& sp) {
    return upsertArtifactRow(ArtifactRow::fromSprint(projectPath, sp));
}

bool SqliteIndex::upsertBaseline(const QString& projectPath, const Baseline& bl) {
    return upsertArtifactRow(ArtifactRow::fromBaseline(projectPath, bl));
}

bool SqliteIndex::upsertWikiPage(const QString& projectPath, const WikiPage& page) {
    return upsertArtifactRow(ArtifactRow::fromWikiPage(projectPath, page));
}

bool SqliteIndex::removeArtifact(const QString& id) {
    if (!isOpen() || id.isEmpty()) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    db.transaction();

    QSqlQuery q(db);
    q.prepare(QStringLiteral("DELETE FROM artifacts WHERE id = ?;"));
    q.bindValue(0, id);
    if (!q.exec()) {
        db.rollback();
        return false;
    }

    if (m_ftsAvailable) {
        QSqlQuery delFts(db);
        delFts.prepare(QStringLiteral("DELETE FROM artifacts_fts WHERE id = ?;"));
        delFts.bindValue(0, id);
        delFts.exec();
    }

    QSqlQuery delLinks(db);
    delLinks.prepare(QStringLiteral("DELETE FROM links WHERE source_id = ?;"));
    delLinks.bindValue(0, id);
    if (!delLinks.exec()) {
        db.rollback();
        return false;
    }

    // Incoming links pointing to the deleted artifact are now broken (not suspect)
    QSqlQuery updInc(db);
    updInc.prepare(QStringLiteral("UPDATE links SET is_suspect = 0 WHERE target_id = ?;"));
    updInc.bindValue(0, id);
    if (!updInc.exec()) {
        db.rollback();
        return false;
    }

    if (!db.commit()) {
        db.rollback();
        return false;
    }
    return true;
}

bool SqliteIndex::refreshSuspectLinksForTarget(const QString& targetId) {
    if (!isOpen() || targetId.isEmpty()) return false;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QString::fromLatin1(kRefreshSuspectBaseSql) + QStringLiteral("WHERE target_id = ?;"));
    q.bindValue(0, targetId);
    return q.exec();
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------
std::optional<IndexedArtifactSummary> SqliteIndex::findArtifact(const QString& id) const {
    if (!isOpen()) return std::nullopt;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QString::fromLatin1(kSummarySelectCols) + QStringLiteral("FROM artifacts WHERE id = ?;"));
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
        q.prepare(QString::fromLatin1(kSummarySelectCols) + QStringLiteral("FROM artifacts ORDER BY id;"));
    } else {
        q.prepare(QString::fromLatin1(kSummarySelectCols) + QStringLiteral("FROM artifacts WHERE project_path = ? ORDER BY id;"));
        q.addBindValue(projectPathFilter);
    }
    if (q.exec()) {
        while (q.next()) out.append(readSummaryRow(q));
    }
    return out;
}

QSet<QString> SqliteIndex::allArtifactIds() const {
    QSet<QString> ids;
    if (!isOpen()) return ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral("SELECT id FROM artifacts;"))) {
        while (q.next()) ids.insert(q.value(0).toString());
    }
    return ids;
}

QList<IndexedArtifactSummary> SqliteIndex::searchArtifacts(const QString& query, int limit) const {
    QList<IndexedArtifactSummary> out;
    if (!isOpen()) return out;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    const QString trimmed = query.trimmed();

    if (trimmed.isEmpty()) {
        QSqlQuery q(db);
        q.prepare(QString::fromLatin1(kSummarySelectCols) + QStringLiteral("FROM artifacts ORDER BY id LIMIT ?;"));
        q.addBindValue(limit);
        if (q.exec()) {
            while (q.next()) out.append(readSummaryRow(q));
        }
        return out;
    }

    if (m_ftsAvailable) {
        const QString ftsExpr = buildFts5MatchExpr(trimmed);
        if (!ftsExpr.isEmpty()) {
            QSqlQuery q(db);
            q.prepare(QStringLiteral(
                "SELECT a.id, a.project_path, a.type, a.sub_type, a.title, a.status, a.version, "
                "       a.discipline, a.subsystem, a.content_hash, a.file_path, COALESCE(a.updated_at,''), "
                "       COALESCE(a.priority,''), COALESCE(a.owner,'') "
                "FROM artifacts_fts f "
                "JOIN artifacts a ON a.id = f.id "
                "WHERE artifacts_fts MATCH ? "
                "ORDER BY bm25(artifacts_fts, 1.5, 2.0, 1.0), a.id "
                "LIMIT ?;"));
            q.addBindValue(ftsExpr);
            q.addBindValue(limit);
            if (q.exec()) {
                while (q.next()) out.append(readSummaryRow(q));
                if (!out.isEmpty()) {
                    return out;
                }
            }
        }
    }

    // Fallback: LIKE search (handles FTS5 unavailability and mid-word substrings)
    QSqlQuery q(db);
    const QString pat = QStringLiteral("%%1%").arg(trimmed.toLower());
    q.prepare(QString::fromLatin1(kSummarySelectCols) + QStringLiteral(
        "FROM artifacts WHERE search_text LIKE ? OR lower(id) LIKE ? OR lower(title) LIKE ? ORDER BY id LIMIT ?;"));
    q.addBindValue(pat);
    q.addBindValue(pat);
    q.addBindValue(pat);
    q.addBindValue(limit);
    if (q.exec()) {
        while (q.next()) out.append(readSummaryRow(q));
    }
    return out;
}

QList<IndexedArtifactSummary> SqliteIndex::recentActivity(int limit, const QString& projectPathPrefix) const {
    QList<IndexedArtifactSummary> out;
    if (!isOpen() || limit <= 0) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (projectPathPrefix.isEmpty()) {
        q.prepare(QString::fromLatin1(kSummarySelectCols) + QStringLiteral(
            "FROM artifacts "
            "WHERE COALESCE(updated_at, '') != '' "
            "ORDER BY updated_at DESC, id ASC "
            "LIMIT ?;"));
        q.addBindValue(limit);
    } else {
        q.prepare(QString::fromLatin1(kSummarySelectCols) + QStringLiteral(
            "FROM artifacts "
            "WHERE COALESCE(updated_at, '') != '' "
            "  AND (project_path = ? OR project_path LIKE ?) "
            "ORDER BY updated_at DESC, id ASC "
            "LIMIT ?;"));
        q.addBindValue(projectPathPrefix);
        q.addBindValue(projectPathPrefix + QStringLiteral("/%"));
        q.addBindValue(limit);
    }
    if (q.exec()) {
        while (q.next()) out.append(readSummaryRow(q));
    }
    return out;
}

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
    q.prepare(QString::fromLatin1(kLinkSelectSql) +
              QStringLiteral("WHERE l.is_suspect = 1 ORDER BY l.source_id, l.target_id;"));
    if (q.exec()) {
        while (q.next()) {
            const auto rec = readLinkRow(q);
            if (rec.suspect) out.append(rec);
        }
    }
    return out;
}

int SqliteIndex::totalSuspectLinkCount() const {
    if (!isOpen()) return 0;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM links WHERE is_suspect = 1;")) && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

bool SqliteIndex::hasTestCoverage(const QString& requirementId) const {
    if (!isOpen()) return false;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT EXISTS("
        "  SELECT 1 FROM links l "
        "  JOIN artifacts s ON s.id = l.source_id "
        "  WHERE l.target_id = ? AND s.type = 'test_case' AND l.relation = 'verifies' "
        "  UNION ALL "
        "  SELECT 1 FROM links l "
        "  JOIN artifacts t ON t.id = l.target_id "
        "  WHERE l.source_id = ? AND t.type = 'test_case' AND l.relation = 'verified_by'"
        ");"));
    q.addBindValue(requirementId);
    q.addBindValue(requirementId);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

QList<IndexedArtifactSummary> SqliteIndex::wikiBacklinks(const QString& targetArtifactId) const {
    QList<IndexedArtifactSummary> out;
    if (!isOpen() || targetArtifactId.isEmpty()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT DISTINCT a.id, a.project_path, a.type, a.sub_type, a.title, a.status, a.version, "
        "       a.discipline, a.subsystem, a.content_hash, a.file_path, COALESCE(a.updated_at,''), "
        "       COALESCE(a.priority,''), COALESCE(a.owner,'') "
        "FROM links l "
        "JOIN artifacts a ON a.id = l.source_id "
        "WHERE l.target_id = ? AND a.type = 'wiki_page' "
        "ORDER BY a.id;"));
    q.addBindValue(targetArtifactId);
    if (q.exec()) {
        while (q.next()) out.append(readSummaryRow(q));
    }
    return out;
}

QList<IndexedArtifactSummary> SqliteIndex::wikiOutgoingArtifacts(const QString& wikiArtifactId) const {
    QList<IndexedArtifactSummary> out;
    if (!isOpen() || wikiArtifactId.isEmpty()) return out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT DISTINCT t.id, t.project_path, t.type, t.sub_type, t.title, t.status, t.version, "
        "       t.discipline, t.subsystem, t.content_hash, t.file_path, COALESCE(t.updated_at,''), "
        "       COALESCE(t.priority,''), COALESCE(t.owner,'') "
        "FROM links l "
        "JOIN artifacts t ON t.id = l.target_id "
        "WHERE l.source_id = ? "
        "ORDER BY t.id;"));
    q.addBindValue(wikiArtifactId);
    if (q.exec()) {
        while (q.next()) out.append(readSummaryRow(q));
    }
    return out;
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
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    QString sql = QStringLiteral(
        "SELECT COUNT(*), "
        "  COALESCE(SUM(CASE WHEN EXISTS ("
        "    SELECT 1 FROM links l "
        "    JOIN artifacts tc ON tc.id = l.source_id "
        "    WHERE l.target_id = r.id AND tc.type = 'test_case' AND l.relation = 'verifies'"
        "  ) OR EXISTS ("
        "    SELECT 1 FROM links l "
        "    JOIN artifacts tc ON tc.id = l.target_id "
        "    WHERE l.source_id = r.id AND tc.type = 'test_case' AND l.relation = 'verified_by'"
        "  ) THEN 1 ELSE 0 END), 0) "
        "FROM artifacts r "
        "WHERE r.type = 'requirement' AND r.status != 'Obsolete'");
    if (!projectPath.isEmpty()) {
        sql += QStringLiteral(" AND (r.project_path = ? OR r.project_path LIKE ?)");
    }
    q.prepare(sql);
    if (!projectPath.isEmpty()) {
        q.addBindValue(projectPath);
        q.addBindValue(projectPath + QStringLiteral("/%"));
    }
    if (q.exec() && q.next()) {
        const int total = q.value(0).toInt();
        const int covered = q.value(1).toInt();
        return total > 0 ? (covered * 100) / total : 0;
    }
    return 0;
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
