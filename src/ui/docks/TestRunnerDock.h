#pragma once

#include <QDockWidget>
#include <QMap>
#include <QSize>
#include <QString>
#include <QStringList>

class QCloseEvent;
class QEvent;
class QGroupBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTextEdit;

namespace plm {

class WorkspaceService;

class TestRunnerDock : public QDockWidget {
    Q_OBJECT

public:
    explicit TestRunnerDock(WorkspaceService* workspace,
                            const QString& testCaseId,
                            const QString& planId = {},
                            const QString& buildId = {},
                            const QStringList& queueCaseIds = {},
                            QWidget* parent = nullptr);

    QString testCaseId() const { return m_testCaseId; }
    QString planId() const { return m_planId; }
    QString buildId() const { return m_buildId; }
    bool isDirty() const { return m_dirty; }
    int currentStepRow() const { return m_currentStepRow; }

    bool confirmDiscardChanges();
    void updateTitle();
    void forceClose();

    void loadTestCase(const QString& testCaseId,
                      const QString& planId,
                      const QString& buildId,
                      const QStringList& queueCaseIds = {});
    void attachEvidenceFileToStep(int row, const QString& filePath);
    void recordExecutionWithStatus(const QString& forcedOverallStatus = {});

    QSize minimumSizeHint() const override { return QSize(280, 240); }
    QSize sizeHint() const override { return QSize(860, 660); }

signals:
    void aboutToClose(const QString& testCaseId);
    void activated(const QString& testCaseId);
    void testCaseChanged(const QString& oldTestCaseId, const QString& newTestCaseId);
    void executionRecorded(const QString& executionId,
                           const QString& testCaseId,
                           const QString& overallStatus);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenNewArtifactEditor(const QString& artifactId);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool event(QEvent* event) override;

private:
    void markDirty();
    void selectStepRow(int row);
    void syncActiveStepPanel();
    void applyVerdictToCurrentStep(const QString& verdict, bool autoAdvance);
    void setRowVerdict(int row, const QString& verdict);
    QString rowVerdict(int row) const;
    void refreshStepEvidenceCell(int row);
    void promptAttachStepEvidence();
    void clearCurrentStepEvidence();
    void resetAllSteps();
    void updateStepProgressAndSummary();
    QString computeOverallVerdict(int* outVerified = nullptr, int* outTotal = nullptr) const;
    void updateNextCaseButton();
    void advanceToNextCase();
    void attachEvidenceToLastExecution();
    void reportDefectFromFailure();

    WorkspaceService* m_ws = nullptr;
    QString m_testCaseId;
    QString m_testCaseTitle;
    QString m_planId;
    QString m_buildId;
    QStringList m_queueCaseIds;
    QString m_lastSavedExecutionId;

    // Pending local file paths attached per step row before execution is saved
    QMap<int, QStringList> m_stepEvidencePaths;

    int m_currentStepRow = -1;
    bool m_loading = false;
    bool m_syncingStep = false;
    bool m_dirty = false;
    bool m_forceClosing = false;
    bool m_closedNotified = false;

    QLabel* m_titleLabel = nullptr;
    QPushButton* m_btnOpenEditor = nullptr;
    QPushButton* m_btnSeparateWindow = nullptr;
    QLabel* m_contextLabel = nullptr;

    QLineEdit* m_serialEdit = nullptr;
    QLineEdit* m_testerEdit = nullptr;
    QLineEdit* m_envEdit = nullptr;
    QSpinBox* m_durationSpin = nullptr;

    QProgressBar* m_stepProgressBar = nullptr;
    QLabel* m_overallSummaryLabel = nullptr;
    QPushButton* m_btnResetSteps = nullptr;

    QTableWidget* m_stepsTable = nullptr;

    // Focused Active Step Verification Box (IBM ELM / ETM step-by-step style)
    QGroupBox* m_activeStepBox = nullptr;
    QLabel* m_stepActionLabel = nullptr;
    QLabel* m_stepExpectedLabel = nullptr;
    QLineEdit* m_stepActualEdit = nullptr;
    QLineEdit* m_stepMeasuredEdit = nullptr;
    QLineEdit* m_stepCommentEdit = nullptr;
    QLabel* m_stepEvidenceLabel = nullptr;
    QPushButton* m_btnAttachStepEvidence = nullptr;
    QPushButton* m_btnClearStepEvidence = nullptr;
    QPushButton* m_btnPrevStep = nullptr;
    QPushButton* m_btnPassStep = nullptr;
    QPushButton* m_btnFailStep = nullptr;
    QPushButton* m_btnBlockStep = nullptr;
    QPushButton* m_btnClearStep = nullptr;
    QPushButton* m_btnNextStep = nullptr;

    QTextEdit* m_notesEdit = nullptr;
    QPushButton* m_btnSaveExecution = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_btnNextCase = nullptr;
};

} // namespace plm
