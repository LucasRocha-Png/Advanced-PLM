#pragma once

#include "core/model/CommonTypes.h"
#include "ui/docks/ProjectExplorerDock.h"

#include <QDockWidget>
#include <QString>

class QFormLayout;
class QGroupBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
class QWidget;

namespace plm {

class HistoryDiffWidget;
class WorkspaceService;

class ArtifactInspectorDock : public QDockWidget {
    Q_OBJECT

public:
    enum InspectorState {
        StatePageContext = 0,
        StateArtifact = 1,
        StateEdge = 2
    };

    explicit ArtifactInspectorDock(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setPageContext(const QString& projectPath, ModuleKind module, bool includeSubprojects);
    void setWikiPageContext(const QString& wikiArtifactId, const QString& pageTitle);
    void setCurrentArtifact(const QString& artifactId);
    void setSelectedEdge(const IndexedLinkRecord& link);
    void clearSelection();
    void refresh();

    QString currentArtifactId() const { return m_artifactId; }
    int currentStateIndex() const;
    QSize sizeHint() const override { return QSize(320, 480); }

signals:
    void navigateToArtifact(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);

private:
    void buildPageContextState(QWidget* parent);
    void buildArtifactState(QWidget* parent);
    void buildEdgeState(QWidget* parent);

    void populatePageContext();
    void clearContextForm();
    void addContextRow(const QString& label, const QString& value, bool bold = false);

    void populateStructuredSummary();
    void populateEdgeState();
    void clearDynamicDetailRows();
    void addDetailRow(const QString& label, const QString& value);
    void fitTestStepsTableHeight();

    // Read-only inspector: mutating artifact actions intentionally commented out
    // void onAddLink();
    // void onRemoveSelectedLink();
    // void onClearSelectedSuspect();
    // void onAttachFile(bool managedCopy);
    void onOpenSelectedAttachment();
    // void onRemoveSelectedAttachment();
    // void onMarkEdgeReviewed();

    WorkspaceService* m_ws = nullptr;
    QString m_artifactId;
    QString m_projectRelPath;

    // Page context state
    QString m_contextProjectPath;
    ModuleKind m_contextModule = ModuleKind::ProjectHome;
    bool m_contextIncludeSubs = true;
    QString m_wikiArtifactId;
    QString m_wikiPageTitle;

    // Selected edge state
    IndexedLinkRecord m_selectedEdge;
    bool m_hasSelectedEdge = false;

    QStackedWidget* m_stateStack = nullptr;

    // State 0: Minimalist Page Summary
    QLabel* m_ctxHeaderIcon = nullptr;
    QLabel* m_ctxHeaderLabel = nullptr;
    QFormLayout* m_ctxForm = nullptr;
    QGroupBox* m_ctxWikiLinksBox = nullptr;
    QListWidget* m_ctxWikiLinksList = nullptr;

    // State 1: Clean Read-Only Artifact Overview
    QLabel* m_headerIcon = nullptr;
    QLabel* m_headerLabel = nullptr;
    QPushButton* m_btnEdit = nullptr;
    QTabWidget* m_tabs = nullptr;

    // Structured Summary Tab widgets (read-only)
    QLabel* m_valId = nullptr;
    QLabel* m_valType = nullptr;
    QLabel* m_valProject = nullptr;
    QLabel* m_valStatus = nullptr;
    QLabel* m_valVersion = nullptr;
    QLabel* m_valPriority = nullptr;
    QLabel* m_valOwner = nullptr;
    QFormLayout* m_detailsForm = nullptr;
    QLabel* m_bodyLabel = nullptr;
    QPlainTextEdit* m_bodyPreview = nullptr;
    QGroupBox* m_testStepsBox = nullptr;
    QTableWidget* m_testStepsTable = nullptr;
    int m_testStepsTabIdx = -1;
    int m_traceTabIdx = -1;
    QLabel* m_quickMetricsLabel = nullptr;
    QLabel* m_thumbPreview = nullptr;

    // Traceability & Attachments Tabs
    QLabel* m_traceAlertBanner = nullptr;
    QTableWidget* m_outgoingTable = nullptr;
    QTableWidget* m_incomingTable = nullptr;
    QTableWidget* m_attachmentsTable = nullptr;

    // State 2: Lightweight Traceability Edge Inspection
    QLabel* m_edgeSourceVal = nullptr;
    QLabel* m_edgeRelationVal = nullptr;
    QLabel* m_edgeTargetVal = nullptr;
    QLabel* m_edgeStatusVal = nullptr;
    HistoryDiffWidget* m_edgeDiffWidget = nullptr;
    QPushButton* m_btnEdgeOpenSource = nullptr;
    QPushButton* m_btnEdgeOpenTarget = nullptr;
    // QPushButton* m_btnEdgeMarkReviewed = nullptr; // Read-only inspector
};

} // namespace plm
