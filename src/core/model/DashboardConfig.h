#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace plm {

// Classic IBM ELM (Jazz Team Server) per-tab column layouts
enum class TabColumnLayout {
    OneColumn,       // [100]
    TwoEqual,        // [50, 50]
    TwoLeftWide,     // [62, 38]
    TwoRightWide,    // [38, 62]
    ThreeEqual,      // [33, 34, 33]
    ThreeCenterWide  // [25, 50, 25]
};

inline QString tabColumnLayoutToString(TabColumnLayout layout) {
    switch (layout) {
    case TabColumnLayout::OneColumn:       return QStringLiteral("one_column");
    case TabColumnLayout::TwoEqual:        return QStringLiteral("two_equal");
    case TabColumnLayout::TwoLeftWide:     return QStringLiteral("two_left_wide");
    case TabColumnLayout::TwoRightWide:    return QStringLiteral("two_right_wide");
    case TabColumnLayout::ThreeEqual:      return QStringLiteral("three_equal");
    case TabColumnLayout::ThreeCenterWide: return QStringLiteral("three_center_wide");
    }
    return QStringLiteral("two_left_wide");
}

inline TabColumnLayout tabColumnLayoutFromString(const QString& s) {
    if (s == QLatin1String("one_column"))        return TabColumnLayout::OneColumn;
    if (s == QLatin1String("two_equal"))         return TabColumnLayout::TwoEqual;
    if (s == QLatin1String("two_right_wide"))    return TabColumnLayout::TwoRightWide;
    if (s == QLatin1String("three_equal"))       return TabColumnLayout::ThreeEqual;
    if (s == QLatin1String("three_center_wide")) return TabColumnLayout::ThreeCenterWide;
    return TabColumnLayout::TwoLeftWide;
}

inline int columnCountForLayout(TabColumnLayout layout) {
    switch (layout) {
    case TabColumnLayout::OneColumn:       return 1;
    case TabColumnLayout::TwoEqual:
    case TabColumnLayout::TwoLeftWide:
    case TabColumnLayout::TwoRightWide:    return 2;
    case TabColumnLayout::ThreeEqual:
    case TabColumnLayout::ThreeCenterWide: return 3;
    }
    return 2;
}

inline QList<int> columnStretchesForLayout(TabColumnLayout layout) {
    switch (layout) {
    case TabColumnLayout::OneColumn:       return {100};
    case TabColumnLayout::TwoEqual:        return {50, 50};
    case TabColumnLayout::TwoLeftWide:     return {62, 38};
    case TabColumnLayout::TwoRightWide:    return {38, 62};
    case TabColumnLayout::ThreeEqual:      return {33, 34, 33};
    case TabColumnLayout::ThreeCenterWide: return {25, 50, 25};
    }
    return {62, 38};
}

// Column index convention:
//   -1 = Full-width Top Banner Zone (spans 100% above columns)
//    0 = Column 1
//    1 = Column 2
//    2 = Column 3
constexpr int kDashboardTopZoneColumn = -1;

struct DashboardWidgetInstance {
    QString instanceId;
    QString typeId;
    QString title;            // Empty => widget's translated default title
    int column = 0;           // -1 (Full-width Top Zone) or 0..2 (Column)
    int order = 0;            // Vertical order within its column/zone
    int heightPx = 0;         // 0 => widget default height; >0 => user-resized height
    bool collapsed = false;
    QString accentTone;       // Optional SemanticTone name ("SteelBlue", "MintGreen", etc.)
    QVariantMap config;       // Per-widget settings (filters, markdown, photos, etc.)
};

struct DashboardTab {
    QString tabId;
    QString title;
    QString iconName;
    TabColumnLayout columnLayout = TabColumnLayout::TwoLeftWide;
    QList<DashboardWidgetInstance> widgets;

    const DashboardWidgetInstance* findWidget(const QString& instanceId) const {
        for (const auto& w : widgets) {
            if (w.instanceId == instanceId) return &w;
        }
        return nullptr;
    }

    DashboardWidgetInstance* findWidget(const QString& instanceId) {
        for (auto& w : widgets) {
            if (w.instanceId == instanceId) return &w;
        }
        return nullptr;
    }
};

struct DashboardConfig {
    int schemaVersion = 2;
    bool inheritFromParent = false; // Subprojects inherit parent Project Home when true
    QString activeTabId;
    QList<DashboardTab> tabs;
    QString updatedAt;

    const DashboardTab* findTab(const QString& tabId) const {
        for (const auto& t : tabs) {
            if (t.tabId == tabId) return &t;
        }
        return nullptr;
    }

    DashboardTab* findTab(const QString& tabId) {
        for (auto& t : tabs) {
            if (t.tabId == tabId) return &t;
        }
        return nullptr;
    }
};

} // namespace plm
