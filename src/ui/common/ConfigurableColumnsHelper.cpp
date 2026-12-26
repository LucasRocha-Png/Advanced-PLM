#include "ui/common/ConfigurableColumnsHelper.h"

#include <QAbstractItemModel>
#include <QHeaderView>
#include <QMenu>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeView>
#include <QWidget>

namespace plm {

namespace {
// Only lock the column currently used for tree hierarchy indentation/padding.
// In flat mode (or in QTableWidget/QTableView), no specific column is locked.
int lockedHierarchyColumn(const QHeaderView* header) {
    if (!header) return -1;
    if (auto* tv = qobject_cast<const QTreeView*>(header->parentWidget())) {
        if (tv->rootIsDecorated()) {
            const int pos = tv->treePosition();
            if (pos >= 0 && pos < header->count()) return pos;
        }
    }
    return -1;
}

int lastVisibleLogicalSection(const QHeaderView* header) {
    if (!header) return -1;
    for (int vis = header->count() - 1; vis >= 0; --vis) {
        const int logical = header->logicalIndex(vis);
        if (logical >= 0 && !header->isSectionHidden(logical)) {
            return logical;
        }
    }
    return -1;
}
} // namespace

ConfigurableColumnsHelper::ConfigurableColumnsHelper(QHeaderView* header,
                                                     const QString& settingsKey,
                                                     const QList<int>& defaultHiddenCols,
                                                     QObject* parent)
    : QObject(parent),
      m_header(header),
      m_settingsKey(settingsKey),
      m_defaultHidden(defaultHiddenCols) {
    if (!m_header) return;
    m_header->setSectionResizeMode(QHeaderView::Interactive);
    for (int c = 0; c < m_header->count(); ++c) {
        m_header->setSectionResizeMode(c, QHeaderView::Interactive);
    }
    m_header->setStretchLastSection(true);
    if (m_header->minimumSectionSize() < 32) {
        m_header->setMinimumSectionSize(32);
    }
    m_header->setSectionsMovable(true);
    m_header->setContextMenuPolicy(Qt::CustomContextMenu);
    m_saveWidthsTimer = new QTimer(this);
    m_saveWidthsTimer->setSingleShot(true);
    m_saveWidthsTimer->setInterval(150);
    connect(m_saveWidthsTimer, &QTimer::timeout, this, [this]() {
        saveWidths();
    });

    connect(m_header, &QHeaderView::customContextMenuRequested, this, [this](const QPoint& pos) {
        showColumnsMenu(m_header->mapToGlobal(pos));
    });
    connect(m_header, &QHeaderView::sectionMoved, this, [this](int, int, int) {
        if (!m_suppressSave) {
            saveState();
            emit columnsChanged();
        }
    });
    connect(m_header, &QHeaderView::sectionResized, this, [this](int logicalIdx, int, int newSize) {
        if (m_suppressSave || !m_header || !m_header->isVisible() || newSize <= 0) return;
        if (m_header->sectionResizeMode(logicalIdx) == QHeaderView::Stretch) return;
        if (m_header->stretchLastSection() && logicalIdx == lastVisibleLogicalSection(m_header)) return;
        m_saveWidthsTimer->start();
    });
    applySavedState();
}

bool ConfigurableColumnsHelper::hasSavedWidths() const {
    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    return s.contains(QStringLiteral("columns/%1/widths").arg(m_settingsKey));
}

void ConfigurableColumnsHelper::runWithoutSaving(const std::function<void()>& fn) {
    const bool prev = m_suppressSave;
    m_suppressSave = true;
    if (fn) fn();
    m_suppressSave = prev;
}

void ConfigurableColumnsHelper::applySavedWidths() {
    if (!m_header || !m_header->model()) return;
    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    const QString widthsKey = QStringLiteral("columns/%1/widths").arg(m_settingsKey);
    if (!s.contains(widthsKey)) return;

    const QStringList entries = s.value(widthsKey).toStringList();
    const int stretchedCol = m_header->stretchLastSection() ? lastVisibleLogicalSection(m_header) : -1;
    runWithoutSaving([&]() {
        for (const QString& e : entries) {
            const int sep = e.indexOf(QLatin1Char(':'));
            if (sep <= 0) continue;
            bool okC = false, okW = false;
            const int col = e.left(sep).toInt(&okC);
            const int w   = e.mid(sep + 1).toInt(&okW);
            if (!okC || !okW || col < 0 || col >= m_header->count() || w < 24) continue;
            if (m_header->sectionResizeMode(col) == QHeaderView::Stretch) continue;
            if (col == stretchedCol) continue;
            m_header->resizeSection(col, w);
        }
    });
}

void ConfigurableColumnsHelper::applySavedState() {
    if (!m_header || !m_header->model()) return;
    runWithoutSaving([&]() {
        QSignalBlocker blocker(m_header);
        QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
        const QString hiddenKey = QStringLiteral("columns/%1/hidden").arg(m_settingsKey);
        const QString orderKey  = QStringLiteral("columns/%1/order").arg(m_settingsKey);

        if (s.contains(hiddenKey)) {
            const QStringList hiddenList = s.value(hiddenKey).toStringList();
            for (int c = 0; c < m_header->count(); ++c) {
                m_header->setSectionHidden(c, hiddenList.contains(QString::number(c)));
            }
        } else {
            for (int c = 0; c < m_header->count(); ++c) {
                m_header->setSectionHidden(c, m_defaultHidden.contains(c));
            }
        }

        const int lockedCol = lockedHierarchyColumn(m_header);
        if (lockedCol >= 0) {
            m_header->setSectionHidden(lockedCol, false);
        }
        // Guarantee at least one column remains visible
        bool anyVisible = false;
        for (int c = 0; c < m_header->count(); ++c) {
            if (!m_header->isSectionHidden(c)) {
                anyVisible = true;
                break;
            }
        }
        if (!anyVisible && m_header->count() > 0) {
            m_header->setSectionHidden(0, false);
        }

        if (s.contains(orderKey)) {
            const QStringList orderList = s.value(orderKey).toStringList();
            if (orderList.size() == m_header->count()) {
                for (int targetVis = 0; targetVis < orderList.size(); ++targetVis) {
                    bool ok = false;
                    const int logical = orderList[targetVis].toInt(&ok);
                    if (!ok || logical < 0 || logical >= m_header->count()) continue;
                    const int curVis = m_header->visualIndex(logical);
                    if (curVis >= 0 && curVis != targetVis) {
                        m_header->moveSection(curVis, targetVis);
                    }
                }
            }
        }
    });
    applySavedWidths();
}

void ConfigurableColumnsHelper::saveWidths() const {
    if (!m_header) return;
    const int stretchedCol = m_header->stretchLastSection() ? lastVisibleLogicalSection(m_header) : -1;
    QStringList widths;
    for (int c = 0; c < m_header->count(); ++c) {
        if (m_header->isSectionHidden(c)) continue;
        if (m_header->sectionResizeMode(c) == QHeaderView::Stretch) continue;
        if (c == stretchedCol) continue;
        const int w = m_header->sectionSize(c);
        if (w >= 24) {
            widths.append(QStringLiteral("%1:%2").arg(c).arg(w));
        }
    }
    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    s.setValue(QStringLiteral("columns/%1/widths").arg(m_settingsKey), widths);
}

void ConfigurableColumnsHelper::saveState() const {
    if (!m_header) return;
    QStringList hidden;
    QStringList order;
    for (int c = 0; c < m_header->count(); ++c) {
        if (m_header->isSectionHidden(c)) hidden.append(QString::number(c));
    }
    for (int vis = 0; vis < m_header->count(); ++vis) {
        order.append(QString::number(m_header->logicalIndex(vis)));
    }
    QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    s.setValue(QStringLiteral("columns/%1/hidden").arg(m_settingsKey), hidden);
    s.setValue(QStringLiteral("columns/%1/order").arg(m_settingsKey), order);
}

void ConfigurableColumnsHelper::showColumnsMenuUnder(QWidget* anchor) {
    if (!anchor) return;
    showColumnsMenu(anchor->mapToGlobal(QPoint(0, anchor->height())));
}

void ConfigurableColumnsHelper::showColumnsMenu(const QPoint& globalPos) {
    if (!m_header || !m_header->model()) return;
    QMenu menu;
    menu.setTitle(tr("Configure Columns"));

    const int lockedCol = lockedHierarchyColumn(m_header);
    int visibleCount = 0;
    for (int c = 0; c < m_header->count(); ++c) {
        if (!m_header->isSectionHidden(c)) ++visibleCount;
    }

    for (int c = 0; c < m_header->count(); ++c) {
        const QString label = m_header->model()->headerData(c, Qt::Horizontal).toString();
        const QString baseLabel = label.isEmpty() ? tr("Column %1").arg(c + 1) : label;
        const bool isVisible = !m_header->isSectionHidden(c);
        auto* act = menu.addAction(c == lockedCol
                                       ? QStringLiteral("%1 (%2)").arg(baseLabel, tr("hierarchy"))
                                       : baseLabel);
        act->setCheckable(true);
        act->setChecked(isVisible);
        if (c == lockedCol) {
            act->setEnabled(false); // Only lock the column used for tree hierarchy padding
            act->setToolTip(tr("Locked: used for tree hierarchy indentation"));
        } else if (isVisible && visibleCount <= 1) {
            act->setEnabled(false); // Keep at least one column visible
            act->setToolTip(tr("At least one column must remain visible"));
        }
        connect(act, &QAction::toggled, this, [this, c](bool visible) {
            m_header->setSectionHidden(c, !visible);
            saveState();
            emit columnsChanged();
        });
    }

    menu.addSeparator();
    auto* actAll = menu.addAction(tr("Show All Columns"));
    connect(actAll, &QAction::triggered, this, [this]() {
        for (int c = 0; c < m_header->count(); ++c) m_header->setSectionHidden(c, false);
        saveState();
        emit columnsChanged();
    });
    auto* actReset = menu.addAction(tr("Reset to Default View"));
    connect(actReset, &QAction::triggered, this, [this]() {
        runWithoutSaving([&]() {
            QSignalBlocker blocker(m_header);
            for (int c = 0; c < m_header->count(); ++c) {
                const int curVis = m_header->visualIndex(c);
                if (curVis >= 0 && curVis != c) m_header->moveSection(curVis, c);
                m_header->setSectionHidden(c, m_defaultHidden.contains(c));
            }
        });
        QSettings s(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
        s.remove(QStringLiteral("columns/%1/widths").arg(m_settingsKey));
        saveState();
        emit columnsChanged();
    });

    menu.exec(globalPos);
}

} // namespace plm
