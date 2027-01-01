#pragma once

#include <QFont>
#include <QPalette>
#include <QRect>
#include <QString>
#include <QStyledItemDelegate>

class QPainter;

namespace plm {

enum class BadgeMode {
    Auto,
    Status,      // Exception-based highlighting (attention/blocker statuses only)
    StatusFull,  // Full semantic coloring for every status (e.g. Requirements)
    Priority,
    Risk
};

class BeveledBadgeDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit BeveledBadgeDelegate(QObject* parent = nullptr);
    explicit BeveledBadgeDelegate(BadgeMode mode, QObject* parent = nullptr);

    BadgeMode mode() const { return m_mode; }
    void setMode(BadgeMode mode) { m_mode = mode; }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;

    static void drawBeveledBadge(QPainter* p,
                                 const QRect& rect,
                                 const QString& text,
                                 const QFont& font,
                                 const QPalette& pal,
                                 BadgeMode mode = BadgeMode::Auto);

private:
    BadgeMode m_mode = BadgeMode::Auto;
};

} // namespace plm
