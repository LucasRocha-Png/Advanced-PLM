#pragma once

#include "ui/dashboard/DashboardWidgetBase.h"

namespace plm {

// Category 6 — Risk, Safety & Traceability (4 widgets)
DashboardWidgetBase* createFmeaRiskMatrixWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createFmeaHighRiskWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createTraceabilityAttentionWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createTraceabilitySummaryWidget(const QString& id, QWidget* parent);

// Category 7 — Activity, Problems, Git & Quick Search (4 widgets)
DashboardWidgetBase* createActivityFeedWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createProblemsSummaryWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createGitStatusWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createQuickSearchWidget(const QString& id, QWidget* parent);

} // namespace plm
