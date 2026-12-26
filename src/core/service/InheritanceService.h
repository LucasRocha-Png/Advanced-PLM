#pragma once

#include "core/model/ProjectConfig.h"

namespace plm {

class InheritanceService {
public:
    static ProjectConfig resolveConfig(const ProjectConfig& parentEffective,
                                       const ProjectConfig& childRaw);
    static void resolveTree(ProjectNode& root);
};

} // namespace plm
