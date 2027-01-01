#pragma once

#include "core/model/CommonTypes.h"

#include <QIcon>
#include <QList>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <functional>

class QAction;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QObject;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;

namespace plm {

class WorkspaceService;

enum class ArtifactMenuSource {
    Generic,
    TasksModule,
    RequirementsModule,
    TestsModule,
    FmeaModule,
    ScheduleModule,
    LifecycleModule,
    TraceabilityGraph,
    WikiModule,
    DashboardWidget,
    OutlineDock,
    InspectorDock,
    BottomDock,
    ArtifactEditor
};

struct WorkbenchActions {
    QPointer<QObject> owner;
    std::function<void(const QString& artifactId, bool startInEditMode)> openEditor;
    std::function<void(const QString& artifactId)> navigateToArtifact;
    std::function<void(const QString& artifactId)> locateInModule;
    std::function<void(const QString& artifactId)> openInTraceability;
    std::function<void(const QString& artifactId)> selectArtifact;
    std::function<void()> openSuspectLinksDialog;
    std::function<void(const QString& testCaseId,
                       const QString& planId,
                       const QString& buildId,
                       const QStringList& queueCaseIds)> openTestRunner;
    std::function<void(const QString& message, int timeoutMs)> showStatusMessage;
};

struct ExtraMenuAction {
    QString objectName;
    QString text;
    QIcon icon;
    std::function<void()> triggered;
    bool enabled = true;
    bool checkable = false;
    bool checked = false;
    bool separatorBefore = false;
    bool separatorAfter = false;
};

struct ArtifactMenuRequest {
    WorkspaceService* ws = nullptr;
    QWidget* parent = nullptr;
    QString artifactId;
    QPoint globalPos;
    ArtifactMenuSource source = ArtifactMenuSource::Generic;

    // Optional fallback display metadata if artifact is historical/missing from live index
    QString fallbackTitle;

    // Behavior flags
    bool readOnly = false;
    bool showOpen = true;
    bool showLocateInModule = true;
    bool showTraceability = true;
    bool showQuickEdits = true;
    bool showClone = true;
    bool showCopy = true;
    bool showDelete = true;
    bool forceSuspectAction = false;

    // Optional per-call overrides (fall back to global WorkbenchActions if empty)
    std::function<void(const QString&)> onOpen;
    std::function<void(const QString&)> onLocate;
    std::function<void(const QString&)> onOpenTraceability;
    std::function<void(const QString&)> onDelete;
    std::function<void(const QString&)> onMutated;
    std::function<void()> onReviewSuspectLinks;
    std::function<void(const QString&)> onRunTestCase;
    std::function<void(const QPoint&)> onConfigureColumns;

    // Standardized extension slots for domain/view-specific actions:
    // - primaryActions: placed immediately after Open / Run / Locate / Traceability
    // - secondaryActions: placed right before Configure Columns / Delete
    QList<ExtraMenuAction> primaryActions;
    QList<ExtraMenuAction> secondaryActions;
    std::function<void(QMenu&)> populateCustomPrimary;
    std::function<void(QMenu&)> populateCustomSecondary;
};

class ArtifactContextMenuEngine {
public:
    static void registerWorkbenchActions(const WorkbenchActions& actions);
    static void clearWorkbenchActions(QObject* owner = nullptr);
    static const WorkbenchActions& workbenchActions();

    // Build a fully populated native QMenu (owned by req.parent).
    // Separation of buildMenu() and execMenu() enables deterministic headless testing.
    static QMenu* buildMenu(const ArtifactMenuRequest& req);

    // Build, display at req.globalPos, and cleanly destroy the menu.
    static QAction* execMenu(const ArtifactMenuRequest& req);

    // Convenience one-line binders for QTableWidget / QTreeWidget / QListWidget.
    // Sets Qt::CustomContextMenu and connects customContextMenuRequested.
    static void attachToTable(
        QTableWidget* table,
        QObject* owner,
        WorkspaceService* ws,
        std::function<QString(int row)> artifactIdForRow,
        ArtifactMenuSource source = ArtifactMenuSource::Generic,
        std::function<void(ArtifactMenuRequest&, int row)> customize = nullptr);

    static void attachToTree(
        QTreeWidget* tree,
        QObject* owner,
        WorkspaceService* ws,
        std::function<QString(QTreeWidgetItem*)> artifactIdForItem,
        ArtifactMenuSource source = ArtifactMenuSource::Generic,
        std::function<void(ArtifactMenuRequest&, QTreeWidgetItem*)> customize = nullptr);

    static void attachToList(
        QListWidget* list,
        QObject* owner,
        WorkspaceService* ws,
        std::function<QString(QListWidgetItem*)> artifactIdForItem,
        ArtifactMenuSource source = ArtifactMenuSource::Generic,
        std::function<void(ArtifactMenuRequest&, QListWidgetItem*)> customize = nullptr);

    // Helper exposed for callers that want to reuse consistent delete/clone/attach/copy behavior
    static bool supportsEditor(ArtifactType type);
    static bool supportsClone(ArtifactType type);
    static bool supportsAttachments(ArtifactType type);
    static bool isInHomeModule(ArtifactMenuSource source, ArtifactType type);
};

} // namespace plm
