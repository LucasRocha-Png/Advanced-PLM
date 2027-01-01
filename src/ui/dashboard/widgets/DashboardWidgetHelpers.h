#pragma once

#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/ArtifactHoverHelper.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/dashboard/DashboardWidgetBase.h"
#include "ui/dashboard/DashboardWidgetFrame.h"

#include <QApplication>
#include <QDate>
#include <QHeaderView>
#include <QPainter>
#include <QRegularExpression>
#include <QStyle>
#include <QStyleOptionProgressBar>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <algorithm>
#include <optional>

namespace plm::dash {

constexpr int kRoleArtifactId   = Qt::UserRole;
constexpr int kRoleSecondaryId  = Qt::UserRole + 1;
constexpr int kRoleProgressPct  = Qt::UserRole + 10;
constexpr int kRoleProgressText = Qt::UserRole + 11;

inline bool isWorkItemDone(const QString& status) {
    return status == QLatin1String("Resolved") ||
           status == QLatin1String("Verified") ||
           status == QLatin1String("Closed");
}

inline int priorityRank(const QString& prio) {
    if (prio.startsWith(QLatin1String("P1")) || prio == QLatin1String("Must")) return 1;
    if (prio.startsWith(QLatin1String("P2")) || prio == QLatin1String("Should")) return 2;
    if (prio.startsWith(QLatin1String("P3")) || prio == QLatin1String("Could")) return 3;
    if (prio.startsWith(QLatin1String("P4"))) return 4;
    return 9;
}

inline bool isOverdueIsoDate(const QString& isoDate) {
    if (isoDate.trimmed().isEmpty()) return false;
    const QDate d = QDate::fromString(isoDate.left(10), Qt::ISODate);
    return d.isValid() && d < QDate::currentDate();
}

inline QString rewriteWikiArtifactLinks(const QString& markdown) {
    static const QRegularExpression re(QStringLiteral(R"((`[^`]*`)|\[\[([A-Za-z0-9_-]+)\]\])"));
    QString out;
    out.reserve(markdown.size() + 32);
    qsizetype last = 0;
    auto it = re.globalMatch(markdown);
    while (it.hasNext()) {
        const auto m = it.next();
        out.append(markdown.mid(last, m.capturedStart() - last));
        if (!m.captured(1).isEmpty()) {
            out.append(m.captured(1)); // Preserve inline code spans untouched
        } else {
            const QString id = m.captured(2);
            out.append(QStringLiteral("[%1](plm:///%1)").arg(id));
        }
        last = m.capturedEnd();
    }
    out.append(markdown.mid(last));
    return out;
}

inline void setSingleEmptyRow(QTableWidget* table, const QString& message) {
    if (!table) return;
    table->setSortingEnabled(false);
    table->clearSpans();
    table->setRowCount(1);
    auto* item = new QTableWidgetItem(message);
    item->setFlags(Qt::ItemIsEnabled);
    item->setForeground(table->palette().color(QPalette::PlaceholderText));
    item->setTextAlignment(Qt::AlignCenter);
    table->setItem(0, 0, item);
    if (table->columnCount() > 1) {
        table->setSpan(0, 0, 1, table->columnCount());
    }
}

class NativeProgressBarDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const QVariant pctVar = index.data(kRoleProgressPct);
        if (!pctVar.isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem bgOpt(option);
        initStyleOption(&bgOpt, index);
        bgOpt.text.clear();
        QStyle* style = option.widget ? option.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &bgOpt, painter, option.widget);

        const int pct = std::clamp(pctVar.toInt(), 0, 100);
        const QString label = index.data(kRoleProgressText).toString();

        QStyleOptionProgressBar pbOpt;
        pbOpt.state = QStyle::State_Enabled | QStyle::State_Horizontal;
        pbOpt.direction = option.direction;
        pbOpt.rect = option.rect.adjusted(4, 3, -4, -3);
        pbOpt.fontMetrics = option.fontMetrics;
        pbOpt.palette = option.palette;
        pbOpt.minimum = 0;
        pbOpt.maximum = 100;
        pbOpt.progress = pct;
        pbOpt.text = label.isEmpty() ? QStringLiteral("%1%").arg(pct) : label;
        pbOpt.textVisible = true;
        pbOpt.textAlignment = Qt::AlignCenter;
        style->drawControl(QStyle::CE_ProgressBar, &pbOpt, painter, option.widget);
    }
};

inline WorkspaceService* resolveWorkspaceService(const QWidget* widget, const QWidget* owner = nullptr) {
    auto checkHierarchy = [](const QObject* start) -> WorkspaceService* {
        for (const QObject* p = start; p; p = p->parent()) {
            if (auto* ws = p->findChild<WorkspaceService*>(QString(), Qt::FindDirectChildrenOnly)) {
                return ws;
            }
        }
        return nullptr;
    };
    if (auto* ws = checkHierarchy(owner)) return ws;
    if (auto* ws = checkHierarchy(widget)) return ws;
    if (owner && owner->window()) {
        if (auto* ws = owner->window()->findChild<WorkspaceService*>()) return ws;
    }
    if (widget && widget->window()) {
        if (auto* ws = widget->window()->findChild<WorkspaceService*>()) return ws;
    }
    if (const auto& wbOwner = ArtifactContextMenuEngine::workbenchActions().owner) {
        if (auto* ws = wbOwner->findChild<WorkspaceService*>()) return ws;
    }
    return nullptr;
}

inline void requestDashboardWidgetRefresh(DashboardWidgetBase* owner) {
    if (!owner) return;
    for (QObject* p = owner; p; p = p->parent()) {
        if (auto* frame = qobject_cast<DashboardWidgetFrame*>(p)) {
            emit frame->refreshRequested(owner->instanceId());
            return;
        }
    }
}

inline void configureDashboardArtifactMenuRequest(ArtifactMenuRequest& req,
                                                  DashboardWidgetBase* owner,
                                                  const QWidget* view,
                                                  WorkspaceService* ws,
                                                  std::optional<ModuleKind> fallbackModule = std::nullopt) {
    req.ws = ws ? ws : resolveWorkspaceService(view, owner);
    const auto summary = (req.ws && req.ws->isOpen() && !req.artifactId.isEmpty())
        ? req.ws->index().findArtifact(req.artifactId)
        : std::nullopt;
    if (!summary || ArtifactContextMenuEngine::supportsEditor(summary->type)) {
        if (!req.artifactId.isEmpty()) {
            req.onOpen = [owner](const QString& aid) { emit owner->requestOpenArtifactEditor(aid); };
        }
    } else if (!ArtifactContextMenuEngine::workbenchActions().navigateToArtifact) {
        if (fallbackModule.has_value()) {
            const ModuleKind mod = *fallbackModule;
            req.onOpen = [owner, mod](const QString&) { emit owner->requestSwitchModule(mod); };
        } else {
            req.onOpen = [owner](const QString& aid) { emit owner->requestLocateArtifact(aid); };
        }
    }
    req.onLocate = [owner](const QString& aid) { emit owner->requestLocateArtifact(aid); };
    req.onOpenTraceability = [owner](const QString& aid) { emit owner->requestOpenInTraceability(aid); };
    req.onReviewSuspectLinks = [owner]() { emit owner->requestOpenSuspectLinks(); };
    req.onMutated = [owner](const QString&) { requestDashboardWidgetRefresh(owner); };
}

inline void attachArtifactTableContextMenu(QTableWidget* table,
                                           DashboardWidgetBase* owner,
                                           WorkspaceService* const* wsPtr,
                                           std::optional<ModuleKind> fallbackModule = std::nullopt) {
    ArtifactContextMenuEngine::attachToTable(
        table, owner, nullptr,
        [table](int row) {
            auto* it = table->item(row, 0);
            return it ? it->data(kRoleArtifactId).toString() : QString();
        },
        ArtifactMenuSource::DashboardWidget,
        [table, owner, wsPtr, fallbackModule](ArtifactMenuRequest& req, int) {
            if (req.artifactId.isEmpty()) return;
            configureDashboardArtifactMenuRequest(req, owner, table, wsPtr ? *wsPtr : nullptr, fallbackModule);
        });
}

inline void setupCompactArtifactTable(QTableWidget* table,
                                      const QStringList& headers,
                                      DashboardWidgetBase* owner,
                                      bool allowSuspectAction = false) {
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    plm::styleCompactTable(table);
    table->setMinimumWidth(0);
    table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setVisible(false);

    QObject::connect(table, &QTableWidget::cellClicked, owner, [table, owner](int row, int) {
        if (auto* it = table->item(row, 0)) {
            const QString id = it->data(kRoleArtifactId).toString();
            if (!id.isEmpty()) emit owner->artifactSelected(id);
        }
    });
    QObject::connect(table, &QTableWidget::cellDoubleClicked, owner, [table, owner](int row, int) {
        if (auto* it = table->item(row, 0)) {
            const QString id = it->data(kRoleArtifactId).toString();
            if (!id.isEmpty()) emit owner->requestOpenArtifactEditor(id);
        }
    });
    QObject::connect(table, &QTableWidget::customContextMenuRequested, owner,
                     [table, owner, allowSuspectAction](const QPoint& pos) {
        const QTableWidgetItem* rowItem = table->itemAt(pos);
        if (!rowItem) return;
        table->selectRow(rowItem->row());
        const auto* idItem = table->item(rowItem->row(), 0);
        if (!idItem) return;
        const QString id = idItem->data(kRoleArtifactId).toString();
        if (id.isEmpty()) return;

        ArtifactMenuRequest req;
        req.parent = table;
        req.artifactId = id;
        req.globalPos = table->viewport()->mapToGlobal(pos);
        req.source = ArtifactMenuSource::DashboardWidget;
        req.forceSuspectAction = allowSuspectAction;
        configureDashboardArtifactMenuRequest(req, owner, table, nullptr);
        ArtifactContextMenuEngine::execMenu(req);
    });
}

} // namespace plm::dash
