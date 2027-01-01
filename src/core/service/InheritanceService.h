#pragma once

#include "core/model/ProjectConfig.h"

namespace plm {

struct InheritanceFieldMap {
    bool disciplinesInherited = false;
    bool subsystemsInherited = false;
    bool sprintsInherited = false;
    bool programIncrementsInherited = false;
    bool workItemStatusesInherited = false;
    bool fmeaScalesInherited = false;
};

class InheritanceService {
public:
    static ProjectConfig resolveConfig(const ProjectConfig& parentEffective,
                                       const ProjectConfig& childRaw);
    static void resolveTree(ProjectNode& root);
    static InheritanceFieldMap inspectInheritance(const ProjectNode& node,
                                                  const ProjectNode* parentNode);
};

} // namespace plm
