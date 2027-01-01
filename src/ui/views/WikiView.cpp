#include "ui/views/WikiView.h"
#include "core/service/WikiService.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/ArtifactContextMenuEngine.h"
#include "ui/common/IconProvider.h"
#include "ui/common/LayoutPersistence.h"
#include "ui/common/ModuleToolbarHelper.h"

#include <QDir>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QMap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace plm {

WikiView::WikiView(WorkspaceService* workspace, QWidget* parent)
    : QWidget(parent),
      m_ws(workspace) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 1. Unified Edge-to-Edge Primary Module Command Bar
    auto bar = createModuleCommandBar(this, QStringLiteral("ModuleToolbarFrame"), false);
    auto* btnNewPage = new QPushButton(IconProvider::add(), tr("New Page"), bar.rowWidget);
    btnNewPage->setObjectName(QStringLiteral("WikiNewPageBtn"));
    styleToolbarButton(btnNewPage);

    m_btnEdit = new QPushButton(IconProvider::editPage(), tr("Edit Page"), bar.rowWidget);
    m_btnEdit->setObjectName(QStringLiteral("WikiEditBtn"));
    styleToolbarButton(m_btnEdit);

    m_btnSave = new QPushButton(IconProvider::save(), tr("Save"), bar.rowWidget);
    m_btnSave->setObjectName(QStringLiteral("WikiSaveBtn"));
    styleToolbarButton(m_btnSave);

    m_btnCancel = new QPushButton(IconProvider::del(), tr("Cancel"), bar.rowWidget);
    m_btnCancel->setObjectName(QStringLiteral("WikiCancelBtn"));
    styleToolbarButton(m_btnCancel);

    m_btnEdit->setVisible(false);
    m_btnSave->setVisible(false);
    m_btnCancel->setVisible(false);

    bar.rowLayout->addWidget(btnNewPage);
    bar.rowLayout->addWidget(makeToolbarSeparator(bar.rowWidget));
    bar.rowLayout->addWidget(m_btnEdit);
    bar.rowLayout->addWidget(m_btnSave);
    bar.rowLayout->addWidget(m_btnCancel);
    bar.rowLayout->addStretch(1);
    finalizeModuleCommandBar(bar);
    root->addWidget(bar.container);

    // 2. Main Content Area
    auto* contentLay = new QVBoxLayout();
    contentLay->setContentsMargins(kModuleContentMargin, kModuleContentMargin,
                                   kModuleContentMargin, kModuleContentMargin);
    contentLay->setSpacing(6);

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
    rightLay->setSpacing(6);

    m_pageTitleLabel = new QLabel(tr("Select a documentation page"), rightW);
    QFont tf = m_pageTitleLabel->font();
    tf.setPointSize(tf.pointSize() + 2);
    tf.setBold(true);
    m_pageTitleLabel->setFont(tf);
    m_pageTitleLabel->setForegroundRole(QPalette::WindowText);
    rightLay->addWidget(m_pageTitleLabel);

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
    bindPersistentSplitter(split, QStringLiteral("wiki_main"));
    contentLay->addWidget(split, 1);
    root->addLayout(contentLay, 1);

    connect(btnNewPage, &QPushButton::clicked, this, [this]() { promptNewPage(); });
    connect(m_btnEdit, &QPushButton::clicked, this, &WikiView::enterEditMode);
    connect(m_btnSave, &QPushButton::clicked, this, [this]() { saveAndExitEditMode(); });
    connect(m_btnCancel, &QPushButton::clicked, this, &WikiView::cancelEditMode);

    connect(m_editor, &QPlainTextEdit::textChanged, this, [this]() {
        if (!m_loading && m_isEditing) {
            setDirty(true);
            emit currentPageChanged(m_currentPageTitle, m_editor->toPlainText());
        }
    });

    auto* saveShortcut = new QShortcut(QKeySequence::Save, this);
    saveShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(saveShortcut, &QShortcut::activated, this, [this]() {
        if (m_isEditing) {
            saveAndExitEditMode();
        }
    });

    connect(m_pageTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString rel = item->data(0, Qt::UserRole).toString();
        if (rel.isEmpty() || rel == m_currentRelPath) return;
        if (!confirmDiscardChanges()) {
            highlightPageInTree(m_currentRelPath);
            return;
        }
        openPageReadMode(rel);
    });

    connect(m_pageTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = m_pageTree->itemAt(pos);
        const QString rel = item ? item->data(0, Qt::UserRole).toString() : QString();
        const QString folder = item ? item->data(0, Qt::UserRole + 1).toString() : QString();

        ArtifactMenuRequest req;
        req.ws = m_ws;
        req.parent = m_pageTree;
        req.globalPos = m_pageTree->viewport()->mapToGlobal(pos);
        req.source = ArtifactMenuSource::WikiModule;

        if (!rel.isEmpty()) {
            const QString cleanRel = QDir::cleanPath(rel);
            const QString localId = QStringLiteral("WIKI:%1").arg(cleanRel);
            req.artifactId = m_projectPath.isEmpty()
                ? localId
                : QStringLiteral("%1/%2").arg(m_projectPath, localId);
            req.fallbackTitle = item->text(0);
            req.onOpen = [this, rel](const QString&) {
                if (rel != m_currentRelPath && !confirmDiscardChanges()) return;
                openPageReadMode(rel);
                highlightPageInTree(rel);
            };
            req.primaryActions.append({
                QStringLiteral("wiki.editPage"),
                tr("Edit Page"),
                IconProvider::editPage(),
                [this, rel]() {
                    if (rel != m_currentRelPath && !confirmDiscardChanges()) return;
                    openPageReadMode(rel);
                    highlightPageInTree(rel);
                    enterEditMode();
                },
                true, false, false, false, false
            });
            req.primaryActions.append({
                QStringLiteral("wiki.newPage"),
                tr("New Page..."),
                IconProvider::add(),
                [this, folder]() { promptNewPage(folder); },
                true, false, false, false, false
            });
            req.onDelete = [this, rel](const QString&) { deletePage(rel); };
            req.onMutated = [this](const QString&) { scheduleRefresh(); };
        } else {
            req.primaryActions.append({
                QStringLiteral("wiki.newPage"),
                tr("New Page..."),
                IconProvider::add(),
                [this, folder]() { promptNewPage(folder); },
                true, false, false, false, false
            });
        }

        ArtifactContextMenuEngine::execMenu(req);
    });

    connect(m_reader, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (url.scheme() == QLatin1String("plm")) {
            const QString id = url.host().isEmpty() ? url.path().mid(1) : url.host();
            if (!id.isEmpty()) emit navigateToArtifact(id);
        }
    });
}

void WikiView::setDirty(bool dirty) {
    if (m_dirty == dirty) return;
    m_dirty = dirty;
    emit dirtyChanged(m_dirty);
}

bool WikiView::confirmDiscardChanges() {
    if (!m_dirty) return true;
    const auto ans = QMessageBox::question(
        this,
        tr("Unsaved Wiki Changes"),
        tr("The page '%1' has unsaved changes. Do you want to save them before continuing?").arg(m_currentRelPath),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (ans == QMessageBox::Save) {
        return saveAndExitEditMode();
    }
    if (ans == QMessageBox::Discard) {
        setDirty(false);
        m_isEditing = false;
        return true;
    }
    return false;
}

void WikiView::setProject(const QString& projectRelPath) {
    if (m_projectPath == projectRelPath && m_isEditing) {
        return;
    }
    if (m_dirty && m_projectPath != projectRelPath && !confirmDiscardChanges()) {
        return;
    }
    m_projectPath = projectRelPath;
    m_currentRelPath.clear();
    m_isEditing = false;
    setDirty(false);
    refresh();
}

void WikiView::scheduleRefresh() {
    if (m_refreshPending) return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshPending) refresh();
    });
}

void WikiView::selectPageByIdOrPath(const QString& idOrPath) {
    if (idOrPath.trimmed().isEmpty()) return;
    QString candidate = idOrPath.trimmed();
    const int wikiIdx = candidate.indexOf(QStringLiteral("WIKI:"));
    QString stripped = (wikiIdx >= 0) ? candidate.mid(wikiIdx + 5) : candidate;
    stripped = QDir::cleanPath(stripped);

    QString matchedRel;
    for (const auto& p : m_pages) {
        const QString cleanRel = QDir::cleanPath(p.relativePath);
        if (cleanRel == stripped || p.relativePath == candidate || p.id == candidate) {
            matchedRel = p.relativePath;
            break;
        }
    }
    if (matchedRel.isEmpty()) return;
    if (matchedRel != m_currentRelPath && !confirmDiscardChanges()) {
        return;
    }
    openPageReadMode(matchedRel);
    highlightPageInTree(matchedRel);
}

void WikiView::highlightPageInTree(const QString& relPath) {
    if (!m_pageTree || relPath.isEmpty()) return;
    auto walk = [&](const auto& self, QTreeWidgetItem* item) -> QTreeWidgetItem* {
        if (!item) return nullptr;
        if (item->data(0, Qt::UserRole).toString() == relPath) return item;
        for (int i = 0; i < item->childCount(); ++i) {
            if (auto* found = self(self, item->child(i))) return found;
        }
        return nullptr;
    };
    for (int i = 0; i < m_pageTree->topLevelItemCount(); ++i) {
        if (auto* found = walk(walk, m_pageTree->topLevelItem(i))) {
            const QSignalBlocker blocker(m_pageTree);
            m_pageTree->setCurrentItem(found);
            m_pageTree->scrollToItem(found);
            return;
        }
    }
}

void WikiView::refresh() {
    m_refreshPending = false;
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
        bool currentExists = false;
        for (const auto& p : m_pages) {
            if (p.relativePath == m_currentRelPath) {
                currentExists = true;
                break;
            }
        }
        if (!currentExists) {
            m_currentRelPath = m_pages.first().relativePath;
            m_isEditing = false;
            setDirty(false);
        }
        if (!m_isEditing) {
            openPageReadMode(m_currentRelPath);
        }
        highlightPageInTree(m_currentRelPath);
    } else {
        m_currentRelPath.clear();
        m_currentPageTitle.clear();
        m_isEditing = false;
        setDirty(false);
        m_pageTitleLabel->setText(tr("No documentation pages yet"));
        m_editor->clear();
        m_reader->setMarkdown(tr("Right-click the sidebar or click **New Page** to create your first project documentation page."));
        m_contentStack->setCurrentIndex(0);
        m_btnEdit->setVisible(false);
        m_btnSave->setVisible(false);
        m_btnCancel->setVisible(false);
        emit currentPageChanged(QString(), QString());
    }
}

QString WikiView::currentPageMarkdown() const {
    return m_editor ? m_editor->toPlainText() : QString();
}

QString WikiView::currentPageArtifactId() const {
    if (m_currentRelPath.isEmpty()) return {};
    const QString rel = QDir::cleanPath(m_currentRelPath);
    const QString localId = QStringLiteral("WIKI:%1").arg(rel);
    return m_projectPath.isEmpty() ? localId : QStringLiteral("%1/%2").arg(m_projectPath, localId);
}

void WikiView::scrollToHeading(int lineNumber, const QString& anchor) {
    if (m_isEditing && m_editor && m_contentStack && m_contentStack->currentIndex() == 1) {
        const int blockIdx = std::max(0, lineNumber - 1);
        QTextBlock blk = m_editor->document()->findBlockByNumber(blockIdx);
        if (blk.isValid()) {
            QTextCursor cursor(blk);
            m_editor->setTextCursor(cursor);
            m_editor->centerCursor();
            m_editor->setFocus();
        }
        return;
    }

    if (!m_reader) return;
    QString headingTitle;
    if (m_editor) {
        const auto headings = WikiService::extractHeadings(m_editor->toPlainText());
        for (const auto& h : headings) {
            if ((lineNumber > 0 && h.lineNumber == lineNumber) ||
                (!anchor.isEmpty() && h.anchor == anchor)) {
                headingTitle = h.title;
                break;
            }
        }
    }
    if (!headingTitle.isEmpty()) {
        QTextCursor cur = m_reader->textCursor();
        cur.movePosition(QTextCursor::Start);
        m_reader->setTextCursor(cur);
        if (m_reader->find(headingTitle)) {
            m_reader->ensureCursorVisible();
            return;
        }
    }
    if (!anchor.isEmpty()) {
        m_reader->scrollToAnchor(anchor);
    }
}

void WikiView::openPageReadMode(const QString& relPath) {
    m_loading = true;
    m_currentRelPath = relPath;
    m_currentPageTitle.clear();
    m_isEditing = false;
    bool matched = false;
    QString loadedContent;
    for (const auto& p : m_pages) {
        if (p.relativePath == relPath) {
            m_currentPageTitle = p.title;
            loadedContent = p.content;
            m_pageTitleLabel->setText(QStringLiteral("%1  (%2)").arg(p.title, p.relativePath));
            m_editor->setPlainText(p.content);
            renderMarkdownToBrowser(p.content);
            matched = true;
            break;
        }
    }
    m_loading = false;
    setDirty(false);
    m_contentStack->setCurrentIndex(0);
    m_btnEdit->setVisible(matched && !m_pages.isEmpty());
    m_btnSave->setVisible(false);
    m_btnCancel->setVisible(false);
    emit currentPageChanged(m_currentPageTitle, loadedContent);
}

void WikiView::enterEditMode() {
    if (m_currentRelPath.isEmpty() || m_pages.isEmpty()) return;
    m_isEditing = true;
    setDirty(false);
    m_contentStack->setCurrentIndex(1);
    m_btnEdit->setVisible(false);
    m_btnSave->setVisible(true);
    m_btnCancel->setVisible(true);
    m_editor->setFocus();
}

bool WikiView::saveAndExitEditMode() {
    if (!m_ws || m_currentRelPath.isEmpty()) return false;
    WikiPage p;
    p.relativePath = m_currentRelPath;
    p.content = m_editor->toPlainText();
    if (!m_ws->saveWikiPage(m_projectPath, p)) {
        QMessageBox::warning(this, tr("Save Failed"),
                             tr("Failed to save wiki/%1 to disk.").arg(m_currentRelPath));
        return false;
    }
    m_isEditing = false;
    setDirty(false);
    refresh();
    return true;
}

void WikiView::cancelEditMode() {
    if (m_dirty) {
        const auto ans = QMessageBox::question(
            this,
            tr("Discard Unsaved Changes"),
            tr("Discard unsaved changes to '%1'?").arg(m_currentRelPath),
            QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Cancel);
        if (ans != QMessageBox::Discard) return;
    }
    openPageReadMode(m_currentRelPath);
}

void WikiView::renderMarkdownToBrowser(const QString& markdown) {
    QString md = markdown;
    static const QRegularExpression rx(QStringLiteral(R"(\[\[([A-Za-z0-9_-]+)\]\])"));
    md.replace(rx, QStringLiteral("[`\\1`](plm:///\\1)"));
    m_reader->setMarkdown(md);
}

void WikiView::promptNewPageFromOutline() {
    promptNewPage();
}

void WikiView::editPageFromOutline(const QString& relPath) {
    if (relPath.trimmed().isEmpty()) return;
    selectPageByIdOrPath(relPath);
    if (!m_currentRelPath.isEmpty()) {
        enterEditMode();
    }
}

void WikiView::deletePageFromOutline(const QString& relPath) {
    deletePage(relPath);
}

void WikiView::promptNewPage(const QString& folderPrefix) {
    if (!m_ws || !m_ws->isOpen()) return;
    if (!confirmDiscardChanges()) return;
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
    if (!m_ws->saveWikiPage(m_projectPath, p)) {
        QMessageBox::warning(this, tr("Create Page Failed"),
                             tr("Failed to create wiki/%1 on disk.").arg(rel));
        return;
    }
    m_currentRelPath = rel;
    refresh();
    enterEditMode();
}

void WikiView::deletePage(const QString& relPath) {
    if (!m_ws || relPath.isEmpty()) return;
    if (relPath != m_currentRelPath && !confirmDiscardChanges()) return;
    if (QMessageBox::question(this, tr("Delete Page"), tr("Delete wiki/%1?").arg(relPath)) != QMessageBox::Yes) return;
    m_ws->deleteWikiPage(m_projectPath, relPath);
    if (relPath == m_currentRelPath) {
        m_currentRelPath.clear();
        m_isEditing = false;
        setDirty(false);
    }
    refresh();
}

} // namespace plm
