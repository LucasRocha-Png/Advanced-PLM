#pragma once

#include "core/model/Requirement.h"

#include <QHash>
#include <QImage>
#include <QPixmap>
#include <QSet>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QTabWidget;
class QTableWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

namespace plm {

class WorkspaceService;
class ConfigurableColumnsHelper;
class CustomFilterBar;

class RequirementsView : public QWidget {
    Q_OBJECT

public:
    explicit RequirementsView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void setIncludeSubprojects(bool include);
    void setGlobalScopeManaged(bool managed);
    void setExternalOutlineManaged(bool managed);
    void selectArtifact(const QString& id);
    void refresh();
    void scheduleRefresh();
    QString generateTestCaseForRequirement(const QString& reqId);

public slots:
    void selectSpecFromOutline(const QString& specId);
    void selectHeadingFromOutline(const QString& specId, const QString& reqId);
    void openHeadingEditorFromOutline(const QString& reqId);
    void promptNewSpecFromOutline();
    void promptRenameSpecFromOutline(const QString& specId);
    void deleteSpecFromOutline(const QString& specId);
    void promptNewRequirementFromOutline(const QString& specId, const QString& parentReqId, bool isHeading);
    void exportSpecFromOutline(const QString& specId);

signals:
    void artifactSelected(const QString& artifactId);
    void specSelectionChanged(const QString& specId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenNewArtifactEditor(const QString& artifactId);

private:
    void syncFilterFieldCombo();
    void syncNavTreeSelection(const QString& reqId);
    void rebuildModuleGrid();
    void promptNewSpec();
    void promptRenameSpec(const QString& specId);
    void deleteSpecById(const QString& specId);
    void promptNewRequirement(const QString& parentReqId = {}, const QString& itemKind = QStringLiteral("Requirement"));
    void attachFileToRequirement(const QString& reqId, bool managedCopy);
    void exportSpecification();
    void deleteRequirementById(const QString& reqId);
    void showGridContextMenu(const QPoint& pos);
    void showTreeContextMenu(const QPoint& pos);
    void requestPdfThumbnailAsync(const QString& pdfAbsPath, const QString& outPngPath);
    void onPdfThumbnailReady(const QString& outPngPath, const QImage& image);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QList<RequirementSpec> m_specs;
    QList<Requirement> m_reqs;
    QString m_selectedSpecId;
    QString m_currentReqId;
    bool m_externalOutlineManaged = false;
    bool m_refreshPending = false;
    QHash<QString, QPixmap> m_thumbCache;
    QSet<QString> m_pendingPdfThumbs;

    // Calm top bar
    CustomFilterBar* m_filterBar = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    QWidget* m_expandBar = nullptr;
    QPushButton* m_btnExportSpec = nullptr;
    ConfigurableColumnsHelper* m_colHelper = nullptr;

    // Single unified left tree (hidden when external OutlineDock manages the outline)
    QTreeWidget* m_navTree = nullptr;

    // Requirements Document-Table Grid (native table + inline attached image preview)
    QTreeWidget* m_doorsGrid = nullptr;
};

} // namespace plm
