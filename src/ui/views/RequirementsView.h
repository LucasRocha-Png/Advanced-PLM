#pragma once

#include "core/model/Requirement.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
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
    void selectArtifact(const QString& id);
    void refresh();

signals:
    void artifactSelected(const QString& artifactId);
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

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QList<RequirementSpec> m_specs;
    QList<Requirement> m_reqs;
    QString m_selectedSpecId;
    QString m_currentReqId;

    // Calm top bar
    CustomFilterBar* m_filterBar = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    ConfigurableColumnsHelper* m_colHelper = nullptr;

    // Single unified left tree (Modules + Section Headings)
    QTreeWidget* m_navTree = nullptr;

    // Requirements Document-Table Grid (native table + inline attached image preview)
    QTreeWidget* m_doorsGrid = nullptr;
};

} // namespace plm
