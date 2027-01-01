#include "core/service/InheritanceService.h"

namespace plm {

ProjectConfig InheritanceService::resolveConfig(const ProjectConfig& parentEffective,
                                                const ProjectConfig& childRaw) {
    ProjectConfig eff = childRaw;
    if (!childRaw.inherits) {
        return eff;
    }

    if (eff.templateName.isEmpty()) eff.templateName = parentEffective.templateName;
    if (eff.disciplines.isEmpty()) eff.disciplines = parentEffective.disciplines;
    if (eff.subsystems.isEmpty()) eff.subsystems = parentEffective.subsystems;
    if (eff.programIncrements.isEmpty()) eff.programIncrements = parentEffective.programIncrements;
    if (eff.sprints.isEmpty()) eff.sprints = parentEffective.sprints;
    if (eff.workItemStatuses.isEmpty()) eff.workItemStatuses = parentEffective.workItemStatuses;

    // Map inheritance: start from parent and overlay child overrides
    {
        auto merged = parentEffective.fmeaSeverityScale;
        for (auto it = childRaw.fmeaSeverityScale.cbegin(); it != childRaw.fmeaSeverityScale.cend(); ++it) {
            merged.insert(it.key(), it.value());
        }
        eff.fmeaSeverityScale = merged;
    }
    {
        auto merged = parentEffective.fmeaOccurrenceScale;
        for (auto it = childRaw.fmeaOccurrenceScale.cbegin(); it != childRaw.fmeaOccurrenceScale.cend(); ++it) {
            merged.insert(it.key(), it.value());
        }
        eff.fmeaOccurrenceScale = merged;
    }
    {
        auto merged = parentEffective.fmeaDetectionScale;
        for (auto it = childRaw.fmeaDetectionScale.cbegin(); it != childRaw.fmeaDetectionScale.cend(); ++it) {
            merged.insert(it.key(), it.value());
        }
        eff.fmeaDetectionScale = merged;
    }
    {
        auto merged = parentEffective.customDefaults;
        for (auto it = childRaw.customDefaults.cbegin(); it != childRaw.customDefaults.cend(); ++it) {
            merged.insert(it.key(), it.value());
        }
        eff.customDefaults = merged;
    }

    return eff;
}

static void resolveChildren(ProjectNode& parent) {
    for (auto& child : parent.subprojects) {
        child.effectiveConfig = InheritanceService::resolveConfig(parent.effectiveConfig, child.rawConfig);
        resolveChildren(child);
    }
}

void InheritanceService::resolveTree(ProjectNode& root) {
    root.effectiveConfig = root.rawConfig;
    resolveChildren(root);
}

InheritanceFieldMap InheritanceService::inspectInheritance(const ProjectNode& node,
                                                           const ProjectNode* parentNode) {
    InheritanceFieldMap map;
    if (!parentNode || !node.rawConfig.inherits) {
        return map;
    }

    map.disciplinesInherited = node.rawConfig.disciplines.isEmpty();
    map.subsystemsInherited = node.rawConfig.subsystems.isEmpty();
    map.sprintsInherited = node.rawConfig.sprints.isEmpty();
    map.programIncrementsInherited = node.rawConfig.programIncrements.isEmpty();
    map.workItemStatusesInherited = node.rawConfig.workItemStatuses.isEmpty();
    map.fmeaScalesInherited = node.rawConfig.fmeaSeverityScale.isEmpty() &&
                              node.rawConfig.fmeaOccurrenceScale.isEmpty() &&
                              node.rawConfig.fmeaDetectionScale.isEmpty();
    return map;
}

} // namespace plm
