#include "ui/common/ArtifactHoverHelper.h"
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
            snippet = r->statement.left(220);
        }
    } else if (sum->type == ArtifactType::WorkItem) {
        if (auto w = ws->repo().loadWorkItem(sum->projectPath, artifactId)) {
            snippet = w->description.left(220);
        }
    } else if (sum->type == ArtifactType::FmeaItem) {
        if (auto f = ws->repo().loadFmeaItem(sum->projectPath, artifactId)) {
            snippet = QStringLiteral("%1 | RPN=%2 (%3)").arg(f->failureCause, QString::number(f->rpn()), f->actionPriority());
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
        html += QStringLiteral("<hr/><p>%1</p>").arg(snippet.toHtmlEscaped());
    }
    html += QStringLiteral("</div>");
    return html;
}

} // namespace plm
