#include "ui/views/WikiView.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/IconProvider.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace plm {

WikiView::WikiView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);

    auto* split = new QSplitter(Qt::Horizontal, this);

    // Left: Hierarchical Page Tree (Right-click for New Page / Delete)
    m_pageTree = new QTreeWidget(split);
    m_pageTree->setMinimumWidth(220);
    m_pageTree->setHeaderLabels({tr("Documentation Pages")});
    m_pageTree->setContextMenuPolicy(Qt::CustomContextMenu);
    split->addWidget(m_pageTree);

    // Right: Read-First Content Area (Page Reader by default, Edit button on demand!)
    auto* rightW = new QWidget(split);
    auto* rightLay = new QVBoxLayout(rightW);
    rightLay->setContentsMargins(8, 0, 0, 0);

    auto* headerRow = new QHBoxLayout();
    m_pageTitleLabel = new QLabel(tr("Select a documentation page"), rightW);
    QFont tf = m_pageTitleLabel->font();
    tf.setPointSize(tf.pointSize() + 2);
    tf.setBold(true);
    m_pageTitleLabel->setFont(tf);

    auto* btnNewPage = new QPushButton(tr("+ New Page"), rightW);
    m_btnEdit = new QPushButton(tr("Edit Page"), rightW);
    m_btnSave = new QPushButton(tr("Save"), rightW);
    m_btnCancel = new QPushButton(tr("Cancel"), rightW);
    m_btnSave->setVisible(false);
    m_btnCancel->setVisible(false);

    headerRow->addWidget(m_pageTitleLabel, 1);
    headerRow->addWidget(btnNewPage);
    headerRow->addWidget(m_btnEdit);
    headerRow->addWidget(m_btnSave);
    headerRow->addWidget(m_btnCancel);
    rightLay->addLayout(headerRow);

    m_contentStack = new QStackedWidget(rightW);

    // Mode 0: Clean Read-First View
    m_reader = new QTextBrowser(m_contentStack);
    m_reader->setOpenLinks(false);
    m_contentStack->addWidget(m_reader);

    // Mode 1: Focused Markdown Editor (only shown when user clicks Edit Page)
    m_editor = new QPlainTextEdit(m_contentStack);
    m_editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_editor->setPlaceholderText(tr("# Page Title\n\nWrite Markdown documentation. Use [[ARTIFACT-ID]] for clickable traceability links."));
    m_contentStack->addWidget(m_editor);

    rightLay->addWidget(m_contentStack, 1);
    split->addWidget(rightW);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 4);
    root->addWidget(split, 1);

    connect(btnNewPage, &QPushButton::clicked, this, [this]() { promptNewPage(); });
    connect(m_btnEdit, &QPushButton::clicked, this, &WikiView::enterEditMode);
    connect(m_btnSave, &QPushButton::clicked, this, &WikiView::saveAndExitEditMode);
    connect(m_btnCancel, &QPushButton::clicked, this, &WikiView::cancelEditMode);

    connect(m_pageTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString rel = item->data(0, Qt::UserRole).toString();
        if (!rel.isEmpty()) openPageReadMode(rel);
    });

    connect(m_pageTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = m_pageTree->itemAt(pos);
        const QString rel = item ? item->data(0, Qt::UserRole).toString() : QString();
        const QString folder = item ? item->data(0, Qt::UserRole + 1).toString() : QString();
        QMenu menu(this);
        menu.addAction(tr("New Page..."), this, [this, folder]() { promptNewPage(folder); });
        if (!rel.isEmpty()) {
            menu.addAction(tr("Edit Page"), this, [this, rel]() {
                openPageReadMode(rel);
                enterEditMode();
            });
            menu.addSeparator();
            menu.addAction(tr("Delete Page"), this, [this, rel]() { deletePage(rel); });
        }
        menu.exec(m_pageTree->viewport()->mapToGlobal(pos));
    });

    connect(m_reader, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (url.scheme() == QLatin1String("plm")) {
            const QString id = url.host().isEmpty() ? url.path().mid(1) : url.host();
            if (!id.isEmpty()) emit navigateToArtifact(id);
        }
    });
}

void WikiView::setProject(const QString& projectRelPath) {
    m_projectPath = projectRelPath;
    m_currentRelPath.clear();
    refresh();
}

void WikiView::refresh() {
    if (!m_ws || !m_ws->isOpen()) return;
    m_pages = m_ws->repo().loadWikiPages(m_projectPath);

    m_pageTree->clear();
    QMap<QString, QTreeWidgetItem*> folderNodes;

    for (const auto& p : m_pages) {
        const QStringList parts = p.relativePath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QTreeWidgetItem* parent = nullptr;
        QString accum;
        for (int i = 0; i < parts.size() - 1; ++i) {
            accum = accum.isEmpty() ? parts[i] : (accum + QLatin1Char('/') + parts[i]);
            if (!folderNodes.contains(accum)) {
                auto* fNode = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_pageTree);
                fNode->setText(0, parts[i]);
                fNode->setIcon(0, IconProvider::project());
                fNode->setData(0, Qt::UserRole + 1, accum);
                folderNodes.insert(accum, fNode);
            }
            parent = folderNodes.value(accum);
        }
        auto* pNode = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_pageTree);
        pNode->setText(0, p.title);
        pNode->setIcon(0, IconProvider::wikiPage());
        pNode->setData(0, Qt::UserRole, p.relativePath);
        pNode->setData(0, Qt::UserRole + 1, accum);
    }
    m_pageTree->expandAll();

    if (!m_pages.isEmpty()) {
        if (m_currentRelPath.isEmpty()) m_currentRelPath = m_pages.first().relativePath;
        openPageReadMode(m_currentRelPath);
    } else {
        m_pageTitleLabel->setText(tr("No documentation pages yet"));
        m_reader->setMarkdown(tr("Right-click the sidebar or click **+ New Page** to create your first project documentation page."));
        m_contentStack->setCurrentIndex(0);
    }
}

void WikiView::openPageReadMode(const QString& relPath) {
    m_currentRelPath = relPath;
    for (const auto& p : m_pages) {
        if (p.relativePath == relPath) {
            m_pageTitleLabel->setText(QStringLiteral("%1  (%2)").arg(p.title, p.relativePath));
            m_editor->setPlainText(p.content);
            renderMarkdownToBrowser(p.content);
            break;
        }
    }
    m_contentStack->setCurrentIndex(0);
    m_btnEdit->setVisible(true);
    m_btnSave->setVisible(false);
    m_btnCancel->setVisible(false);
}

void WikiView::enterEditMode() {
    if (m_currentRelPath.isEmpty()) return;
    m_contentStack->setCurrentIndex(1);
    m_btnEdit->setVisible(false);
    m_btnSave->setVisible(true);
    m_btnCancel->setVisible(true);
    m_editor->setFocus();
}

void WikiView::saveAndExitEditMode() {
    if (!m_ws || m_currentRelPath.isEmpty()) return;
    WikiPage p;
    p.relativePath = m_currentRelPath;
    p.content = m_editor->toPlainText();
    m_ws->saveWikiPage(m_projectPath, p);
    refresh();
}

void WikiView::cancelEditMode() {
    openPageReadMode(m_currentRelPath);
}

void WikiView::renderMarkdownToBrowser(const QString& markdown) {
    QString md = markdown;
    static const QRegularExpression rx(QStringLiteral(R"(\[\[([A-Za-z0-9_-]+)\]\])"));
    md.replace(rx, QStringLiteral("[`\\1`](plm:///\\1)"));
    m_reader->setMarkdown(md);
}

void WikiView::promptNewPage(const QString& folderPrefix) {
    if (!m_ws || !m_ws->isOpen()) return;
    const QString suggestion = folderPrefix.isEmpty()
        ? QStringLiteral("architecture/overview.md")
        : QStringLiteral("%1/new-page.md").arg(folderPrefix);
    QString rel = QInputDialog::getText(this, tr("New Documentation Page"),
                                        tr("Relative path (e.g., architecture/power.md):"),
                                        QLineEdit::Normal, suggestion).trimmed();
    if (rel.isEmpty()) return;
    if (!rel.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) rel += QStringLiteral(".md");

    WikiPage p;
    p.relativePath = rel;
    p.content = QStringLiteral("# %1\n\n").arg(rel);
    m_ws->saveWikiPage(m_projectPath, p);
    m_currentRelPath = rel;
    refresh();
    enterEditMode();
}

void WikiView::deletePage(const QString& relPath) {
    if (!m_ws || relPath.isEmpty()) return;
    if (QMessageBox::question(this, tr("Delete Page"), tr("Delete wiki/%1?").arg(relPath)) != QMessageBox::Yes) return;
    m_ws->deleteWikiPage(m_projectPath, relPath);
    m_currentRelPath.clear();
    refresh();
}

} // namespace plm
