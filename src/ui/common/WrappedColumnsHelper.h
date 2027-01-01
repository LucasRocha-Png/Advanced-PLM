#pragma once

#include <QList>
#include <QMap>
#include <QPushButton>
#include <QSet>
#include <QString>
#include <QStyledItemDelegate>

class QCheckBox;
class QMenu;
class QTableWidget;
class QTreeWidget;

namespace plm {

struct WrappableColumnInfo {
    int logicalIndex = -1;
    QString label;
};

void registerWrappableView(const QString& moduleKey,
                           QTreeWidget* tree,
                           const QSet<int>& excludedCols = {});

void registerWrappableView(const QString& moduleKey,
                           QTableWidget* table,
                           const QSet<int>& excludedCols = {});

QList<WrappableColumnInfo> wrappableColumnsForModule(const QString& moduleKey);

class MultiColumnSelectorButton : public QPushButton {
    Q_OBJECT

public:
    explicit MultiColumnSelectorButton(QWidget* parent = nullptr);

    void setAvailableColumns(const QList<WrappableColumnInfo>& cols);
    void setSelectedColumns(const QSet<int>& cols);
    QSet<int> selectedColumns() const { return m_selected; }

signals:
    void selectionChanged(const QSet<int>& selected);

private:
    void rebuildMenu();
    void updateButtonText();

    QMenu* m_menu = nullptr;
    QList<WrappableColumnInfo> m_available;
    QSet<int> m_selected;
    QMap<int, QCheckBox*> m_checks;
    QString m_baseToolTip;
    QString m_lastAutoToolTip;
};

class WrappedTextColumnDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit WrappedTextColumnDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;
};

void applyWrappedColumns(QTreeWidget* tree,
                         const QSet<int>& wrappedCols,
                         const QSet<int>& protectedCols = {},
                         bool allowUniformWhenEmpty = true);

void applyWrappedColumns(QTableWidget* table,
                         const QSet<int>& wrappedCols,
                         const QSet<int>& protectedCols = {});

} // namespace plm
