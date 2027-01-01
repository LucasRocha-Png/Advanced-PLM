#pragma once

#include <QDockWidget>
#include <QSize>
#include <QString>

class QCloseEvent;
class QEvent;

namespace plm {

class ArtifactEditorWidget;
class WorkspaceService;

class ArtifactEditorDock : public QDockWidget {
    Q_OBJECT

public:
    explicit ArtifactEditorDock(WorkspaceService* workspace,
                                const QString& artifactId,
                                QWidget* parent = nullptr);

    QString artifactId() const { return m_artifactId; }
    ArtifactEditorWidget* editor() const { return m_editor; }

    void updateTitle();
    void forceClose();

    QSize minimumSizeHint() const override { return QSize(240, 160); }
    QSize sizeHint() const override { return QSize(860, 560); }

signals:
    void aboutToClose(const QString& artifactId);
    void activated(const QString& artifactId);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool event(QEvent* event) override;

private:
    QString m_artifactId;
    ArtifactEditorWidget* m_editor = nullptr;
    bool m_forceClosing = false;
    bool m_closedNotified = false;
};

} // namespace plm
