#pragma once

#include "core/model/DashboardConfig.h"
#include "core/model/ProjectConfig.h"

#include <QList>
#include <QString>

namespace plm {

struct DashboardTemplateInfo {
    QString id;
    QString name;
    QString description;
};

class DashboardTemplates {
public:
    static QList<DashboardTemplateInfo> availableTemplates();

    // Full 4-tab IBM ELM pre-configured Project Home (Overview, Execution & Sprints, Quality & V&V, Risk & Traceability)
    static DashboardConfig makeDefaultElmDashboard(const ProjectConfig* projCfg = nullptr);

    // Build a DashboardConfig from a template ID ("elm_default", "executive_home",
    // "agile_sprint", "requirements_doors", "verification_vv", "safety_fmea", "blank")
    static DashboardConfig createFromTemplate(const QString& templateId,
                                              const ProjectConfig* projCfg = nullptr);

    // Build a single new empty tab with a single empty drop slot
    static DashboardTab makeBlankTab(const QString& title);
};

} // namespace plm
