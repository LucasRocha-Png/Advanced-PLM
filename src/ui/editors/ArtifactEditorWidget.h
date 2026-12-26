#pragma once

#include "core/model/CommonTypes.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"

#include <QWidget>
#include <optional>

class QAction;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QEvent;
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

namespace plm {

class WorkspaceService;
class HistoryDiffWidget;

class ArtifactEditorWidget : public QWidget {
    Q_OBJECT

public:
    explicit ArtifactEditorWidget(WorkspaceService* workspace,
                                  const QString& artifactId,
                                  bool allowDetachButton = true,
                                  QWidget* parent = nullptr);

    QString artifactId() const { return m_artifactId; }
    QString tabTitle() const;
    void reload();
    void applySettings();
    void showTraceabilityTab();
    void showHistoryTab();
    void setEditMode(bool editing);

    static ArtifactEditorWidget* openDetachedWindow(WorkspaceService* workspace,
                                                    const QString& artifactId,
                                                    QWidget* parentWindow = nullptr);

signals:
    void artifactSaved(const QString& artifactId);
    void artifactDeleted(const QString& artifactId);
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
    void buildFmeaItemUi();
    void appendTraceabilityAndAttachmentsTabs();

    void loadData();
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
    void deleteArtifact();
    void showValidationError(const QString& msg, QWidget* focusTarget = nullptr, int tabIndex = -1);
    void clearValidationBanner();

    void onAddLink();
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
    QLabel* m_headerIcon = nullptr;
    QLabel* m_headerId = nullptr;
    QLabel* m_headerTitle = nullptr;
    QLabel* m_metaProject = nullptr;
    QLabel* m_metaUpdated = nullptr;
    QLabel* m_metaVersion = nullptr;
    QPushButton* m_btnEdit = nullptr;
    QPushButton* m_btnSave = nullptr;
    QPushButton* m_btnCancel = nullptr;
    QLabel* m_validationBanner = nullptr;
    QTabWidget* m_tabs = nullptr;
    QPushButton* m_btnBumpVer = nullptr;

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

    // WorkItem fields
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
    QComboBox* m_wiMilestone = nullptr;
    QLineEdit* m_wiFoundIn = nullptr;
    QComboBox* m_wiPi = nullptr;
    QComboBox* m_wiSprint = nullptr;
    QLineEdit* m_wiRelease = nullptr;
    QSpinBox* m_wiPoints = nullptr;
    QSpinBox* m_wiBv = nullptr;
    QSpinBox* m_wiTc = nullptr;
    QSpinBox* m_wiRr = nullptr;
    QSpinBox* m_wiJs = nullptr;
    QLabel* m_wiScoreLbl = nullptr;
    QDoubleSpinBox* m_wiEstH = nullptr;
    QDoubleSpinBox* m_wiSpentH = nullptr;
    QDoubleSpinBox* m_wiRemH = nullptr;
    QSpinBox* m_wiPct = nullptr;
    QLineEdit* m_wiStart = nullptr;
    QLineEdit* m_wiDue = nullptr;
    QTextEdit* m_wiDesc = nullptr;
    QListWidget* m_wiAcList = nullptr;
    QTextEdit* m_wiTechNotes = nullptr;
    QTextEdit* m_wiRepro = nullptr;
    QTextEdit* m_wiEnv = nullptr;
    QTextEdit* m_wiRootCause = nullptr;
    QTextEdit* m_wiCorrective = nullptr;

    // Requirement fields
    QLineEdit* m_reqTitle = nullptr;
    QComboBox* m_reqItemKind = nullptr;
    QComboBox* m_reqSpec = nullptr;
    QComboBox* m_reqParent = nullptr;
    QLineEdit* m_reqVersion = nullptr;
    QComboBox* m_reqStatus = nullptr;
    QComboBox* m_reqType = nullptr;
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
    QLineEdit* m_tcTitle = nullptr;
    QComboBox* m_tcSuite = nullptr;
    QLineEdit* m_tcVersion = nullptr;
    QComboBox* m_tcStatus = nullptr;
    QComboBox* m_tcImportance = nullptr;
    QComboBox* m_tcLevel = nullptr;
    QComboBox* m_tcExecType = nullptr;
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

    // FmeaItem fields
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
    QTextEdit* m_fmRecActions = nullptr;
    QLineEdit* m_fmActionOwner = nullptr;
    QLineEdit* m_fmTargetDate = nullptr;
    QComboBox* m_fmActionStatus = nullptr;
    QTextEdit* m_fmActionsTaken = nullptr;
    QSpinBox* m_fmPostSev = nullptr;
    QSpinBox* m_fmPostOcc = nullptr;
    QSpinBox* m_fmPostDet = nullptr;
    QLabel* m_fmPostRiskSummary = nullptr;
};

} // namespace plm
