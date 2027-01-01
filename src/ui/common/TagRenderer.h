#pragma once

#include "core/service/AutoTagEngine.h"
#include "ui/common/SemanticPalette.h"

#include <QColor>
#include <QFont>
#include <QList>
#include <QPalette>
#include <QPixmap>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QWidget>
#include <optional>

class QEvent;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QToolButton;

namespace plm {

struct TagLayoutOptions {
    int maxRows = 1;
    int marginX = 4;
    int marginY = 0;
    int hGap = 4;
    int vGap = 4;
    int maxRowHeight = -1;
    bool centerVertically = true;
};

class TagRenderer {
public:
    static constexpr int kPadLeft = 5;
    static constexpr int kPadLeftIcon = 4;
    static constexpr int kPadRight = 5;
    static constexpr int kIconSize = 9;
    static constexpr int kIconGap = 4;
    static constexpr int kDefaultGapX = 4;
    static constexpr int kDefaultGapY = 4;
    static constexpr int kMinChipWidth = 20;

    using LayoutOptions = TagLayoutOptions;

    struct PlacedChip {
        QRect rect;
        QString text;
        TagBadge badge;
        bool isOverflow = false;
        int overflowCount = 0;
    };

    struct LayoutResult {
        QList<PlacedChip> chips;
        int totalHeight = 0;
        int totalWidth = 0;
        int hiddenCount = 0;
    };

    static SemanticTone toneFor(const TagBadge& badge);
    static SemanticStyle styleFor(const TagBadge& badge, const QPalette& pal);
    static SemanticStyle overflowStyle(const QPalette& pal);
    static std::optional<QColor> dominantAutoTagTextColor(const QList<TagBadge>& badges,
                                                          const QPalette& pal);
    static QFont chipFont(const QFont& baseFont);
    static QString buildTooltip(const QList<TagBadge>& badges);

    static int chipContentPadding(bool hasIcon, int extraRightWidth = 0);
    static int chipHeight(const QFont& baseFont, int maxHeight = -1);
    static int chipWidth(const TagBadge& badge, const QFont& chipFnt, int extraRightWidth = 0);
    static int overflowChipWidth(int hiddenCount, const QFont& chipFnt);

    static void drawTagGlyph(QPainter* p,
                             const QRectF& iconRect,
                             const QColor& fill,
                             const QColor& stroke);
    static QPixmap renderTagIconPixmap(const QColor& fill,
                                       const QColor& stroke,
                                       int size = 10);

    static void drawChip(QPainter* p,
                         const QRect& rect,
                         const QString& text,
                         const QFont& font,
                         const SemanticStyle& style,
                         bool hasTagIcon = false,
                         int extraRightPad = 0);

    static void drawBadge(QPainter* p,
                          const QRect& rect,
                          const TagBadge& badge,
                          const QFont& font,
                          const QPalette& pal,
                          const QString& textOverride = QString(),
                          int extraRightPad = 0);

    static void drawOverflowChip(QPainter* p,
                                 const QRect& rect,
                                 int hiddenCount,
                                 const QFont& font,
                                 const QPalette& pal);

    static LayoutResult layoutBadges(const QList<TagBadge>& badges,
                                     const QRect& bounds,
                                     const QFont& baseFont,
                                     const LayoutOptions& opts = {});

    static LayoutResult paintBadges(QPainter* painter,
                                    const QList<TagBadge>& badges,
                                    const QRect& bounds,
                                    const QFont& baseFont,
                                    const QPalette& pal,
                                    const LayoutOptions& opts = {});

    static QSize measureSingleRow(const QList<TagBadge>& badges,
                                  const QFont& baseFont,
                                  int marginX = 4,
                                  int hGap = 4);
};

class TagChipWidget : public QWidget {
    Q_OBJECT

public:
    explicit TagChipWidget(const TagBadge& badge,
                           bool removable = false,
                           QWidget* parent = nullptr);

    const TagBadge& badge() const { return m_badge; }
    bool isRemovable() const { return m_removable; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void removeRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    static constexpr int kRemoveBtnSize = 14;
    static constexpr int kRemoveBtnExtraPad = 14;

    void updateButtonAppearance();
    void updateButtonGeometry();

    TagBadge m_badge;
    bool m_removable = false;
    QToolButton* m_removeButton = nullptr;
};

class TagBadgeStripWidget : public QWidget {
    Q_OBJECT

public:
    explicit TagBadgeStripWidget(QWidget* parent = nullptr);
    explicit TagBadgeStripWidget(const QList<TagBadge>& badges, QWidget* parent = nullptr);

    void setBadges(const QList<TagBadge>& badges);
    const QList<TagBadge>& badges() const { return m_badges; }

    void setLayoutOptions(const TagRenderer::LayoutOptions& opts);
    const TagRenderer::LayoutOptions& layoutOptions() const { return m_opts; }

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    QList<TagBadge> m_badges;
    TagRenderer::LayoutOptions m_opts;
};

} // namespace plm
