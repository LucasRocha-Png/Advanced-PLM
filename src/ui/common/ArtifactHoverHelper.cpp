#include "ui/common/ArtifactHoverHelper.h"
#include "core/model/ArtifactSchema.h"
#include "core/service/WorkspaceService.h"

#include <QCoreApplication>

namespace plm {

QString ArtifactHoverHelper::buildRichHoverHtml(const WorkspaceService* ws, const QString& artifactId) {
    if (!ws || !ws->isOpen() || artifactId.isEmpty()) return {};
    const auto sum = ws->index().findArtifact(artifactId);
    if (!sum) return artifactId;

    const auto out = ws->index().outgoingLinks(artifactId);
    const auto in = ws->index().incomingLinks(artifactId);
    int suspects = 0;
    for (const auto& l : out) if (l.suspect) ++suspects;
    for (const auto& l : in) if (l.suspect) ++suspects;

    QString snippet;
    if (sum->type == ArtifactType::Requirement) {
        if (auto r = ws->repo().loadRequirement(sum->projectPath, artifactId)) {
            QStringList lines;
            if (!r->specLevel.trimmed().isEmpty()) {
                lines << QStringLiteral("%1: %2")
                             .arg(QCoreApplication::translate("plm::Core", "Spec Level"),
                                  requirementSpecDocTypeDisplayName(r->specLevel));
            }
            if (!r->statement.trimmed().isEmpty()) {
                lines << r->statement.left(220);
            }
            snippet = lines.join(QStringLiteral("\n"));
        }
    } else if (sum->type == ArtifactType::WorkItem) {
        if (auto w = ws->repo().loadWorkItem(sum->projectPath, artifactId)) {
            QStringList lines;
            if (normalizeWorkItemType(w->workItemType) == QLatin1String("ChangeRequest") &&
                !w->changeOrderKind.trimmed().isEmpty()) {
                lines << QStringLiteral("%1: %2")
                             .arg(QCoreApplication::translate("plm::Core", "Change Order Kind"),
                                  workItemChangeOrderKindDisplayName(w->changeOrderKind));
            }
            if (!w->description.trimmed().isEmpty()) {
                lines << w->description.left(220);
            }
            snippet = lines.join(QStringLiteral("\n"));
        }
    } else if (sum->type == ArtifactType::TestBuild) {
        if (auto b = ws->repo().loadTestBuild(sum->projectPath, artifactId)) {
            QStringList lines;
            if (!b->hardwareRev.trimmed().isEmpty() || !b->firmwareRev.trimmed().isEmpty()) {
                lines << QStringLiteral("HW: %1 | FW/SW: %2")
                             .arg(b->hardwareRev.trimmed().isEmpty() ? QStringLiteral("—") : b->hardwareRev.trimmed(),
                                  b->firmwareRev.trimmed().isEmpty() ? QStringLiteral("—") : b->firmwareRev.trimmed());
            }
            if (!b->releaseDate.trimmed().isEmpty()) {
                lines << QStringLiteral("%1: %2")
                             .arg(QCoreApplication::translate("plm::Core", "Release Date"),
                                  b->releaseDate.trimmed());
            }
            if (!b->notes.trimmed().isEmpty()) {
                lines << b->notes.left(180);
            }
            snippet = lines.join(QStringLiteral("\n"));
        }
    } else if (sum->type == ArtifactType::Milestone) {
        const auto milestones = ws->collectMilestones(sum->projectPath, false);
        for (const auto& ms : milestones) {
            if (ms.id == artifactId) {
                QStringList lines;
                if (!ms.milestoneType.trimmed().isEmpty()) {
                    lines << QStringLiteral("%1: %2")
                                 .arg(QCoreApplication::translate("plm::Core", "Milestone Type"),
                                      milestoneTypeDisplayName(ms.milestoneType));
                }
                if (!ms.targetDate.trimmed().isEmpty()) {
                    lines << QStringLiteral("%1: %2")
                                 .arg(QCoreApplication::translate("plm::Core", "Target Date"),
                                      ms.targetDate.trimmed());
                }
                if (!ms.description.trimmed().isEmpty()) {
                    lines << ms.description.left(180);
                }
                snippet = lines.join(QStringLiteral("\n"));
                break;
            }
        }
    } else if (sum->type == ArtifactType::Sprint) {
        const auto sprints = ws->collectSprints(sum->projectPath, false);
        for (const auto& sp : sprints) {
            if (sp.id == artifactId) {
                QStringList lines;
                if (!sp.startDate.trimmed().isEmpty() || !sp.endDate.trimmed().isEmpty()) {
                    lines << QStringLiteral("%1: %2 → %3")
                                 .arg(QCoreApplication::translate("plm::Core", "Window"),
                                      sp.startDate.trimmed(), sp.endDate.trimmed());
                }
                lines << QStringLiteral("%1: %2 h")
                             .arg(QCoreApplication::translate("plm::Core", "Capacity"))
                             .arg(sp.capacityHours, 0, 'f', 1);
                if (!sp.goal.trimmed().isEmpty()) {
                    lines << sp.goal.left(180);
                }
                snippet = lines.join(QStringLiteral("\n"));
                break;
            }
        }
    } else if (sum->type == ArtifactType::FmeaItem) {
        if (auto f = ws->repo().loadFmeaItem(sum->projectPath, artifactId)) {
            const QString fmeaType = f->fmeaType.trimmed().isEmpty() ? QStringLiteral("DFMEA") : f->fmeaType.trimmed();
            QStringList lines;
            lines << QStringLiteral("%1: %2")
                         .arg(QCoreApplication::translate("plm::Core", "FMEA Type"),
                              fmeaTypeDisplayName(fmeaType));
            lines << QStringLiteral("%1: %2 | S=%3 O=%4 D=%5 | RPN=%6 (%7)")
                         .arg(QCoreApplication::translate("plm::Core", "Risk Status"),
                              f->riskStatus)
                         .arg(f->severity)
                         .arg(f->occurrence)
                         .arg(f->detection)
                         .arg(f->rpn())
                         .arg(f->actionPriority());
            if (f->hasPostEvaluation()) {
                lines << QStringLiteral("%1: S=%2 O=%3 D=%4 | RPN=%5 (%6)")
                             .arg(QCoreApplication::translate("plm::Core", "Post-Mitigation"))
                             .arg(f->postSeverity)
                             .arg(f->postOccurrence)
                             .arg(f->postDetection)
                             .arg(f->postRpn())
                             .arg(f->postActionPriority());
            }
            const auto linkedMits = ws->mitigationsForFmeaItem(artifactId);
            if (!linkedMits.isEmpty()) {
                QStringList mitIds;
                for (const auto& m : linkedMits) {
                    mitIds << QStringLiteral("%1 [%2]").arg(m.id, m.status);
                }
                lines << QStringLiteral("%1 (%2): %3")
                             .arg(QCoreApplication::translate("plm::Core", "Mitigations"))
                             .arg(linkedMits.size())
                             .arg(mitIds.join(QStringLiteral(", ")));
            } else {
                lines << QCoreApplication::translate("plm::Core", "Mitigations: None linked");
            }
            if (!f->failureCause.trimmed().isEmpty()) {
                lines << QStringLiteral("%1: %2")
                             .arg(QCoreApplication::translate("plm::Core", "Cause"),
                                  f->failureCause.left(140));
            }
            snippet = lines.join(QStringLiteral("\n"));
        }
    } else if (sum->type == ArtifactType::FmeaMitigation) {
        if (auto m = ws->repo().loadFmeaMitigation(sum->projectPath, artifactId)) {
            QStringList lines;
            lines << QStringLiteral("%1: %2 | %3: %4")
                         .arg(QCoreApplication::translate("plm::Core", "Mitigation Type"),
                              fmeaMitigationTypeDisplayName(m->mitigationType),
                              QCoreApplication::translate("plm::Core", "Control Strategy"),
                              fmeaControlStrategyDisplayName(m->controlStrategy));
            lines << QStringLiteral("%1: %2 | %3: %4 | %5: %6")
                         .arg(QCoreApplication::translate("plm::Core", "Status"),
                              fmeaMitigationStatusDisplayName(m->status),
                              QCoreApplication::translate("plm::Core", "Owner"),
                              m->owner.trimmed().isEmpty() ? QStringLiteral("—") : m->owner.trimmed(),
                              QCoreApplication::translate("plm::Core", "Target"),
                              m->targetDate.trimmed().isEmpty() ? QStringLiteral("—") : m->targetDate.trimmed());
            if (!m->completionDate.trimmed().isEmpty()) {
                lines << QStringLiteral("%1: %2")
                             .arg(QCoreApplication::translate("plm::Core", "Completed"),
                                  m->completionDate.trimmed());
            }
            const auto linkedModes = ws->fmeaItemsForMitigation(artifactId);
            if (!linkedModes.isEmpty()) {
                QStringList fmIds;
                for (const auto& f : linkedModes) {
                    fmIds << QStringLiteral("%1 (%2)").arg(f.id, f.failureMode.left(40));
                }
                lines << QStringLiteral("%1 (%2): %3")
                             .arg(QCoreApplication::translate("plm::Core", "Mitigates"))
                             .arg(linkedModes.size())
                             .arg(fmIds.join(QStringLiteral(", ")));
            }
            if (!m->recommendedAction.trimmed().isEmpty()) {
                lines << m->recommendedAction.left(160);
            }
            snippet = lines.join(QStringLiteral("\n"));
        }
    }

    QString html = QStringLiteral(
        "<div style='max-width:360px;'>"
        "<b>%1</b> — %2<br/>"
        "<small><b>%3:</b> %4 &nbsp;|&nbsp; <b>%5:</b> %6 &nbsp;|&nbsp; <b>v%7</b></small>")
        .arg(sum->id.toHtmlEscaped(),
             sum->title.toHtmlEscaped(),
             QCoreApplication::translate("plm::Core", "Type"),
             artifactTypeDisplayName(sum->type).toHtmlEscaped(),
             QCoreApplication::translate("plm::Core", "Status"),
             sum->status.toHtmlEscaped(),
             sum->version.toHtmlEscaped());

    html += QStringLiteral("<br/><small><b>%1:</b> %2 &nbsp;|&nbsp; <b>%3:</b> %4 in / %5 out%6</small>")
                .arg(QCoreApplication::translate("plm::Core", "Project"),
                     ws->projectDisplayLabel(sum->projectPath).toHtmlEscaped(),
                     QCoreApplication::translate("plm::Core", "Links"))
                .arg(in.size())
                .arg(out.size())
                .arg(suspects > 0 ? QStringLiteral(" <b style='color:#b26a00;'>(%1 SUSPECT)</b>").arg(suspects) : QString());

    if (!snippet.trimmed().isEmpty()) {
        html += QStringLiteral("<hr/><p>%1</p>").arg(snippet.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>")));
    }
    html += QStringLiteral("</div>");
    return html;
}

} // namespace plm
