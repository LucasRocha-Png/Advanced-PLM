#pragma once

#include <QString>

namespace plm {

class WorkspaceService;

class ArtifactHoverHelper {
public:
    static QString buildRichHoverHtml(const WorkspaceService* ws, const QString& artifactId);
};

} // namespace plm
