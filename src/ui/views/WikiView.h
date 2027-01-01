#pragma once

#include "core/model/WikiPage.h"

#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTextBrowser;
class QTreeWidget;

namespace plm {

class WorkspaceService;

class WikiView : public QWidget {
    Q_OBJECT

public:
    explicit WikiView(WorkspaceService* workspace, QWidget* parent = nullptr);

    void setProject(const QString& projectRelPath);
    void refresh();
    void scheduleRefresh();
    void selectPageByIdOrPath(const QString& idOrPath);
    bool isDirty() const { return m_dirty; }
    bool confirmDiscardChanges();
    QString currentPageTitle() const { return m_currentPageTitle; }
    QString currentPageMarkdown() const;
    QString currentPageArtifactId() const;

    // OutlineDock bridge APIs
    void promptNewPageFromOutline();
    void editPageFromOutline(const QString& relPath);
    void deletePageFromOutline(const QString& relPath);

public slots:
    void scrollToHeading(int lineNumber, const QString& anchor);

signals:
    void navigateToArtifact(const QString& artifactId);
    void dirtyChanged(bool dirty);
    void currentPageChanged(const QString& title, const QString& markdown);

private:
    void setDirty(bool dirty);
    void openPageReadMode(const QString& relPath);
    void enterEditMode();
    bool saveAndExitEditMode();
    void cancelEditMode();
    void promptNewPage(const QString& folderPrefix = {});
    void deletePage(const QString& relPath);
    void renderMarkdownToBrowser(const QString& markdown);
    void highlightPageInTree(const QString& relPath);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QList<WikiPage> m_pages;
    QString m_currentRelPath;
    QString m_currentPageTitle;
    bool m_isEditing = false;
    bool m_dirty = false;
    bool m_loading = false;
    bool m_refreshPending = false;

    QTreeWidget* m_pageTree = nullptr;
    QLabel* m_pageTitleLabel = nullptr;
    QPushButton* m_btnEdit = nullptr;
    QPushButton* m_btnSave = nullptr;
    QPushButton* m_btnCancel = nullptr;
    QStackedWidget* m_contentStack = nullptr;
    QTextBrowser* m_reader = nullptr;
    QPlainTextEdit* m_editor = nullptr;
};

} // namespace plm
