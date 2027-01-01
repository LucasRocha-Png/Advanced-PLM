#pragma once

#include "core/model/ProjectConfig.h"

#include <QDialog>
#include <QMap>
#include <QString>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
class QTextEdit;

namespace plm {

class WorkspaceService;

class ProjectPropertiesDialog : public QDialog {
    Q_OBJECT

public:
    explicit ProjectPropertiesDialog(WorkspaceService* ws,
                                     const QString& projectRelPath,
                                     QWidget* parent = nullptr);

    bool configChanged() const { return m_changed; }

private:
    struct ListEditorPanel {
        QLabel* statusLabel = nullptr;
        QListWidget* list = nullptr;
        QPushButton* addBtn = nullptr;
        QPushButton* removeBtn = nullptr;
        QPushButton* upBtn = nullptr;
        QPushButton* downBtn = nullptr;
        QPushButton* resetBtn = nullptr;
    };

    void buildUi();
    QWidget* buildHeader();
    QWidget* buildGeneralPage();
    QWidget* buildInheritancePage();
    QWidget* buildDisciplinesSubsystemsPage();
    QWidget* buildWorkflowIterationsPage();
    QWidget* buildFmeaScalesPage();
    QWidget* wrapScrollPage(QWidget* content);

    ListEditorPanel createListEditorGroup(const QString& title,
                                          bool withReorderButtons,
                                          const QString& itemPromptLabel,
                                          bool* overrideFlag,
                                          QStringList ProjectConfig::*fieldMember,
                                          QWidget* parent,
                                          QWidget** groupOut);
    QTableWidget* createFmeaScaleTable(QWidget* parent);

    void loadFromWorkspace();
    void populateListWidget(QListWidget* list, const QStringList& values);
    QStringList readListWidget(const QListWidget* list) const;
    void populateFmeaTable(QTableWidget* table, const QMap<int, QString>& scale);
    QMap<int, QString> readFmeaTable(const QTableWidget* table) const;

    ProjectConfig buildCurrentRawConfig() const;
    ProjectConfig computeEffectiveConfig(const ProjectConfig& raw) const;

    void resetFieldToParent(const QString& fieldKey);
    void resetFmeaScales();
    void refreshInheritanceUi();
    void refreshHeaderBadge(const ProjectConfig& raw);
    void refreshTemplateExplanation();
    void refreshValidation();
    bool applyChanges();

    static QString parentRelPathOf(const QString& relPath);
    static int countSubprojectsRecursive(const ProjectNode& node);

    WorkspaceService* m_ws = nullptr;
    QString m_projectRelPath;
    bool m_isRoot = true;
    bool m_changed = false;
    bool m_loadingUi = false;

    ProjectConfig m_rawConfig;
    ProjectConfig m_effectiveConfig;
    ProjectConfig m_parentEffectiveConfig;

    // Track whether each inheritable field has a local override (for subprojects)
    bool m_disciplinesOverridden = false;
    bool m_subsystemsOverridden = false;
    bool m_sprintsOverridden = false;
    bool m_pisOverridden = false;
    bool m_statusesOverridden = false;
    bool m_fmeaOverridden = false;

    // Header
    QLabel* m_headerIconLabel = nullptr;
    QLabel* m_headerTitleLabel = nullptr;
    QLabel* m_headerPathLabel = nullptr;
    QLabel* m_headerBadgeLabel = nullptr;

    // Navigation & Stack
    QSplitter* m_splitter = nullptr;
    QListWidget* m_navList = nullptr;
    QStackedWidget* m_stack = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;

    // Page 0: General & Identity
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_prefixEdit = nullptr;
    QLabel* m_prefixValidationLabel = nullptr;
    QComboBox* m_templateCombo = nullptr;
    QLabel* m_templateExplainLabel = nullptr;
    QTextEdit* m_descEdit = nullptr;
    QLabel* m_metaIdLabel = nullptr;
    QLabel* m_metaRelPathLabel = nullptr;
    QLabel* m_metaDiskDirLabel = nullptr;
    QLabel* m_metaSubCountLabel = nullptr;

    // Page 1: Inheritance & Scope
    QCheckBox* m_inheritsCheck = nullptr;
    QTableWidget* m_inheritanceTable = nullptr;
    QTableWidget* m_subprojectsTable = nullptr;

    // Page 2: Disciplines & Subsystems
    ListEditorPanel m_disciplinesPanel;
    ListEditorPanel m_subsystemsPanel;

    // Page 3: Workflow & Iterations
    ListEditorPanel m_statusesPanel;
    ListEditorPanel m_sprintsPanel;
    ListEditorPanel m_pisPanel;

    // Page 4: FMEA Scales
    QLabel* m_fmeaStatusLabel = nullptr;
    QPushButton* m_fmeaResetBtn = nullptr;
    QTabWidget* m_fmeaTabs = nullptr;
    QTableWidget* m_fmeaSevTable = nullptr;
    QTableWidget* m_fmeaOccTable = nullptr;
    QTableWidget* m_fmeaDetTable = nullptr;
};

} // namespace plm
