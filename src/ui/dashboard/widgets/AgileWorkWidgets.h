#pragma once

#include "ui/dashboard/DashboardWidgetBase.h"

namespace plm {

// Category 3 — Agile Planning & Work Items (IBM EWM / RTC) (8 widgets)
DashboardWidgetBase* createWorkItemsQueryWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createMyWorkWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createSprintSummaryWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createSprintBurndownChartWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createVelocityChartWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createWorkDistributionChartWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createWsjfBacklogWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createEcrDefectWatchWidget(const QString& id, QWidget* parent);

} // namespace plm
