#include "ui/docks/ArtifactEditorDock.h"
#include "ui/common/AppSettings.h"
#include "ui/docks/WorkbenchDockTitleBar.h"
#include "ui/editors/ArtifactEditorWidget.h"

#include <QCloseEvent>
#include <QEvent>
#include <QIcon>

namespace plm {

ArtifactEditorDock::ArtifactEditorDock(WorkspaceService* workspace,
                                       const QString& artifactId,
                                       QWidget* parent)
    : QDockWidget(artifactId, parent),
      m_artifactId(artifactId) {
    setObjectName(QStringLiteral("ArtifactEditorDock_%1").arg(artifactId));
    installWorkbenchDockTitleBar(this, Qt::LeftDockWidgetArea);
    setMinimumSize(240, 160);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_editor = new ArtifactEditorWidget(workspace, artifactId, true, this);
    setWidget(m_editor);
    updateTitle();

    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible && !m_forceClosing && !m_closedNotified) {
            emit activated(m_artifactId);
        }
    });
    connect(this, &QDockWidget::topLevelChanged, this, [this](bool) {
        updateTitle();
    });
}

void ArtifactEditorDock::updateTitle() {
    if (!m_editor) {
        setWindowTitle(m_artifactId);
        return;
    }
    QString title = m_editor->tabTitle();
    if (m_editor->isDirty()) {
        title.prepend(QStringLiteral("● "));
    }
    // When docked, QMainWindowTabBar & QDockWidget titlebar interpret '&' as a mnemonic
    // (causing underline artifacts AND premature QFontMetrics::elidedText clipping in Windows style).
    // Escape '&' -> '&&' while docked; keep literal '&' when floating for the OS window titlebar.
    if (!isFloating()) {
        title.replace(QLatin1Char('&'), QStringLiteral("&&"));
    }
    setWindowTitle(title);
    setWindowIcon(AppSettings::editorTabShowIcon() ? m_editor->tabIcon() : QIcon());
    setToolTip(m_editor->tabToolTip());
}

void ArtifactEditorDock::forceClose() {
    m_forceClosing = true;
    close();
    if (!m_closedNotified) {
        m_closedNotified = true;
        emit aboutToClose(m_artifactId);
    }
}

void ArtifactEditorDock::closeEvent(QCloseEvent* event) {
    if (!m_forceClosing && m_editor && !m_editor->confirmDiscardChanges()) {
        event->ignore();
        return;
    }
    if (!m_closedNotified) {
        m_closedNotified = true;
        emit aboutToClose(m_artifactId);
    }
    QDockWidget::closeEvent(event);
}

bool ArtifactEditorDock::event(QEvent* event) {
    if (event && !m_forceClosing && !m_closedNotified) {
        const auto t = event->type();
        if (t == QEvent::WindowActivate || t == QEvent::FocusIn) {
            emit activated(m_artifactId);
        }
    }
    return QDockWidget::event(event);
}

} // namespace plm
