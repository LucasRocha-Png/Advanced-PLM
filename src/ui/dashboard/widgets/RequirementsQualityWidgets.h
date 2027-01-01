#pragma once

#include "ui/dashboard/DashboardWidgetBase.h"

namespace plm {

// Category 4 — Requirements Engineering (IBM DOORS Next) (3 widgets)
DashboardWidgetBase* createRequirementsQueryWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createRequirementsCoverageChartWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createReqSpecsOverviewWidget(const QString& id, QWidget* parent);

// Category 5 — Quality & Verification / V&V (IBM ETM) (3 widgets)
DashboardWidgetBase* createTestExecutionChartWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createTestPlansTrackerWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createFailedTestsWatchWidget(const QString& id, QWidget* parent);

} // namespace plm
