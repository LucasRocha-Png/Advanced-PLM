#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QStackedWidget;

namespace plm {

class MultiColumnSelectorButton;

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
    QWidget* buildTagsPage();

    void loadFromSettings();
    void applyDefaultsToUi();
    void saveAndApply(bool closeOnDone);

    QListWidget* m_categoryList = nullptr;
    QLabel* m_pageHeader = nullptr;
    QStackedWidget* m_pageStack = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;
    QString m_appliedLanguage;

    // General
    QLineEdit* m_userNameEdit = nullptr;
    QLineEdit* m_userEmailEdit = nullptr;
    QComboBox* m_langCombo = nullptr;
    QComboBox* m_iconThemeCombo = nullptr;
    QCheckBox* m_hideWelcomePanelsCheck = nullptr;
    QCheckBox* m_rememberPanelsCheck = nullptr;
    QCheckBox* m_showViewsInExplorerCheck = nullptr;
    QCheckBox* m_viewsGroupByCategoryCheck = nullptr;
    QCheckBox* m_explorerShowPrefixCheck = nullptr;
    QCheckBox* m_explorerShowInheritanceCheck = nullptr;
    QCheckBox* m_editorReadOnlyCheck = nullptr;
    QCheckBox* m_editorTabHideIdCheck = nullptr;
    QCheckBox* m_editorTabShowIconCheck = nullptr;
    QCheckBox* m_editorTabShowTypeCheck = nullptr;
    QCheckBox* m_floatingFiltersCheck = nullptr;
    QComboBox* m_branchStyleCombo = nullptr;
    QComboBox* m_hierarchyBandStyleCombo = nullptr;
    QComboBox* m_rowHeightCombo = nullptr;
    QCheckBox* m_hierarchyBandShadingCheck = nullptr;
    QCheckBox* m_hierarchyBeveledHeadersCheck = nullptr;
    QCheckBox* m_hierarchySteppedHeightCheck = nullptr;
    QCheckBox* m_hierarchyUnbrokenGroupsCheck = nullptr;
    QCheckBox* m_hierarchyShowRollupsCheck = nullptr;
    QCheckBox* m_altRowsCheck = nullptr;
    QCheckBox* m_tableRowGridCheck = nullptr;
    QCheckBox* m_tableColGridCheck = nullptr;
    QCheckBox* m_tableExtendGridCheck = nullptr;
    QCheckBox* m_tableExtendAltRowsCheck = nullptr;
    QCheckBox* m_highlightOverdueCheck = nullptr;
    QCheckBox* m_showTitleIconsCheck = nullptr;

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
    MultiColumnSelectorButton* m_reqWrapSelector = nullptr;

    // Plans & Tasks
    QComboBox* m_tasksHierColCombo = nullptr;
    QCheckBox* m_tasksBoldParentsCheck = nullptr;
    QCheckBox* m_tasksColorPrioCheck = nullptr;
    QCheckBox* m_tasksShowDepsCheck = nullptr;
    QCheckBox* m_tasksFlatListCheck = nullptr;
    QCheckBox* m_kanbanShowFooterCheck = nullptr;
    QSpinBox* m_kanbanColWidthSpin = nullptr;
    MultiColumnSelectorButton* m_tasksWrapSelector = nullptr;

    // Schedule (Gantt & Milestones)
    QComboBox* m_scheduleHierColCombo = nullptr;
    QCheckBox* m_scheduleFlatListCheck = nullptr;
    QComboBox* m_milestonesHierColCombo = nullptr;
    QCheckBox* m_milestonesFlatListCheck = nullptr;
    QSpinBox* m_ganttDayWidthSpin = nullptr;
    QCheckBox* m_ganttShowSprintsCheck = nullptr;
    QCheckBox* m_ganttShowTodayCheck = nullptr;
    QCheckBox* m_ganttShowDepsCheck = nullptr;
    QCheckBox* m_ganttShowLabelsCheck = nullptr;
    MultiColumnSelectorButton* m_scheduleCalWrapSelector = nullptr;

    // Tests
    QComboBox* m_testsHierColCombo = nullptr;
    QCheckBox* m_testsColorResultsCheck = nullptr;
    QCheckBox* m_testsShowStepCountCheck = nullptr;
    MultiColumnSelectorButton* m_testsWrapSelector = nullptr;

    // FMEA
    QComboBox* m_fmeaHierColCombo = nullptr;
    QCheckBox* m_fmeaBoldHeadersCheck = nullptr;
    QCheckBox* m_fmeaColorPrioCheck = nullptr;
    QCheckBox* m_fmeaWarnHighApCheck = nullptr;
    QCheckBox* m_fmeaFlatListCheck = nullptr;
    QCheckBox* m_fmeaGroupByComponentCheck = nullptr;
    MultiColumnSelectorButton* m_fmeaWrapSelector = nullptr;

    // Traceability
    QCheckBox* m_traceShowBannerCheck = nullptr;
    QCheckBox* m_traceColorHealthCheck = nullptr;
    QCheckBox* m_traceWarnJumpTabCheck = nullptr;

    // Tags & Auto-Tags
    QCheckBox* m_tagsAutoEnabledCheck = nullptr;
    QGroupBox* m_tagsRulesGroup = nullptr;
    QCheckBox* m_tagsOverdueCheck = nullptr;
    QCheckBox* m_tagsDueSoonCheck = nullptr;
    QSpinBox* m_tagsDueSoonDaysSpin = nullptr;
    QCheckBox* m_tagsBlockedCheck = nullptr;
    QCheckBox* m_tagsHighRiskCheck = nullptr;
    QCheckBox* m_tagsSuspectLinkCheck = nullptr;
    QCheckBox* m_tagsUntracedCheck = nullptr;
    QCheckBox* m_tagsUnassignedCheck = nullptr;
    QCheckBox* m_tagsStaleCheck = nullptr;
    QSpinBox* m_tagsStaleDaysSpin = nullptr;
};

} // namespace plm
