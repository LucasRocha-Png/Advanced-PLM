#pragma once

#include <QDockWidget>
#include <QString>

class QFormLayout;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTableWidget;

namespace plm {

class WorkspaceService;

class ArtifactInspectorDock : public QDockWidget {
    Q_OBJECT

public:
    explicit ArtifactInspectorDock(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setCurrentArtifact(const QString& artifactId);
    void refresh();
    QString currentArtifactId() const { return m_artifactId; }

signals:
    void navigateToArtifact(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);

private:
    void populateStructuredSummary();
    void clearDynamicDetailRows();
    void addDetailRow(const QString& label, const QString& value);

    void onAddLink();
    void onRemoveSelectedLink();
    void onClearSelectedSuspect();
    void onAttachFile(bool managedCopy);
    void onOpenSelectedAttachment();
    void onRemoveSelectedAttachment();

    WorkspaceService* m_ws = nullptr;
    QString m_artifactId;
    QString m_projectRelPath;

    QLabel* m_headerIcon = nullptr;
    QLabel* m_headerLabel = nullptr;
    QTabWidget* m_tabs = nullptr;

    // Structured Summary Tab widgets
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
    QLabel* m_quickMetricsLabel = nullptr;
    QLabel* m_thumbPreview = nullptr;

    // Traceability & Attachments Tabs
    QLabel* m_traceAlertBanner = nullptr;
    QTableWidget* m_outgoingTable = nullptr;
    QTableWidget* m_incomingTable = nullptr;
    QTableWidget* m_attachmentsTable = nullptr;
};

} // namespace plm
