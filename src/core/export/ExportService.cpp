#include "core/export/ExportService.h"

#include "core/service/LifecycleService.h"
#include "core/service/WorkspaceService.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QMap>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QSaveFile>
#include <QSet>
#include <QTextDocument>

#include <algorithm>

namespace plm {

namespace {

QString csvRow(const QStringList& fields, QChar sep) {
    QStringList escaped;
    escaped.reserve(fields.size());
    for (const QString& f : fields) {
        escaped.append(ExportService::escapeCsvField(f, sep));
    }
    return escaped.join(sep) + QLatin1Char('\n');
}

QString mdEsc(QString s) {
    s.replace(QLatin1Char('|'), QStringLiteral("\\|"));
    s.replace(QLatin1Char('\r'), QString());
    s.replace(QLatin1Char('\n'), QStringLiteral(" "));
    return s.trimmed();
}

QString htmlEsc(const QString& s) {
    return s.toHtmlEscaped();
}

QString htmlMultiline(const QString& s) {
    QString escaped = s.toHtmlEscaped();
    escaped.replace(QStringLiteral("\r\n"), QStringLiteral("<br/>"));
    escaped.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
    return escaped;
}

QString formatLinksSummary(const QList<ArtifactLink>& links) {
    QStringList parts;
    parts.reserve(links.size());
    for (const auto& l : links) {
        if (l.targetId.isEmpty()) continue;
        if (l.relation.isEmpty()) {
            parts.append(l.targetId);
        } else {
            parts.append(QStringLiteral("%1:%2").arg(l.relation, l.targetId));
        }
    }
    return parts.join(QStringLiteral("; "));
}

QString formatCombinedLinkedIds(const QString& artifactId,
                                const QList<ArtifactLink>& directLinks,
                                const WorkspaceService& ws) {
    QStringList out;
    QSet<QString> seen;
    for (const auto& l : directLinks) {
        if (l.targetId.isEmpty()) continue;
        const QString token = QStringLiteral("%1 -> %2").arg(l.relation, l.targetId);
        if (!seen.contains(token)) {
            seen.insert(token);
            out.append(token);
        }
    }
    for (const auto& inc : ws.index().incomingLinks(artifactId)) {
        if (inc.sourceId.isEmpty()) continue;
        const QString token = QStringLiteral("%1 <- %2").arg(inc.relation, inc.sourceId);
        if (!seen.contains(token)) {
            seen.insert(token);
            out.append(token);
        }
    }
    return out.join(QStringLiteral(", "));
}

QString formatLinkedMitigationsSummary(const QList<FmeaMitigation>& mitigations) {
    QStringList parts;
    parts.reserve(mitigations.size());
    for (const auto& m : mitigations) {
        if (m.id.isEmpty()) continue;
        const QString owner = m.owner.trimmed();
        if (!owner.isEmpty()) {
            parts.append(QStringLiteral("%1 [%2, %3]").arg(m.id, m.status, owner));
        } else {
            parts.append(QStringLiteral("%1 [%2]").arg(m.id, m.status));
        }
    }
    return parts.join(QStringLiteral("; "));
}

QString formatLinkedFailureModesSummary(const QList<FmeaItem>& items) {
    QStringList parts;
    parts.reserve(items.size());
    for (const auto& f : items) {
        if (f.id.isEmpty()) continue;
        if (!f.itemComponent.isEmpty() && !f.failureMode.isEmpty()) {
            parts.append(QStringLiteral("%1 (%2 — %3)").arg(f.id, f.itemComponent, f.failureMode));
        } else if (!f.failureMode.isEmpty()) {
            parts.append(QStringLiteral("%1 (%2)").arg(f.id, f.failureMode));
        } else {
            parts.append(f.id);
        }
    }
    return parts.join(QStringLiteral("; "));
}

QString badgeClassForStatus(const QString& status) {
    const QString s = status.toLower();
    if (s == QLatin1String("pass") || s == QLatin1String("approved") ||
        s == QLatin1String("verified") || s == QLatin1String("completed") ||
        s == QLatin1String("mitigated") || s == QLatin1String("accepted") ||
        s == QLatin1String("closed") || s == QLatin1String("low") ||
        s == QLatin1String("met") || s == QLatin1String("added")) {
        return QStringLiteral("badge-ok");
    }
    if (s == QLatin1String("fail") || s == QLatin1String("rejected") ||
        s == QLatin1String("high") || s == QLatin1String("removed") ||
        s == QLatin1String("not met") || s == QLatin1String("blocker") ||
        s == QLatin1String("critical")) {
        return QStringLiteral("badge-err");
    }
    if (s == QLatin1String("blocked") || s == QLatin1String("conditionalpass") ||
        s == QLatin1String("inreview") || s == QLatin1String("inprogress") ||
        s == QLatin1String("mitigating") ||
        s == QLatin1String("medium") || s == QLatin1String("modified") ||
        s == QLatin1String("must")) {
        return QStringLiteral("badge-warn");
    }
    return QStringLiteral("badge-neutral");
}

QString htmlBadge(const QString& text) {
    if (text.isEmpty()) return QStringLiteral("—");
    return QStringLiteral("<span class=\"badge %1\">%2</span>")
        .arg(badgeClassForStatus(text), htmlEsc(text));
}

QString wrapHtmlDocument(const QString& title,
                         const QString& subtitle,
                         const QString& bodyHtml) {
    const QString generatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    return QStringLiteral(
        "<!DOCTYPE html>\n"
        "<html lang=\"en\">\n"
        "<head>\n"
        "<meta charset=\"utf-8\"/>\n"
        "<title>%1</title>\n"
        "<style>\n"
        "@page { size: A4; margin: 14mm; }\n"
        "body { font-family: 'Segoe UI', 'Helvetica Neue', Arial, sans-serif; font-size: 9.5pt; "
        "line-height: 1.45; color: #1e293b; background: #ffffff; margin: 0; padding: 16px 20px; }\n"
        ".doc-header { border-bottom: 2px solid #1e3a5f; padding-bottom: 10px; margin-bottom: 18px; }\n"
        ".doc-title { font-size: 18pt; font-weight: 700; color: #0f172a; margin: 0 0 4px 0; }\n"
        ".doc-subtitle { font-size: 9.5pt; color: #475569; margin: 0; }\n"
        "h2 { font-size: 13pt; color: #1e3a5f; border-bottom: 1px solid #cbd5e1; "
        "padding-bottom: 4px; margin-top: 22px; margin-bottom: 10px; page-break-after: avoid; }\n"
        "h3 { font-size: 11pt; color: #0f172a; margin-top: 16px; margin-bottom: 6px; page-break-after: avoid; }\n"
        "h4 { font-size: 10pt; color: #1e293b; margin-top: 12px; margin-bottom: 4px; page-break-after: avoid; }\n"
        "p { margin: 4px 0 8px 0; }\n"
        "table { width: 100%; border-collapse: collapse; margin: 10px 0 16px 0; font-size: 8.5pt; }\n"
        "th, td { border: 1px solid #cbd5e1; padding: 5px 7px; text-align: left; vertical-align: top; }\n"
        "th { background-color: #f1f5f9; color: #0f172a; font-weight: 600; }\n"
        "tr:nth-child(even) td { background-color: #f8fafc; }\n"
        ".meta-table td.label { width: 180px; font-weight: 600; background-color: #f8fafc; color: #334155; }\n"
        ".kpi-table td { text-align: center; background-color: #f8fafc; }\n"
        ".kpi-value { font-size: 14pt; font-weight: 700; color: #0f172a; display: block; }\n"
        ".kpi-label { font-size: 8pt; color: #475569; }\n"
        ".req-card { border: 1px solid #cbd5e1; border-left: 3px solid #1e3a5f; "
        "padding: 8px 10px; margin: 8px 0 12px 0; background: #ffffff; page-break-inside: avoid; }\n"
        ".req-meta { font-size: 8.2pt; color: #475569; margin: 4px 0 6px 0; }\n"
        ".req-field { margin: 3px 0; }\n"
        ".callout-warn { border: 1px solid #f59e0b; border-left: 4px solid #b45309; "
        "background: #fffbeb; padding: 8px 12px; margin: 10px 0; }\n"
        ".badge { display: inline-block; padding: 1px 6px; border-radius: 3px; font-size: 8pt; font-weight: 600; }\n"
        ".badge-ok { background: #dcfce7; color: #166534; }\n"
        ".badge-warn { background: #fef3c7; color: #92400e; }\n"
        ".badge-err { background: #fee2e2; color: #991b1b; }\n"
        ".badge-neutral { background: #f1f5f9; color: #334155; }\n"
        ".mono { font-family: 'Consolas', 'DejaVu Sans Mono', monospace; font-size: 8.2pt; }\n"
        ".footer { margin-top: 24px; padding-top: 8px; border-top: 1px solid #cbd5e1; "
        "font-size: 8pt; color: #64748b; }\n"
        "@media print { body { padding: 0; } tr, .req-card { page-break-inside: avoid; } }\n"
        "</style>\n"
        "</head>\n"
        "<body>\n"
        "<div class=\"doc-header\">\n"
        "  <h1 class=\"doc-title\">%1</h1>\n"
        "  <p class=\"doc-subtitle\">%2</p>\n"
        "</div>\n"
        "%3\n"
        "<div class=\"footer\">Generated by Advanced-PLM on %4 UTC</div>\n"
        "</body>\n"
        "</html>\n"
    ).arg(htmlEsc(title), htmlEsc(subtitle), bodyHtml, htmlEsc(generatedAt));
}

struct NumberedRequirement {
    QString number;
    int depth = 0;
    Requirement req;
};

QList<NumberedRequirement> buildNumberedHierarchy(const QList<Requirement>& items) {
    QHash<QString, Requirement> byId;
    byId.reserve(items.size());
    for (const auto& r : items) {
        byId.insert(r.id, r);
    }

    QHash<QString, QList<Requirement>> childrenByParent;
    QList<Requirement> roots;

    for (const auto& r : items) {
        if (r.parentReqId.isEmpty() || !byId.contains(r.parentReqId) || r.parentReqId == r.id) {
            roots.append(r);
        } else {
            childrenByParent[r.parentReqId].append(r);
        }
    }

    auto sortList = [](QList<Requirement>& list) {
        std::sort(list.begin(), list.end(), [](const Requirement& a, const Requirement& b) {
            if (a.id != b.id) return a.id < b.id;
            return a.title < b.title;
        });
    };

    sortList(roots);
    for (auto it = childrenByParent.begin(); it != childrenByParent.end(); ++it) {
        sortList(it.value());
    }

    QList<NumberedRequirement> out;
    out.reserve(items.size());
    QSet<QString> visited;

    auto walk = [&](const auto& self, const QList<Requirement>& siblings, const QString& prefix, int depth) -> void {
        int seq = 0;
        for (const auto& r : siblings) {
            if (visited.contains(r.id)) continue;
            visited.insert(r.id);
            ++seq;
            const QString num = prefix.isEmpty()
                ? QString::number(seq)
                : QStringLiteral("%1.%2").arg(prefix).arg(seq);
            out.append({num, depth, r});
            if (childrenByParent.contains(r.id)) {
                self(self, childrenByParent.value(r.id), num, depth + 1);
            }
        }
    };

    walk(walk, roots, QString(), 0);

    // Append any cycle orphans defensively so no requirement is ever silently dropped
    QList<Requirement> remaining;
    for (const auto& r : items) {
        if (!visited.contains(r.id)) remaining.append(r);
    }
    if (!remaining.isEmpty()) {
        sortList(remaining);
        int seq = roots.size();
        for (const auto& r : remaining) {
            ++seq;
            out.append({QString::number(seq), 0, r});
        }
    }

    return out;
}

QString formatThreshold(const AcceptanceThreshold& t) {
    QStringList parts;
    if (!t.target.trimmed().isEmpty()) parts.append(t.target.trimmed());
    if (!t.tolerance.trimmed().isEmpty()) parts.append(QStringLiteral("+/- %1").arg(t.tolerance.trimmed()));
    if (!t.unit.trimmed().isEmpty()) parts.append(t.unit.trimmed());
    return parts.join(QLatin1Char(' '));
}

struct LatestExecInfo {
    TestExecution exec;
    int count = 0;
    bool hasExec = false;
};

QHash<QString, LatestExecInfo> buildLatestExecutionsByCase(const QList<TestExecution>& executions) {
    QHash<QString, LatestExecInfo> map;
    for (const auto& ex : executions) {
        auto& entry = map[ex.testCaseId];
        ++entry.count;
        if (!entry.hasExec || ex.executedAt >= entry.exec.executedAt) {
            entry.exec = ex;
            entry.hasExec = true;
        }
    }
    return map;
}

std::optional<LifecyclePhase> findPhaseForBaseline(const WorkspaceService& ws, const Baseline& baseline) {
    if (baseline.phaseId.isEmpty()) {
        return std::nullopt;
    }
    auto searchIn = [&](const QString& projPath) -> std::optional<LifecyclePhase> {
        for (const auto& ph : ws.repo().loadLifecyclePhases(projPath)) {
            if (ph.id == baseline.phaseId) {
                return ph;
            }
        }
        return std::nullopt;
    };

    if (auto ph = searchIn(baseline.projectPath)) {
        return ph;
    }
    if (!baseline.projectPath.isEmpty()) {
        if (auto ph = searchIn(QString())) {
            return ph;
        }
    }
    return std::nullopt;
}

} // namespace

// ===========================================================================
// RFC 4180 CSV Escaping
// ===========================================================================
QString ExportService::escapeCsvField(const QString& value, QChar sep) {
    const bool needsQuote = value.contains(sep) ||
                            value.contains(QLatin1Char('"')) ||
                            value.contains(QLatin1Char('\n')) ||
                            value.contains(QLatin1Char('\r'));
    if (!needsQuote) {
        return value;
    }
    QString out = value;
    out.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + out + QLatin1Char('"');
}

// ===========================================================================
// CSV / TSV Exporters
// ===========================================================================
QString ExportService::exportRequirementsCsv(const WorkspaceService& ws,
                                             const QString& projectPath,
                                             bool includeSubprojects,
                                             QChar sep) {
    QString out;
    out += csvRow({
        QStringLiteral("ID"),
        QStringLiteral("Project"),
        QStringLiteral("Spec ID"),
        QStringLiteral("Spec Level"),
        QStringLiteral("Parent ID"),
        QStringLiteral("Kind"),
        QStringLiteral("Title"),
        QStringLiteral("Status"),
        QStringLiteral("Type"),
        QStringLiteral("Priority"),
        QStringLiteral("Risk Level"),
        QStringLiteral("Safety Level"),
        QStringLiteral("Discipline"),
        QStringLiteral("Subsystem"),
        QStringLiteral("Version"),
        QStringLiteral("Baseline"),
        QStringLiteral("Owner"),
        QStringLiteral("Approver"),
        QStringLiteral("Verification Methods"),
        QStringLiteral("Target"),
        QStringLiteral("Tolerance"),
        QStringLiteral("Unit"),
        QStringLiteral("Statement"),
        QStringLiteral("Rationale"),
        QStringLiteral("Tags"),
        QStringLiteral("Links"),
        QStringLiteral("Updated At")
    }, sep);

    auto reqs = ws.collectRequirements(projectPath, includeSubprojects);
    std::sort(reqs.begin(), reqs.end(), [](const Requirement& a, const Requirement& b) {
        if (a.specId != b.specId) return a.specId < b.specId;
        return a.id < b.id;
    });

    for (const auto& r : reqs) {
        out += csvRow({
            r.id,
            r.projectPath,
            r.specId,
            r.specLevel,
            r.parentReqId,
            r.itemKind,
            r.title,
            r.status,
            r.reqType,
            r.priority,
            r.riskLevel,
            r.safetyLevel,
            r.discipline,
            r.subsystem,
            r.version,
            r.baseline,
            r.owner,
            r.approver,
            r.verificationMethods.join(QStringLiteral("; ")),
            r.acceptanceThreshold.target,
            r.acceptanceThreshold.tolerance,
            r.acceptanceThreshold.unit,
            r.statement,
            r.rationale,
            r.tags.join(QStringLiteral("; ")),
            formatLinksSummary(r.links),
            r.updatedAt
        }, sep);
    }
    return out;
}

QString ExportService::exportWorkItemsCsv(const WorkspaceService& ws,
                                          const QString& projectPath,
                                          bool includeSubprojects,
                                          QChar sep) {
    QString out;
    out += csvRow({
        QStringLiteral("ID"),
        QStringLiteral("Project"),
        QStringLiteral("Type"),
        QStringLiteral("Summary"),
        QStringLiteral("Status"),
        QStringLiteral("Resolution"),
        QStringLiteral("Priority"),
        QStringLiteral("Severity"),
        QStringLiteral("Discipline"),
        QStringLiteral("Subsystem"),
        QStringLiteral("PI"),
        QStringLiteral("Sprint"),
        QStringLiteral("Milestone"),
        QStringLiteral("Phase"),
        QStringLiteral("Story Points"),
        QStringLiteral("WSJF"),
        QStringLiteral("Owner"),
        QStringLiteral("Estimated Hours"),
        QStringLiteral("Spent Hours"),
        QStringLiteral("Remaining Hours"),
        QStringLiteral("Percent Complete"),
        QStringLiteral("Start Date"),
        QStringLiteral("Due Date"),
        QStringLiteral("Version"),
        QStringLiteral("Parent ID"),
        QStringLiteral("Tags"),
        QStringLiteral("Links"),
        QStringLiteral("Updated At")
    }, sep);

    auto items = ws.collectWorkItems(projectPath, includeSubprojects);
    std::sort(items.begin(), items.end(), [](const WorkItem& a, const WorkItem& b) {
        return a.id < b.id;
    });

    for (const auto& w : items) {
        out += csvRow({
            w.id,
            w.projectPath,
            w.workItemType,
            w.summary,
            w.status,
            w.resolution,
            w.priority,
            w.severity,
            w.discipline,
            w.subsystem,
            w.pi,
            w.sprint,
            w.milestoneId,
            w.phaseId,
            QString::number(w.storyPoints),
            QString::number(w.wsjf.value(), 'f', 2),
            w.owner,
            QString::number(w.estimatedHours, 'f', 2),
            QString::number(w.spentHours, 'f', 2),
            QString::number(w.remainingHours, 'f', 2),
            QString::number(w.percentComplete),
            w.startDate,
            w.dueDate,
            w.version,
            w.parentId,
            w.tags.join(QStringLiteral("; ")),
            formatLinksSummary(w.links),
            w.updatedAt
        }, sep);
    }
    return out;
}

QString ExportService::exportFmeaCsv(const WorkspaceService& ws,
                                     const QString& projectPath,
                                     bool includeSubprojects,
                                     QChar sep) {
    QString out;
    out += csvRow({
        QStringLiteral("ID"),
        QStringLiteral("Project"),
        QStringLiteral("Analysis ID"),
        QStringLiteral("FMEA Type"),
        QStringLiteral("Component"),
        QStringLiteral("Function"),
        QStringLiteral("Requirement Ref"),
        QStringLiteral("Failure Mode"),
        QStringLiteral("Local Effect"),
        QStringLiteral("System Effect"),
        QStringLiteral("End User Effect"),
        QStringLiteral("Classification"),
        QStringLiteral("Severity"),
        QStringLiteral("Failure Cause"),
        QStringLiteral("Failure Mechanism"),
        QStringLiteral("Prevention Controls"),
        QStringLiteral("Occurrence"),
        QStringLiteral("Detection Controls"),
        QStringLiteral("Detection"),
        QStringLiteral("RPN"),
        QStringLiteral("Action Priority"),
        QStringLiteral("Risk Status"),
        QStringLiteral("Residual Risk Notes"),
        QStringLiteral("Post Severity"),
        QStringLiteral("Post Occurrence"),
        QStringLiteral("Post Detection"),
        QStringLiteral("Post RPN"),
        QStringLiteral("Post Action Priority"),
        QStringLiteral("Effective Action Priority"),
        QStringLiteral("Linked Mitigations"),
        QStringLiteral("Tags"),
        QStringLiteral("Links")
    }, sep);

    auto items = ws.collectFmeaItems(projectPath, includeSubprojects);
    std::sort(items.begin(), items.end(), [](const FmeaItem& a, const FmeaItem& b) {
        if (a.analysisId != b.analysisId) return a.analysisId < b.analysisId;
        return a.id < b.id;
    });

    for (const auto& f : items) {
        const auto linkedMits = ws.mitigationsForFmeaItem(f.id);
        out += csvRow({
            f.id,
            f.projectPath,
            f.analysisId,
            f.fmeaType,
            f.itemComponent,
            f.functionDesc,
            f.requirementRef,
            f.failureMode,
            f.effectLocal,
            f.effectSystem,
            f.effectEndUser,
            f.classification,
            QString::number(f.severity),
            f.failureCause,
            f.failureMechanism,
            f.preventionControls,
            QString::number(f.occurrence),
            f.detectionControls,
            QString::number(f.detection),
            QString::number(f.rpn()),
            f.actionPriority(),
            f.riskStatus,
            f.residualRiskNotes,
            f.hasPostEvaluation() ? QString::number(f.postSeverity) : QString(),
            f.hasPostEvaluation() ? QString::number(f.postOccurrence) : QString(),
            f.hasPostEvaluation() ? QString::number(f.postDetection) : QString(),
            f.hasPostEvaluation() ? QString::number(f.postRpn()) : QString(),
            f.postActionPriority(),
            f.effectiveActionPriority(),
            formatLinkedMitigationsSummary(linkedMits),
            f.tags.join(QStringLiteral("; ")),
            formatLinksSummary(f.links)
        }, sep);
    }
    return out;
}

QString ExportService::exportFmeaMitigationsCsv(const WorkspaceService& ws,
                                                const QString& projectPath,
                                                bool includeSubprojects,
                                                QChar sep) {
    QString out;
    out += csvRow({
        QStringLiteral("ID"),
        QStringLiteral("Project"),
        QStringLiteral("Version"),
        QStringLiteral("Title"),
        QStringLiteral("Mitigation Type"),
        QStringLiteral("Control Strategy"),
        QStringLiteral("Status"),
        QStringLiteral("Owner"),
        QStringLiteral("Target Date"),
        QStringLiteral("Completion Date"),
        QStringLiteral("Recommended Action"),
        QStringLiteral("Actions Taken"),
        QStringLiteral("Verification Notes"),
        QStringLiteral("Mitigated Failure Modes"),
        QStringLiteral("Tags"),
        QStringLiteral("Links"),
        QStringLiteral("Created At"),
        QStringLiteral("Updated At")
    }, sep);

    auto mitigations = ws.collectFmeaMitigations(projectPath, includeSubprojects);
    std::sort(mitigations.begin(), mitigations.end(), [](const FmeaMitigation& a, const FmeaMitigation& b) {
        return a.id < b.id;
    });

    for (const auto& m : mitigations) {
        const auto linkedItems = ws.fmeaItemsForMitigation(m.id);
        out += csvRow({
            m.id,
            m.projectPath,
            m.version,
            m.title,
            m.mitigationType,
            m.controlStrategy,
            m.status,
            m.owner,
            m.targetDate,
            m.completionDate,
            m.recommendedAction,
            m.actionsTaken,
            m.verificationNotes,
            formatLinkedFailureModesSummary(linkedItems),
            m.tags.join(QStringLiteral("; ")),
            formatLinksSummary(m.links),
            m.createdAt,
            m.updatedAt
        }, sep);
    }
    return out;
}

QString ExportService::exportTestsCsv(const WorkspaceService& ws,
                                      const QString& projectPath,
                                      bool includeSubprojects,
                                      QChar sep) {
    QString out;
    out += csvRow({
        QStringLiteral("ID"),
        QStringLiteral("Project"),
        QStringLiteral("Suite ID"),
        QStringLiteral("Title"),
        QStringLiteral("Status"),
        QStringLiteral("Importance"),
        QStringLiteral("Test Level"),
        QStringLiteral("Execution Type"),
        QStringLiteral("Discipline"),
        QStringLiteral("Subsystem"),
        QStringLiteral("Owner"),
        QStringLiteral("Version"),
        QStringLiteral("Steps Count"),
        QStringLiteral("Est Duration (min)"),
        QStringLiteral("Latest Execution Status"),
        QStringLiteral("Latest Build"),
        QStringLiteral("Latest Executed By"),
        QStringLiteral("Latest Executed At"),
        QStringLiteral("Execution Count"),
        QStringLiteral("Tags"),
        QStringLiteral("Links")
    }, sep);

    auto cases = ws.collectTestCases(projectPath, includeSubprojects);
    std::sort(cases.begin(), cases.end(), [](const TestCase& a, const TestCase& b) {
        if (a.suiteId != b.suiteId) return a.suiteId < b.suiteId;
        return a.id < b.id;
    });

    const auto execs = ws.collectTestExecutions(projectPath, includeSubprojects);
    const auto latestByCase = buildLatestExecutionsByCase(execs);

    for (const auto& tc : cases) {
        const auto info = latestByCase.value(tc.id);
        out += csvRow({
            tc.id,
            tc.projectPath,
            tc.suiteId,
            tc.title,
            tc.status,
            tc.importance,
            tc.testLevel,
            tc.executionType,
            tc.discipline,
            tc.subsystem,
            tc.owner,
            tc.version,
            QString::number(tc.steps.size()),
            QString::number(tc.estimatedDurationMin),
            info.hasExec ? info.exec.overallStatus : QStringLiteral("NotRun"),
            info.hasExec ? info.exec.buildId : QString(),
            info.hasExec ? info.exec.executedBy : QString(),
            info.hasExec ? info.exec.executedAt : QString(),
            QString::number(info.count),
            tc.tags.join(QStringLiteral("; ")),
            formatLinksSummary(tc.links)
        }, sep);
    }
    return out;
}

QString ExportService::exportTraceabilityMatrixCsv(const WorkspaceService& ws,
                                                   const QString& projectPath,
                                                   bool includeSubprojects,
                                                   QChar sep) {
    QString out;
    out += csvRow({
        QStringLiteral("Source ID"),
        QStringLiteral("Source Type"),
        QStringLiteral("Source Project"),
        QStringLiteral("Source Title"),
        QStringLiteral("Source Status"),
        QStringLiteral("Source Version"),
        QStringLiteral("Relation"),
        QStringLiteral("Target ID"),
        QStringLiteral("Target Type"),
        QStringLiteral("Target Project"),
        QStringLiteral("Target Title"),
        QStringLiteral("Target Status"),
        QStringLiteral("Recorded Version"),
        QStringLiteral("Current Target Version"),
        QStringLiteral("Suspect"),
        QStringLiteral("Broken"),
        QStringLiteral("Suspect Cleared By"),
        QStringLiteral("Suspect Cleared At")
    }, sep);

    const QStringList allowedList = ws.collectProjectAndSubprojectPaths(projectPath, includeSubprojects);
    const QSet<QString> allowedProjects(allowedList.begin(), allowedList.end());
    const bool filterByProject = !(projectPath.isEmpty() && includeSubprojects);

    const auto links = ws.allLinks();
    for (const auto& l : links) {
        if (filterByProject &&
            !allowedProjects.contains(l.sourceProject) &&
            !allowedProjects.contains(l.targetProject)) {
            continue;
        }
        out += csvRow({
            l.sourceId,
            artifactTypeToString(l.sourceType),
            l.sourceProject,
            l.sourceTitle,
            l.sourceStatus,
            l.sourceVersion,
            l.relation,
            l.targetId,
            artifactTypeToString(l.targetType),
            l.targetProject,
            l.targetTitle,
            l.targetStatus,
            l.recordedVersion,
            l.currentTargetVersion,
            l.suspect ? QStringLiteral("Yes") : QStringLiteral("No"),
            l.broken ? QStringLiteral("Yes") : QStringLiteral("No"),
            l.suspectClearedBy,
            l.suspectClearedAt
        }, sep);
    }
    return out;
}

// ===========================================================================
// Rich Markdown & HTML: Requirement Specifications
// ===========================================================================
QString ExportService::exportRequirementSpecMarkdown(const WorkspaceService& ws,
                                                     const QString& projectPath,
                                                     bool includeSubprojects,
                                                     const QString& specId) {
    auto specs = ws.collectRequirementSpecs(projectPath, includeSubprojects);
    auto allReqs = ws.collectRequirements(projectPath, includeSubprojects);

    if (!specId.isEmpty()) {
        specs.erase(std::remove_if(specs.begin(), specs.end(), [&](const RequirementSpec& s) {
            return s.id != specId;
        }), specs.end());
        allReqs.erase(std::remove_if(allReqs.begin(), allReqs.end(), [&](const Requirement& r) {
            return r.specId != specId;
        }), allReqs.end());
    }

    std::sort(specs.begin(), specs.end(), [](const RequirementSpec& a, const RequirementSpec& b) {
        return a.id < b.id;
    });

    QHash<QString, QList<Requirement>> reqsBySpec;
    QSet<QString> knownSpecIds;
    for (const auto& s : specs) knownSpecIds.insert(s.id);

    QList<Requirement> unassignedReqs;
    int reqCount = 0;
    int headingCount = 0;
    int approvedCount = 0;
    for (const auto& r : allReqs) {
        if (r.itemKind.compare(QLatin1String("Heading"), Qt::CaseInsensitive) == 0) {
            ++headingCount;
        } else {
            ++reqCount;
            if (r.status == QLatin1String("Approved") ||
                r.status == QLatin1String("Implemented") ||
                r.status == QLatin1String("Verified")) {
                ++approvedCount;
            }
        }
        if (knownSpecIds.contains(r.specId)) {
            reqsBySpec[r.specId].append(r);
        } else {
            unassignedReqs.append(r);
        }
    }

    const QString projLabel = ws.projectDisplayLabel(projectPath);
    QString md;
    if (!specId.isEmpty() && !specs.isEmpty()) {
        md += QStringLiteral("# Requirement Specification: %1 — %2\n\n").arg(specs.first().id, specs.first().title);
    } else {
        md += QStringLiteral("# Requirement Specifications — %1\n\n").arg(projLabel);
    }

    md += QStringLiteral("- **Project Scope:** %1%2\n")
              .arg(projLabel, includeSubprojects ? QStringLiteral(" (including subprojects)") : QString());
    md += QStringLiteral("- **Specifications:** %1 | **Requirements:** %2 | **Section Headings:** %3 | **Approved/Verified:** %4\n\n")
              .arg(specs.size()).arg(reqCount).arg(headingCount).arg(approvedCount);

    auto emitRequirementList = [&](const QList<Requirement>& list) {
        const auto numbered = buildNumberedHierarchy(list);
        for (const auto& nr : numbered) {
            const auto& r = nr.req;
            const bool isHeading = (r.itemKind.compare(QLatin1String("Heading"), Qt::CaseInsensitive) == 0);
            const int mdLevel = std::clamp(3 + nr.depth, 3, 6);
            const QString hashes(mdLevel, QLatin1Char('#'));

            if (isHeading) {
                md += QStringLiteral("%1 %2 %3\n\n").arg(hashes, nr.number, r.title);
                if (!r.statement.trimmed().isEmpty()) {
                    md += r.statement.trimmed() + QStringLiteral("\n\n");
                }
                continue;
            }

            md += QStringLiteral("%1 %2 [%3] %4\n\n").arg(hashes, nr.number, r.id, r.title);
            md += QStringLiteral("| Status | Importance | Type | Spec Level | Verification | Safety Level | Version | Owner |\n");
            md += QStringLiteral("|--------|------------|------|------------|--------------|--------------|---------|-------|\n");
            md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | v%7 | %8 |\n\n")
                      .arg(mdEsc(r.status),
                           mdEsc(r.priority),
                           mdEsc(r.reqType),
                           mdEsc(r.specLevel.isEmpty() ? QStringLiteral("—") : r.specLevel),
                           mdEsc(r.verificationMethods.join(QStringLiteral(", "))),
                           mdEsc(r.safetyLevel),
                           mdEsc(r.version),
                           mdEsc(r.owner.isEmpty() ? QStringLiteral("—") : r.owner));

            if (!r.statement.trimmed().isEmpty()) {
                md += QStringLiteral("**Statement:** %1\n\n").arg(r.statement.trimmed());
            }
            if (!r.rationale.trimmed().isEmpty()) {
                md += QStringLiteral("**Rationale:** %1\n\n").arg(r.rationale.trimmed());
            }
            const QString thresholdStr = formatThreshold(r.acceptanceThreshold);
            if (!thresholdStr.isEmpty()) {
                md += QStringLiteral("**Acceptance Threshold:** %1\n\n").arg(thresholdStr);
            }
            if (!r.assumptions.trimmed().isEmpty()) {
                md += QStringLiteral("**Assumptions:** %1\n\n").arg(r.assumptions.trimmed());
            }
            if (!r.sourceReference.trimmed().isEmpty()) {
                md += QStringLiteral("**Source Reference:** %1\n\n").arg(r.sourceReference.trimmed());
            }
            const QString linked = formatCombinedLinkedIds(r.id, r.links, ws);
            if (!linked.isEmpty()) {
                md += QStringLiteral("**Linked Artifacts:** %1\n\n").arg(linked);
            }
        }
    };

    for (const auto& s : specs) {
        md += QStringLiteral("## %1 — %2 (%3, v%4)\n\n")
                  .arg(s.id, s.title, s.docType, s.version);
        if (!s.owner.isEmpty()) {
            md += QStringLiteral("- **Owner:** %1\n").arg(s.owner);
        }
        if (!s.description.trimmed().isEmpty()) {
            md += QStringLiteral("- **Description:** %1\n").arg(s.description.trimmed());
        }
        md += QLatin1Char('\n');
        emitRequirementList(reqsBySpec.value(s.id));
    }

    if (!unassignedReqs.isEmpty()) {
        md += QStringLiteral("## Unassigned Requirements\n\n");
        emitRequirementList(unassignedReqs);
    }

    return md;
}

QString ExportService::exportRequirementSpecHtml(const WorkspaceService& ws,
                                                 const QString& projectPath,
                                                 bool includeSubprojects,
                                                 const QString& specId) {
    auto specs = ws.collectRequirementSpecs(projectPath, includeSubprojects);
    auto allReqs = ws.collectRequirements(projectPath, includeSubprojects);

    if (!specId.isEmpty()) {
        specs.erase(std::remove_if(specs.begin(), specs.end(), [&](const RequirementSpec& s) {
            return s.id != specId;
        }), specs.end());
        allReqs.erase(std::remove_if(allReqs.begin(), allReqs.end(), [&](const Requirement& r) {
            return r.specId != specId;
        }), allReqs.end());
    }

    std::sort(specs.begin(), specs.end(), [](const RequirementSpec& a, const RequirementSpec& b) {
        return a.id < b.id;
    });

    QHash<QString, QList<Requirement>> reqsBySpec;
    QSet<QString> knownSpecIds;
    for (const auto& s : specs) knownSpecIds.insert(s.id);

    QList<Requirement> unassignedReqs;
    int reqCount = 0;
    int headingCount = 0;
    int approvedCount = 0;
    for (const auto& r : allReqs) {
        if (r.itemKind.compare(QLatin1String("Heading"), Qt::CaseInsensitive) == 0) {
            ++headingCount;
        } else {
            ++reqCount;
            if (r.status == QLatin1String("Approved") ||
                r.status == QLatin1String("Implemented") ||
                r.status == QLatin1String("Verified")) {
                ++approvedCount;
            }
        }
        if (knownSpecIds.contains(r.specId)) {
            reqsBySpec[r.specId].append(r);
        } else {
            unassignedReqs.append(r);
        }
    }

    const QString projLabel = ws.projectDisplayLabel(projectPath);
    const QString docTitle = (!specId.isEmpty() && !specs.isEmpty())
        ? QStringLiteral("Requirement Specification: %1 — %2").arg(specs.first().id, specs.first().title)
        : QStringLiteral("Requirement Specifications — %1").arg(projLabel);
    const QString subtitle = QStringLiteral("Project Scope: %1%2")
        .arg(projLabel, includeSubprojects ? QStringLiteral(" (including subprojects)") : QString());

    QString body;
    body += QStringLiteral(
        "<table class=\"kpi-table\"><tr>"
        "<td><span class=\"kpi-value\">%1</span><span class=\"kpi-label\">Specifications</span></td>"
        "<td><span class=\"kpi-value\">%2</span><span class=\"kpi-label\">Requirements</span></td>"
        "<td><span class=\"kpi-value\">%3</span><span class=\"kpi-label\">Section Headings</span></td>"
        "<td><span class=\"kpi-value\">%4</span><span class=\"kpi-label\">Approved / Verified</span></td>"
        "</tr></table>\n")
        .arg(specs.size()).arg(reqCount).arg(headingCount).arg(approvedCount);

    auto emitRequirementListHtml = [&](const QList<Requirement>& list) {
        const auto numbered = buildNumberedHierarchy(list);
        for (const auto& nr : numbered) {
            const auto& r = nr.req;
            const bool isHeading = (r.itemKind.compare(QLatin1String("Heading"), Qt::CaseInsensitive) == 0);

            if (isHeading) {
                const QString tag = (nr.depth == 0) ? QStringLiteral("h3") : QStringLiteral("h4");
                body += QStringLiteral("<%1>%2 %3</%1>\n")
                            .arg(tag, htmlEsc(nr.number), htmlEsc(r.title));
                if (!r.statement.trimmed().isEmpty()) {
                    body += QStringLiteral("<p>%1</p>\n").arg(htmlMultiline(r.statement.trimmed()));
                }
                continue;
            }

            const int indentPx = std::min(nr.depth * 14, 56);
            body += QStringLiteral("<div class=\"req-card\" style=\"margin-left:%1px;\">\n").arg(indentPx);
            body += QStringLiteral("  <div><strong>%1</strong> <span class=\"mono\">[%2]</span> <strong>%3</strong> %4</div>\n")
                        .arg(htmlEsc(nr.number), htmlEsc(r.id), htmlEsc(r.title), htmlBadge(r.status));
            body += QStringLiteral("  <div class=\"req-meta\">Importance: %1 | Type: %2 | Spec Level: %3 | Verification: %4 | Safety: %5 | Version: v%6 | Owner: %7</div>\n")
                        .arg(htmlBadge(r.priority),
                             htmlEsc(r.reqType),
                             htmlEsc(r.specLevel.isEmpty() ? QStringLiteral("—") : r.specLevel),
                             htmlEsc(r.verificationMethods.join(QStringLiteral(", "))),
                             htmlEsc(r.safetyLevel),
                             htmlEsc(r.version),
                             htmlEsc(r.owner.isEmpty() ? QStringLiteral("—") : r.owner));
            if (!r.statement.trimmed().isEmpty()) {
                body += QStringLiteral("  <div class=\"req-field\"><strong>Statement:</strong> %1</div>\n")
                            .arg(htmlMultiline(r.statement.trimmed()));
            }
            if (!r.rationale.trimmed().isEmpty()) {
                body += QStringLiteral("  <div class=\"req-field\"><strong>Rationale:</strong> %1</div>\n")
                            .arg(htmlMultiline(r.rationale.trimmed()));
            }
            const QString thresholdStr = formatThreshold(r.acceptanceThreshold);
            if (!thresholdStr.isEmpty()) {
                body += QStringLiteral("  <div class=\"req-field\"><strong>Acceptance Threshold:</strong> %1</div>\n")
                            .arg(htmlEsc(thresholdStr));
            }
            if (!r.assumptions.trimmed().isEmpty()) {
                body += QStringLiteral("  <div class=\"req-field\"><strong>Assumptions:</strong> %1</div>\n")
                            .arg(htmlMultiline(r.assumptions.trimmed()));
            }
            const QString linked = formatCombinedLinkedIds(r.id, r.links, ws);
            if (!linked.isEmpty()) {
                body += QStringLiteral("  <div class=\"req-field\"><strong>Linked Artifacts:</strong> <span class=\"mono\">%1</span></div>\n")
                            .arg(htmlEsc(linked));
            }
            body += QStringLiteral("</div>\n");
        }
    };

    for (const auto& s : specs) {
        body += QStringLiteral("<h2>%1 — %2 (%3, v%4)</h2>\n")
                    .arg(htmlEsc(s.id), htmlEsc(s.title), htmlEsc(s.docType), htmlEsc(s.version));
        if (!s.owner.isEmpty() || !s.description.trimmed().isEmpty()) {
            body += QStringLiteral("<table class=\"meta-table\">");
            if (!s.owner.isEmpty()) {
                body += QStringLiteral("<tr><td class=\"label\">Owner</td><td>%1</td></tr>").arg(htmlEsc(s.owner));
            }
            if (!s.description.trimmed().isEmpty()) {
                body += QStringLiteral("<tr><td class=\"label\">Description</td><td>%1</td></tr>")
                            .arg(htmlMultiline(s.description.trimmed()));
            }
            body += QStringLiteral("</table>\n");
        }
        emitRequirementListHtml(reqsBySpec.value(s.id));
    }

    if (!unassignedReqs.isEmpty()) {
        body += QStringLiteral("<h2>Unassigned Requirements</h2>\n");
        emitRequirementListHtml(unassignedReqs);
    }

    return wrapHtmlDocument(docTitle, subtitle, body);
}

// ===========================================================================
// Rich Markdown & HTML: Verification Test Report
// ===========================================================================
namespace {

struct TestReportData {
    QList<TestPlan> plans;
    QList<TestCase> cases;
    QList<TestExecution> executions;
    QHash<QString, LatestExecInfo> latestByCase;
    int passCount = 0;
    int condPassCount = 0;
    int failCount = 0;
    int blockedCount = 0;
    int notRunCount = 0;
};

TestReportData gatherTestReportData(const WorkspaceService& ws,
                                    const QString& projectPath,
                                    bool includeSubprojects,
                                    const QString& testPlanId) {
    TestReportData d;
    d.plans = ws.collectTestPlans(projectPath, includeSubprojects);
    d.cases = ws.collectTestCases(projectPath, includeSubprojects);
    d.executions = ws.collectTestExecutions(projectPath, includeSubprojects);

    if (!testPlanId.isEmpty()) {
        d.plans.erase(std::remove_if(d.plans.begin(), d.plans.end(), [&](const TestPlan& p) {
            return p.id != testPlanId;
        }), d.plans.end());

        d.executions.erase(std::remove_if(d.executions.begin(), d.executions.end(), [&](const TestExecution& e) {
            return e.testPlanId != testPlanId;
        }), d.executions.end());

        if (!d.plans.isEmpty() && !d.plans.first().testCaseIds.isEmpty()) {
            const QSet<QString> planCases(d.plans.first().testCaseIds.begin(), d.plans.first().testCaseIds.end());
            d.cases.erase(std::remove_if(d.cases.begin(), d.cases.end(), [&](const TestCase& tc) {
                return !planCases.contains(tc.id);
            }), d.cases.end());
        }
    }

    std::sort(d.plans.begin(), d.plans.end(), [](const TestPlan& a, const TestPlan& b) { return a.id < b.id; });
    std::sort(d.cases.begin(), d.cases.end(), [](const TestCase& a, const TestCase& b) { return a.id < b.id; });

    d.latestByCase = buildLatestExecutionsByCase(d.executions);

    for (const auto& tc : d.cases) {
        const auto info = d.latestByCase.value(tc.id);
        const QString st = info.hasExec ? info.exec.overallStatus : QStringLiteral("NotRun");
        if (st == QLatin1String("Pass")) {
            ++d.passCount;
        } else if (st == QLatin1String("ConditionalPass")) {
            ++d.condPassCount;
        } else if (st == QLatin1String("Fail")) {
            ++d.failCount;
        } else if (st == QLatin1String("Blocked")) {
            ++d.blockedCount;
        } else {
            ++d.notRunCount;
        }
    }
    return d;
}

} // namespace

QString ExportService::exportTestReportMarkdown(const WorkspaceService& ws,
                                                const QString& projectPath,
                                                bool includeSubprojects,
                                                const QString& testPlanId) {
    const TestReportData d = gatherTestReportData(ws, projectPath, includeSubprojects, testPlanId);
    const QString projLabel = ws.projectDisplayLabel(projectPath);
    const int totalCases = d.cases.size();
    const int executedCases = totalCases - d.notRunCount;
    const double passRate = totalCases > 0
        ? (static_cast<double>(d.passCount + d.condPassCount) * 100.0 / static_cast<double>(totalCases))
        : 0.0;

    QString md;
    if (!testPlanId.isEmpty() && !d.plans.isEmpty()) {
        md += QStringLiteral("# Test Verification Report: %1 — %2\n\n").arg(d.plans.first().id, d.plans.first().title);
    } else {
        md += QStringLiteral("# Test Verification Report — %1\n\n").arg(projLabel);
    }

    md += QStringLiteral("## Execution Summary\n\n");
    md += QStringLiteral("| Total Cases | Executed | Pass | Conditional Pass | Fail | Blocked | Not Run | Pass Rate |\n");
    md += QStringLiteral("|-------------|----------|------|------------------|------|---------|---------|-----------|\n");
    md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 | %8% |\n\n")
              .arg(totalCases)
              .arg(executedCases)
              .arg(d.passCount)
              .arg(d.condPassCount)
              .arg(d.failCount)
              .arg(d.blockedCount)
              .arg(d.notRunCount)
              .arg(QString::number(passRate, 'f', 1));

    if (!d.plans.isEmpty()) {
        md += QStringLiteral("## Test Plan Overview & Builds\n\n");
        for (const auto& p : d.plans) {
            md += QStringLiteral("### %1 — %2\n\n").arg(p.id, p.title);
            md += QStringLiteral("- **Milestone:** %1 | **Owner:** %2 | **Version:** v%3\n")
                      .arg(p.milestoneId.isEmpty() ? QStringLiteral("—") : p.milestoneId,
                           p.owner.isEmpty() ? QStringLiteral("—") : p.owner,
                           p.version);
            if (!p.scope.trimmed().isEmpty()) {
                md += QStringLiteral("- **Scope:** %1\n").arg(p.scope.trimmed());
            }
            if (!p.entryCriteria.trimmed().isEmpty()) {
                md += QStringLiteral("- **Entry Criteria:** %1\n").arg(p.entryCriteria.trimmed());
            }
            if (!p.exitCriteria.trimmed().isEmpty()) {
                md += QStringLiteral("- **Exit Criteria:** %1\n").arg(p.exitCriteria.trimmed());
            }
            md += QLatin1Char('\n');

            if (!p.buildIds.isEmpty()) {
                md += QStringLiteral("| Build ID | Name | Status | Release Date | HW Rev | FW Rev | Notes |\n");
                md += QStringLiteral("|----------|------|--------|--------------|--------|--------|-------|\n");
                for (const QString& buildId : p.buildIds) {
                    if (const auto bOpt = ws.findTestBuildById(buildId)) {
                        const auto& b = *bOpt;
                        md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 |\n")
                                  .arg(mdEsc(b.id), mdEsc(b.name), mdEsc(b.status), mdEsc(b.releaseDate),
                                       mdEsc(b.hardwareRev), mdEsc(b.firmwareRev), mdEsc(b.notes));
                    } else {
                        md += QStringLiteral("| %1 | — | — | — | — | — | — |\n").arg(mdEsc(buildId));
                    }
                }
                md += QLatin1Char('\n');
            }
        }
    }

    md += QStringLiteral("## Per-Case Verification Results\n\n");
    md += QStringLiteral("| Test Case | Title | Level | Type | Importance | Latest Result | Build | UUT | Executed By | Executed At | Links | Notes |\n");
    md += QStringLiteral("|-----------|-------|-------|------|------------|---------------|-------|-----|-------------|-------------|-------|-------|\n");
    for (const auto& tc : d.cases) {
        const auto info = d.latestByCase.value(tc.id);
        const QString status = info.hasExec ? info.exec.overallStatus : QStringLiteral("NotRun");
        md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 | %8 | %9 | %10 | %11 | %12 |\n")
                  .arg(mdEsc(tc.id),
                       mdEsc(tc.title),
                       mdEsc(tc.testLevel),
                       mdEsc(tc.executionType),
                       mdEsc(tc.importance),
                       mdEsc(status),
                       mdEsc(info.hasExec ? info.exec.buildId : QStringLiteral("—")),
                       mdEsc(info.hasExec ? info.exec.uutId : QStringLiteral("—")),
                       mdEsc(info.hasExec ? info.exec.executedBy : QStringLiteral("—")),
                       mdEsc(info.hasExec ? info.exec.executedAt : QStringLiteral("—")),
                       mdEsc(formatLinksSummary(tc.links)),
                       mdEsc(info.hasExec ? info.exec.summaryNotes : QString()));
    }
    md += QLatin1Char('\n');
    return md;
}

QString ExportService::exportTestReportHtml(const WorkspaceService& ws,
                                            const QString& projectPath,
                                            bool includeSubprojects,
                                            const QString& testPlanId) {
    const TestReportData d = gatherTestReportData(ws, projectPath, includeSubprojects, testPlanId);
    const QString projLabel = ws.projectDisplayLabel(projectPath);
    const int totalCases = d.cases.size();
    const double passRate = totalCases > 0
        ? (static_cast<double>(d.passCount + d.condPassCount) * 100.0 / static_cast<double>(totalCases))
        : 0.0;

    const QString docTitle = (!testPlanId.isEmpty() && !d.plans.isEmpty())
        ? QStringLiteral("Test Verification Report: %1 — %2").arg(d.plans.first().id, d.plans.first().title)
        : QStringLiteral("Test Verification Report — %1").arg(projLabel);
    const QString subtitle = QStringLiteral("Project Scope: %1 | Recorded Executions: %2")
        .arg(projLabel).arg(d.executions.size());

    QString body;
    body += QStringLiteral(
        "<table class=\"kpi-table\"><tr>"
        "<td><span class=\"kpi-value\">%1</span><span class=\"kpi-label\">Total Cases</span></td>"
        "<td><span class=\"kpi-value\">%2</span><span class=\"kpi-label\">Pass</span></td>"
        "<td><span class=\"kpi-value\">%3</span><span class=\"kpi-label\">Cond. Pass</span></td>"
        "<td><span class=\"kpi-value\">%4</span><span class=\"kpi-label\">Fail</span></td>"
        "<td><span class=\"kpi-value\">%5</span><span class=\"kpi-label\">Blocked</span></td>"
        "<td><span class=\"kpi-value\">%6</span><span class=\"kpi-label\">Not Run</span></td>"
        "<td><span class=\"kpi-value\">%7%</span><span class=\"kpi-label\">Pass Rate</span></td>"
        "</tr></table>\n")
        .arg(totalCases)
        .arg(d.passCount)
        .arg(d.condPassCount)
        .arg(d.failCount)
        .arg(d.blockedCount)
        .arg(d.notRunCount)
        .arg(QString::number(passRate, 'f', 1));

    if (!d.plans.isEmpty()) {
        body += QStringLiteral("<h2>Test Plan Overview &amp; Builds</h2>\n");
        for (const auto& p : d.plans) {
            body += QStringLiteral("<h3>%1 — %2</h3>\n").arg(htmlEsc(p.id), htmlEsc(p.title));
            body += QStringLiteral("<table class=\"meta-table\">");
            body += QStringLiteral("<tr><td class=\"label\">Milestone</td><td>%1</td></tr>")
                        .arg(htmlEsc(p.milestoneId.isEmpty() ? QStringLiteral("—") : p.milestoneId));
            body += QStringLiteral("<tr><td class=\"label\">Owner / Version</td><td>%1 (v%2)</td></tr>")
                        .arg(htmlEsc(p.owner.isEmpty() ? QStringLiteral("—") : p.owner), htmlEsc(p.version));
            if (!p.scope.trimmed().isEmpty()) {
                body += QStringLiteral("<tr><td class=\"label\">Scope</td><td>%1</td></tr>")
                            .arg(htmlMultiline(p.scope.trimmed()));
            }
            if (!p.entryCriteria.trimmed().isEmpty()) {
                body += QStringLiteral("<tr><td class=\"label\">Entry Criteria</td><td>%1</td></tr>")
                            .arg(htmlMultiline(p.entryCriteria.trimmed()));
            }
            if (!p.exitCriteria.trimmed().isEmpty()) {
                body += QStringLiteral("<tr><td class=\"label\">Exit Criteria</td><td>%1</td></tr>")
                            .arg(htmlMultiline(p.exitCriteria.trimmed()));
            }
            body += QStringLiteral("</table>\n");

            if (!p.buildIds.isEmpty()) {
                body += QStringLiteral(
                    "<table><thead><tr>"
                    "<th>Build ID</th><th>Name</th><th>Status</th><th>Release Date</th><th>HW Rev</th><th>FW Rev</th><th>Notes</th>"
                    "</tr></thead><tbody>\n");
                for (const QString& buildId : p.buildIds) {
                    if (const auto bOpt = ws.findTestBuildById(buildId)) {
                        const auto& b = *bOpt;
                        body += QStringLiteral(
                            "<tr><td class=\"mono\">%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td><td>%7</td></tr>\n")
                            .arg(htmlEsc(b.id), htmlEsc(b.name), htmlBadge(b.status), htmlEsc(b.releaseDate),
                                 htmlEsc(b.hardwareRev), htmlEsc(b.firmwareRev), htmlEsc(b.notes));
                    } else {
                        body += QStringLiteral(
                            "<tr><td class=\"mono\">%1</td><td>—</td><td>—</td><td>—</td><td>—</td><td>—</td><td>—</td></tr>\n")
                            .arg(htmlEsc(buildId));
                    }
                }
                body += QStringLiteral("</tbody></table>\n");
            }
        }
    }

    body += QStringLiteral("<h2>Per-Case Verification Results</h2>\n");
    body += QStringLiteral(
        "<table><thead><tr>"
        "<th>Test Case</th><th>Title</th><th>Level</th><th>Type</th><th>Importance</th>"
        "<th>Result</th><th>Build</th><th>UUT</th><th>Executed By</th><th>Executed At</th><th>Notes</th>"
        "</tr></thead><tbody>\n");
    for (const auto& tc : d.cases) {
        const auto info = d.latestByCase.value(tc.id);
        const QString status = info.hasExec ? info.exec.overallStatus : QStringLiteral("NotRun");
        body += QStringLiteral(
            "<tr><td class=\"mono\">%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td>"
            "<td>%6</td><td class=\"mono\">%7</td><td>%8</td><td>%9</td><td>%10</td><td>%11</td></tr>\n")
            .arg(htmlEsc(tc.id),
                 htmlEsc(tc.title),
                 htmlEsc(tc.testLevel),
                 htmlEsc(tc.executionType),
                 htmlEsc(tc.importance),
                 htmlBadge(status),
                 htmlEsc(info.hasExec ? info.exec.buildId : QStringLiteral("—")),
                 htmlEsc(info.hasExec ? info.exec.uutId : QStringLiteral("—")),
                 htmlEsc(info.hasExec ? info.exec.executedBy : QStringLiteral("—")),
                 htmlEsc(info.hasExec ? info.exec.executedAt : QStringLiteral("—")),
                 htmlEsc(info.hasExec ? info.exec.summaryNotes : QString()));
    }
    body += QStringLiteral("</tbody></table>\n");

    return wrapHtmlDocument(docTitle, subtitle, body);
}

// ===========================================================================
// Rich Markdown & HTML: FMEA Risk Report
// ===========================================================================
namespace {

struct FmeaReportData {
    QList<FmeaAnalysis> analyses;
    QList<FmeaItem> items;
    QList<FmeaItem> openHighApItems;
    QList<FmeaMitigation> mitigations;
    QHash<QString, QList<FmeaMitigation>> mitigationsByItem;
    QHash<QString, QList<FmeaItem>> itemsByMitigation;
    int initHigh = 0;
    int initMedium = 0;
    int initLow = 0;
    int effHigh = 0;
    int effMedium = 0;
    int effLow = 0;
    int verifiedMitigations = 0;
    int openMitigations = 0;
};

FmeaReportData gatherFmeaReportData(const WorkspaceService& ws,
                                    const QString& projectPath,
                                    bool includeSubprojects,
                                    const QString& analysisId) {
    FmeaReportData d;
    d.analyses = ws.collectFmeaAnalyses(projectPath, includeSubprojects);
    d.items = ws.collectFmeaItems(projectPath, includeSubprojects);

    if (!analysisId.isEmpty()) {
        d.analyses.erase(std::remove_if(d.analyses.begin(), d.analyses.end(), [&](const FmeaAnalysis& a) {
            return a.id != analysisId;
        }), d.analyses.end());
        d.items.erase(std::remove_if(d.items.begin(), d.items.end(), [&](const FmeaItem& f) {
            return f.analysisId != analysisId;
        }), d.items.end());
    }

    std::sort(d.analyses.begin(), d.analyses.end(), [](const FmeaAnalysis& a, const FmeaAnalysis& b) {
        return a.id < b.id;
    });
    std::sort(d.items.begin(), d.items.end(), [](const FmeaItem& a, const FmeaItem& b) {
        if (a.analysisId != b.analysisId) return a.analysisId < b.analysisId;
        return a.id < b.id;
    });

    QSet<QString> seenMitIds;
    for (const auto& f : d.items) {
        const QString initAp = f.actionPriority();
        if (initAp == QLatin1String("High")) ++d.initHigh;
        else if (initAp == QLatin1String("Medium")) ++d.initMedium;
        else ++d.initLow;

        const QString effAp = f.effectiveActionPriority();
        if (effAp == QLatin1String("High")) ++d.effHigh;
        else if (effAp == QLatin1String("Medium")) ++d.effMedium;
        else ++d.effLow;

        if (f.isHighRiskOpen()) {
            d.openHighApItems.append(f);
        }

        const auto linkedMits = ws.mitigationsForFmeaItem(f.id);
        d.mitigationsByItem.insert(f.id, linkedMits);
        if (!analysisId.isEmpty()) {
            for (const auto& m : linkedMits) {
                if (!seenMitIds.contains(m.id)) {
                    seenMitIds.insert(m.id);
                    d.mitigations.append(m);
                }
            }
        }
    }

    if (analysisId.isEmpty()) {
        d.mitigations = ws.collectFmeaMitigations(projectPath, includeSubprojects);
    }

    std::sort(d.mitigations.begin(), d.mitigations.end(), [](const FmeaMitigation& a, const FmeaMitigation& b) {
        return a.id < b.id;
    });

    for (const auto& m : d.mitigations) {
        if (m.isVerified()) ++d.verifiedMitigations;
        if (!m.isClosed()) ++d.openMitigations;
        d.itemsByMitigation.insert(m.id, ws.fmeaItemsForMitigation(m.id));
    }

    return d;
}

} // namespace

QString ExportService::exportFmeaReportMarkdown(const WorkspaceService& ws,
                                                const QString& projectPath,
                                                bool includeSubprojects,
                                                const QString& analysisId) {
    const FmeaReportData d = gatherFmeaReportData(ws, projectPath, includeSubprojects, analysisId);
    const QString projLabel = ws.projectDisplayLabel(projectPath);

    QString md;
    if (!analysisId.isEmpty() && !d.analyses.isEmpty()) {
        md += QStringLiteral("# FMEA Risk Analysis Report: %1 — %2\n\n")
                  .arg(d.analyses.first().id, d.analyses.first().title);
    } else {
        md += QStringLiteral("# FMEA Risk Analysis Report — %1\n\n").arg(projLabel);
    }

    md += QStringLiteral("## Risk & Action Priority Summary\n\n");
    md += QStringLiteral("| Total Failure Modes | Initial AP (H/M/L) | Effective Post-Mitigation AP (H/M/L) | Open High-AP Risks | Total Mitigations | Verified Mitigations | Open Mitigations |\n");
    md += QStringLiteral("|---------------------|--------------------|--------------------------------------|--------------------|-------------------|----------------------|------------------|\n");
    md += QStringLiteral("| %1 | %2 / %3 / %4 | %5 / %6 / %7 | %8 | %9 | %10 | %11 |\n\n")
              .arg(d.items.size())
              .arg(d.initHigh).arg(d.initMedium).arg(d.initLow)
              .arg(d.effHigh).arg(d.effMedium).arg(d.effLow)
              .arg(d.openHighApItems.size())
              .arg(d.mitigations.size())
              .arg(d.verifiedMitigations)
              .arg(d.openMitigations);

    if (!d.openHighApItems.isEmpty()) {
        md += QStringLiteral("## Open High Action Priority Items\n\n");
        md += QStringLiteral("| ID | Type | Component | Failure Mode | S/O/D | RPN | Effective AP | Risk Status | Linked Mitigations | Residual Risk Notes |\n");
        md += QStringLiteral("|----|------|-----------|--------------|-------|-----|--------------|-------------|--------------------|---------------------|\n");
        for (const auto& f : d.openHighApItems) {
            const QString mits = formatLinkedMitigationsSummary(d.mitigationsByItem.value(f.id));
            md += QStringLiteral("| %1 | %2 | %3 | %4 | %5/%6/%7 | %8 | %9 | %10 | %11 | %12 |\n")
                      .arg(mdEsc(f.id),
                           mdEsc(f.fmeaType),
                           mdEsc(f.itemComponent),
                           mdEsc(f.failureMode),
                           QString::number(f.severity),
                           QString::number(f.occurrence),
                           QString::number(f.detection),
                           QString::number(f.rpn()),
                           mdEsc(f.effectiveActionPriority()),
                           mdEsc(f.riskStatus),
                           mdEsc(mits.isEmpty() ? QStringLiteral("—") : mits),
                           mdEsc(f.residualRiskNotes.isEmpty() ? QStringLiteral("—") : f.residualRiskNotes));
        }
        md += QLatin1Char('\n');
    }

    auto emitWorksheetTable = [&](const QList<FmeaItem>& list) {
        md += QStringLiteral(
            "| ID | Type | Component | Failure Mode | Effects | Cause | S/O/D | RPN | Init AP | "
            "Risk Status | Linked Mitigations | Post S/O/D | Post RPN | Post AP | Residual Risk |\n");
        md += QStringLiteral(
            "|----|------|-----------|--------------|---------|-------|-------|-----|---------|"
            "-------------|--------------------|------------|----------|---------|---------------|\n");
        for (const auto& f : list) {
            QStringList effects;
            if (!f.effectLocal.isEmpty()) effects.append(f.effectLocal);
            if (!f.effectSystem.isEmpty()) effects.append(f.effectSystem);
            if (!f.effectEndUser.isEmpty()) effects.append(f.effectEndUser);

            const QString postSod = f.hasPostEvaluation()
                ? QStringLiteral("%1/%2/%3").arg(f.postSeverity).arg(f.postOccurrence).arg(f.postDetection)
                : QStringLiteral("—");
            const QString postRpn = f.hasPostEvaluation()
                ? QString::number(f.postRpn())
                : QStringLiteral("—");
            const QString postAp = f.hasPostEvaluation()
                ? f.postActionPriority()
                : QStringLiteral("—");
            const QString mits = formatLinkedMitigationsSummary(d.mitigationsByItem.value(f.id));

            md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7/%8/%9 | %10 | %11 | %12 | %13 | %14 | %15 | %16 | %17 |\n")
                      .arg(mdEsc(f.id),
                           mdEsc(f.fmeaType),
                           mdEsc(f.itemComponent),
                           mdEsc(f.failureMode),
                           mdEsc(effects.join(QStringLiteral("; "))),
                           mdEsc(f.failureCause),
                           QString::number(f.severity),
                           QString::number(f.occurrence),
                           QString::number(f.detection),
                           QString::number(f.rpn()),
                           mdEsc(f.actionPriority()),
                           mdEsc(f.riskStatus),
                           mdEsc(mits.isEmpty() ? QStringLiteral("—") : mits),
                           postSod,
                           postRpn,
                           mdEsc(postAp),
                           mdEsc(f.residualRiskNotes.isEmpty() ? QStringLiteral("—") : f.residualRiskNotes));
        }
        md += QLatin1Char('\n');
    };

    QHash<QString, QList<FmeaItem>> itemsByAnalysis;
    QSet<QString> knownAnalyses;
    for (const auto& a : d.analyses) knownAnalyses.insert(a.id);
    QList<FmeaItem> unassigned;
    for (const auto& f : d.items) {
        if (knownAnalyses.contains(f.analysisId)) itemsByAnalysis[f.analysisId].append(f);
        else unassigned.append(f);
    }

    for (const auto& a : d.analyses) {
        md += QStringLiteral("## FMEA Suite: %1 — %2 (%3 / %4, Rev %5)\n\n")
                  .arg(a.id, a.title, a.fmeaType, a.standard, a.revision);
        if (!a.scopeBoundaries.trimmed().isEmpty()) {
            md += QStringLiteral("- **Scope Boundaries:** %1\n").arg(a.scopeBoundaries.trimmed());
        }
        if (!a.teamMembers.isEmpty()) {
            md += QStringLiteral("- **Team:** %1\n").arg(a.teamMembers.join(QStringLiteral(", ")));
        }
        md += QLatin1Char('\n');
        emitWorksheetTable(itemsByAnalysis.value(a.id));
    }

    if (!unassigned.isEmpty()) {
        md += QStringLiteral("## FMEA Suite Items (Unassigned)\n\n");
        emitWorksheetTable(unassigned);
    }

    md += QStringLiteral("## Mitigation Actions Register\n\n");
    if (d.mitigations.isEmpty()) {
        md += QStringLiteral("_No FMEA mitigation actions recorded in this scope._\n");
    } else {
        md += QStringLiteral(
            "| ID | Title | Type | Strategy | Status | Owner | Target Date | Completion Date | "
            "Mitigated Failure Modes | Recommended Action | Actions Taken | Verification Notes |\n");
        md += QStringLiteral(
            "|----|-------|------|----------|--------|-------|-------------|-----------------|"
            "-------------------------|--------------------|---------------|--------------------|\n");
        for (const auto& m : d.mitigations) {
            const QString fms = formatLinkedFailureModesSummary(d.itemsByMitigation.value(m.id));
            md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 | %8 | %9 | %10 | %11 | %12 |\n")
                      .arg(mdEsc(m.id),
                           mdEsc(m.title),
                           mdEsc(m.mitigationType),
                           mdEsc(m.controlStrategy),
                           mdEsc(m.status),
                           mdEsc(m.owner.isEmpty() ? QStringLiteral("—") : m.owner),
                           mdEsc(m.targetDate.isEmpty() ? QStringLiteral("—") : m.targetDate),
                           mdEsc(m.completionDate.isEmpty() ? QStringLiteral("—") : m.completionDate),
                           mdEsc(fms.isEmpty() ? QStringLiteral("—") : fms),
                           mdEsc(m.recommendedAction.isEmpty() ? QStringLiteral("—") : m.recommendedAction),
                           mdEsc(m.actionsTaken.isEmpty() ? QStringLiteral("—") : m.actionsTaken),
                           mdEsc(m.verificationNotes.isEmpty() ? QStringLiteral("—") : m.verificationNotes));
        }
        md += QLatin1Char('\n');
    }

    return md;
}

QString ExportService::exportFmeaReportHtml(const WorkspaceService& ws,
                                            const QString& projectPath,
                                            bool includeSubprojects,
                                            const QString& analysisId) {
    const FmeaReportData d = gatherFmeaReportData(ws, projectPath, includeSubprojects, analysisId);
    const QString projLabel = ws.projectDisplayLabel(projectPath);

    const QString docTitle = (!analysisId.isEmpty() && !d.analyses.isEmpty())
        ? QStringLiteral("FMEA Risk Analysis Report: %1 — %2").arg(d.analyses.first().id, d.analyses.first().title)
        : QStringLiteral("FMEA Risk Analysis Report — %1").arg(projLabel);
    const QString subtitle = QStringLiteral("Project Scope: %1 | AIAG-VDA Action Priority & RPN Assessment")
        .arg(projLabel);

    QString body;
    body += QStringLiteral(
        "<table class=\"kpi-table\"><tr>"
        "<td><span class=\"kpi-value\">%1</span><span class=\"kpi-label\">Total Failure Modes</span></td>"
        "<td><span class=\"kpi-value\">%2 / %3 / %4</span><span class=\"kpi-label\">Initial AP (H / M / L)</span></td>"
        "<td><span class=\"kpi-value\">%5 / %6 / %7</span><span class=\"kpi-label\">Post-Mitigation AP (H / M / L)</span></td>"
        "<td><span class=\"kpi-value\">%8</span><span class=\"kpi-label\">Open High-AP Risks</span></td>"
        "</tr><tr>"
        "<td><span class=\"kpi-value\">%9</span><span class=\"kpi-label\">Total Mitigations</span></td>"
        "<td><span class=\"kpi-value\">%10</span><span class=\"kpi-label\">Verified Mitigations</span></td>"
        "<td><span class=\"kpi-value\">%11</span><span class=\"kpi-label\">Open Mitigations</span></td>"
        "<td><span class=\"kpi-value\">%12</span><span class=\"kpi-label\">FMEA Suites</span></td>"
        "</tr></table>\n")
        .arg(d.items.size())
        .arg(d.initHigh).arg(d.initMedium).arg(d.initLow)
        .arg(d.effHigh).arg(d.effMedium).arg(d.effLow)
        .arg(d.openHighApItems.size())
        .arg(d.mitigations.size())
        .arg(d.verifiedMitigations)
        .arg(d.openMitigations)
        .arg(d.analyses.size());

    if (!d.openHighApItems.isEmpty()) {
        body += QStringLiteral("<div class=\"callout-warn\"><strong>Open High Action Priority Summary:</strong> "
                               "%1 failure mode(s) remain at High Action Priority without mitigated/accepted risk disposition.</div>\n")
                    .arg(d.openHighApItems.size());
        body += QStringLiteral(
            "<table><thead><tr>"
            "<th>ID</th><th>Type</th><th>Component</th><th>Failure Mode</th><th>S/O/D</th><th>RPN</th>"
            "<th>Effective AP</th><th>Risk Status</th><th>Linked Mitigations</th><th>Residual Risk</th>"
            "</tr></thead><tbody>\n");
        for (const auto& f : d.openHighApItems) {
            const QString mits = formatLinkedMitigationsSummary(d.mitigationsByItem.value(f.id));
            body += QStringLiteral(
                "<tr><td class=\"mono\">%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5/%6/%7</td><td>%8</td>"
                "<td>%9</td><td>%10</td><td>%11</td><td>%12</td></tr>\n")
                .arg(htmlEsc(f.id),
                     htmlBadge(f.fmeaType),
                     htmlEsc(f.itemComponent),
                     htmlEsc(f.failureMode),
                     QString::number(f.severity),
                     QString::number(f.occurrence),
                     QString::number(f.detection),
                     QString::number(f.rpn()),
                     htmlBadge(f.effectiveActionPriority()),
                     htmlBadge(f.riskStatus),
                     mits.isEmpty() ? QStringLiteral("—") : htmlEsc(mits),
                     f.residualRiskNotes.isEmpty() ? QStringLiteral("—") : htmlMultiline(f.residualRiskNotes));
        }
        body += QStringLiteral("</tbody></table>\n");
    }

    auto emitWorksheetHtml = [&](const QList<FmeaItem>& list) {
        body += QStringLiteral(
            "<table><thead><tr>"
            "<th>ID</th><th>Type</th><th>Component</th><th>Failure Mode</th><th>Cause</th><th>S/O/D</th>"
            "<th>RPN</th><th>Init AP</th><th>Risk Status</th><th>Linked Mitigations</th>"
            "<th>Post S/O/D</th><th>Post RPN</th><th>Post AP</th><th>Residual Risk</th>"
            "</tr></thead><tbody>\n");
        for (const auto& f : list) {
            const QString postSod = f.hasPostEvaluation()
                ? QStringLiteral("%1/%2/%3").arg(f.postSeverity).arg(f.postOccurrence).arg(f.postDetection)
                : QStringLiteral("—");
            const QString postRpn = f.hasPostEvaluation()
                ? QString::number(f.postRpn())
                : QStringLiteral("—");
            const QString postApHtml = f.hasPostEvaluation()
                ? htmlBadge(f.postActionPriority())
                : QStringLiteral("—");
            const QString mits = formatLinkedMitigationsSummary(d.mitigationsByItem.value(f.id));

            body += QStringLiteral(
                "<tr><td class=\"mono\">%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6/%7/%8</td>"
                "<td>%9</td><td>%10</td><td>%11</td><td>%12</td><td>%13</td><td>%14</td><td>%15</td><td>%16</td></tr>\n")
                .arg(htmlEsc(f.id),
                     htmlBadge(f.fmeaType),
                     htmlEsc(f.itemComponent),
                     htmlEsc(f.failureMode),
                     htmlEsc(f.failureCause),
                     QString::number(f.severity),
                     QString::number(f.occurrence),
                     QString::number(f.detection),
                     QString::number(f.rpn()),
                     htmlBadge(f.actionPriority()),
                     htmlBadge(f.riskStatus),
                     mits.isEmpty() ? QStringLiteral("—") : htmlEsc(mits),
                     htmlEsc(postSod),
                     htmlEsc(postRpn),
                     postApHtml,
                     f.residualRiskNotes.isEmpty() ? QStringLiteral("—") : htmlMultiline(f.residualRiskNotes));
        }
        body += QStringLiteral("</tbody></table>\n");
    };

    QHash<QString, QList<FmeaItem>> itemsByAnalysis;
    QSet<QString> knownAnalyses;
    for (const auto& a : d.analyses) knownAnalyses.insert(a.id);
    QList<FmeaItem> unassigned;
    for (const auto& f : d.items) {
        if (knownAnalyses.contains(f.analysisId)) itemsByAnalysis[f.analysisId].append(f);
        else unassigned.append(f);
    }

    for (const auto& a : d.analyses) {
        body += QStringLiteral("<h2>FMEA Suite: %1 — %2 (%3 / %4, Rev %5)</h2>\n")
                    .arg(htmlEsc(a.id), htmlEsc(a.title), htmlEsc(a.fmeaType),
                         htmlEsc(a.standard), htmlEsc(a.revision));
        if (!a.scopeBoundaries.trimmed().isEmpty() || !a.teamMembers.isEmpty()) {
            body += QStringLiteral("<table class=\"meta-table\">");
            if (!a.scopeBoundaries.trimmed().isEmpty()) {
                body += QStringLiteral("<tr><td class=\"label\">Scope Boundaries</td><td>%1</td></tr>")
                            .arg(htmlMultiline(a.scopeBoundaries.trimmed()));
            }
            if (!a.teamMembers.isEmpty()) {
                body += QStringLiteral("<tr><td class=\"label\">Team</td><td>%1</td></tr>")
                            .arg(htmlEsc(a.teamMembers.join(QStringLiteral(", "))));
            }
            body += QStringLiteral("</table>\n");
        }
        emitWorksheetHtml(itemsByAnalysis.value(a.id));
    }

    if (!unassigned.isEmpty()) {
        body += QStringLiteral("<h2>FMEA Suite Items (Unassigned)</h2>\n");
        emitWorksheetHtml(unassigned);
    }

    body += QStringLiteral("<h2>Mitigation Actions Register</h2>\n");
    if (d.mitigations.isEmpty()) {
        body += QStringLiteral("<p><em>No FMEA mitigation actions recorded in this scope.</em></p>\n");
    } else {
        body += QStringLiteral(
            "<table><thead><tr>"
            "<th>ID</th><th>Title</th><th>Type</th><th>Strategy</th><th>Status</th>"
            "<th>Owner</th><th>Target Date</th><th>Completion Date</th>"
            "<th>Mitigated Failure Modes</th><th>Recommended Action</th>"
            "<th>Actions Taken</th><th>Verification Notes</th>"
            "</tr></thead><tbody>\n");
        for (const auto& m : d.mitigations) {
            const QString fms = formatLinkedFailureModesSummary(d.itemsByMitigation.value(m.id));
            body += QStringLiteral(
                "<tr><td class=\"mono\">%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td>"
                "<td>%6</td><td>%7</td><td>%8</td><td>%9</td><td>%10</td><td>%11</td><td>%12</td></tr>\n")
                .arg(htmlEsc(m.id),
                     htmlEsc(m.title),
                     htmlEsc(m.mitigationType),
                     htmlEsc(m.controlStrategy),
                     htmlBadge(m.status),
                     htmlEsc(m.owner.isEmpty() ? QStringLiteral("—") : m.owner),
                     htmlEsc(m.targetDate.isEmpty() ? QStringLiteral("—") : m.targetDate),
                     htmlEsc(m.completionDate.isEmpty() ? QStringLiteral("—") : m.completionDate),
                     fms.isEmpty() ? QStringLiteral("—") : htmlEsc(fms),
                     m.recommendedAction.isEmpty() ? QStringLiteral("—") : htmlMultiline(m.recommendedAction),
                     m.actionsTaken.isEmpty() ? QStringLiteral("—") : htmlMultiline(m.actionsTaken),
                     m.verificationNotes.isEmpty() ? QStringLiteral("—") : htmlMultiline(m.verificationNotes));
        }
        body += QStringLiteral("</tbody></table>\n");
    }

    return wrapHtmlDocument(docTitle, subtitle, body);
}

// ===========================================================================
// Rich Markdown & HTML: Baseline Configuration Package
// ===========================================================================
QString ExportService::exportBaselinePackageMarkdown(const WorkspaceService& ws,
                                                     const Baseline& baseline,
                                                     const std::optional<Baseline>& previousBaseline) {
    QMap<QString, int> countByType;
    for (const auto& e : baseline.entries) {
        countByType[e.artifactType] += 1;
    }

    QString md;
    md += QStringLiteral("# Baseline Package: %1 — %2\n\n").arg(baseline.id, baseline.name);
    md += QStringLiteral("## Baseline Metadata\n\n");
    md += QStringLiteral("| Field | Value |\n|-------|-------|\n");
    md += QStringLiteral("| Baseline ID | %1 |\n").arg(mdEsc(baseline.id));
    md += QStringLiteral("| Name | %1 |\n").arg(mdEsc(baseline.name));
    md += QStringLiteral("| Description | %1 |\n").arg(mdEsc(baseline.description.isEmpty() ? QStringLiteral("—") : baseline.description));
    md += QStringLiteral("| Project Scope | %1 |\n").arg(mdEsc(ws.projectDisplayLabel(baseline.projectPath)));
    md += QStringLiteral("| Created At | %1 |\n").arg(mdEsc(baseline.createdAt));
    md += QStringLiteral("| Created By | %1 |\n").arg(mdEsc(baseline.createdBy.isEmpty() ? QStringLiteral("—") : baseline.createdBy));
    md += QStringLiteral("| Linked Phase | %1 |\n").arg(mdEsc(baseline.phaseId.isEmpty() ? QStringLiteral("—") : baseline.phaseId));
    md += QStringLiteral("| Linked Milestone | %1 |\n").arg(mdEsc(baseline.milestoneId.isEmpty() ? QStringLiteral("—") : baseline.milestoneId));
    md += QStringLiteral("| Total Frozen Artifacts | %1 |\n\n").arg(baseline.entries.size());

    // Summary by Artifact Type
    md += QStringLiteral("## Artifact Summary by Type\n\n");
    md += QStringLiteral("| Artifact Type | Count |\n|---------------|-------|\n");
    for (auto it = countByType.cbegin(); it != countByType.cend(); ++it) {
        md += QStringLiteral("| %1 | %2 |\n").arg(mdEsc(it.key())).arg(it.value());
    }
    md += QLatin1Char('\n');

    // Gate Readiness if linked to a phase
    if (const auto phaseOpt = findPhaseForBaseline(ws, baseline)) {
        const auto& phase = *phaseOpt;
        const auto readiness = LifecycleService::evaluateReadiness(phase, ws.index(), baseline.projectPath);
        int checkedCount = 0;
        for (const auto& chk : phase.checklist) {
            if (chk.checked) ++checkedCount;
        }
        md += QStringLiteral("## Gate Readiness Status (%1 — %2)\n\n")
                  .arg(phase.gateReview.gateCode.isEmpty() ? phase.code : phase.gateReview.gateCode,
                       phase.name);
        md += QStringLiteral("- **Gate Status:** %1 | **Checklist Progress:** %2/%3\n\n")
                  .arg(phase.gateReview.status).arg(checkedCount).arg(phase.checklist.size());
        if (!readiness.isEmpty()) {
            md += QStringLiteral("| Rule | Metric | Actual | Threshold | Status | Detail |\n");
            md += QStringLiteral("|------|--------|--------|-----------|--------|--------|\n");
            for (const auto& r : readiness) {
                md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 |\n")
                          .arg(mdEsc(r.label),
                               mdEsc(r.metric),
                               QString::number(r.actualValue),
                               QString::number(r.threshold),
                               r.met ? QStringLiteral("Met") : QStringLiteral("Not Met"),
                               mdEsc(r.detail));
            }
            md += QLatin1Char('\n');
        }
    }

    // Optional Diff against Previous Baseline
    if (previousBaseline.has_value()) {
        const BaselineDiff diff = LifecycleService::diffBaselines(*previousBaseline, baseline);
        int added = 0, modified = 0, removed = 0;
        for (const auto& it : diff.items) {
            if (it.changeType == QLatin1String("Added")) ++added;
            else if (it.changeType == QLatin1String("Modified")) ++modified;
            else if (it.changeType == QLatin1String("Removed")) ++removed;
        }
        md += QStringLiteral("## Comparison vs. Previous Baseline (%1)\n\n").arg(diff.baseLabel);
        md += QStringLiteral("- **Added:** %1 | **Modified:** %2 | **Removed:** %3 | **Unchanged:** %4\n\n")
                  .arg(added).arg(modified).arg(removed).arg(diff.unchangedCount);
        if (!diff.items.isEmpty()) {
            md += QStringLiteral("| Artifact ID | Type | Title | Change | Version | Status | Changed Fields |\n");
            md += QStringLiteral("|-------------|------|-------|--------|---------|--------|----------------|\n");
            for (const auto& it : diff.items) {
                const QString verTransition = (it.oldVersion.isEmpty() && it.newVersion.isEmpty())
                    ? QStringLiteral("—")
                    : QStringLiteral("%1 -> %2").arg(
                          it.oldVersion.isEmpty() ? QStringLiteral("—") : it.oldVersion,
                          it.newVersion.isEmpty() ? QStringLiteral("—") : it.newVersion);
                const QString statusTransition = (it.oldStatus.isEmpty() && it.newStatus.isEmpty())
                    ? QStringLiteral("—")
                    : QStringLiteral("%1 -> %2").arg(
                          it.oldStatus.isEmpty() ? QStringLiteral("—") : it.oldStatus,
                          it.newStatus.isEmpty() ? QStringLiteral("—") : it.newStatus);
                md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 |\n")
                          .arg(mdEsc(it.artifactId),
                               mdEsc(it.artifactType),
                               mdEsc(it.title),
                               mdEsc(it.changeType),
                               mdEsc(verTransition),
                               mdEsc(statusTransition),
                               mdEsc(it.changedFields.join(QStringLiteral(", "))));
            }
            md += QLatin1Char('\n');
        }
    }

    // Detailed Artifact Snapshot Table
    md += QStringLiteral("## Artifact Snapshot Inventory\n\n");
    md += QStringLiteral("| Artifact ID | Type | Project | Title | Version | Status | Priority | Owner | Links | SHA-256 |\n");
    md += QStringLiteral("|-------------|------|---------|-------|---------|--------|----------|-------|-------|---------|\n");
    for (const auto& e : baseline.entries) {
        md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 | %8 | %9 | `%10` |\n")
                  .arg(mdEsc(e.artifactId),
                       mdEsc(e.artifactType),
                       mdEsc(e.projectPath.isEmpty() ? QStringLiteral("Root") : e.projectPath),
                       mdEsc(e.title),
                       mdEsc(e.version),
                       mdEsc(e.status),
                       mdEsc(e.priority.isEmpty() ? QStringLiteral("—") : e.priority),
                       mdEsc(e.owner.isEmpty() ? QStringLiteral("—") : e.owner),
                       QString::number(e.linkCount),
                       mdEsc(e.contentSha256.left(12)));
    }
    md += QLatin1Char('\n');
    return md;
}

QString ExportService::exportBaselinePackageHtml(const WorkspaceService& ws,
                                                 const Baseline& baseline,
                                                 const std::optional<Baseline>& previousBaseline) {
    QMap<QString, int> countByType;
    for (const auto& e : baseline.entries) {
        countByType[e.artifactType] += 1;
    }

    const QString docTitle = QStringLiteral("Baseline Package: %1 — %2").arg(baseline.id, baseline.name);
    const QString subtitle = QStringLiteral("Project Scope: %1 | Frozen At: %2")
        .arg(ws.projectDisplayLabel(baseline.projectPath), baseline.createdAt);

    QString body;
    body += QStringLiteral("<h2>Baseline Metadata</h2>\n<table class=\"meta-table\">");
    body += QStringLiteral("<tr><td class=\"label\">Baseline ID</td><td class=\"mono\">%1</td></tr>").arg(htmlEsc(baseline.id));
    body += QStringLiteral("<tr><td class=\"label\">Name</td><td>%1</td></tr>").arg(htmlEsc(baseline.name));
    body += QStringLiteral("<tr><td class=\"label\">Description</td><td>%1</td></tr>")
                .arg(htmlMultiline(baseline.description.isEmpty() ? QStringLiteral("—") : baseline.description));
    body += QStringLiteral("<tr><td class=\"label\">Created By</td><td>%1</td></tr>")
                .arg(htmlEsc(baseline.createdBy.isEmpty() ? QStringLiteral("—") : baseline.createdBy));
    body += QStringLiteral("<tr><td class=\"label\">Linked Phase</td><td>%1</td></tr>")
                .arg(htmlEsc(baseline.phaseId.isEmpty() ? QStringLiteral("—") : baseline.phaseId));
    body += QStringLiteral("<tr><td class=\"label\">Linked Milestone</td><td>%1</td></tr>")
                .arg(htmlEsc(baseline.milestoneId.isEmpty() ? QStringLiteral("—") : baseline.milestoneId));
    body += QStringLiteral("<tr><td class=\"label\">Frozen Artifacts</td><td>%1</td></tr>")
                .arg(baseline.entries.size());
    body += QStringLiteral("</table>\n");

    body += QStringLiteral("<h2>Artifact Summary by Type</h2>\n"
                           "<table><thead><tr><th>Artifact Type</th><th>Count</th></tr></thead><tbody>\n");
    for (auto it = countByType.cbegin(); it != countByType.cend(); ++it) {
        body += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>\n")
                    .arg(htmlEsc(it.key())).arg(it.value());
    }
    body += QStringLiteral("</tbody></table>\n");

    if (const auto phaseOpt = findPhaseForBaseline(ws, baseline)) {
        const auto& phase = *phaseOpt;
        const auto readiness = LifecycleService::evaluateReadiness(phase, ws.index(), baseline.projectPath);
        int checkedCount = 0;
        for (const auto& chk : phase.checklist) {
            if (chk.checked) ++checkedCount;
        }
        const QString gateCode = phase.gateReview.gateCode.isEmpty() ? phase.code : phase.gateReview.gateCode;
        body += QStringLiteral("<h2>Gate Readiness Status (%1 — %2)</h2>\n")
                    .arg(htmlEsc(gateCode), htmlEsc(phase.name));
        body += QStringLiteral("<p><strong>Gate Status:</strong> %1 &nbsp;|&nbsp; <strong>Checklist Progress:</strong> %2 / %3</p>\n")
                    .arg(htmlBadge(phase.gateReview.status)).arg(checkedCount).arg(phase.checklist.size());
        if (!readiness.isEmpty()) {
            body += QStringLiteral(
                "<table><thead><tr>"
                "<th>Rule</th><th>Metric</th><th>Actual</th><th>Threshold</th><th>Status</th><th>Detail</th>"
                "</tr></thead><tbody>\n");
            for (const auto& r : readiness) {
                body += QStringLiteral(
                    "<tr><td>%1</td><td class=\"mono\">%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td></tr>\n")
                    .arg(htmlEsc(r.label),
                         htmlEsc(r.metric),
                         QString::number(r.actualValue),
                         QString::number(r.threshold),
                         htmlBadge(r.met ? QStringLiteral("Met") : QStringLiteral("Not Met")),
                         htmlEsc(r.detail));
            }
            body += QStringLiteral("</tbody></table>\n");
        }
    }

    if (previousBaseline.has_value()) {
        const BaselineDiff diff = LifecycleService::diffBaselines(*previousBaseline, baseline);
        int added = 0, modified = 0, removed = 0;
        for (const auto& it : diff.items) {
            if (it.changeType == QLatin1String("Added")) ++added;
            else if (it.changeType == QLatin1String("Modified")) ++modified;
            else if (it.changeType == QLatin1String("Removed")) ++removed;
        }
        body += QStringLiteral("<h2>Comparison vs. Previous Baseline (%1)</h2>\n").arg(htmlEsc(diff.baseLabel));
        body += QStringLiteral(
            "<table class=\"kpi-table\"><tr>"
            "<td><span class=\"kpi-value\">%1</span><span class=\"kpi-label\">Added</span></td>"
            "<td><span class=\"kpi-value\">%2</span><span class=\"kpi-label\">Modified</span></td>"
            "<td><span class=\"kpi-value\">%3</span><span class=\"kpi-label\">Removed</span></td>"
            "<td><span class=\"kpi-value\">%4</span><span class=\"kpi-label\">Unchanged</span></td>"
            "</tr></table>\n")
            .arg(added).arg(modified).arg(removed).arg(diff.unchangedCount);

        if (!diff.items.isEmpty()) {
            body += QStringLiteral(
                "<table><thead><tr>"
                "<th>Artifact ID</th><th>Type</th><th>Title</th><th>Change</th>"
                "<th>Version</th><th>Status</th><th>Changed Fields</th>"
                "</tr></thead><tbody>\n");
            for (const auto& it : diff.items) {
                const QString verTransition = (it.oldVersion.isEmpty() && it.newVersion.isEmpty())
                    ? QStringLiteral("—")
                    : QStringLiteral("%1 -> %2").arg(
                          it.oldVersion.isEmpty() ? QStringLiteral("—") : it.oldVersion,
                          it.newVersion.isEmpty() ? QStringLiteral("—") : it.newVersion);
                const QString statusTransition = (it.oldStatus.isEmpty() && it.newStatus.isEmpty())
                    ? QStringLiteral("—")
                    : QStringLiteral("%1 -> %2").arg(
                          it.oldStatus.isEmpty() ? QStringLiteral("—") : it.oldStatus,
                          it.newStatus.isEmpty() ? QStringLiteral("—") : it.newStatus);
                body += QStringLiteral(
                    "<tr><td class=\"mono\">%1</td><td>%2</td><td>%3</td><td>%4</td>"
                    "<td>%5</td><td>%6</td><td class=\"mono\">%7</td></tr>\n")
                    .arg(htmlEsc(it.artifactId),
                         htmlEsc(it.artifactType),
                         htmlEsc(it.title),
                         htmlBadge(it.changeType),
                         htmlEsc(verTransition),
                         htmlEsc(statusTransition),
                         htmlEsc(it.changedFields.join(QStringLiteral(", "))));
            }
            body += QStringLiteral("</tbody></table>\n");
        }
    }

    body += QStringLiteral("<h2>Artifact Snapshot Inventory</h2>\n"
                           "<table><thead><tr>"
                           "<th>Artifact ID</th><th>Type</th><th>Project</th><th>Title</th>"
                           "<th>Version</th><th>Status</th><th>Priority</th><th>Owner</th><th>Links</th><th>SHA-256</th>"
                           "</tr></thead><tbody>\n");
    for (const auto& e : baseline.entries) {
        body += QStringLiteral(
            "<tr><td class=\"mono\">%1</td><td>%2</td><td>%3</td><td>%4</td>"
            "<td>%5</td><td>%6</td><td>%7</td><td>%8</td><td>%9</td><td class=\"mono\">%10</td></tr>\n")
            .arg(htmlEsc(e.artifactId),
                 htmlEsc(e.artifactType),
                 htmlEsc(e.projectPath.isEmpty() ? QStringLiteral("Root") : e.projectPath),
                 htmlEsc(e.title),
                 htmlEsc(e.version),
                 htmlBadge(e.status),
                 htmlEsc(e.priority.isEmpty() ? QStringLiteral("—") : e.priority),
                 htmlEsc(e.owner.isEmpty() ? QStringLiteral("—") : e.owner),
                 QString::number(e.linkCount),
                 htmlEsc(e.contentSha256.left(12)));
    }
    body += QStringLiteral("</tbody></table>\n");

    return wrapHtmlDocument(docTitle, subtitle, body);
}

// ===========================================================================
// File Write & PDF Export
// ===========================================================================
bool ExportService::writeTextFile(const QString& filePath,
                                  const QString& content,
                                  QString* errorOut) {
    if (filePath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Output file path is empty.");
        return false;
    }

    const QFileInfo fi(filePath);
    if (!fi.dir().exists() && !QDir().mkpath(fi.dir().absolutePath())) {
        if (errorOut) *errorOut = QStringLiteral("Failed to create parent directory: %1").arg(fi.dir().absolutePath());
        return false;
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }

    const QByteArray utf8 = content.toUtf8();
    if (file.write(utf8) != utf8.size()) {
        if (errorOut) *errorOut = file.errorString();
        file.cancelWriting();
        return false;
    }

    if (!file.commit()) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    return true;
}

bool ExportService::exportHtmlToPdf(const QString& html,
                                    const QString& pdfPath,
                                    const QString& documentTitle,
                                    QString* errorOut) {
    if (QGuiApplication::instance() == nullptr) {
        if (errorOut) {
            *errorOut = QStringLiteral("PDF export requires an active QGuiApplication instance.");
        }
        return false;
    }

    if (pdfPath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("PDF output path is empty.");
        return false;
    }

    const QFileInfo fi(pdfPath);
    if (!fi.dir().exists() && !QDir().mkpath(fi.dir().absolutePath())) {
        if (errorOut) *errorOut = QStringLiteral("Failed to create PDF output directory: %1").arg(fi.dir().absolutePath());
        return false;
    }

    {
        QPdfWriter writer(pdfPath);
        writer.setPageLayout(QPageLayout(
            QPageSize(QPageSize::A4),
            QPageLayout::Portrait,
            QMarginsF(14.0, 14.0, 14.0, 14.0),
            QPageLayout::Millimeter));
        writer.setResolution(150);
        if (!documentTitle.isEmpty()) {
            writer.setTitle(documentTitle);
        }
        writer.setCreator(QStringLiteral("Advanced-PLM"));

        QTextDocument doc;
        doc.setHtml(html);
        doc.print(&writer);
    }

    const QFileInfo outInfo(pdfPath);
    if (!outInfo.exists() || outInfo.size() <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Failed to write PDF file: %1").arg(pdfPath);
        return false;
    }

    return true;
}

} // namespace plm
