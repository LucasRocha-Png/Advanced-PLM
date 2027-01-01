#pragma once

#include "ui/dashboard/DashboardWidgetBase.h"

namespace plm {

// Category 2 — Executive KPIs, Lifecycle & Governance (8 widgets)
DashboardWidgetBase* createKpiScorecardWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createMetricTileWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createLifecyclePhasesWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createGateReadinessWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createEngineeringHealthWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createMilestonesTrackerWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createSubprojectRollupWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createBaselinesListWidget(const QString& id, QWidget* parent);

} // namespace plm
