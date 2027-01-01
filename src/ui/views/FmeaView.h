#pragma once

#include "core/model/FmeaArtifacts.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QRadioButton;
class QTabWidget;
class QTableWidget;
class QTreeWidget;

namespace plm {

class WorkspaceService;
class ConfigurableColumnsHelper;
class CustomFilterBar;

class FmeaView : public QWidget {
    Q_OBJECT

public:
    explicit FmeaView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void setIncludeSubprojects(bool include);
    void setGlobalScopeManaged(bool managed);
    void selectArtifact(const QString& id);
    void refresh();
    void scheduleRefresh();

    // OutlineDock bridge APIs
    void selectAllFromOutline();
    void selectAnalysisFromOutline(const QString& analysisId);
    void selectComponentFromOutline(const QString& analysisId, const QString& componentName);
    void showMitigationsTab();
    void promptNewWorksheetFromOutline();
    void promptRenameAnalysisFromOutline(const QString& analysisId);
    void deleteAnalysisFromOutline(const QString& analysisId);
    void promptNewFailureModeFromOutline(const QString& analysisId = {});
    void promptNewMitigationFromOutline();

signals:
    void artifactSelected(const QString& artifactId);
    void analysisSelectionChanged(const QString& analysisId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenNewArtifactEditor(const QString& artifactId);
    void navigateToArtifact(const QString& artifactId);

private:
    void setupMatrixTab(QWidget* tab);
    void syncFilterFieldCombo();
    void rebuildTree();
    void rebuildMatrix();
    void populateMatrixCellList(int row, int col);
    void promptNewWorksheet();
    void promptNewFailureMode(const QString& defaultComponent = {}, const QString& defaultAnalysisId = {});
    void promptNewMitigation(const QString& defaultFmeaId = {});
    void createMitigationForFailure(const QString& fmeaId);
    void createTaskForMitigation(const QString& mitigationId);
    void createTestCaseForMitigation(const QString& mitigationId);
    void deleteSelectedFailureMode();
    void deleteMitigation(const QString& mitigationId);
    void deleteWorksheet(const QString& analysisId, const QString& projectPath);
    void showContextMenu(const QPoint& pos);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    bool m_refreshPending = false;
    bool m_lastGroupByComponent = true;
    bool m_userToggledComponentCol = false;
    bool m_lastComponentColHidden = true;
    QList<FmeaAnalysis> m_analyses;
    QList<FmeaItem> m_items;
    QList<FmeaItem> m_filteredItems;
    QList<FmeaMitigation> m_mitigations;
    QString m_currentItemId;
    QString m_outlineComponentFilter;

    CustomFilterBar* m_filterBar = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
    QWidget* m_expandBar = nullptr;
    QComboBox* m_analysisFilter = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_filterFieldCombo = nullptr;
    QTabWidget* m_tabs = nullptr;
    QTreeWidget* m_tree = nullptr;
    ConfigurableColumnsHelper* m_colHelper = nullptr;

    QRadioButton* m_matrixInitialRadio = nullptr;
    QRadioButton* m_matrixResidualRadio = nullptr;
    QTableWidget* m_matrixTable = nullptr;
    QLabel* m_matrixCellLabel = nullptr;
    QListWidget* m_matrixList = nullptr;
};

} // namespace plm
