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
    void selectArtifact(const QString& id);
    void refresh();

signals:
    void artifactSelected(const QString& artifactId);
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
    void createMitigationTaskForFailure(const QString& fmeaId);
    void deleteSelectedFailureMode();
    void deleteWorksheet(const QString& analysisId, const QString& projectPath);
    void showContextMenu(const QPoint& pos);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QList<FmeaAnalysis> m_analyses;
    QList<FmeaItem> m_items;
    QList<FmeaItem> m_filteredItems;
    QString m_currentItemId;

    CustomFilterBar* m_filterBar = nullptr;
    QCheckBox* m_includeSubsCheck = nullptr;
    QCheckBox* m_flatListCheck = nullptr;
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
