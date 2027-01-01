#include "ui/common/WrappedColumnsHelper.h"
#include "ui/common/AppSettings.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QSignalBlocker>
#include <QStyle>
#include <QTableView>
#include <QTableWidget>
#include <QTimer>
#include <QTreeView>
#include <QTreeWidget>
#include <QVariant>
#include <QWidget>
#include <QWidgetAction>

#include <algorithm>
#include <utility>

namespace plm {

namespace {

constexpr int kPadH = 4;
constexpr int kPadV = 4;
constexpr int kIconSize = 16;
constexpr int kIconGap = 4;

struct RegisteredWrappableView {
    QPointer<QAbstractItemView> view;
    QSet<int> excludedCols;
};

QHash<QString, RegisteredWrappableView>& wrappableViewRegistry() {
    static QHash<QString, RegisteredWrappableView> s_registry;
    return s_registry;
}

} // namespace

void registerWrappableView(const QString& moduleKey,
                           QTreeWidget* tree,
                           const QSet<int>& excludedCols) {
    wrappableViewRegistry().insert(moduleKey, RegisteredWrappableView{tree, excludedCols});
}

void registerWrappableView(const QString& moduleKey,
                           QTableWidget* table,
                           const QSet<int>& excludedCols) {
    wrappableViewRegistry().insert(moduleKey, RegisteredWrappableView{table, excludedCols});
}

QList<WrappableColumnInfo> wrappableColumnsForModule(const QString& moduleKey) {
    QList<WrappableColumnInfo> result;
    const auto it = wrappableViewRegistry().constFind(moduleKey);
    if (it == wrappableViewRegistry().constEnd() || it->view.isNull() || !it->view->model()) {
        return result;
    }

    const QAbstractItemModel* model = it->view->model();
    const int colCount = model->columnCount();
    for (int c = 0; c < colCount; ++c) {
        if (it->excludedCols.contains(c)) continue;
        const QString label = model->headerData(c, Qt::Horizontal).toString().trimmed();
        if (label.isEmpty()) continue;
        result.append(WrappableColumnInfo{c, label});
    }
    return result;
}

MultiColumnSelectorButton::MultiColumnSelectorButton(QWidget* parent)
    : QPushButton(parent),
      m_menu(new QMenu(this)) {
    setMenu(m_menu);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    connect(m_menu, &QMenu::aboutToShow, this, [this]() {
        m_menu->setMinimumWidth(std::max(width(), 220));
    });
    rebuildMenu();
    updateButtonText();
}

void MultiColumnSelectorButton::setAvailableColumns(const QList<WrappableColumnInfo>& cols) {
    m_available = cols;
    rebuildMenu();
    updateButtonText();
}

void MultiColumnSelectorButton::setSelectedColumns(const QSet<int>& cols) {
    m_selected = cols;
    for (auto it = m_checks.begin(); it != m_checks.end(); ++it) {
        if (it.value()) {
            const QSignalBlocker blocker(it.value());
            it.value()->setChecked(m_selected.contains(it.key()));
        }
    }
    updateButtonText();
}

void MultiColumnSelectorButton::rebuildMenu() {
    m_menu->clear();
    m_checks.clear();

    if (m_available.isEmpty()) {
        QAction* emptyAct = m_menu->addAction(tr("No wrappable columns registered"));
        emptyAct->setEnabled(false);
    } else {
        for (const WrappableColumnInfo& info : std::as_const(m_available)) {
            auto* row = new QWidget(m_menu);
            auto* rowLay = new QHBoxLayout(row);
            rowLay->setContentsMargins(8, 3, 8, 3);
            rowLay->setSpacing(0);

            auto* cb = new QCheckBox(info.label, row);
            cb->setChecked(m_selected.contains(info.logicalIndex));
            cb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            rowLay->addWidget(cb);

            auto* wa = new QWidgetAction(m_menu);
            wa->setDefaultWidget(row);
            m_menu->addAction(wa);
            m_checks.insert(info.logicalIndex, cb);

            const int colIdx = info.logicalIndex;
            connect(cb, &QCheckBox::toggled, this, [this, colIdx](bool checked) {
                if (checked) {
                    m_selected.insert(colIdx);
                } else {
                    m_selected.remove(colIdx);
                }
                updateButtonText();
                emit selectionChanged(m_selected);
            });
        }
    }

    m_menu->addSeparator();

    QAction* selectAllAct = m_menu->addAction(tr("Select All"));
    selectAllAct->setEnabled(!m_available.isEmpty());
    connect(selectAllAct, &QAction::triggered, this, [this]() {
        for (const WrappableColumnInfo& info : std::as_const(m_available)) {
            m_selected.insert(info.logicalIndex);
        }
        for (auto it = m_checks.begin(); it != m_checks.end(); ++it) {
            if (it.value()) {
                const QSignalBlocker blocker(it.value());
                it.value()->setChecked(true);
            }
        }
        updateButtonText();
        emit selectionChanged(m_selected);
    });

    QAction* clearAct = m_menu->addAction(tr("Clear (Single-line)"));
    connect(clearAct, &QAction::triggered, this, [this]() {
        m_selected.clear();
        for (auto it = m_checks.begin(); it != m_checks.end(); ++it) {
            if (it.value()) {
                const QSignalBlocker blocker(it.value());
                it.value()->setChecked(false);
            }
        }
        updateButtonText();
        emit selectionChanged(m_selected);
    });
}

void MultiColumnSelectorButton::updateButtonText() {
    const QString curTip = toolTip();
    if (curTip != m_lastAutoToolTip) {
        m_baseToolTip = curTip;
    }

    QStringList selectedLabels;
    for (const WrappableColumnInfo& info : std::as_const(m_available)) {
        if (m_selected.contains(info.logicalIndex)) {
            selectedLabels.append(info.label);
        }
    }

    QString newTip = m_baseToolTip;
    if (m_selected.isEmpty()) {
        setText(tr("None (Single-line)"));
    } else if (selectedLabels.isEmpty()) {
        setText(tr("%1 column(s) selected").arg(m_selected.size()));
    } else if (selectedLabels.size() <= 2) {
        setText(selectedLabels.join(QStringLiteral(", ")));
    } else {
        const QString firstTwo = selectedLabels.at(0) + QStringLiteral(", ") + selectedLabels.at(1);
        setText(tr("%1 columns (%2, ...)").arg(selectedLabels.size()).arg(firstTwo));
        const QString fullListTip = selectedLabels.join(QStringLiteral(", "));
        newTip = m_baseToolTip.isEmpty()
            ? fullListTip
            : (fullListTip + QLatin1Char('\n') + m_baseToolTip);
    }

    m_lastAutoToolTip = newTip;
    setToolTip(newTip);
}

WrappedTextColumnDelegate::WrappedTextColumnDelegate(QObject* parent)
    : QStyledItemDelegate(parent) {}

void WrappedTextColumnDelegate::paint(QPainter* painter,
                                      const QStyleOptionViewItem& option,
                                      const QModelIndex& index) const {
    if (!painter) return;

    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);

    const QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();

    painter->save();
    painter->setClipRect(opt.rect);

    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, opt.widget);

    int leftOffset = kPadH;
    if (!opt.icon.isNull()) {
        const int iconY = opt.rect.top() + (opt.rect.height() - kIconSize) / 2;
        const QRect iconRect(opt.rect.left() + kPadH, iconY, kIconSize, kIconSize);
        const QIcon::Mode iconMode = !(opt.state & QStyle::State_Enabled)
            ? QIcon::Disabled
            : ((opt.state & QStyle::State_Selected) ? QIcon::Selected : QIcon::Normal);
        const QIcon::State iconState = (opt.state & QStyle::State_Open) ? QIcon::On : QIcon::Off;
        opt.icon.paint(painter, iconRect, Qt::AlignCenter, iconMode, iconState);
        leftOffset += kIconSize + kIconGap;
    }

    QColor textColor;
    if (opt.state & QStyle::State_Selected) {
        textColor = opt.palette.color(QPalette::HighlightedText);
    } else {
        const QVariant fg = index.data(Qt::ForegroundRole);
        if (fg.canConvert<QBrush>() && qvariant_cast<QBrush>(fg).style() != Qt::NoBrush) {
            textColor = qvariant_cast<QBrush>(fg).color();
        } else if (fg.canConvert<QColor>() && qvariant_cast<QColor>(fg).isValid()) {
            textColor = qvariant_cast<QColor>(fg);
        } else {
            textColor = opt.palette.color(QPalette::Text);
        }
    }

    const QRect textArea = opt.rect.adjusted(leftOffset, kPadV, -kPadH, -kPadV);
    const QFontMetrics fm(opt.font);
    const int availW = std::max(20, textArea.width());
    const QRect bound = fm.boundingRect(QRect(0, 0, availW, 10000),
                                        Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                                        opt.text);
    const bool singleLine = bound.height() <= fm.height() + 2;

    painter->setFont(opt.font);
    painter->setPen(textColor);
    painter->drawText(textArea,
                      Qt::AlignLeft | Qt::TextWordWrap | (singleLine ? Qt::AlignVCenter : Qt::AlignTop),
                      opt.text);

    painter->restore();
}

QSize WrappedTextColumnDelegate::sizeHint(const QStyleOptionViewItem& option,
                                          const QModelIndex& index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);

    const int col = index.column();
    int colW = option.rect.width();
    if (const auto* tree = qobject_cast<const QTreeView*>(opt.widget)) {
        if (tree->columnWidth(col) > 0) {
            colW = tree->columnWidth(col);
        }
    } else if (const auto* table = qobject_cast<const QTableView*>(opt.widget)) {
        if (table->columnWidth(col) > 0) {
            colW = table->columnWidth(col);
        }
    }
    if (colW <= 0) {
        colW = 200;
    }

    int contentWidth = colW - (2 * kPadH);
    if (const auto* tree = qobject_cast<const QTreeView*>(opt.widget)) {
        const int treePos = tree->treePosition();
        const bool isTreeCol = (treePos == col) ||
            (treePos == -1 && tree->header() && tree->header()->visualIndex(col) == 0);
        if (isTreeCol) {
            int depth = 0;
            for (QModelIndex p = index.parent(); p.isValid(); p = p.parent()) {
                ++depth;
            }
            contentWidth -= (depth + 1) * tree->indentation();
        }
    }
    if (!opt.icon.isNull()) {
        contentWidth -= (kIconSize + kIconGap);
    }
    contentWidth = std::max(40, contentWidth);

    const QFontMetrics fm(opt.font);
    const QRect textRect = fm.boundingRect(QRect(0, 0, contentWidth, 10000),
                                           Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                                           opt.text);
    return QSize(colW, std::max(textRect.height() + 8, AppSettings::tableRowHeight()));
}

void applyWrappedColumns(QTreeWidget* tree,
                         const QSet<int>& wrappedCols,
                         const QSet<int>& protectedCols,
                         bool allowUniformWhenEmpty) {
    if (!tree) return;

    const int colCount = tree->columnCount();
    for (int c = 0; c < colCount; ++c) {
        if (protectedCols.contains(c)) continue;

        QAbstractItemDelegate* curDel = tree->itemDelegateForColumn(c);
        auto* curWrapped = qobject_cast<WrappedTextColumnDelegate*>(curDel);
        if (wrappedCols.contains(c)) {
            if (!curWrapped) {
                if (curDel) curDel->deleteLater();
                tree->setItemDelegateForColumn(c, new WrappedTextColumnDelegate(tree));
            }
        } else {
            if (curWrapped) {
                tree->setItemDelegateForColumn(c, nullptr);
                curWrapped->deleteLater();
            }
        }
    }

    tree->setUniformRowHeights(allowUniformWhenEmpty && wrappedCols.isEmpty());
    tree->setProperty("plm_wrapped_cols", QVariant::fromValue(wrappedCols));

    if (!tree->property("plm_wrapped_resize_connected").toBool() && tree->header()) {
        tree->setProperty("plm_wrapped_resize_connected", true);
        auto* relayoutTimer = new QTimer(tree);
        relayoutTimer->setSingleShot(true);
        relayoutTimer->setInterval(0);
        QObject::connect(relayoutTimer, &QTimer::timeout, tree, [tree]() {
            tree->doItemsLayout();
            tree->viewport()->update();
        });
        QObject::connect(tree->header(), &QHeaderView::sectionResized, tree,
                         [tree, relayoutTimer](int logicalIdx, int, int) {
                             const QSet<int> cols = tree->property("plm_wrapped_cols").value<QSet<int>>();
                             if (cols.contains(logicalIdx)) {
                                 relayoutTimer->start();
                             }
                         });
    }

    tree->doItemsLayout();
    tree->viewport()->update();
}

void applyWrappedColumns(QTableWidget* table,
                         const QSet<int>& wrappedCols,
                         const QSet<int>& protectedCols) {
    if (!table) return;

    const int colCount = table->columnCount();
    for (int c = 0; c < colCount; ++c) {
        if (protectedCols.contains(c)) continue;

        QAbstractItemDelegate* curDel = table->itemDelegateForColumn(c);
        auto* curWrapped = qobject_cast<WrappedTextColumnDelegate*>(curDel);
        if (wrappedCols.contains(c)) {
            if (!curWrapped) {
                if (curDel) curDel->deleteLater();
                table->setItemDelegateForColumn(c, new WrappedTextColumnDelegate(table));
            }
        } else {
            if (curWrapped) {
                table->setItemDelegateForColumn(c, nullptr);
                curWrapped->deleteLater();
            }
        }
    }

    table->setProperty("plm_wrapped_cols", QVariant::fromValue(wrappedCols));
    table->setProperty("plm_has_wrapped_cols", !wrappedCols.isEmpty());

    if (!table->property("plm_wrapped_resize_connected").toBool() && table->horizontalHeader()) {
        table->setProperty("plm_wrapped_resize_connected", true);
        auto* relayoutTimer = new QTimer(table);
        relayoutTimer->setSingleShot(true);
        relayoutTimer->setInterval(0);
        QObject::connect(relayoutTimer, &QTimer::timeout, table, [table]() {
            const QSet<int> cols = table->property("plm_wrapped_cols").value<QSet<int>>();
            if (!cols.isEmpty()) {
                table->resizeRowsToContents();
            }
        });
        QObject::connect(table->horizontalHeader(), &QHeaderView::sectionResized, table,
                         [table, relayoutTimer](int logicalIdx, int, int) {
                             const QSet<int> cols = table->property("plm_wrapped_cols").value<QSet<int>>();
                             if (cols.contains(logicalIdx)) {
                                 relayoutTimer->start();
                             }
                         });
    }

    if (QHeaderView* vh = table->verticalHeader()) {
        const int rowH = AppSettings::tableRowHeight();
        if (!wrappedCols.isEmpty()) {
            vh->setMinimumSectionSize(rowH);
            vh->setSectionResizeMode(QHeaderView::ResizeToContents);
            table->resizeRowsToContents();
        } else {
            vh->setSectionResizeMode(QHeaderView::Interactive);
            vh->setMinimumSectionSize(std::min(20, rowH));
            vh->setDefaultSectionSize(rowH);
            for (int r = 0; r < table->rowCount(); ++r) {
                table->setRowHeight(r, rowH);
            }
        }
    }
}

} // namespace plm
