#pragma once

#include "ui/dashboard/DashboardWidgetBase.h"

#include <QIcon>
#include <QList>
#include <QString>
#include <QVariantMap>
#include <functional>

namespace plm {

enum class WidgetCategory {
    ContentMedia,
    ExecutiveLifecycle,
    AgileWork,
    Requirements,
    QualityVerification,
    RiskTraceability,
    ActivitySystem
};

struct WidgetDescriptor {
    QString typeId;
    WidgetCategory category = WidgetCategory::ContentMedia;
    QString displayName;
    QString description;
    std::function<QIcon()> iconFn;
    int defaultMinHeightPx = 210;
    QString defaultAccent;
    QVariantMap defaultConfig;
    std::function<DashboardWidgetBase*(const QString& instanceId, QWidget* parent)> factory;
};

class DashboardWidgetRegistry {
public:
    static const QList<WidgetDescriptor>& allDescriptors();
    static const WidgetDescriptor* find(const QString& typeId);
    static QString categoryDisplayName(WidgetCategory cat);
    static QList<WidgetCategory> allCategories();

    static DashboardWidgetBase* createWidget(const QString& typeId,
                                             const QString& instanceId,
                                             const QVariantMap& config,
                                             QWidget* parent = nullptr);
};

} // namespace plm
