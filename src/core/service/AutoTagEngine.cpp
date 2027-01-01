#include "core/service/AutoTagEngine.h"

#include <QCoreApplication>
#include <QSet>

namespace plm {
namespace {

QString trEngine(const char* text) {
    return QCoreApplication::translate("plm::AutoTagEngine", text);
}

QDate parseIsoDatePrefix(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.size() < 10) return {};
    return QDate::fromString(trimmed.left(10), Qt::ISODate);
}

QDate effectiveLastDate(const QString& updatedAt, const QString& createdAt) {
    const QDate u = parseIsoDatePrefix(updatedAt);
    if (u.isValid()) return u;
    return parseIsoDatePrefix(createdAt);
}

bool eqIgnoreCase(const QString& a, const char* b) {
    return a.trimmed().compare(QLatin1String(b), Qt::CaseInsensitive) == 0;
}

TagBadge makeAutoBadge(const char* id,
                       const QString& label,
                       const QString& tooltip,
                       const char* category) {
    TagBadge b;
    b.id = QLatin1String(id);
    b.label = label;
    b.tooltip = tooltip;
    b.isAuto = true;
    b.category = QLatin1String(category);
    return b;
}

void evaluateDueDates(QList<TagBadge>& out,
                      const QString& dateStr,
                      const AutoTagConfig& cfg,
                      const QDate& today,
                      bool forceMissed = false) {
    const QDate due = parseIsoDatePrefix(dateStr);
    const bool isOverdue = (due.isValid() && due < today) || forceMissed;
    if (cfg.overdue && isOverdue) {
        const QString tip = due.isValid()
            ? trEngine("Due date %1 is %2 day(s) past due.")
                  .arg(due.toString(Qt::ISODate))
                  .arg(due.daysTo(today))
            : trEngine("Item is marked as missed.");
        out.append(makeAutoBadge("overdue", trEngine("Overdue"), tip, "danger"));
        return;
    }
    if (cfg.dueSoon && !isOverdue && due.isValid()) {
        const qint64 daysLeft = today.daysTo(due);
        if (daysLeft >= 0 && daysLeft <= cfg.dueSoonDays) {
            const QString tip = (daysLeft == 0)
                ? trEngine("Due today (%1).").arg(due.toString(Qt::ISODate))
                : trEngine("Due on %1 (in %2 day(s)).")
                      .arg(due.toString(Qt::ISODate))
                      .arg(daysLeft);
            out.append(makeAutoBadge("due_soon", trEngine("Due Soon"), tip, "warning"));
        }
    }
}

void evaluateStale(QList<TagBadge>& out,
                   const QString& updatedAt,
                   const QString& createdAt,
                   const AutoTagConfig& cfg,
                   const QDate& today) {
    if (!cfg.stale) return;
    const QDate last = effectiveLastDate(updatedAt, createdAt);
    if (!last.isValid()) return;
    const qint64 ageDays = last.daysTo(today);
    if (ageDays >= cfg.staleDays) {
        out.append(makeAutoBadge(
            "stale",
            trEngine("Stale"),
            trEngine("No updates for %1 day(s) (last activity %2).")
                .arg(ageDays)
                .arg(last.toString(Qt::ISODate)),
            "muted"));
    }
}

} // namespace

QList<TagBadge> AutoTagEngine::evaluateWorkItem(const WorkItem& w,
                                                const AutoTagConfig& cfg,
                                                bool /*hasAnyLink*/,
                                                bool hasSuspectLink,
                                                const QDate& today) {
    QList<TagBadge> out;
    if (!cfg.enabled) return out;

    const bool open = !eqIgnoreCase(w.status, "Resolved")
                   && !eqIgnoreCase(w.status, "Verified")
                   && !eqIgnoreCase(w.status, "Closed")
                   && !eqIgnoreCase(w.status, "Deferred");

    if (open) {
        evaluateDueDates(out, w.dueDate, cfg, today);
    }

    if (cfg.blocked && eqIgnoreCase(w.status, "Blocked")) {
        out.append(makeAutoBadge(
            "blocked",
            trEngine("Blocked"),
            trEngine("Status is Blocked."),
            "blocked"));
    }

    const bool isCriticalPriority = eqIgnoreCase(w.priority, "Critical") || eqIgnoreCase(w.priority, "P1-Critical");
    const bool isCriticalSeverity = eqIgnoreCase(w.severity, "Critical") || eqIgnoreCase(w.severity, "Blocker");
    if (cfg.highRisk && open && (isCriticalPriority || isCriticalSeverity)) {
        out.append(makeAutoBadge(
            "high_risk",
            trEngine("High Risk"),
            trEngine("Open item has critical priority or severity (%1 / %2).")
                .arg(w.priority, w.severity),
            "risk"));
    }

    if (cfg.suspectLink && hasSuspectLink) {
        out.append(makeAutoBadge(
            "suspect_link",
            trEngine("Suspect Link"),
            trEngine("Linked artifact changed since the traceability link was last reviewed."),
            "suspect"));
    }

    if (cfg.unassigned && open && w.owner.trimmed().isEmpty()) {
        out.append(makeAutoBadge(
            "unassigned",
            trEngine("Unassigned"),
            trEngine("Open work item has no assigned owner."),
            "muted"));
    }

    if (open) {
        evaluateStale(out, w.updatedAt, w.createdAt, cfg, today);
    }

    return out;
}

QList<TagBadge> AutoTagEngine::evaluateRequirement(const Requirement& r,
                                                   const AutoTagConfig& cfg,
                                                   bool hasAnyLink,
                                                   bool hasSuspectLink,
                                                   const QDate& today) {
    QList<TagBadge> out;
    if (!cfg.enabled) return out;

    const bool isHeading = eqIgnoreCase(r.itemKind, "Heading") || eqIgnoreCase(r.reqType, "Heading");
    const bool isInactive = eqIgnoreCase(r.status, "Obsolete") || eqIgnoreCase(r.status, "Rejected");

    const bool highSafety = eqIgnoreCase(r.safetyLevel, "ASIL-C")
                         || eqIgnoreCase(r.safetyLevel, "ASIL-D")
                         || eqIgnoreCase(r.safetyLevel, "DAL-A")
                         || eqIgnoreCase(r.safetyLevel, "DAL-B")
                         || eqIgnoreCase(r.safetyLevel, "SIL-3")
                         || eqIgnoreCase(r.safetyLevel, "SIL-4");
    const bool criticalPrio = eqIgnoreCase(r.priority, "Critical");
    if (cfg.highRisk && !isHeading && !isInactive && (highSafety || criticalPrio)) {
        out.append(makeAutoBadge(
            "high_risk",
            trEngine("High Risk"),
            highSafety
                ? trEngine("Requirement carries high safety integrity level (%1).").arg(r.safetyLevel)
                : trEngine("Requirement has Critical priority."),
            "risk"));
    }

    if (cfg.suspectLink && hasSuspectLink) {
        out.append(makeAutoBadge(
            "suspect_link",
            trEngine("Suspect Link"),
            trEngine("Linked artifact changed since the traceability link was last reviewed."),
            "suspect"));
    }

    if (cfg.untraced && !isHeading && !isInactive && !hasAnyLink && r.links.isEmpty()) {
        out.append(makeAutoBadge(
            "untraced",
            trEngine("Untraced"),
            trEngine("Requirement has no incoming or outgoing traceability links."),
            "untraced"));
    }

    if (!isHeading && !isInactive && (eqIgnoreCase(r.status, "Draft") || eqIgnoreCase(r.status, "InReview"))) {
        evaluateStale(out, r.updatedAt, r.createdAt, cfg, today);
    }

    return out;
}

QList<TagBadge> AutoTagEngine::evaluateTestCase(const TestCase& tc,
                                                const AutoTagConfig& cfg,
                                                bool hasAnyLink,
                                                bool hasSuspectLink,
                                                const QDate& today) {
    QList<TagBadge> out;
    if (!cfg.enabled) return out;

    const bool active = !eqIgnoreCase(tc.status, "Deprecated");

    if (cfg.suspectLink && hasSuspectLink) {
        out.append(makeAutoBadge(
            "suspect_link",
            trEngine("Suspect Link"),
            trEngine("Linked requirement or artifact changed since last verification review."),
            "suspect"));
    }

    if (cfg.untraced && active && !hasAnyLink && tc.links.isEmpty()) {
        out.append(makeAutoBadge(
            "untraced",
            trEngine("Untraced"),
            trEngine("Test case has no traceability links to requirements or work items."),
            "untraced"));
    }

    if (eqIgnoreCase(tc.status, "Draft") || eqIgnoreCase(tc.status, "ReadyForReview")) {
        evaluateStale(out, tc.updatedAt, tc.createdAt, cfg, today);
    }

    return out;
}

QList<TagBadge> AutoTagEngine::evaluateFmeaItem(const FmeaItem& f,
                                                const AutoTagConfig& cfg,
                                                bool /*hasAnyLink*/,
                                                bool hasSuspectLink,
                                                const QDate& today) {
    QList<TagBadge> out;
    if (!cfg.enabled) return out;

    const bool open = !eqIgnoreCase(f.riskStatus, "Mitigated")
                   && !eqIgnoreCase(f.riskStatus, "Accepted");

    if (cfg.highRisk && f.isHighRiskOpen()) {
        const QString ap = f.effectiveActionPriority();
        const int rpn = f.hasPostEvaluation() ? f.postRpn() : f.rpn();
        out.append(makeAutoBadge(
            "high_risk",
            trEngine("High Risk"),
            trEngine("Open FMEA failure mode has %1 Action Priority (RPN %2).").arg(ap).arg(rpn),
            "risk"));
    }

    if (cfg.suspectLink && hasSuspectLink) {
        out.append(makeAutoBadge(
            "suspect_link",
            trEngine("Suspect Link"),
            trEngine("Linked artifact changed since the traceability link was last reviewed."),
            "suspect"));
    }

    if (open) {
        evaluateStale(out, f.updatedAt, f.createdAt, cfg, today);
    }

    return out;
}

QList<TagBadge> AutoTagEngine::evaluateFmeaMitigation(const FmeaMitigation& m,
                                                      const AutoTagConfig& cfg,
                                                      bool hasAnyLink,
                                                      bool hasSuspectLink,
                                                      const QDate& today) {
    QList<TagBadge> out;
    if (!cfg.enabled) return out;

    const bool open = !m.isClosed();

    if (open) {
        evaluateDueDates(out, m.targetDate, cfg, today);
    }

    if (cfg.suspectLink && hasSuspectLink) {
        out.append(makeAutoBadge(
            "suspect_link",
            trEngine("Suspect Link"),
            trEngine("Linked failure mode or verification artifact changed since last review."),
            "suspect"));
    }

    if (cfg.untraced && open && !hasAnyLink && m.links.isEmpty()) {
        out.append(makeAutoBadge(
            "untraced",
            trEngine("Untraced"),
            trEngine("FMEA mitigation has no traceability links to failure modes, tasks, or test cases."),
            "untraced"));
    }

    if (cfg.unassigned && open && m.owner.trimmed().isEmpty()) {
        out.append(makeAutoBadge(
            "unassigned",
            trEngine("Unassigned"),
            trEngine("Open FMEA mitigation action has no assigned owner."),
            "muted"));
    }

    if (open) {
        evaluateStale(out, m.updatedAt, m.createdAt, cfg, today);
    }

    return out;
}

QList<TagBadge> AutoTagEngine::evaluateMilestone(const Milestone& m,
                                                 const AutoTagConfig& cfg,
                                                 const QDate& today) {
    QList<TagBadge> out;
    if (!cfg.enabled) return out;

    const bool open = !eqIgnoreCase(m.status, "Completed");
    const bool missed = eqIgnoreCase(m.status, "Missed");

    if (open) {
        evaluateDueDates(out, m.targetDate, cfg, today, missed);
    }

    if (cfg.highRisk && open && eqIgnoreCase(m.status, "AtRisk")) {
        out.append(makeAutoBadge(
            "high_risk",
            trEngine("High Risk"),
            trEngine("Milestone status is At Risk."),
            "risk"));
    }

    if (cfg.unassigned && open && m.owner.trimmed().isEmpty()) {
        out.append(makeAutoBadge(
            "unassigned",
            trEngine("Unassigned"),
            trEngine("Milestone has no assigned owner."),
            "muted"));
    }

    return out;
}

QList<TagBadge> AutoTagEngine::mergeTags(const QStringList& manualTags,
                                         const QList<TagBadge>& autoTags) {
    QList<TagBadge> out = autoTags;
    QSet<QString> seenManual;
    for (const QString& raw : manualTags) {
        const QString t = raw.trimmed();
        if (t.isEmpty()) continue;
        const QString key = t.toLower();
        if (seenManual.contains(key)) continue;
        seenManual.insert(key);

        TagBadge b;
        b.id = t;
        b.label = t;
        b.tooltip = trEngine("Manual tag: %1").arg(t);
        b.isAuto = false;
        b.category = QStringLiteral("manual");
        out.append(b);
    }
    return out;
}

QString AutoTagEngine::toPlainText(const QList<TagBadge>& badges) {
    QStringList labels;
    labels.reserve(badges.size());
    for (const auto& b : badges) {
        if (!b.label.isEmpty()) labels.append(b.label);
    }
    return labels.join(QStringLiteral(", "));
}

QString AutoTagEngine::toFilterText(const QList<TagBadge>& badges) {
    QStringList parts;
    parts.reserve(badges.size() * 2);
    for (const auto& b : badges) {
        if (!b.label.isEmpty()) parts.append(b.label);
        if (!b.id.isEmpty() && b.id.compare(b.label, Qt::CaseInsensitive) != 0) {
            parts.append(b.id);
            if (b.id.contains(QLatin1Char('_'))) {
                QString spaced = b.id;
                spaced.replace(QLatin1Char('_'), QLatin1Char(' '));
                parts.append(spaced);
            }
        }
    }
    return parts.join(QStringLiteral(", "));
}

QStringList AutoTagEngine::allAutoTagLabels(const AutoTagConfig& cfg) {
    QStringList out;
    if (!cfg.enabled) return out;
    if (cfg.overdue)     out.append(trEngine("Overdue"));
    if (cfg.dueSoon)     out.append(trEngine("Due Soon"));
    if (cfg.blocked)     out.append(trEngine("Blocked"));
    if (cfg.highRisk)    out.append(trEngine("High Risk"));
    if (cfg.suspectLink) out.append(trEngine("Suspect Link"));
    if (cfg.untraced)    out.append(trEngine("Untraced"));
    if (cfg.unassigned)  out.append(trEngine("Unassigned"));
    if (cfg.stale)       out.append(trEngine("Stale"));
    return out;
}

} // namespace plm
