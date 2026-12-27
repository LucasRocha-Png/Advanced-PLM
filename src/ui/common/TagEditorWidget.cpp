#include "ui/common/TagEditorWidget.h"
#include "ui/common/TagPillDelegate.h"

#include <QCompleter>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QLineEdit>
#include <QSet>
#include <QStringListModel>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {
namespace {

class TagFlowLayout : public QLayout {
public:
    explicit TagFlowLayout(QWidget* parent = nullptr, int margin = 0, int hSpacing = 4, int vSpacing = 4)
        : QLayout(parent), m_hSpace(hSpacing), m_vSpace(vSpacing) {
        setContentsMargins(margin, margin, margin, margin);
    }

    ~TagFlowLayout() override {
        QLayoutItem* item = nullptr;
        while ((item = TagFlowLayout::takeAt(0)) != nullptr) {
            delete item;
        }
    }

    void addItem(QLayoutItem* item) override {
        m_items.append(item);
    }

    int count() const override {
        return static_cast<int>(m_items.size());
    }

    QLayoutItem* itemAt(int index) const override {
        return (index >= 0 && index < m_items.size()) ? m_items.at(index) : nullptr;
    }

    QLayoutItem* takeAt(int index) override {
        if (index >= 0 && index < m_items.size()) {
            return m_items.takeAt(index);
        }
        return nullptr;
    }

    Qt::Orientations expandingDirections() const override {
        return {};
    }

    bool hasHeightForWidth() const override {
        return true;
    }

    int heightForWidth(int width) const override {
        return doLayout(QRect(0, 0, width, 0), true);
    }

    void setGeometry(const QRect& rect) override {
        QLayout::setGeometry(rect);
        doLayout(rect, false);
    }

    QSize sizeHint() const override {
        return minimumSize();
    }

    QSize minimumSize() const override {
        QSize size;
        for (const QLayoutItem* item : m_items) {
            size = size.expandedTo(item->minimumSize());
        }
        const QMargins m = contentsMargins();
        size += QSize(m.left() + m.right(), m.top() + m.bottom());
        return size;
    }

private:
    int doLayout(const QRect& rect, bool testOnly) const {
        int left = 0;
        int top = 0;
        int right = 0;
        int bottom = 0;
        getContentsMargins(&left, &top, &right, &bottom);
        const QRect effective = rect.adjusted(left, top, -right, -bottom);
        int x = effective.x();
        int y = effective.y();
        int lineHeight = 0;

        for (QLayoutItem* item : m_items) {
            const QWidget* wid = item->widget();
            if (wid && wid->isHidden()) continue;
            const QSize sz = item->sizeHint();
            int nextX = x + sz.width() + m_hSpace;
            if (nextX - m_hSpace > effective.right() && lineHeight > 0) {
                x = effective.x();
                y = y + lineHeight + m_vSpace;
                nextX = x + sz.width() + m_hSpace;
                lineHeight = 0;
            }
            if (!testOnly) {
                item->setGeometry(QRect(QPoint(x, y), sz));
            }
            x = nextX;
            lineHeight = std::max(lineHeight, sz.height());
        }
        return y + lineHeight - rect.y() + bottom;
    }

    QList<QLayoutItem*> m_items;
    int m_hSpace;
    int m_vSpace;
};

} // namespace

TagEditorWidget::TagEditorWidget(QWidget* parent)
    : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    m_chipsHost = new QWidget(this);
    m_flowLayout = new TagFlowLayout(m_chipsHost, 0, 4, 4);
    m_chipsHost->setLayout(m_flowLayout);
    root->addWidget(m_chipsHost);

    m_emptyLabel = new QLabel(tr("No tags"), this);
    QFont ef = m_emptyLabel->font();
    ef.setItalic(true);
    m_emptyLabel->setFont(ef);
    QPalette ep = m_emptyLabel->palette();
    ep.setColor(QPalette::WindowText, ep.color(QPalette::PlaceholderText));
    m_emptyLabel->setPalette(ep);
    m_emptyLabel->hide();
    root->addWidget(m_emptyLabel);

    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(tr("Add tag..."));
    m_input->setClearButtonEnabled(true);

    m_suggestionsModel = new QStringListModel(this);
    m_completer = new QCompleter(m_suggestionsModel, this);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setFilterMode(Qt::MatchContains);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_input->setCompleter(m_completer);

    root->addWidget(m_input);

    connect(m_completer, QOverload<const QString&>::of(&QCompleter::activated),
            this, [this](const QString& text) {
        m_handlingCompleter = true;
        tryAddTag(text);
        m_input->clear();
        m_handlingCompleter = false;
    });

    connect(m_input, &QLineEdit::returnPressed, this, [this]() {
        if (m_handlingCompleter) return;
        commitPendingInput();
    });

    connect(m_input, &QLineEdit::textEdited, this, [this](const QString& text) {
        if (!text.contains(QLatin1Char(','))) return;
        const QStringList parts = text.split(QLatin1Char(','));
        const int completeCount = static_cast<int>(parts.size()) - 1;
        for (int i = 0; i < completeCount; ++i) {
            tryAddTag(parts.at(i));
        }
        m_input->setText(parts.last());
    });

    rebuildChips();
}

QStringList TagEditorWidget::normalizeTagList(const QStringList& raw) {
    QStringList out;
    QSet<QString> seen;
    for (const QString& item : raw) {
        const QString trimmed = item.trimmed();
        if (trimmed.isEmpty()) continue;
        const QString key = trimmed.toLower();
        if (seen.contains(key)) continue;
        seen.insert(key);
        out.append(trimmed);
    }
    return out;
}

void TagEditorWidget::setManualTags(const QStringList& tags) {
    const QStringList normalized = normalizeTagList(tags);
    if (m_manualTags == normalized) return;
    m_manualTags = normalized;
    rebuildChips();
}

void TagEditorWidget::setAutoTags(const QList<TagBadge>& autoTags) {
    m_autoTags = autoTags;
    rebuildChips();
}

void TagEditorWidget::setSuggestions(const QStringList& suggestions) {
    m_suggestionsModel->setStringList(normalizeTagList(suggestions));
}

void TagEditorWidget::setReadOnly(bool readOnly) {
    if (m_readOnly == readOnly) return;
    m_readOnly = readOnly;
    m_input->setVisible(!m_readOnly);
    rebuildChips();
}

void TagEditorWidget::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        rebuildChips();
    }
}

void TagEditorWidget::tryAddTag(const QString& rawTag) {
    if (m_readOnly) return;
    const QString t = rawTag.trimmed();
    if (t.isEmpty()) return;
    const QString key = t.toLower();
    for (const QString& existing : m_manualTags) {
        if (existing.toLower() == key) return;
    }
    m_manualTags.append(t);
    rebuildChips();
    emit tagsChanged(m_manualTags);
}

void TagEditorWidget::removeManualTagAt(int index) {
    if (m_readOnly) return;
    if (index < 0 || index >= m_manualTags.size()) return;
    m_manualTags.removeAt(index);
    rebuildChips();
    emit tagsChanged(m_manualTags);
}

void TagEditorWidget::commitPendingInput() {
    if (m_readOnly) return;
    const QString text = m_input->text();
    if (text.trimmed().isEmpty()) return;
    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& p : parts) {
        tryAddTag(p);
    }
    m_input->clear();
}

void TagEditorWidget::rebuildChips() {
    for (QWidget* w : m_chipWidgets) {
        m_flowLayout->removeWidget(w);
        w->deleteLater();
    }
    m_chipWidgets.clear();

    const QList<TagBadge> all = AutoTagEngine::mergeTags(m_manualTags, m_autoTags);
    const QPalette pal = palette();

    int manualIdx = 0;
    for (const TagBadge& badge : all) {
        auto* chip = new QFrame(m_chipsHost);
        chip->setFrameShape(QFrame::NoFrame);
        chip->setToolTip(badge.tooltip);

        const auto colors = TagPillDelegate::badgeColors(badge, pal);
        const auto bevel = TagPillDelegate::badgeBevelColors(badge, pal);

        chip->setStyleSheet(QStringLiteral(
            "QFrame { background-color: %1;"
            "  border-top: 1px solid %2; border-left: 1px solid %2;"
            "  border-right: 1px solid %3; border-bottom: 1px solid %3;"
            "  border-radius: 0px; }"
            "QLabel { color: %4; border: none; background: transparent; }"
            "QToolButton { color: %4; border: none; background: transparent; padding: 0px 2px; }"
            "QToolButton:hover { background-color: rgba(128, 128, 128, 45); }")
            .arg(colors.first.name(), bevel.first.name(), bevel.second.name(), colors.second.name()));

        auto* chipLay = new QHBoxLayout(chip);
        chipLay->setContentsMargins(badge.isAuto ? 4 : 5, 2, (!badge.isAuto && !m_readOnly) ? 3 : 5, 2);
        chipLay->setSpacing(4);

        if (badge.isAuto) {
            const auto iconColors = TagPillDelegate::badgeIconColors(badge, pal);
            auto* iconLbl = new QLabel(chip);
            iconLbl->setFixedSize(10, 10);
            iconLbl->setPixmap(TagPillDelegate::renderTagIconPixmap(iconColors.first, iconColors.second, 10));
            chipLay->addWidget(iconLbl, 0, Qt::AlignVCenter);
        }

        auto* lbl = new QLabel(badge.label, chip);
        QFont lf = lbl->font();
        if (lf.pointSizeF() > 8.0) lf.setPointSizeF(std::max(8.0, lf.pointSizeF() - 0.5));
        lbl->setFont(lf);
        chipLay->addWidget(lbl);

        if (!badge.isAuto) {
            const int idxToRemove = manualIdx;
            ++manualIdx;
            if (!m_readOnly) {
                auto* rmBtn = new QToolButton(chip);
                rmBtn->setText(QStringLiteral("×"));
                rmBtn->setAutoRaise(true);
                rmBtn->setCursor(Qt::PointingHandCursor);
                rmBtn->setToolTip(tr("Remove tag '%1'").arg(badge.label));
                rmBtn->setFixedSize(16, 16);
                connect(rmBtn, &QToolButton::clicked, this, [this, idxToRemove]() {
                    removeManualTagAt(idxToRemove);
                });
                chipLay->addWidget(rmBtn);
            }
        }

        m_flowLayout->addWidget(chip);
        m_chipWidgets.append(chip);
    }

    const bool hasChips = !m_chipWidgets.isEmpty();
    m_chipsHost->setVisible(hasChips);
    m_emptyLabel->setVisible(!hasChips && m_readOnly);
}

} // namespace plm
