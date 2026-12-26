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

signals:
    void navigateToArtifact(const QString& artifactId);

private:
    void openPageReadMode(const QString& relPath);
    void enterEditMode();
    void saveAndExitEditMode();
    void cancelEditMode();
    void promptNewPage(const QString& folderPrefix = {});
    void deletePage(const QString& relPath);
    void renderMarkdownToBrowser(const QString& markdown);

    WorkspaceService* m_ws = nullptr;
    QString m_projectPath;
    QList<WikiPage> m_pages;
    QString m_currentRelPath;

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
