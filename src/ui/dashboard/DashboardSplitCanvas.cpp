#include "ui/dashboard/DashboardSplitCanvas.h"
#include "core/model/DashboardLayoutTree.h"
#include "ui/common/IconProvider.h"
#include "ui/dashboard/DashboardWidgetBase.h"
#include "ui/dashboard/DashboardWidgetFrame.h"
#include "ui/dashboard/DashboardWidgetRegistry.h"

#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace plm {

namespace {

// Vertical column / top-banner drop zone (classic IBM ELM column drag & drop)
class ElmColumnDropZone : public QWidget {
public:
    ElmColumnDropZone(int columnIndex, bool isTopZone, bool readOnly, QWidget* parent)
        : QWidget(parent)
        , m_columnIndex(columnIndex)
        , m_isTopZone(isTopZone)
        , m_readOnly(readOnly) {
        setAcceptDrops(!readOnly);
        setMinimumWidth(0);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

        m_lay = new QVBoxLayout(this);
        m_lay->setContentsMargins(0, 0, 0, 0);
        m_lay->setSpacing(6);
    }

    QVBoxLayout* cardsLayout() const { return m_lay; }
    void setReadOnlyMode(bool ro) {
        m_readOnly = ro;
        setAcceptDrops(!ro);
        if (ro) {
            m_dropActive = false;
            update();
        }
    }

    void addCard(DashboardWidgetFrame* frame) {
        m_cards.append(frame);
        m_lay->addWidget(frame);
    }

    void finishLayout(bool showEmptyHint, std::function<void()> onAddHere) {
        if (m_cards.isEmpty() && showEmptyHint && !m_readOnly) {
            auto* emptyFrame = new QFrame(this);
            emptyFrame->setFrameShape(QFrame::StyledPanel);
            emptyFrame->setFrameShadow(QFrame::Sunken);
            emptyFrame->setMinimumHeight(m_isTopZone ? 44 : 110);
            emptyFrame->setMinimumWidth(0);
            auto* el = new QHBoxLayout(emptyFrame);
            el->setAlignment(Qt::AlignCenter);
            el->setSpacing(6);
            auto* lbl = new QLabel(
                m_isTopZone ? tr("Drop widgets here for full-width banner")
                            : tr("Drop widgets here"),
                emptyFrame);
            lbl->setForegroundRole(QPalette::PlaceholderText);
            el->addWidget(lbl);
            auto* btn = new QPushButton(IconProvider::add(), tr("Add Widget"), emptyFrame);
            btn->setFixedHeight(22);
            QObject::connect(btn, &QPushButton::clicked, emptyFrame, [onAddHere]() {
                if (onAddHere) onAddHere();
            });
            el->addWidget(btn);
            m_lay->addWidget(emptyFrame);
        }
        if (!m_isTopZone) {
            m_lay->addStretch(1);
        }
    }

    std::function<void(const QString& widgetId, int col, int idx)> onMoveDrop;
    std::function<void(const QString& typeId, int col, int idx)> onNewDrop;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (m_readOnly) { event->ignore(); return; }
        const QMimeData* md = event->mimeData();
        if (md && (md->hasFormat(QString::fromLatin1(DashboardWidgetFrame::kMimeMoveWidget)) ||
                   md->hasFormat(QString::fromLatin1(DashboardWidgetFrame::kMimeNewWidget)))) {
            event->acceptProposedAction();
            m_dropActive = true;
            updateIndicatorForY(event->position().toPoint().y());
            return;
        }
        event->ignore();
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        if (m_readOnly) { event->ignore(); return; }
        const QMimeData* md = event->mimeData();
        if (md && (md->hasFormat(QString::fromLatin1(DashboardWidgetFrame::kMimeMoveWidget)) ||
                   md->hasFormat(QString::fromLatin1(DashboardWidgetFrame::kMimeNewWidget)))) {
            event->acceptProposedAction();
            m_dropActive = true;
            updateIndicatorForY(event->position().toPoint().y());
            return;
        }
        event->ignore();
    }

    void dragLeaveEvent(QDragLeaveEvent*) override {
        m_dropActive = false;
        update();
    }

    void dropEvent(QDropEvent* event) override {
        m_dropActive = false;
        update();
        if (m_readOnly) { event->ignore(); return; }
        const QMimeData* md = event->mimeData();
        if (!md) return;

        updateIndicatorForY(event->position().toPoint().y());
        const int idx = m_dropInsertIndex;

        if (md->hasFormat(QString::fromLatin1(DashboardWidgetFrame::kMimeMoveWidget))) {
            const QString wid = QString::fromUtf8(
                md->data(QString::fromLatin1(DashboardWidgetFrame::kMimeMoveWidget)));
            event->acceptProposedAction();
            if (onMoveDrop) onMoveDrop(wid, m_columnIndex, idx);
            return;
        }
        if (md->hasFormat(QString::fromLatin1(DashboardWidgetFrame::kMimeNewWidget))) {
            const QString tid = QString::fromUtf8(
                md->data(QString::fromLatin1(DashboardWidgetFrame::kMimeNewWidget)));
            event->acceptProposedAction();
            if (onNewDrop) onNewDrop(tid, m_columnIndex, idx);
            return;
        }
    }

    void paintEvent(QPaintEvent* event) override {
        QWidget::paintEvent(event);
        if (!m_dropActive) return;

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor hl = palette().color(QPalette::Highlight);

        // Subtle column outline while dragging over it
        QColor border = hl;
        border.setAlpha(120);
        p.setPen(QPen(border, 1.5, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(rect().adjusted(1, 1, -2, -2), 3.0, 3.0);

        // Bold 3px horizontal insertion indicator bar at the exact drop Y
        p.setPen(Qt::NoPen);
        p.setBrush(hl);
        const int y = std::clamp(m_dropIndicatorY, 2, std::max(2, height() - 5));
        p.drawRoundedRect(QRect(4, y - 2, std::max(10, width() - 8), 4), 2.0, 2.0);
    }

private:
    void updateIndicatorForY(int y) {
        m_dropInsertIndex = m_cards.size();
        m_dropIndicatorY = m_cards.isEmpty() ? 6 : (m_cards.last()->geometry().bottom() + 3);
        for (int i = 0; i < m_cards.size(); ++i) {
            const QRect r = m_cards[i]->geometry();
            if (y < r.center().y()) {
                m_dropInsertIndex = i;
                m_dropIndicatorY = std::max(2, r.top() - 3);
                break;
            }
        }
        update();
    }

    int m_columnIndex = 0;
    bool m_isTopZone = false;
    bool m_readOnly = false;
    QVBoxLayout* m_lay = nullptr;
    QList<DashboardWidgetFrame*> m_cards;
    bool m_dropActive = false;
    int m_dropInsertIndex = 0;
    int m_dropIndicatorY = 4;
};

} // namespace

DashboardSplitCanvas::DashboardSplitCanvas(QWidget* parent)
    : QScrollArea(parent) {
    setObjectName(QStringLiteral("DashboardSplitCanvas"));
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setMinimumWidth(0);
}

void DashboardSplitCanvas::rebuildFromTab(const DashboardTab& tab,
                                          bool readOnly,
                                          const QList<QPair<QString, QString>>& allTabs) {
    m_readOnly = readOnly;
    m_allTabs = allTabs;
    m_frames.clear();

    if (m_canvasRoot) {
        takeWidget();
        m_canvasRoot->deleteLater();
        m_canvasRoot = nullptr;
    }

    // Native OS QWidget (inherits system QPalette::Window — zero white background!)
    m_canvasRoot = new QWidget(viewport());
    m_canvasRoot->setMinimumWidth(0);
    auto* rootLay = new QVBoxLayout(m_canvasRoot);
    rootLay->setContentsMargins(6, 6, 6, 8);
    rootLay->setSpacing(6);

    const int colCount = columnCountForLayout(tab.columnLayout);
    const QList<int> stretches = columnStretchesForLayout(tab.columnLayout);

    auto makeFrame = [&](const DashboardWidgetInstance& inst, QWidget* host) -> DashboardWidgetFrame* {
        const WidgetDescriptor* desc = DashboardWidgetRegistry::find(inst.typeId);
        const QString defTitle = desc ? desc->displayName : inst.typeId;
        const QIcon ic = (desc && desc->iconFn) ? desc->iconFn() : IconProvider::dashboard();

        DashboardWidgetBase* body = DashboardWidgetRegistry::createWidget(
            inst.typeId, inst.instanceId, inst.config, host);
        auto* frame = new DashboardWidgetFrame(inst, defTitle, ic, body, colCount, m_readOnly, host);
        frame->setAvailableTabTargets(m_allTabs);
        m_frames.insert(inst.instanceId, frame);
        wireWidgetSignals(body, frame);
        return frame;
    };

    auto wireZone = [&](ElmColumnDropZone* zone) {
        zone->onMoveDrop = [this](const QString& wid, int col, int idx) {
            emit requestMoveWidget(wid, col, idx);
        };
        zone->onNewDrop = [this](const QString& tid, int col, int idx) {
            emit requestDropNewWidget(tid, col, idx);
        };
    };

    // 1. Optional Full-Width Top Banner Zone (column = -1)
    // Shown whenever it has widgets OR while in Edit Mode so users can drag widgets into full-width top zone
    const auto topWidgets = DashboardLayoutTree::widgetsInColumn(tab, kDashboardTopZoneColumn);
    if (!topWidgets.isEmpty() || !m_readOnly) {
        auto* topZone = new ElmColumnDropZone(kDashboardTopZoneColumn, /*isTopZone=*/true, m_readOnly, m_canvasRoot);
        wireZone(topZone);
        for (const auto& w : topWidgets) {
            topZone->addCard(makeFrame(w, topZone));
        }
        topZone->finishLayout(topWidgets.isEmpty(), [this]() {
            emit requestAddWidgetToColumn(kDashboardTopZoneColumn);
        });
        rootLay->addWidget(topZone);
    }

    // 2. Classic IBM ELM Columns (1, 2, or 3 fluid proportional columns)
    auto* colsRow = new QHBoxLayout();
    colsRow->setContentsMargins(0, 0, 0, 0);
    colsRow->setSpacing(6);

    const bool wholeTabEmpty = tab.widgets.isEmpty();
    for (int c = 0; c < colCount; ++c) {
        auto* colZone = new ElmColumnDropZone(c, /*isTopZone=*/false, m_readOnly, m_canvasRoot);
        wireZone(colZone);
        const auto colWidgets = DashboardLayoutTree::widgetsInColumn(tab, c);
        for (const auto& w : colWidgets) {
            colZone->addCard(makeFrame(w, colZone));
        }
        colZone->finishLayout(wholeTabEmpty || colWidgets.isEmpty(), [this, c]() {
            emit requestAddWidgetToColumn(c);
        });
        const int stretch = (c < stretches.size()) ? stretches[c] : 50;
        colsRow->addWidget(colZone, stretch);
    }
    rootLay->addLayout(colsRow, 1);

    setWidget(m_canvasRoot);
}

void DashboardSplitCanvas::wireWidgetSignals(DashboardWidgetBase* body, DashboardWidgetFrame* frame) {
    if (frame) {
        connect(frame, &DashboardWidgetFrame::collapsedToggled, this, &DashboardSplitCanvas::widgetCollapsedToggled);
        connect(frame, &DashboardWidgetFrame::heightResized, this, &DashboardSplitCanvas::widgetHeightResized);
        connect(frame, &DashboardWidgetFrame::refreshRequested, this, &DashboardSplitCanvas::widgetRefreshRequested);
        connect(frame, &DashboardWidgetFrame::renameRequested, this, &DashboardSplitCanvas::widgetRenameRequested);
        connect(frame, &DashboardWidgetFrame::accentChanged, this, &DashboardSplitCanvas::widgetAccentChanged);
        connect(frame, &DashboardWidgetFrame::duplicateRequested, this, &DashboardSplitCanvas::widgetDuplicateRequested);
        connect(frame, &DashboardWidgetFrame::moveToColumnRequested, this, &DashboardSplitCanvas::widgetMoveToColumnRequested);
        connect(frame, &DashboardWidgetFrame::moveToTabRequested, this, &DashboardSplitCanvas::widgetMoveToTabRequested);
        connect(frame, &DashboardWidgetFrame::removeRequested, this, &DashboardSplitCanvas::widgetRemoveRequested);
        connect(frame, &DashboardWidgetFrame::configChanged, this, &DashboardSplitCanvas::widgetConfigChanged);
        connect(frame, &DashboardWidgetFrame::maximizeRequested, this, &DashboardSplitCanvas::widgetMaximizeRequested);
    }
    if (body) {
        connect(body, &DashboardWidgetBase::artifactSelected, this, &DashboardSplitCanvas::artifactSelected);
        connect(body, &DashboardWidgetBase::requestOpenArtifactEditor, this, &DashboardSplitCanvas::requestOpenArtifactEditor);
        connect(body, &DashboardWidgetBase::requestOpenSuspectLinks, this, &DashboardSplitCanvas::requestOpenSuspectLinks);
        connect(body, &DashboardWidgetBase::requestJumpToSprints, this, &DashboardSplitCanvas::requestJumpToSprints);
        connect(body, &DashboardWidgetBase::requestSwitchModule, this, &DashboardSplitCanvas::requestSwitchModule);
        connect(body, &DashboardWidgetBase::requestSelectProject, this, &DashboardSplitCanvas::requestSelectProject);
        connect(body, &DashboardWidgetBase::requestLocateArtifact, this, &DashboardSplitCanvas::requestLocateArtifact);
        connect(body, &DashboardWidgetBase::requestOpenInTraceability, this, &DashboardSplitCanvas::requestOpenInTraceability);
        connect(body, &DashboardWidgetBase::requestOpenWikiPage, this, &DashboardSplitCanvas::requestOpenWikiPage);
        connect(body, &DashboardWidgetBase::requestShowGitStatus, this, &DashboardSplitCanvas::requestShowGitStatus);
        connect(body, &DashboardWidgetBase::configModified, this, [this, id = body->instanceId()](const QVariantMap& cfg) {
            emit widgetConfigChanged(id, cfg);
        });
    }
}

void DashboardSplitCanvas::refreshAllWidgets(const DashboardDataSnapshot& snap) {
    for (auto it = m_frames.constBegin(); it != m_frames.constEnd(); ++it) {
        if (DashboardWidgetFrame* frame = it.value()) {
            frame->setSnapshotForSettings(&snap);
            if (auto* body = frame->bodyWidget()) {
                body->refreshData(snap);
            }
        }
    }
}

void DashboardSplitCanvas::refreshSingleWidget(const QString& instanceId, const DashboardDataSnapshot& snap) {
    if (auto* frame = m_frames.value(instanceId, nullptr)) {
        frame->setSnapshotForSettings(&snap);
        if (auto* body = frame->bodyWidget()) {
            body->refreshData(snap);
        }
    }
}

void DashboardSplitCanvas::setReadOnly(bool readOnly) {
    m_readOnly = readOnly;
    for (auto* frame : std::as_const(m_frames)) {
        if (frame) frame->setReadOnly(readOnly);
    }
    if (m_canvasRoot) {
        const auto widgets = m_canvasRoot->findChildren<QWidget*>();
        for (auto* w : widgets) {
            if (auto* z = dynamic_cast<ElmColumnDropZone*>(w)) {
                z->setReadOnlyMode(readOnly);
            }
        }
    }
}

} // namespace plm
