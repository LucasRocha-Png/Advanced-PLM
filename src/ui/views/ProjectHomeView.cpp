#include "ui/views/ProjectHomeView.h"
#include "core/model/DashboardLayoutTree.h"
#include "core/service/DashboardTemplates.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/YamlSerializer.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/ModuleToolbarHelper.h"
#include "ui/dashboard/DashboardSplitCanvas.h"
#include "ui/dashboard/DashboardWidgetBase.h"
#include "ui/dashboard/DashboardWidgetFrame.h"
#include "ui/dashboard/DashboardWidgetRegistry.h"

#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

ProjectHomeView::ProjectHomeView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent)
    , m_ws(workspace) {
    setObjectName(QStringLiteral("ProjectHomeView"));
    setMinimumWidth(0);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // -----------------------------------------------------------------------
    // Native Top Control Bar (View Mode = Tabs + Edit + Refresh; Edit Mode reveals tools)
    // -----------------------------------------------------------------------
    auto* topBar = new QWidget(this);
    topBar->setObjectName(QStringLiteral("ModuleToolbarFrame"));
    topBar->setMinimumWidth(0);
    auto* topLay = new QHBoxLayout(topBar);
    topLay->setContentsMargins(8, 4, 8, 4);
    topLay->setSpacing(6);
    topLay->setAlignment(Qt::AlignVCenter);

    m_tabBar = new QTabBar(topBar);
    m_tabBar->setObjectName(QStringLiteral("ProjectHomeTabBar"));
    m_tabBar->setDrawBase(false);
    m_tabBar->setExpanding(false);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setElideMode(Qt::ElideRight);
    m_tabBar->setMinimumWidth(0);
    m_tabBar->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
    topLay->addWidget(m_tabBar);

    m_btnAddTab = new QToolButton(topBar);
    m_btnAddTab->setIcon(IconProvider::add());
    m_btnAddTab->setToolTip(tr("Add new tab"));
    m_btnAddTab->setAutoRaise(true);
    styleToolbarButton(m_btnAddTab, true);
    topLay->addWidget(m_btnAddTab);

    topLay->addStretch(1);

    // Subproject inheritance pill & quick customize action
    m_inheritedBadge = new QLabel(topBar);
    m_inheritedBadge->setForegroundRole(QPalette::WindowText);
    m_inheritedBadge->setVisible(false);
    topLay->addWidget(m_inheritedBadge);

    m_btnCustomizeLocal = new QPushButton(IconProvider::editPage(), tr("Customize Locally"), topBar);
    m_btnCustomizeLocal->setToolTip(tr("Copy inherited layout to this subproject's dashboard.yaml for local editing"));
    m_btnCustomizeLocal->setVisible(false);
    styleToolbarButton(m_btnCustomizeLocal);
    topLay->addWidget(m_btnCustomizeLocal);

    // View-mode primary Edit button
    m_btnEdit = new QPushButton(IconProvider::editPage(), tr("Edit"), topBar);
    m_btnEdit->setObjectName(QStringLiteral("ProjectHomeEditButton"));
    m_btnEdit->setToolTip(tr("Customize tabs, column layout, widgets, text notes, and photos"));
    styleToolbarButton(m_btnEdit);
    topLay->addWidget(m_btnEdit);

    topLay->addWidget(makeToolbarSeparator(topBar));

    // Edit-mode-only controls (hidden until user clicks Edit!)
    m_layoutLabel = makeToolbarLabel(tr("Layout:"), topBar);
    topLay->addWidget(m_layoutLabel);

    m_layoutCombo = new QComboBox(topBar);
    m_layoutCombo->setToolTip(tr("Column layout for this tab"));
    m_layoutCombo->addItem(tr("1 Column"), static_cast<int>(TabColumnLayout::OneColumn));
    m_layoutCombo->addItem(tr("2 Columns (50/50)"), static_cast<int>(TabColumnLayout::TwoEqual));
    m_layoutCombo->addItem(tr("2 Columns (62/38)"), static_cast<int>(TabColumnLayout::TwoLeftWide));
    m_layoutCombo->addItem(tr("2 Columns (38/62)"), static_cast<int>(TabColumnLayout::TwoRightWide));
    m_layoutCombo->addItem(tr("3 Columns (33/33/33)"), static_cast<int>(TabColumnLayout::ThreeEqual));
    m_layoutCombo->addItem(tr("3 Columns (25/50/25)"), static_cast<int>(TabColumnLayout::ThreeCenterWide));
    styleToolbarInput(m_layoutCombo);
    topLay->addWidget(m_layoutCombo);

    topLay->addWidget(makeToolbarSeparator(topBar));

    m_btnAddWidget = new QToolButton(topBar);
    m_btnAddWidget->setIcon(IconProvider::add());
    m_btnAddWidget->setText(tr("Add Widget"));
    m_btnAddWidget->setToolTip(tr("Open Widget Catalog (37 widgets)"));
    m_btnAddWidget->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_btnAddWidget->setAutoRaise(true);
    m_btnAddWidget->setCheckable(true);
    styleToolbarButton(m_btnAddWidget);
    topLay->addWidget(m_btnAddWidget);

    m_btnTemplates = new QToolButton(topBar);
    m_btnTemplates->setIcon(IconProvider::properties());
    m_btnTemplates->setText(tr("Templates"));
    m_btnTemplates->setToolTip(tr("Apply preset template, import/export YAML, or manage subproject inheritance"));
    m_btnTemplates->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_btnTemplates->setAutoRaise(true);
    m_btnTemplates->setPopupMode(QToolButton::InstantPopup);
    styleToolbarButton(m_btnTemplates);
    topLay->addWidget(m_btnTemplates);

    topLay->addWidget(makeToolbarSeparator(topBar));

    m_btnSave = new QPushButton(IconProvider::save(), tr("Save"), topBar);
    m_btnSave->setToolTip(tr("Save changes to dashboard.yaml (Ctrl+S)"));
    styleToolbarButton(m_btnSave);
    m_btnSave->setEnabled(false);
    topLay->addWidget(m_btnSave);

    m_btnDoneEdit = new QPushButton(tr("Done"), topBar);
    m_btnDoneEdit->setToolTip(tr("Exit edit mode"));
    styleToolbarButton(m_btnDoneEdit);
    topLay->addWidget(m_btnDoneEdit);

    topLay->addWidget(makeToolbarSeparator(topBar));

    m_btnRefresh = new QToolButton(topBar);
    m_btnRefresh->setIcon(IconProvider::reload());
    m_btnRefresh->setToolTip(tr("Refresh all widgets"));
    m_btnRefresh->setAutoRaise(true);
    styleToolbarButton(m_btnRefresh, true);
    topLay->addWidget(m_btnRefresh);

    new ToolbarSeparatorSynchronizer(topBar, topLay);

    outer->addWidget(topBar);
    outer->addWidget(makeToolbarBottomDivider(this));

    // IBM ELM Column-Zone Canvas
    m_canvas = new DashboardSplitCanvas(this);
    outer->addWidget(m_canvas, 1);

    // -----------------------------------------------------------------------
    // Signal Wiring
    // -----------------------------------------------------------------------
    connect(m_tabBar, &QTabBar::currentChanged, this, [this](int idx) {
        if (m_syncingTabs || idx < 0 || idx >= m_config.tabs.size()) return;
        m_config.activeTabId = m_config.tabs[idx].tabId;
        syncLayoutCombo();
        rebuildActiveCanvas();
        refreshActiveCanvasData();
        emit activeTabChanged(idx);
    });
    connect(m_tabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
        if (m_syncingTabs || !m_editMode || m_isInherited) return;
        if (from >= 0 && from < m_config.tabs.size() && to >= 0 && to < m_config.tabs.size()) {
            m_config.tabs.move(from, to);
            setDirty(true);
            emit dashboardStructureChanged();
            emit activeTabChanged(activeTabIndex());
        }
    });
    connect(m_tabBar, &QTabBar::tabBarDoubleClicked, this, [this](int idx) {
        if (m_editMode && !m_isInherited && idx >= 0) onRenameTab(idx);
    });
    connect(m_tabBar, &QWidget::customContextMenuRequested, this, &ProjectHomeView::onTabContextMenu);

    connect(m_btnAddTab, &QToolButton::clicked, this, [this]() {
        if (!m_editMode || m_isInherited) return;
        bool ok = false;
        const QString title = QInputDialog::getText(this, tr("New Dashboard Tab"),
                                                    tr("Tab name:"), QLineEdit::Normal,
                                                    tr("Custom Tab"), &ok);
        if (ok && !title.trimmed().isEmpty()) {
            addNewTab(title.trimmed());
        }
    });

    connect(m_btnCustomizeLocal, &QPushButton::clicked, this, [this]() {
        if (customizeLocally()) {
            setEditMode(true);
        }
    });

    connect(m_btnEdit, &QPushButton::clicked, this, [this]() {
        setEditMode(true);
    });

    connect(m_btnDoneEdit, &QPushButton::clicked, this, [this]() {
        if (m_dirty) {
            if (!confirmDiscardChanges()) return;
            // Reload cleanly if user chose Discard
            if (!m_dirty) {
                loadDashboardFromWorkspace();
                refreshActiveCanvasData();
            }
        }
        setEditMode(false);
    });

    connect(m_layoutCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (m_syncingLayoutCombo || !m_editMode || m_isInherited) return;
        setActiveTabLayout(static_cast<TabColumnLayout>(m_layoutCombo->currentData().toInt()));
    });

    connect(m_btnAddWidget, &QToolButton::toggled, this, [this](bool checked) {
        emit requestToggleWidgetCatalog(checked && m_editMode && !m_isInherited, 0);
    });

    connect(m_btnSave, &QPushButton::clicked, this, &ProjectHomeView::saveDashboard);
    connect(m_btnRefresh, &QToolButton::clicked, this, &ProjectHomeView::refresh);

    auto* saveShortcut = new QShortcut(QKeySequence::Save, this);
    saveShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(saveShortcut, &QShortcut::activated, this, [this]() {
        if (m_dirty && !m_isInherited) saveDashboard();
    });

    // Canvas column drag & drop + frame actions
    connect(m_canvas, &DashboardSplitCanvas::requestDropNewWidget, this,
            [this](const QString& typeId, int targetCol, int insertIdx) {
        if (!m_editMode || m_isInherited) return;
        addWidget(typeId, targetCol, insertIdx);
    });
    connect(m_canvas, &DashboardSplitCanvas::requestMoveWidget, this,
            [this](const QString& widgetId, int targetCol, int insertIdx) {
        if (!m_editMode || m_isInherited) return;
        auto* tab = activeTab();
        if (!tab) return;
        if (DashboardLayoutTree::moveWidget(*tab, widgetId, targetCol, insertIdx)) {
            setDirty(true);
            rebuildActiveCanvas();
            refreshActiveCanvasData();
            emit dashboardStructureChanged();
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::requestAddWidgetToColumn, this, [this](int col) {
        if (!m_editMode || m_isInherited) return;
        const QSignalBlocker blk(m_btnAddWidget);
        m_btnAddWidget->setChecked(true);
        emit requestToggleWidgetCatalog(true, col);
    });

    connect(m_canvas, &DashboardSplitCanvas::widgetCollapsedToggled, this,
            [this](const QString& id, bool collapsed) {
        if (auto* tab = activeTab()) {
            if (auto* w = tab->findWidget(id)) {
                w->collapsed = collapsed;
                if (m_editMode && !m_isInherited) setDirty(true);
            }
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetHeightResized, this,
            [this](const QString& id, int newHeightPx) {
        if (!m_editMode || m_isInherited) return;
        if (auto* tab = activeTab()) {
            if (auto* w = tab->findWidget(id)) {
                w->heightPx = newHeightPx;
                setDirty(true);
            }
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetRefreshRequested, this, [this](const QString& id) {
        if (!m_ws || !m_ws->isOpen()) return;
        m_lastSnapshot = DashboardDataSnapshot::build(
            m_ws, m_projectPath, m_includeSubprojects,
            m_isInherited ? m_inheritedFromPath : m_projectPath, m_gitStatus);
        m_canvas->refreshSingleWidget(id, m_lastSnapshot);
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetRenameRequested, this,
            [this](const QString& id, const QString& newTitle) {
        if (!m_editMode || m_isInherited) return;
        if (auto* tab = activeTab()) {
            if (auto* w = tab->findWidget(id)) {
                w->title = newTitle;
                setDirty(true);
                emit dashboardStructureChanged();
            }
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetAccentChanged, this,
            [this](const QString& id, const QString& tone) {
        if (!m_editMode || m_isInherited) return;
        if (auto* tab = activeTab()) {
            if (auto* w = tab->findWidget(id)) {
                w->accentTone = tone;
                setDirty(true);
            }
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetMoveToColumnRequested, this,
            [this](const QString& id, int targetCol) {
        if (!m_editMode || m_isInherited) return;
        if (auto* tab = activeTab()) {
            if (DashboardLayoutTree::moveWidget(*tab, id, targetCol, -1)) {
                setDirty(true);
                rebuildActiveCanvas();
                refreshActiveCanvasData();
                emit dashboardStructureChanged();
            }
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetDuplicateRequested, this, [this](const QString& id) {
        if (!m_editMode || m_isInherited) return;
        auto* tab = activeTab();
        if (!tab) return;
        const auto* orig = tab->findWidget(id);
        if (!orig) return;
        DashboardWidgetInstance copy = *orig;
        copy.instanceId = DashboardLayoutTree::generateId(QStringLiteral("w"));
        DashboardLayoutTree::insertWidget(*tab, std::move(copy), orig->column, orig->order + 1);
        setDirty(true);
        rebuildActiveCanvas();
        refreshActiveCanvasData();
        emit dashboardStructureChanged();
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetMoveToTabRequested, this,
            [this](const QString& id, const QString& targetTabId) {
        if (!m_editMode || m_isInherited) return;
        auto* srcTab = activeTab();
        auto* dstTab = m_config.findTab(targetTabId);
        if (!srcTab || !dstTab || srcTab == dstTab) return;
        const auto* orig = srcTab->findWidget(id);
        if (!orig) return;
        DashboardWidgetInstance moved = *orig;
        DashboardLayoutTree::removeWidget(*srcTab, id);
        DashboardLayoutTree::insertWidget(*dstTab, std::move(moved), 0, -1);
        setDirty(true);
        rebuildActiveCanvas();
        refreshActiveCanvasData();
        emit dashboardStructureChanged();
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetRemoveRequested, this, [this](const QString& id) {
        if (!m_editMode || m_isInherited) return;
        if (auto* tab = activeTab()) {
            DashboardLayoutTree::removeWidget(*tab, id);
            setDirty(true);
            rebuildActiveCanvas();
            refreshActiveCanvasData();
            emit dashboardStructureChanged();
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetConfigChanged, this,
            [this](const QString& id, const QVariantMap& cfg) {
        const bool wasInherited = m_isInherited;
        if (m_isInherited) {
            // Auto-materialize the inherited Project Home locally so inline edits
            // (e.g. adding a photo or Markdown note on a subproject) are never lost.
            m_isInherited = false;
            m_inheritedFromPath = m_projectPath;
            m_config.inheritFromParent = false;
        }
        if (auto* tab = activeTab()) {
            if (auto* w = tab->findWidget(id)) {
                w->config = cfg;
                if (m_editMode) {
                    setDirty(true);
                } else {
                    // Quick inline edits in view mode (e.g. add photo, edit Markdown, scope dropdown)
                    saveDashboard();
                }
                if (wasInherited) {
                    updateToolbarState();
                    m_lastSnapshot = DashboardDataSnapshot::build(
                        m_ws, m_projectPath, m_includeSubprojects,
                        m_projectPath, m_gitStatus);
                }
                m_canvas->refreshSingleWidget(id, m_lastSnapshot);
            }
        }
    });
    connect(m_canvas, &DashboardSplitCanvas::widgetMaximizeRequested, this, &ProjectHomeView::onMaximizeWidget);

    // Bubble domain navigation signals out to MainWindow
    connect(m_canvas, &DashboardSplitCanvas::artifactSelected, this, &ProjectHomeView::artifactSelected);
    connect(m_canvas, &DashboardSplitCanvas::requestOpenArtifactEditor, this, &ProjectHomeView::requestOpenArtifactEditor);
    connect(m_canvas, &DashboardSplitCanvas::requestOpenSuspectLinks, this, &ProjectHomeView::requestOpenSuspectLinks);
    connect(m_canvas, &DashboardSplitCanvas::requestJumpToSprints, this, &ProjectHomeView::requestJumpToSprints);
    connect(m_canvas, &DashboardSplitCanvas::requestSwitchModule, this, &ProjectHomeView::requestSwitchModule);
    connect(m_canvas, &DashboardSplitCanvas::requestSelectProject, this, &ProjectHomeView::requestSelectProject);
    connect(m_canvas, &DashboardSplitCanvas::requestLocateArtifact, this, &ProjectHomeView::requestLocateArtifact);
    connect(m_canvas, &DashboardSplitCanvas::requestOpenInTraceability, this, &ProjectHomeView::requestOpenInTraceability);
    connect(m_canvas, &DashboardSplitCanvas::requestOpenWikiPage, this, &ProjectHomeView::requestOpenWikiPage);
    connect(m_canvas, &DashboardSplitCanvas::requestShowGitStatus, this, &ProjectHomeView::requestShowGitStatus);

    updateToolbarState();
}

void ProjectHomeView::setProject(const QString& projectRelPath) {
    if (m_projectPath != projectRelPath) {
        if (m_dirty && !confirmDiscardChanges()) {
            return;
        }
        m_projectPath = projectRelPath;
        m_editMode = false;
        setDirty(false);
        loadDashboardFromWorkspace();
    } else if (m_config.tabs.isEmpty()) {
        loadDashboardFromWorkspace();
    }
    refresh();
}

void ProjectHomeView::setIncludeSubprojects(bool include) {
    if (m_includeSubprojects == include) return;
    m_includeSubprojects = include;
    scheduleRefresh();
}

void ProjectHomeView::setGitStatus(const GitStatusSummary& status) {
    m_gitStatus = status;
    m_lastSnapshot.gitStatus = status;
    if (m_canvas) {
        for (auto* frame : m_canvas->allFrames()) {
            if (frame && frame->instance().typeId == QLatin1String("git_status_widget")) {
                if (auto* body = frame->bodyWidget()) {
                    body->refreshData(m_lastSnapshot);
                }
            }
        }
    }
}

void ProjectHomeView::setEditMode(bool editing) {
    const bool next = editing && !m_isInherited;
    if (m_editMode == next) return;
    m_editMode = next;
    if (!m_editMode) {
        const QSignalBlocker blk(m_btnAddWidget);
        m_btnAddWidget->setChecked(false);
        emit requestToggleWidgetCatalog(false, 0);
    }
    updateToolbarState();
    rebuildTabBar();
    rebuildActiveCanvas();
    refreshActiveCanvasData();
}

void ProjectHomeView::setCatalogOpenState(bool open) {
    if (!m_btnAddWidget) return;
    const QSignalBlocker blk(m_btnAddWidget);
    m_btnAddWidget->setChecked(open && m_editMode && !m_isInherited);
}

void ProjectHomeView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        m_refreshPending = false;
        refresh();
    });
}

void ProjectHomeView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_config.tabs.isEmpty()) {
        loadDashboardFromWorkspace();
    }
    refreshActiveCanvasData();
}

void ProjectHomeView::loadDashboardFromWorkspace() {
    if (!m_ws || !m_ws->isOpen()) return;
    m_config = m_ws->resolveDashboardConfig(m_projectPath, &m_isInherited, &m_inheritedFromPath);
    if (m_config.tabs.isEmpty()) {
        m_config = DashboardTemplates::makeDefaultElmDashboard();
    }
    if (!m_config.findTab(m_config.activeTabId)) {
        m_config.activeTabId = m_config.tabs.first().tabId;
    }
    if (m_isInherited) {
        m_editMode = false;
    }
    setDirty(false);
    rebuildTabBar();
    syncLayoutCombo();
    updateToolbarState();
    rebuildActiveCanvas();
    emit dashboardStructureChanged();
    emit activeTabChanged(activeTabIndex());
}

void ProjectHomeView::rebuildTabBar() {
    m_syncingTabs = true;
    while (m_tabBar->count() > 0) m_tabBar->removeTab(0);
    int activeIdx = 0;
    for (int i = 0; i < m_config.tabs.size(); ++i) {
        const auto& t = m_config.tabs[i];
        QString label = t.title;
        label.replace(QLatin1Char('&'), QStringLiteral("&&"));
        m_tabBar->addTab(label);
        if (t.tabId == m_config.activeTabId) activeIdx = i;
    }
    m_tabBar->setMovable(m_editMode && !m_isInherited);
    if (m_tabBar->count() > 0) {
        m_tabBar->setCurrentIndex(activeIdx);
    }
    m_syncingTabs = false;
}

void ProjectHomeView::syncLayoutCombo() {
    const auto* tab = activeTab();
    if (!tab || !m_layoutCombo) return;
    m_syncingLayoutCombo = true;
    const int idx = m_layoutCombo->findData(static_cast<int>(tab->columnLayout));
    if (idx >= 0) m_layoutCombo->setCurrentIndex(idx);
    m_syncingLayoutCombo = false;
}

void ProjectHomeView::rebuildActiveCanvas() {
    const auto* tab = activeTab();
    if (!tab) return;
    const bool readOnly = (!m_editMode || m_isInherited);
    m_canvas->rebuildFromTab(*tab, readOnly, tabTargetList());
}

void ProjectHomeView::refreshActiveCanvasData() {
    if (!m_ws || !m_ws->isOpen()) return;
    m_lastSnapshot = DashboardDataSnapshot::build(
        m_ws, m_projectPath, m_includeSubprojects,
        m_isInherited ? m_inheritedFromPath : m_projectPath,
        m_gitStatus);
    m_canvas->refreshAllWidgets(m_lastSnapshot);
}

void ProjectHomeView::updateToolbarState() {
    const bool isSub = !m_projectPath.trimmed().isEmpty();
    const bool editing = m_editMode && !m_isInherited;

    if (isSub && m_isInherited) {
        const QString srcLabel = m_ws ? m_ws->projectDisplayLabel(m_inheritedFromPath) : tr("Parent");
        m_inheritedBadge->setText(tr("Inherited from %1").arg(srcLabel));
        m_inheritedBadge->setVisible(true);
        m_btnCustomizeLocal->setVisible(true);
        m_btnEdit->setVisible(false);
    } else {
        m_inheritedBadge->setVisible(false);
        m_btnCustomizeLocal->setVisible(false);
        m_btnEdit->setVisible(!editing);
    }

    // Customization tools ONLY visible when user clicked Edit!
    m_btnAddTab->setVisible(editing);
    m_layoutLabel->setVisible(editing);
    m_layoutCombo->setVisible(editing);
    m_btnAddWidget->setVisible(editing);
    m_btnTemplates->setVisible(editing);
    m_btnSave->setVisible(editing);
    m_btnDoneEdit->setVisible(editing);

    if (!editing) {
        const QSignalBlocker blk(m_btnAddWidget);
        m_btnAddWidget->setChecked(false);
        emit requestToggleWidgetCatalog(false, 0);
    }

    m_btnSave->setEnabled(editing && m_dirty);
    m_btnSave->setText(m_dirty ? tr("Save*") : tr("Save"));

    // Rebuild Templates & Inheritance menu
    auto* menu = new QMenu(m_btnTemplates);
    if (isSub && !m_isInherited) {
        menu->addAction(IconProvider::reload(), tr("Inherit Project Home from Parent"),
                        this, &ProjectHomeView::resetToInheritFromParent);
        menu->addSeparator();
    }

    QMenu* presetMenu = menu->addMenu(tr("Apply Preset Template"));
    for (const auto& info : DashboardTemplates::availableTemplates()) {
        QAction* act = presetMenu->addAction(info.name, this, [this, id = info.id]() {
            applyTemplate(id);
        });
        act->setToolTip(info.description);
    }
    menu->addSeparator();
    menu->addAction(IconProvider::save(), tr("Export Template (.yaml)..."), this, &ProjectHomeView::onExportTemplate);
    menu->addAction(IconProvider::project(), tr("Import Template (.yaml)..."), this, &ProjectHomeView::onImportTemplate);
    if (QMenu* old = m_btnTemplates->menu()) old->deleteLater();
    m_btnTemplates->setMenu(menu);
}

void ProjectHomeView::setDirty(bool dirty) {
    if (m_dirty == dirty) return;
    m_dirty = dirty;
    m_btnSave->setEnabled(m_editMode && !m_isInherited && m_dirty);
    m_btnSave->setText(m_dirty ? tr("Save*") : tr("Save"));
    emit dirtyChanged(m_dirty);
}

bool ProjectHomeView::confirmDiscardChanges() {
    if (!m_dirty) return true;
    const auto res = QMessageBox::question(
        this,
        tr("Unsaved Project Home Changes"),
        tr("Project Home has unsaved layout/widget changes. Save before continuing?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (res == QMessageBox::Save) return saveDashboard();
    if (res == QMessageBox::Discard) {
        setDirty(false);
        return true;
    }
    return false;
}

bool ProjectHomeView::saveDashboard() {
    if (!m_ws || !m_ws->isOpen() || m_isInherited) return false;
    m_config.inheritFromParent = false;
    if (!m_ws->saveDashboardConfig(m_projectPath, m_config)) {
        return false;
    }
    setDirty(false);
    return true;
}

bool ProjectHomeView::customizeLocally() {
    if (!m_ws || !m_ws->isOpen() || m_projectPath.trimmed().isEmpty()) return false;
    if (!m_ws->setDashboardInheritFromParent(m_projectPath, false)) {
        return false;
    }
    loadDashboardFromWorkspace();
    refreshActiveCanvasData();
    return true;
}

bool ProjectHomeView::resetToInheritFromParent() {
    if (!m_ws || !m_ws->isOpen() || m_projectPath.trimmed().isEmpty()) return false;
    if (!m_ws->setDashboardInheritFromParent(m_projectPath, true)) {
        return false;
    }
    m_editMode = false;
    loadDashboardFromWorkspace();
    refreshActiveCanvasData();
    return true;
}

int ProjectHomeView::activeTabIndex() const {
    return m_tabBar ? m_tabBar->currentIndex() : 0;
}

QString ProjectHomeView::activeTabId() const {
    if (const auto* tab = activeTab()) {
        return tab->tabId;
    }
    return {};
}

void ProjectHomeView::selectTab(int index) {
    if (index >= 0 && index < m_config.tabs.size()) {
        m_tabBar->setCurrentIndex(index);
    }
}

void ProjectHomeView::addNewTab(const QString& title) {
    if (m_isInherited) return;
    DashboardTab tab = DashboardTemplates::makeBlankTab(title);
    m_config.tabs.append(tab);
    m_config.activeTabId = tab.tabId;
    setDirty(true);
    rebuildTabBar();
    syncLayoutCombo();
    rebuildActiveCanvas();
    refreshActiveCanvasData();
    emit dashboardStructureChanged();
    emit activeTabChanged(activeTabIndex());
}

void ProjectHomeView::setActiveTabLayout(TabColumnLayout layout) {
    if (m_isInherited) return;
    auto* tab = activeTab();
    if (!tab || tab->columnLayout == layout) return;
    DashboardLayoutTree::setTabColumnLayout(*tab, layout);
    setDirty(true);
    syncLayoutCombo();
    rebuildActiveCanvas();
    refreshActiveCanvasData();
    emit dashboardStructureChanged();
}

QString ProjectHomeView::addWidget(const QString& typeId, int targetColumn, int insertIndex) {
    if (m_isInherited) return {};
    auto* tab = activeTab();
    if (!tab) return {};

    const auto* desc = DashboardWidgetRegistry::find(typeId);
    DashboardWidgetInstance inst;
    inst.instanceId = DashboardLayoutTree::generateId(QStringLiteral("w"));
    inst.typeId = typeId;
    if (desc) {
        inst.heightPx = 0; // Use widget default height
        inst.accentTone = desc->defaultAccent;
        inst.config = desc->defaultConfig;
    }
    const QString createdId = inst.instanceId;
    DashboardLayoutTree::insertWidget(*tab, std::move(inst), targetColumn, insertIndex);
    setDirty(true);
    rebuildActiveCanvas();
    refreshActiveCanvasData();
    emit dashboardStructureChanged();
    return createdId;
}

void ProjectHomeView::applyTemplate(const QString& templateId) {
    if (m_isInherited) return;
    const ProjectNode* node = m_ws ? m_ws->findProjectNode(m_projectPath) : nullptr;
    m_config = DashboardTemplates::createFromTemplate(
        templateId, node ? &node->effectiveConfig : nullptr);
    m_config.inheritFromParent = false;
    setDirty(true);
    rebuildTabBar();
    syncLayoutCombo();
    updateToolbarState();
    rebuildActiveCanvas();
    refreshActiveCanvasData();
    emit dashboardStructureChanged();
    emit activeTabChanged(activeTabIndex());
}

DashboardTab* ProjectHomeView::activeTab() {
    if (m_config.tabs.isEmpty()) return nullptr;
    if (auto* t = m_config.findTab(m_config.activeTabId)) return t;
    return &m_config.tabs.first();
}

const DashboardTab* ProjectHomeView::activeTab() const {
    if (m_config.tabs.isEmpty()) return nullptr;
    if (const auto* t = m_config.findTab(m_config.activeTabId)) return t;
    return &m_config.tabs.first();
}

QList<QPair<QString, QString>> ProjectHomeView::tabTargetList() const {
    QList<QPair<QString, QString>> out;
    for (const auto& t : m_config.tabs) {
        out.append({t.tabId, t.title});
    }
    return out;
}

void ProjectHomeView::onTabContextMenu(const QPoint& pos) {
    if (!m_editMode || m_isInherited) return;
    const int idx = m_tabBar->tabAt(pos);
    if (idx < 0 || idx >= m_config.tabs.size()) return;
    QMenu menu(this);
    menu.addAction(IconProvider::rename(), tr("Rename Tab..."), this, [this, idx]() { onRenameTab(idx); });
    menu.addAction(IconProvider::clone(), tr("Duplicate Tab"), this, [this, idx]() { onDuplicateTab(idx); });
    if (m_config.tabs.size() > 1) {
        menu.addSeparator();
        menu.addAction(IconProvider::del(), tr("Delete Tab"), this, [this, idx]() { onDeleteTab(idx); });
    }
    menu.exec(m_tabBar->mapToGlobal(pos));
}

void ProjectHomeView::onRenameTab(int index) {
    if (index < 0 || index >= m_config.tabs.size()) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename Tab"), tr("Tab name:"),
                                               QLineEdit::Normal, m_config.tabs[index].title, &ok);
    if (ok && !name.trimmed().isEmpty()) {
        m_config.tabs[index].title = name.trimmed();
        setDirty(true);
        rebuildTabBar();
        emit dashboardStructureChanged();
    }
}

void ProjectHomeView::onDuplicateTab(int index) {
    if (index < 0 || index >= m_config.tabs.size()) return;
    DashboardTab copy = m_config.tabs[index];
    copy.tabId = DashboardLayoutTree::generateId(QStringLiteral("tab"));
    copy.title = tr("%1 (Copy)").arg(copy.title);
    for (auto& w : copy.widgets) {
        w.instanceId = DashboardLayoutTree::generateId(QStringLiteral("w"));
    }
    m_config.tabs.insert(index + 1, copy);
    m_config.activeTabId = copy.tabId;
    setDirty(true);
    rebuildTabBar();
    syncLayoutCombo();
    rebuildActiveCanvas();
    refreshActiveCanvasData();
    emit dashboardStructureChanged();
    emit activeTabChanged(activeTabIndex());
}

void ProjectHomeView::onDeleteTab(int index) {
    if (m_config.tabs.size() <= 1 || index < 0 || index >= m_config.tabs.size()) return;
    m_config.tabs.removeAt(index);
    const int nextIdx = std::clamp(index, 0, static_cast<int>(m_config.tabs.size()) - 1);
    m_config.activeTabId = m_config.tabs[nextIdx].tabId;
    setDirty(true);
    rebuildTabBar();
    syncLayoutCombo();
    rebuildActiveCanvas();
    refreshActiveCanvasData();
    emit dashboardStructureChanged();
    emit activeTabChanged(activeTabIndex());
}

void ProjectHomeView::onExportTemplate() {
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Project Home Template"), QStringLiteral("dashboard_template.yaml"),
        tr("YAML Files (*.yaml *.yml)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        f.write(YamlSerializer::toYaml(m_config).toUtf8());
    }
}

void ProjectHomeView::onImportTemplate() {
    if (m_isInherited && !customizeLocally()) return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import Project Home Template"), QString(),
        tr("YAML Files (*.yaml *.yml)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QString err;
    auto parsed = YamlSerializer::dashboardConfigFromYaml(QString::fromUtf8(f.readAll()), &err);
    if (!parsed || parsed->tabs.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid Template"),
                             tr("Could not parse dashboard template:\n%1").arg(err));
        return;
    }
    m_config = *parsed;
    m_config.inheritFromParent = false;
    setDirty(true);
    rebuildTabBar();
    syncLayoutCombo();
    updateToolbarState();
    rebuildActiveCanvas();
    refreshActiveCanvasData();
    emit dashboardStructureChanged();
    emit activeTabChanged(activeTabIndex());
}

void ProjectHomeView::onMaximizeWidget(const QString& instanceId) {
    const auto* tab = activeTab();
    if (!tab) return;
    const auto* inst = tab->findWidget(instanceId);
    if (!inst) return;
    const auto* desc = DashboardWidgetRegistry::find(inst->typeId);

    QDialog dlg(this);
    dlg.setWindowTitle(inst->title.isEmpty() ? (desc ? desc->displayName : inst->typeId) : inst->title);
    dlg.resize(980, 680);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(10, 10, 10, 10);

    DashboardWidgetBase* clone = DashboardWidgetRegistry::createWidget(
        inst->typeId, inst->instanceId, inst->config, &dlg);
    clone->setEditMode(m_editMode && !m_isInherited);
    connect(clone, &DashboardWidgetBase::requestOpenArtifactEditor, this, &ProjectHomeView::requestOpenArtifactEditor);
    connect(clone, &DashboardWidgetBase::artifactSelected, this, &ProjectHomeView::artifactSelected);
    connect(clone, &DashboardWidgetBase::requestSwitchModule, this, &ProjectHomeView::requestSwitchModule);
    connect(clone, &DashboardWidgetBase::requestSelectProject, this, &ProjectHomeView::requestSelectProject);
    connect(clone, &DashboardWidgetBase::requestOpenSuspectLinks, this, &ProjectHomeView::requestOpenSuspectLinks);
    connect(clone, &DashboardWidgetBase::configModified, this, [this, instanceId](const QVariantMap& cfg) {
        const bool wasInherited = m_isInherited;
        if (m_isInherited) {
            m_isInherited = false;
            m_inheritedFromPath = m_projectPath;
            m_config.inheritFromParent = false;
        }
        if (auto* t = activeTab()) {
            if (auto* w = t->findWidget(instanceId)) {
                w->config = cfg;
                if (m_editMode) {
                    setDirty(true);
                } else {
                    saveDashboard();
                }
                if (wasInherited) {
                    updateToolbarState();
                    m_lastSnapshot = DashboardDataSnapshot::build(
                        m_ws, m_projectPath, m_includeSubprojects,
                        m_projectPath, m_gitStatus);
                }
                if (auto* frame = m_canvas->findFrame(instanceId)) {
                    if (auto* body = frame->bodyWidget()) body->applyConfig(cfg);
                }
                m_canvas->refreshSingleWidget(instanceId, m_lastSnapshot);
            }
        }
    });
    clone->refreshData(m_lastSnapshot);
    lay->addWidget(clone, 1);

    auto* btnClose = new QPushButton(tr("Close"), &dlg);
    connect(btnClose, &QPushButton::clicked, &dlg, &QDialog::accept);
    auto* bot = new QHBoxLayout();
    bot->addStretch(1);
    bot->addWidget(btnClose);
    lay->addLayout(bot);
    dlg.exec();
}

} // namespace plm
