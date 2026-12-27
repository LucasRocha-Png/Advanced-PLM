#include "ui/editors/ArtifactEditorWidget.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/YamlSerializer.h"
#include "ui/common/AppSettings.h"
#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/HistoryDiffWidget.h"
#include "ui/common/IconProvider.h"
#include "ui/common/TableStyleHelper.h"
#include "ui/common/TagEditorWidget.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace plm {

namespace {
QLabel* makeHelperCaption(const QString& text, QWidget* parent) {
    auto* lbl = new QLabel(text, parent);
    lbl->setWordWrap(true);
    QFont f = lbl->font();
    if (f.pointSize() > 8) f.setPointSize(f.pointSize() - 1);
    f.setItalic(true);
    lbl->setFont(f);
    return lbl;
}

QString autoIncrementMinorVersion(const QString& current) {
    const QStringList parts = current.trimmed().split(QLatin1Char('.'));
    if (parts.size() >= 2) {
        bool ok = false;
        const int minor = parts[1].toInt(&ok);
        if (ok) return QStringLiteral("%1.%2").arg(parts[0]).arg(minor + 1);
    }
    return QStringLiteral("1.1");
}

QLabel* makeReadOnlyValueLabel(QWidget* parent) {
    auto* lbl = new QLabel(QStringLiteral("—"), parent);
    lbl->setWordWrap(true);
    lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return lbl;
}

struct CanonicalCategoryInfo {
    int order = 100;
    QString key;
    QString title;
};

CanonicalCategoryInfo classifyCanonicalLink(const QString& rawRelation, bool isOutgoing) {
    const QString rel = rawRelation.trimmed().toLower();
    if (rel == QLatin1String("derives_from") || rel == QLatin1String("refines")) {
        return isOutgoing
            ? CanonicalCategoryInfo{1, QStringLiteral("upstream_parent"), QObject::tr("Derived From / Refines")}
            : CanonicalCategoryInfo{2, QStringLiteral("downstream_child"), QObject::tr("Derived / Refined By")};
    }
    if (rel == QLatin1String("implements")) {
        return isOutgoing
            ? CanonicalCategoryInfo{3, QStringLiteral("implements"), QObject::tr("Implements")}
            : CanonicalCategoryInfo{4, QStringLiteral("implemented_by"), QObject::tr("Implemented By")};
    }
    if (rel == QLatin1String("implemented_by")) {
        return isOutgoing
            ? CanonicalCategoryInfo{4, QStringLiteral("implemented_by"), QObject::tr("Implemented By")}
            : CanonicalCategoryInfo{3, QStringLiteral("implements"), QObject::tr("Implements")};
    }
    if (rel == QLatin1String("verifies") || rel == QLatin1String("tests")) {
        return isOutgoing
            ? CanonicalCategoryInfo{5, QStringLiteral("verifies"), QObject::tr("Verifies / Tests")}
            : CanonicalCategoryInfo{6, QStringLiteral("verified_by"), QObject::tr("Verified By (Test Cases)")};
    }
    if (rel == QLatin1String("verified_by")) {
        return isOutgoing
            ? CanonicalCategoryInfo{6, QStringLiteral("verified_by"), QObject::tr("Verified By (Test Cases)")}
            : CanonicalCategoryInfo{5, QStringLiteral("verifies"), QObject::tr("Verifies / Tests")};
    }
    if (rel == QLatin1String("mitigates")) {
        return isOutgoing
            ? CanonicalCategoryInfo{7, QStringLiteral("mitigates"), QObject::tr("Mitigates (FMEA / Risk)")}
            : CanonicalCategoryInfo{8, QStringLiteral("mitigated_by"), QObject::tr("Mitigated By")};
    }
    if (rel == QLatin1String("mitigated_by")) {
        return isOutgoing
            ? CanonicalCategoryInfo{8, QStringLiteral("mitigated_by"), QObject::tr("Mitigated By")}
            : CanonicalCategoryInfo{7, QStringLiteral("mitigates"), QObject::tr("Mitigates (FMEA / Risk)")};
    }
    if (rel == QLatin1String("analyzes")) {
        return isOutgoing
            ? CanonicalCategoryInfo{9, QStringLiteral("analyzes"), QObject::tr("Analyzes")}
            : CanonicalCategoryInfo{10, QStringLiteral("analyzed_by"), QObject::tr("Analyzed By (FMEA)")};
    }
    if (rel == QLatin1String("depends_on")) {
        return isOutgoing
            ? CanonicalCategoryInfo{11, QStringLiteral("depends_on"), QObject::tr("Depends On / Blocked By")}
            : CanonicalCategoryInfo{12, QStringLiteral("blocks"), QObject::tr("Blocks / Depended On By")};
    }
    if (rel == QLatin1String("blocks")) {
        return isOutgoing
            ? CanonicalCategoryInfo{12, QStringLiteral("blocks"), QObject::tr("Blocks / Depended On By")}
            : CanonicalCategoryInfo{11, QStringLiteral("depends_on"), QObject::tr("Depends On / Blocked By")};
    }
    if (rel == QLatin1String("relates_to")) {
        return CanonicalCategoryInfo{13, QStringLiteral("relates_to"), QObject::tr("Related Items")};
    }
    if (rel == QLatin1String("references")) {
        return isOutgoing
            ? CanonicalCategoryInfo{14, QStringLiteral("references"), QObject::tr("References")}
            : CanonicalCategoryInfo{15, QStringLiteral("referenced_by"), QObject::tr("Referenced By (Wiki & Docs)")};
    }

    const QString base = rel.isEmpty() ? QStringLiteral("related") : rel;
    QStringList words = base.split(QLatin1Char('_'), Qt::SkipEmptyParts);
    for (QString& w : words) {
        if (!w.isEmpty()) w[0] = w[0].toUpper();
    }
    const QString nice = words.isEmpty() ? QObject::tr("Related") : words.join(QLatin1Char(' '));
    const QString dirTag = isOutgoing ? QObject::tr("(Outgoing)") : QObject::tr("(Incoming)");
    QString safeKey = base;
    for (QChar& ch : safeKey) {
        if (!ch.isLetterOrNumber() && ch != QLatin1Char('_')) ch = QLatin1Char('_');
    }
    return CanonicalCategoryInfo{
        100,
        QStringLiteral("%1_%2").arg(safeKey, isOutgoing ? QStringLiteral("out") : QStringLiteral("in")),
        QStringLiteral("%1 %2").arg(nice, dirTag)
    };
}
} // namespace

ArtifactEditorWidget::ArtifactEditorWidget(WorkspaceService* workspace,
                                           const QString& artifactId,
                                           bool allowDetachButton,
                                           QWidget* parent)
    : QWidget(parent),
      m_ws(workspace),
      m_artifactId(artifactId),
      m_allowDetach(allowDetachButton) {
    if (m_ws && m_ws->isOpen()) {
        if (const auto sum = m_ws->index().findArtifact(m_artifactId)) {
            m_type = sum->type;
            m_ownerProjectPath = sum->projectPath;
        }
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    // Clean IBM ELM-style Top Identity & Action Bar (native OS QPalette, flat bottom separator)
    auto* topBar = new QWidget(this);
    auto* topBarOuter = new QVBoxLayout(topBar);
    topBarOuter->setContentsMargins(0, 0, 0, 0);
    topBarOuter->setSpacing(6);

    auto* topLay = new QHBoxLayout();
    topLay->setContentsMargins(4, 2, 4, 2);
    topLay->setSpacing(10);

    m_headerIcon = new QLabel(topBar);
    m_headerIcon->setFixedSize(28, 28);
    m_headerIcon->setAlignment(Qt::AlignCenter);
    topLay->addWidget(m_headerIcon, 0, Qt::AlignVCenter);

    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(1);

    m_headerId = new QLabel(QStringLiteral("%1   •   %2").arg(m_artifactId, tr("Read-Only")), topBar);
    m_headerId->setObjectName(QStringLiteral("ArtifactHeaderId"));
    QFont idf = m_headerId->font();
    idf.setPointSizeF(std::max(8.5, idf.pointSizeF() - 0.5));
    m_headerId->setFont(idf);
    m_headerId->setForegroundRole(QPalette::PlaceholderText);
    m_headerId->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_headerTitle = new QLabel(m_artifactId, topBar);
    m_headerTitle->setObjectName(QStringLiteral("ArtifactHeaderTitle"));
    QFont tf = m_headerTitle->font();
    tf.setPointSizeF(tf.pointSizeF() + 3.5);
    tf.setBold(true);
    m_headerTitle->setFont(tf);
    m_headerTitle->setWordWrap(true);
    m_headerTitle->setTextInteractionFlags(Qt::TextSelectableByMouse);

    titleCol->addWidget(m_headerId);
    titleCol->addWidget(m_headerTitle);
    topLay->addLayout(titleCol, 1);

    m_btnEdit = new QPushButton(IconProvider::editPage(), tr("Edit"), topBar);
    m_btnEdit->setToolTip(tr("Unlock fields to edit this artifact"));
    topLay->addWidget(m_btnEdit);

    m_btnSave = new QPushButton(IconProvider::save(), tr("Save Changes"), topBar);
    m_btnSave->setDefault(true);
    topLay->addWidget(m_btnSave);

    m_btnCancel = new QPushButton(tr("Cancel"), topBar);
    topLay->addWidget(m_btnCancel);

    if (m_allowDetach) {
        QIcon locateIcon = IconProvider::search();
        QString locateText = tr("Show in View");
        switch (m_type) {
        case ArtifactType::Requirement:
            locateIcon = IconProvider::requirements();
            locateText = tr("Show in Requirements");
            break;
        case ArtifactType::WorkItem:
            locateIcon = IconProvider::tasks();
            locateText = tr("Show in Plans && Tasks");
            break;
        case ArtifactType::TestCase:
            locateIcon = IconProvider::tests();
            locateText = tr("Show in Tests");
            break;
        case ArtifactType::FmeaItem:
            locateIcon = IconProvider::fmea();
            locateText = tr("Show in FMEA");
            break;
        default:
            break;
        }
        auto* btnLocate = new QPushButton(locateIcon, locateText, topBar);
        btnLocate->setToolTip(tr("Switch to this artifact's module tab and select its row"));
        topLay->addWidget(btnLocate);
        connect(btnLocate, &QPushButton::clicked, this, [this]() {
            emit requestLocateInModule(m_artifactId);
        });

        auto* btnDetach = new QPushButton(IconProvider::dashboard(), tr("Separate Window"), topBar);
        btnDetach->setToolTip(tr("Detach this artifact into an independent window for side-by-side comparison."));
        topLay->addWidget(btnDetach);
        connect(btnDetach, &QPushButton::clicked, this, [this]() {
            emit requestDetachWindow(m_artifactId);
        });
    }

    auto* btnDelete = new QPushButton(IconProvider::del(), tr("Delete"), topBar);
    topLay->addWidget(btnDelete);

    topBarOuter->addLayout(topLay);
    auto* topSep = new QFrame(topBar);
    topSep->setFrameShape(QFrame::HLine);
    topSep->setFrameShadow(QFrame::Plain);
    topSep->setForegroundRole(QPalette::Mid);
    topBarOuter->addWidget(topSep);

    root->addWidget(topBar);

    // Inline Validation Banner (hidden when valid)
    m_validationBanner = new QLabel(this);
    m_validationBanner->setWordWrap(true);
    m_validationBanner->setFrameShape(QFrame::Box);
    m_validationBanner->setMargin(6);
    m_validationBanner->setVisible(false);
    root->addWidget(m_validationBanner);

    m_tabs = new QTabWidget(this);
    root->addWidget(m_tabs, 1);

    switch (m_type) {
    case ArtifactType::WorkItem:
        buildWorkItemUi();
        break;
    case ArtifactType::Requirement:
        buildRequirementUi();
        break;
    case ArtifactType::TestCase:
        buildTestCaseUi();
        break;
    case ArtifactType::FmeaItem:
        buildFmeaItemUi();
        break;
    default:
        buildWorkItemUi();
        break;
    }

    if (m_tagsEditor) {
        connect(m_tagsEditor, &TagEditorWidget::tagsChanged, this, [this](const QStringList&) {
            clearValidationBanner();
        });
    }

    appendTraceabilityAndAttachmentsTabs();
    applySettings();
    loadData();
    setEditMode(!AppSettings::editorReadOnlyDefault()); // Open read-only by default unless configured otherwise

    connect(m_btnEdit, &QPushButton::clicked, this, [this]() { setEditMode(true); });
    connect(m_btnCancel, &QPushButton::clicked, this, [this]() {
        loadData();
        setEditMode(false);
    });
    connect(m_btnSave, &QPushButton::clicked, this, [this]() {
        if (validateAndSave()) setEditMode(false);
    });
    connect(btnDelete, &QPushButton::clicked, this, &ArtifactEditorWidget::deleteArtifact);

    if (m_ws) {
        connect(m_ws, &WorkspaceService::workspaceChanged, this, [this]() {
            if (!m_ws || !m_ws->isOpen()) return;
            refreshTraceabilityAndAttachments();
            reloadHistory();
        });
    }
}

ArtifactEditorWidget* ArtifactEditorWidget::openDetachedWindow(WorkspaceService* workspace,
                                                               const QString& artifactId,
                                                               QWidget* parentWindow) {
    auto* dlg = new QDialog(parentWindow, Qt::Window);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->resize(980, 720);
    auto* lay = new QVBoxLayout(dlg);
    lay->setContentsMargins(0, 0, 0, 0);
    auto* editor = new ArtifactEditorWidget(workspace, artifactId, false, dlg);
    lay->addWidget(editor);
    dlg->setWindowTitle(editor->tabTitle());
    if (AppSettings::editorTabShowIcon()) dlg->setWindowIcon(editor->tabIcon());
    connect(editor, &ArtifactEditorWidget::artifactSaved, dlg, [dlg, editor]() {
        dlg->setWindowTitle(editor->tabTitle());
        dlg->setWindowIcon(AppSettings::editorTabShowIcon() ? editor->tabIcon() : QIcon());
    });
    connect(editor, &ArtifactEditorWidget::artifactDeleted, dlg, &QDialog::close);
    dlg->show();
    return editor;
}

QString ArtifactEditorWidget::tabTitle() const {
    if (m_ws && m_ws->isOpen()) {
        if (const auto sum = m_ws->index().findArtifact(m_artifactId)) {
            QString prefix;
            if (AppSettings::editorTabShowType()) {
                const QString typeLabel = (sum->type == ArtifactType::WorkItem && !sum->subType.trimmed().isEmpty())
                    ? workItemTypeDisplayName(sum->subType)
                    : artifactTypeDisplayName(sum->type);
                if (!typeLabel.isEmpty()) {
                    prefix = QStringLiteral("%1 - ").arg(typeLabel);
                }
            }
            QString t = sum->title.trimmed();
            if (t.isEmpty()) return prefix + sum->id;
            if (AppSettings::editorTabHideId()) {
                return prefix + t;
            }
            return prefix + QStringLiteral("%1: %2").arg(sum->id, t);
        }
    }
    return m_artifactId;
}

QString ArtifactEditorWidget::tabToolTip() const {
    if (m_ws && m_ws->isOpen()) {
        if (const auto sum = m_ws->index().findArtifact(m_artifactId)) {
            return sum->title.trimmed().isEmpty()
                ? sum->id
                : QStringLiteral("%1: %2").arg(sum->id, sum->title.trimmed());
        }
    }
    return m_artifactId;
}

QIcon ArtifactEditorWidget::tabIcon() const {
    if (m_ws && m_ws->isOpen()) {
        if (const auto sum = m_ws->index().findArtifact(m_artifactId)) {
            return IconProvider::artifactType(sum->type, sum->subType);
        }
    }
    return {};
}

void ArtifactEditorWidget::reload() {
    loadData();
}

void ArtifactEditorWidget::applySettings() {
    for (auto* tw : findChildren<QTableWidget*>()) {
        styleCompactTable(tw);
    }
    refreshEditorAutoTags();
}

void ArtifactEditorWidget::refreshEditorAutoTags() {
    if (!m_tagsEditor || !m_ws || !m_ws->isOpen()) return;
    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    const bool hasAnyLink = linkSummary.linkedIds.contains(m_artifactId);
    const bool hasSuspectLink = linkSummary.suspectIds.contains(m_artifactId);

    QList<TagBadge> autoTags;
    if (m_type == ArtifactType::WorkItem) {
        if (const auto wOpt = m_ws->repo().loadWorkItem(m_ownerProjectPath, m_artifactId)) {
            autoTags = AutoTagEngine::evaluateWorkItem(*wOpt, tagCfg, hasAnyLink, hasSuspectLink);
        }
    } else if (m_type == ArtifactType::Requirement) {
        if (const auto rOpt = m_ws->repo().loadRequirement(m_ownerProjectPath, m_artifactId)) {
            autoTags = AutoTagEngine::evaluateRequirement(*rOpt, tagCfg, hasAnyLink, hasSuspectLink);
        }
    } else if (m_type == ArtifactType::TestCase) {
        if (const auto tcOpt = m_ws->repo().loadTestCase(m_ownerProjectPath, m_artifactId)) {
            autoTags = AutoTagEngine::evaluateTestCase(*tcOpt, tagCfg, hasAnyLink, hasSuspectLink);
        }
    } else if (m_type == ArtifactType::FmeaItem) {
        if (const auto fOpt = m_ws->repo().loadFmeaItem(m_ownerProjectPath, m_artifactId)) {
            autoTags = AutoTagEngine::evaluateFmeaItem(*fOpt, tagCfg, hasAnyLink, hasSuspectLink);
        }
    }
    m_tagsEditor->setAutoTags(autoTags);
    m_tagsEditor->setSuggestions(m_ws->collectAllManualTags());
}

void ArtifactEditorWidget::showValidationError(const QString& msg, QWidget* focusTarget, int tabIndex) {
    m_validationBanner->setText(tr("Cannot save — %1").arg(msg));
    QPalette pal = m_validationBanner->palette();
    pal.setColor(QPalette::Window, QColor(255, 215, 215));
    pal.setColor(QPalette::WindowText, Qt::black);
    m_validationBanner->setAutoFillBackground(true);
    m_validationBanner->setPalette(pal);
    m_validationBanner->setVisible(true);
    if (tabIndex >= 0 && tabIndex < m_tabs->count()) {
        m_tabs->setCurrentIndex(tabIndex);
    }
    if (focusTarget) focusTarget->setFocus();
}

void ArtifactEditorWidget::clearValidationBanner() {
    m_validationBanner->setVisible(false);
}

namespace {

void setFormRowLabel(QFormLayout* form, QWidget* field, const QString& text) {
    if (!form || !field) return;
    if (auto* lbl = qobject_cast<QLabel*>(form->labelForField(field))) {
        lbl->setText(text);
    }
}

QScrollArea* wrapInScrollArea(QWidget* content, QWidget* parent) {
    auto* sa = new QScrollArea(parent);
    sa->setWidgetResizable(true);
    sa->setFrameShape(QFrame::NoFrame);
    sa->setWidget(content);
    return sa;
}

} // namespace

void ArtifactEditorWidget::captureDynamicFields(DynamicFieldsSection& sec) {
    for (auto it = sec.widgets.cbegin(); it != sec.widgets.cend(); ++it) {
        QString val;
        if (auto* le = qobject_cast<QLineEdit*>(it.value())) {
            val = le->text().trimmed();
        } else if (auto* cb = qobject_cast<QComboBox*>(it.value())) {
            val = cb->currentText().trimmed();
        } else if (auto* te = qobject_cast<QTextEdit*>(it.value())) {
            val = te->toPlainText().trimmed();
        }
        if (val.isEmpty()) {
            sec.backingValues.remove(it.key());
        } else {
            sec.backingValues.insert(it.key(), val);
        }
    }
}

void ArtifactEditorWidget::rebuildDynamicFields(DynamicFieldsSection& sec,
                                                const QString& title,
                                                const QString& guidance,
                                                const QList<ArtifactFieldDef>& defs) {
    if (!sec.box || !sec.form) return;
    captureDynamicFields(sec);
    sec.widgets.clear();
    while (sec.form->rowCount() > 0) {
        sec.form->removeRow(0);
    }
    sec.box->setTitle(title);
    if (sec.caption) {
        sec.caption->setText(guidance);
        sec.caption->setVisible(!guidance.isEmpty());
    }

    for (const auto& def : defs) {
        QWidget* editor = nullptr;
        const QString val = sec.backingValues.value(def.key);
        if (def.kind == SchemaFieldKind::ComboBox) {
            auto* cb = new QComboBox(sec.box);
            cb->setEditable(true);
            cb->addItem(QString());
            cb->addItems(def.options);
            cb->setCurrentText(val);
            cb->setEnabled(m_isEditing);
            editor = cb;
        } else if (def.kind == SchemaFieldKind::TextEdit) {
            auto* te = new QTextEdit(sec.box);
            te->setMaximumHeight(68);
            te->setPlaceholderText(def.placeholder);
            te->setPlainText(val);
            te->setReadOnly(!m_isEditing);
            editor = te;
        } else {
            auto* le = new QLineEdit(sec.box);
            le->setPlaceholderText(def.placeholder);
            le->setText(val);
            le->setReadOnly(!m_isEditing);
            editor = le;
        }
        editor->setObjectName(QStringLiteral("DynField_%1").arg(def.key));
        if (!def.tooltip.isEmpty()) editor->setToolTip(def.tooltip);
        sec.form->addRow(def.label, editor);
        sec.widgets.insert(def.key, editor);
    }
    sec.box->setVisible(!defs.isEmpty());
}

QMap<QString, QString> ArtifactEditorWidget::collectDynamicFields(DynamicFieldsSection& sec) {
    captureDynamicFields(sec);
    return sec.backingValues;
}

// ---------------------------------------------------------------------------
// 1. Work Item UI (Type-Unique Templates: Epic / Feature / Story / Task / Defect / ChangeRequest)
// ---------------------------------------------------------------------------
void ArtifactEditorWidget::buildWorkItemUi() {
    // Tab 0: Overview (dynamically adapts fields, labels, and narrative boxes per WorkItemType)
    auto* t0Inner = new QWidget();
    auto* t0Lay = new QVBoxLayout(t0Inner);
    t0Lay->setSpacing(8);

    auto* detailsBox = new QGroupBox(tr("Details"), t0Inner);
    auto* detailsLay = new QVBoxLayout(detailsBox);
    m_wiGuidanceLbl = makeHelperCaption(QString(), detailsBox);
    detailsLay->addWidget(m_wiGuidanceLbl);

    auto* cols = new QHBoxLayout();
    m_wiFormL = new QFormLayout();
    m_wiFormR = new QFormLayout();
    m_wiFormL->setSpacing(6);
    m_wiFormR->setSpacing(6);

    m_wiSummary = new QLineEdit(detailsBox);
    m_wiType = new QComboBox(detailsBox);
    for (const QString& code : safeWorkItemTypes()) {
        m_wiType->addItem(IconProvider::workItemType(code), workItemTypeDisplayName(code), code);
    }

    m_wiParent = new QComboBox(detailsBox);
    m_wiParent->setEditable(true);
    m_wiParent->setToolTip(tr("Optional parent work item in the engineering hierarchy."));

    m_wiDiscipline = new QComboBox(detailsBox); m_wiDiscipline->setEditable(true);
    m_wiSubsystem = new QComboBox(detailsBox);  m_wiSubsystem->setEditable(true);

    // Type-specific left-column fields
    m_wiSponsor = new QLineEdit(detailsBox);
    m_wiSponsor->setPlaceholderText(tr("Executive sponsor, program lead, or customer stakeholder"));
    m_wiStakeholders = new QLineEdit(detailsBox);
    m_wiStakeholders->setPlaceholderText(tr("Target users, subsystems, or downstream teams"));
    m_wiActivityType = new QComboBox(detailsBox);
    m_wiActivityType->setEditable(true);
    m_wiActivityType->addItem(QString());
    m_wiActivityType->addItems(workItemActivityTypes());
    m_wiDeliverable = new QLineEdit(detailsBox);
    m_wiDeliverable->setPlaceholderText(tr("e.g., STEP assembly + drawing Rev B, reviewed PR, test report"));
    m_wiDetectionPhase = new QComboBox(detailsBox);
    m_wiDetectionPhase->setEditable(true);
    m_wiDetectionPhase->addItem(QString());
    m_wiDetectionPhase->addItems(workItemDetectionPhases());
    m_wiReproducibility = new QComboBox(detailsBox);
    m_wiReproducibility->setEditable(true);
    m_wiReproducibility->addItem(QString());
    m_wiReproducibility->addItems(workItemReproducibilities());
    m_wiChangeClass = new QComboBox(detailsBox);
    m_wiChangeClass->setEditable(true);
    m_wiChangeClass->addItem(QString());
    m_wiChangeClass->addItems(workItemChangeClasses());
    m_wiChangeUrgency = new QComboBox(detailsBox);
    m_wiChangeUrgency->setEditable(true);
    m_wiChangeUrgency->addItem(QString());
    m_wiChangeUrgency->addItems(workItemChangeUrgencies());

    m_metaProject = makeReadOnlyValueLabel(detailsBox);
    m_metaVersion = makeReadOnlyValueLabel(detailsBox);

    m_wiFormL->addRow(tr("Title / Summary *:"), m_wiSummary);
    m_wiFormL->addRow(tr("Work Item Type *:"), m_wiType);
    m_wiFormL->addRow(tr("Parent Work Item:"), m_wiParent);
    m_wiFormL->addRow(tr("Engineering Discipline:"), m_wiDiscipline);
    m_wiFormL->addRow(tr("Subsystem / Component:"), m_wiSubsystem);
    m_wiFormL->addRow(tr("Executive Sponsor:"), m_wiSponsor);
    m_wiFormL->addRow(tr("Target Stakeholders:"), m_wiStakeholders);
    m_wiFormL->addRow(tr("Activity Type:"), m_wiActivityType);
    m_wiFormL->addRow(tr("Expected Deliverable:"), m_wiDeliverable);
    m_wiFormL->addRow(tr("Detection Phase:"), m_wiDetectionPhase);
    m_wiFormL->addRow(tr("Reproducibility:"), m_wiReproducibility);
    m_wiFormL->addRow(tr("Change Class:"), m_wiChangeClass);
    m_wiFormL->addRow(tr("Change Urgency:"), m_wiChangeUrgency);
    m_wiFormL->addRow(tr("Project:"), m_metaProject);
    m_wiFormL->addRow(tr("Version:"), m_metaVersion);

    // Right column fields
    m_wiStatus = new QComboBox(detailsBox);
    m_wiResolution = new QComboBox(detailsBox);
    m_wiResolution->addItems(workItemResolutions());
    m_wiPriority = new QComboBox(detailsBox);
    m_wiPriority->addItems(workItemPriorities());
    m_wiSeverity = new QComboBox(detailsBox);
    m_wiSeverity->addItems(workItemSeverities());
    m_wiOwner = new QLineEdit(detailsBox);
    m_wiOwner->setPlaceholderText(tr("Assigned engineer or team member"));
    m_wiTaskReviewers = new QLineEdit(detailsBox);
    m_wiTaskReviewers->setPlaceholderText(tr("Comma-separated peer reviewers / verifiers"));
    m_wiCreator = new QLineEdit(detailsBox);
    m_wiCreator->setPlaceholderText(tr("Engineer who reported or requested this item"));
    m_wiFoundIn = new QLineEdit(detailsBox);
    m_wiFoundIn->setPlaceholderText(tr("Hardware revision or software/firmware build where observed"));
    m_wiAffectedBaseline = new QLineEdit(detailsBox);
    m_wiAffectedBaseline->setPlaceholderText(tr("e.g., BL-CDR-2026 / PCB Rev B / FW v1.4"));
    m_wiRelease = new QLineEdit(detailsBox);
    m_wiRelease->setPlaceholderText(tr("e.g., Release v2.0 / Proto Batch 2 / Serial #005+"));
    m_wiMilestone = new QComboBox(detailsBox);
    m_wiMilestone->setEditable(true);
    m_metaUpdated = makeReadOnlyValueLabel(detailsBox);

    m_wiFormR->addRow(tr("Workflow Status *:"), m_wiStatus);
    m_wiFormR->addRow(tr("Resolution:"), m_wiResolution);
    m_wiFormR->addRow(tr("Priority *:"), m_wiPriority);
    m_wiFormR->addRow(tr("Impact Severity *:"), m_wiSeverity);
    m_wiFormR->addRow(tr("Assigned Owner:"), m_wiOwner);
    m_wiFormR->addRow(tr("Reviewer / Verifier:"), m_wiTaskReviewers);
    m_wiFormR->addRow(tr("Reported By:"), m_wiCreator);
    m_wiFormR->addRow(tr("Observed in Build/Rev:"), m_wiFoundIn);
    m_wiFormR->addRow(tr("Affected Baseline / Rev:"), m_wiAffectedBaseline);
    m_wiFormR->addRow(tr("Target Release / Effectivity:"), m_wiRelease);
    m_wiFormR->addRow(tr("Target Milestone:"), m_wiMilestone);
    m_wiFormR->addRow(tr("Last Updated:"), m_metaUpdated);

    cols->addLayout(m_wiFormL, 1);
    cols->addLayout(m_wiFormR, 1);
    detailsLay->addLayout(cols);
    m_tagsEditor = new TagEditorWidget(detailsBox);
    auto* wiTagsForm = new QFormLayout();
    wiTagsForm->addRow(tr("Tags:"), m_tagsEditor);
    detailsLay->addLayout(wiTagsForm);
    t0Lay->addWidget(detailsBox);

    // Story-only: Structured User Story (As a ... So that ...)
    m_wiStoryBox = new QGroupBox(tr("User Story Statement"), t0Inner);
    m_wiStoryBox->setObjectName(QStringLiteral("WorkItemUserStoryBox"));
    auto* storyForm = new QFormLayout(m_wiStoryBox);
    m_wiUserRole = new QLineEdit(m_wiStoryBox);
    m_wiUserRole->setPlaceholderText(tr("e.g., Controls Engineer, Driver, Trackside Technician, QA Lead"));
    m_wiUserBenefit = new QLineEdit(m_wiStoryBox);
    m_wiUserBenefit->setPlaceholderText(tr("e.g., thermal faults are isolated before cell damage occurs"));
    storyForm->addRow(tr("As a (Role / Persona):"), m_wiUserRole);
    storyForm->addRow(tr("So that (Outcome / Value):"), m_wiUserBenefit);
    t0Lay->addWidget(m_wiStoryBox);

    // Shared Description box (title & placeholder adapt per type)
    m_wiDescBox = new QGroupBox(tr("Description"), t0Inner);
    auto* descLay = new QVBoxLayout(m_wiDescBox);
    m_wiDesc = new QTextEdit(m_wiDescBox);
    m_wiDesc->setMinimumHeight(90);
    descLay->addWidget(m_wiDesc);
    t0Lay->addWidget(m_wiDescBox, 1);

    // Epic-only: Lean Business Case & Scope Boundaries
    m_wiEpicCaseBox = new QGroupBox(tr("Lean Business Case && Scope Boundaries"), t0Inner);
    m_wiEpicCaseBox->setObjectName(QStringLiteral("WorkItemEpicBusinessCaseBox"));
    auto* epicCols = new QHBoxLayout(m_wiEpicCaseBox);
    auto* bcLay = new QVBoxLayout();
    bcLay->addWidget(new QLabel(tr("Business Case / Value Hypothesis:"), m_wiEpicCaseBox));
    m_wiBusinessCase = new QTextEdit(m_wiEpicCaseBox);
    m_wiBusinessCase->setMaximumHeight(95);
    m_wiBusinessCase->setPlaceholderText(tr("Expected system gain, weight/cost reduction, performance KPI, or competitive rationale..."));
    bcLay->addWidget(m_wiBusinessCase);
    auto* scLay = new QVBoxLayout();
    scLay->addWidget(new QLabel(tr("In-Scope / Out-of-Scope Boundaries:"), m_wiEpicCaseBox));
    m_wiScopeBoundaries = new QTextEdit(m_wiEpicCaseBox);
    m_wiScopeBoundaries->setMaximumHeight(95);
    m_wiScopeBoundaries->setPlaceholderText(tr("Explicitly list what is included and excluded from this epic..."));
    scLay->addWidget(m_wiScopeBoundaries);
    epicCols->addLayout(bcLay, 1);
    epicCols->addLayout(scLay, 1);
    t0Lay->addWidget(m_wiEpicCaseBox);

    // Feature-only: Benefit Hypothesis
    m_wiFeatureBenefitBox = new QGroupBox(tr("Benefit Hypothesis"), t0Inner);
    m_wiFeatureBenefitBox->setObjectName(QStringLiteral("WorkItemFeatureBenefitBox"));
    auto* fbLay = new QVBoxLayout(m_wiFeatureBenefitBox);
    m_wiBenefitHypothesis = new QTextEdit(m_wiFeatureBenefitBox);
    m_wiBenefitHypothesis->setMaximumHeight(85);
    m_wiBenefitHypothesis->setPlaceholderText(tr("Measurable engineering or user benefit expected when this feature is deployed..."));
    fbLay->addWidget(m_wiBenefitHypothesis);
    t0Lay->addWidget(m_wiFeatureBenefitBox);

    // ChangeRequest-only: Proposed Engineering Solution
    m_wiCrSolutionBox = new QGroupBox(tr("Proposed Engineering Solution"), t0Inner);
    m_wiCrSolutionBox->setObjectName(QStringLiteral("WorkItemChangeSolutionBox"));
    auto* crSolLay = new QVBoxLayout(m_wiCrSolutionBox);
    m_wiProposedSolution = new QTextEdit(m_wiCrSolutionBox);
    m_wiProposedSolution->setMaximumHeight(95);
    m_wiProposedSolution->setPlaceholderText(tr("Describe the proposed design, BOM, requirement, firmware, or process modification..."));
    crSolLay->addWidget(m_wiProposedSolution);
    t0Lay->addWidget(m_wiCrSolutionBox);

    m_wiTabOverview = wrapInScrollArea(t0Inner, m_tabs);
    m_wiTabOverviewIdx = m_tabs->addTab(m_wiTabOverview, IconProvider::tasks(), tr("Overview && Scope"));

    // Tab 1 (Defect-ONLY): Reproduction & 8D Root Cause Analysis
    m_wiTabDefectCapa = new QWidget(m_tabs);
    m_wiTabDefectCapa->setObjectName(QStringLiteral("WorkItemDefectCapaTab"));
    auto* capaLay = new QHBoxLayout(m_wiTabDefectCapa);

    auto* reproBox = new QGroupBox(tr("Environment, Reproduction && Containment"), m_wiTabDefectCapa);
    auto* fRepro = new QFormLayout(reproBox);
    m_wiEnv = new QTextEdit(reproBox); m_wiEnv->setMaximumHeight(75);
    m_wiEnv->setPlaceholderText(tr("Hardware setup, firmware/OS version, supply voltage, ambient temp..."));
    m_wiRepro = new QTextEdit(reproBox);
    m_wiRepro->setPlaceholderText(tr("1. Power unit at 24V...\n2. Trigger fault condition...\n3. Observe error code..."));
    m_wiWorkaround = new QTextEdit(reproBox); m_wiWorkaround->setMaximumHeight(80);
    m_wiWorkaround->setPlaceholderText(tr("Immediate containment action or temporary operational workaround..."));
    fRepro->addRow(tr("Test Environment:"), m_wiEnv);
    fRepro->addRow(tr("Steps to Reproduce:"), m_wiRepro);
    fRepro->addRow(tr("Containment / Workaround:"), m_wiWorkaround);

    auto* rcaBox = new QGroupBox(tr("Root Cause Analysis && CAPA (8D)"), m_wiTabDefectCapa);
    auto* fRca = new QFormLayout(rcaBox);
    m_wiRootCause = new QTextEdit(rcaBox);
    m_wiRootCause->setPlaceholderText(tr("Underlying physical, logical, or process root cause (5-Why / Fault Tree)..."));
    m_wiCorrective = new QTextEdit(rcaBox);
    m_wiCorrective->setPlaceholderText(tr("Permanent corrective and preventive action implemented to eliminate recurrence..."));
    fRca->addRow(tr("Root Cause Analysis:"), m_wiRootCause);
    fRca->addRow(tr("Corrective && Preventive Action:"), m_wiCorrective);

    capaLay->addWidget(reproBox, 1);
    capaLay->addWidget(rcaBox, 1);
    m_wiTabDefectCapaIdx = m_tabs->addTab(m_wiTabDefectCapa, IconProvider::workItemType(QStringLiteral("Defect")),
                                          tr("Reproduction && 8D Root Cause"));

    // Tab 2 (ChangeRequest-ONLY): Impact Assessment & CCB Governance (Windchill / Arena ECR/ECO)
    m_wiTabChangeControl = new QWidget(m_tabs);
    m_wiTabChangeControl->setObjectName(QStringLiteral("WorkItemChangeControlTab"));
    auto* crLay = new QHBoxLayout(m_wiTabChangeControl);

    auto* impBox = new QGroupBox(tr("Multi-Discipline Impact Assessment"), m_wiTabChangeControl);
    auto* fImp = new QFormLayout(impBox);
    m_wiAffectedItems = new QTextEdit(impBox); m_wiAffectedItems->setMaximumHeight(90);
    m_wiAffectedItems->setPlaceholderText(tr("Affected parts, drawings, BOM assemblies, firmware modules, test cases, or specs..."));
    m_wiTechImpact = new QTextEdit(impBox);
    m_wiTechImpact->setPlaceholderText(tr("Impact on form/fit/function, safety (ASIL/FMEA), EMC/thermal, interchangeability, and existing inventory..."));
    m_wiCostImpact = new QLineEdit(impBox);
    m_wiCostImpact->setPlaceholderText(tr("e.g., +$450 NRE tooling, -$8/unit BOM delta"));
    m_wiSchedImpact = new QLineEdit(impBox);
    m_wiSchedImpact->setPlaceholderText(tr("e.g., +4 engineering days, no milestone slip"));
    fImp->addRow(tr("Affected Items / Docs / BOM:"), m_wiAffectedItems);
    fImp->addRow(tr("Technical && Safety Impact:"), m_wiTechImpact);
    fImp->addRow(tr("Cost Impact:"), m_wiCostImpact);
    fImp->addRow(tr("Schedule Impact:"), m_wiSchedImpact);

    auto* ccbBox = new QGroupBox(tr("Change Control Board (CCB) Governance"), m_wiTabChangeControl);
    auto* fCcb = new QFormLayout(ccbBox);
    m_wiCcbDecision = new QComboBox(ccbBox);
    m_wiCcbDecision->setEditable(true);
    m_wiCcbDecision->addItems(workItemCcbDecisions());
    m_wiCrReviewers = new QLineEdit(ccbBox);
    m_wiCrReviewers->setPlaceholderText(tr("Comma-separated CCB voting members / approvers"));
    m_wiCcbDate = new QLineEdit(ccbBox);
    m_wiCcbDate->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    m_wiCcbNotes = new QTextEdit(ccbBox);
    m_wiCcbNotes->setPlaceholderText(tr("CCB decision rationale, approval conditions, or required follow-up actions..."));
    fCcb->addRow(tr("CCB Disposition:"), m_wiCcbDecision);
    fCcb->addRow(tr("CCB Approvers / Reviewers:"), m_wiCrReviewers);
    fCcb->addRow(tr("CCB Decision Date:"), m_wiCcbDate);
    fCcb->addRow(tr("CCB Rationale / Conditions:"), m_wiCcbNotes);

    crLay->addWidget(impBox, 1);
    crLay->addWidget(ccbBox, 1);
    m_wiTabChangeControlIdx = m_tabs->addTab(m_wiTabChangeControl, IconProvider::workItemType(QStringLiteral("ChangeRequest")),
                                             tr("Impact Assessment && CCB"));

    // Tab 3: Planning, Schedule, Effort & WSJF (rows & WSJF box adapt dynamically per type)
    m_wiTabPlanning = new QWidget(m_tabs);
    auto* planLay = new QHBoxLayout(m_wiTabPlanning);

    auto* schedBox = new QGroupBox(tr("Schedule, Iteration && Effort"), m_wiTabPlanning);
    m_wiSchedForm = new QFormLayout(schedBox);
    m_wiPi = new QComboBox(schedBox); m_wiPi->setEditable(true);
    m_wiSprint = new QComboBox(schedBox); m_wiSprint->setEditable(true);
    m_wiPoints = new QSpinBox(schedBox); m_wiPoints->setRange(0, 200);
    m_wiBudgetEstimate = new QLineEdit(schedBox);
    m_wiBudgetEstimate->setPlaceholderText(tr("e.g., $15,000 hardware / 240 eng-hours"));
    m_wiStart = new QLineEdit(schedBox); m_wiStart->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    m_wiDue = new QLineEdit(schedBox); m_wiDue->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    m_wiEstH = new QDoubleSpinBox(schedBox); m_wiEstH->setRange(0, 10000); m_wiEstH->setSuffix(tr(" h"));
    m_wiSpentH = new QDoubleSpinBox(schedBox); m_wiSpentH->setRange(0, 10000); m_wiSpentH->setSuffix(tr(" h"));
    m_wiRemH = new QDoubleSpinBox(schedBox); m_wiRemH->setRange(0, 10000); m_wiRemH->setSuffix(tr(" h"));
    m_wiPct = new QSpinBox(schedBox); m_wiPct->setRange(0, 100); m_wiPct->setSuffix(QStringLiteral("%"));

    m_wiSchedForm->addRow(tr("Development Cycle (PI):"), m_wiPi);
    m_wiSchedForm->addRow(tr("Sprint / Iteration:"), m_wiSprint);
    m_wiSchedForm->addRow(tr("Story / Effort Points:"), m_wiPoints);
    m_wiSchedForm->addRow(tr("Budget / Resource Estimate:"), m_wiBudgetEstimate);
    m_wiSchedForm->addRow(tr("Planned Start Date:"), m_wiStart);
    m_wiSchedForm->addRow(tr("Target Due Date:"), m_wiDue);
    m_wiSchedForm->addRow(tr("Estimated Effort:"), m_wiEstH);
    m_wiSchedForm->addRow(tr("Logged Effort:"), m_wiSpentH);
    m_wiSchedForm->addRow(tr("Remaining Effort:"), m_wiRemH);
    m_wiSchedForm->addRow(tr("Completion Percentage:"), m_wiPct);

    m_wiWsjfBox = new QGroupBox(tr("Objective Priority Calculator — WSJF (Cost of Delay / Effort)"), m_wiTabPlanning);
    m_wiWsjfBox->setObjectName(QStringLiteral("WorkItemWsjfBox"));
    auto* prioLay = new QVBoxLayout(m_wiWsjfBox);
    prioLay->addWidget(makeHelperCaption(
        tr("Portfolio & Program prioritization aid (SAFe WSJF): rank Epics and Features objectively by dividing Cost of Delay by relative Job Size."),
        m_wiWsjfBox));
    auto* fPrio = new QFormLayout();
    m_wiBv = new QSpinBox(m_wiWsjfBox); m_wiBv->setRange(1, 20);
    m_wiTc = new QSpinBox(m_wiWsjfBox); m_wiTc->setRange(1, 20);
    m_wiRr = new QSpinBox(m_wiWsjfBox); m_wiRr->setRange(1, 20);
    m_wiJs = new QSpinBox(m_wiWsjfBox); m_wiJs->setRange(1, 20);
    m_wiScoreLbl = new QLabel(QStringLiteral("3.00"), m_wiWsjfBox);
    QFont bf = m_wiScoreLbl->font(); bf.setBold(true); m_wiScoreLbl->setFont(bf);

    fPrio->addRow(tr("System / User Value (1-20):"), m_wiBv);
    fPrio->addRow(tr("Schedule Urgency (1-20):"), m_wiTc);
    fPrio->addRow(tr("Risk Reduction / Opportunity (1-20):"), m_wiRr);
    fPrio->addRow(tr("Relative Job Size (1-20):"), m_wiJs);
    fPrio->addRow(tr("Calculated WSJF Score:"), m_wiScoreLbl);
    prioLay->addLayout(fPrio);
    prioLay->addStretch();

    planLay->addWidget(schedBox, 1);
    planLay->addWidget(m_wiWsjfBox, 1);
    m_wiTabPlanningIdx = m_tabs->addTab(m_wiTabPlanning, IconProvider::calendar(), tr("Schedule && Effort"));

    auto updateScore = [this]() {
        WsjfScore s{m_wiBv->value(), m_wiTc->value(), m_wiRr->value(), m_wiJs->value()};
        m_wiScoreLbl->setText(QString::number(s.value(), 'f', 2));
    };
    connect(m_wiBv, &QSpinBox::valueChanged, this, updateScore);
    connect(m_wiTc, &QSpinBox::valueChanged, this, updateScore);
    connect(m_wiRr, &QSpinBox::valueChanged, this, updateScore);
    connect(m_wiJs, &QSpinBox::valueChanged, this, updateScore);

    // Tab 4: Acceptance Checklist & Engineering Notes (re-titled and contextualized per type)
    m_wiTabAcceptance = new QWidget(m_tabs);
    auto* accLay = new QVBoxLayout(m_wiTabAcceptance);

    m_wiAcBox = new QGroupBox(tr("Definition of Done / Acceptance Checklist"), m_wiTabAcceptance);
    auto* acLay = new QVBoxLayout(m_wiAcBox);
    m_wiAcCaption = makeHelperCaption(QString(), m_wiAcBox);
    acLay->addWidget(m_wiAcCaption);
    m_wiAcList = new QListWidget(m_wiAcBox);
    auto* acBtns = new QHBoxLayout();
    auto* btnAddAc = new QPushButton(tr("+ Add Criterion"), m_wiAcBox);
    auto* btnRemAc = new QPushButton(tr("Remove Selected"), m_wiAcBox);
    acBtns->addWidget(btnAddAc);
    acBtns->addWidget(btnRemAc);
    acBtns->addStretch();
    acLay->addWidget(m_wiAcList, 1);
    acLay->addLayout(acBtns);

    m_wiTechNotesLabel = new QLabel(tr("Engineering && Implementation Notes:"), m_wiTabAcceptance);
    m_wiTechNotes = new QTextEdit(m_wiTabAcceptance);
    acLay->addWidget(m_wiTechNotesLabel);
    acLay->addWidget(m_wiTechNotes, 1);

    accLay->addWidget(m_wiAcBox, 1);
    m_wiTabAcceptanceIdx = m_tabs->addTab(m_wiTabAcceptance, IconProvider::tests(), tr("Acceptance && Notes"));

    connect(btnAddAc, &QPushButton::clicked, this, [this]() {
        const QString txt = QInputDialog::getText(this, tr("Add Checklist Item"), tr("Verifiable condition or step:"));
        if (txt.trimmed().isEmpty()) return;
        auto* li = new QListWidgetItem(txt.trimmed(), m_wiAcList);
        li->setFlags(li->flags() | Qt::ItemIsUserCheckable);
        li->setCheckState(Qt::Unchecked);
    });
    connect(btnRemAc, &QPushButton::clicked, this, [this]() {
        delete m_wiAcList->takeItem(m_wiAcList->currentRow());
    });

    // Live layout morph whenever Work Item Type changes
    connect(m_wiType, &QComboBox::currentIndexChanged, this, [this]() {
        applyWorkItemTypeLayout(m_wiType->currentData().toString());
    });
}

void ArtifactEditorWidget::applyWorkItemTypeLayout(const QString& typeCode) {
    if (!m_wiFormL || !m_wiFormR || !m_wiSchedForm) return;

    const QString t = normalizeWorkItemType(typeCode);
    const WorkItemTypeProfile prof = workItemProfile(t);

    const bool isEpic    = (t == QLatin1String("Epic"));
    const bool isFeature = (t == QLatin1String("Feature"));
    const bool isStory   = (t == QLatin1String("Story"));
    const bool isTask    = (t == QLatin1String("Task"));
    const bool isDefect  = (t == QLatin1String("Defect"));
    const bool isCr      = (t == QLatin1String("ChangeRequest"));

    if (m_headerIcon) {
        m_headerIcon->setPixmap(IconProvider::workItemType(t).pixmap(28, 28));
    }
    if (m_wiGuidanceLbl) {
        m_wiGuidanceLbl->setText(prof.guidance);
    }

    // Dynamic labels & placeholders
    setFormRowLabel(m_wiFormL, m_wiSummary, prof.summaryLabel);
    m_wiSummary->setPlaceholderText(prof.summaryPlaceholder);
    setFormRowLabel(m_wiFormL, m_wiParent, prof.parentLabel);
    setFormRowLabel(m_wiFormR, m_wiCreator, isCr ? tr("Requested By:") : tr("Reported By:"));
    setFormRowLabel(m_wiFormR, m_wiRelease,
                    isDefect ? tr("Target Fix Build / Release:")
                             : (isCr ? tr("Target Effectivity / Cut-In:") : tr("Target Release / Build:")));
    setFormRowLabel(m_wiSchedForm, m_wiDue, isCr ? tr("Target Cut-In Date:") : tr("Target Due Date:"));
    setFormRowLabel(m_wiSchedForm, m_wiPoints, isStory ? tr("Story Points (Fibonacci):") : tr("Estimated Effort Points:"));

    // Left-column type-specific rows
    m_wiFormL->setRowVisible(m_wiSponsor, isEpic);
    m_wiFormL->setRowVisible(m_wiStakeholders, isFeature);
    m_wiFormL->setRowVisible(m_wiActivityType, isTask);
    m_wiFormL->setRowVisible(m_wiDeliverable, isTask);
    m_wiFormL->setRowVisible(m_wiDetectionPhase, isDefect);
    m_wiFormL->setRowVisible(m_wiReproducibility, isDefect);
    m_wiFormL->setRowVisible(m_wiChangeClass, isCr);
    m_wiFormL->setRowVisible(m_wiChangeUrgency, isCr);

    // Right-column type-specific rows
    m_wiFormR->setRowVisible(m_wiResolution, isDefect);
    m_wiFormR->setRowVisible(m_wiSeverity, isDefect);
    m_wiFormR->setRowVisible(m_wiTaskReviewers, isTask);
    m_wiFormR->setRowVisible(m_wiCreator, isDefect || isCr);
    m_wiFormR->setRowVisible(m_wiFoundIn, isDefect);
    m_wiFormR->setRowVisible(m_wiAffectedBaseline, isCr);
    m_wiFormR->setRowVisible(m_wiRelease, isEpic || isFeature || isDefect || isCr);

    // Narrative boxes on Tab 0
    m_wiStoryBox->setVisible(isStory);
    m_wiDescBox->setTitle(prof.descriptionTitle);
    m_wiDesc->setPlaceholderText(prof.descriptionPlaceholder);
    m_wiEpicCaseBox->setVisible(isEpic);
    m_wiFeatureBenefitBox->setVisible(isFeature);
    m_wiCrSolutionBox->setVisible(isCr);

    // Planning / Schedule tab rows & WSJF
    m_wiSchedForm->setRowVisible(m_wiPi, isEpic || isFeature || isStory);
    m_wiSchedForm->setRowVisible(m_wiSprint, isStory || isTask || isDefect);
    m_wiSchedForm->setRowVisible(m_wiPoints, isFeature || isStory);
    m_wiSchedForm->setRowVisible(m_wiBudgetEstimate, isEpic);
    m_wiSchedForm->setRowVisible(m_wiEstH, isTask || isDefect || isCr);
    m_wiSchedForm->setRowVisible(m_wiSpentH, isTask || isDefect || isCr);
    m_wiSchedForm->setRowVisible(m_wiRemH, isTask || isDefect || isCr);
    m_wiWsjfBox->setVisible(isEpic || isFeature);

    // Acceptance / Checklist tab labels
    m_wiAcBox->setTitle(prof.checklistTitle);
    m_wiAcCaption->setText(prof.checklistCaption);
    m_wiTechNotesLabel->setText(prof.notesLabel);
    m_wiTechNotes->setPlaceholderText(prof.notesPlaceholder);

    // Tab visibility & contextual titles (using setTabVisible keeps m_traceTabIndex stable!)
    if (m_tabs) {
        if (m_wiTabOverviewIdx >= 0) {
            m_tabs->setTabText(m_wiTabOverviewIdx, prof.primaryTabTitle);
            m_tabs->setTabIcon(m_wiTabOverviewIdx, IconProvider::workItemType(t));
        }
        if (m_wiTabDefectCapaIdx >= 0) {
            m_tabs->setTabVisible(m_wiTabDefectCapaIdx, isDefect);
        }
        if (m_wiTabChangeControlIdx >= 0) {
            m_tabs->setTabVisible(m_wiTabChangeControlIdx, isCr);
        }
        if (m_wiTabPlanningIdx >= 0) {
            QString planTitle = tr("Schedule && Effort");
            if (isEpic)         planTitle = tr("Roadmap && WSJF Value");
            else if (isFeature) planTitle = tr("Cycle Planning && WSJF");
            else if (isStory)   planTitle = tr("Sprint Planning");
            else if (isDefect)  planTitle = tr("Fix Schedule && Effort");
            else if (isCr)      planTitle = tr("Implementation && Rollout");
            m_tabs->setTabText(m_wiTabPlanningIdx, planTitle);
        }
        if (m_wiTabAcceptanceIdx >= 0) {
            QString accTitle = tr("Execution Checklist && Notes");
            if (isEpic)         accTitle = tr("MVP Exit Criteria && Strategy");
            else if (isFeature) accTitle = tr("Acceptance && Constraints");
            else if (isStory)   accTitle = tr("Acceptance Criteria");
            else if (isDefect)  accTitle = tr("Fix Verification && Notes");
            else if (isCr)      accTitle = tr("Cut-In Checklist && Notes");
            m_tabs->setTabText(m_wiTabAcceptanceIdx, accTitle);
        }

        // If the currently active tab just became hidden (e.g. switched Defect -> Task while on 8D tab), jump to Tab 0
        const int cur = m_tabs->currentIndex();
        if (cur >= 0 && !m_tabs->isTabVisible(cur)) {
            m_tabs->setCurrentIndex(0);
        }
    }

    // Refresh status dropdown with type-specific workflow statuses + project statuses (preserving current selection)
    if (m_wiStatus) {
        const QString currentStatus = m_wiStatus->currentText();
        const QSignalBlocker blocker(m_wiStatus);
        QStringList statuses = prof.recommendedStatuses;
        if (m_ws && m_ws->isOpen()) {
            if (const auto* projNode = m_ws->findProjectNode(m_ownerProjectPath)) {
                for (const QString& st : projNode->effectiveConfig.workItemStatuses) {
                    if (!statuses.contains(st)) statuses.append(st);
                }
            }
        }
        if (!currentStatus.isEmpty() && !statuses.contains(currentStatus)) {
            statuses.prepend(currentStatus);
        }
        m_wiStatus->clear();
        m_wiStatus->addItems(statuses);
        if (!currentStatus.isEmpty()) {
            m_wiStatus->setCurrentText(currentStatus);
        }
    }
}

// ---------------------------------------------------------------------------
// 2. Requirement UI (Heading vs Normative Requirement + Category-Specific Fields)
// ---------------------------------------------------------------------------
void ArtifactEditorWidget::buildRequirementUi() {
    auto* t1Inner = new QWidget();
    auto* t1Lay = new QVBoxLayout(t1Inner);
    t1Lay->setSpacing(8);

    auto* detailsBox = new QGroupBox(tr("Details"), t1Inner);
    auto* detailsLay = new QVBoxLayout(detailsBox);
    m_reqGuidanceLbl = makeHelperCaption(
        tr("Write an unambiguous, verifiable requirement. Use 'Parent Requirement' to organize hierarchical sub-requirements in the Document View."),
        detailsBox);
    detailsLay->addWidget(m_reqGuidanceLbl);

    auto* topForm = new QHBoxLayout();
    m_reqFormL = new QFormLayout();
    m_reqFormR = new QFormLayout();

    m_reqTitle = new QLineEdit(detailsBox);
    m_reqTitle->setPlaceholderText(tr("Short descriptive title (e.g., Overtemperature Automatic Cutoff)"));
    m_reqItemKind = new QComboBox(detailsBox);
    m_reqItemKind->addItem(IconProvider::reqItem(), tr("Requirement (Normative Item)"), QStringLiteral("Requirement"));
    m_reqItemKind->addItem(IconProvider::reqHeading(), tr("Section Heading (Structural Title)"), QStringLiteral("Heading"));
    m_reqSpec = new QComboBox(detailsBox);
    m_reqParent = new QComboBox(detailsBox);
    m_reqParent->setEditable(true);
    m_reqParent->setToolTip(tr("Optional parent requirement ID to nest this item as a child section (e.g., 1.1 under 1.0)."));
    m_reqVersion = new QLineEdit(detailsBox);
    m_reqVersion->setReadOnly(true);
    m_reqVersion->setToolTip(tr("Automatically incremented when content changes are saved."));
    m_reqStatus = new QComboBox(detailsBox); m_reqStatus->addItems(requirementStatuses());

    m_reqFormL->addRow(tr("Title *:"), m_reqTitle);
    m_reqFormL->addRow(tr("Item Kind:"), m_reqItemKind);
    m_reqFormL->addRow(tr("Specification Module:"), m_reqSpec);
    m_reqFormL->addRow(tr("Parent Requirement:"), m_reqParent);
    m_reqFormL->addRow(tr("Version *:"), m_reqVersion);
    m_reqFormL->addRow(tr("Lifecycle Status *:"), m_reqStatus);

    m_reqType = new QComboBox(detailsBox); m_reqType->addItems(requirementTypes());
    m_reqPriority = new QComboBox(detailsBox);
    for (const QString& code : requirementPriorities()) {
        m_reqPriority->addItem(requirementPriorityDisplayName(code), code);
    }
    m_reqDiscipline = new QComboBox(detailsBox); m_reqDiscipline->setEditable(true);
    m_reqSubsystem = new QComboBox(detailsBox); m_reqSubsystem->setEditable(true);
    m_reqSafety = new QComboBox(detailsBox);
    for (const QString& code : safetyIntegrityLevels()) {
        m_reqSafety->addItem(safetyLevelDisplayName(code), code);
    }
    m_metaProject = makeReadOnlyValueLabel(detailsBox);
    m_metaUpdated = makeReadOnlyValueLabel(detailsBox);

    m_reqFormR->addRow(tr("Requirement Category *:"), m_reqType);
    m_reqFormR->addRow(tr("Importance *:"), m_reqPriority);
    m_reqFormR->addRow(tr("Engineering Discipline:"), m_reqDiscipline);
    m_reqFormR->addRow(tr("Subsystem:"), m_reqSubsystem);
    m_reqFormR->addRow(tr("Safety Criticality:"), m_reqSafety);
    m_reqFormR->addRow(tr("Project:"), m_metaProject);
    m_reqFormR->addRow(tr("Last Updated:"), m_metaUpdated);

    topForm->addLayout(m_reqFormL, 1);
    topForm->addLayout(m_reqFormR, 1);
    detailsLay->addLayout(topForm);
    m_tagsEditor = new TagEditorWidget(detailsBox);
    auto* reqTagsForm = new QFormLayout();
    reqTagsForm->addRow(tr("Tags:"), m_tagsEditor);
    detailsLay->addLayout(reqTagsForm);
    t1Lay->addWidget(detailsBox);

    m_reqStmtBox = new QGroupBox(tr("Normative Requirement Statement *"), t1Inner);
    auto* stmtLay = new QVBoxLayout(m_reqStmtBox);
    stmtLay->addWidget(makeHelperCaption(
        tr("State clearly what the system or subsystem SHALL do under specific conditions, with measurable limits."), m_reqStmtBox));
    m_reqStatement = new QTextEdit(m_reqStmtBox);
    m_reqStatement->setMinimumHeight(85);
    m_reqStatement->setPlaceholderText(tr("Example: The battery controller SHALL open the main contactors within 500 ms whenever any cell temperature exceeds 60 °C."));
    stmtLay->addWidget(m_reqStatement);
    t1Lay->addWidget(m_reqStmtBox, 2);

    // Category-Specific Engineering Attributes (dynamically driven by reqType)
    m_reqDyn.box = new QGroupBox(tr("Category-Specific Engineering Attributes"), t1Inner);
    m_reqDyn.box->setObjectName(QStringLiteral("RequirementCategoryFieldsBox"));
    auto* reqDynLay = new QVBoxLayout(m_reqDyn.box);
    m_reqDyn.caption = makeHelperCaption(QString(), m_reqDyn.box);
    m_reqDyn.form = new QFormLayout();
    reqDynLay->addWidget(m_reqDyn.caption);
    reqDynLay->addLayout(m_reqDyn.form);
    t1Lay->addWidget(m_reqDyn.box);

    m_reqRatBox = new QGroupBox(tr("Engineering Rationale && Assumptions"), t1Inner);
    auto* ratLay = new QHBoxLayout(m_reqRatBox);
    m_reqRationale = new QTextEdit(m_reqRatBox);
    m_reqRationale->setMaximumHeight(85);
    m_reqRationale->setPlaceholderText(tr("Why is this requirement necessary? What hazard, physics constraint, or stakeholder need drives it?"));
    m_reqAssumptions = new QTextEdit(m_reqRatBox);
    m_reqAssumptions->setMaximumHeight(85);
    m_reqAssumptions->setPlaceholderText(tr("Assumptions or operating boundary conditions..."));
    ratLay->addWidget(m_reqRationale, 1);
    ratLay->addWidget(m_reqAssumptions, 1);
    t1Lay->addWidget(m_reqRatBox, 1);

    m_tabs->addTab(wrapInScrollArea(t1Inner, m_tabs), IconProvider::reqItem(), tr("Statement && Hierarchy"));

    // Tab 2: Verification & Governance
    auto* t2 = new QWidget(m_tabs);
    auto* fVer = new QFormLayout(t2);

    auto* vmBox = new QGroupBox(tr("Verification Methods * (Select at least one)"), t2);
    auto* vmLay = new QVBoxLayout(vmBox);
    m_reqVmTest = new QCheckBox(tr("Test — Direct measurement or functional execution under controlled stimulus"), vmBox);
    m_reqVmAnalysis = new QCheckBox(tr("Analysis — Engineering calculation, simulation (FEA/CFD/SPICE), or model proof"), vmBox);
    m_reqVmInspection = new QCheckBox(tr("Inspection — Direct physical, dimensional, or code/drawing review"), vmBox);
    m_reqVmDemo = new QCheckBox(tr("Demonstration — Qualitative operation showing expected behavior"), vmBox);
    vmLay->addWidget(m_reqVmTest);
    vmLay->addWidget(m_reqVmAnalysis);
    vmLay->addWidget(m_reqVmInspection);
    vmLay->addWidget(m_reqVmDemo);
    fVer->addRow(vmBox);

    auto* threshRow = new QHBoxLayout();
    m_reqTarget = new QLineEdit(t2); m_reqTarget->setPlaceholderText(tr("Target value (e.g., <= 500)"));
    m_reqTol = new QLineEdit(t2); m_reqTol->setPlaceholderText(tr("Tolerance (e.g., +/- 10)"));
    m_reqUnit = new QLineEdit(t2); m_reqUnit->setPlaceholderText(tr("Unit (e.g., ms, V, kg, °C)"));
    threshRow->addWidget(m_reqTarget);
    threshRow->addWidget(m_reqTol);
    threshRow->addWidget(m_reqUnit);
    fVer->addRow(tr("Acceptance Threshold:"), threshRow);

    m_reqSourceRef = new QLineEdit(t2);
    m_reqSourceRef->setPlaceholderText(tr("External standard, regulation clause, or customer document section"));
    m_reqRisk = new QComboBox(t2); m_reqRisk->addItems({QStringLiteral("Low"), QStringLiteral("Medium"), QStringLiteral("High")});
    m_reqOwner = new QLineEdit(t2);
    m_reqApprover = new QLineEdit(t2);

    fVer->addRow(tr("External Standard / Rule Reference:"), m_reqSourceRef);
    fVer->addRow(tr("Technical Risk Level:"), m_reqRisk);
    fVer->addRow(tr("Requirement Owner:"), m_reqOwner);
    fVer->addRow(tr("Approved By:"), m_reqApprover);

    m_reqVerTabIdx = m_tabs->addTab(t2, IconProvider::tests(), tr("Verification && Thresholds"));

    connect(m_reqItemKind, &QComboBox::currentIndexChanged, this, [this]() { applyRequirementTypeLayout(); });
    connect(m_reqType, &QComboBox::currentIndexChanged, this, [this]() { applyRequirementTypeLayout(); });
}

void ArtifactEditorWidget::applyRequirementTypeLayout() {
    if (!m_reqItemKind || !m_reqFormL || !m_reqFormR) return;
    const bool isHeading = (m_reqItemKind->currentData().toString() == QLatin1String("Heading"));
    const QString cat = m_reqType ? m_reqType->currentText() : QStringLiteral("Functional");

    if (m_headerIcon) {
        m_headerIcon->setPixmap((isHeading ? IconProvider::reqHeading() : IconProvider::reqItem()).pixmap(28, 28));
    }

    setFormRowLabel(m_reqFormL, m_reqTitle, isHeading ? tr("Section Heading Title *:") : tr("Title *:"));
    m_reqFormR->setRowVisible(m_reqType, !isHeading);
    m_reqFormR->setRowVisible(m_reqPriority, !isHeading);
    m_reqFormR->setRowVisible(m_reqSafety, !isHeading);

    if (m_reqStmtBox) m_reqStmtBox->setVisible(!isHeading);
    if (m_reqAssumptions) m_reqAssumptions->setVisible(!isHeading);

    if (m_reqRatBox) {
        m_reqRatBox->setTitle(isHeading ? tr("Section Overview / Introduction") : tr("Engineering Rationale && Assumptions"));
    }
    if (m_reqRationale) {
        m_reqRationale->setPlaceholderText(
            isHeading ? tr("Optional introductory context or scope overview for this specification section...")
                      : tr("Why is this requirement necessary? What hazard, physics constraint, or stakeholder need drives it?"));
    }
    if (m_reqGuidanceLbl) {
        m_reqGuidanceLbl->setText(
            isHeading ? tr("Structural Section Heading (DOORS Next / Polarion LiveDoc): Organizes child requirements into numbered chapters without carrying normative verification criteria.")
                      : tr("Write an unambiguous, verifiable requirement. Category-specific engineering attributes adapt automatically to the selected Requirement Category."));
    }

    if (m_tabs) {
        m_tabs->setTabText(0, isHeading ? tr("Section Heading") : tr("Statement && Hierarchy"));
        m_tabs->setTabIcon(0, isHeading ? IconProvider::reqHeading() : IconProvider::reqItem());
        if (m_reqVerTabIdx >= 0) {
            m_tabs->setTabVisible(m_reqVerTabIdx, !isHeading);
            if (isHeading && m_tabs->currentIndex() == m_reqVerTabIdx) {
                m_tabs->setCurrentIndex(0);
            }
        }
    }

    if (isHeading) {
        if (m_reqDyn.box) m_reqDyn.box->setVisible(false);
    } else {
        rebuildDynamicFields(m_reqDyn,
                             tr("%1 Requirement — Domain Attributes").arg(cat),
                             requirementCategoryGuidance(cat),
                             requirementCategoryFields(cat));
    }
}

// ---------------------------------------------------------------------------
// 3. Test Case UI (Execution-Method-Unique Configuration: Manual / Automated / HIL / Track)
// ---------------------------------------------------------------------------
void ArtifactEditorWidget::buildTestCaseUi() {
    // Tab 0: Details, Execution Configuration & Conditions
    auto* t1Inner = new QWidget();
    auto* t1Lay = new QVBoxLayout(t1Inner);
    t1Lay->setSpacing(8);

    auto* detailsBox = new QGroupBox(tr("Details"), t1Inner);
    auto* detailsLay = new QVBoxLayout(detailsBox);
    auto* cols = new QHBoxLayout();
    auto* fL = new QFormLayout();
    m_tcFormR = new QFormLayout();
    fL->setSpacing(6);
    m_tcFormR->setSpacing(6);

    m_tcTitle = new QLineEdit(detailsBox);
    m_tcTitle->setPlaceholderText(tr("e.g., Verify Contactor Opening Time Under Overtemperature"));
    m_tcSuite = new QComboBox(detailsBox);
    m_tcVersion = new QLineEdit(detailsBox);
    m_tcVersion->setReadOnly(true);
    m_tcStatus = new QComboBox(detailsBox); m_tcStatus->addItems(testCaseStatuses());
    m_tcImportance = new QComboBox(detailsBox); m_tcImportance->addItems({QStringLiteral("High"), QStringLiteral("Medium"), QStringLiteral("Low")});
    m_tcOwner = new QLineEdit(detailsBox);
    m_metaProject = makeReadOnlyValueLabel(detailsBox);
    m_metaUpdated = makeReadOnlyValueLabel(detailsBox);

    fL->addRow(tr("Title *:"), m_tcTitle);
    fL->addRow(tr("Test Suite:"), m_tcSuite);
    fL->addRow(tr("Version:"), m_tcVersion);
    fL->addRow(tr("Status *:"), m_tcStatus);
    fL->addRow(tr("Priority:"), m_tcImportance);
    fL->addRow(tr("Owner:"), m_tcOwner);
    fL->addRow(tr("Project:"), m_metaProject);
    fL->addRow(tr("Last Updated:"), m_metaUpdated);

    m_tcLevel = new QComboBox(detailsBox); m_tcLevel->addItems(testLevels());
    m_tcExecType = new QComboBox(detailsBox);
    for (const QString& code : testExecutionTypes()) {
        m_tcExecType->addItem(testExecutionTypeDisplayName(code), code);
    }
    m_tcDiscipline = new QComboBox(detailsBox); m_tcDiscipline->setEditable(true);
    m_tcSubsystem = new QComboBox(detailsBox); m_tcSubsystem->setEditable(true);
    m_tcDuration = new QSpinBox(detailsBox); m_tcDuration->setRange(1, 2880); m_tcDuration->setSuffix(tr(" min"));
    m_tcEquipment = new QLineEdit(detailsBox);
    m_tcEquipment->setPlaceholderText(tr("Oscilloscope, Programmable PSU, CAN Interface"));
    m_tcEnvCond = new QLineEdit(detailsBox);
    m_tcEnvCond->setPlaceholderText(tr("Ambient temp, supply voltage, load"));

    m_tcFormR->addRow(tr("Level *:"), m_tcLevel);
    m_tcFormR->addRow(tr("Execution Method *:"), m_tcExecType);
    m_tcFormR->addRow(tr("Discipline:"), m_tcDiscipline);
    m_tcFormR->addRow(tr("Subsystem:"), m_tcSubsystem);
    m_tcFormR->addRow(tr("Duration:"), m_tcDuration);
    m_tcFormR->addRow(tr("Equipment:"), m_tcEquipment);
    m_tcFormR->addRow(tr("Environment:"), m_tcEnvCond);

    cols->addLayout(fL, 1);
    cols->addLayout(m_tcFormR, 1);
    detailsLay->addLayout(cols);
    m_tagsEditor = new TagEditorWidget(detailsBox);
    auto* tcTagsForm = new QFormLayout();
    tcTagsForm->addRow(tr("Tags:"), m_tagsEditor);
    detailsLay->addLayout(tcTagsForm);
    t1Lay->addWidget(detailsBox);

    // Execution-Method-Specific Configuration box
    m_tcDyn.box = new QGroupBox(tr("Execution Method Configuration"), t1Inner);
    m_tcDyn.box->setObjectName(QStringLiteral("TestCaseExecutionFieldsBox"));
    auto* tcDynLay = new QVBoxLayout(m_tcDyn.box);
    m_tcDyn.caption = makeHelperCaption(QString(), m_tcDyn.box);
    m_tcDyn.form = new QFormLayout();
    tcDynLay->addWidget(m_tcDyn.caption);
    tcDynLay->addLayout(m_tcDyn.form);
    t1Lay->addWidget(m_tcDyn.box);

    auto* condRow = new QHBoxLayout();

    auto* preBox = new QGroupBox(tr("Preconditions"), t1Inner);
    auto* preLay = new QVBoxLayout(preBox);
    m_tcPrecond = new QTextEdit(preBox);
    m_tcPrecond->setMinimumHeight(75);
    preLay->addWidget(m_tcPrecond);

    auto* postBox = new QGroupBox(tr("Postconditions"), t1Inner);
    auto* postLay = new QVBoxLayout(postBox);
    m_tcPostcond = new QTextEdit(postBox);
    m_tcPostcond->setMinimumHeight(75);
    postLay->addWidget(m_tcPostcond);

    condRow->addWidget(preBox, 1);
    condRow->addWidget(postBox, 1);
    t1Lay->addLayout(condRow, 1);

    m_tabs->addTab(wrapInScrollArea(t1Inner, m_tabs), IconProvider::testCase(), tr("Details"));

    connect(m_tcExecType, &QComboBox::currentIndexChanged, this, [this]() { applyTestCaseExecutionLayout(); });

    // Tab 1: Test Steps
    auto* t2 = new QWidget(m_tabs);
    auto* stepLay = new QVBoxLayout(t2);
    auto* stepBtns = new QHBoxLayout();
    auto* btnAddStep = new QPushButton(IconProvider::add(), tr("Add Step"), t2);
    auto* btnMoveUp = new QPushButton(tr("Move Up"), t2);
    auto* btnMoveDown = new QPushButton(tr("Move Down"), t2);
    auto* btnRemStep = new QPushButton(IconProvider::del(), tr("Remove Step"), t2);
    stepBtns->addWidget(btnAddStep);
    stepBtns->addWidget(btnMoveUp);
    stepBtns->addWidget(btnMoveDown);
    stepBtns->addWidget(btnRemStep);
    stepBtns->addStretch();
    stepLay->addLayout(stepBtns);

    m_tcStepsTable = new QTableWidget(0, 3, t2);
    m_tcStepsTable->setHorizontalHeaderLabels({
        tr("Action *"),
        tr("Test Data"),
        tr("Expected Result *")
    });
    m_tcStepsTable->setAlternatingRowColors(true);
    configureInteractiveHeader(m_tcStepsTable->horizontalHeader(), 40);
    m_tcStepsTable->setColumnWidth(0, 260);
    m_tcStepsTable->setColumnWidth(1, 160);
    m_tcStepsTable->setColumnWidth(2, 260);
    stepLay->addWidget(m_tcStepsTable, 1);

    m_tabs->addTab(t2, IconProvider::tests(), tr("Test Steps"));

    // Tab 2: Execution History
    auto* t3 = new QWidget(m_tabs);
    auto* execLay = new QVBoxLayout(t3);
    m_tcExecTable = new QTableWidget(0, 7, t3);
    m_tcExecTable->setHorizontalHeaderLabels({
        tr("Execution ID"), tr("Test Plan"), tr("Build"), tr("Unit / Serial"),
        tr("Tester"), tr("Result"), tr("Date")
    });
    m_tcExecTable->setAlternatingRowColors(true);
    m_tcExecTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tcExecTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    configureInteractiveHeader(m_tcExecTable->horizontalHeader(), 40);
    m_tcExecTable->setColumnWidth(0, 110);
    m_tcExecTable->setColumnWidth(1, 220);
    m_tcExecTable->setColumnWidth(2, 100);
    m_tcExecTable->setColumnWidth(3, 100);
    m_tcExecTable->setColumnWidth(4, 110);
    m_tcExecTable->setColumnWidth(5, 100);
    m_tcExecTable->setColumnWidth(6, 130);
    execLay->addWidget(m_tcExecTable, 1);

    m_tabs->addTab(t3, IconProvider::testRun(), tr("Execution History"));

    connect(btnAddStep, &QPushButton::clicked, this, [this]() {
        const int r = m_tcStepsTable->rowCount();
        m_tcStepsTable->insertRow(r);
        m_tcStepsTable->setItem(r, 0, new QTableWidgetItem());
        m_tcStepsTable->setItem(r, 1, new QTableWidgetItem());
        m_tcStepsTable->setItem(r, 2, new QTableWidgetItem());
    });
    connect(btnRemStep, &QPushButton::clicked, this, [this]() {
        const int r = m_tcStepsTable->currentRow();
        if (r >= 0) m_tcStepsTable->removeRow(r);
    });
    auto swapRows = [this](int r1, int r2) {
        if (r1 < 0 || r2 < 0 || r1 >= m_tcStepsTable->rowCount() || r2 >= m_tcStepsTable->rowCount()) return;
        for (int c = 0; c < 3; ++c) {
            QString a = m_tcStepsTable->item(r1, c) ? m_tcStepsTable->item(r1, c)->text() : QString();
            QString b = m_tcStepsTable->item(r2, c) ? m_tcStepsTable->item(r2, c)->text() : QString();
            if (!m_tcStepsTable->item(r1, c)) m_tcStepsTable->setItem(r1, c, new QTableWidgetItem());
            if (!m_tcStepsTable->item(r2, c)) m_tcStepsTable->setItem(r2, c, new QTableWidgetItem());
            m_tcStepsTable->item(r1, c)->setText(b);
            m_tcStepsTable->item(r2, c)->setText(a);
        }
        m_tcStepsTable->selectRow(r2);
    };
    connect(btnMoveUp, &QPushButton::clicked, this, [this, swapRows]() {
        const int r = m_tcStepsTable->currentRow();
        swapRows(r, r - 1);
    });
    connect(btnMoveDown, &QPushButton::clicked, this, [this, swapRows]() {
        const int r = m_tcStepsTable->currentRow();
        swapRows(r, r + 1);
    });
}

void ArtifactEditorWidget::applyTestCaseExecutionLayout() {
    if (!m_tcExecType || !m_tcFormR) return;
    const QString execType = m_tcExecType->currentData().toString();
    const bool isAuto = (execType == QLatin1String("Automated"));
    const bool isTrack = (execType == QLatin1String("Track/Field"));

    // Hide physical lab equipment for pure Automated CI tests unless already populated
    m_tcFormR->setRowVisible(m_tcEquipment, !isAuto || !m_tcEquipment->text().trimmed().isEmpty());
    setFormRowLabel(m_tcFormR, m_tcEnvCond,
                    isTrack ? tr("Weather / Ambient Envelope:")
                            : (isAuto ? tr("Runtime / CI Environment:") : tr("Environmental Conditions:")));

    rebuildDynamicFields(m_tcDyn,
                         tr("%1 — Execution Configuration").arg(testExecutionTypeDisplayName(execType)),
                         testCaseExecutionGuidance(execType),
                         testCaseExecutionFields(execType));
}

// ---------------------------------------------------------------------------
// 4. FMEA Item UI (AIAG-VDA 2019 Methodology-Specific: DFMEA / PFMEA / SFMEA)
// ---------------------------------------------------------------------------
void ArtifactEditorWidget::buildFmeaItemUi() {
    // Tab 1: Component/Process/System, Function, Failure Mode & Cause
    auto* t1Inner = new QWidget();
    auto* t1Lay = new QVBoxLayout(t1Inner);
    t1Lay->setSpacing(8);

    auto* detailsBox = new QGroupBox(tr("Details"), t1Inner);
    auto* detailsLay = new QVBoxLayout(detailsBox);
    m_fmGuidanceLbl = makeHelperCaption(
        tr("Step 1: Identify the element and its intended function, how it could fail, the resulting effects at each level, and the underlying root cause."),
        detailsBox);
    detailsLay->addWidget(m_fmGuidanceLbl);

    auto* cols = new QHBoxLayout();
    auto* fL = new QFormLayout();
    m_fmDetailsFormR = new QFormLayout();

    m_fmAnalysis = new QComboBox(detailsBox);
    m_fmVersion = new QLineEdit(detailsBox);
    m_metaProject = makeReadOnlyValueLabel(detailsBox);
    m_metaUpdated = makeReadOnlyValueLabel(detailsBox);

    fL->addRow(tr("Analysis Worksheet:"), m_fmAnalysis);
    fL->addRow(tr("Version *:"), m_fmVersion);
    fL->addRow(tr("Project:"), m_metaProject);
    fL->addRow(tr("Last Updated:"), m_metaUpdated);

    m_fmComponent = new QLineEdit(detailsBox);
    m_fmFunction = new QLineEdit(detailsBox);

    m_fmDetailsFormR->addRow(tr("Component / Subsystem *:"), m_fmComponent);
    m_fmDetailsFormR->addRow(tr("Function *:"), m_fmFunction);

    cols->addLayout(fL, 1);
    cols->addLayout(m_fmDetailsFormR, 1);
    detailsLay->addLayout(cols);
    m_tagsEditor = new TagEditorWidget(detailsBox);
    auto* fmTagsForm = new QFormLayout();
    fmTagsForm->addRow(tr("Tags:"), m_tagsEditor);
    detailsLay->addLayout(fmTagsForm);
    t1Lay->addWidget(detailsBox);

    auto* failBox = new QGroupBox(tr("Failure Mode, Effects && Causes"), t1Inner);
    m_fmFailForm = new QFormLayout(failBox);
    m_fmMode = new QLineEdit(failBox);
    m_fmEffectLocal = new QLineEdit(failBox);
    m_fmEffectSys = new QLineEdit(failBox);
    m_fmEffectUser = new QLineEdit(failBox);
    m_fmCause = new QLineEdit(failBox);
    m_fmMechanism = new QLineEdit(failBox);

    m_fmFailForm->addRow(tr("Failure Mode *:"), m_fmMode);
    m_fmFailForm->addRow(tr("Local Effect:"), m_fmEffectLocal);
    m_fmFailForm->addRow(tr("System-Level Effect:"), m_fmEffectSys);
    m_fmFailForm->addRow(tr("Operator / End-User Effect:"), m_fmEffectUser);
    m_fmFailForm->addRow(tr("Failure Root Cause *:"), m_fmCause);
    m_fmFailForm->addRow(tr("Failure Mechanism:"), m_fmMechanism);
    t1Lay->addWidget(failBox);

    // Methodology-Specific Attributes (DFMEA / PFMEA / SFMEA)
    m_fmDyn.box = new QGroupBox(tr("FMEA Methodology-Specific Attributes"), t1Inner);
    m_fmDyn.box->setObjectName(QStringLiteral("FmeaTypeFieldsBox"));
    auto* fmDynLay = new QVBoxLayout(m_fmDyn.box);
    m_fmDyn.caption = makeHelperCaption(QString(), m_fmDyn.box);
    m_fmDyn.form = new QFormLayout();
    fmDynLay->addWidget(m_fmDyn.caption);
    fmDynLay->addLayout(m_fmDyn.form);
    t1Lay->addWidget(m_fmDyn.box);

    t1Lay->addStretch();
    m_tabs->addTab(wrapInScrollArea(t1Inner, m_tabs), IconProvider::fmea(), tr("Failure && Cause Analysis"));

    connect(m_fmAnalysis, &QComboBox::currentIndexChanged, this, [this]() { applyFmeaTypeLayout(); });

    // Tab 2: Guided 1-10 Risk Evaluation & Mitigation
    auto* t2 = new QWidget(m_tabs);
    auto* t2Lay = new QVBoxLayout(t2);

    auto* riskBox = new QGroupBox(tr("Current Risk Rating (1 = Best / Lowest Risk, 10 = Worst / Highest Risk)"), t2);
    auto* fRisk = new QFormLayout(riskBox);

    m_fmClass = new QComboBox(riskBox);
    for (const QString& code : fmeaClassifications()) {
        m_fmClass->addItem(fmeaClassificationDisplayName(code), code);
    }

    auto* sevRow = new QHBoxLayout();
    m_fmSev = new QSpinBox(riskBox); m_fmSev->setRange(1, 10); m_fmSev->setValue(5);
    m_fmSevHint = new QLabel(riskBox); m_fmSevHint->setWordWrap(true);
    sevRow->addWidget(m_fmSev);
    sevRow->addWidget(m_fmSevHint, 1);

    m_fmPrevCtrl = new QLineEdit(riskBox);
    m_fmPrevCtrl->setPlaceholderText(tr("Existing design margin, derating, interlock, or standard preventing the cause"));
    auto* occRow = new QHBoxLayout();
    m_fmOcc = new QSpinBox(riskBox); m_fmOcc->setRange(1, 10); m_fmOcc->setValue(3);
    m_fmOccHint = new QLabel(riskBox); m_fmOccHint->setWordWrap(true);
    occRow->addWidget(m_fmOcc);
    occRow->addWidget(m_fmOccHint, 1);

    m_fmDetCtrl = new QLineEdit(riskBox);
    m_fmDetCtrl->setPlaceholderText(tr("Existing diagnostic check, simulation, or bench test that detects the failure"));
    auto* detRow = new QHBoxLayout();
    m_fmDet = new QSpinBox(riskBox); m_fmDet->setRange(1, 10); m_fmDet->setValue(5);
    m_fmDetHint = new QLabel(riskBox); m_fmDetHint->setWordWrap(true);
    detRow->addWidget(m_fmDet);
    detRow->addWidget(m_fmDetHint, 1);

    m_fmRiskSummary = new QLabel(riskBox);
    QFont bf = m_fmRiskSummary->font(); bf.setBold(true); m_fmRiskSummary->setFont(bf);

    fRisk->addRow(tr("Criticality Classification:"), m_fmClass);
    fRisk->addRow(tr("Severity (S 1-10) *:"), sevRow);
    fRisk->addRow(tr("Current Prevention Controls:"), m_fmPrevCtrl);
    fRisk->addRow(tr("Occurrence (O 1-10) *:"), occRow);
    fRisk->addRow(tr("Current Detection Controls:"), m_fmDetCtrl);
    fRisk->addRow(tr("Detection (D 1-10) *:"), detRow);
    fRisk->addRow(tr("Calculated Risk Priority:"), m_fmRiskSummary);
    t2Lay->addWidget(riskBox);

    auto* mitBox = new QGroupBox(tr("Mitigation Action Plan && Post-Action Re-evaluation"), t2);
    auto* mitCols = new QHBoxLayout(mitBox);
    auto* fML = new QFormLayout();
    auto* fMR = new QFormLayout();

    m_fmRecActions = new QTextEdit(mitBox); m_fmRecActions->setMaximumHeight(80);
    m_fmRecActions->setPlaceholderText(tr("Required design or verification improvement to reduce Occurrence or improve Detection..."));
    m_fmActionOwner = new QLineEdit(mitBox);
    m_fmTargetDate = new QLineEdit(mitBox); m_fmTargetDate->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    m_fmActionStatus = new QComboBox(mitBox); m_fmActionStatus->addItems(fmeaActionStatuses());

    fML->addRow(tr("Recommended Actions:"), m_fmRecActions);
    fML->addRow(tr("Responsible Owner:"), m_fmActionOwner);
    fML->addRow(tr("Target Completion Date:"), m_fmTargetDate);
    fML->addRow(tr("Mitigation Status:"), m_fmActionStatus);

    m_fmActionsTaken = new QTextEdit(mitBox); m_fmActionsTaken->setMaximumHeight(70);
    m_fmActionsTaken->setPlaceholderText(tr("Evidence of completed action (set Post S/O/D > 0 once verified)..."));
    m_fmPostSev = new QSpinBox(mitBox); m_fmPostSev->setRange(0, 10);
    m_fmPostOcc = new QSpinBox(mitBox); m_fmPostOcc->setRange(0, 10);
    m_fmPostDet = new QSpinBox(mitBox); m_fmPostDet->setRange(0, 10);
    m_fmPostRiskSummary = new QLabel(mitBox);
    m_fmPostRiskSummary->setFont(bf);

    fMR->addRow(tr("Actions Taken:"), m_fmActionsTaken);
    fMR->addRow(tr("Post-Action Severity (0 = Not Re-scored):"), m_fmPostSev);
    fMR->addRow(tr("Post-Action Occurrence (0 = Not Re-scored):"), m_fmPostOcc);
    fMR->addRow(tr("Post-Action Detection (0 = Not Re-scored):"), m_fmPostDet);
    fMR->addRow(tr("Residual Risk After Mitigation:"), m_fmPostRiskSummary);

    mitCols->addLayout(fML, 1);
    mitCols->addLayout(fMR, 1);
    t2Lay->addWidget(mitBox);

    m_tabs->addTab(t2, IconProvider::fmeaFailure(QStringLiteral("Low")), tr("Risk Rating && Mitigation"));

    auto updateFmeaHints = [this]() {
        ProjectConfig eff = makeDefaultProjectConfig(QStringLiteral("Default"), QStringLiteral("SYS"), QStringLiteral("generic"));
        if (m_ws && m_ws->findProjectNode(m_ownerProjectPath)) {
            eff = m_ws->findProjectNode(m_ownerProjectPath)->effectiveConfig;
        }
        m_fmSevHint->setText(eff.fmeaSeverityScale.value(m_fmSev->value()));
        m_fmOccHint->setText(eff.fmeaOccurrenceScale.value(m_fmOcc->value()));
        m_fmDetHint->setText(eff.fmeaDetectionScale.value(m_fmDet->value()));

        const int rpn = FmeaCalculator::computeRpn(m_fmSev->value(), m_fmOcc->value(), m_fmDet->value());
        const QString ap = FmeaCalculator::computeActionPriority(m_fmSev->value(), m_fmOcc->value(), m_fmDet->value());
        m_fmRiskSummary->setText(tr("RPN = %1   |   Action Priority = %2").arg(rpn).arg(ap));

        if (m_fmPostSev->value() > 0 && m_fmPostOcc->value() > 0 && m_fmPostDet->value() > 0) {
            const int prpn = FmeaCalculator::computeRpn(m_fmPostSev->value(), m_fmPostOcc->value(), m_fmPostDet->value());
            const QString pap = FmeaCalculator::computeActionPriority(m_fmPostSev->value(), m_fmPostOcc->value(), m_fmPostDet->value());
            m_fmPostRiskSummary->setText(tr("Post-RPN = %1   |   Post-Action Priority = %2").arg(prpn).arg(pap));
        } else {
            m_fmPostRiskSummary->setText(tr("Not yet re-evaluated"));
        }
    };
    for (auto* sp : {m_fmSev, m_fmOcc, m_fmDet, m_fmPostSev, m_fmPostOcc, m_fmPostDet}) {
        connect(sp, &QSpinBox::valueChanged, this, updateFmeaHints);
    }
}

void ArtifactEditorWidget::applyFmeaTypeLayout() {
    if (!m_fmAnalysis || !m_fmDetailsFormR || !m_fmFailForm) return;
    QString fmeaType = QStringLiteral("DFMEA");
    const QString analysisId = m_fmAnalysis->currentData().toString();
    if (!analysisId.isEmpty() && m_ws && m_ws->isOpen()) {
        for (const auto& a : m_ws->collectFmeaAnalyses(QString(), true)) {
            if (a.id == analysisId) {
                fmeaType = a.fmeaType;
                break;
            }
        }
    }

    const FmeaTypeProfile prof = fmeaTypeProfile(fmeaType);
    if (m_fmGuidanceLbl) m_fmGuidanceLbl->setText(prof.guidance);
    setFormRowLabel(m_fmDetailsFormR, m_fmComponent, prof.componentLabel);
    m_fmComponent->setPlaceholderText(prof.componentPlaceholder);
    setFormRowLabel(m_fmDetailsFormR, m_fmFunction, prof.functionLabel);
    m_fmFunction->setPlaceholderText(prof.functionPlaceholder);
    m_fmMode->setPlaceholderText(prof.failureModePlaceholder);
    setFormRowLabel(m_fmFailForm, m_fmEffectLocal, prof.localEffectLabel);
    m_fmEffectLocal->setPlaceholderText(prof.localEffectPlaceholder);
    setFormRowLabel(m_fmFailForm, m_fmEffectSys, prof.systemEffectLabel);
    m_fmEffectSys->setPlaceholderText(prof.systemEffectPlaceholder);
    setFormRowLabel(m_fmFailForm, m_fmEffectUser, prof.endUserEffectLabel);
    m_fmEffectUser->setPlaceholderText(prof.endUserEffectPlaceholder);
    m_fmCause->setPlaceholderText(prof.causePlaceholder);
    m_fmMechanism->setPlaceholderText(prof.mechanismPlaceholder);

    rebuildDynamicFields(m_fmDyn,
                         tr("%1 — Methodology-Specific Attributes").arg(prof.fmeaType),
                         QString(),
                         prof.extraFields);
}

// ---------------------------------------------------------------------------
// Shared Tabs: Traceability Links, History, Attachments & Audit Comments
// ---------------------------------------------------------------------------
void ArtifactEditorWidget::appendTraceabilityAndAttachmentsTabs() {
    auto* linkTab = new QWidget(m_tabs);
    auto* linkLay = new QVBoxLayout(linkTab);
    linkLay->setContentsMargins(6, 6, 6, 6);
    linkLay->setSpacing(6);

    const QString savedLabelMode = AppSettings::store()
                                       .value(QStringLiteral("traceability/labelMode"), QStringLiteral("title_first"))
                                       .toString();
    m_labelIdFirst = (savedLabelMode == QLatin1String("id_first"));
    m_linksDirFilter = 0;

    // Single, calm top action bar
    auto* actionBar = new QHBoxLayout();
    actionBar->setSpacing(6);

    auto* btnAddLink = new QPushButton(IconProvider::add(), tr("+ Add Link"), linkTab);
    btnAddLink->setObjectName(QStringLiteral("ArtifactAddLinkBtn"));
    m_btnRemoveLink = new QPushButton(IconProvider::del(), tr("Remove"), linkTab);
    m_btnRemoveLink->setObjectName(QStringLiteral("ArtifactRemoveLinkBtn"));
    m_btnRemoveLink->setToolTip(tr("Remove the selected outgoing traceability link"));
    m_btnClearSuspect = new QPushButton(IconProvider::suspectLink(), tr("Mark Reviewed"), linkTab);
    m_btnClearSuspect->setObjectName(QStringLiteral("ArtifactClearSuspectBtn"));
    m_btnClearSuspect->setToolTip(tr("Mark the selected suspect link as reviewed"));
    m_btnClearSuspect->setVisible(false);

    actionBar->addWidget(btnAddLink);
    actionBar->addWidget(m_btnRemoveLink);
    actionBar->addWidget(m_btnClearSuspect);
    actionBar->addSpacing(6);

    m_linksFilterEdit = new QLineEdit(linkTab);
    m_linksFilterEdit->setObjectName(QStringLiteral("ArtifactLinksFilterEdit"));
    m_linksFilterEdit->setPlaceholderText(tr("Filter links..."));
    m_linksFilterEdit->setMaximumWidth(220);
    m_linksFilterEdit->setClearButtonEnabled(true);
    actionBar->addWidget(m_linksFilterEdit);

    m_suspectFilterBtn = new QPushButton(IconProvider::suspectLink(), QString(), linkTab);
    m_suspectFilterBtn->setObjectName(QStringLiteral("ArtifactTraceIssuesBtn"));
    m_suspectFilterBtn->setCheckable(true);
    m_suspectFilterBtn->setVisible(false);
    actionBar->addWidget(m_suspectFilterBtn);

    actionBar->addStretch(1);

    m_traceOptionsBtn = new QToolButton(linkTab);
    m_traceOptionsBtn->setObjectName(QStringLiteral("ArtifactTraceOptionsBtn"));
    m_traceOptionsBtn->setText(tr("Options"));
    m_traceOptionsBtn->setToolTip(tr("Configure label format and link direction filters"));
    m_traceOptionsBtn->setPopupMode(QToolButton::InstantPopup);
    m_traceOptionsBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);

    auto* optionsMenu = new QMenu(m_traceOptionsBtn);
    auto* labelModeGroup = new QActionGroup(optionsMenu);
    labelModeGroup->setExclusive(true);
    m_actLabelTitleFirst = optionsMenu->addAction(tr("Show Title First"));
    m_actLabelTitleFirst->setObjectName(QStringLiteral("ArtifactTraceLabelTitleFirstAction"));
    m_actLabelTitleFirst->setCheckable(true);
    m_actLabelTitleFirst->setData(false);
    labelModeGroup->addAction(m_actLabelTitleFirst);

    m_actLabelIdFirst = optionsMenu->addAction(tr("Show ID First"));
    m_actLabelIdFirst->setObjectName(QStringLiteral("ArtifactTraceLabelIdFirstAction"));
    m_actLabelIdFirst->setCheckable(true);
    m_actLabelIdFirst->setData(true);
    labelModeGroup->addAction(m_actLabelIdFirst);

    if (m_labelIdFirst) {
        m_actLabelIdFirst->setChecked(true);
    } else {
        m_actLabelTitleFirst->setChecked(true);
    }

    optionsMenu->addSeparator();

    auto* dirFilterGroup = new QActionGroup(optionsMenu);
    dirFilterGroup->setExclusive(true);
    m_actFilterAll = optionsMenu->addAction(tr("Filter: All Links"));
    m_actFilterAll->setCheckable(true);
    m_actFilterAll->setData(0);
    m_actFilterAll->setChecked(true);
    dirFilterGroup->addAction(m_actFilterAll);

    m_actFilterOutgoing = optionsMenu->addAction(tr("Filter: Outgoing Only"));
    m_actFilterOutgoing->setCheckable(true);
    m_actFilterOutgoing->setData(1);
    dirFilterGroup->addAction(m_actFilterOutgoing);

    m_actFilterIncoming = optionsMenu->addAction(tr("Filter: Incoming Only"));
    m_actFilterIncoming->setCheckable(true);
    m_actFilterIncoming->setData(2);
    dirFilterGroup->addAction(m_actFilterIncoming);

    m_actFilterIssues = optionsMenu->addAction(tr("Filter: Suspect / Broken Only"));
    m_actFilterIssues->setCheckable(true);
    m_actFilterIssues->setData(3);
    dirFilterGroup->addAction(m_actFilterIssues);

    m_traceOptionsBtn->setMenu(optionsMenu);
    actionBar->addWidget(m_traceOptionsBtn);

    auto* btnGlobalGraph = new QPushButton(IconProvider::traceability(), tr("Global Graph"), linkTab);
    btnGlobalGraph->setObjectName(QStringLiteral("ArtifactShowGlobalGraphBtn"));
    btnGlobalGraph->setToolTip(tr("Open this artifact in the full system Traceability Graph"));
    actionBar->addWidget(btnGlobalGraph);

    linkLay->addLayout(actionBar);

    // Main Vertical Splitter: Upper (Clean Category Tabs) / Lower (Contextual Suspect/Broken Drawer)
    m_traceMainSplitter = new QSplitter(Qt::Vertical, linkTab);
    m_traceMainSplitter->setChildrenCollapsible(false);

    // Native Dashboard-style QTabWidget: Tab 0 = All (<total>), Tabs 1..K = per canonical link category
    m_linkCategoryTabs = new QTabWidget(m_traceMainSplitter);
    m_linkCategoryTabs->setObjectName(QStringLiteral("ArtifactLinkCategoryTabs"));
    m_linkCategoryTabs->setUsesScrollButtons(true);
    m_traceMainSplitter->addWidget(m_linkCategoryTabs);

    // Contextual Auto-Hide Bottom Suspect / Broken Link Review Drawer
    m_traceDetailPanel = new QGroupBox(tr("Suspect Link Review — What Changed"), m_traceMainSplitter);
    m_traceDetailPanel->setObjectName(QStringLiteral("ArtifactTraceDetailPanel"));
    auto* detailGroupLay = new QVBoxLayout(m_traceDetailPanel);
    detailGroupLay->setContentsMargins(6, 6, 6, 6);
    detailGroupLay->setSpacing(4);

    m_traceDetailStack = new QStackedWidget(m_traceDetailPanel);
    detailGroupLay->addWidget(m_traceDetailStack);

    // Page 0: Broken Link Details / Graph Node Info
    auto* pInfo = new QWidget(m_traceDetailStack);
    auto* pInfoLay = new QVBoxLayout(pInfo);
    pInfoLay->setContentsMargins(6, 6, 6, 6);
    pInfoLay->setSpacing(6);

    m_detailHeadlineLbl = new QLabel(pInfo);
    m_detailHeadlineLbl->setFont(AppSettings::makeBoldFont(m_detailHeadlineLbl->font()));
    m_detailHeadlineLbl->setWordWrap(true);
    m_detailHeadlineLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pInfoLay->addWidget(m_detailHeadlineLbl);

    m_detailMetaLbl = new QLabel(pInfo);
    m_detailMetaLbl->setWordWrap(true);
    m_detailMetaLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pInfoLay->addWidget(m_detailMetaLbl);

    auto* pInfoBtnRow = new QHBoxLayout();
    m_detailOpenBtn = new QPushButton(IconProvider::link(), tr("Open Target Artifact"), pInfo);
    m_detailRemoveBtn = new QPushButton(IconProvider::del(), tr("Remove Outgoing Link"), pInfo);
    m_detailRemoveBtn->setVisible(false);
    auto* btnHideInfo = new QPushButton(tr("Hide"), pInfo);
    btnHideInfo->setFlat(true);
    pInfoBtnRow->addWidget(m_detailOpenBtn);
    pInfoBtnRow->addWidget(m_detailRemoveBtn);
    pInfoBtnRow->addStretch(1);
    pInfoBtnRow->addWidget(btnHideInfo);
    pInfoLay->addLayout(pInfoBtnRow);
    pInfoLay->addStretch(1);
    m_traceDetailStack->addWidget(pInfo);

    // Page 1: Suspect Link Field-Level Diff
    auto* pSuspect = new QWidget(m_traceDetailStack);
    auto* pSuspectLay = new QVBoxLayout(pSuspect);
    pSuspectLay->setContentsMargins(0, 0, 0, 0);
    pSuspectLay->setSpacing(2);

    m_suspectDiffWidget = new HistoryDiffWidget(pSuspect);
    m_suspectDiffWidget->setObjectName(QStringLiteral("ArtifactSuspectDiffWidget"));
    pSuspectLay->addWidget(m_suspectDiffWidget, 1);

    auto* suspectFooterRow = new QHBoxLayout();
    suspectFooterRow->setContentsMargins(0, 0, 0, 0);
    auto* suspectHintLbl = new QLabel(tr("Select any healthy link to close this review drawer."), pSuspect);
    suspectHintLbl->setForegroundRole(QPalette::PlaceholderText);
    auto* btnHideSuspect = new QPushButton(tr("Hide"), pSuspect);
    btnHideSuspect->setFlat(true);
    suspectFooterRow->addWidget(suspectHintLbl);
    suspectFooterRow->addStretch(1);
    suspectFooterRow->addWidget(btnHideSuspect);
    pSuspectLay->addLayout(suspectFooterRow);
    m_traceDetailStack->addWidget(pSuspect);

    m_traceDetailPanel->setVisible(false);
    m_traceMainSplitter->addWidget(m_traceDetailPanel);
    m_traceMainSplitter->setStretchFactor(0, 3);
    m_traceMainSplitter->setStretchFactor(1, 2);
    m_traceMainSplitter->setSizes({320, 210});
    linkLay->addWidget(m_traceMainSplitter, 1);

    m_traceTabIndex = m_tabs->addTab(linkTab, IconProvider::link(), tr("Traceability Links"));

    // History Tab (right after Traceability Links, before Attachments & Notes)
    auto* histTab = new QWidget(m_tabs);
    auto* histLay = new QVBoxLayout(histTab);
    histLay->setContentsMargins(6, 6, 6, 6);
    histLay->setSpacing(6);
    m_historyWidget = new HistoryDiffWidget(histTab);
    m_historyWidget->setObjectName(QStringLiteral("ArtifactHistoryWidget"));
    histLay->addWidget(m_historyWidget, 1);
    m_historyTabIndex = m_tabs->addTab(histTab, IconProvider::calendar(), tr("History"));

    // Attachments & Comments Tab
    auto* attTab = new QWidget(m_tabs);
    auto* attLay = new QVBoxLayout(attTab);

    auto* attBox = new QGroupBox(tr("Attached && Referenced Files (Datasheets, CAD, Schematics, Test Logs)"), attTab);
    auto* attBoxLay = new QVBoxLayout(attBox);
    auto* aBtns = new QHBoxLayout();
    auto* btnCopy = new QPushButton(tr("+ Attach Copy into Project"), attBox);
    auto* btnRef = new QPushButton(tr("+ Reference Existing Repo File"), attBox);
    auto* btnOpen = new QPushButton(tr("Open File"), attBox);
    auto* btnRemAtt = new QPushButton(tr("Remove"), attBox);
    aBtns->addWidget(btnCopy);
    aBtns->addWidget(btnRef);
    aBtns->addWidget(btnOpen);
    aBtns->addWidget(btnRemAtt);
    aBtns->addStretch();
    attBoxLay->addLayout(aBtns);

    m_attTable = new QTableWidget(0, 4, attBox);
    m_attTable->setHorizontalHeaderLabels({tr("File Name"), tr("Storage Mode"), tr("Relative Path"), tr("Description")});
    configureInteractiveHeader(m_attTable->horizontalHeader(), 40);
    m_attTable->setColumnWidth(0, 200);
    m_attTable->setColumnWidth(1, 90);
    m_attTable->setColumnWidth(2, 90);
    m_attTable->setColumnWidth(3, 240);
    m_attTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_attTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    attBoxLay->addWidget(m_attTable);
    attLay->addWidget(attBox, 1);

    if (m_type != ArtifactType::TestCase) {
        auto* commBox = new QGroupBox(tr("Engineering Review Log && Comments"), attTab);
        auto* commLay = new QVBoxLayout(commBox);
        m_commentsList = new QListWidget(commBox);
        auto* newCommRow = new QHBoxLayout();
        m_commentAuthorEdit = new QLineEdit(commBox);
        m_commentAuthorEdit->setPlaceholderText(tr("Author"));
        m_commentAuthorEdit->setMaximumWidth(160);
        m_commentBodyEdit = new QLineEdit(commBox);
        m_commentBodyEdit->setPlaceholderText(tr("Add review comment or decision note..."));
        auto* btnPostComm = new QPushButton(tr("Add Comment"), commBox);
        newCommRow->addWidget(m_commentAuthorEdit);
        newCommRow->addWidget(m_commentBodyEdit, 1);
        newCommRow->addWidget(btnPostComm);
        commLay->addWidget(m_commentsList);
        commLay->addLayout(newCommRow);
        attLay->addWidget(commBox, 1);

        connect(btnPostComm, &QPushButton::clicked, this, [this]() {
            const QString body = m_commentBodyEdit->text().trimmed();
            if (body.isEmpty()) return;
            const QString author = m_commentAuthorEdit->text().trimmed().isEmpty()
                ? tr("Engineer")
                : m_commentAuthorEdit->text().trimmed();
            m_commentsList->addItem(QStringLiteral("[%1] %2: %3")
                                        .arg(RepositoryManager::currentIsoTimestamp(), author, body));
            m_commentBodyEdit->clear();
        });
    }

    m_attTabIndex = m_tabs->addTab(attTab, IconProvider::attachment(), tr("Attachments && Notes"));

    // Wire Traceability Controls
    connect(labelModeGroup, &QActionGroup::triggered, this, [this](QAction* act) {
        if (!act) return;
        m_labelIdFirst = act->data().toBool();
        AppSettings::store().setValue(
            QStringLiteral("traceability/labelMode"),
            m_labelIdFirst ? QStringLiteral("id_first") : QStringLiteral("title_first"));
        populateLinksTables();
    });
    connect(dirFilterGroup, &QActionGroup::triggered, this, [this](QAction* act) {
        if (!act) return;
        m_linksDirFilter = act->data().toInt();
        if (m_suspectFilterBtn) {
            const QSignalBlocker sb(m_suspectFilterBtn);
            m_suspectFilterBtn->setChecked(m_linksDirFilter == 3);
        }
        populateLinksTables();
    });
    connect(m_suspectFilterBtn, &QPushButton::toggled, this, [this](bool checked) {
        m_linksDirFilter = checked ? 3 : 0;
        if (checked && m_actFilterIssues) {
            const QSignalBlocker sb(m_actFilterIssues);
            m_actFilterIssues->setChecked(true);
        } else if (!checked && m_actFilterAll) {
            const QSignalBlocker sb(m_actFilterAll);
            m_actFilterAll->setChecked(true);
        }
        populateLinksTables();
    });
    connect(btnGlobalGraph, &QPushButton::clicked, this, [this]() {
        emit openInTraceabilityGraph(m_artifactId);
    });
    connect(btnAddLink, &QPushButton::clicked, this, &ArtifactEditorWidget::onAddLink);
    connect(m_btnRemoveLink, &QPushButton::clicked, this, &ArtifactEditorWidget::onRemoveSelectedLink);
    connect(m_btnClearSuspect, &QPushButton::clicked, this, &ArtifactEditorWidget::onClearSelectedSuspect);
    connect(m_linksFilterEdit, &QLineEdit::textChanged, this, &ArtifactEditorWidget::populateLinksTables);

    connect(btnHideInfo, &QPushButton::clicked, this, [this]() {
        if (m_traceDetailPanel) m_traceDetailPanel->setVisible(false);
    });
    connect(btnHideSuspect, &QPushButton::clicked, this, [this]() {
        if (m_traceDetailPanel) m_traceDetailPanel->setVisible(false);
    });
    connect(m_detailRemoveBtn, &QPushButton::clicked, this, &ArtifactEditorWidget::onRemoveSelectedLink);

    connect(m_linkCategoryTabs, &QTabWidget::currentChanged, this, [this](int) {
        if (m_syncingTableSelection) return;
        syncSelectionFromTable(activeLinkTable());
    });

    connect(m_detailOpenBtn, &QPushButton::clicked, this, [this]() {
        if (!m_detailOpenTargetId.isEmpty() && m_detailOpenTargetId != m_artifactId) {
            emit navigateToArtifact(m_detailOpenTargetId);
        }
    });

    connect(m_suspectDiffWidget, &HistoryDiffWidget::reviewRequested,
            this, [this](const QString& sourceId, const QString& targetId, const QString& relation) {
                if (!m_ws || !m_ws->isOpen()) return;
                bool cleared = m_ws->clearSuspectLink(sourceId, targetId, relation, tr("Engineer"));
                if (m_selectedRow) {
                    if (m_selectedRow->outgoingLink && m_selectedRow->outgoingLink->suspect && !m_selectedRow->outgoingLink->broken) {
                        const auto& ol = *m_selectedRow->outgoingLink;
                        if (!(ol.sourceId == sourceId && ol.targetId == targetId && ol.relation == relation)) {
                            cleared = m_ws->clearSuspectLink(ol.sourceId, ol.targetId, ol.relation, tr("Engineer")) || cleared;
                        }
                    }
                    if (m_selectedRow->incomingLink && m_selectedRow->incomingLink->suspect && !m_selectedRow->incomingLink->broken) {
                        const auto& il = *m_selectedRow->incomingLink;
                        if (!(il.sourceId == sourceId && il.targetId == targetId && il.relation == relation)) {
                            cleared = m_ws->clearSuspectLink(il.sourceId, il.targetId, il.relation, tr("Engineer")) || cleared;
                        }
                    }
                }
                if (cleared) {
                    refreshTraceabilityAndAttachments();
                }
            });
    connect(m_suspectDiffWidget, &HistoryDiffWidget::openArtifactRequested,
            this, [this](const QString& id) {
                if (!id.isEmpty() && id != m_artifactId) {
                    emit navigateToArtifact(id);
                }
            });

    // Wire Attachments Controls
    connect(btnCopy, &QPushButton::clicked, this, [this]() { onAttachFile(true); });
    connect(btnRef, &QPushButton::clicked, this, [this]() { onAttachFile(false); });
    connect(btnOpen, &QPushButton::clicked, this, &ArtifactEditorWidget::onOpenSelectedAttachment);
    connect(btnRemAtt, &QPushButton::clicked, this, &ArtifactEditorWidget::onRemoveSelectedAttachment);
    connect(m_attTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        onOpenSelectedAttachment();
    });

    showEmptyLinkDetail();
    updateTraceActionButtons();
}

// ---------------------------------------------------------------------------
// Load & Save Logic
// ---------------------------------------------------------------------------
void ArtifactEditorWidget::setEditMode(bool editing) {
    m_isEditing = editing;
    if (m_btnEdit)   m_btnEdit->setVisible(!editing);
    if (m_btnSave)   m_btnSave->setVisible(editing);
    if (m_btnCancel) m_btnCancel->setVisible(editing);

    // Lock or unlock all form input widgets in the artifact attribute tabs (before Traceability/Attachments)
    if (m_tabs) {
        const int formTabLimit = (m_traceTabIndex >= 0) ? m_traceTabIndex : m_tabs->count();
        for (int t = 0; t < formTabLimit; ++t) {
            QWidget* page = m_tabs->widget(t);
            if (!page) continue;
            for (auto* le : page->findChildren<QLineEdit*>()) {
                if (le == m_reqVersion || le == m_tcVersion || le == m_fmVersion) {
                    le->setReadOnly(true);
                } else {
                    le->setReadOnly(!editing);
                }
            }
            for (auto* te : page->findChildren<QTextEdit*>())        te->setReadOnly(!editing);
            for (auto* cb : page->findChildren<QComboBox*>())        cb->setEnabled(editing);
            for (auto* sp : page->findChildren<QSpinBox*>())         sp->setEnabled(editing);
            for (auto* ds : page->findChildren<QDoubleSpinBox*>())   ds->setEnabled(editing);
            for (auto* ck : page->findChildren<QCheckBox*>())        ck->setEnabled(editing);
            for (auto* pb : page->findChildren<QPushButton*>())      pb->setEnabled(editing);
            for (auto* tw : page->findChildren<QTableWidget*>()) {
                if (tw == m_tcExecTable) {
                    tw->setEditTriggers(QAbstractItemView::NoEditTriggers);
                } else {
                    tw->setEditTriggers(editing
                        ? (QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed)
                        : QAbstractItemView::NoEditTriggers);
                }
            }
        }
    }

    if (m_tagsEditor) {
        m_tagsEditor->setReadOnly(!editing);
    }

    if (m_headerId) {
        const QString modeStr = editing ? tr("Editing") : tr("Read-Only");
        m_headerId->setText(QStringLiteral("%1   •   %2").arg(m_artifactId, modeStr));
    }
}

void ArtifactEditorWidget::updateLinkAndAttachmentTabTitles(int linkCount, int issueCount, int attCount) {
    if (!m_tabs) return;
    if (m_traceTabIndex >= 0 && m_traceTabIndex < m_tabs->count()) {
        if (issueCount > 0) {
            m_tabs->setTabText(m_traceTabIndex, tr("Traceability Links (%1, ⚠ %2)").arg(linkCount).arg(issueCount));
            m_tabs->setTabIcon(m_traceTabIndex, IconProvider::suspectLink());
        } else if (linkCount > 0) {
            m_tabs->setTabText(m_traceTabIndex, tr("Traceability Links (%1)").arg(linkCount));
            m_tabs->setTabIcon(m_traceTabIndex, IconProvider::link());
        } else {
            m_tabs->setTabText(m_traceTabIndex, tr("Traceability Links"));
            m_tabs->setTabIcon(m_traceTabIndex, IconProvider::link());
        }
    }
    if (m_attTabIndex >= 0 && m_attTabIndex < m_tabs->count()) {
        if (attCount > 0) {
            m_tabs->setTabText(m_attTabIndex, tr("Attachments && Notes (%1)").arg(attCount));
        } else {
            m_tabs->setTabText(m_attTabIndex, tr("Attachments && Notes"));
        }
    }
}

void ArtifactEditorWidget::updateHeaderBanner(const QString& title,
                                              const QString& versionText,
                                              const QString& updatedAtText) {
    const QString scopeLabel = m_ws ? m_ws->projectDisplayLabel(m_ownerProjectPath) : QString();
    const QString cleanTitle = title.trimmed().isEmpty() ? m_artifactId : title.trimmed();
    m_headerTitle->setText(cleanTitle);

    const QString modeStr = m_isEditing ? tr("Editing") : tr("Read-Only");
    m_headerId->setText(QStringLiteral("%1   •   %2").arg(m_artifactId, modeStr));

    if (m_metaProject) {
        m_metaProject->setText(scopeLabel.isEmpty() ? QStringLiteral("—") : scopeLabel);
    }
    if (m_metaUpdated) {
        m_metaUpdated->setText(updatedAtText.trimmed().isEmpty() ? QStringLiteral("—") : updatedAtText.left(10));
    }
    if (m_metaVersion) {
        m_metaVersion->setText(versionText.trimmed().isEmpty() ? QStringLiteral("—") : QStringLiteral("v%1").arg(versionText.trimmed()));
    }

    if (m_ws && m_ws->isOpen()) {
        const auto inL = m_ws->index().incomingLinks(m_artifactId);
        const auto outL = m_ws->index().outgoingLinks(m_artifactId);
        int issueCount = 0;
        for (const auto& l : inL) { if (l.suspect || l.broken) ++issueCount; }
        for (const auto& l : outL) { if (l.suspect || l.broken) ++issueCount; }
        const int attCount = m_ws->attachmentsForArtifact(m_artifactId).size();
        updateLinkAndAttachmentTabTitles(inL.size() + outL.size(), issueCount, attCount);
    }
}

void ArtifactEditorWidget::loadData() {
    if (!m_ws || !m_ws->isOpen()) return;
    clearValidationBanner();

    const auto sum = m_ws->index().findArtifact(m_artifactId);
    if (sum) m_ownerProjectPath = sum->projectPath;

    const auto* projNode = m_ws->findProjectNode(m_ownerProjectPath);
    const ProjectConfig eff = projNode
        ? projNode->effectiveConfig
        : makeDefaultProjectConfig(QStringLiteral("Default"), QStringLiteral("SYS"), QStringLiteral("generic"));

    if (sum && m_headerIcon) {
        m_headerIcon->setPixmap(IconProvider::artifactType(sum->type, sum->subType).pixmap(28, 28));
    }

    const AutoTagConfig tagCfg = AppSettings::autoTagConfig();
    const LinkTagSummary linkSummary = m_ws->collectLinkTagSummary();
    const bool hasAnyLink = linkSummary.linkedIds.contains(m_artifactId);
    const bool hasSuspectLink = linkSummary.suspectIds.contains(m_artifactId);
    const QStringList tagSuggestions = m_ws->collectAllManualTags();

    if (m_type == ArtifactType::WorkItem) {
        const auto wOpt = m_ws->repo().loadWorkItem(m_ownerProjectPath, m_artifactId);
        if (!wOpt) return;
        const WorkItem& w = *wOpt;
        updateHeaderBanner(w.summary, w.version, w.updatedAt);

        m_wiDiscipline->clear(); m_wiDiscipline->addItems(eff.disciplines);
        m_wiSubsystem->clear(); m_wiSubsystem->addItem(QString()); m_wiSubsystem->addItems(eff.subsystems);
        m_wiStatus->clear(); m_wiStatus->addItems(eff.workItemStatuses);
        m_wiPi->clear(); m_wiPi->addItem(QString()); m_wiPi->addItems(eff.programIncrements);
        m_wiSprint->clear(); m_wiSprint->addItem(QString()); m_wiSprint->addItems(eff.sprints);

        m_wiParent->clear(); m_wiParent->addItem(QString());
        for (const auto& candidate : m_ws->collectWorkItems(QString(), true)) {
            if (candidate.id != w.id) {
                m_wiParent->addItem(QStringLiteral("%1 — %2").arg(candidate.id, candidate.summary), candidate.id);
            }
        }
        m_wiMilestone->clear(); m_wiMilestone->addItem(QString());
        for (const auto& ms : m_ws->collectMilestones(QString(), true)) {
            m_wiMilestone->addItem(ms.id);
        }

        m_wiSummary->setText(w.summary);
        {
            const QSignalBlocker blockType(m_wiType);
            const QString canonical = normalizeWorkItemType(w.workItemType);
            const int typeIdx = m_wiType->findData(canonical);
            if (typeIdx >= 0) m_wiType->setCurrentIndex(typeIdx);
        }
        const int pIdx = m_wiParent->findData(w.parentId);
        if (pIdx >= 0) m_wiParent->setCurrentIndex(pIdx); else m_wiParent->setCurrentText(w.parentId);
        m_wiDiscipline->setCurrentText(w.discipline);
        m_wiSubsystem->setCurrentText(w.subsystem);
        m_wiResolution->setCurrentText(w.resolution);
        m_wiPriority->setCurrentText(w.priority);
        m_wiSeverity->setCurrentText(w.severity);
        m_wiOwner->setText(w.owner);
        m_wiCreator->setText(w.creator);
        const QString revText = w.reviewers.join(QStringLiteral(", "));
        m_wiTaskReviewers->setText(revText);
        m_wiCrReviewers->setText(revText);
        m_wiMilestone->setCurrentText(w.milestoneId);
        m_wiFoundIn->setText(w.foundIn);

        m_wiPi->setCurrentText(w.pi);
        m_wiSprint->setCurrentText(w.sprint);
        m_wiRelease->setText(w.targetRelease);
        m_wiPoints->setValue(w.storyPoints);
        m_wiBv->setValue(w.wsjf.businessValue);
        m_wiTc->setValue(w.wsjf.timeCriticality);
        m_wiRr->setValue(w.wsjf.riskReduction);
        m_wiJs->setValue(w.wsjf.jobSize);
        m_wiEstH->setValue(w.estimatedHours);
        m_wiSpentH->setValue(w.spentHours);
        m_wiRemH->setValue(w.remainingHours);
        m_wiPct->setValue(w.percentComplete);
        m_wiStart->setText(w.startDate);
        m_wiDue->setText(w.dueDate);

        m_wiDesc->setPlainText(w.description);
        m_wiAcList->clear();
        for (const auto& ac : w.acceptanceCriteria) {
            auto* li = new QListWidgetItem(ac.text, m_wiAcList);
            li->setFlags(li->flags() | Qt::ItemIsUserCheckable);
            li->setCheckState(ac.done ? Qt::Checked : Qt::Unchecked);
        }
        m_wiTechNotes->setPlainText(w.technicalNotes);

        // Type-specific structured fields
        m_wiSponsor->setText(w.sponsor);
        m_wiBusinessCase->setPlainText(w.businessCase);
        m_wiScopeBoundaries->setPlainText(w.scopeBoundaries);
        m_wiBudgetEstimate->setText(w.budgetEstimate);

        m_wiStakeholders->setText(w.targetStakeholders);
        m_wiBenefitHypothesis->setPlainText(w.benefitHypothesis);

        m_wiUserRole->setText(w.userRole);
        m_wiUserBenefit->setText(w.userBenefit);

        m_wiActivityType->setCurrentText(w.activityType);
        m_wiDeliverable->setText(w.deliverable);

        m_wiDetectionPhase->setCurrentText(w.detectionPhase);
        m_wiReproducibility->setCurrentText(w.reproducibility);
        m_wiEnv->setPlainText(w.environment);
        m_wiRepro->setPlainText(w.stepsToReproduce);
        m_wiWorkaround->setPlainText(w.workaround);
        m_wiRootCause->setPlainText(w.rootCause);
        m_wiCorrective->setPlainText(w.correctiveAction);

        m_wiChangeClass->setCurrentText(w.changeClass);
        m_wiChangeUrgency->setCurrentText(w.changeUrgency);
        m_wiAffectedBaseline->setText(w.affectedBaseline);
        m_wiProposedSolution->setPlainText(w.proposedSolution);
        m_wiAffectedItems->setPlainText(w.affectedItems);
        m_wiTechImpact->setPlainText(w.technicalImpact);
        m_wiCostImpact->setText(w.costImpact);
        m_wiSchedImpact->setText(w.scheduleImpact);
        m_wiCcbDecision->setCurrentText(w.ccbDecision.isEmpty() ? QStringLiteral("Pending Review") : w.ccbDecision);
        m_wiCcbDate->setText(w.ccbDecisionDate);
        m_wiCcbNotes->setPlainText(w.ccbNotes);

        applyWorkItemTypeLayout(w.workItemType);
        if (!w.status.isEmpty()) {
            if (m_wiStatus->findText(w.status) < 0) m_wiStatus->insertItem(0, w.status);
            m_wiStatus->setCurrentText(w.status);
        }

        if (m_commentsList) {
            m_commentsList->clear();
            for (const auto& c : w.comments) {
                m_commentsList->addItem(QStringLiteral("[%1] %2: %3").arg(c.timestamp, c.author, c.body));
            }
        }
        if (m_tagsEditor) {
            m_tagsEditor->setManualTags(w.tags);
            m_tagsEditor->setAutoTags(AutoTagEngine::evaluateWorkItem(w, tagCfg, hasAnyLink, hasSuspectLink));
            m_tagsEditor->setSuggestions(tagSuggestions);
        }
    } else if (m_type == ArtifactType::Requirement) {
        const auto rOpt = m_ws->repo().loadRequirement(m_ownerProjectPath, m_artifactId);
        if (!rOpt) return;
        const Requirement& r = *rOpt;
        updateHeaderBanner(r.title, r.version, r.updatedAt);

        m_reqDiscipline->clear(); m_reqDiscipline->addItems(eff.disciplines);
        m_reqSubsystem->clear(); m_reqSubsystem->addItem(QString()); m_reqSubsystem->addItems(eff.subsystems);

        m_reqSpec->clear(); m_reqSpec->addItem(tr("(Unassigned Specification)"), QString());
        for (const auto& s : m_ws->collectRequirementSpecs(QString(), true)) {
            m_reqSpec->addItem(QStringLiteral("%1 — %2 (%3)").arg(s.id, s.title, requirementSpecDocTypeDisplayName(s.docType)), s.id);
        }
        m_reqParent->clear(); m_reqParent->addItem(QString());
        for (const auto& cand : m_ws->collectRequirements(QString(), true)) {
            if (cand.id != r.id) {
                m_reqParent->addItem(QStringLiteral("%1 — %2").arg(cand.id, cand.title), cand.id);
            }
        }

        m_reqTitle->setText(r.title);
        {
            const QSignalBlocker blockKind(m_reqItemKind);
            const QSignalBlocker blockCat(m_reqType);
            const int ikIdx = m_reqItemKind->findData(r.itemKind);
            m_reqItemKind->setCurrentIndex(ikIdx >= 0 ? ikIdx : 0);
            m_reqType->setCurrentText(r.reqType);
        }
        const int spIdx = m_reqSpec->findData(r.specId);
        if (spIdx >= 0) m_reqSpec->setCurrentIndex(spIdx);
        const int prIdx = m_reqParent->findData(r.parentReqId);
        if (prIdx >= 0) m_reqParent->setCurrentIndex(prIdx); else m_reqParent->setCurrentText(r.parentReqId);

        m_reqVersion->setText(r.version);
        m_reqStatus->setCurrentText(r.status);
        const int prioIdx = m_reqPriority->findData(r.priority);
        if (prioIdx >= 0) m_reqPriority->setCurrentIndex(prioIdx);
        m_reqDiscipline->setCurrentText(r.discipline);
        m_reqSubsystem->setCurrentText(r.subsystem);
        const int safIdx = m_reqSafety->findData(r.safetyLevel);
        if (safIdx >= 0) m_reqSafety->setCurrentIndex(safIdx);

        m_reqStatement->setPlainText(r.statement);
        m_reqRationale->setPlainText(r.rationale);
        m_reqAssumptions->setPlainText(r.assumptions);

        m_reqVmTest->setChecked(r.verificationMethods.contains(QStringLiteral("Test")));
        m_reqVmAnalysis->setChecked(r.verificationMethods.contains(QStringLiteral("Analysis")));
        m_reqVmInspection->setChecked(r.verificationMethods.contains(QStringLiteral("Inspection")));
        m_reqVmDemo->setChecked(r.verificationMethods.contains(QStringLiteral("Demonstration")));

        m_reqTarget->setText(r.acceptanceThreshold.target);
        m_reqTol->setText(r.acceptanceThreshold.tolerance);
        m_reqUnit->setText(r.acceptanceThreshold.unit);
        m_reqSourceRef->setText(r.sourceReference);
        m_reqRisk->setCurrentText(r.riskLevel);
        m_reqOwner->setText(r.owner);
        m_reqApprover->setText(r.approver);

        m_reqDyn.widgets.clear();
        m_reqDyn.backingValues = r.typeFields;
        applyRequirementTypeLayout();

        if (m_commentsList) {
            m_commentsList->clear();
            for (const auto& c : r.comments) {
                m_commentsList->addItem(QStringLiteral("[%1] %2: %3").arg(c.timestamp, c.author, c.body));
            }
        }
        if (m_tagsEditor) {
            m_tagsEditor->setManualTags(r.tags);
            m_tagsEditor->setAutoTags(AutoTagEngine::evaluateRequirement(r, tagCfg, hasAnyLink, hasSuspectLink));
            m_tagsEditor->setSuggestions(tagSuggestions);
        }
    } else if (m_type == ArtifactType::TestCase) {
        const auto tcOpt = m_ws->repo().loadTestCase(m_ownerProjectPath, m_artifactId);
        if (!tcOpt) return;
        const TestCase& tc = *tcOpt;
        updateHeaderBanner(tc.title, tc.version, tc.updatedAt);

        m_tcDiscipline->clear(); m_tcDiscipline->addItems(eff.disciplines);
        m_tcSubsystem->clear(); m_tcSubsystem->addItem(QString()); m_tcSubsystem->addItems(eff.subsystems);
        m_tcSuite->clear(); m_tcSuite->addItem(tr("(Root / No Suite)"), QString());
        for (const auto& s : m_ws->collectTestSuites(QString(), true)) {
            m_tcSuite->addItem(QStringLiteral("%1 — %2").arg(s.id, s.title), s.id);
        }

        m_tcTitle->setText(tc.title);
        const int sIdx = m_tcSuite->findData(tc.suiteId);
        if (sIdx >= 0) m_tcSuite->setCurrentIndex(sIdx);
        m_tcVersion->setText(tc.version);
        m_tcStatus->setCurrentText(tc.status);
        m_tcImportance->setCurrentText(tc.importance);
        m_tcOwner->setText(tc.owner);
        m_tcLevel->setCurrentText(tc.testLevel);
        {
            const QSignalBlocker blockExec(m_tcExecType);
            const int etIdx = m_tcExecType->findData(tc.executionType);
            if (etIdx >= 0) m_tcExecType->setCurrentIndex(etIdx);
        }
        m_tcDiscipline->setCurrentText(tc.discipline);
        m_tcSubsystem->setCurrentText(tc.subsystem);
        m_tcDuration->setValue(tc.estimatedDurationMin);
        m_tcEquipment->setText(tc.testEquipment.join(QStringLiteral(", ")));
        m_tcPrecond->setPlainText(tc.preconditions);
        m_tcEnvCond->setText(tc.environmentalConditions);
        m_tcPostcond->setPlainText(tc.postconditions);

        m_tcDyn.widgets.clear();
        m_tcDyn.backingValues = tc.typeFields;
        applyTestCaseExecutionLayout();

        m_tcStepsTable->setRowCount(tc.steps.size());
        for (int i = 0; i < tc.steps.size(); ++i) {
            m_tcStepsTable->setItem(i, 0, new QTableWidgetItem(tc.steps[i].action));
            m_tcStepsTable->setItem(i, 1, new QTableWidgetItem(tc.steps[i].testData));
            m_tcStepsTable->setItem(i, 2, new QTableWidgetItem(tc.steps[i].expectedResult));
        }

        // Populate Execution History table
        if (m_tcExecTable) {
            m_tcExecTable->setRowCount(0);
            for (const auto& ex : m_ws->collectTestExecutions(QString(), true)) {
                if (ex.testCaseId != tc.id) continue;
                const int row = m_tcExecTable->rowCount();
                m_tcExecTable->insertRow(row);
                m_tcExecTable->setItem(row, 0, new QTableWidgetItem(ex.id));
                m_tcExecTable->setItem(row, 1, new QTableWidgetItem(ex.testPlanId));
                m_tcExecTable->setItem(row, 2, new QTableWidgetItem(ex.buildId));
                m_tcExecTable->setItem(row, 3, new QTableWidgetItem(ex.uutId));
                m_tcExecTable->setItem(row, 4, new QTableWidgetItem(ex.executedBy));
                m_tcExecTable->setItem(row, 5, new QTableWidgetItem(IconProvider::testResult(ex.overallStatus), ex.overallStatus));
                m_tcExecTable->setItem(row, 6, new QTableWidgetItem(ex.executedAt.left(10)));
            }
        }
        if (m_tagsEditor) {
            m_tagsEditor->setManualTags(tc.tags);
            m_tagsEditor->setAutoTags(AutoTagEngine::evaluateTestCase(tc, tagCfg, hasAnyLink, hasSuspectLink));
            m_tagsEditor->setSuggestions(tagSuggestions);
        }
    } else if (m_type == ArtifactType::FmeaItem) {
        const auto fOpt = m_ws->repo().loadFmeaItem(m_ownerProjectPath, m_artifactId);
        if (!fOpt) return;
        const FmeaItem& f = *fOpt;
        const QString fmeaTitle = (!f.itemComponent.isEmpty() && !f.failureMode.isEmpty())
            ? QStringLiteral("%1: %2").arg(f.itemComponent, f.failureMode)
            : (f.itemComponent.isEmpty() ? f.failureMode : f.itemComponent);
        updateHeaderBanner(fmeaTitle, f.version, f.updatedAt);

        {
            const QSignalBlocker blockAnalysis(m_fmAnalysis);
            m_fmAnalysis->clear(); m_fmAnalysis->addItem(tr("(Unassigned Worksheet)"), QString());
            for (const auto& a : m_ws->collectFmeaAnalyses(QString(), true)) {
                m_fmAnalysis->addItem(QStringLiteral("%1 — %2 (%3)").arg(a.id, a.title, a.fmeaType), a.id);
            }
            const int aIdx = m_fmAnalysis->findData(f.analysisId);
            if (aIdx >= 0) m_fmAnalysis->setCurrentIndex(aIdx);
        }

        m_fmVersion->setText(f.version);
        m_fmComponent->setText(f.itemComponent);
        m_fmFunction->setText(f.functionDesc);
        m_fmMode->setText(f.failureMode);
        m_fmEffectLocal->setText(f.effectLocal);
        m_fmEffectSys->setText(f.effectSystem);
        m_fmEffectUser->setText(f.effectEndUser);
        m_fmCause->setText(f.failureCause);
        m_fmMechanism->setText(f.failureMechanism);

        const int cIdx = m_fmClass->findData(f.classification);
        if (cIdx >= 0) m_fmClass->setCurrentIndex(cIdx);
        m_fmSev->setValue(f.severity);
        m_fmPrevCtrl->setText(f.preventionControls);
        m_fmOcc->setValue(f.occurrence);
        m_fmDetCtrl->setText(f.detectionControls);
        m_fmDet->setValue(f.detection);

        m_fmRecActions->setPlainText(f.recommendedActions);
        m_fmActionOwner->setText(f.actionOwner);
        m_fmTargetDate->setText(f.targetDate);
        m_fmActionStatus->setCurrentText(f.actionStatus);
        m_fmActionsTaken->setPlainText(f.actionsTaken);
        m_fmPostSev->setValue(f.postSeverity);
        m_fmPostOcc->setValue(f.postOccurrence);
        m_fmPostDet->setValue(f.postDetection);

        m_fmDyn.widgets.clear();
        m_fmDyn.backingValues = f.typeFields;
        applyFmeaTypeLayout();

        // Trigger initial scale labels
        emit m_fmSev->valueChanged(m_fmSev->value());

        if (m_commentsList) {
            m_commentsList->clear();
            for (const auto& c : f.comments) {
                m_commentsList->addItem(QStringLiteral("[%1] %2: %3").arg(c.timestamp, c.author, c.body));
            }
        }
        if (m_tagsEditor) {
            m_tagsEditor->setManualTags(f.tags);
            m_tagsEditor->setAutoTags(AutoTagEngine::evaluateFmeaItem(f, tagCfg, hasAnyLink, hasSuspectLink));
            m_tagsEditor->setSuggestions(tagSuggestions);
        }
    }

    refreshTraceabilityAndAttachments();
    reloadHistory();
}

static QList<CommentEntry> parseCommentItems(QListWidget* list) {
    QList<CommentEntry> out;
    if (!list) return out;
    for (int i = 0; i < list->count(); ++i) {
        const QString raw = list->item(i)->text();
        // Format: "[timestamp] author: body"
        const int rb = raw.indexOf(QLatin1Char(']'));
        const int col = raw.indexOf(QStringLiteral(": "), rb > 0 ? rb : 0);
        if (raw.startsWith(QLatin1Char('[')) && rb > 1 && col > rb) {
            CommentEntry c;
            c.timestamp = raw.mid(1, rb - 1);
            c.author = raw.mid(rb + 2, col - (rb + 2));
            c.body = raw.mid(col + 2);
            out.append(c);
        } else {
            out.append({QStringLiteral("Engineer"), RepositoryManager::currentIsoTimestamp(), raw});
        }
    }
    return out;
}

bool ArtifactEditorWidget::validateAndSave() {
    if (!m_ws || !m_ws->isOpen()) return false;
    clearValidationBanner();
    if (m_tagsEditor) {
        m_tagsEditor->commitPendingInput();
    }

    if (m_type == ArtifactType::WorkItem) {
        if (m_wiSummary->text().trimmed().isEmpty()) {
            showValidationError(tr("Title / Summary is required."), m_wiSummary, 0);
            return false;
        }
        WorkItem w = m_ws->repo().loadWorkItem(m_ownerProjectPath, m_artifactId).value_or(WorkItem{});
        w.id = m_artifactId;
        w.summary = m_wiSummary->text().trimmed();
        w.workItemType = m_wiType->currentData().toString();
        w.parentId = m_wiParent->currentData().isValid() && !m_wiParent->currentData().toString().isEmpty()
            ? m_wiParent->currentData().toString()
            : m_wiParent->currentText().section(QStringLiteral(" — "), 0, 0).trimmed();
        if (w.parentId == w.id) w.parentId.clear();

        w.discipline = m_wiDiscipline->currentText().trimmed();
        w.subsystem = m_wiSubsystem->currentText().trimmed();
        w.status = m_wiStatus->currentText();
        w.resolution = m_wiResolution->currentText();
        w.priority = m_wiPriority->currentText();
        w.severity = m_wiSeverity->currentText();
        w.owner = m_wiOwner->text().trimmed();
        w.creator = m_wiCreator->text().trimmed();
        const QString canonical = normalizeWorkItemType(w.workItemType);
        if (canonical == QLatin1String("ChangeRequest") || canonical == QLatin1String("Task")) {
            const QString revRaw = (canonical == QLatin1String("ChangeRequest"))
                ? m_wiCrReviewers->text()
                : m_wiTaskReviewers->text();
            QStringList parsedRevs = revRaw.split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (QString& s : parsedRevs) s = s.trimmed();
            w.reviewers = parsedRevs;
        }
        w.milestoneId = m_wiMilestone->currentText().trimmed();
        w.foundIn = m_wiFoundIn->text().trimmed();

        w.pi = m_wiPi->currentText().trimmed();
        w.sprint = m_wiSprint->currentText().trimmed();
        w.targetRelease = m_wiRelease->text().trimmed();
        w.storyPoints = m_wiPoints->value();
        w.wsjf = {m_wiBv->value(), m_wiTc->value(), m_wiRr->value(), m_wiJs->value()};
        w.estimatedHours = m_wiEstH->value();
        w.spentHours = m_wiSpentH->value();
        w.remainingHours = m_wiRemH->value();
        w.percentComplete = m_wiPct->value();
        w.startDate = m_wiStart->text().trimmed();
        w.dueDate = m_wiDue->text().trimmed();

        w.description = m_wiDesc->toPlainText();
        w.acceptanceCriteria.clear();
        for (int i = 0; i < m_wiAcList->count(); ++i) {
            auto* li = m_wiAcList->item(i);
            w.acceptanceCriteria.append({li->text(), li->checkState() == Qt::Checked});
        }
        w.technicalNotes = m_wiTechNotes->toPlainText();

        // Type-specific structured fields
        w.sponsor = m_wiSponsor->text().trimmed();
        w.businessCase = m_wiBusinessCase->toPlainText().trimmed();
        w.scopeBoundaries = m_wiScopeBoundaries->toPlainText().trimmed();
        w.budgetEstimate = m_wiBudgetEstimate->text().trimmed();

        w.targetStakeholders = m_wiStakeholders->text().trimmed();
        w.benefitHypothesis = m_wiBenefitHypothesis->toPlainText().trimmed();

        w.userRole = m_wiUserRole->text().trimmed();
        w.userBenefit = m_wiUserBenefit->text().trimmed();

        w.activityType = m_wiActivityType->currentText().trimmed();
        w.deliverable = m_wiDeliverable->text().trimmed();

        w.detectionPhase = m_wiDetectionPhase->currentText().trimmed();
        w.reproducibility = m_wiReproducibility->currentText().trimmed();
        w.environment = m_wiEnv->toPlainText();
        w.stepsToReproduce = m_wiRepro->toPlainText();
        w.workaround = m_wiWorkaround->toPlainText().trimmed();
        w.rootCause = m_wiRootCause->toPlainText();
        w.correctiveAction = m_wiCorrective->toPlainText();

        w.changeClass = m_wiChangeClass->currentText().trimmed();
        w.changeUrgency = m_wiChangeUrgency->currentText().trimmed();
        w.affectedBaseline = m_wiAffectedBaseline->text().trimmed();
        w.proposedSolution = m_wiProposedSolution->toPlainText().trimmed();
        w.affectedItems = m_wiAffectedItems->toPlainText().trimmed();
        w.technicalImpact = m_wiTechImpact->toPlainText().trimmed();
        w.costImpact = m_wiCostImpact->text().trimmed();
        w.scheduleImpact = m_wiSchedImpact->text().trimmed();
        w.ccbDecision = (canonical == QLatin1String("ChangeRequest")) ? m_wiCcbDecision->currentText().trimmed() : w.ccbDecision;
        w.ccbDecisionDate = m_wiCcbDate->text().trimmed();
        w.ccbNotes = m_wiCcbNotes->toPlainText().trimmed();

        w.comments = parseCommentItems(m_commentsList);
        if (m_tagsEditor) w.tags = m_tagsEditor->manualTags();

        m_ws->saveWorkItem(m_ownerProjectPath, w);
    } else if (m_type == ArtifactType::Requirement) {
        const QString itemKind = m_reqItemKind->currentData().toString();
        const bool isHeading = (itemKind == QLatin1String("Heading"));
        if (m_reqTitle->text().trimmed().isEmpty()) {
            showValidationError(tr("Title is required."), m_reqTitle, 0);
            return false;
        }
        if (m_reqVersion->text().trimmed().isEmpty()) {
            showValidationError(tr("Version is required."), m_reqVersion, 0);
            return false;
        }
        if (!isHeading) {
            if (m_reqStatement->toPlainText().trimmed().isEmpty()) {
                showValidationError(tr("Normative Requirement Statement is required."), m_reqStatement, 0);
                return false;
            }
            if (!m_reqVmTest->isChecked() && !m_reqVmAnalysis->isChecked() &&
                !m_reqVmInspection->isChecked() && !m_reqVmDemo->isChecked()) {
                showValidationError(tr("Select at least one Verification Method."), m_reqVmTest, 1);
                return false;
            }
        }

        Requirement r = m_ws->repo().loadRequirement(m_ownerProjectPath, m_artifactId).value_or(Requirement{});
        const QString beforeYaml = YamlSerializer::toYaml(r);
        const QString beforeVer = r.version.isEmpty() ? QStringLiteral("1.0") : r.version;
        r.id = m_artifactId;
        r.itemKind = itemKind.isEmpty() ? QStringLiteral("Requirement") : itemKind;
        r.title = m_reqTitle->text().trimmed();
        r.specId = m_reqSpec->currentData().toString();
        r.parentReqId = m_reqParent->currentData().isValid() && !m_reqParent->currentData().toString().isEmpty()
            ? m_reqParent->currentData().toString()
            : m_reqParent->currentText().section(QStringLiteral(" — "), 0, 0).trimmed();
        if (r.parentReqId == r.id) r.parentReqId.clear();

        r.version = m_reqVersion->text().trimmed();
        r.status = m_reqStatus->currentText();
        r.reqType = m_reqType->currentText();
        r.priority = m_reqPriority->currentData().toString();
        r.discipline = m_reqDiscipline->currentText().trimmed();
        r.subsystem = m_reqSubsystem->currentText().trimmed();
        r.safetyLevel = m_reqSafety->currentData().toString();
        r.statement = m_reqStatement->toPlainText();
        r.rationale = m_reqRationale->toPlainText();
        r.assumptions = m_reqAssumptions->toPlainText();

        r.verificationMethods.clear();
        if (m_reqVmTest->isChecked()) r.verificationMethods.append(QStringLiteral("Test"));
        if (m_reqVmAnalysis->isChecked()) r.verificationMethods.append(QStringLiteral("Analysis"));
        if (m_reqVmInspection->isChecked()) r.verificationMethods.append(QStringLiteral("Inspection"));
        if (m_reqVmDemo->isChecked()) r.verificationMethods.append(QStringLiteral("Demonstration"));

        r.acceptanceThreshold = {
            m_reqTarget->text().trimmed(),
            m_reqTol->text().trimmed(),
            m_reqUnit->text().trimmed()
        };
        r.sourceReference = m_reqSourceRef->text().trimmed();
        r.riskLevel = m_reqRisk->currentText();
        r.owner = m_reqOwner->text().trimmed();
        r.approver = m_reqApprover->text().trimmed();
        r.typeFields = isHeading ? QMap<QString, QString>{} : collectDynamicFields(m_reqDyn);
        r.comments = parseCommentItems(m_commentsList);
        if (m_tagsEditor) r.tags = m_tagsEditor->manualTags();
        if (YamlSerializer::toYaml(r) != beforeYaml) {
            r.version = autoIncrementMinorVersion(beforeVer);
            m_reqVersion->setText(r.version);
        }

        m_ws->saveRequirement(m_ownerProjectPath, r);
    } else if (m_type == ArtifactType::TestCase) {
        if (m_tcTitle->text().trimmed().isEmpty()) {
            showValidationError(tr("Test Case Title is required."), m_tcTitle, 0);
            return false;
        }
        if (m_tcStepsTable->rowCount() == 0) {
            showValidationError(tr("Add at least one Test Step with an Action and Expected Result."), m_tcStepsTable, 1);
            return false;
        }
        for (int i = 0; i < m_tcStepsTable->rowCount(); ++i) {
            const QString act = m_tcStepsTable->item(i, 0) ? m_tcStepsTable->item(i, 0)->text().trimmed() : QString();
            const QString exp = m_tcStepsTable->item(i, 2) ? m_tcStepsTable->item(i, 2)->text().trimmed() : QString();
            if (act.isEmpty() || exp.isEmpty()) {
                showValidationError(tr("Step %1 must specify both Action and Expected Result.").arg(i + 1), m_tcStepsTable, 1);
                return false;
            }
        }

        TestCase tc = m_ws->repo().loadTestCase(m_ownerProjectPath, m_artifactId).value_or(TestCase{});
        const QString beforeYaml = YamlSerializer::toYaml(tc);
        const QString beforeVer = tc.version.isEmpty() ? QStringLiteral("1.0") : tc.version;
        tc.id = m_artifactId;
        tc.title = m_tcTitle->text().trimmed();
        tc.suiteId = m_tcSuite->currentData().toString();
        tc.version = m_tcVersion->text().trimmed().isEmpty() ? QStringLiteral("1.0") : m_tcVersion->text().trimmed();
        tc.status = m_tcStatus->currentText();
        tc.importance = m_tcImportance->currentText();
        tc.owner = m_tcOwner->text().trimmed();
        tc.testLevel = m_tcLevel->currentText();
        tc.executionType = m_tcExecType->currentData().toString();
        tc.discipline = m_tcDiscipline->currentText().trimmed();
        tc.subsystem = m_tcSubsystem->currentText().trimmed();
        tc.estimatedDurationMin = m_tcDuration->value();
        tc.testEquipment = m_tcEquipment->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (QString& s : tc.testEquipment) s = s.trimmed();
        tc.preconditions = m_tcPrecond->toPlainText();
        tc.environmentalConditions = m_tcEnvCond->text().trimmed();
        tc.postconditions = m_tcPostcond->toPlainText();
        tc.typeFields = collectDynamicFields(m_tcDyn);
        if (m_tagsEditor) tc.tags = m_tagsEditor->manualTags();
        tc.steps.clear();
        for (int i = 0; i < m_tcStepsTable->rowCount(); ++i) {
            TestStep st;
            st.stepNumber = i + 1;
            st.action = m_tcStepsTable->item(i, 0)->text().trimmed();
            st.testData = m_tcStepsTable->item(i, 1) ? m_tcStepsTable->item(i, 1)->text().trimmed() : QString();
            st.expectedResult = m_tcStepsTable->item(i, 2)->text().trimmed();
            tc.steps.append(st);
        }

        if (YamlSerializer::toYaml(tc) != beforeYaml) {
            tc.version = autoIncrementMinorVersion(beforeVer);
            m_tcVersion->setText(tc.version);
        }
        m_ws->saveTestCase(m_ownerProjectPath, tc);
    } else if (m_type == ArtifactType::FmeaItem) {
        if (m_fmComponent->text().trimmed().isEmpty()) {
            showValidationError(tr("Component / Item name is required."), m_fmComponent, 0);
            return false;
        }
        if (m_fmFunction->text().trimmed().isEmpty()) {
            showValidationError(tr("Intended Function is required."), m_fmFunction, 0);
            return false;
        }
        if (m_fmMode->text().trimmed().isEmpty()) {
            showValidationError(tr("Failure Mode is required."), m_fmMode, 0);
            return false;
        }
        if (m_fmCause->text().trimmed().isEmpty()) {
            showValidationError(tr("Failure Root Cause is required."), m_fmCause, 0);
            return false;
        }

        FmeaItem f = m_ws->repo().loadFmeaItem(m_ownerProjectPath, m_artifactId).value_or(FmeaItem{});
        const QString beforeYaml = YamlSerializer::toYaml(f);
        const QString beforeVer = f.version.isEmpty() ? QStringLiteral("1.0") : f.version;
        f.id = m_artifactId;
        f.analysisId = m_fmAnalysis->currentData().toString();
        f.version = m_fmVersion->text().trimmed().isEmpty() ? QStringLiteral("1.0") : m_fmVersion->text().trimmed();
        f.itemComponent = m_fmComponent->text().trimmed();
        f.functionDesc = m_fmFunction->text().trimmed();
        f.failureMode = m_fmMode->text().trimmed();
        f.effectLocal = m_fmEffectLocal->text().trimmed();
        f.effectSystem = m_fmEffectSys->text().trimmed();
        f.effectEndUser = m_fmEffectUser->text().trimmed();
        f.failureCause = m_fmCause->text().trimmed();
        f.failureMechanism = m_fmMechanism->text().trimmed();

        f.classification = m_fmClass->currentData().toString();
        f.severity = m_fmSev->value();
        f.preventionControls = m_fmPrevCtrl->text().trimmed();
        f.occurrence = m_fmOcc->value();
        f.detectionControls = m_fmDetCtrl->text().trimmed();
        f.detection = m_fmDet->value();

        f.recommendedActions = m_fmRecActions->toPlainText();
        f.actionOwner = m_fmActionOwner->text().trimmed();
        f.targetDate = m_fmTargetDate->text().trimmed();
        f.actionStatus = m_fmActionStatus->currentText();
        f.actionsTaken = m_fmActionsTaken->toPlainText();
        f.postSeverity = m_fmPostSev->value();
        f.postOccurrence = m_fmPostOcc->value();
        f.postDetection = m_fmPostDet->value();
        f.typeFields = collectDynamicFields(m_fmDyn);
        f.comments = parseCommentItems(m_commentsList);
        if (m_tagsEditor) f.tags = m_tagsEditor->manualTags();
        if (YamlSerializer::toYaml(f) != beforeYaml) {
            f.version = autoIncrementMinorVersion(beforeVer);
            m_fmVersion->setText(f.version);
        }

        m_ws->saveFmeaItem(m_ownerProjectPath, f);
    }

    loadData();
    emit artifactSaved(m_artifactId);
    return true;
}

void ArtifactEditorWidget::bumpVersion() {
    QLineEdit* verEdit = nullptr;
    if (m_type == ArtifactType::Requirement) verEdit = m_reqVersion;
    else if (m_type == ArtifactType::TestCase) verEdit = m_tcVersion;
    else if (m_type == ArtifactType::FmeaItem) verEdit = m_fmVersion;
    if (!verEdit) return;

    const QStringList parts = verEdit->text().trimmed().split(QLatin1Char('.'));
    const int major = parts.size() >= 1 ? parts[0].toInt() : 1;
    const int minor = parts.size() >= 2 ? parts[1].toInt() : 0;
    verEdit->setText(QStringLiteral("%1.%2").arg(major <= 0 ? 1 : major).arg(minor + 1));
    validateAndSave();
}

void ArtifactEditorWidget::deleteArtifact() {
    if (!m_ws || !m_ws->isOpen()) return;
    if (QMessageBox::question(this, tr("Delete Artifact"),
                              tr("Permanently delete %1 from disk?").arg(m_artifactId)) != QMessageBox::Yes) {
        return;
    }
    const QString id = m_artifactId;
    if (m_type == ArtifactType::WorkItem) m_ws->deleteWorkItem(m_ownerProjectPath, id);
    else if (m_type == ArtifactType::Requirement) m_ws->deleteRequirement(m_ownerProjectPath, id);
    else if (m_type == ArtifactType::TestCase) m_ws->deleteTestCase(m_ownerProjectPath, id);
    else if (m_type == ArtifactType::FmeaItem) m_ws->deleteFmeaItem(m_ownerProjectPath, id);
    emit artifactDeleted(id);
}

// ---------------------------------------------------------------------------
// Traceability, History & Attachments Operations
// ---------------------------------------------------------------------------
void ArtifactEditorWidget::showTraceabilityTab() {
    if (m_tabs && m_traceTabIndex >= 0 && m_traceTabIndex < m_tabs->count()) {
        m_tabs->setCurrentIndex(m_traceTabIndex);
    }
}

void ArtifactEditorWidget::showHistoryTab() {
    if (m_tabs && m_historyTabIndex >= 0 && m_historyTabIndex < m_tabs->count()) {
        m_tabs->setCurrentIndex(m_historyTabIndex);
    }
}

void ArtifactEditorWidget::reloadHistory() {
    if (!m_ws || !m_ws->isOpen() || !m_historyWidget) return;
    const auto entries = m_ws->artifactHistory(m_artifactId);
    m_historyWidget->setArtifactHistory(m_artifactId, entries);
    if (m_tabs && m_historyTabIndex >= 0 && m_historyTabIndex < m_tabs->count()) {
        if (entries.isEmpty()) {
            m_tabs->setTabText(m_historyTabIndex, tr("History"));
        } else {
            m_tabs->setTabText(m_historyTabIndex, tr("History (%1)").arg(entries.size()));
        }
    }
}

bool ArtifactEditorWidget::eventFilter(QObject* watched, QEvent* event) {
    if (event && event->type() == QEvent::KeyPress) {
        auto* table = qobject_cast<QTableWidget*>(watched);
        if (table && m_linkTables.contains(table)) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                const int row = table->currentRow();
                if (row >= 0) {
                    activateLinkTableRow(table, row);
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

QTableWidget* ArtifactEditorWidget::activeLinkTable() const {
    if (!m_linkCategoryTabs) return nullptr;
    QWidget* curPage = m_linkCategoryTabs->currentWidget();
    return curPage ? curPage->findChild<QTableWidget*>() : nullptr;
}

void ArtifactEditorWidget::syncSelectionFromTable(QTableWidget* table) {
    if (!table || !table->selectionModel()) {
        m_selectedRow.reset();
        m_hasSelectedEdge = false;
        showEmptyLinkDetail();
        updateTraceActionButtons();
        return;
    }
    const auto sel = table->selectionModel()->selectedRows();
    if (sel.isEmpty()) {
        m_selectedRow.reset();
        m_hasSelectedEdge = false;
        showEmptyLinkDetail();
        updateTraceActionButtons();
        return;
    }
    const int r = sel.first().row();
    auto* c0 = table->item(r, 0);
    if (!c0) {
        m_selectedRow.reset();
        m_hasSelectedEdge = false;
        showEmptyLinkDetail();
        updateTraceActionButtons();
        return;
    }
    const int idx = c0->data(Qt::UserRole).toInt();
    if (idx < 0 || idx >= m_canonicalRows.size()) {
        m_selectedRow.reset();
        m_hasSelectedEdge = false;
        showEmptyLinkDetail();
        updateTraceActionButtons();
        return;
    }
    const auto& entry = m_canonicalRows[idx];
    m_selectedRow = entry;
    m_hasSelectedEdge = true;
    m_selectedEdge = entry.primaryRecord;
    m_selectedEdgeIsOutgoing = entry.primaryIsOutgoing;
    showLinkDetail(entry.primaryRecord, entry.primaryIsOutgoing);
    updateTraceActionButtons();
}

void ArtifactEditorWidget::clearAllLinkTableSelections(QTableWidget* except) {
    for (auto* t : m_linkTables) {
        if (!t || t == except) continue;
        const QSignalBlocker blocker(t);
        t->clearSelection();
        t->setCurrentCell(-1, -1);
    }
}

void ArtifactEditorWidget::activateLinkTableRow(QTableWidget* table, int row) {
    if (!table || row < 0 || row >= table->rowCount()) return;
    auto* c0 = table->item(row, 0);
    if (!c0) return;
    const int idx = c0->data(Qt::UserRole).toInt();
    if (idx < 0 || idx >= m_canonicalRows.size()) return;
    const auto& entry = m_canonicalRows[idx];
    const bool onlyBrokenOutgoing = entry.anyBroken && !entry.incomingLink.has_value();
    if (!entry.peerId.isEmpty() && !onlyBrokenOutgoing) {
        emit navigateToArtifact(entry.peerId);
    }
}

void ArtifactEditorWidget::showEmptyLinkDetail() {
    m_detailOpenTargetId.clear();
    if (m_traceDetailPanel) {
        m_traceDetailPanel->setVisible(false);
    }
}

void ArtifactEditorWidget::showLinkDetail(const IndexedLinkRecord& link, bool isOutgoing) {
    if (!m_traceDetailStack || !m_traceDetailPanel) return;

    // Healthy links do not open the bottom drawer — tables/graph keep 100% of vertical space
    if (!link.suspect && !link.broken) {
        m_detailOpenTargetId.clear();
        m_traceDetailPanel->setVisible(false);
        return;
    }

    if (link.suspect && !link.broken && m_ws && m_ws->isOpen() && m_suspectDiffWidget) {
        const auto diff = m_ws->suspectLinkDiff(link.targetId, link.recordedHash, link.recordedVersion);
        m_suspectDiffWidget->setSuspectDiff(link, diff);
        m_traceDetailPanel->setTitle(tr("Suspect Link Review — What Changed"));
        m_traceDetailStack->setCurrentIndex(1);
        m_traceDetailPanel->setVisible(true);
        if (m_traceMainSplitter) {
            const auto sz = m_traceMainSplitter->sizes();
            if (sz.size() >= 2 && sz[1] < 180) {
                m_traceMainSplitter->setSizes({320, 210});
            }
        }
        return;
    }

    // Broken link details
    const QString srcProjLabel = m_ws ? m_ws->projectDisplayLabel(link.sourceProject) : link.sourceProject;
    const QString srcDisp = formatArtifactDisplayId(link.sourceId, link.sourceType, srcProjLabel, link.sourceProject);
    const QString tgtDisp = link.targetId;
    const QString otherDisp = isOutgoing ? tgtDisp : srcDisp;

    m_traceDetailPanel->setTitle(tr("Broken Link Details"));
    m_detailHeadlineLbl->setText(tr("Target '%1' no longer exists in this workspace").arg(otherDisp));
    m_detailMetaLbl->setText(
        tr("Link: %1  →  [%2]  →  %3   •   %4")
            .arg(srcDisp,
                 link.relation,
                 tgtDisp,
                 (isOutgoing && link.sourceId == m_artifactId)
                     ? tr("Remove this outgoing link to keep traceability clean.")
                     : tr("This incoming link references a missing artifact.")));

    m_detailOpenTargetId.clear();
    if (m_detailOpenBtn) {
        m_detailOpenBtn->setVisible(false);
    }
    if (m_detailRemoveBtn) {
        const bool canRemove = isOutgoing && link.sourceId == m_artifactId;
        m_detailRemoveBtn->setVisible(canRemove);
        m_detailRemoveBtn->setEnabled(canRemove);
    }
    m_traceDetailStack->setCurrentIndex(0);
    m_traceDetailPanel->setVisible(true);
    if (m_traceMainSplitter) {
        const auto sz = m_traceMainSplitter->sizes();
        if (sz.size() >= 2 && sz[1] < 110) {
            m_traceMainSplitter->setSizes({380, 120});
        }
    }
}

void ArtifactEditorWidget::updateTraceActionButtons() {
    if (m_btnRemoveLink) {
        const bool canRemove = m_selectedRow
            ? (m_selectedRow->outgoingLink.has_value() && m_selectedRow->outgoingLink->sourceId == m_artifactId)
            : (m_hasSelectedEdge && m_selectedEdgeIsOutgoing && m_selectedEdge.sourceId == m_artifactId);
        m_btnRemoveLink->setEnabled(canRemove);
    }
    if (m_btnClearSuspect) {
        const bool canClear = m_selectedRow
            ? (m_selectedRow->anySuspect && !m_selectedRow->anyBroken)
            : (m_hasSelectedEdge && m_selectedEdge.suspect && !m_selectedEdge.broken);
        m_btnClearSuspect->setVisible(canClear);
        m_btnClearSuspect->setEnabled(canClear);
    }
}

void ArtifactEditorWidget::populateLinksTables() {
    if (!m_linkCategoryTabs) return;

    const QString q = m_linksFilterEdit ? m_linksFilterEdit->text().trimmed().toLower() : QString();
    const int dirMode = m_linksDirFilter;
    const bool idFirst = m_labelIdFirst;

    auto fmtVer = [](const QString& v) {
        if (v.isEmpty()) return QStringLiteral("—");
        return v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? v : QStringLiteral("v%1").arg(v);
    };

    QString prevActiveTabKey;
    if (QWidget* curPage = m_linkCategoryTabs->currentWidget()) {
        prevActiveTabKey = curPage->property("categoryKey").toString();
    }
    const QString prevCatKey = m_selectedRow ? m_selectedRow->categoryKey : QString();
    const QString prevPeerId = m_selectedRow ? m_selectedRow->peerId : QString();

    m_syncingTableSelection = true;
    const QSignalBlocker tabsBlocker(m_linkCategoryTabs);
    m_linkTables.clear();
    while (m_linkCategoryTabs->count() > 0) {
        QWidget* page = m_linkCategoryTabs->widget(0);
        m_linkCategoryTabs->removeTab(0);
        if (page) {
            page->setParent(nullptr);
            page->deleteLater();
        }
    }

    // Group filtered canonical rows by category while preserving canonical ordering
    struct CategoryBucket {
        int order = 100;
        QString key;
        QString title;
        QList<int> rowIndices;
    };
    QList<CategoryBucket> orderedBuckets;
    QMap<QString, int> bucketLookup;

    for (int i = 0; i < m_canonicalRows.size(); ++i) {
        const auto& row = m_canonicalRows[i];

        if (dirMode == 1 && !row.outgoingLink.has_value()) continue;
        if (dirMode == 2 && !row.incomingLink.has_value()) continue;
        if (dirMode == 3 && !row.anySuspect && !row.anyBroken) continue;

        const QString healthSearch = row.anyBroken
            ? tr("broken")
            : (row.anySuspect ? tr("suspect") : tr("ok"));

        if (!q.isEmpty()) {
            const QString typeLabel = artifactTypeDisplayName(row.peerType);
            const QString outRel = row.outgoingLink ? row.outgoingLink->relation.toLower() : QString();
            const QString inRel = row.incomingLink ? row.incomingLink->relation.toLower() : QString();
            const bool match = row.peerId.toLower().contains(q)
                || row.peerDisplayId.toLower().contains(q)
                || row.peerTitle.toLower().contains(q)
                || row.categoryKey.toLower().contains(q)
                || row.categoryTitle.toLower().contains(q)
                || outRel.contains(q)
                || inRel.contains(q)
                || typeLabel.toLower().contains(q)
                || row.peerStatus.toLower().contains(q)
                || row.peerProjectLabel.toLower().contains(q)
                || healthSearch.contains(q);
            if (!match) continue;
        }

        auto it = bucketLookup.find(row.categoryKey);
        if (it == bucketLookup.end()) {
            bucketLookup.insert(row.categoryKey, orderedBuckets.size());
            orderedBuckets.append({row.categoryOrder, row.categoryKey, row.categoryTitle, {i}});
        } else {
            orderedBuckets[it.value()].rowIndices.append(i);
        }
    }

    std::stable_sort(orderedBuckets.begin(), orderedBuckets.end(),
                     [](const CategoryBucket& a, const CategoryBucket& b) {
                         if (a.order != b.order) return a.order < b.order;
                         return a.key < b.key;
                     });

    if (orderedBuckets.isEmpty()) {
        auto* emptyPage = new QWidget(m_linkCategoryTabs);
        emptyPage->setProperty("categoryKey", QStringLiteral("all"));
        auto* emptyLay = new QVBoxLayout(emptyPage);
        emptyLay->setContentsMargins(4, 4, 4, 4);
        emptyLay->setSpacing(0);

        auto* emptyLbl = new QLabel(
            m_canonicalRows.isEmpty()
                ? tr("No traceability links yet. Click '+ Add Link' to connect related engineering items.")
                : tr("No links match the current filter."),
            emptyPage);
        emptyLbl->setWordWrap(true);
        emptyLbl->setAlignment(Qt::AlignCenter);
        emptyLbl->setForegroundRole(QPalette::PlaceholderText);
        emptyLbl->setMargin(24);
        emptyLay->addStretch(1);
        emptyLay->addWidget(emptyLbl);
        emptyLay->addStretch(1);

        m_linkCategoryTabs->addTab(emptyPage, IconProvider::link(), tr("All (0)"));
        m_linkCategoryTabs->setCurrentIndex(0);
        m_syncingTableSelection = false;

        m_selectedRow.reset();
        m_hasSelectedEdge = false;
        showEmptyLinkDetail();
        updateTraceActionButtons();
        return;
    }

    const QFont boldFont = AppSettings::makeBoldFont(font());

    auto createLinkTable = [&](QWidget* parentPage,
                               const QString& categoryKey,
                               const QList<int>& rowIndices) -> QTableWidget* {
        const int rowCount = rowIndices.size();
        constexpr int colCount = 7;

        auto* table = new QTableWidget(rowCount, colCount, parentPage);
        table->setObjectName(QStringLiteral("ArtifactLinksTable_%1").arg(categoryKey));
        table->setProperty("categoryKey", categoryKey);

        table->setHorizontalHeaderLabels({
            tr("Relation"), tr("Type"), tr("Artifact"), tr("ID"), tr("Status"), tr("Project"), tr("Health")
        });

        // Exact DashboardView::configureDashboardTable styling (all columns Interactive)
        styleCompactTable(table);
        configureInteractiveHeader(table->horizontalHeader(), 38);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setWordWrap(false);
        table->setTextElideMode(Qt::ElideRight);
        table->setContextMenuPolicy(Qt::CustomContextMenu);
        table->horizontalHeader()->setHighlightSections(false);
        if (AppSettings::traceColorizeHealth()) {
            table->setItemDelegateForColumn(6, new BeveledBadgeDelegate(BadgeMode::Status, table));
        }

        for (int r = 0; r < rowCount; ++r) {
            const int idx = rowIndices[r];
            const auto& entry = m_canonicalRows[idx];
            const auto& rec = entry.primaryRecord;

            QString verDetail;
            QString healthStr;
            if (entry.anyBroken) {
                verDetail = QStringLiteral("—");
                healthStr = tr("✖ Broken");
            } else if (entry.anySuspect) {
                const QString recV = fmtVer(rec.recordedVersion);
                const QString curV = fmtVer(rec.currentTargetVersion);
                const bool hasVerChange = !rec.recordedVersion.isEmpty() &&
                                          !rec.currentTargetVersion.isEmpty() &&
                                          rec.recordedVersion != rec.currentTargetVersion;
                verDetail = hasVerChange
                    ? QStringLiteral("%1 → %2").arg(recV, curV)
                    : tr("%1 (modified)").arg(curV);
                healthStr = hasVerChange
                    ? tr("⚠ Suspect (%1→%2)").arg(recV, curV)
                    : tr("⚠ Suspect");
            } else {
                verDetail = fmtVer(entry.peerVersion);
                healthStr = tr("OK");
            }

            // 0: Relation
            auto* cRel = new QTableWidgetItem(entry.categoryTitle);
            cRel->setData(Qt::UserRole, idx);
            table->setItem(r, 0, cRel);

            // 1: Type (with corresponding artifact type icon)
            QString peerSubType;
            if (m_ws && m_ws->isOpen() && !entry.peerId.isEmpty()) {
                if (const auto sum = m_ws->index().findArtifact(entry.peerId)) {
                    peerSubType = sum->subType;
                }
            }
            const QString typeText = artifactTypeDisplayName(entry.peerType);
            auto* cType = new QTableWidgetItem(IconProvider::artifactType(entry.peerType, peerSubType), typeText);
            cType->setToolTip(typeText);
            table->setItem(r, 1, cType);

            // 2: Artifact (Title in Title First mode, or DisplayID — Title in ID First mode)
            const QString artText = idFirst
                ? (entry.peerTitle.isEmpty() ? entry.peerDisplayId
                                             : QStringLiteral("%1 — %2").arg(entry.peerDisplayId, entry.peerTitle))
                : (entry.peerTitle.isEmpty() ? entry.peerDisplayId : entry.peerTitle);
            auto* cArt = new QTableWidgetItem(artText);
            QString artTip = entry.peerTitle.isEmpty()
                ? entry.peerDisplayId
                : QStringLiteral("%1 — %2").arg(entry.peerDisplayId, entry.peerTitle);
            if (!verDetail.isEmpty() && verDetail != QLatin1String("—")) {
                artTip += QStringLiteral("\n%1: %2").arg(tr("Version"), verDetail);
            }
            cArt->setToolTip(artTip);
            table->setItem(r, 2, cArt);

            // 3: ID (formatted display ID, bold; raw ID preserved in Qt::UserRole)
            auto* cId = new QTableWidgetItem(entry.peerDisplayId);
            cId->setFont(boldFont);
            cId->setData(Qt::UserRole, entry.peerId);
            QString idTip = (entry.peerDisplayId == entry.peerId)
                ? entry.peerDisplayId
                : QStringLiteral("%1 (%2)").arg(entry.peerDisplayId, entry.peerId);
            if (!verDetail.isEmpty() && verDetail != QLatin1String("—")) {
                idTip += QStringLiteral("  •  %1").arg(verDetail);
            }
            cId->setToolTip(idTip);
            table->setItem(r, 3, cId);

            // 4: Status
            auto* cStatus = new QTableWidgetItem(entry.peerStatus.isEmpty() ? QStringLiteral("—") : entry.peerStatus);
            table->setItem(r, 4, cStatus);

            // 5: Project (clamped interactive width, full label in tooltip)
            const QString projText = entry.peerProjectLabel.isEmpty() ? QStringLiteral("—") : entry.peerProjectLabel;
            auto* cProj = new QTableWidgetItem(projText);
            cProj->setToolTip(projText);
            table->setItem(r, 5, cProj);

            // 6: Health (BeveledBadgeDelegate)
            auto* cHealth = new QTableWidgetItem(healthStr);
            cHealth->setData(Qt::UserRole, entry.anySuspect);
            if (entry.anyBroken) {
                cHealth->setToolTip(tr("Target '%1' does not exist in this workspace.").arg(entry.peerDisplayId));
            } else if (entry.anySuspect) {
                cHealth->setToolTip(tr("Target '%1' changed (%2) since verification. Select this row to inspect exact field diffs.")
                                        .arg(entry.peerDisplayId, verDetail));
            } else {
                cHealth->setToolTip(tr("Link is healthy and synchronized (%1).").arg(verDetail));
            }
            table->setItem(r, 6, cHealth);
        }

        constexpr int colArtifact = 2;
        fitInteractiveTableColumns(table, colArtifact, 260, {}, 200);
        QTimer::singleShot(0, table, [table]() {
            fitInteractiveTableColumns(table, colArtifact, 260, {}, 200);
        });

        table->installEventFilter(this);

        connect(table, &QTableWidget::itemSelectionChanged, this, [this, table]() {
            if (m_syncingTableSelection) return;
            m_syncingTableSelection = true;

            const auto sel = table->selectionModel() ? table->selectionModel()->selectedRows() : QModelIndexList{};
            if (sel.isEmpty()) {
                m_syncingTableSelection = false;
                if (table == activeLinkTable()) {
                    m_selectedRow.reset();
                    m_hasSelectedEdge = false;
                    showEmptyLinkDetail();
                    updateTraceActionButtons();
                }
                return;
            }

            clearAllLinkTableSelections(table);
            m_syncingTableSelection = false;
            syncSelectionFromTable(table);
        });

        connect(table, &QTableWidget::cellDoubleClicked, this, [this, table](int row, int) {
            activateLinkTableRow(table, row);
        });

        connect(table, &QWidget::customContextMenuRequested, this, [this, table](const QPoint& pos) {
            const QModelIndex hit = table->indexAt(pos);
            if (!hit.isValid()) return;
            const int row = hit.row();
            table->selectRow(row);
            table->setCurrentCell(row, 0);

            auto* c0 = table->item(row, 0);
            if (!c0) return;
            const int idx = c0->data(Qt::UserRole).toInt();
            if (idx < 0 || idx >= m_canonicalRows.size()) return;
            const auto& entry = m_canonicalRows[idx];

            QMenu menu(table);
            const bool onlyBrokenOutgoing = entry.anyBroken && !entry.incomingLink.has_value();
            auto* actOpen = menu.addAction(IconProvider::link(), tr("Open Linked Artifact"));
            actOpen->setEnabled(!entry.peerId.isEmpty() && !onlyBrokenOutgoing);
            connect(actOpen, &QAction::triggered, this, [this, peerId = entry.peerId]() {
                if (!peerId.isEmpty()) emit navigateToArtifact(peerId);
            });

            if (entry.anySuspect && !entry.anyBroken) {
                auto* actReview = menu.addAction(IconProvider::suspectLink(), tr("Mark Suspect Link Reviewed"));
                connect(actReview, &QAction::triggered, this, &ArtifactEditorWidget::onClearSelectedSuspect);
            }

            if (entry.outgoingLink.has_value() && entry.outgoingLink->sourceId == m_artifactId) {
                menu.addSeparator();
                auto* actRemove = menu.addAction(IconProvider::del(), tr("Remove Outgoing Link"));
                connect(actRemove, &QAction::triggered, this, &ArtifactEditorWidget::onRemoveSelectedLink);
            }

            menu.exec(table->viewport()->mapToGlobal(pos));
        });

        m_linkTables.append(table);
        return table;
    };

    // Flatten all filtered rows in canonical order for Tab 0 ("All")
    QList<int> allRowIndices;
    int totalSuspect = 0;
    int totalBroken = 0;
    for (const auto& bucket : orderedBuckets) {
        for (int idx : bucket.rowIndices) {
            allRowIndices.append(idx);
            const auto& row = m_canonicalRows[idx];
            if (row.anyBroken) ++totalBroken;
            else if (row.anySuspect) ++totalSuspect;
        }
    }

    // Tab 0: All (<total>) — single unified table with Relation + Type columns
    {
        auto* allPage = new QWidget(m_linkCategoryTabs);
        allPage->setProperty("categoryKey", QStringLiteral("all"));
        auto* allLay = new QVBoxLayout(allPage);
        allLay->setContentsMargins(4, 4, 4, 4);
        allLay->setSpacing(0);
        auto* allTable = createLinkTable(allPage, QStringLiteral("all"), allRowIndices);
        allLay->addWidget(allTable, 1);

        const QIcon allIcon = (totalSuspect > 0 || totalBroken > 0)
            ? IconProvider::suspectLink()
            : IconProvider::link();
        m_linkCategoryTabs->addTab(allPage, allIcon, tr("All (%1)").arg(allRowIndices.size()));
    }

    // Restore active tab (always Tab 0 "All")
    Q_UNUSED(prevActiveTabKey);
    m_linkCategoryTabs->setCurrentIndex(0);

    // Restore previously selected row inside the active tab's table if still present
    QTableWidget* activeTbl = activeLinkTable();
    int restoreRow = -1;
    int restoreCanonicalIdx = -1;
    if (activeTbl && !prevPeerId.isEmpty()) {
        for (int r = 0; r < activeTbl->rowCount(); ++r) {
            auto* c0 = activeTbl->item(r, 0);
            if (!c0) continue;
            const int idx = c0->data(Qt::UserRole).toInt();
            if (idx < 0 || idx >= m_canonicalRows.size()) continue;
            const auto& entry = m_canonicalRows[idx];
            if (entry.categoryKey == prevCatKey && entry.peerId == prevPeerId) {
                restoreRow = r;
                restoreCanonicalIdx = idx;
                break;
            }
        }
    }

    if (activeTbl && restoreRow >= 0 && restoreCanonicalIdx >= 0 && restoreCanonicalIdx < m_canonicalRows.size()) {
        {
            const QSignalBlocker sb(activeTbl);
            activeTbl->selectRow(restoreRow);
            activeTbl->setCurrentCell(restoreRow, 0);
        }
        m_syncingTableSelection = false;
        const auto& entry = m_canonicalRows[restoreCanonicalIdx];
        m_selectedRow = entry;
        m_hasSelectedEdge = true;
        m_selectedEdge = entry.primaryRecord;
        m_selectedEdgeIsOutgoing = entry.primaryIsOutgoing;
        showLinkDetail(entry.primaryRecord, entry.primaryIsOutgoing);
    } else {
        m_syncingTableSelection = false;
        m_selectedRow.reset();
        m_hasSelectedEdge = false;
        showEmptyLinkDetail();
    }
    updateTraceActionButtons();
}

void ArtifactEditorWidget::refreshTraceabilityAndAttachments() {
    m_canonicalRows.clear();
    if (m_attTable) m_attTable->setRowCount(0);
    if (!m_ws || !m_ws->isOpen()) {
        if (m_suspectFilterBtn) m_suspectFilterBtn->setVisible(false);
        populateLinksTables();
        return;
    }

    const auto out = m_ws->index().outgoingLinks(m_artifactId);
    const auto in = m_ws->index().incomingLinks(m_artifactId);

    QMap<QString, int> dedupMap; // "<categoryKey>|<peerId>" -> index in m_canonicalRows

    for (const auto& r : out) {
        const auto cat = classifyCanonicalLink(r.relation, true);
        const QString peerId = r.targetId;
        const QString projLabel = r.broken ? QStringLiteral("—") : m_ws->projectDisplayLabel(r.targetProject);
        const QString peerDisp = formatArtifactDisplayId(peerId, r.targetType, r.broken ? QString() : projLabel, r.targetProject);
        const QString dedupKey = QStringLiteral("%1|%2").arg(cat.key, peerId);

        auto it = dedupMap.find(dedupKey);
        if (it == dedupMap.end()) {
            CanonicalLinkRow row;
            row.categoryOrder = cat.order;
            row.categoryKey = cat.key;
            row.categoryTitle = cat.title;
            row.peerId = peerId;
            row.peerDisplayId = peerDisp;
            row.peerTitle = (r.targetTitle.isEmpty() && r.broken) ? tr("(Missing target)") : r.targetTitle;
            row.peerType = r.targetType;
            row.peerStatus = r.targetStatus;
            row.peerProject = r.targetProject;
            row.peerProjectLabel = projLabel;
            row.peerVersion = r.currentTargetVersion.isEmpty() ? r.recordedVersion : r.currentTargetVersion;
            row.outgoingLink = r;
            dedupMap.insert(dedupKey, m_canonicalRows.size());
            m_canonicalRows.append(row);
        } else {
            auto& row = m_canonicalRows[it.value()];
            if (!row.outgoingLink || r.broken || r.suspect) {
                row.outgoingLink = r;
            }
        }
    }

    for (const auto& r : in) {
        const auto cat = classifyCanonicalLink(r.relation, false);
        const QString peerId = r.sourceId;
        const QString projLabel = m_ws->projectDisplayLabel(r.sourceProject);
        const QString peerDisp = formatArtifactDisplayId(peerId, r.sourceType, projLabel, r.sourceProject);
        const QString dedupKey = QStringLiteral("%1|%2").arg(cat.key, peerId);

        auto it = dedupMap.find(dedupKey);
        if (it == dedupMap.end()) {
            CanonicalLinkRow row;
            row.categoryOrder = cat.order;
            row.categoryKey = cat.key;
            row.categoryTitle = cat.title;
            row.peerId = peerId;
            row.peerDisplayId = peerDisp;
            row.peerTitle = r.sourceTitle;
            row.peerType = r.sourceType;
            row.peerStatus = r.sourceStatus;
            row.peerProject = r.sourceProject;
            row.peerProjectLabel = projLabel;
            row.peerVersion = r.sourceVersion;
            row.incomingLink = r;
            dedupMap.insert(dedupKey, m_canonicalRows.size());
            m_canonicalRows.append(row);
        } else {
            auto& row = m_canonicalRows[it.value()];
            if (!row.incomingLink || r.broken || r.suspect) {
                row.incomingLink = r;
            }
        }
    }

    // Finalize health flags & primary record per deduplicated row
    int suspectCount = 0;
    int brokenCount = 0;
    for (auto& row : m_canonicalRows) {
        const bool outBroken = row.outgoingLink && row.outgoingLink->broken;
        const bool inBroken = row.incomingLink && row.incomingLink->broken;
        const bool outSuspect = row.outgoingLink && row.outgoingLink->suspect && !row.outgoingLink->broken;
        const bool inSuspect = row.incomingLink && row.incomingLink->suspect && !row.incomingLink->broken;

        row.anyBroken = outBroken || inBroken;
        row.anySuspect = outSuspect || inSuspect;
        if (row.anyBroken) ++brokenCount;
        else if (row.anySuspect) ++suspectCount;

        if (outBroken || outSuspect) {
            row.primaryRecord = *row.outgoingLink;
            row.primaryIsOutgoing = true;
        } else if (inBroken || inSuspect) {
            row.primaryRecord = *row.incomingLink;
            row.primaryIsOutgoing = false;
        } else if (row.outgoingLink) {
            row.primaryRecord = *row.outgoingLink;
            row.primaryIsOutgoing = true;
        } else if (row.incomingLink) {
            row.primaryRecord = *row.incomingLink;
            row.primaryIsOutgoing = false;
        }
    }

    std::stable_sort(m_canonicalRows.begin(), m_canonicalRows.end(),
                     [](const CanonicalLinkRow& a, const CanonicalLinkRow& b) {
                         if (a.categoryOrder != b.categoryOrder) return a.categoryOrder < b.categoryOrder;
                         if (a.categoryKey != b.categoryKey) return a.categoryKey < b.categoryKey;
                         return a.peerDisplayId.compare(b.peerDisplayId, Qt::CaseInsensitive) < 0;
                     });

    const int totalIssues = suspectCount + brokenCount;
    if (m_suspectFilterBtn) {
        if (totalIssues > 0) {
            QString badgeText;
            if (suspectCount > 0 && brokenCount > 0) {
                badgeText = tr("%1 Issues").arg(totalIssues);
            } else if (suspectCount > 0) {
                badgeText = tr("%1 Suspect").arg(suspectCount);
            } else {
                badgeText = tr("%1 Broken").arg(brokenCount);
            }
            m_suspectFilterBtn->setText(badgeText);
            m_suspectFilterBtn->setToolTip(
                tr("Toggle filter to show only suspect/broken links (%1 suspect, %2 broken)")
                    .arg(suspectCount).arg(brokenCount));
            m_suspectFilterBtn->setVisible(true);
        } else {
            if (m_suspectFilterBtn->isChecked()) {
                const QSignalBlocker sb(m_suspectFilterBtn);
                m_suspectFilterBtn->setChecked(false);
                if (m_linksDirFilter == 3) {
                    m_linksDirFilter = 0;
                    if (m_actFilterAll) {
                        const QSignalBlocker sbAct(m_actFilterAll);
                        m_actFilterAll->setChecked(true);
                    }
                }
            }
            m_suspectFilterBtn->setVisible(false);
        }
    }

    populateLinksTables();

    const auto atts = m_ws->attachmentsForArtifact(m_artifactId);
    m_attTable->setRowCount(atts.size());
    for (int i = 0; i < atts.size(); ++i) {
        const auto& a = atts[i];
        auto* nItem = new QTableWidgetItem(a.name);
        nItem->setData(Qt::UserRole, a.id);
        m_attTable->setItem(i, 0, nItem);
        m_attTable->setItem(i, 1, new QTableWidgetItem(a.mode));
        m_attTable->setItem(i, 2, new QTableWidgetItem(a.path));
        m_attTable->setItem(i, 3, new QTableWidgetItem(a.description));
    }

    updateLinkAndAttachmentTabTitles(m_canonicalRows.size(), totalIssues, atts.size());
}

void ArtifactEditorWidget::onAddLink() {
    if (!m_ws) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Add Traceability Link"));
    dlg.resize(620, 460);
    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout();
    auto* relCombo = new QComboBox(&dlg);
    relCombo->addItems(allowedLinkRelationsFor(m_type));
    auto* ruleLabel = new QLabel(&dlg);
    ruleLabel->setWordWrap(true);
    auto* searchEdit = new QLineEdit(&dlg);
    searchEdit->setPlaceholderText(tr("Search valid targets across all projects & subprojects..."));
    form->addRow(tr("Relationship Type:"), relCombo);
    form->addRow(tr("Allowed Targets:"), ruleLabel);
    form->addRow(tr("Find Target Artifact:"), searchEdit);
    lay->addLayout(form);

    auto* list = new QListWidget(&dlg);
    lay->addWidget(list);
    auto populate = [&]() {
        list->clear();
        const QString rel = relCombo->currentText();
        const QString q = searchEdit->text().trimmed();
        const QList<ArtifactType> allowed = allowedTargetTypesFor(m_type, rel);
        QStringList allowedNames;
        for (ArtifactType t : allowed) allowedNames.append(artifactTypeDisplayName(t));
        ruleLabel->setText(allowedNames.join(QStringLiteral(", ")));

        const auto items = q.isEmpty() ? m_ws->index().allArtifacts() : m_ws->index().searchArtifacts(q, 150);
        for (const auto& a : items) {
            if (a.id == m_artifactId || !allowed.contains(a.type)) continue;
            const QString projLabel = m_ws->projectDisplayLabel(a.projectPath);
            const QString dispId = formatArtifactDisplayId(a.id, a.type, projLabel, a.projectPath);
            auto* it = new QListWidgetItem(
                IconProvider::artifactType(a.type, a.subType),
                QStringLiteral("[%1] %2 — %3 (%4)")
                    .arg(artifactTypeDisplayName(a.type), dispId, a.title, projLabel),
                list);
            it->setData(Qt::UserRole, a.id);
        }
    };
    populate();
    connect(relCombo, &QComboBox::currentTextChanged, &dlg, [&](const QString&) { populate(); });
    connect(searchEdit, &QLineEdit::textChanged, &dlg, [&](const QString&) { populate(); });

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    lay->addWidget(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() == QDialog::Accepted && list->currentItem()) {
        m_ws->addLink(m_artifactId, list->currentItem()->data(Qt::UserRole).toString(), relCombo->currentText());
        refreshTraceabilityAndAttachments();
    }
}

void ArtifactEditorWidget::onRemoveSelectedLink() {
    if (!m_ws) return;
    if (m_selectedRow && m_selectedRow->outgoingLink && m_selectedRow->outgoingLink->sourceId == m_artifactId) {
        const auto& ol = *m_selectedRow->outgoingLink;
        m_ws->removeLink(ol.sourceId, ol.targetId, ol.relation);
        refreshTraceabilityAndAttachments();
        return;
    }
    if (!m_hasSelectedEdge || !m_selectedEdgeIsOutgoing) return;
    if (m_selectedEdge.sourceId != m_artifactId) return;
    m_ws->removeLink(m_selectedEdge.sourceId, m_selectedEdge.targetId, m_selectedEdge.relation);
    refreshTraceabilityAndAttachments();
}

void ArtifactEditorWidget::onClearSelectedSuspect() {
    if (!m_ws || !m_ws->isOpen()) return;
    if (m_selectedRow && m_selectedRow->anySuspect && !m_selectedRow->anyBroken) {
        bool cleared = false;
        if (m_selectedRow->outgoingLink && m_selectedRow->outgoingLink->suspect && !m_selectedRow->outgoingLink->broken) {
            const auto& ol = *m_selectedRow->outgoingLink;
            cleared = m_ws->clearSuspectLink(ol.sourceId, ol.targetId, ol.relation, tr("Engineer")) || cleared;
        }
        if (m_selectedRow->incomingLink && m_selectedRow->incomingLink->suspect && !m_selectedRow->incomingLink->broken) {
            const auto& il = *m_selectedRow->incomingLink;
            cleared = m_ws->clearSuspectLink(il.sourceId, il.targetId, il.relation, tr("Engineer")) || cleared;
        }
        if (cleared) {
            refreshTraceabilityAndAttachments();
        }
        return;
    }
    if (m_hasSelectedEdge && m_selectedEdge.suspect && !m_selectedEdge.broken) {
        m_ws->clearSuspectLink(m_selectedEdge.sourceId, m_selectedEdge.targetId, m_selectedEdge.relation, tr("Engineer"));
        refreshTraceabilityAndAttachments();
        return;
    }
    QMessageBox::information(this, tr("Suspect Links"), tr("Select a link marked as Suspect in the table or graph."));
}

void ArtifactEditorWidget::onAttachFile(bool managedCopy) {
    const QString file = QFileDialog::getOpenFileName(
        this,
        managedCopy ? tr("Select File to Copy into Project") : tr("Select Existing Repository File to Reference"),
        m_ws->workspaceRoot());
    if (file.isEmpty()) return;
    const QString desc = QInputDialog::getText(this, tr("Attachment Description"), tr("Optional description:"));
    m_ws->attachFileToArtifact(m_artifactId, file, managedCopy, desc);
    refreshTraceabilityAndAttachments();
    reloadHistory();
}

void ArtifactEditorWidget::onOpenSelectedAttachment() {
    const int row = m_attTable->currentRow();
    if (row < 0) return;
    const QString attId = m_attTable->item(row, 0)->data(Qt::UserRole).toString();
    for (const auto& a : m_ws->attachmentsForArtifact(m_artifactId)) {
        if (a.id == attId) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(m_ws->repo().resolveAttachmentAbsPath(m_ownerProjectPath, a)));
            return;
        }
    }
}

void ArtifactEditorWidget::onRemoveSelectedAttachment() {
    const int row = m_attTable->currentRow();
    if (row < 0) return;
    m_ws->removeAttachmentFromArtifact(m_artifactId, m_attTable->item(row, 0)->data(Qt::UserRole).toString());
    refreshTraceabilityAndAttachments();
    reloadHistory();
}

} // namespace plm
