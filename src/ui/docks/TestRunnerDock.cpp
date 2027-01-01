#include "ui/docks/TestRunnerDock.h"
#include "core/model/ArtifactSchema.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/AppSettings.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/docks/WorkbenchDockTitleBar.h"

#include <QCloseEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>

namespace plm {

namespace {
constexpr int kColNum      = 0;
constexpr int kColAction   = 1;
constexpr int kColExpected = 2;
constexpr int kColActual   = 3;
constexpr int kColMeasured = 4;
constexpr int kColComment  = 5;
constexpr int kColEvidence = 6;
constexpr int kColVerdict  = 7;

QString projectPrefixFor(WorkspaceService* ws, const QString& relPath) {
    if (ws) {
        if (const auto* node = ws->findProjectNode(relPath)) {
            if (!node->effectiveConfig.prefix.isEmpty()) return node->effectiveConfig.prefix;
        }
    }
    return QStringLiteral("PRJ");
}
} // namespace

TestRunnerDock::TestRunnerDock(WorkspaceService* workspace,
                               const QString& testCaseId,
                               const QString& planId,
                               const QString& buildId,
                               const QStringList& queueCaseIds,
                               QWidget* parent)
    : QDockWidget(testCaseId, parent),
      m_ws(workspace),
      m_testCaseId(testCaseId),
      m_planId(planId),
      m_buildId(buildId),
      m_queueCaseIds(queueCaseIds) {
    setObjectName(QStringLiteral("TestRunnerDock_%1").arg(testCaseId));
    installWorkbenchDockTitleBar(this, Qt::LeftDockWidgetArea);
    setMinimumSize(280, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto* body = new QWidget(this);
    auto* lay = new QVBoxLayout(body);
    lay->setContentsMargins(8, 8, 8, 8);
    lay->setSpacing(6);

    // 1. Compact Header Row
    auto* hdrRow = new QHBoxLayout();
    hdrRow->setSpacing(6);
    m_titleLabel = new QLabel(body);
    m_titleLabel->setMinimumWidth(0);
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont tf = m_titleLabel->font();
    tf.setBold(true);
    tf.setPointSize(tf.pointSize() + 1);
    m_titleLabel->setFont(tf);

    m_btnOpenEditor = new QPushButton(IconProvider::editPage(), tr("Open Editor"), body);
    m_btnOpenEditor->setObjectName(QStringLiteral("TestRunnerOpenEditorBtn"));

    m_btnSeparateWindow = new QPushButton(IconProvider::dashboard(), tr("Separate Window"), body);
    m_btnSeparateWindow->setObjectName(QStringLiteral("TestRunnerSeparateWindowBtn"));
    m_btnSeparateWindow->setToolTip(tr("Detach this test runner into an independent floating window."));

    hdrRow->addWidget(m_titleLabel, 1);
    hdrRow->addWidget(m_btnOpenEditor);
    hdrRow->addWidget(m_btnSeparateWindow);
    lay->addLayout(hdrRow);

    // 2. Plan / Build / Queue / Preconditions Strip
    m_contextLabel = new QLabel(body);
    m_contextLabel->setObjectName(QStringLiteral("TestRunnerContextLabel"));
    m_contextLabel->setMinimumWidth(0);
    m_contextLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_contextLabel->setWordWrap(true);
    m_contextLabel->setForegroundRole(QPalette::PlaceholderText);
    m_contextLabel->setVisible(false);
    lay->addWidget(m_contextLabel);

    // 3. Execution Metadata Strip
    auto* metaFrame = new QFrame(body);
    metaFrame->setMinimumWidth(0);
    metaFrame->setFrameShape(QFrame::StyledPanel);
    metaFrame->setFrameShadow(QFrame::Plain);
    auto* metaLay = new QHBoxLayout(metaFrame);
    metaLay->setContentsMargins(6, 4, 6, 4);
    metaLay->setSpacing(6);

    auto makeFieldLbl = [&](const QString& text) {
        auto* l = new QLabel(text, metaFrame);
        l->setForegroundRole(QPalette::PlaceholderText);
        return l;
    };

    m_serialEdit = new QLineEdit(metaFrame);
    m_serialEdit->setMinimumWidth(40);
    m_serialEdit->setPlaceholderText(tr("Unit / Serial"));

    m_testerEdit = new QLineEdit(AppSettings::userName(), metaFrame);
    m_testerEdit->setMinimumWidth(40);
    m_testerEdit->setPlaceholderText(tr("Tester"));

    m_envEdit = new QLineEdit(metaFrame);
    m_envEdit->setMinimumWidth(40);
    m_envEdit->setPlaceholderText(tr("Environment"));

    m_durationSpin = new QSpinBox(metaFrame);
    m_durationSpin->setRange(0, 2880);
    m_durationSpin->setSuffix(tr(" min"));
    m_durationSpin->setFixedWidth(80);

    metaLay->addWidget(makeFieldLbl(tr("Unit:")));
    metaLay->addWidget(m_serialEdit, 1);
    metaLay->addWidget(makeFieldLbl(tr("Tester:")));
    metaLay->addWidget(m_testerEdit, 1);
    metaLay->addWidget(makeFieldLbl(tr("Env:")));
    metaLay->addWidget(m_envEdit, 1);
    metaLay->addWidget(makeFieldLbl(tr("Duration:")));
    metaLay->addWidget(m_durationSpin);
    lay->addWidget(metaFrame);

    // 4. Step Verification Progress Bar
    auto* progRow = new QHBoxLayout();
    progRow->setSpacing(8);
    m_stepProgressBar = new QProgressBar(body);
    m_stepProgressBar->setObjectName(QStringLiteral("TestRunnerProgressBar"));
    m_stepProgressBar->setFixedWidth(165);
    m_stepProgressBar->setTextVisible(true);
    m_stepProgressBar->setFormat(tr("%v/%m Steps"));

    m_overallSummaryLabel = new QLabel(tr("Overall: Not Run"), body);
    m_overallSummaryLabel->setObjectName(QStringLiteral("TestRunnerOverallLabel"));
    m_overallSummaryLabel->setFont(AppSettings::makeBoldFont(m_overallSummaryLabel->font()));
    m_overallSummaryLabel->setMinimumWidth(0);
    m_overallSummaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    m_btnResetSteps = new QPushButton(tr("Reset Steps"), body);
    m_btnResetSteps->setObjectName(QStringLiteral("TestRunnerResetStepsBtn"));
    m_btnResetSteps->setToolTip(tr("Clear all step verdicts back to NotRun"));

    progRow->addWidget(m_stepProgressBar);
    progRow->addWidget(m_overallSummaryLabel, 1);
    progRow->addWidget(m_btnResetSteps);
    lay->addLayout(progRow);

    // 5. Full-Width Steps Checklist Table (8 columns, word-wrapped, visible '#' column)
    m_stepsTable = new QTableWidget(0, 8, body);
    m_stepsTable->setObjectName(QStringLiteral("TestRunnerStepsTable"));
    m_stepsTable->setMinimumWidth(0);
    m_stepsTable->setHorizontalHeaderLabels({
        tr("#"),
        tr("Action"),
        tr("Expected Result"),
        tr("Actual Result"),
        tr("Measured"),
        tr("Comment"),
        tr("Evidence"),
        tr("Verdict")
    });
    styleCompactTable(m_stepsTable);
    m_stepsTable->verticalHeader()->setVisible(false);
    m_stepsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_stepsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_stepsTable->setWordWrap(true);
    m_stepsTable->setTextElideMode(Qt::ElideNone);
    m_stepsTable->setItemDelegateForColumn(kColVerdict, new BeveledBadgeDelegate(BadgeMode::Status, m_stepsTable));
    configureInteractiveHeader(m_stepsTable->horizontalHeader(), 36);
    m_stepsTable->setColumnWidth(kColNum, 38);
    m_stepsTable->setColumnWidth(kColAction, 200);
    m_stepsTable->setColumnWidth(kColExpected, 185);
    m_stepsTable->setColumnWidth(kColActual, 150);
    m_stepsTable->setColumnWidth(kColMeasured, 90);
    m_stepsTable->setColumnWidth(kColComment, 150);
    m_stepsTable->setColumnWidth(kColEvidence, 95);
    m_stepsTable->setColumnWidth(kColVerdict, 92);
    lay->addWidget(m_stepsTable, 1);

    // 6. Focused Active Step Verification Box (IBM ELM / ETM style row-by-row validation!)
    m_activeStepBox = new QGroupBox(tr("Current Step"), body);
    m_activeStepBox->setObjectName(QStringLiteral("TestRunnerActiveStepBox"));
    auto* stepBoxLay = new QVBoxLayout(m_activeStepBox);
    stepBoxLay->setContentsMargins(8, 6, 8, 6);
    stepBoxLay->setSpacing(5);

    auto* stepDescForm = new QFormLayout();
    stepDescForm->setContentsMargins(0, 0, 0, 0);
    stepDescForm->setSpacing(3);
    stepDescForm->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);

    m_stepActionLabel = new QLabel(m_activeStepBox);
    m_stepActionLabel->setObjectName(QStringLiteral("TestRunnerStepActionLabel"));
    m_stepActionLabel->setWordWrap(true);
    m_stepActionLabel->setFont(AppSettings::makeBoldFont(m_stepActionLabel->font()));
    m_stepActionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_stepExpectedLabel = new QLabel(m_activeStepBox);
    m_stepExpectedLabel->setObjectName(QStringLiteral("TestRunnerStepExpectedLabel"));
    m_stepExpectedLabel->setWordWrap(true);
    m_stepExpectedLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    stepDescForm->addRow(tr("Action:"), m_stepActionLabel);
    stepDescForm->addRow(tr("Expected:"), m_stepExpectedLabel);
    stepBoxLay->addLayout(stepDescForm);

    auto* stepInputRow = new QHBoxLayout();
    stepInputRow->setSpacing(6);
    auto* lblActual = new QLabel(tr("Actual:"), m_activeStepBox);
    lblActual->setForegroundRole(QPalette::PlaceholderText);
    m_stepActualEdit = new QLineEdit(m_activeStepBox);
    m_stepActualEdit->setObjectName(QStringLiteral("TestRunnerStepActualEdit"));
    m_stepActualEdit->setPlaceholderText(tr("Observed result for this step..."));

    auto* lblMeas = new QLabel(tr("Measured:"), m_activeStepBox);
    lblMeas->setForegroundRole(QPalette::PlaceholderText);
    m_stepMeasuredEdit = new QLineEdit(m_activeStepBox);
    m_stepMeasuredEdit->setObjectName(QStringLiteral("TestRunnerStepMeasuredEdit"));
    m_stepMeasuredEdit->setPlaceholderText(tr("Value / unit..."));
    m_stepMeasuredEdit->setMaximumWidth(160);

    stepInputRow->addWidget(lblActual);
    stepInputRow->addWidget(m_stepActualEdit, 1);
    stepInputRow->addWidget(lblMeas);
    stepInputRow->addWidget(m_stepMeasuredEdit);
    stepBoxLay->addLayout(stepInputRow);

    auto* stepCommentRow = new QHBoxLayout();
    stepCommentRow->setSpacing(6);
    auto* lblComment = new QLabel(tr("Comment:"), m_activeStepBox);
    lblComment->setForegroundRole(QPalette::PlaceholderText);
    m_stepCommentEdit = new QLineEdit(m_activeStepBox);
    m_stepCommentEdit->setObjectName(QStringLiteral("TestRunnerStepCommentEdit"));
    m_stepCommentEdit->setPlaceholderText(tr("Step-level comment / observation..."));

    stepCommentRow->addWidget(lblComment);
    stepCommentRow->addWidget(m_stepCommentEdit, 1);
    stepBoxLay->addLayout(stepCommentRow);

    auto* stepEvidenceRow = new QHBoxLayout();
    stepEvidenceRow->setSpacing(6);
    auto* lblEv = new QLabel(tr("Step Evidence:"), m_activeStepBox);
    lblEv->setForegroundRole(QPalette::PlaceholderText);
    m_stepEvidenceLabel = new QLabel(tr("None"), m_activeStepBox);
    m_stepEvidenceLabel->setObjectName(QStringLiteral("TestRunnerStepEvidenceLabel"));
    m_stepEvidenceLabel->setMinimumWidth(0);
    m_stepEvidenceLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_stepEvidenceLabel->setForegroundRole(QPalette::PlaceholderText);

    m_btnAttachStepEvidence = new QPushButton(IconProvider::attachment(), tr("Attach Evidence..."), m_activeStepBox);
    m_btnAttachStepEvidence->setObjectName(QStringLiteral("TestRunnerAttachStepEvidenceBtn"));
    m_btnAttachStepEvidence->setToolTip(tr("Attach screenshot, oscilloscope capture, or log to this step"));

    m_btnClearStepEvidence = new QPushButton(tr("Clear"), m_activeStepBox);
    m_btnClearStepEvidence->setObjectName(QStringLiteral("TestRunnerClearStepEvidenceBtn"));
    m_btnClearStepEvidence->setEnabled(false);

    stepEvidenceRow->addWidget(lblEv);
    stepEvidenceRow->addWidget(m_stepEvidenceLabel, 1);
    stepEvidenceRow->addWidget(m_btnAttachStepEvidence);
    stepEvidenceRow->addWidget(m_btnClearStepEvidence);
    stepBoxLay->addLayout(stepEvidenceRow);

    auto* stepBtnRow = new QHBoxLayout();
    stepBtnRow->setSpacing(4);
    m_btnPrevStep = new QPushButton(tr("← Prev"), m_activeStepBox);
    m_btnPrevStep->setObjectName(QStringLiteral("TestRunnerPrevStepBtn"));

    m_btnPassStep = new QPushButton(IconProvider::testResult(QStringLiteral("Pass")), tr("Pass Step"), m_activeStepBox);
    m_btnPassStep->setObjectName(QStringLiteral("TestRunnerPassStepBtn"));
    m_btnPassStep->setToolTip(tr("Mark current step as Pass and advance to the next step"));

    m_btnFailStep = new QPushButton(IconProvider::testResult(QStringLiteral("Fail")), tr("Fail Step"), m_activeStepBox);
    m_btnFailStep->setObjectName(QStringLiteral("TestRunnerFailStepBtn"));
    m_btnFailStep->setToolTip(tr("Mark current step as Fail and advance to the next step"));

    m_btnBlockStep = new QPushButton(IconProvider::testResult(QStringLiteral("Blocked")), tr("Block Step"), m_activeStepBox);
    m_btnBlockStep->setObjectName(QStringLiteral("TestRunnerBlockedStepBtn"));
    m_btnBlockStep->setToolTip(tr("Mark current step as Blocked and advance to the next step"));

    m_btnClearStep = new QPushButton(tr("Not Run"), m_activeStepBox);
    m_btnClearStep->setObjectName(QStringLiteral("TestRunnerClearStepBtn"));
    m_btnClearStep->setToolTip(tr("Reset current step verdict to NotRun"));

    m_btnNextStep = new QPushButton(tr("Next →"), m_activeStepBox);
    m_btnNextStep->setObjectName(QStringLiteral("TestRunnerNextStepBtn"));

    stepBtnRow->addWidget(m_btnPrevStep);
    stepBtnRow->addSpacing(6);
    stepBtnRow->addWidget(m_btnPassStep);
    stepBtnRow->addWidget(m_btnFailStep);
    stepBtnRow->addWidget(m_btnBlockStep);
    stepBtnRow->addWidget(m_btnClearStep);
    stepBtnRow->addStretch(1);
    stepBtnRow->addWidget(m_btnNextStep);
    stepBoxLay->addLayout(stepBtnRow);
    lay->addWidget(m_activeStepBox);

    // 7. Final Execution Comment & Completion Bar
    auto* finalBox = new QGroupBox(tr("Final Execution Comment && Verdict"), body);
    auto* finalLay = new QVBoxLayout(finalBox);
    finalLay->setContentsMargins(8, 6, 8, 6);
    finalLay->setSpacing(6);

    m_notesEdit = new QTextEdit(finalBox);
    m_notesEdit->setObjectName(QStringLiteral("TestRunnerNotesEdit"));
    m_notesEdit->setMaximumHeight(50);
    m_notesEdit->setPlaceholderText(tr("Final execution summary, conclusions, or sign-off comment..."));
    finalLay->addWidget(m_notesEdit);

    auto* actionBar = new QHBoxLayout();
    actionBar->setSpacing(6);

    m_btnSaveExecution = new QPushButton(IconProvider::save(), tr("Finish && Save Execution"), finalBox);
    m_btnSaveExecution->setObjectName(QStringLiteral("TestRunnerSaveBtn"));
    m_btnSaveExecution->setToolTip(tr("Record this test execution with all validated steps, evidence, and final comment"));

    m_statusLabel = new QLabel(finalBox);
    m_statusLabel->setObjectName(QStringLiteral("TestRunnerStatusLabel"));
    m_statusLabel->setMinimumWidth(0);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_statusLabel->setForegroundRole(QPalette::PlaceholderText);

    auto* btnEvidence = new QPushButton(IconProvider::attachment(), tr("Final Evidence"), finalBox);
    btnEvidence->setObjectName(QStringLiteral("TestRunnerEvidenceBtn"));
    btnEvidence->setToolTip(tr("Attach overall execution evidence file"));

    auto* btnDefect = new QPushButton(IconProvider::workItemType(QStringLiteral("Defect")), tr("Report Defect"), finalBox);
    btnDefect->setObjectName(QStringLiteral("TestRunnerDefectBtn"));
    btnDefect->setToolTip(tr("Create linked defect including failed step observations"));

    m_btnNextCase = new QPushButton(tr("Next Case →"), finalBox);
    m_btnNextCase->setObjectName(QStringLiteral("TestRunnerNextCaseBtn"));
    m_btnNextCase->setEnabled(false);

    actionBar->addWidget(m_btnSaveExecution);
    actionBar->addWidget(m_statusLabel, 1);
    actionBar->addWidget(btnEvidence);
    actionBar->addWidget(btnDefect);
    actionBar->addWidget(m_btnNextCase);
    finalLay->addLayout(actionBar);
    lay->addWidget(finalBox);

    setWidget(body);

    // Connections
    connect(m_btnOpenEditor, &QPushButton::clicked, this, [this]() {
        if (!m_testCaseId.isEmpty()) emit requestOpenArtifactEditor(m_testCaseId);
    });
    connect(m_btnSeparateWindow, &QPushButton::clicked, this, [this]() {
        if (!isFloating()) {
            setFloating(true);
            resize(920, 700);
            show();
            raise();
            activateWindow();
        } else {
            setFloating(false);
            show();
            raise();
        }
    });

    connect(m_btnResetSteps, &QPushButton::clicked, this, &TestRunnerDock::resetAllSteps);

    connect(m_stepsTable, &QTableWidget::currentCellChanged, this, [this](int row, int, int, int) {
        if (m_loading || m_syncingStep) return;
        if (row >= 0 && row < m_stepsTable->rowCount()) {
            m_currentStepRow = row;
            syncActiveStepPanel();
        }
    });
    connect(m_stepsTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (m_loading || m_syncingStep || !item) return;
        markDirty();
        if (item->row() == m_currentStepRow) {
            m_syncingStep = true;
            if (item->column() == kColActual) m_stepActualEdit->setText(item->text());
            else if (item->column() == kColMeasured) m_stepMeasuredEdit->setText(item->text());
            else if (item->column() == kColComment) m_stepCommentEdit->setText(item->text());
            m_syncingStep = false;
        }
    });

    connect(m_stepActualEdit, &QLineEdit::textEdited, this, [this](const QString& txt) {
        if (m_loading || m_syncingStep) return;
        if (m_currentStepRow >= 0 && m_currentStepRow < m_stepsTable->rowCount()) {
            m_syncingStep = true;
            if (auto* it = m_stepsTable->item(m_currentStepRow, kColActual)) it->setText(txt);
            m_syncingStep = false;
            markDirty();
        }
    });
    connect(m_stepMeasuredEdit, &QLineEdit::textEdited, this, [this](const QString& txt) {
        if (m_loading || m_syncingStep) return;
        if (m_currentStepRow >= 0 && m_currentStepRow < m_stepsTable->rowCount()) {
            m_syncingStep = true;
            if (auto* it = m_stepsTable->item(m_currentStepRow, kColMeasured)) it->setText(txt);
            m_syncingStep = false;
            markDirty();
        }
    });
    connect(m_stepCommentEdit, &QLineEdit::textEdited, this, [this](const QString& txt) {
        if (m_loading || m_syncingStep) return;
        if (m_currentStepRow >= 0 && m_currentStepRow < m_stepsTable->rowCount()) {
            m_syncingStep = true;
            if (auto* it = m_stepsTable->item(m_currentStepRow, kColComment)) it->setText(txt);
            m_syncingStep = false;
            markDirty();
        }
    });

    connect(m_btnAttachStepEvidence, &QPushButton::clicked, this, &TestRunnerDock::promptAttachStepEvidence);
    connect(m_btnClearStepEvidence, &QPushButton::clicked, this, &TestRunnerDock::clearCurrentStepEvidence);

    connect(m_btnPrevStep, &QPushButton::clicked, this, [this]() {
        if (m_currentStepRow > 0) selectStepRow(m_currentStepRow - 1);
    });
    connect(m_btnNextStep, &QPushButton::clicked, this, [this]() {
        if (m_currentStepRow + 1 < m_stepsTable->rowCount()) selectStepRow(m_currentStepRow + 1);
    });
    connect(m_btnPassStep, &QPushButton::clicked, this, [this]() {
        applyVerdictToCurrentStep(QStringLiteral("Pass"), true);
    });
    connect(m_btnFailStep, &QPushButton::clicked, this, [this]() {
        applyVerdictToCurrentStep(QStringLiteral("Fail"), true);
    });
    connect(m_btnBlockStep, &QPushButton::clicked, this, [this]() {
        applyVerdictToCurrentStep(QStringLiteral("Blocked"), true);
    });
    connect(m_btnClearStep, &QPushButton::clicked, this, [this]() {
        applyVerdictToCurrentStep(QStringLiteral("NotRun"), false);
    });

    connect(m_btnSaveExecution, &QPushButton::clicked, this, [this]() {
        recordExecutionWithStatus();
    });
    connect(btnEvidence, &QPushButton::clicked, this, &TestRunnerDock::attachEvidenceToLastExecution);
    connect(btnDefect, &QPushButton::clicked, this, &TestRunnerDock::reportDefectFromFailure);
    connect(m_btnNextCase, &QPushButton::clicked, this, &TestRunnerDock::advanceToNextCase);

    connect(m_serialEdit, &QLineEdit::textChanged, this, [this]() { markDirty(); });
    connect(m_testerEdit, &QLineEdit::textChanged, this, [this]() { markDirty(); });
    connect(m_envEdit, &QLineEdit::textChanged, this, [this]() { markDirty(); });
    connect(m_durationSpin, &QSpinBox::valueChanged, this, [this](int) { markDirty(); });
    connect(m_notesEdit, &QTextEdit::textChanged, this, [this]() { markDirty(); });

    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible && !m_forceClosing && !m_closedNotified) {
            emit activated(m_testCaseId);
        }
    });
    connect(this, &QDockWidget::topLevelChanged, this, [this](bool floating) {
        updateTitle();
        if (m_btnSeparateWindow) {
            m_btnSeparateWindow->setText(floating ? tr("Dock Panel") : tr("Separate Window"));
        }
    });

    loadTestCase(testCaseId, planId, buildId, queueCaseIds);
}

void TestRunnerDock::loadTestCase(const QString& testCaseId,
                                  const QString& planId,
                                  const QString& buildId,
                                  const QStringList& queueCaseIds) {
    const QString oldId = m_testCaseId;
    m_loading = true;
    m_testCaseId = testCaseId;
    m_planId = planId;
    m_buildId = buildId;
    if (!queueCaseIds.isEmpty()) {
        m_queueCaseIds = queueCaseIds;
    }
    m_lastSavedExecutionId.clear();
    m_stepEvidencePaths.clear();
    m_dirty = false;
    m_currentStepRow = -1;

    setObjectName(QStringLiteral("TestRunnerDock_%1").arg(m_testCaseId));
    m_statusLabel->clear();

    const auto tcOpt = (m_ws && !m_testCaseId.isEmpty()) ? m_ws->findTestCaseById(m_testCaseId) : std::nullopt;
    if (tcOpt) {
        const TestCase& tc = *tcOpt;
        m_testCaseTitle = tc.title;
        m_titleLabel->setText(QStringLiteral("%1 — %2  (v%3)").arg(tc.id, tc.title, tc.version));

        QStringList ctxParts;
        if (m_queueCaseIds.size() > 1) {
            const int qIdx = m_queueCaseIds.indexOf(m_testCaseId);
            if (qIdx >= 0) {
                ctxParts.append(tr("Case %1 of %2").arg(qIdx + 1).arg(m_queueCaseIds.size()));
            }
        }
        if (!m_planId.isEmpty()) {
            QString planText = m_planId;
            if (const auto tpOpt = m_ws->findTestPlanById(m_planId)) {
                planText = QStringLiteral("%1 — %2").arg(tpOpt->id, tpOpt->title);
            }
            ctxParts.append(tr("Plan: %1").arg(planText));
        }
        if (!m_buildId.isEmpty() && m_buildId != QLatin1String("DEFAULT")) {
            QString buildText = m_buildId;
            if (const auto bOpt = m_ws->findTestBuildById(m_buildId)) {
                buildText = bOpt->name.isEmpty()
                    ? bOpt->id
                    : QStringLiteral("%1 — %2").arg(bOpt->id, bOpt->name);
            }
            ctxParts.append(tr("Build: %1").arg(buildText));
        }
        if (!tc.preconditions.trimmed().isEmpty()) {
            ctxParts.append(tr("Preconditions: %1").arg(tc.preconditions.trimmed()));
        }
        if (!tc.testEquipment.isEmpty()) {
            ctxParts.append(tr("Equipment: %1").arg(tc.testEquipment.join(QStringLiteral(", "))));
        }
        m_contextLabel->setText(ctxParts.join(QStringLiteral("   ·   ")));
        m_contextLabel->setVisible(!ctxParts.isEmpty());

        {
            const QSignalBlocker bDur(m_durationSpin);
            m_durationSpin->setValue(tc.estimatedDurationMin);
        }
        {
            const QSignalBlocker bNotes(m_notesEdit);
            m_notesEdit->clear();
        }

        const QSignalBlocker bSteps(m_stepsTable);
        m_stepsTable->setRowCount(tc.steps.size());
        for (int i = 0; i < tc.steps.size(); ++i) {
            const auto& st = tc.steps[i];
            const int stepNum = st.stepNumber > 0 ? st.stepNumber : (i + 1);
            auto* numIt = new QTableWidgetItem(QString::number(stepNum));
            numIt->setFlags(numIt->flags() & ~Qt::ItemIsEditable);
            numIt->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);

            auto* actIt = new QTableWidgetItem(st.action);
            actIt->setFlags(actIt->flags() & ~Qt::ItemIsEditable);
            actIt->setToolTip(st.action);

            auto* expIt = new QTableWidgetItem(st.expectedResult);
            expIt->setFlags(expIt->flags() & ~Qt::ItemIsEditable);
            expIt->setToolTip(st.expectedResult);

            auto* actualIt = new QTableWidgetItem();
            auto* measIt = new QTableWidgetItem();
            auto* commentIt = new QTableWidgetItem();

            auto* evIt = new QTableWidgetItem(QStringLiteral("—"));
            evIt->setFlags(evIt->flags() & ~Qt::ItemIsEditable);

            auto* verdictIt = new QTableWidgetItem(QStringLiteral("NotRun"));
            verdictIt->setFlags(verdictIt->flags() & ~Qt::ItemIsEditable);
            verdictIt->setIcon(IconProvider::testResult(QStringLiteral("NotRun")));

            m_stepsTable->setItem(i, kColNum, numIt);
            m_stepsTable->setItem(i, kColAction, actIt);
            m_stepsTable->setItem(i, kColExpected, expIt);
            m_stepsTable->setItem(i, kColActual, actualIt);
            m_stepsTable->setItem(i, kColMeasured, measIt);
            m_stepsTable->setItem(i, kColComment, commentIt);
            m_stepsTable->setItem(i, kColEvidence, evIt);
            m_stepsTable->setItem(i, kColVerdict, verdictIt);
        }
        m_stepsTable->resizeRowsToContents();
        m_stepsTable->setColumnWidth(kColNum, 38);
    } else {
        m_testCaseTitle.clear();
        m_titleLabel->setText(m_testCaseId);
        m_contextLabel->clear();
        m_contextLabel->setVisible(false);
        const QSignalBlocker bSteps(m_stepsTable);
        m_stepsTable->setRowCount(0);
    }

    m_loading = false;
    if (m_stepsTable->rowCount() > 0) {
        selectStepRow(0);
    } else {
        syncActiveStepPanel();
    }
    updateStepProgressAndSummary();
    updateNextCaseButton();
    updateTitle();

    if (!oldId.isEmpty() && oldId != m_testCaseId) {
        emit testCaseChanged(oldId, m_testCaseId);
    }
}

void TestRunnerDock::selectStepRow(int row) {
    if (!m_stepsTable || m_stepsTable->rowCount() == 0) {
        m_currentStepRow = -1;
        syncActiveStepPanel();
        return;
    }
    row = qBound(0, row, m_stepsTable->rowCount() - 1);
    m_currentStepRow = row;
    {
        const QSignalBlocker b(m_stepsTable);
        m_stepsTable->setCurrentCell(row, kColAction);
        m_stepsTable->scrollToItem(m_stepsTable->item(row, kColAction), QAbstractItemView::EnsureVisible);
    }
    syncActiveStepPanel();
}

void TestRunnerDock::syncActiveStepPanel() {
    const int total = m_stepsTable ? m_stepsTable->rowCount() : 0;
    const bool hasStep = (total > 0 && m_currentStepRow >= 0 && m_currentStepRow < total);
    m_activeStepBox->setVisible(total > 0);
    if (!hasStep) {
        m_btnPrevStep->setEnabled(false);
        m_btnNextStep->setEnabled(false);
        return;
    }

    const QString stepNum = m_stepsTable->item(m_currentStepRow, kColNum)
        ? m_stepsTable->item(m_currentStepRow, kColNum)->text()
        : QString::number(m_currentStepRow + 1);
    const QString verdict = rowVerdict(m_currentStepRow);
    m_activeStepBox->setTitle(tr("Step %1 of %2  —  %3").arg(stepNum).arg(total).arg(verdict));

    m_stepActionLabel->setText(m_stepsTable->item(m_currentStepRow, kColAction)
                                   ? m_stepsTable->item(m_currentStepRow, kColAction)->text()
                                   : QString());
    m_stepExpectedLabel->setText(m_stepsTable->item(m_currentStepRow, kColExpected)
                                     ? m_stepsTable->item(m_currentStepRow, kColExpected)->text()
                                     : QString());

    m_syncingStep = true;
    m_stepActualEdit->setText(m_stepsTable->item(m_currentStepRow, kColActual)
                                  ? m_stepsTable->item(m_currentStepRow, kColActual)->text()
                                  : QString());
    m_stepMeasuredEdit->setText(m_stepsTable->item(m_currentStepRow, kColMeasured)
                                    ? m_stepsTable->item(m_currentStepRow, kColMeasured)->text()
                                    : QString());
    m_stepCommentEdit->setText(m_stepsTable->item(m_currentStepRow, kColComment)
                                   ? m_stepsTable->item(m_currentStepRow, kColComment)->text()
                                   : QString());
    m_syncingStep = false;

    const QStringList evFiles = m_stepEvidencePaths.value(m_currentStepRow);
    if (evFiles.isEmpty()) {
        m_stepEvidenceLabel->setText(tr("None"));
        m_stepEvidenceLabel->setToolTip(QString());
    } else {
        QStringList names;
        for (const QString& p : evFiles) names.append(QFileInfo(p).fileName());
        m_stepEvidenceLabel->setText(names.join(QStringLiteral(", ")));
        m_stepEvidenceLabel->setToolTip(evFiles.join(QLatin1Char('\n')));
    }
    m_btnClearStepEvidence->setEnabled(!evFiles.isEmpty());

    m_btnPrevStep->setEnabled(m_currentStepRow > 0);
    m_btnNextStep->setEnabled(m_currentStepRow + 1 < total);
}

void TestRunnerDock::refreshStepEvidenceCell(int row) {
    if (!m_stepsTable || row < 0 || row >= m_stepsTable->rowCount()) return;
    const QStringList files = m_stepEvidencePaths.value(row);
    m_syncingStep = true;
    auto* it = m_stepsTable->item(row, kColEvidence);
    if (!it) {
        it = new QTableWidgetItem();
        it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        m_stepsTable->setItem(row, kColEvidence, it);
    }
    if (files.isEmpty()) {
        it->setText(QStringLiteral("—"));
        it->setIcon(QIcon());
        it->setToolTip(QString());
    } else {
        QStringList names;
        for (const QString& p : files) names.append(QFileInfo(p).fileName());
        it->setText(files.size() == 1 ? names.first() : tr("%1 files").arg(files.size()));
        it->setIcon(IconProvider::attachment());
        it->setToolTip(names.join(QLatin1Char('\n')));
    }
    m_syncingStep = false;
}

void TestRunnerDock::attachEvidenceFileToStep(int row, const QString& filePath) {
    if (!m_stepsTable || row < 0 || row >= m_stepsTable->rowCount() || filePath.trimmed().isEmpty()) return;
    auto& list = m_stepEvidencePaths[row];
    if (!list.contains(filePath)) {
        list.append(filePath);
    }
    refreshStepEvidenceCell(row);
    markDirty();
    if (row == m_currentStepRow) {
        syncActiveStepPanel();
    }
}

void TestRunnerDock::promptAttachStepEvidence() {
    if (m_currentStepRow < 0 || m_currentStepRow >= m_stepsTable->rowCount()) return;
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Attach Evidence to Step %1").arg(m_currentStepRow + 1));
    if (files.isEmpty()) return;
    for (const QString& f : files) {
        attachEvidenceFileToStep(m_currentStepRow, f);
    }
}

void TestRunnerDock::clearCurrentStepEvidence() {
    if (m_currentStepRow < 0 || m_currentStepRow >= m_stepsTable->rowCount()) return;
    m_stepEvidencePaths.remove(m_currentStepRow);
    refreshStepEvidenceCell(m_currentStepRow);
    markDirty();
    syncActiveStepPanel();
}

void TestRunnerDock::setRowVerdict(int row, const QString& verdict) {
    if (!m_stepsTable || row < 0 || row >= m_stepsTable->rowCount()) return;
    m_syncingStep = true;
    auto* it = m_stepsTable->item(row, kColVerdict);
    if (!it) {
        it = new QTableWidgetItem();
        it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        m_stepsTable->setItem(row, kColVerdict, it);
    }
    it->setText(verdict);
    it->setIcon(IconProvider::testResult(verdict));
    m_syncingStep = false;
}

QString TestRunnerDock::rowVerdict(int row) const {
    if (!m_stepsTable || row < 0 || row >= m_stepsTable->rowCount()) return QStringLiteral("NotRun");
    const auto* it = m_stepsTable->item(row, kColVerdict);
    return (it && !it->text().trimmed().isEmpty()) ? it->text().trimmed() : QStringLiteral("NotRun");
}

void TestRunnerDock::applyVerdictToCurrentStep(const QString& verdict, bool autoAdvance) {
    if (!m_stepsTable || m_currentStepRow < 0 || m_currentStepRow >= m_stepsTable->rowCount()) return;

    m_syncingStep = true;
    if (auto* actIt = m_stepsTable->item(m_currentStepRow, kColActual)) actIt->setText(m_stepActualEdit->text());
    if (auto* measIt = m_stepsTable->item(m_currentStepRow, kColMeasured)) measIt->setText(m_stepMeasuredEdit->text());
    if (auto* comIt = m_stepsTable->item(m_currentStepRow, kColComment)) comIt->setText(m_stepCommentEdit->text());
    m_syncingStep = false;

    setRowVerdict(m_currentStepRow, verdict);
    markDirty();
    updateStepProgressAndSummary();

    if (autoAdvance) {
        const int total = m_stepsTable->rowCount();
        int nextRow = -1;
        for (int r = m_currentStepRow + 1; r < total; ++r) {
            if (rowVerdict(r) == QLatin1String("NotRun")) {
                nextRow = r;
                break;
            }
        }
        if (nextRow < 0 && m_currentStepRow + 1 < total) {
            nextRow = m_currentStepRow + 1;
        }
        if (nextRow >= 0) {
            selectStepRow(nextRow);
            return;
        }
    }
    syncActiveStepPanel();
}

void TestRunnerDock::resetAllSteps() {
    if (!m_stepsTable) return;
    for (int r = 0; r < m_stepsTable->rowCount(); ++r) {
        setRowVerdict(r, QStringLiteral("NotRun"));
    }
    markDirty();
    updateStepProgressAndSummary();
    if (m_stepsTable->rowCount() > 0) {
        selectStepRow(0);
    } else {
        syncActiveStepPanel();
    }
    m_statusLabel->setText(tr("All steps reset to NotRun."));
}

QString TestRunnerDock::computeOverallVerdict(int* outVerified, int* outTotal) const {
    const int total = m_stepsTable ? m_stepsTable->rowCount() : 0;
    int verified = 0;
    bool anyFail = false;
    bool anyBlocked = false;
    bool allPass = (total > 0);

    for (int r = 0; r < total; ++r) {
        const QString st = rowVerdict(r);
        if (st != QLatin1String("NotRun")) ++verified;
        if (st == QLatin1String("Fail")) {
            anyFail = true;
            allPass = false;
        } else if (st == QLatin1String("Blocked")) {
            anyBlocked = true;
            allPass = false;
        } else if (st != QLatin1String("Pass")) {
            allPass = false;
        }
    }
    if (outVerified) *outVerified = verified;
    if (outTotal) *outTotal = total;

    if (anyFail) return QStringLiteral("Fail");
    if (anyBlocked) return QStringLiteral("Blocked");
    if (allPass) return QStringLiteral("Pass");
    return QStringLiteral("NotRun");
}

void TestRunnerDock::updateStepProgressAndSummary() {
    int verified = 0;
    int total = 0;
    const QString overall = computeOverallVerdict(&verified, &total);

    if (m_stepProgressBar) {
        m_stepProgressBar->setRange(0, qMax(1, total));
        m_stepProgressBar->setValue(total > 0 ? verified : 0);
    }
    if (m_overallSummaryLabel) {
        if (total == 0) {
            m_overallSummaryLabel->setText(tr("No steps defined"));
        } else if (overall == QLatin1String("Pass") && verified == total) {
            m_overallSummaryLabel->setText(tr("Overall: Pass (all %1 steps verified)").arg(total));
        } else if (overall == QLatin1String("Fail")) {
            m_overallSummaryLabel->setText(tr("Overall: Fail (%1/%2 steps verified)").arg(verified).arg(total));
        } else if (overall == QLatin1String("Blocked")) {
            m_overallSummaryLabel->setText(tr("Overall: Blocked (%1/%2 steps verified)").arg(verified).arg(total));
        } else if (verified > 0) {
            m_overallSummaryLabel->setText(tr("In Progress (%1/%2 steps verified)").arg(verified).arg(total));
        } else {
            m_overallSummaryLabel->setText(tr("Overall: Not Run (0/%1 steps verified)").arg(total));
        }
    }
}

void TestRunnerDock::updateTitle() {
    QString title = m_testCaseTitle.isEmpty()
        ? tr("Run: %1").arg(m_testCaseId)
        : tr("Run: %1 — %2").arg(m_testCaseId, m_testCaseTitle);
    if (m_dirty) {
        title.prepend(QStringLiteral("● "));
    }
    if (!isFloating()) {
        title.replace(QLatin1Char('&'), QStringLiteral("&&"));
    }
    setWindowTitle(title);
    setWindowIcon(IconProvider::testRun());
    setToolTip(m_testCaseTitle.isEmpty()
                   ? m_testCaseId
                   : QStringLiteral("%1 — %2").arg(m_testCaseId, m_testCaseTitle));
}

void TestRunnerDock::markDirty() {
    if (m_loading) return;
    if (!m_dirty) {
        m_dirty = true;
        updateTitle();
    }
}

bool TestRunnerDock::confirmDiscardChanges() {
    if (!m_dirty) return true;
    const auto ans = QMessageBox::question(
        this,
        tr("Unsaved Test Execution"),
        tr("You have unsaved test execution edits for %1. Discard changes and close?").arg(m_testCaseId),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    return ans == QMessageBox::Yes;
}

void TestRunnerDock::forceClose() {
    m_forceClosing = true;
    close();
    if (!m_closedNotified) {
        m_closedNotified = true;
        emit aboutToClose(m_testCaseId);
    }
}

void TestRunnerDock::closeEvent(QCloseEvent* event) {
    if (!m_forceClosing && !confirmDiscardChanges()) {
        event->ignore();
        return;
    }
    if (!m_closedNotified) {
        m_closedNotified = true;
        emit aboutToClose(m_testCaseId);
    }
    QDockWidget::closeEvent(event);
}

bool TestRunnerDock::event(QEvent* event) {
    if (event && !m_forceClosing && !m_closedNotified) {
        const auto t = event->type();
        if (t == QEvent::WindowActivate || t == QEvent::FocusIn) {
            emit activated(m_testCaseId);
        }
    }
    return QDockWidget::event(event);
}

void TestRunnerDock::updateNextCaseButton() {
    if (!m_btnNextCase) return;
    const int idx = m_queueCaseIds.indexOf(m_testCaseId);
    const bool hasNext = (idx >= 0 && idx + 1 < m_queueCaseIds.size());
    m_btnNextCase->setEnabled(hasNext);
    if (hasNext) {
        m_btnNextCase->setToolTip(tr("Load next test case in queue: %1").arg(m_queueCaseIds.at(idx + 1)));
    } else {
        m_btnNextCase->setToolTip(tr("No further test cases in queue"));
    }
}

void TestRunnerDock::advanceToNextCase() {
    const int idx = m_queueCaseIds.indexOf(m_testCaseId);
    if (idx < 0 || idx + 1 >= m_queueCaseIds.size()) return;
    if (!confirmDiscardChanges()) return;
    loadTestCase(m_queueCaseIds.at(idx + 1), m_planId, m_buildId, m_queueCaseIds);
}

void TestRunnerDock::recordExecutionWithStatus(const QString& forcedOverallStatus) {
    if (!m_ws || m_testCaseId.isEmpty()) return;
    const auto tcOpt = m_ws->findTestCaseById(m_testCaseId);
    if (!tcOpt) return;

    int verified = 0;
    int total = 0;
    const QString computed = computeOverallVerdict(&verified, &total);
    if (forcedOverallStatus.isEmpty() && total > 0 && verified == 0) {
        m_statusLabel->setText(tr("Validate at least one step (Pass / Fail / Block Step) before saving."));
        return;
    }

    TestExecution ex;
    const QString prefix = projectPrefixFor(m_ws, tcOpt->projectPath);
    ex.id = m_ws->repo().nextArtifactId(tcOpt->projectPath, prefix, QStringLiteral("TEX"), QStringLiteral("tests/executions"));
    ex.testCaseId = tcOpt->id;
    ex.testCaseVersion = tcOpt->version;
    ex.testPlanId = m_planId;
    ex.buildId = m_buildId;
    ex.executedBy = m_testerEdit->text().trimmed();
    ex.uutId = m_serialEdit->text().trimmed();
    ex.environmentUsed = m_envEdit->text().trimmed();
    ex.actualDurationMin = m_durationSpin->value();
    ex.summaryNotes = m_notesEdit->toPlainText();

    for (int i = 0; i < m_stepsTable->rowCount(); ++i) {
        QString stepStatus = rowVerdict(i);
        if (forcedOverallStatus == QLatin1String("Pass")) {
            stepStatus = QStringLiteral("Pass");
            setRowVerdict(i, stepStatus);
        }
        TestStepResult sr;
        sr.stepNumber = i + 1;
        sr.actualResult = m_stepsTable->item(i, kColActual) ? m_stepsTable->item(i, kColActual)->text() : QString();
        sr.measuredValue = m_stepsTable->item(i, kColMeasured) ? m_stepsTable->item(i, kColMeasured)->text() : QString();
        sr.notes = m_stepsTable->item(i, kColComment) ? m_stepsTable->item(i, kColComment)->text() : QString();
        sr.status = stepStatus;
        const QStringList paths = m_stepEvidencePaths.value(i);
        for (const QString& localPath : paths) {
            if (auto refOpt = m_ws->repo().attachManagedFile(
                    tcOpt->projectPath, ex.id, localPath, tr("Step %1 evidence").arg(i + 1))) {
                sr.attachments.append(*refOpt);
                ex.attachments.append(*refOpt);
            }
        }
        ex.stepResults.append(sr);
    }

    ex.overallStatus = !forcedOverallStatus.isEmpty() ? forcedOverallStatus : computed;

    if (!m_ws->saveTestExecution(tcOpt->projectPath, ex)) {
        return;
    }

    m_lastSavedExecutionId = ex.id;
    m_dirty = false;
    updateStepProgressAndSummary();
    updateTitle();
    m_statusLabel->setText(tr("Saved %1 (%2)").arg(ex.id, ex.overallStatus));
    emit executionRecorded(ex.id, m_testCaseId, ex.overallStatus);
}

void TestRunnerDock::attachEvidenceToLastExecution() {
    if (!m_ws || m_testCaseId.isEmpty()) return;
    const QString file = QFileDialog::getOpenFileName(this, tr("Attach Final Execution Evidence"));
    if (file.isEmpty()) return;
    const QString targetId = m_lastSavedExecutionId.isEmpty() ? m_testCaseId : m_lastSavedExecutionId;
    m_ws->attachFileToArtifact(targetId, file, true);
    m_statusLabel->setText(tr("Attached to %1").arg(targetId));
}

void TestRunnerDock::reportDefectFromFailure() {
    if (!m_ws || m_testCaseId.isEmpty()) return;
    const auto tcOpt = m_ws->findTestCaseById(m_testCaseId);
    if (!tcOpt) return;

    QStringList failedSteps;
    for (int i = 0; i < m_stepsTable->rowCount(); ++i) {
        if (rowVerdict(i) == QLatin1String("Fail")) {
            const QString act = m_stepsTable->item(i, kColAction) ? m_stepsTable->item(i, kColAction)->text() : QString();
            const QString obs = m_stepsTable->item(i, kColActual) ? m_stepsTable->item(i, kColActual)->text() : QString();
            const QString meas = m_stepsTable->item(i, kColMeasured) ? m_stepsTable->item(i, kColMeasured)->text() : QString();
            const QString cmt = m_stepsTable->item(i, kColComment) ? m_stepsTable->item(i, kColComment)->text() : QString();
            QString line = tr("- Step %1: %2 (Actual: %3 | Measured: %4)")
                               .arg(i + 1).arg(act, obs.isEmpty() ? tr("—") : obs, meas.isEmpty() ? tr("—") : meas);
            if (!cmt.trimmed().isEmpty()) {
                line += tr(" — Comment: %1").arg(cmt.trimmed());
            }
            failedSteps.append(line);
        }
    }

    WorkItem defect;
    const QString prefix = projectPrefixFor(m_ws, tcOpt->projectPath);
    defect.id = m_ws->repo().nextArtifactId(tcOpt->projectPath, prefix, QStringLiteral("DEF"), QStringLiteral("tasks"));
    defect.workItemType = QStringLiteral("Defect");
    defect.summary = tr("Test Failure: %1 — %2").arg(tcOpt->id, tcOpt->title);
    defect.priority = QStringLiteral("P2-High");
    defect.severity = QStringLiteral("Critical");
    defect.foundIn = m_buildId;
    defect.environment = m_envEdit->text().trimmed();
    QString desc = tr("Test Case: %1\nUnit: %2").arg(tcOpt->id, m_serialEdit->text().trimmed());
    if (!failedSteps.isEmpty()) {
        desc += tr("\n\nFailed Steps:\n%1").arg(failedSteps.join(QLatin1Char('\n')));
    }
    if (!m_notesEdit->toPlainText().trimmed().isEmpty()) {
        desc += tr("\n\nFinal Comment:\n%1").arg(m_notesEdit->toPlainText().trimmed());
    }
    defect.description = desc;
    m_ws->saveWorkItem(tcOpt->projectPath, defect);
    m_ws->addLink(defect.id, tcOpt->id, QStringLiteral("relates_to"));
    emit requestOpenNewArtifactEditor(defect.id);
}

} // namespace plm
