#pragma once

#include <QTableWidgetItem>
#include <QTreeWidgetItem>
#include <QVariant>

namespace plm {

constexpr int kSortKeyRole = Qt::UserRole + 99;

inline bool compareSortVariants(const QVariant& lhsKey, const QString& lhsText,
                                const QVariant& rhsKey, const QString& rhsText) {
    if (lhsKey.isValid() && rhsKey.isValid()) {
        if (lhsKey.metaType().id() == QMetaType::Double || rhsKey.metaType().id() == QMetaType::Double ||
            lhsKey.metaType().id() == QMetaType::Int || rhsKey.metaType().id() == QMetaType::Int ||
            lhsKey.metaType().id() == QMetaType::LongLong || rhsKey.metaType().id() == QMetaType::LongLong) {
            return lhsKey.toDouble() < rhsKey.toDouble();
        }
        return QString::localeAwareCompare(lhsKey.toString().toLower(), rhsKey.toString().toLower()) < 0;
    }
    return QString::localeAwareCompare(lhsText.toLower(), rhsText.toLower()) < 0;
}

class SortableTreeWidgetItem : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;

    bool operator<(const QTreeWidgetItem& other) const override {
        const int col = treeWidget() ? treeWidget()->sortColumn() : 0;
        return compareSortVariants(data(col, kSortKeyRole), text(col),
                                   other.data(col, kSortKeyRole), other.text(col));
    }
};

class SortableTableWidgetItem : public QTableWidgetItem {
public:
    using QTableWidgetItem::QTableWidgetItem;

    bool operator<(const QTableWidgetItem& other) const override {
        return compareSortVariants(data(kSortKeyRole), text(),
                                   other.data(kSortKeyRole), other.text());
    }
};

} // namespace plm
