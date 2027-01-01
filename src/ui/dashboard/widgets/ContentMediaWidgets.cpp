#include "ui/dashboard/widgets/ContentMediaWidgets.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/dashboard/PhotoLightboxDialog.h"
#include "ui/dashboard/widgets/DashboardWidgetHelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {

QString imageFileDialogFilter() {
    return QObject::tr(
        "Images (*.png *.PNG *.jpg *.JPG *.jpeg *.JPEG *.bmp *.BMP *.webp *.WEBP *.gif *.GIF *.svg *.SVG *.tif *.TIF *.tiff *.TIFF);;"
        "All Files (*)");
}

QString defaultImagesDir() {
    const QString pics = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return pics.isEmpty() ? QDir::homePath() : pics;
}

// ===========================================================================
// 1. project_banner — Project Identity & Hero Banner (with optional Cover Photo)
// ===========================================================================
class ProjectBannerWidget : public DashboardWidgetBase {
public:
    ProjectBannerWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("project_banner"), parent) {
        auto* outer = new QHBoxLayout(this);
        outer->setContentsMargins(4, 2, 4, 2);
        outer->setSpacing(12);

        m_coverLabel = new QLabel(this);
        m_coverLabel->setFixedSize(140, 82);
        m_coverLabel->setAlignment(Qt::AlignCenter);
        m_coverLabel->setFrameShape(QFrame::StyledPanel);
        m_coverLabel->setVisible(false);
        outer->addWidget(m_coverLabel);

        auto* textCol = new QVBoxLayout();
        textCol->setSpacing(3);
        m_titleLabel = new QLabel(this);
        QFont tf = AppSettings::makeBoldFont(m_titleLabel->font());
        tf.setPointSizeF(tf.pointSizeF() + 4.0);
        m_titleLabel->setFont(tf);
        m_titleLabel->setWordWrap(true);
        textCol->addWidget(m_titleLabel);

        m_subtitleLabel = new QLabel(this);
        m_subtitleLabel->setWordWrap(true);
        m_subtitleLabel->setForegroundRole(QPalette::PlaceholderText);
        textCol->addWidget(m_subtitleLabel);

        m_metaLabel = new QLabel(this);
        m_metaLabel->setWordWrap(true);
        QFont mf = m_metaLabel->font();
        mf.setPointSizeF(std::max(7.5, mf.pointSizeF() - 0.5));
        m_metaLabel->setFont(mf);
        m_metaLabel->setForegroundRole(QPalette::PlaceholderText);
        textCol->addWidget(m_metaLabel);

        outer->addLayout(textCol, 1);
    }

    int defaultMinHeight() const override { return 96; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_lastSnap = snap;
        const QString customTitle = m_config.value(QStringLiteral("title")).toString().trimmed();
        const QString customSub = m_config.value(QStringLiteral("subtitle")).toString().trimmed();
        const QString projName = snap.projectNode ? snap.projectNode->effectiveConfig.name : tr("Workspace");
        const QString projDesc = snap.projectNode ? snap.projectNode->effectiveConfig.description : QString();

        m_titleLabel->setText(customTitle.isEmpty() ? projName : customTitle);
        const QString sub = customSub.isEmpty() ? projDesc : customSub;
        m_subtitleLabel->setText(sub);
        m_subtitleLabel->setVisible(!sub.isEmpty());

        const bool showMeta = m_config.value(QStringLiteral("show_metadata"), true).toBool();
        if (showMeta && snap.projectNode) {
            QStringList parts;
            parts << tr("Prefix: %1").arg(snap.projectNode->effectiveConfig.prefix);
            parts << tr("Template: %1").arg(snap.projectNode->effectiveConfig.templateName);
            if (!snap.activePhaseId.isEmpty()) {
                QString phaseLabel = snap.activePhaseId;
                for (const auto& ph : snap.phases) {
                    if (ph.id == snap.activePhaseId) {
                        phaseLabel = ph.name;
                        break;
                    }
                }
                parts << tr("Active Phase: %1").arg(phaseLabel);
            }
            if (!snap.baselines.isEmpty()) {
                parts << tr("Latest Baseline: %1").arg(snap.baselines.last().name);
            }
            const int subCount = snap.projectNode->subprojects.size();
            if (subCount > 0) {
                parts << tr("Subprojects: %1").arg(subCount);
            }
            m_metaLabel->setText(parts.join(QStringLiteral("  •  ")));
            m_metaLabel->setVisible(true);
        } else {
            m_metaLabel->setVisible(false);
        }

        const QString coverRel = m_config.value(QStringLiteral("cover_image")).toString().trimmed();
        if (!coverRel.isEmpty()) {
            const QString abs = snap.resolveAssetAbsPath(coverRel);
            QPixmap pm(abs);
            if (!pm.isNull()) {
                m_coverLabel->setPixmap(pm.scaled(m_coverLabel->size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                m_coverLabel->setVisible(true);
            } else {
                m_coverLabel->setVisible(false);
            }
        } else {
            m_coverLabel->setVisible(false);
        }
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* edTitle = new QLineEdit(m_config.value(QStringLiteral("title")).toString(), host);
        edTitle->setPlaceholderText(tr("Leave empty to use project name"));
        auto* edSub = new QLineEdit(m_config.value(QStringLiteral("subtitle")).toString(), host);
        edSub->setPlaceholderText(tr("Leave empty to use project description"));
        auto* chkMeta = new QCheckBox(tr("Show prefix, template, active phase, baseline & subprojects"), host);
        chkMeta->setChecked(m_config.value(QStringLiteral("show_metadata"), true).toBool());

        auto* coverRow = new QHBoxLayout();
        auto* edCover = new QLineEdit(m_config.value(QStringLiteral("cover_image")).toString(), host);
        edCover->setPlaceholderText(QStringLiteral("home_assets/..."));
        auto* btnPick = new QPushButton(tr("Choose Image..."), host);
        connect(btnPick, &QPushButton::clicked, host, [snap, edCover, host]() {
            if (!snap.ws) return;
            const QString file = QFileDialog::getOpenFileName(
                host, tr("Select Cover Image"), defaultImagesDir(),
                imageFileDialogFilter());
            if (!file.isEmpty()) {
                if (auto rel = snap.ws->importDashboardImage(snap.projectPath, file)) {
                    edCover->setText(*rel);
                }
            }
        });
        coverRow->addWidget(edCover, 1);
        coverRow->addWidget(btnPick);

        form->addRow(tr("Title:"), edTitle);
        form->addRow(tr("Subtitle:"), edSub);
        form->addRow(tr("Cover Photo:"), coverRow);
        form->addRow(QString(), chkMeta);

        auto* btnApply = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btnApply, &QPushButton::clicked, host, [this, edTitle, edSub, edCover, chkMeta, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("title"), edTitle->text().trimmed());
            next.insert(QStringLiteral("subtitle"), edSub->text().trimmed());
            next.insert(QStringLiteral("cover_image"), edCover->text().trimmed());
            next.insert(QStringLiteral("show_metadata"), chkMeta->isChecked());
            onApply(next);
        });
        form->addRow(QString(), btnApply);
        return host;
    }

private:
    DashboardDataSnapshot m_lastSnap;
    QLabel* m_coverLabel = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QLabel* m_metaLabel = nullptr;
};

// ===========================================================================
// 2. markdown_text — Rich Text / Markdown Note with live [[ID]] links
// ===========================================================================
class MarkdownTextWidget : public DashboardWidgetBase {
public:
    MarkdownTextWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("markdown_text"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        m_editBar = new QWidget(this);
        auto* bar = new QHBoxLayout(m_editBar);
        bar->setContentsMargins(0, 0, 0, 0);
        bar->setSpacing(4);
        bar->addStretch(1);
        m_btnToggleEdit = new QToolButton(m_editBar);
        m_btnToggleEdit->setIcon(IconProvider::editPage());
        m_btnToggleEdit->setText(tr("Edit"));
        m_btnToggleEdit->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_btnToggleEdit->setAutoRaise(true);
        bar->addWidget(m_btnToggleEdit);

        m_btnSave = new QToolButton(m_editBar);
        m_btnSave->setIcon(IconProvider::save());
        m_btnSave->setText(tr("Apply"));
        m_btnSave->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_btnSave->setAutoRaise(true);
        m_btnSave->setVisible(false);
        bar->addWidget(m_btnSave);
        m_editBar->setVisible(false);
        lay->addWidget(m_editBar);

        m_stack = new QStackedWidget(this);
        m_reader = new QTextBrowser(m_stack);
        m_reader->setOpenLinks(false);
        m_reader->setFrameShape(QFrame::NoFrame);
        m_reader->viewport()->setAutoFillBackground(false);
        m_reader->setMinimumWidth(0);
        m_reader->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        connect(m_reader, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
            if (url.scheme() == QLatin1String("plm")) {
                QString aid = url.path();
                while (aid.startsWith(QLatin1Char('/'))) aid.remove(0, 1);
                if (!aid.isEmpty()) emit requestOpenArtifactEditor(aid);
            } else {
                QDesktopServices::openUrl(url);
            }
        });
        m_stack->addWidget(m_reader);

        m_editor = new QPlainTextEdit(m_stack);
        m_editor->setPlaceholderText(tr("Write Markdown text here. Reference any artifact with [[ARTIFACT-ID]]."));
        m_stack->addWidget(m_editor);
        lay->addWidget(m_stack, 1);

        connect(m_btnToggleEdit, &QToolButton::clicked, this, [this]() {
            const bool enteringEdit = (m_stack->currentIndex() == 0);
            if (enteringEdit) {
                m_editor->setPlainText(m_config.value(QStringLiteral("markdown")).toString());
                m_stack->setCurrentIndex(1);
                m_btnToggleEdit->setText(tr("Cancel"));
                m_btnSave->setVisible(true);
                m_editor->setFocus();
            } else {
                m_stack->setCurrentIndex(0);
                m_btnToggleEdit->setText(tr("Edit"));
                m_btnSave->setVisible(false);
            }
        });

        connect(m_btnSave, &QToolButton::clicked, this, [this]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("markdown"), m_editor->toPlainText());
            m_config = next;
            renderMarkdown();
            m_stack->setCurrentIndex(0);
            m_btnToggleEdit->setText(tr("Edit"));
            m_btnSave->setVisible(false);
            emit configModified(next);
        });
    }

    int defaultMinHeight() const override { return 180; }

    void applyConfig(const QVariantMap& cfg) override {
        DashboardWidgetBase::applyConfig(cfg);
        renderMarkdown();
    }

    void setEditMode(bool editing) override {
        DashboardWidgetBase::setEditMode(editing);
        if (m_editBar) m_editBar->setVisible(editing);
        if (!editing && m_stack && m_stack->currentIndex() != 0) {
            m_stack->setCurrentIndex(0);
            if (m_btnToggleEdit) m_btnToggleEdit->setText(tr("Edit"));
            if (m_btnSave) m_btnSave->setVisible(false);
        }
        renderMarkdown();
    }

    void refreshData(const DashboardDataSnapshot&) override {
        renderMarkdown();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* styleCombo = new QComboBox(host);
        styleCombo->addItem(tr("Standard Note"), QStringLiteral("default"));
        styleCombo->addItem(tr("Callout / Announcement"), QStringLiteral("callout"));
        const int idx = styleCombo->findData(m_config.value(QStringLiteral("style"), QStringLiteral("default")).toString());
        if (idx >= 0) styleCombo->setCurrentIndex(idx);

        auto* edMd = new QPlainTextEdit(m_config.value(QStringLiteral("markdown")).toString(), host);
        edMd->setMinimumHeight(90);
        edMd->setMaximumHeight(140);

        form->addRow(tr("Style:"), styleCombo);
        form->addRow(tr("Markdown:"), edMd);

        auto* btnApply = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btnApply, &QPushButton::clicked, host, [this, styleCombo, edMd, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("style"), styleCombo->currentData().toString());
            next.insert(QStringLiteral("markdown"), edMd->toPlainText());
            onApply(next);
        });
        form->addRow(QString(), btnApply);
        return host;
    }

private:
    void renderMarkdown() {
        const QString md = m_config.value(QStringLiteral("markdown")).toString();
        m_reader->viewport()->setAutoFillBackground(false);
        if (md.trimmed().isEmpty()) {
            m_reader->setMarkdown(m_editMode
                ? tr("*Click **Edit** to add notes, documentation, or `[[ARTIFACT-ID]]` links.*")
                : tr("*No notes yet.*"));
        } else {
            m_reader->setMarkdown(dash::rewriteWikiArtifactLinks(md));
        }
    }

    QWidget* m_editBar = nullptr;
    QStackedWidget* m_stack = nullptr;
    QTextBrowser* m_reader = nullptr;
    QPlainTextEdit* m_editor = nullptr;
    QToolButton* m_btnToggleEdit = nullptr;
    QToolButton* m_btnSave = nullptr;
};

// ===========================================================================
// 3. image_card — Single Photo / Architecture Diagram Card
// ===========================================================================
class ImageCardWidget : public DashboardWidgetBase {
public:
    ImageCardWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("image_card"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(2, 2, 2, 2);
        lay->setSpacing(4);

        m_imgBtn = new QToolButton(this);
        m_imgBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        m_imgBtn->setMinimumHeight(110);
        m_imgBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        m_imgBtn->setAutoRaise(true);
        m_imgBtn->setCursor(Qt::PointingHandCursor);
        lay->addWidget(m_imgBtn, 1);

        m_captionLabel = new QLabel(this);
        m_captionLabel->setAlignment(Qt::AlignCenter);
        m_captionLabel->setWordWrap(true);
        m_captionLabel->setForegroundRole(QPalette::PlaceholderText);
        lay->addWidget(m_captionLabel);

        connect(m_imgBtn, &QToolButton::clicked, this, [this]() {
            const QString rel = m_config.value(QStringLiteral("image_path")).toString().trimmed();
            if (rel.isEmpty()) {
                if (m_editMode) pickImage();
                return;
            }
            const QString linkTarget = m_config.value(QStringLiteral("link_artifact")).toString().trimmed();
            if (!m_editMode && !linkTarget.isEmpty()) {
                emit requestOpenArtifactEditor(linkTarget);
                return;
            }
            const QString abs = m_lastSnap.resolveAssetAbsPath(rel);
            PhotoLightboxDialog dlg(abs, m_config.value(QStringLiteral("caption")).toString(), m_editMode, this);
            if (dlg.exec() == QDialog::Accepted && m_editMode) {
                QVariantMap next = m_config;
                if (dlg.resultAction() == PhotoLightboxDialog::CaptionSaved) {
                    next.insert(QStringLiteral("caption"), dlg.editedCaption());
                } else if (dlg.resultAction() == PhotoLightboxDialog::PhotoRemoved) {
                    if (m_lastSnap.ws) m_lastSnap.ws->removeDashboardImage(m_lastSnap.projectPath, rel);
                    next.remove(QStringLiteral("image_path"));
                    next.remove(QStringLiteral("caption"));
                }
                m_config = next;
                updatePreview();
                emit configModified(next);
            }
        });
    }

    int defaultMinHeight() const override { return 200; }

    void setEditMode(bool editing) override {
        DashboardWidgetBase::setEditMode(editing);
        updatePreview();
    }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_lastSnap = snap;
        updatePreview();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* imgRow = new QHBoxLayout();
        auto* edPath = new QLineEdit(m_config.value(QStringLiteral("image_path")).toString(), host);
        auto* btnPick = new QPushButton(tr("Upload Image..."), host);
        connect(btnPick, &QPushButton::clicked, host, [snap, edPath, host]() {
            if (!snap.ws) return;
            const QString f = QFileDialog::getOpenFileName(
                host, tr("Select Image"), defaultImagesDir(),
                imageFileDialogFilter());
            if (!f.isEmpty()) {
                if (auto rel = snap.ws->importDashboardImage(snap.projectPath, f)) {
                    edPath->setText(*rel);
                }
            }
        });
        imgRow->addWidget(edPath, 1);
        imgRow->addWidget(btnPick);

        auto* edCaption = new QLineEdit(m_config.value(QStringLiteral("caption")).toString(), host);
        auto* edLink = new QLineEdit(m_config.value(QStringLiteral("link_artifact")).toString(), host);
        edLink->setPlaceholderText(tr("Optional Artifact ID to open on click"));

        form->addRow(tr("Image:"), imgRow);
        form->addRow(tr("Caption:"), edCaption);
        form->addRow(tr("Click Link:"), edLink);

        auto* btnApply = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btnApply, &QPushButton::clicked, host, [this, edPath, edCaption, edLink, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("image_path"), edPath->text().trimmed());
            next.insert(QStringLiteral("caption"), edCaption->text().trimmed());
            next.insert(QStringLiteral("link_artifact"), edLink->text().trimmed());
            onApply(next);
        });
        form->addRow(QString(), btnApply);
        return host;
    }

protected:
    void resizeEvent(QResizeEvent* e) override {
        DashboardWidgetBase::resizeEvent(e);
        updatePreview();
    }

private:
    void pickImage() {
        if (!m_lastSnap.ws) return;
        const QString f = QFileDialog::getOpenFileName(
            this, tr("Select Image"), defaultImagesDir(),
            imageFileDialogFilter());
        if (f.isEmpty()) return;
        if (auto rel = m_lastSnap.ws->importDashboardImage(m_lastSnap.projectPath, f)) {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("image_path"), *rel);
            m_config = next;
            updatePreview();
            emit configModified(next);
        }
    }

    void updatePreview() {
        const QString rel = m_config.value(QStringLiteral("image_path")).toString().trimmed();
        const QString cap = m_config.value(QStringLiteral("caption")).toString().trimmed();
        m_captionLabel->setText(cap);
        m_captionLabel->setVisible(!cap.isEmpty());

        if (rel.isEmpty()) {
            m_imgBtn->setCursor(m_editMode ? Qt::PointingHandCursor : Qt::ArrowCursor);
            m_imgBtn->setIcon(m_editMode ? IconProvider::add() : QIcon());
            m_imgBtn->setIconSize(QSize(24, 24));
            m_imgBtn->setText(m_editMode
                ? tr("Click to choose a photo or diagram...")
                : tr("No photo selected."));
            return;
        }
        m_imgBtn->setCursor(Qt::PointingHandCursor);
        const QString abs = m_lastSnap.resolveAssetAbsPath(rel);
        QPixmap pm(abs);
        if (pm.isNull()) {
            m_imgBtn->setIcon(QIcon());
            m_imgBtn->setText(tr("Image not found: %1").arg(rel));
            return;
        }
        const QSize target = QSize(std::max(120, m_imgBtn->width() - 12),
                                   std::max(90, m_imgBtn->height() - 12));
        QPixmap scaled = pm.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_imgBtn->setIcon(QIcon(scaled));
        m_imgBtn->setIconSize(scaled.size());
        m_imgBtn->setText(QString());
    }

    DashboardDataSnapshot m_lastSnap;
    QToolButton* m_imgBtn = nullptr;
    QLabel* m_captionLabel = nullptr;
};

// ===========================================================================
// 4. photo_gallery — Multi-photo Strip / Grid backed by home_assets/
// ===========================================================================
class PhotoGalleryWidget : public DashboardWidgetBase {
public:
    PhotoGalleryWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("photo_gallery"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* top = new QHBoxLayout();
        m_countLbl = new QLabel(tr("0 photos"), this);
        m_countLbl->setForegroundRole(QPalette::PlaceholderText);
        top->addWidget(m_countLbl);
        top->addStretch(1);
        m_btnAdd = new QPushButton(IconProvider::add(), tr("Add Photo..."), this);
        m_btnAdd->setFixedHeight(22);
        m_btnAdd->setVisible(false);
        connect(m_btnAdd, &QPushButton::clicked, this, &PhotoGalleryWidget::promptAddPhoto);
        top->addWidget(m_btnAdd);
        lay->addLayout(top);

        m_scroll = new QScrollArea(this);
        m_scroll->setWidgetResizable(true);
        m_scroll->setFrameShape(QFrame::NoFrame);
        m_host = new QWidget(m_scroll);
        m_scroll->setWidget(m_host);
        lay->addWidget(m_scroll, 1);
    }

    int defaultMinHeight() const override { return 180; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_lastSnap = snap;
        rebuildTiles();
    }

    void applyConfig(const QVariantMap& cfg) override {
        DashboardWidgetBase::applyConfig(cfg);
        rebuildTiles();
    }

    void setEditMode(bool editing) override {
        DashboardWidgetBase::setEditMode(editing);
        if (m_btnAdd) m_btnAdd->setVisible(editing);
        rebuildTiles();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* layCombo = new QComboBox(host);
        layCombo->addItem(tr("Horizontal Strip"), QStringLiteral("strip"));
        layCombo->addItem(tr("Responsive Grid"), QStringLiteral("grid"));
        const int idx = layCombo->findData(m_config.value(QStringLiteral("layout"), QStringLiteral("strip")).toString());
        if (idx >= 0) layCombo->setCurrentIndex(idx);
        form->addRow(tr("Gallery Layout:"), layCombo);

        auto* btnApply = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btnApply, &QPushButton::clicked, host, [this, layCombo, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("layout"), layCombo->currentData().toString());
            onApply(next);
        });
        form->addRow(QString(), btnApply);
        return host;
    }

private:
    void promptAddPhoto() {
        if (!m_lastSnap.ws) return;
        const QStringList files = QFileDialog::getOpenFileNames(
            this, tr("Add Project Photo(s)"), defaultImagesDir(),
            imageFileDialogFilter());
        if (files.isEmpty()) return;

        QVariantList photos = m_config.value(QStringLiteral("photos")).toList();
        bool addedAny = false;
        for (const QString& file : files) {
            auto rel = m_lastSnap.ws->importDashboardImage(m_lastSnap.projectPath, file);
            if (!rel) continue;

            QString cap;
            if (files.size() == 1) {
                bool ok = false;
                const QString entered = QInputDialog::getText(this, tr("Photo Caption"),
                                                              tr("Optional caption:"),
                                                              QLineEdit::Normal, QString(), &ok);
                if (ok) cap = entered.trimmed();
            }
            QVariantMap entry;
            entry.insert(QStringLiteral("path"), *rel);
            entry.insert(QStringLiteral("caption"), cap);
            photos.append(entry);
            addedAny = true;
        }
        if (!addedAny) return;

        QVariantMap next = m_config;
        next.insert(QStringLiteral("photos"), photos);
        m_config = next;
        rebuildTiles();
        emit configModified(next);
    }

    void rebuildTiles() {
        delete m_host->layout();
        const auto children = m_host->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
        for (auto* w : children) w->deleteLater();

        const QVariantList photos = m_config.value(QStringLiteral("photos")).toList();
        m_countLbl->setText(tr("%1 photo(s)").arg(photos.size()));

        const bool isGrid = (m_config.value(QStringLiteral("layout")).toString() == QLatin1String("grid"));
        QGridLayout* grid = isGrid ? new QGridLayout(m_host) : nullptr;
        QHBoxLayout* hbox = isGrid ? nullptr : new QHBoxLayout(m_host);
        if (grid) { grid->setContentsMargins(2, 2, 2, 2); grid->setSpacing(6); }
        if (hbox) { hbox->setContentsMargins(2, 2, 2, 2); hbox->setSpacing(6); }

        if (photos.isEmpty()) {
            auto* empty = new QLabel(
                m_editMode
                    ? tr("No photos yet. Click \"Add Photo...\" to showcase prototypes, CAD renders, or test setups.")
                    : tr("No photos yet."),
                m_host);
            empty->setAlignment(Qt::AlignCenter);
            empty->setWordWrap(true);
            empty->setForegroundRole(QPalette::PlaceholderText);
            if (grid) grid->addWidget(empty, 0, 0);
            else hbox->addWidget(empty, 1);
            return;
        }

        constexpr int kCols = 3;
        for (int i = 0; i < photos.size(); ++i) {
            const QVariantMap ph = photos[i].toMap();
            const QString rel = ph.value(QStringLiteral("path")).toString();
            const QString cap = ph.value(QStringLiteral("caption")).toString();
            const QString abs = m_lastSnap.resolveAssetAbsPath(rel);

            auto* btn = new QToolButton(m_host);
            btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            btn->setAutoRaise(true);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setFixedSize(164, 126);

            QPixmap pm(abs);
            if (!pm.isNull()) {
                QPixmap thumb = pm.scaled(152, 92, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                btn->setIcon(QIcon(thumb));
                btn->setIconSize(QSize(152, 92));
            } else {
                btn->setIcon(IconProvider::attachment());
                btn->setIconSize(QSize(24, 24));
            }
            btn->setText(cap.isEmpty() ? QFileInfo(rel).fileName() : cap);
            connect(btn, &QToolButton::clicked, this, [this, i, abs, rel, cap]() {
                PhotoLightboxDialog dlg(abs, cap, m_editMode, this);
                if (dlg.exec() == QDialog::Accepted && m_editMode) {
                    QVariantList list = m_config.value(QStringLiteral("photos")).toList();
                    if (i < 0 || i >= list.size()) return;
                    if (dlg.resultAction() == PhotoLightboxDialog::CaptionSaved) {
                        QVariantMap m = list[i].toMap();
                        m.insert(QStringLiteral("caption"), dlg.editedCaption());
                        list[i] = m;
                    } else if (dlg.resultAction() == PhotoLightboxDialog::PhotoRemoved) {
                        if (m_lastSnap.ws) m_lastSnap.ws->removeDashboardImage(m_lastSnap.projectPath, rel);
                        list.removeAt(i);
                    }
                    QVariantMap next = m_config;
                    next.insert(QStringLiteral("photos"), list);
                    m_config = next;
                    rebuildTiles();
                    emit configModified(next);
                }
            });

            if (grid) grid->addWidget(btn, i / kCols, i % kCols);
            else hbox->addWidget(btn);
        }
        if (hbox) hbox->addStretch(1);
    }

    DashboardDataSnapshot m_lastSnap;
    QLabel* m_countLbl = nullptr;
    QPushButton* m_btnAdd = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_host = nullptr;
};

// ===========================================================================
// 5. quick_links — Curated Bookmarks to Artifacts, Modules, Wiki, or URLs
// ===========================================================================
class QuickLinksWidget : public DashboardWidgetBase {
public:
    QuickLinksWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("quick_links"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        m_list = new QListWidget(this);
        m_list->setFrameShape(QFrame::NoFrame);
        lay->addWidget(m_list, 1);

        connect(m_list, &QListWidget::itemActivated, this, &QuickLinksWidget::openItem);
        connect(m_list, &QListWidget::itemClicked, this, &QuickLinksWidget::openItem);
        ArtifactContextMenuEngine::attachToList(
            m_list, this, nullptr,
            [this](QListWidgetItem* item) { return resolveArtifactId(item); },
            ArtifactMenuSource::DashboardWidget,
            [this](ArtifactMenuRequest& req, QListWidgetItem* item) {
                if (!item || req.artifactId.isEmpty()) return;
                req.showDelete = false;
                dash::configureDashboardArtifactMenuRequest(req, this, m_list, m_lastSnap.ws);
                const QString tgt = item->data(Qt::UserRole).toString().trimmed();
                if (tgt.startsWith(QStringLiteral("wiki:"))) {
                    req.onOpen = [this, item](const QString&) { openItem(item); };
                }
            });
    }

    int defaultMinHeight() const override { return 160; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_lastSnap = snap;
        populate();
    }
    void applyConfig(const QVariantMap& cfg) override {
        DashboardWidgetBase::applyConfig(cfg);
        populate();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* lay = new QVBoxLayout(host);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* hint = new QLabel(
            tr("One link per line: Label | Target (e.g. Requirements | module:requirements, "
               "Spec | [[SYS-REQ-001]], Docs | wiki:index.md, Site | https://...)"),
            host);
        hint->setWordWrap(true);
        hint->setForegroundRole(QPalette::PlaceholderText);
        lay->addWidget(hint);

        auto* ed = new QPlainTextEdit(host);
        ed->setMaximumHeight(110);
        QStringList lines;
        for (const QVariant& v : m_config.value(QStringLiteral("links")).toList()) {
            const QVariantMap m = v.toMap();
            lines << QStringLiteral("%1 | %2").arg(m.value(QStringLiteral("label")).toString(),
                                                   m.value(QStringLiteral("target")).toString());
        }
        ed->setPlainText(lines.join(QLatin1Char('\n')));
        lay->addWidget(ed);

        auto* btnApply = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btnApply, &QPushButton::clicked, host, [this, ed, onApply]() {
            QVariantList out;
            const QStringList rawLines = ed->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            for (const QString& line : rawLines) {
                const auto parts = line.split(QLatin1Char('|'));
                QVariantMap m;
                if (parts.size() >= 2) {
                    m.insert(QStringLiteral("label"), parts[0].trimmed());
                    m.insert(QStringLiteral("target"), parts[1].trimmed());
                } else {
                    m.insert(QStringLiteral("label"), line.trimmed());
                    m.insert(QStringLiteral("target"), line.trimmed());
                }
                if (!m.value(QStringLiteral("target")).toString().isEmpty()) out.append(m);
            }
            QVariantMap next = m_config;
            next.insert(QStringLiteral("links"), out);
            onApply(next);
        });
        lay->addWidget(btnApply);
        return host;
    }

private:
    void populate() {
        m_list->clear();
        QVariantList links = m_config.value(QStringLiteral("links")).toList();
        if (links.isEmpty()) {
            // Sensible default module shortcuts
            const QList<QPair<QString, QString>> defs = {
                {tr("Requirements Specification"), QStringLiteral("module:requirements")},
                {tr("Tasks & Agile Board"),        QStringLiteral("module:tasks")},
                {tr("Verification & Tests"),       QStringLiteral("module:tests")},
                {tr("FMEA Risk Analysis"),         QStringLiteral("module:fmea")},
                {tr("Traceability Graph"),         QStringLiteral("module:traceability")},
                {tr("Lifecycle & Gate Reviews"),   QStringLiteral("module:lifecycle")},
                {tr("Project Wiki"),               QStringLiteral("module:wiki")}
            };
            for (const auto& [lbl, tgt] : defs) {
                auto* it = new QListWidgetItem(IconProvider::link(), lbl, m_list);
                it->setData(Qt::UserRole, tgt);
            }
            return;
        }
        for (const QVariant& v : links) {
            const QVariantMap m = v.toMap();
            const QString lbl = m.value(QStringLiteral("label")).toString();
            const QString tgt = m.value(QStringLiteral("target")).toString();
            auto* it = new QListWidgetItem(IconProvider::link(), lbl.isEmpty() ? tgt : lbl, m_list);
            it->setData(Qt::UserRole, tgt);
            it->setToolTip(tgt);
        }
    }

    void openItem(QListWidgetItem* item) {
        if (!item) return;
        QString tgt = item->data(Qt::UserRole).toString().trimmed();
        if (tgt.startsWith(QStringLiteral("module:"))) {
            const QString m = tgt.mid(7).toLower();
            if (m == QLatin1String("requirements")) emit requestSwitchModule(ModuleKind::Requirements);
            else if (m == QLatin1String("tasks")) emit requestSwitchModule(ModuleKind::Tasks);
            else if (m == QLatin1String("kanban")) emit requestSwitchModule(ModuleKind::Kanban);
            else if (m == QLatin1String("tests")) emit requestSwitchModule(ModuleKind::Tests);
            else if (m == QLatin1String("fmea")) emit requestSwitchModule(ModuleKind::Fmea);
            else if (m == QLatin1String("traceability")) emit requestSwitchModule(ModuleKind::Traceability);
            else if (m == QLatin1String("lifecycle")) emit requestSwitchModule(ModuleKind::Lifecycle);
            else if (m == QLatin1String("baselines")) emit requestSwitchModule(ModuleKind::Baselines);
            else if (m == QLatin1String("schedule") || m == QLatin1String("gantt")) emit requestSwitchModule(ModuleKind::Gantt);
            else if (m == QLatin1String("calendar")) emit requestSwitchModule(ModuleKind::Calendar);
            else if (m == QLatin1String("milestones")) emit requestSwitchModule(ModuleKind::Milestones);
            else if (m == QLatin1String("sprints")) emit requestSwitchModule(ModuleKind::Sprints);
            else if (m == QLatin1String("wiki")) emit requestSwitchModule(ModuleKind::Wiki);
        } else if (tgt.startsWith(QStringLiteral("wiki:"))) {
            emit requestOpenWikiPage(tgt.mid(5).trimmed());
        } else if (tgt.startsWith(QStringLiteral("http://")) || tgt.startsWith(QStringLiteral("https://"))) {
            QDesktopServices::openUrl(QUrl(tgt));
        } else {
            if (tgt.startsWith(QStringLiteral("[[")) && tgt.endsWith(QStringLiteral("]]"))) {
                tgt = tgt.mid(2, tgt.size() - 4).trimmed();
            }
            if (!tgt.isEmpty()) emit requestOpenArtifactEditor(tgt);
        }
    }

    QString resolveArtifactId(QListWidgetItem* item) const {
        if (!item) return {};
        QString tgt = item->data(Qt::UserRole).toString().trimmed();
        if (tgt.isEmpty()
            || tgt.startsWith(QStringLiteral("module:"))
            || tgt.startsWith(QStringLiteral("http://"))
            || tgt.startsWith(QStringLiteral("https://"))) {
            return {};
        }
        if (tgt.startsWith(QStringLiteral("wiki:"))) {
            const QString rel = QDir::cleanPath(tgt.mid(5).trimmed());
            if (rel.isEmpty()) return {};
            QString localId = QStringLiteral("WIKI:%1").arg(rel);
            for (const auto& wp : m_lastSnap.wikiPages) {
                if (QDir::cleanPath(wp.relativePath) == rel) {
                    if (!wp.id.isEmpty()) localId = wp.id;
                    break;
                }
            }
            const QString fullId = m_lastSnap.projectPath.isEmpty()
                ? localId
                : QStringLiteral("%1/%2").arg(m_lastSnap.projectPath, localId);
            WorkspaceService* ws = m_lastSnap.ws ? m_lastSnap.ws : dash::resolveWorkspaceService(m_list, this);
            if (ws && ws->isOpen()) {
                if (ws->index().findArtifact(fullId)) return fullId;
                if (ws->index().findArtifact(localId)) return localId;
            }
            return fullId;
        }
        if (tgt.startsWith(QStringLiteral("[[")) && tgt.endsWith(QStringLiteral("]]"))) {
            tgt = tgt.mid(2, tgt.size() - 4).trimmed();
        }
        return tgt;
    }

    DashboardDataSnapshot m_lastSnap;
    QListWidget* m_list = nullptr;
};

// ===========================================================================
// 6. wiki_embed — Embedded Wiki Page Renderer
// ===========================================================================
class WikiEmbedWidget : public DashboardWidgetBase {
public:
    WikiEmbedWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("wiki_embed"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        auto* top = new QHBoxLayout();
        m_pageLbl = new QLabel(this);
        m_pageLbl->setForegroundRole(QPalette::PlaceholderText);
        top->addWidget(m_pageLbl, 1);
        m_btnOpen = new QToolButton(this);
        m_btnOpen->setIcon(IconProvider::wiki());
        m_btnOpen->setText(tr("Open in Wiki"));
        m_btnOpen->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_btnOpen->setAutoRaise(true);
        connect(m_btnOpen, &QToolButton::clicked, this, [this]() {
            if (!m_currentPath.isEmpty()) emit requestOpenWikiPage(m_currentPath);
            else emit requestSwitchModule(ModuleKind::Wiki);
        });
        top->addWidget(m_btnOpen);
        lay->addLayout(top);

        m_browser = new QTextBrowser(this);
        m_browser->setOpenLinks(false);
        m_browser->setFrameShape(QFrame::NoFrame);
        m_browser->viewport()->setAutoFillBackground(false);
        m_browser->setMinimumWidth(0);
        connect(m_browser, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
            if (url.scheme() == QLatin1String("plm")) {
                QString aid = url.path();
                while (aid.startsWith(QLatin1Char('/'))) aid.remove(0, 1);
                if (!aid.isEmpty()) emit requestOpenArtifactEditor(aid);
            } else {
                QDesktopServices::openUrl(url);
            }
        });
        lay->addWidget(m_browser, 1);
    }

    int defaultMinHeight() const override { return 220; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        const QString want = m_config.value(QStringLiteral("wiki_path")).toString().trimmed();
        const WikiPage* chosen = nullptr;
        for (const auto& wp : snap.wikiPages) {
            if (!want.isEmpty() && wp.relativePath == want) {
                chosen = &wp;
                break;
            }
        }
        if (!chosen && !snap.wikiPages.isEmpty()) {
            chosen = &snap.wikiPages.first();
        }
        if (!chosen) {
            m_currentPath.clear();
            m_pageLbl->setText(tr("No wiki pages in project"));
            m_browser->setMarkdown(tr("*Create a page in the **Wiki** module, then pick it in Settings.*"));
            return;
        }
        m_currentPath = chosen->relativePath;
        m_pageLbl->setText(QStringLiteral("%1 (%2)").arg(chosen->title, chosen->relativePath));
        m_browser->setMarkdown(dash::rewriteWikiArtifactLinks(chosen->content));
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);

        auto* combo = new QComboBox(host);
        for (const auto& wp : snap.wikiPages) {
            combo->addItem(QStringLiteral("%1 (%2)").arg(wp.title, wp.relativePath), wp.relativePath);
        }
        const int idx = combo->findData(m_config.value(QStringLiteral("wiki_path")).toString());
        if (idx >= 0) combo->setCurrentIndex(idx);
        form->addRow(tr("Wiki Page:"), combo);

        auto* btnApply = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btnApply, &QPushButton::clicked, host, [this, combo, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("wiki_path"), combo->currentData().toString());
            onApply(next);
        });
        form->addRow(QString(), btnApply);
        return host;
    }

private:
    QString m_currentPath;
    QLabel* m_pageLbl = nullptr;
    QToolButton* m_btnOpen = nullptr;
    QTextBrowser* m_browser = nullptr;
};

// ===========================================================================
// 7. project_owners — Active Team & Owners Workload Directory
// ===========================================================================
class ProjectOwnersWidget : public DashboardWidgetBase {
public:
    ProjectOwnersWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("project_owners"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        m_table = new QTableWidget(this);
        m_table->setColumnCount(5);
        m_table->setHorizontalHeaderLabels({tr("Owner / Engineer"), tr("Open Work"), tr("Reqs"), tr("FMEA"), tr("Total")});
        plm::styleCompactTable(m_table);
        m_table->setMinimumWidth(0);
        m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->verticalHeader()->setVisible(false);
        lay->addWidget(m_table, 1);
    }

    int defaultMinHeight() const override { return 180; }

    void refreshData(const DashboardDataSnapshot& snap) override {
        struct Stats { int work = 0; int reqs = 0; int fmea = 0; };
        QMap<QString, Stats> byOwner;

        for (const auto& w : snap.workItems) {
            if (!dash::isWorkItemDone(w.status)) {
                const QString o = w.owner.trimmed().isEmpty() ? tr("Unassigned") : w.owner.trimmed();
                byOwner[o].work++;
            }
        }
        for (const auto& r : snap.requirements) {
            if (r.itemKind != QLatin1String("Heading")) {
                const QString o = r.owner.trimmed().isEmpty() ? tr("Unassigned") : r.owner.trimmed();
                byOwner[o].reqs++;
            }
        }
        for (const auto& m : snap.fmeaMitigations) {
            if (!m.isClosed()) {
                const QString o = m.owner.trimmed().isEmpty() ? tr("Unassigned") : m.owner.trimmed();
                byOwner[o].fmea++;
            }
        }

        if (byOwner.isEmpty()) {
            dash::setSingleEmptyRow(m_table, tr("No owners recorded yet."));
            return;
        }

        QList<QPair<QString, Stats>> rows;
        for (auto it = byOwner.constBegin(); it != byOwner.constEnd(); ++it) {
            rows.append({it.key(), it.value()});
        }
        std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
            return (a.second.work + a.second.reqs + a.second.fmea) >
                   (b.second.work + b.second.reqs + b.second.fmea);
        });

        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const auto& [name, st] = rows[i];
            m_table->setItem(i, 0, new QTableWidgetItem(name));
            m_table->setItem(i, 1, new QTableWidgetItem(QString::number(st.work)));
            m_table->setItem(i, 2, new QTableWidgetItem(QString::number(st.reqs)));
            m_table->setItem(i, 3, new QTableWidgetItem(QString::number(st.fmea)));
            m_table->setItem(i, 4, new QTableWidgetItem(QString::number(st.work + st.reqs + st.fmea)));
        }
        m_table->resizeColumnsToContents();
    }

private:
    QTableWidget* m_table = nullptr;
};

// ===========================================================================
// 8. attachments_library — Project Attachments & Files (Documents, CAD, PDFs)
// ===========================================================================
class AttachmentsWidget : public DashboardWidgetBase {
public:
    AttachmentsWidget(const QString& id, QWidget* parent)
        : DashboardWidgetBase(id, QStringLiteral("attachments_library"), parent) {
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(4);

        m_editBar = new QWidget(this);
        auto* top = new QHBoxLayout(m_editBar);
        top->setContentsMargins(0, 0, 0, 0);
        top->setSpacing(4);
        m_countLbl = new QLabel(tr("0 file(s)"), m_editBar);
        m_countLbl->setForegroundRole(QPalette::PlaceholderText);
        top->addWidget(m_countLbl);
        top->addStretch(1);

        m_btnAdd = new QPushButton(IconProvider::add(), tr("Attach File..."), m_editBar);
        m_btnAdd->setFixedHeight(22);
        connect(m_btnAdd, &QPushButton::clicked, this, &AttachmentsWidget::promptAttachFiles);
        top->addWidget(m_btnAdd);

        m_btnRemove = new QPushButton(IconProvider::del(), tr("Remove"), m_editBar);
        m_btnRemove->setFixedHeight(22);
        m_btnRemove->setEnabled(false);
        connect(m_btnRemove, &QPushButton::clicked, this, &AttachmentsWidget::removeSelectedFile);
        top->addWidget(m_btnRemove);

        m_editBar->setVisible(false);
        lay->addWidget(m_editBar);

        m_table = new QTableWidget(this);
        m_table->setColumnCount(4);
        m_table->setHorizontalHeaderLabels({tr("File"), tr("Description"), tr("Source"), tr("Size")});
        plm::styleCompactTable(m_table);
        m_table->setMinimumWidth(0);
        m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->setSelectionMode(QAbstractItemView::SingleSelection);
        m_table->horizontalHeader()->setStretchLastSection(false);
        m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
        m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        m_table->verticalHeader()->setVisible(false);
        m_table->setContextMenuPolicy(Qt::CustomContextMenu);
        lay->addWidget(m_table, 1);

        connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
            updateRemoveButtonState();
        });
        connect(m_table, &QTableWidget::itemDoubleClicked, this, [this](QTableWidgetItem* it) {
            if (!it) return;
            openRow(it->row());
        });
        connect(m_table, &QTableWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            auto* item = m_table->itemAt(pos);
            if (!item) return;
            const int row = item->row();
            m_table->selectRow(row);
            auto* cell = m_table->item(row, 0);
            if (!cell) return;
            const QString absPath = cell->data(Qt::UserRole).toString();
            const QString artifactId = cell->data(Qt::UserRole + 1).toString();
            const QVariant directVar = cell->data(Qt::UserRole + 2);
            const int directIdx = directVar.isNull() ? -1 : directVar.toInt();
            if (absPath.isEmpty() && artifactId.isEmpty() && directIdx < 0) return;

            ArtifactMenuRequest req;
            req.parent = m_table;
            req.artifactId = artifactId;
            req.globalPos = m_table->viewport()->mapToGlobal(pos);
            req.source = ArtifactMenuSource::DashboardWidget;
            req.showDelete = false;
            if (!artifactId.isEmpty()) {
                dash::configureDashboardArtifactMenuRequest(req, this, m_table, m_lastSnap.ws);
            }
            if (!absPath.isEmpty()) {
                ExtraMenuAction openFileAct;
                openFileAct.objectName = QStringLiteral("ctx.openFile");
                openFileAct.icon = IconProvider::attachment();
                openFileAct.text = tr("Open File");
                openFileAct.triggered = [this, row]() { openRow(row); };
                req.primaryActions.append(openFileAct);

                ExtraMenuAction openFolderAct;
                openFolderAct.objectName = QStringLiteral("ctx.openFolder");
                openFolderAct.icon = IconProvider::project();
                openFolderAct.text = tr("Open Containing Folder");
                openFolderAct.triggered = [absPath]() {
                    const QFileInfo fi(absPath);
                    if (fi.exists()) {
                        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
                    }
                };
                req.primaryActions.append(openFolderAct);
            }
            if (m_editMode && directIdx >= 0) {
                ExtraMenuAction editDescAct;
                editDescAct.objectName = QStringLiteral("ctx.editAttachmentDesc");
                editDescAct.icon = IconProvider::rename();
                editDescAct.text = tr("Edit Description...");
                editDescAct.triggered = [this, directIdx]() { editDirectDescription(directIdx); };
                req.secondaryActions.append(editDescAct);

                ExtraMenuAction removeAct;
                removeAct.objectName = QStringLiteral("ctx.removeAttachment");
                removeAct.icon = IconProvider::del();
                removeAct.text = tr("Remove Attachment");
                removeAct.triggered = [this, directIdx]() { removeDirectIndex(directIdx); };
                req.secondaryActions.append(removeAct);
            }
            if (!req.artifactId.isEmpty() || !req.primaryActions.isEmpty() || !req.secondaryActions.isEmpty()) {
                ArtifactContextMenuEngine::execMenu(req);
            }
        });
    }

    int defaultMinHeight() const override { return 185; }

    void setEditMode(bool editing) override {
        DashboardWidgetBase::setEditMode(editing);
        if (m_editBar) m_editBar->setVisible(editing);
        updateRemoveButtonState();
        rebuildTable();
    }

    void applyConfig(const QVariantMap& cfg) override {
        DashboardWidgetBase::applyConfig(cfg);
        rebuildTable();
    }

    void refreshData(const DashboardDataSnapshot& snap) override {
        m_lastSnap = snap;
        rebuildTable();
    }

    QWidget* createSettingsEditor(const DashboardDataSnapshot&,
                                  std::function<void(const QVariantMap&)> onApply,
                                  QWidget* parent) override {
        auto* host = new QWidget(parent);
        auto* lay = new QVBoxLayout(host);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(6);

        auto* chkArt = new QCheckBox(
            tr("Also include attachments from project artifacts (Requirements, Work Items, Tests, FMEA)"), host);
        chkArt->setChecked(m_config.value(QStringLiteral("include_artifact_attachments"), false).toBool());
        lay->addWidget(chkArt);

        auto* btnApply = new QPushButton(IconProvider::save(), tr("Apply"), host);
        connect(btnApply, &QPushButton::clicked, host, [this, chkArt, onApply]() {
            QVariantMap next = m_config;
            next.insert(QStringLiteral("include_artifact_attachments"), chkArt->isChecked());
            onApply(next);
        });
        lay->addWidget(btnApply);
        return host;
    }

private:
    static QString formatSize(qint64 bytes) {
        if (bytes < 0) return QStringLiteral("—");
        if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
        if (bytes < 1024 * 1024) return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
        return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
    }

    void updateRemoveButtonState() {
        if (!m_btnRemove || !m_table) return;
        bool canRemove = false;
        if (m_editMode && m_table->currentRow() >= 0) {
            if (auto* cell = m_table->item(m_table->currentRow(), 0)) {
                canRemove = (cell->data(Qt::UserRole + 2).toInt() >= 0);
            }
        }
        m_btnRemove->setEnabled(canRemove);
    }

    void openRow(int row) {
        auto* cell = m_table->item(row, 0);
        if (!cell) return;
        const QString absPath = cell->data(Qt::UserRole).toString();
        if (!absPath.isEmpty() && QFileInfo::exists(absPath)) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(absPath));
        }
    }

    void promptAttachFiles() {
        if (!m_editMode || !m_lastSnap.ws) return;
        const QString docsDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString startDir = docsDir.isEmpty() ? QDir::homePath() : docsDir;
        const QStringList files = QFileDialog::getOpenFileNames(
            this, tr("Attach Project File(s)"), startDir, tr("All Files (*)"));
        if (files.isEmpty()) return;

        QVariantList list = m_config.value(QStringLiteral("files")).toList();
        bool addedAny = false;
        for (const QString& f : files) {
            auto rel = m_lastSnap.ws->importDashboardImage(m_lastSnap.projectPath, f);
            if (!rel) continue;
            QString desc;
            if (files.size() == 1) {
                bool ok = false;
                const QString entered = QInputDialog::getText(
                    this, tr("Attachment Description"), tr("Optional description:"),
                    QLineEdit::Normal, QString(), &ok);
                if (ok) desc = entered.trimmed();
            }
            const QFileInfo fi(f);
            QVariantMap entry;
            entry.insert(QStringLiteral("path"), *rel);
            entry.insert(QStringLiteral("name"), fi.fileName());
            entry.insert(QStringLiteral("description"), desc);
            entry.insert(QStringLiteral("size"), fi.size());
            list.append(entry);
            addedAny = true;
        }
        if (!addedAny) return;

        QVariantMap next = m_config;
        next.insert(QStringLiteral("files"), list);
        m_config = next;
        rebuildTable();
        emit configModified(next);
    }

    void editDirectDescription(int directIdx) {
        QVariantList list = m_config.value(QStringLiteral("files")).toList();
        if (directIdx < 0 || directIdx >= list.size()) return;
        QVariantMap m = list[directIdx].toMap();
        bool ok = false;
        const QString val = QInputDialog::getText(
            this, tr("Attachment Description"), tr("Description:"),
            QLineEdit::Normal, m.value(QStringLiteral("description")).toString(), &ok);
        if (!ok) return;
        m.insert(QStringLiteral("description"), val.trimmed());
        list[directIdx] = m;
        QVariantMap next = m_config;
        next.insert(QStringLiteral("files"), list);
        m_config = next;
        rebuildTable();
        emit configModified(next);
    }

    void removeSelectedFile() {
        if (!m_editMode || !m_table || m_table->currentRow() < 0) return;
        if (auto* cell = m_table->item(m_table->currentRow(), 0)) {
            const int directIdx = cell->data(Qt::UserRole + 2).toInt();
            if (directIdx >= 0) removeDirectIndex(directIdx);
        }
    }

    void removeDirectIndex(int directIdx) {
        QVariantList list = m_config.value(QStringLiteral("files")).toList();
        if (directIdx < 0 || directIdx >= list.size()) return;
        const QString rel = list[directIdx].toMap().value(QStringLiteral("path")).toString();
        if (m_lastSnap.ws && !rel.isEmpty()) {
            m_lastSnap.ws->removeDashboardImage(m_lastSnap.projectPath, rel);
        }
        list.removeAt(directIdx);
        QVariantMap next = m_config;
        next.insert(QStringLiteral("files"), list);
        m_config = next;
        rebuildTable();
        emit configModified(next);
    }

    void rebuildTable() {
        if (!m_table) return;
        struct RowData {
            QString name;
            QString desc;
            QString source;
            qint64 sizeBytes = -1;
            QString absPath;
            QString artifactId;
            int directIndex = -1;
        };
        QList<RowData> rows;

        const QVariantList directFiles = m_config.value(QStringLiteral("files")).toList();
        for (int i = 0; i < directFiles.size(); ++i) {
            const QVariantMap m = directFiles[i].toMap();
            const QString rel = m.value(QStringLiteral("path")).toString();
            const QString abs = m_lastSnap.resolveAssetAbsPath(rel);
            const QFileInfo fi(abs);
            const QString name = m.value(QStringLiteral("name")).toString().trimmed();
            RowData r;
            r.name = name.isEmpty() ? QFileInfo(rel).fileName() : name;
            r.desc = m.value(QStringLiteral("description")).toString();
            r.source = tr("Project Home");
            r.sizeBytes = fi.exists() ? fi.size() : m.value(QStringLiteral("size"), -1).toLongLong();
            r.absPath = abs;
            r.directIndex = i;
            rows.append(r);
        }

        const bool includeArtifacts = m_config.value(QStringLiteral("include_artifact_attachments"), false).toBool();
        if (includeArtifacts && m_lastSnap.ws) {
            auto appendFrom = [&](const QString& projPath, const QString& artId, const QList<AttachmentRef>& atts) {
                for (const auto& att : atts) {
                    const QString abs = m_lastSnap.ws->repo().resolveAttachmentAbsPath(projPath, att);
                    const QFileInfo fi(abs);
                    RowData r;
                    r.name = att.name.isEmpty() ? fi.fileName() : att.name;
                    r.desc = att.description;
                    r.source = artId;
                    r.sizeBytes = (att.sizeBytes > 0) ? att.sizeBytes : (fi.exists() ? fi.size() : -1);
                    r.absPath = abs;
                    r.artifactId = artId;
                    rows.append(r);
                }
            };
            for (const auto& req : m_lastSnap.requirements) appendFrom(req.projectPath, req.id, req.attachments);
            for (const auto& wi : m_lastSnap.workItems) appendFrom(wi.projectPath, wi.id, wi.attachments);
            for (const auto& tc : m_lastSnap.testCases) appendFrom(tc.projectPath, tc.id, tc.attachments);
            for (const auto& fm : m_lastSnap.fmeaItems) appendFrom(fm.projectPath, fm.id, fm.attachments);
            for (const auto& mit : m_lastSnap.fmeaMitigations) appendFrom(mit.projectPath, mit.id, mit.attachments);
        }

        if (m_countLbl) m_countLbl->setText(tr("%1 file(s)").arg(rows.size()));

        if (rows.isEmpty()) {
            dash::setSingleEmptyRow(
                m_table,
                m_editMode
                    ? tr("No attachments yet. Click \"Attach File...\" to add PDFs, CAD files, specs, or images.")
                    : tr("No attachments yet."));
            updateRemoveButtonState();
            return;
        }

        m_table->clearSpans();
        m_table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            auto* fItem = new QTableWidgetItem(IconProvider::attachment(), r.name);
            fItem->setData(Qt::UserRole, r.absPath);
            fItem->setData(Qt::UserRole + 1, r.artifactId);
            fItem->setData(Qt::UserRole + 2, r.directIndex);
            fItem->setToolTip(r.absPath);
            m_table->setItem(i, 0, fItem);
            m_table->setItem(i, 1, new QTableWidgetItem(r.desc));
            m_table->setItem(i, 2, new QTableWidgetItem(r.source));
            m_table->setItem(i, 3, new QTableWidgetItem(formatSize(r.sizeBytes)));
        }
        m_table->resizeColumnToContents(0);
        if (m_table->columnWidth(0) > 220) m_table->setColumnWidth(0, 220);
        updateRemoveButtonState();
    }

    DashboardDataSnapshot m_lastSnap;
    QWidget* m_editBar = nullptr;
    QLabel* m_countLbl = nullptr;
    QPushButton* m_btnAdd = nullptr;
    QPushButton* m_btnRemove = nullptr;
    QTableWidget* m_table = nullptr;
};

} // namespace

DashboardWidgetBase* createProjectBannerWidget(const QString& id, QWidget* parent) { return new ProjectBannerWidget(id, parent); }
DashboardWidgetBase* createMarkdownTextWidget(const QString& id, QWidget* parent)  { return new MarkdownTextWidget(id, parent); }
DashboardWidgetBase* createImageCardWidget(const QString& id, QWidget* parent)     { return new ImageCardWidget(id, parent); }
DashboardWidgetBase* createPhotoGalleryWidget(const QString& id, QWidget* parent)  { return new PhotoGalleryWidget(id, parent); }
DashboardWidgetBase* createAttachmentsWidget(const QString& id, QWidget* parent)   { return new AttachmentsWidget(id, parent); }
DashboardWidgetBase* createQuickLinksWidget(const QString& id, QWidget* parent)    { return new QuickLinksWidget(id, parent); }
DashboardWidgetBase* createWikiEmbedWidget(const QString& id, QWidget* parent)     { return new WikiEmbedWidget(id, parent); }
DashboardWidgetBase* createProjectOwnersWidget(const QString& id, QWidget* parent) { return new ProjectOwnersWidget(id, parent); }

} // namespace plm
