#pragma once

#include "core/service/AutoTagEngine.h"

#include <QColor>
#include <QList>
#include <QPair>
#include <QPalette>
#include <QPixmap>
#include <QStyledItemDelegate>

class QTableWidgetItem;
class QTreeWidgetItem;

namespace plm {

inline constexpr int kTagBadgesRole = Qt::UserRole + 105;

class TagPillDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit TagPillDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;

    static void setBadges(QTreeWidgetItem* item, int col, const QList<TagBadge>& badges);
    static void setBadges(QTableWidgetItem* item, const QList<TagBadge>& badges);
    static void setBadges(QTableWidgetItem* item, int col, const QList<TagBadge>& badges);

    static QPair<QColor, QColor> badgeColors(const TagBadge& badge, const QPalette& pal);
    static QColor badgeBorderColor(const TagBadge& badge, const QPalette& pal);
    static QPair<QColor, QColor> badgeBevelColors(const TagBadge& badge, const QPalette& pal);
    static QPair<QColor, QColor> badgeIconColors(const TagBadge& badge, const QPalette& pal);
    static QPixmap renderTagIconPixmap(const QColor& fill, const QColor& stroke, int size = 10);
    static QStringList combinedTagSuggestions(const AutoTagConfig& cfg,
                                              const QStringList& manualTags);
};

} // namespace plm
