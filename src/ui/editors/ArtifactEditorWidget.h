#pragma once

#include "core/model/ArtifactSchema.h"
#include "core/model/CommonTypes.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"

#include <QMap>
#include <QWidget>
#include <optional>

class QAction;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QEvent;
class QFormLayout;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
class QTextBrowser;
class QTextEdit;
class QToolButton;
class QTreeWidget;

namespace plm {

class WorkspaceService;
class HistoryDiffWidget;
class OptionalDateEdit;
class TagEditorWidget;

class ArtifactEditorWidget : public QWidget {
    Q_OBJECT

public:
    explicit ArtifactEditorWidget(WorkspaceService* workspace,
                                  const QString& artifactId,
                                  bool allowDetachButton = true,
                                  QWidget* parent = nullptr);

    QString artifactId() const { return m_artifactId; }
    QString tabTitle() const;
    QString tabToolTip() const;
    QIcon tabIcon() const;
    void reload();
    void applySettings();
    void showTraceabilityTab();
    void showHistoryTab();
    void setEditMode(bool editing);
    bool isDirty() const { return m_dirty; }
    bool saveChanges();
    bool confirmDiscardChanges();

    QSize minimumSizeHint() const override { return QSize(260, 180); }
    QSize sizeHint() const override { return QSize(820, 560); }

    static ArtifactEditorWidget* openDetachedWindow(WorkspaceService* workspace,
                                                    const QString& artifactId,
                                                    QWidget* parentWindow = nullptr);

signals:
    void dirtyChanged(bool dirty);
    void artifactSaved(const QString& artifactId);
    void artifactDeleted(const QString& artifactId);
    void artifactCloned(const QString& newArtifactId);
    void navigateToArtifact(const QString& artifactId);
    void requestLocateInModule(const QString& artifactId);
    void requestDetachWindow(const QString& artifactId);
    void openInTraceabilityGraph(const QString& artifactId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildWorkItemUi();
    void buildRequirementUi();
    void buildTestCaseUi();
    void buildTestBuildUi();
    void buildFmeaItemUi();
    void buildFmeaMitigationUi();
    void refreshFmeaLinkedMitigations();
    void promptNewLinkedMitigation();
    void refreshCrAffectedArtifacts();
    void refreshDefectCorrectiveActions();
    void promptNewCorrectiveActionTask();
    void appendTraceabilityAndAttachmentsTabs();

    struct DynamicFieldsSection {
        QGroupBox* box = nullptr;
        QLabel* caption = nullptr;
        QFormLayout* form = nullptr;
        QMap<QString, QWidget*> widgets;
        QMap<QString, QString> backingValues;
    };

    void captureDynamicFields(DynamicFieldsSection& sec);
    void rebuildDynamicFields(DynamicFieldsSection& sec,
                              const QString& title,
                              const QString& guidance,
                              const QList<ArtifactFieldDef>& defs);
    QMap<QString, QString> collectDynamicFields(DynamicFieldsSection& sec);

    void applyWorkItemTypeLayout(const QString& typeCode);
    void applyRequirementTypeLayout();
    void applyFmeaTypeLayout();
    void applyTestCaseExecutionLayout();

    void loadData();
    void refreshEditorAutoTags();
    void updateHeaderBanner(const QString& title,
                            const QString& versionText,
                            const QString& updatedAtText);
    void updateLinkAndAttachmentTabTitles(int linkCount, int issueCount, int attCount);
    void refreshTraceabilityAndAttachments();
    void reloadHistory();
    void populateLinksTables();
    QTableWidget* activeLinkTable() const;
    void syncSelectionFromTable(QTableWidget* table);
    void clearAllLinkTableSelections(QTableWidget* except = nullptr);
    void activateLinkTableRow(QTableWidget* table, int row);
    void showEmptyLinkDetail();
    void showLinkDetail(const IndexedLinkRecord& link, bool isOutgoing);
    void updateTraceActionButtons();
    bool validateAndSave();
    void bumpVersion();
    void cloneCurrentArtifact();
    void deleteArtifact();
    void showValidationError(const QString& msg, QWidget* focusTarget = nullptr, int tabIndex = -1);
    void clearValidationBanner();
    void setDirty(bool dirty);
    void markDirty();
    void connectDirtySignals();
    void onPostComment();
    void refreshCommentsList();

    void onAddLink();
    void onAddLinkWithRelation(const QString& preferredRelation);
    void onRemoveSelectedLink();
    void onClearSelectedSuspect();
    void onAttachFile(bool managedCopy);
    void onOpenSelectedAttachment();
    void onRemoveSelectedAttachment();

    struct CanonicalLinkRow {
        int categoryOrder = 100;
        QString categoryKey;
        QString categoryTitle;
        QString peerId;
        QString peerDisplayId;
        QString peerTitle;
        ArtifactType peerType = ArtifactType::WorkItem;
        QString peerStatus;
        QString peerProject;
        QString peerProjectLabel;
        QString peerVersion;
        std::optional<IndexedLinkRecord> outgoingLink;
        std::optional<IndexedLinkRecord> incomingLink;
        bool anySuspect = false;
        bool anyBroken = false;
        IndexedLinkRecord primaryRecord;
        bool primaryIsOutgoing = true;
    };

    WorkspaceService* m_ws = nullptr;
    QString m_artifactId;
    QString m_ownerProjectPath;
    ArtifactType m_type = ArtifactType::WorkItem;
    bool m_allowDetach = true;

    // Common IBM ELM-style header & Tab 0 metadata labels
    bool m_isEditing = false;
    bool m_dirty = false;
    bool m_loading = false;
    bool m_savingSelf = false;
    QList<CommentEntry> m_comments;
    QLabel* m_headerIcon = nullptr;
    QLabel* m_headerId = nullptr;
    QLabel* m_headerTitle = nullptr;
    QLabel* m_metaProject = nullptr;
    QLabel* m_metaUpdated = nullptr;
    QLabel* m_metaVersion = nullptr;
    QPushButton* m_btnEdit = nullptr;
    QPushButton* m_btnSave = nullptr;
    QPushButton* m_btnCancel = nullptr;
    QPushButton* m_btnClone = nullptr;
    QLabel* m_validationBanner = nullptr;
    QTabWidget* m_tabs = nullptr;
    QPushButton* m_btnBumpVer = nullptr;
    TagEditorWidget* m_tagsEditor = nullptr;

    // Shared Traceability, History & Attachments widgets
    QLineEdit* m_linksFilterEdit = nullptr;
    QPushButton* m_suspectFilterBtn = nullptr;
    QToolButton* m_traceOptionsBtn = nullptr;
    QAction* m_actLabelTitleFirst = nullptr;
    QAction* m_actLabelIdFirst = nullptr;
    QAction* m_actFilterAll = nullptr;
    QAction* m_actFilterOutgoing = nullptr;
    QAction* m_actFilterIncoming = nullptr;
    QAction* m_actFilterIssues = nullptr;
    bool m_labelIdFirst = false;
    int m_linksDirFilter = 0; // 0=All, 1=Outgoing, 2=Incoming, 3=Suspect/Broken
    QPushButton* m_btnRemoveLink = nullptr;
    QPushButton* m_btnClearSuspect = nullptr;
    QSplitter* m_traceMainSplitter = nullptr;
    QTabWidget* m_linkCategoryTabs = nullptr;
    QList<QTableWidget*> m_linkTables;
    bool m_syncingTableSelection = false;
    QGroupBox* m_traceDetailPanel = nullptr;
    QStackedWidget* m_traceDetailStack = nullptr;
    QLabel* m_detailHeadlineLbl = nullptr;
    QLabel* m_detailMetaLbl = nullptr;
    QPushButton* m_detailOpenBtn = nullptr;
    QPushButton* m_detailRemoveBtn = nullptr;
    QString m_detailOpenTargetId;
    HistoryDiffWidget* m_suspectDiffWidget = nullptr;
    QList<CanonicalLinkRow> m_canonicalRows;
    std::optional<CanonicalLinkRow> m_selectedRow;
    bool m_hasSelectedEdge = false;
    bool m_selectedEdgeIsOutgoing = true;
    IndexedLinkRecord m_selectedEdge;

    int m_traceTabIndex = -1;
    int m_historyTabIndex = -1;
    int m_attTabIndex = -1;
    HistoryDiffWidget* m_historyWidget = nullptr;
    QTableWidget* m_attTable = nullptr;
    QListWidget* m_commentsList = nullptr;
    QLineEdit* m_commentAuthorEdit = nullptr;
    QLineEdit* m_commentBodyEdit = nullptr;

    // WorkItem fields (shared core + type-specific panels per Epic/Feature/Story/Task/Defect/ChangeRequest)
    QLabel* m_wiGuidanceLbl = nullptr;
    QFormLayout* m_wiFormL = nullptr;
    QFormLayout* m_wiFormR = nullptr;
    QFormLayout* m_wiSchedForm = nullptr;
    QWidget* m_wiTabOverview = nullptr;
    QWidget* m_wiTabDefectCapa = nullptr;
    QWidget* m_wiTabChangeControl = nullptr;
    QWidget* m_wiTabPlanning = nullptr;
    QWidget* m_wiTabAcceptance = nullptr;
    int m_wiTabOverviewIdx = -1;
    int m_wiTabDefectCapaIdx = -1;
    int m_wiTabChangeControlIdx = -1;
    int m_wiTabPlanningIdx = -1;
    int m_wiTabAcceptanceIdx = -1;

    QLineEdit* m_wiSummary = nullptr;
    QComboBox* m_wiType = nullptr;
    QLabel* m_wiTypeHint = nullptr;
    QComboBox* m_wiParent = nullptr;
    QComboBox* m_wiStatus = nullptr;
    QComboBox* m_wiResolution = nullptr;
    QComboBox* m_wiPriority = nullptr;
    QComboBox* m_wiSeverity = nullptr;
    QComboBox* m_wiDiscipline = nullptr;
    QComboBox* m_wiSubsystem = nullptr;
    QLineEdit* m_wiOwner = nullptr;
    QLineEdit* m_wiCreator = nullptr;
    QLineEdit* m_wiTaskReviewers = nullptr;
    QComboBox* m_wiPhase = nullptr;
    QComboBox* m_wiMilestone = nullptr;
    QLineEdit* m_wiFoundIn = nullptr;
    QComboBox* m_wiPi = nullptr;
    QComboBox* m_wiSprint = nullptr;
    QLineEdit* m_wiRelease = nullptr;
    QSpinBox* m_wiPoints = nullptr;
    QGroupBox* m_wiWsjfBox = nullptr;
    QSpinBox* m_wiBv = nullptr;
    QSpinBox* m_wiTc = nullptr;
    QSpinBox* m_wiRr = nullptr;
    QSpinBox* m_wiJs = nullptr;
    QLabel* m_wiScoreLbl = nullptr;
    QDoubleSpinBox* m_wiEstH = nullptr;
    QDoubleSpinBox* m_wiSpentH = nullptr;
    QDoubleSpinBox* m_wiRemH = nullptr;
    QSpinBox* m_wiPct = nullptr;
    OptionalDateEdit* m_wiStart = nullptr;
    OptionalDateEdit* m_wiDue = nullptr;
    QGroupBox* m_wiDescBox = nullptr;
    QTextEdit* m_wiDesc = nullptr;
    QGroupBox* m_wiAcBox = nullptr;
    QLabel* m_wiAcCaption = nullptr;
    QListWidget* m_wiAcList = nullptr;
    QLabel* m_wiTechNotesLabel = nullptr;
    QTextEdit* m_wiTechNotes = nullptr;

    // Epic-specific
    QLineEdit* m_wiSponsor = nullptr;
    QLineEdit* m_wiBudgetEstimate = nullptr;
    QGroupBox* m_wiEpicCaseBox = nullptr;
    QTextEdit* m_wiBusinessCase = nullptr;
    QTextEdit* m_wiScopeBoundaries = nullptr;

    // Feature-specific
    QLineEdit* m_wiStakeholders = nullptr;
    QGroupBox* m_wiFeatureBenefitBox = nullptr;
    QTextEdit* m_wiBenefitHypothesis = nullptr;

    // Story-specific
    QGroupBox* m_wiStoryBox = nullptr;
    QLineEdit* m_wiUserRole = nullptr;
    QLineEdit* m_wiUserBenefit = nullptr;

    // Task-specific
    QComboBox* m_wiActivityType = nullptr;
    QLineEdit* m_wiDeliverable = nullptr;

    // Defect-specific (8D / CAPA)
    QComboBox* m_wiDetectionPhase = nullptr;
    QLabel* m_wiDetectionPhaseDescLbl = nullptr;
    QComboBox* m_wiReproducibility = nullptr;
    QTextEdit* m_wiEnv = nullptr;
    QTextEdit* m_wiRepro = nullptr;
    QTextEdit* m_wiWorkaround = nullptr;
    QTextEdit* m_wiRootCause = nullptr;
    QTextEdit* m_wiCorrective = nullptr;
    QTreeWidget* m_defCapaTree = nullptr;
    QPushButton* m_btnNewCorrectiveAction = nullptr;

    // ChangeRequest-specific (Windchill / Arena ECR/ECO & CCB)
    QComboBox* m_wiChangeOrderKind = nullptr;
    QLabel* m_wiChangeOrderKindDescLbl = nullptr;
    QComboBox* m_wiChangeClass = nullptr;
    QLabel* m_wiChangeClassDescLbl = nullptr;
    QComboBox* m_wiChangeUrgency = nullptr;
    QLineEdit* m_wiAffectedBaseline = nullptr;
    QGroupBox* m_wiCrSolutionBox = nullptr;
    QTextEdit* m_wiProposedSolution = nullptr;
    QTextEdit* m_wiAffectedItems = nullptr;
    QTextEdit* m_wiTechImpact = nullptr;
    QLineEdit* m_wiCostImpact = nullptr;
    QLineEdit* m_wiSchedImpact = nullptr;
    QComboBox* m_wiCcbDecision = nullptr;
    QLabel* m_wiCcbDecisionDescLbl = nullptr;
    QLineEdit* m_wiCrReviewers = nullptr;
    OptionalDateEdit* m_wiCcbDate = nullptr;
    QTextEdit* m_wiCcbNotes = nullptr;
    QTreeWidget* m_crAffectedTree = nullptr;
    QPushButton* m_btnLinkAffectedArtifact = nullptr;

    // Requirement fields
    QFormLayout* m_reqFormL = nullptr;
    QFormLayout* m_reqFormR = nullptr;
    QGroupBox* m_reqStmtBox = nullptr;
    QGroupBox* m_reqRatBox = nullptr;
    QLabel* m_reqGuidanceLbl = nullptr;
    int m_reqVerTabIdx = -1;
    DynamicFieldsSection m_reqDyn;
    QLineEdit* m_reqTitle = nullptr;
    QComboBox* m_reqItemKind = nullptr;
    QComboBox* m_reqSpec = nullptr;
    QComboBox* m_reqSpecLevel = nullptr;
    QLabel* m_reqSpecLevelDescLbl = nullptr;
    QComboBox* m_reqParent = nullptr;
    QLineEdit* m_reqVersion = nullptr;
    QComboBox* m_reqStatus = nullptr;
    QComboBox* m_reqType = nullptr;
    QLabel* m_reqTypeDescLbl = nullptr;
    QComboBox* m_reqPriority = nullptr;
    QComboBox* m_reqDiscipline = nullptr;
    QComboBox* m_reqSubsystem = nullptr;
    QComboBox* m_reqRisk = nullptr;
    QComboBox* m_reqSafety = nullptr;
    QLineEdit* m_reqSourceRef = nullptr;
    QLineEdit* m_reqOwner = nullptr;
    QLineEdit* m_reqApprover = nullptr;
    QLineEdit* m_reqTarget = nullptr;
    QLineEdit* m_reqTol = nullptr;
    QLineEdit* m_reqUnit = nullptr;
    QCheckBox* m_reqVmTest = nullptr;
    QCheckBox* m_reqVmAnalysis = nullptr;
    QCheckBox* m_reqVmInspection = nullptr;
    QCheckBox* m_reqVmDemo = nullptr;
    QTextEdit* m_reqStatement = nullptr;
    QTextEdit* m_reqRationale = nullptr;
    QTextEdit* m_reqAssumptions = nullptr;

    // TestCase fields
    QFormLayout* m_tcFormR = nullptr;
    DynamicFieldsSection m_tcDyn;
    QLineEdit* m_tcTitle = nullptr;
    QComboBox* m_tcSuite = nullptr;
    QLineEdit* m_tcVersion = nullptr;
    QComboBox* m_tcStatus = nullptr;
    QComboBox* m_tcImportance = nullptr;
    QComboBox* m_tcLevel = nullptr;
    QLabel* m_tcLevelDescLbl = nullptr;
    QComboBox* m_tcExecType = nullptr;
    QLabel* m_tcExecDescLbl = nullptr;
    QComboBox* m_tcDiscipline = nullptr;
    QComboBox* m_tcSubsystem = nullptr;
    QLineEdit* m_tcOwner = nullptr;
    QSpinBox* m_tcDuration = nullptr;
    QLineEdit* m_tcEquipment = nullptr;
    QLineEdit* m_tcEnvCond = nullptr;
    QTextEdit* m_tcPrecond = nullptr;
    QTextEdit* m_tcPostcond = nullptr;
    QTableWidget* m_tcStepsTable = nullptr;
    QTableWidget* m_tcExecTable = nullptr;
    QList<TestExecution> m_tcExecCache;
    QLabel* m_tcExecDetailHeader = nullptr;
    QTableWidget* m_tcExecStepResultsTable = nullptr;
    QTextEdit* m_tcExecFinalCommentEdit = nullptr;
    void showTestCaseExecutionDetails(const QString& executionId);

    // FmeaItem fields
    QLabel* m_fmGuidanceLbl = nullptr;
    QFormLayout* m_fmDetailsFormR = nullptr;
    QFormLayout* m_fmFailForm = nullptr;
    DynamicFieldsSection m_fmDyn;
    QComboBox* m_fmType = nullptr;
    QLabel* m_fmTypeDescLbl = nullptr;
    QComboBox* m_fmAnalysis = nullptr;
    QLineEdit* m_fmVersion = nullptr;
    QLineEdit* m_fmComponent = nullptr;
    QLineEdit* m_fmFunction = nullptr;
    QLineEdit* m_fmMode = nullptr;
    QLineEdit* m_fmEffectLocal = nullptr;
    QLineEdit* m_fmEffectSys = nullptr;
    QLineEdit* m_fmEffectUser = nullptr;
    QLineEdit* m_fmCause = nullptr;
    QLineEdit* m_fmMechanism = nullptr;
    QComboBox* m_fmClass = nullptr;
    QSpinBox* m_fmSev = nullptr;
    QLabel* m_fmSevHint = nullptr;
    QLineEdit* m_fmPrevCtrl = nullptr;
    QSpinBox* m_fmOcc = nullptr;
    QLabel* m_fmOccHint = nullptr;
    QLineEdit* m_fmDetCtrl = nullptr;
    QSpinBox* m_fmDet = nullptr;
    QLabel* m_fmDetHint = nullptr;
    QLabel* m_fmRiskSummary = nullptr;
    QTreeWidget* m_fmLinkedMitTree = nullptr;
    QPushButton* m_fmNewMitBtn = nullptr;
    QComboBox* m_fmRiskStatus = nullptr;
    QSpinBox* m_fmPostSev = nullptr;
    QSpinBox* m_fmPostOcc = nullptr;
    QSpinBox* m_fmPostDet = nullptr;
    QLabel* m_fmPostRiskSummary = nullptr;
    QTextEdit* m_fmResidualNotes = nullptr;

    // FmeaMitigation fields
    QLineEdit* m_mitTitle = nullptr;
    QComboBox* m_mitType = nullptr;
    QComboBox* m_mitStrategy = nullptr;
    QComboBox* m_mitStatus = nullptr;
    QLineEdit* m_mitOwner = nullptr;
    OptionalDateEdit* m_mitTargetDate = nullptr;
    QLineEdit* m_mitVersion = nullptr;
    QTextEdit* m_mitRecommendedAction = nullptr;
    QTextEdit* m_mitActionsTaken = nullptr;
    OptionalDateEdit* m_mitCompletionDate = nullptr;
    QTextEdit* m_mitVerificationNotes = nullptr;

    // TestBuild fields
    QLineEdit* m_tbName = nullptr;
    QComboBox* m_tbStatus = nullptr;
    QLineEdit* m_tbHwRev = nullptr;
    QLineEdit* m_tbFwRev = nullptr;
    OptionalDateEdit* m_tbReleaseDate = nullptr;
    QTextEdit* m_tbNotes = nullptr;
};

} // namespace plm
