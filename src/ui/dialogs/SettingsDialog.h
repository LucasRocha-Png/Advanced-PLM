#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QListWidget;
class QSpinBox;
class QStackedWidget;

namespace plm {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

signals:
    void settingsApplied();

private:
    void buildPages();
    QWidget* wrapScrollPage(QWidget* content);
    QComboBox* createHierarchyColumnCombo(QWidget* parent);

    QWidget* buildGeneralPage();
    QWidget* buildRequirementsPage();
    QWidget* buildTasksPage();
    QWidget* buildSchedulePage();
    QWidget* buildTestsPage();
    QWidget* buildFmeaPage();
    QWidget* buildTraceabilityPage();

    void loadFromSettings();
    void applyDefaultsToUi();
    void saveAndApply(bool closeOnDone);

    QListWidget* m_categoryList = nullptr;
    QLabel* m_pageHeader = nullptr;
    QStackedWidget* m_pageStack = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;
    QString m_appliedLanguage;

    // General
    QComboBox* m_langCombo = nullptr;
    QComboBox* m_iconThemeCombo = nullptr;
    QCheckBox* m_hideWelcomePanelsCheck = nullptr;
    QCheckBox* m_rememberPanelsCheck = nullptr;
    QCheckBox* m_editorReadOnlyCheck = nullptr;
    QCheckBox* m_floatingFiltersCheck = nullptr;
    QComboBox* m_branchStyleCombo = nullptr;
    QComboBox* m_rowHeightCombo = nullptr;
    QCheckBox* m_altRowsCheck = nullptr;

    // Requirements
    QComboBox* m_reqHierColCombo = nullptr;
    QComboBox* m_reqDisplayCombo = nullptr;
    QComboBox* m_reqNumberingCombo = nullptr;
    QCheckBox* m_reqBoldHeadingsCheck = nullptr;
    QCheckBox* m_reqMarkdownHeadingsCheck = nullptr;
    QCheckBox* m_reqShowThumbsCheck = nullptr;
    QSpinBox* m_reqThumbHeightSpin = nullptr;
    QCheckBox* m_reqShowAttLineCheck = nullptr;
    QCheckBox* m_reqColorStatusCheck = nullptr;
    QCheckBox* m_reqOutlineCountsCheck = nullptr;
    QCheckBox* m_reqFlatListCheck = nullptr;

    // Plans & Tasks
    QComboBox* m_tasksHierColCombo = nullptr;
    QCheckBox* m_tasksBoldParentsCheck = nullptr;
    QCheckBox* m_tasksColorPrioCheck = nullptr;
    QCheckBox* m_tasksShowDepsCheck = nullptr;
    QCheckBox* m_tasksFlatListCheck = nullptr;
    QCheckBox* m_kanbanShowFooterCheck = nullptr;
    QSpinBox* m_kanbanColWidthSpin = nullptr;

    // Schedule (Gantt)
    QSpinBox* m_ganttDayWidthSpin = nullptr;
    QCheckBox* m_ganttShowSprintsCheck = nullptr;
    QCheckBox* m_ganttShowTodayCheck = nullptr;
    QCheckBox* m_ganttShowDepsCheck = nullptr;
    QCheckBox* m_ganttShowLabelsCheck = nullptr;

    // Tests
    QComboBox* m_testsHierColCombo = nullptr;
    QCheckBox* m_testsBoldSuitesCheck = nullptr;
    QCheckBox* m_testsColorResultsCheck = nullptr;
    QCheckBox* m_testsShowStepCountCheck = nullptr;
    QCheckBox* m_testsFlatListCheck = nullptr;

    // FMEA
    QComboBox* m_fmeaHierColCombo = nullptr;
    QCheckBox* m_fmeaBoldHeadersCheck = nullptr;
    QCheckBox* m_fmeaColorPrioCheck = nullptr;
    QCheckBox* m_fmeaWarnHighApCheck = nullptr;
    QCheckBox* m_fmeaFlatListCheck = nullptr;

    // Traceability
    QCheckBox* m_traceShowBannerCheck = nullptr;
    QCheckBox* m_traceColorHealthCheck = nullptr;
    QCheckBox* m_traceWarnJumpTabCheck = nullptr;
};

} // namespace plm
