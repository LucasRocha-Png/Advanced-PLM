#include "core/service/WikiService.h"

#include <QCoreApplication>
#include <QDate>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace plm {

namespace {

struct FenceState {
    bool inFence = false;
    QChar fenceChar;
    int fenceLen = 0;

    // Returns true if this line opened, closed, or sits inside a fenced code block.
    bool processLine(const QString& rawLine) {
        static const QRegularExpression kOpenFence(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,})(.*)$)"));
        static const QRegularExpression kCloseFence(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,})\s*$)"));

        if (!inFence) {
            const auto m = kOpenFence.match(rawLine);
            if (m.hasMatch()) {
                const QString marker = m.captured(1);
                const QString info = m.captured(2);
                const QChar ch = marker.at(0);
                // Per CommonMark, backtick fence info strings cannot contain backticks
                if (ch != QLatin1Char('`') || !info.contains(QLatin1Char('`'))) {
                    inFence = true;
                    fenceChar = ch;
                    fenceLen = marker.size();
                    return true;
                }
            }
            return false;
        }

        const auto closeMatch = kCloseFence.match(rawLine);
        if (closeMatch.hasMatch()) {
            const QString marker = closeMatch.captured(1);
            if (marker.at(0) == fenceChar && marker.size() >= fenceLen) {
                inFence = false;
                fenceChar = QChar();
                fenceLen = 0;
            }
        }
        return true;
    }
};

QString slugifyHeading(const QString& title, int fallbackLine) {
    static const QRegularExpression kNonSlugChars(QStringLiteral(R"([^\p{L}\p{N}\s-])"));
    static const QRegularExpression kSpaceOrDash(QStringLiteral(R"([\s-]+)"));

    QString slug = title.toLower();
    slug.remove(kNonSlugChars);
    slug.replace(kSpaceOrDash, QStringLiteral("-"));
    while (slug.startsWith(QLatin1Char('-'))) slug.remove(0, 1);
    while (slug.endsWith(QLatin1Char('-'))) slug.chop(1);

    if (slug.isEmpty()) {
        slug = QStringLiteral("section-%1").arg(fallbackLine);
    }
    return slug;
}

QString stripTrailingAtxHashes(QString text) {
    text = text.trimmed();
    if (text.isEmpty()) {
        return text;
    }
    int end = text.size();
    while (end > 0 && text.at(end - 1) == QLatin1Char('#')) {
        --end;
    }
    if (end == 0) {
        return QString();
    }
    // Only strip trailing hashes if preceded by whitespace (CommonMark ATX rule)
    if (end < text.size() && text.at(end - 1).isSpace()) {
        return text.left(end).trimmed();
    }
    return text;
}

} // namespace

QList<WikiHeading> WikiService::extractHeadings(const QString& markdown) {
    static const QRegularExpression kAtxHeading(QStringLiteral(R"(^\s{0,3}(#{1,6})(?:[ \t]+(.*))?$)"));

    QList<WikiHeading> headings;
    QHash<QString, int> anchorCounts;
    FenceState fence;

    const QStringList lines = markdown.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }

        if (fence.processLine(line)) {
            continue;
        }

        const auto m = kAtxHeading.match(line);
        if (!m.hasMatch()) {
            continue;
        }

        const int level = m.captured(1).size();
        const QString title = stripTrailingAtxHashes(m.captured(2));
        if (title.isEmpty()) {
            continue;
        }

        const int lineNo = i + 1;
        const QString baseAnchor = slugifyHeading(title, lineNo);
        const int seen = anchorCounts.value(baseAnchor, 0);
        anchorCounts.insert(baseAnchor, seen + 1);

        WikiHeading h;
        h.level = level;
        h.title = title;
        h.lineNumber = lineNo;
        h.anchor = (seen == 0) ? baseAnchor : QStringLiteral("%1-%2").arg(baseAnchor).arg(seen);
        headings.append(h);
    }

    return headings;
}

QStringList WikiService::extractReferencedIds(const QString& markdown) {
    static const QRegularExpression kWikiLink(QStringLiteral(R"(\[\[([^\[\]\r\n]+)\]\])"));
    static const QRegularExpression kValidRef(QStringLiteral(R"(^[A-Za-z0-9_.:/-]+$)"));

    QSet<QString> unique;
    FenceState fence;

    const QStringList lines = markdown.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        if (fence.processLine(line)) {
            continue;
        }

        auto it = kWikiLink.globalMatch(line);
        while (it.hasNext()) {
            const auto m = it.next();
            QString raw = m.captured(1);
            const int pipeIdx = raw.indexOf(QLatin1Char('|'));
            if (pipeIdx >= 0) {
                raw = raw.left(pipeIdx);
            }
            const QString id = raw.trimmed();
            if (!id.isEmpty() && kValidRef.match(id).hasMatch()) {
                unique.insert(id);
            }
        }
    }

    QStringList out(unique.begin(), unique.end());
    out.sort();
    return out;
}

QList<WikiTemplateInfo> WikiService::availableTemplates() {
    const auto trCore = [](const char* s) { return QCoreApplication::translate("plm::Core", s); };
    return {
        {
            QStringLiteral("adr"),
            trCore("Architecture Decision Record (ADR)"),
            trCore("Document a key technical or architectural decision, alternatives evaluated, and consequences."),
            QStringLiteral("adr")
        },
        {
            QStringLiteral("design_doc"),
            trCore("Subsystem Design Document"),
            trCore("Structured engineering specification covering architecture, interfaces, budgets, risks, and verification."),
            QStringLiteral("design")
        },
        {
            QStringLiteral("gate_minutes"),
            trCore("Gate Review Minutes"),
            trCore("Formal phase gate review record with attendees, readiness criteria, waivers, and action items."),
            QStringLiteral("reviews")
        },
        {
            QStringLiteral("test_summary"),
            trCore("Verification Test Summary"),
            trCore("Test campaign executive summary capturing build configuration, pass/fail outcomes, anomalies, and sign-off."),
            QStringLiteral("verification")
        },
        {
            QStringLiteral("meeting_notes"),
            trCore("Engineering Meeting Notes"),
            trCore("Agenda, discussion notes, technical decisions, and tracked action items with owners and due dates."),
            QStringLiteral("meetings")
        }
    };
}

QString WikiService::renderTemplate(const QString& templateId,
                                    const QString& title,
                                    const QString& projectName) {
    const QString effectiveTitle = title.trimmed().isEmpty() ? QStringLiteral("Untitled Document") : title.trimmed();
    const QString projectLine = projectName.trimmed().isEmpty()
        ? QString()
        : QStringLiteral("- **Project:** %1\n").arg(projectName.trimmed());
    const QString today = QDate::currentDate().toString(Qt::ISODate);

    if (templateId == QLatin1String("adr")) {
        return QStringLiteral(
            "# %1\n\n"
            "%2"
            "- **Status:** Proposed\n"
            "- **Date:** %3\n"
            "- **Decision Makers:** _Add reviewers_\n"
            "- **Related Artifacts:** `[[REQ-001]]`, `[[TASK-001]]`\n\n"
            "## 1. Context & Problem Statement\n\n"
            "Describe the engineering context, constraints, and forces driving this decision.\n\n"
            "## 2. Decision Drivers\n\n"
            "- Safety / regulatory compliance\n"
            "- Mass, power, thermal, or cost targets\n"
            "- Manufacturability and maintainability\n\n"
            "## 3. Considered Options\n\n"
            "| Option | Pros | Cons | Estimated Risk |\n"
            "|--------|------|------|----------------|\n"
            "| Option A | | | |\n"
            "| Option B | | | |\n\n"
            "## 4. Decision Outcome\n\n"
            "**Chosen Option:** _Option A_, because ...\n\n"
            "## 5. Consequences & Traceability\n\n"
            "- **Positive:** ...\n"
            "- **Negative / Trade-offs:** ...\n"
            "- **Follow-up Actions:** Link implementing tasks (`[[TASK-ID]]`) and updated FMEA items (`[[FMEA-ID]]`).\n"
        ).arg(effectiveTitle, projectLine, today);
    }

    if (templateId == QLatin1String("design_doc")) {
        return QStringLiteral(
            "# %1\n\n"
            "%2"
            "- **Revision:** 1.0\n"
            "- **Date:** %3\n"
            "- **Owner:** _Lead Engineer_\n"
            "- **Status:** Draft\n\n"
            "## 1. Purpose & Scope\n\n"
            "Summarize the subsystem mission, physical/logical boundaries, and governing requirements (`[[REQ-001]]`).\n\n"
            "## 2. System Architecture & Functional Breakdown\n\n"
            "Describe major components, operating modes, and data/power/mechanical flows.\n\n"
            "## 3. Interfaces (Mechanical, Electrical, Software)\n\n"
            "| Interface | Connected Subsystem | Signal / Load / Protocol | Governing ICD / Req |\n"
            "|-----------|---------------------|--------------------------|---------------------|\n"
            "| IF-01 | | | `[[REQ-001]]` |\n\n"
            "## 4. Technical Budgets & Margins\n\n"
            "| Parameter | Target | Current Estimate | Margin | Notes |\n"
            "|-----------|--------|------------------|--------|-------|\n"
            "| Mass (kg) | | | | |\n"
            "| Power (W) | | | | |\n"
            "| Thermal (C) | | | | |\n\n"
            "## 5. Safety, Reliability & FMEA Summary\n\n"
            "Reference critical failure modes (`[[FMEA-001]]`) and key design mitigations.\n\n"
            "## 6. Verification & Validation Plan\n\n"
            "List verification test cases (`[[TC-001]]`), analyses, and inspection artifacts.\n"
        ).arg(effectiveTitle, projectLine, today);
    }

    if (templateId == QLatin1String("gate_minutes")) {
        return QStringLiteral(
            "# %1\n\n"
            "%2"
            "- **Review Date:** %3\n"
            "- **Gate / Phase:** _e.g. PDR / CDR_\n"
            "- **Chair / Reviewers:** _Add review board members_\n"
            "- **Gate Decision:** Pending\n\n"
            "## 1. Review Objectives & Scope\n\n"
            "State the baseline under review (`[[BL-001]]`) and phase exit objectives.\n\n"
            "## 2. Readiness Criteria Summary\n\n"
            "| Criterion | Target | Actual | Status | Notes |\n"
            "|-----------|--------|--------|--------|-------|\n"
            "| Approved Requirements | 100% | | | |\n"
            "| Requirement Test Coverage | >= 80% | | | |\n"
            "| Open High-AP FMEA Items | 0 | | | |\n"
            "| Unresolved Suspect Links | 0 | | | |\n\n"
            "## 3. Key Findings & Risks\n\n"
            "- _Record major findings, technical concerns, and linked risks (`[[FMEA-001]]`)._\n\n"
            "## 4. Approved Waivers & Conditions\n\n"
            "- _Document any formal waivers, expiration dates, and approval authority._\n\n"
            "## 5. Action Items (RIDs)\n\n"
            "| ID | Action | Owner | Due Date | Linked Task |\n"
            "|----|--------|-------|----------|-------------|\n"
            "| RID-01 | | | | `[[TASK-001]]` |\n"
        ).arg(effectiveTitle, projectLine, today);
    }

    if (templateId == QLatin1String("test_summary")) {
        return QStringLiteral(
            "# %1\n\n"
            "%2"
            "- **Date:** %3\n"
            "- **Test Plan:** `[[TP-001]]`\n"
            "- **Build / UUT Serial:** _HW Rev / FW Rev / Serial #_\n"
            "- **Test Lead:** _Engineer Name_\n\n"
            "## 1. Executive Summary\n\n"
            "Summarize overall verification readiness, test environment, and pass/fail verdict.\n\n"
            "## 2. Test Results Overview\n\n"
            "| Metric | Count |\n"
            "|--------|-------|\n"
            "| Planned Test Cases | 0 |\n"
            "| Passed | 0 |\n"
            "| Conditional Pass | 0 |\n"
            "| Failed | 0 |\n"
            "| Blocked | 0 |\n"
            "| Not Run | 0 |\n\n"
            "## 3. Detailed Case Outcomes\n\n"
            "| Test Case | Requirement(s) | Result | Measured Value / Evidence | Defect |\n"
            "|-----------|----------------|--------|---------------------------|--------|\n"
            "| `[[TC-001]]` | `[[REQ-001]]` | NotRun | | |\n\n"
            "## 4. Anomalies, Deviations & Open Defects\n\n"
            "- _List any test deviations, environmental anomalies, and linked defects (`[[BUG-001]]`)._\n\n"
            "## 5. Conclusion & Sign-Off\n\n"
            "- [ ] All safety-critical requirements verified\n"
            "- [ ] Evidence logs archived and attached\n"
            "- [ ] Release / next-stage recommendation recorded\n"
        ).arg(effectiveTitle, projectLine, today);
    }

    if (templateId == QLatin1String("meeting_notes")) {
        return QStringLiteral(
            "# %1\n\n"
            "%2"
            "- **Date:** %3\n"
            "- **Facilitator:** _Name_\n"
            "- **Attendees:** _List attendees_\n\n"
            "## 1. Agenda\n\n"
            "1. Status update & schedule checkpoints\n"
            "2. Open technical blockers & risks\n"
            "3. Decisions & next steps\n\n"
            "## 2. Discussion Notes\n\n"
            "- _Capture key technical discussion points and reference related artifacts (`[[REQ-001]]`, `[[TASK-001]]`)._\n\n"
            "## 3. Decisions Made\n\n"
            "- **Decision 1:** _Summary and rationale_\n\n"
            "## 4. Action Items\n\n"
            "| Action | Owner | Due Date | Status | Artifact |\n"
            "|--------|-------|----------|--------|----------|\n"
            "| | | | Open | `[[TASK-001]]` |\n"
        ).arg(effectiveTitle, projectLine, today);
    }

    // Fallback generic template
    return QStringLiteral(
        "# %1\n\n"
        "%2"
        "- **Date:** %3\n\n"
        "## Overview\n\n"
        "Add engineering notes and link artifacts using `[[ARTIFACT-ID]]` syntax.\n"
    ).arg(effectiveTitle, projectLine, today);
}

} // namespace plm
