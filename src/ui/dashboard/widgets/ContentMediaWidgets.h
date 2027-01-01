#pragma once

#include "ui/dashboard/DashboardWidgetBase.h"

namespace plm {

// Category 1 — Content, Text & Media (8 widgets)
DashboardWidgetBase* createProjectBannerWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createMarkdownTextWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createImageCardWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createPhotoGalleryWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createAttachmentsWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createQuickLinksWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createWikiEmbedWidget(const QString& id, QWidget* parent);
DashboardWidgetBase* createProjectOwnersWidget(const QString& id, QWidget* parent);

} // namespace plm
