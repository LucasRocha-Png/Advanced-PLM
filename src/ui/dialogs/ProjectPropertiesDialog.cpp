#include "ui/dialogs/ProjectPropertiesDialog.h"
#include "core/service/InheritanceService.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/RepositoryManager.h"
#include "ui/common/AppSettings.h"
#include "ui/common/IconProvider.h"
#include "ui/common/SemanticPalette.h"
#include "ui/common/TableStyleHelper.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace plm {

namespace {

QString summarizeStringList(const QStringList& list) {
    if (list.isEmpty()) {
        return QCoreApplication::translate("plm::ProjectPropertiesDialog", "(None)");
    }
    const qsizetype previewCount = std::min<qsizetype>(4, list.size());
    QStringList preview;
    preview.reserve(previewCount);
    for (qsizetype i = 0; i < previewCount; ++i) {
        preview.append(list.at(i));
    }
    QString summary = QCoreApplication::translate("plm::ProjectPropertiesDialog", "%1 items: %2")
                          .arg(list.size())
                          .arg(preview.join(QStringLiteral(", ")));
    if (list.size() > previewCount) {
        summary += QStringLiteral("...");
    }
    return summary;
}

void applySemanticBadgePalette(QLabel* badge, SemanticTone tone) {
    if (!badge) return;
    QPalette pal = badge->palette();
    const SemanticStyle st = semanticStyle(tone, pal);
    pal.setColor(QPalette::Window, st.bg);
    pal.setColor(QPalette::WindowText, st.fg);
    pal.setColor(QPalette::Light, st.bevelLight);
    pal.setColor(QPalette::Dark, st.bevelDark);
    badge->setPalette(pal);
    badge->setAutoFillBackground(true);
}

QColor semanticReadableForeground(SemanticTone tone, const QPalette& pal) {
    const bool dark = pal.color(QPalette::Base).lightness() < 128;
    const SemanticStyle st = semanticStyle(tone, pal);
    return dark ? st.iconFill : st.bg;
}

} // namespace

// ---------------------------------------------------------------------------
// ProjectPropertiesDialog
// ---------------------------------------------------------------------------
ProjectPropertiesDialog::ProjectPropertiesDialog(WorkspaceService* ws,
                                                 const QString& projectRelPath,
                                                 QWidget* parent)
    : QDialog(parent),
      m_ws(ws),
      m_projectRelPath(projectRelPath.trimmed()),
      m_isRoot(m_projectRelPath.isEmpty()) {
    setObjectName(QStringLiteral("ProjectPropertiesDialog"));
    setWindowTitle(tr("Project Properties"));
    resize(860, 600);
    setMinimumSize(700, 480);

    buildUi();
    loadFromWorkspace();
}

QString ProjectPropertiesDialog::parentRelPathOf(const QString& relPath) {
    QString p = relPath.trimmed();
    while (p.endsWith(QLatin1Char('/'))) {
        p.chop(1);
    }
    if (p.isEmpty()) return {};
    const int idx = p.lastIndexOf(QStringLiteral("/subprojects/"));
    if (idx >= 0) {
        return p.left(idx);
    }
    return {};
}

int ProjectPropertiesDialog::countSubprojectsRecursive(const ProjectNode& node) {
    int total = static_cast<int>(node.subprojects.size());
    for (const auto& child : node.subprojects) {
        total += countSubprojectsRecursive(child);
    }
    return total;
}

void ProjectPropertiesDialog::buildUi() {
    auto* rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(10, 10, 10, 10);
    rootLay->setSpacing(8);

    rootLay->addWidget(buildHeader());

    // Middle splitter: Left navigation list + Right stacked pages
    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(6);

    m_navList = new QListWidget(m_splitter);
    m_navList->setObjectName(QStringLiteral("ProjectPropertiesNavList"));
    m_navList->setFixedWidth(185);
    m_navList->setIconSize(QSize(18, 18));
    m_navList->setSpacing(2);
    m_navList->setUniformItemSizes(true);
    m_navList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto addNavCategory = [&](const QIcon& icon, const QString& label) {
        auto* item = new QListWidgetItem(icon, label, m_navList);
        item->setSizeHint(QSize(0, 30));
    };
    addNavCategory(m_isRoot ? IconProvider::project() : IconProvider::subproject(),
                   tr("General && Identity"));
    addNavCategory(IconProvider::link(),      tr("Inheritance && Scope"));
    addNavCategory(IconProvider::dashboard(), tr("Disciplines && Subsystems"));
    addNavCategory(IconProvider::sprint(),    tr("Workflow && Iterations"));
    addNavCategory(IconProvider::fmea(),      tr("FMEA Scales (S / O / D)"));

    m_stack = new QStackedWidget(m_splitter);
    m_stack->setObjectName(QStringLiteral("ProjectPropertiesStack"));
    m_stack->addWidget(wrapScrollPage(buildGeneralPage()));
    m_stack->addWidget(buildInheritancePage());
    m_stack->addWidget(buildDisciplinesSubsystemsPage());
    m_stack->addWidget(wrapScrollPage(buildWorkflowIterationsPage()));
    m_stack->addWidget(buildFmeaScalesPage());

    m_splitter->addWidget(m_navList);
    m_splitter->addWidget(m_stack);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);

    rootLay->addWidget(m_splitter, 1);

    auto* bottomDivider = new QFrame(this);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Sunken);
    rootLay->addWidget(bottomDivider);

    m_buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Apply | QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
        this);
    rootLay->addWidget(m_buttonBox);

    connect(m_navList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && row < m_stack->count()) {
            m_stack->setCurrentIndex(row);
        }
    });

    if (auto* applyBtn = m_buttonBox->button(QDialogButtonBox::Apply)) {
        connect(applyBtn, &QPushButton::clicked, this, [this]() {
            applyChanges();
        });
    }
    connect(m_buttonBox, &QDialogButtonBox::accepted, this, [this]() {
        if (applyChanges()) {
            accept();
        }
    });
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_navList->setCurrentRow(0);
}

QWidget* ProjectPropertiesDialog::buildHeader() {
    auto* frame = new QFrame(this);
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setFrameShadow(QFrame::Raised);

    auto* lay = new QHBoxLayout(frame);
    lay->setContentsMargins(10, 8, 10, 8);
    lay->setSpacing(10);

    m_headerIconLabel = new QLabel(frame);
    const QIcon ic = m_isRoot ? IconProvider::project() : IconProvider::subproject();
    m_headerIconLabel->setPixmap(ic.pixmap(24, 24));
    m_headerIconLabel->setFixedSize(26, 26);
    lay->addWidget(m_headerIconLabel);

    auto* textCol = new QVBoxLayout();
    textCol->setContentsMargins(0, 0, 0, 0);
    textCol->setSpacing(2);

    m_headerTitleLabel = new QLabel(tr("Project Properties"), frame);
    QFont tf = AppSettings::makeBoldFont(m_headerTitleLabel->font());
    tf.setPointSize(tf.pointSize() + 2);
    m_headerTitleLabel->setFont(tf);
    textCol->addWidget(m_headerTitleLabel);

    m_headerPathLabel = new QLabel(m_isRoot ? tr("<Root>") : m_projectRelPath, frame);
    QPalette pathPal = m_headerPathLabel->palette();
    pathPal.setColor(QPalette::WindowText, pathPal.color(QPalette::PlaceholderText));
    m_headerPathLabel->setPalette(pathPal);
    textCol->addWidget(m_headerPathLabel);

    lay->addLayout(textCol, 1);

    m_headerBadgeLabel = new QLabel(frame);
    m_headerBadgeLabel->setFrameStyle(QFrame::Panel | QFrame::Raised);
    m_headerBadgeLabel->setLineWidth(1);
    m_headerBadgeLabel->setContentsMargins(8, 3, 8, 3);
    m_headerBadgeLabel->setFont(AppSettings::makeBoldFont(m_headerBadgeLabel->font()));
    m_headerBadgeLabel->setAlignment(Qt::AlignCenter);
    lay->addWidget(m_headerBadgeLabel, 0, Qt::AlignVCenter);

    return frame;
}

QWidget* ProjectPropertiesDialog::wrapScrollPage(QWidget* content) {
    auto* scroll = new QScrollArea(m_stack);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(content);
    return scroll;
}

QWidget* ProjectPropertiesDialog::buildGeneralPage() {
    auto* page = new QWidget(m_stack);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(8, 4, 8, 8);
    lay->setSpacing(10);

    auto* idGroup = new QGroupBox(tr("Identity && Methodology"), page);
    auto* form = new QFormLayout(idGroup);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setSpacing(8);

    m_nameEdit = new QLineEdit(idGroup);
    m_nameEdit->setObjectName(QStringLiteral("PropNameEdit"));
    m_nameEdit->setPlaceholderText(tr("Enter human-readable project name"));
    form->addRow(tr("Name *:"), m_nameEdit);

    auto* prefixBox = new QVBoxLayout();
    prefixBox->setContentsMargins(0, 0, 0, 0);
    prefixBox->setSpacing(3);

    m_prefixEdit = new QLineEdit(idGroup);
    m_prefixEdit->setObjectName(QStringLiteral("PropPrefixEdit"));
    m_prefixEdit->setPlaceholderText(tr("Uppercase alphanumeric prefix (e.g., SYS, PT, EL)"));
    m_prefixEdit->setMaxLength(16);
    prefixBox->addWidget(m_prefixEdit);

    m_prefixValidationLabel = new QLabel(idGroup);
    m_prefixValidationLabel->setWordWrap(true);
    prefixBox->addWidget(m_prefixValidationLabel);
    form->addRow(tr("ID Prefix *:"), prefixBox);

    auto* tplBox = new QVBoxLayout();
    tplBox->setContentsMargins(0, 0, 0, 0);
    tplBox->setSpacing(4);

    m_templateCombo = new QComboBox(idGroup);
    m_templateCombo->setObjectName(QStringLiteral("PropTemplateCombo"));
    const QStringList canonicalTemplates = {
        QStringLiteral("generic"),
        QStringLiteral("nasa_se"),
        QStringLiteral("v_model"),
        QStringLiteral("fsae"),
        QStringLiteral("custom")
    };
    for (const QString& key : canonicalTemplates) {
        m_templateCombo->addItem(projectTemplateDisplayName(key), key);
    }
    tplBox->addWidget(m_templateCombo);

    m_templateExplainLabel = new QLabel(idGroup);
    m_templateExplainLabel->setWordWrap(true);
    m_templateExplainLabel->setFrameShape(QFrame::StyledPanel);
    m_templateExplainLabel->setFrameShadow(QFrame::Sunken);
    m_templateExplainLabel->setMargin(6);
    tplBox->addWidget(m_templateExplainLabel);
    form->addRow(tr("Project Template:"), tplBox);

    m_descEdit = new QTextEdit(idGroup);
    m_descEdit->setObjectName(QStringLiteral("PropDescriptionEdit"));
    m_descEdit->setAcceptRichText(false);
    m_descEdit->setMinimumHeight(74);
    m_descEdit->setMaximumHeight(110);
    m_descEdit->setPlaceholderText(tr("Optional engineering scope or project description..."));
    form->addRow(tr("Description:"), m_descEdit);

    lay->addWidget(idGroup);

    // Read-only metadata group
    auto* metaGroup = new QGroupBox(tr("Project Metadata (Read-Only)"), page);
    auto* metaForm = new QFormLayout(metaGroup);
    metaForm->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    metaForm->setSpacing(6);

    auto makeReadOnlyLabel = [&](QWidget* parent) {
        auto* lbl = new QLabel(parent);
        lbl->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        lbl->setWordWrap(true);
        return lbl;
    };

    m_metaIdLabel = makeReadOnlyLabel(metaGroup);
    m_metaRelPathLabel = makeReadOnlyLabel(metaGroup);
    m_metaDiskDirLabel = makeReadOnlyLabel(metaGroup);
    m_metaSubCountLabel = makeReadOnlyLabel(metaGroup);

    metaForm->addRow(tr("Project ID:"), m_metaIdLabel);
    metaForm->addRow(tr("Relative Path:"), m_metaRelPathLabel);
    metaForm->addRow(tr("Directory on Disk:"), m_metaDiskDirLabel);
    metaForm->addRow(tr("Subprojects Count:"), m_metaSubCountLabel);

    lay->addWidget(metaGroup);
    lay->addStretch(1);

    connect(m_nameEdit, &QLineEdit::textChanged, this, [this]() {
        if (m_loadingUi) return;
        const QString nm = m_nameEdit->text().trimmed();
        const QString titleText = nm.isEmpty()
            ? tr("Project Properties")
            : tr("Project Properties — %1").arg(nm);
        m_headerTitleLabel->setText(titleText);
        setWindowTitle(titleText);
        refreshValidation();
    });

    connect(m_prefixEdit, &QLineEdit::textChanged, this, [this]() {
        if (m_loadingUi) return;
        refreshValidation();
    });

    connect(m_templateCombo, &QComboBox::currentIndexChanged, this, [this]() {
        refreshTemplateExplanation();
    });

    return page;
}

QWidget* ProjectPropertiesDialog::buildInheritancePage() {
    auto* page = new QWidget(m_stack);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(8, 4, 8, 8);
    lay->setSpacing(8);

    if (m_isRoot) {
        auto* banner = new QFrame(page);
        banner->setFrameShape(QFrame::StyledPanel);
        banner->setFrameShadow(QFrame::Sunken);
        auto* bLay = new QHBoxLayout(banner);
        bLay->setContentsMargins(10, 8, 10, 8);
        bLay->setSpacing(8);

        auto* infoIcon = new QLabel(banner);
        infoIcon->setPixmap(IconProvider::project().pixmap(20, 20));
        bLay->addWidget(infoIcon, 0, Qt::AlignTop);

        auto* infoText = new QLabel(
            tr("This is the <b>Root Project</b>. Its Disciplines, Subsystems, Workflow Statuses, "
               "Sprints, Program Increments, and FMEA Scales define the workspace-wide defaults "
               "inherited by all subprojects unless locally overridden."),
            banner);
        infoText->setWordWrap(true);
        bLay->addWidget(infoText, 1);
        lay->addWidget(banner);

        auto* subGroup = new QGroupBox(tr("Workspace Subprojects"), page);
        auto* sgLay = new QVBoxLayout(subGroup);
        sgLay->setContentsMargins(8, 8, 8, 8);

        m_subprojectsTable = new QTableWidget(0, 4, subGroup);
        m_subprojectsTable->setObjectName(QStringLiteral("PropSubprojectsTable"));
        m_subprojectsTable->setHorizontalHeaderLabels({
            tr("Name"), tr("Prefix"), tr("Relative Path"), tr("Inheritance Mode")
        });
        m_subprojectsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_subprojectsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_subprojectsTable->setSelectionMode(QAbstractItemView::SingleSelection);
        styleCompactTable(m_subprojectsTable);
        configureInteractiveHeader(m_subprojectsTable->horizontalHeader());
        sgLay->addWidget(m_subprojectsTable, 1);

        lay->addWidget(subGroup, 1);
        return page;
    }

    // Subproject mode
    m_inheritsCheck = new QCheckBox(tr("Inherit configuration from parent project"), page);
    m_inheritsCheck->setObjectName(QStringLiteral("PropInheritsCheck"));
    m_inheritsCheck->setFont(AppSettings::makeBoldFont(m_inheritsCheck->font()));
    lay->addWidget(m_inheritsCheck);

    auto* hintLbl = new QLabel(
        tr("When enabled, empty local fields automatically inherit effective values from the parent project. "
           "Editing any list or FMEA scale creates a local override for that field only; click \"Reset to Parent\" "
           "to restore inheritance."),
        page);
    hintLbl->setWordWrap(true);
    QPalette hp = hintLbl->palette();
    hp.setColor(QPalette::WindowText, hp.color(QPalette::PlaceholderText));
    hintLbl->setPalette(hp);
    lay->addWidget(hintLbl);

    auto* tableGroup = new QGroupBox(tr("Field Inheritance Matrix"), page);
    auto* tgLay = new QVBoxLayout(tableGroup);
    tgLay->setContentsMargins(8, 8, 8, 8);

    m_inheritanceTable = new QTableWidget(6, 4, tableGroup);
    m_inheritanceTable->setObjectName(QStringLiteral("PropInheritanceTable"));
    m_inheritanceTable->setHorizontalHeaderLabels({
        tr("Setting"), tr("Source"), tr("Effective Summary"), tr("Action")
    });
    m_inheritanceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_inheritanceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_inheritanceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    styleCompactTable(m_inheritanceTable);
    // Ensure enough row height for embedded native QPushButton
    m_inheritanceTable->verticalHeader()->setDefaultSectionSize(
        std::max(28, AppSettings::tableRowHeight() + 6));
    configureInteractiveHeader(m_inheritanceTable->horizontalHeader());
    tgLay->addWidget(m_inheritanceTable, 1);

    lay->addWidget(tableGroup, 1);

    connect(m_inheritsCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_loadingUi) return;
        if (checked) {
            // Preserve fields that differ from parent as overrides; match parent as inherited
            m_disciplinesOverridden = (readListWidget(m_disciplinesPanel.list) != m_parentEffectiveConfig.disciplines);
            m_subsystemsOverridden = (readListWidget(m_subsystemsPanel.list) != m_parentEffectiveConfig.subsystems);
            m_sprintsOverridden = (readListWidget(m_sprintsPanel.list) != m_parentEffectiveConfig.sprints);
            m_pisOverridden = (readListWidget(m_pisPanel.list) != m_parentEffectiveConfig.programIncrements);
            m_statusesOverridden = (readListWidget(m_statusesPanel.list) != m_parentEffectiveConfig.workItemStatuses);
            m_fmeaOverridden =
                (readFmeaTable(m_fmeaSevTable) != m_parentEffectiveConfig.fmeaSeverityScale) ||
                (readFmeaTable(m_fmeaOccTable) != m_parentEffectiveConfig.fmeaOccurrenceScale) ||
                (readFmeaTable(m_fmeaDetTable) != m_parentEffectiveConfig.fmeaDetectionScale);
        }
        refreshInheritanceUi();
    });

    return page;
}

ProjectPropertiesDialog::ListEditorPanel ProjectPropertiesDialog::createListEditorGroup(
    const QString& title,
    bool withReorderButtons,
    const QString& itemPromptLabel,
    bool* overrideFlag,
    QStringList ProjectConfig::*fieldMember,
    QWidget* parent,
    QWidget** groupOut) {
    auto* group = new QGroupBox(title, parent);
    auto* gLay = new QVBoxLayout(group);
    gLay->setContentsMargins(8, 8, 8, 8);
    gLay->setSpacing(6);

    ListEditorPanel panel;

    panel.statusLabel = new QLabel(group);
    panel.statusLabel->setWordWrap(true);
    QPalette sp = panel.statusLabel->palette();
    sp.setColor(QPalette::WindowText, sp.color(QPalette::PlaceholderText));
    panel.statusLabel->setPalette(sp);
    gLay->addWidget(panel.statusLabel);

    panel.list = new QListWidget(group);
    panel.list->setSelectionMode(QAbstractItemView::SingleSelection);
    panel.list->setAlternatingRowColors(AppSettings::alternatingRowColors());
    gLay->addWidget(panel.list, 1);

    auto* btnLay = new QHBoxLayout();
    btnLay->setContentsMargins(0, 0, 0, 0);
    btnLay->setSpacing(4);

    panel.addBtn = new QPushButton(IconProvider::add(), tr("Add"), group);
    panel.addBtn->setAutoDefault(false);
    panel.removeBtn = new QPushButton(IconProvider::del(), tr("Remove"), group);
    panel.removeBtn->setAutoDefault(false);
    btnLay->addWidget(panel.addBtn);
    btnLay->addWidget(panel.removeBtn);

    if (withReorderButtons) {
        panel.upBtn = new QPushButton(tr("Up"), group);
        panel.upBtn->setAutoDefault(false);
        panel.downBtn = new QPushButton(tr("Down"), group);
        panel.downBtn->setAutoDefault(false);
        btnLay->addWidget(panel.upBtn);
        btnLay->addWidget(panel.downBtn);
    }

    btnLay->addStretch(1);

    panel.resetBtn = new QPushButton(tr("Reset to Parent"), group);
    panel.resetBtn->setAutoDefault(false);
    panel.resetBtn->setVisible(!m_isRoot);
    btnLay->addWidget(panel.resetBtn);

    gLay->addLayout(btnLay);

    auto syncSelectionButtons = [panel]() {
        const int row = panel.list->currentRow();
        const int count = panel.list->count();
        panel.removeBtn->setEnabled(row >= 0);
        if (panel.upBtn) panel.upBtn->setEnabled(row > 0);
        if (panel.downBtn) panel.downBtn->setEnabled(row >= 0 && row < count - 1);
    };

    connect(panel.list, &QListWidget::currentRowChanged, this, [syncSelectionButtons](int) {
        syncSelectionButtons();
    });

    connect(panel.addBtn, &QPushButton::clicked, this, [this, panel, itemPromptLabel, overrideFlag, syncSelectionButtons]() {
        bool ok = false;
        const QString text = QInputDialog::getText(
            this,
            tr("Add %1").arg(itemPromptLabel),
            tr("%1 name:").arg(itemPromptLabel),
            QLineEdit::Normal,
            QString(),
            &ok).trimmed();
        if (!ok || text.isEmpty()) return;

        for (int i = 0; i < panel.list->count(); ++i) {
            if (panel.list->item(i)->text().compare(text, Qt::CaseInsensitive) == 0) {
                QMessageBox::information(this, tr("Duplicate Entry"),
                                         tr("'%1' is already present in this list.").arg(text));
                return;
            }
        }
        panel.list->addItem(text);
        panel.list->setCurrentRow(panel.list->count() - 1);
        if (overrideFlag && !m_isRoot) *overrideFlag = true;
        syncSelectionButtons();
        refreshInheritanceUi();
    });

    connect(panel.removeBtn, &QPushButton::clicked, this, [this, panel, overrideFlag, syncSelectionButtons]() {
        const int row = panel.list->currentRow();
        if (row < 0) return;
        delete panel.list->takeItem(row);
        if (overrideFlag && !m_isRoot) *overrideFlag = true;
        syncSelectionButtons();
        refreshInheritanceUi();
    });

    connect(panel.list, &QListWidget::itemDoubleClicked, this, [this, panel, itemPromptLabel, overrideFlag](QListWidgetItem* item) {
        if (!item) return;
        bool ok = false;
        const QString updated = QInputDialog::getText(
            this,
            tr("Edit %1").arg(itemPromptLabel),
            tr("%1 name:").arg(itemPromptLabel),
            QLineEdit::Normal,
            item->text(),
            &ok).trimmed();
        if (!ok || updated.isEmpty() || updated == item->text()) return;

        for (int i = 0; i < panel.list->count(); ++i) {
            QListWidgetItem* other = panel.list->item(i);
            if (other != item && other->text().compare(updated, Qt::CaseInsensitive) == 0) {
                QMessageBox::information(this, tr("Duplicate Entry"),
                                         tr("'%1' is already present in this list.").arg(updated));
                return;
            }
        }
        item->setText(updated);
        if (overrideFlag && !m_isRoot) *overrideFlag = true;
        refreshInheritanceUi();
    });

    if (panel.upBtn) {
        connect(panel.upBtn, &QPushButton::clicked, this, [this, panel, overrideFlag, syncSelectionButtons]() {
            const int row = panel.list->currentRow();
            if (row <= 0) return;
            QListWidgetItem* item = panel.list->takeItem(row);
            panel.list->insertItem(row - 1, item);
            panel.list->setCurrentRow(row - 1);
            if (overrideFlag && !m_isRoot) *overrideFlag = true;
            syncSelectionButtons();
            refreshInheritanceUi();
        });
    }

    if (panel.downBtn) {
        connect(panel.downBtn, &QPushButton::clicked, this, [this, panel, overrideFlag, syncSelectionButtons]() {
            const int row = panel.list->currentRow();
            if (row < 0 || row >= panel.list->count() - 1) return;
            QListWidgetItem* item = panel.list->takeItem(row);
            panel.list->insertItem(row + 1, item);
            panel.list->setCurrentRow(row + 1);
            if (overrideFlag && !m_isRoot) *overrideFlag = true;
            syncSelectionButtons();
            refreshInheritanceUi();
        });
    }

    connect(panel.resetBtn, &QPushButton::clicked, this, [this, panel, overrideFlag, fieldMember, syncSelectionButtons]() {
        if (m_isRoot) return;
        if (overrideFlag) *overrideFlag = false;
        populateListWidget(panel.list, m_parentEffectiveConfig.*fieldMember);
        syncSelectionButtons();
        refreshInheritanceUi();
    });

    syncSelectionButtons();
    if (groupOut) *groupOut = group;
    return panel;
}

QWidget* ProjectPropertiesDialog::buildDisciplinesSubsystemsPage() {
    auto* page = new QWidget(m_stack);
    auto* lay = new QHBoxLayout(page);
    lay->setContentsMargins(8, 4, 8, 8);
    lay->setSpacing(10);

    QWidget* discGroup = nullptr;
    m_disciplinesPanel = createListEditorGroup(
        tr("Disciplines"),
        false,
        tr("Discipline"),
        &m_disciplinesOverridden,
        &ProjectConfig::disciplines,
        page,
        &discGroup);

    QWidget* subGroup = nullptr;
    m_subsystemsPanel = createListEditorGroup(
        tr("Subsystems"),
        false,
        tr("Subsystem"),
        &m_subsystemsOverridden,
        &ProjectConfig::subsystems,
        page,
        &subGroup);

    lay->addWidget(discGroup, 1);
    lay->addWidget(subGroup, 1);
    return page;
}

QWidget* ProjectPropertiesDialog::buildWorkflowIterationsPage() {
    auto* page = new QWidget(m_stack);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(8, 4, 8, 8);
    lay->setSpacing(10);

    QWidget* statusGroup = nullptr;
    m_statusesPanel = createListEditorGroup(
        tr("Work Item Statuses"),
        true,
        tr("Status"),
        &m_statusesOverridden,
        &ProjectConfig::workItemStatuses,
        page,
        &statusGroup);
    statusGroup->setMinimumHeight(165);

    QWidget* sprintsGroup = nullptr;
    m_sprintsPanel = createListEditorGroup(
        tr("Configured Sprints"),
        true,
        tr("Sprint"),
        &m_sprintsOverridden,
        &ProjectConfig::sprints,
        page,
        &sprintsGroup);
    sprintsGroup->setMinimumHeight(145);

    QWidget* pisGroup = nullptr;
    m_pisPanel = createListEditorGroup(
        tr("Program Increments (PIs)"),
        true,
        tr("Program Increment"),
        &m_pisOverridden,
        &ProjectConfig::programIncrements,
        page,
        &pisGroup);
    pisGroup->setMinimumHeight(145);

    lay->addWidget(statusGroup);
    lay->addWidget(sprintsGroup);
    lay->addWidget(pisGroup);
    lay->addStretch(1);
    return page;
}

QTableWidget* ProjectPropertiesDialog::createFmeaScaleTable(QWidget* parent) {
    auto* table = new QTableWidget(10, 2, parent);
    table->setHorizontalHeaderLabels({tr("Rating"), tr("Description")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    styleCompactTable(table);
    configureInteractiveHeader(table->horizontalHeader(), 48);
    table->setColumnWidth(0, 64);

    for (int r = 0; r < 10; ++r) {
        auto* ratingItem = new QTableWidgetItem(QString::number(r + 1));
        ratingItem->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        ratingItem->setTextAlignment(Qt::AlignCenter);
        ratingItem->setFont(AppSettings::makeBoldFont(ratingItem->font()));
        table->setItem(r, 0, ratingItem);

        auto* descItem = new QTableWidgetItem();
        descItem->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable);
        table->setItem(r, 1, descItem);
    }

    connect(table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (m_loadingUi || !item || item->column() != 1) return;
        if (!m_isRoot) {
            m_fmeaOverridden = true;
            refreshInheritanceUi();
        }
    });

    return table;
}

QWidget* ProjectPropertiesDialog::buildFmeaScalesPage() {
    auto* page = new QWidget(m_stack);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(8, 4, 8, 8);
    lay->setSpacing(8);

    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(8);

    m_fmeaStatusLabel = new QLabel(page);
    m_fmeaStatusLabel->setWordWrap(true);
    QPalette fp = m_fmeaStatusLabel->palette();
    fp.setColor(QPalette::WindowText, fp.color(QPalette::PlaceholderText));
    m_fmeaStatusLabel->setPalette(fp);
    topRow->addWidget(m_fmeaStatusLabel, 1);

    m_fmeaResetBtn = new QPushButton(
        m_isRoot ? tr("Reset Scales to Default") : tr("Reset Scales to Parent / Default"),
        page);
    m_fmeaResetBtn->setAutoDefault(false);
    topRow->addWidget(m_fmeaResetBtn);
    lay->addLayout(topRow);

    m_fmeaTabs = new QTabWidget(page);
    m_fmeaTabs->setTabPosition(QTabWidget::North);

    m_fmeaSevTable = createFmeaScaleTable(m_fmeaTabs);
    m_fmeaOccTable = createFmeaScaleTable(m_fmeaTabs);
    m_fmeaDetTable = createFmeaScaleTable(m_fmeaTabs);

    m_fmeaTabs->addTab(m_fmeaSevTable, tr("Severity (1\u201310)"));
    m_fmeaTabs->addTab(m_fmeaOccTable, tr("Occurrence (1\u201310)"));
    m_fmeaTabs->addTab(m_fmeaDetTable, tr("Detection (1\u201310)"));

    lay->addWidget(m_fmeaTabs, 1);

    connect(m_fmeaResetBtn, &QPushButton::clicked, this, [this]() {
        resetFmeaScales();
    });

    return page;
}

void ProjectPropertiesDialog::loadFromWorkspace() {
    m_loadingUi = true;

    const ProjectNode* node = m_ws ? m_ws->findProjectNode(m_projectRelPath) : nullptr;
    if (!node) {
        m_loadingUi = false;
        refreshValidation();
        return;
    }

    m_rawConfig = node->rawConfig;
    m_effectiveConfig = node->effectiveConfig;

    if (!m_isRoot) {
        const QString parentPath = parentRelPathOf(m_projectRelPath);
        const ProjectNode* parentNode = m_ws->findProjectNode(parentPath);
        if (!parentNode) parentNode = m_ws->rootProject();
        m_parentEffectiveConfig = parentNode ? parentNode->effectiveConfig : ProjectConfig{};

        m_disciplinesOverridden = !m_rawConfig.inherits || !m_rawConfig.disciplines.isEmpty();
        m_subsystemsOverridden = !m_rawConfig.inherits || !m_rawConfig.subsystems.isEmpty();
        m_sprintsOverridden = !m_rawConfig.inherits || !m_rawConfig.sprints.isEmpty();
        m_pisOverridden = !m_rawConfig.inherits || !m_rawConfig.programIncrements.isEmpty();
        m_statusesOverridden = !m_rawConfig.inherits || !m_rawConfig.workItemStatuses.isEmpty();
        m_fmeaOverridden = !m_rawConfig.inherits ||
                           !m_rawConfig.fmeaSeverityScale.isEmpty() ||
                           !m_rawConfig.fmeaOccurrenceScale.isEmpty() ||
                           !m_rawConfig.fmeaDetectionScale.isEmpty();
    } else {
        m_parentEffectiveConfig = ProjectConfig{};
    }

    // Header
    const QString titleText = tr("Project Properties — %1").arg(m_rawConfig.name);
    setWindowTitle(titleText);
    m_headerTitleLabel->setText(titleText);
    m_headerPathLabel->setText(m_isRoot ? tr("<Root>") : m_projectRelPath);

    // Page 0: General & Identity
    m_nameEdit->setText(m_rawConfig.name);
    m_prefixEdit->setText(m_rawConfig.prefix);
    m_descEdit->setPlainText(m_rawConfig.description);

    const QString tplKey = m_effectiveConfig.templateName.isEmpty()
        ? QStringLiteral("generic")
        : m_effectiveConfig.templateName;
    int tplIdx = m_templateCombo->findData(tplKey);
    if (tplIdx < 0) {
        m_templateCombo->addItem(projectTemplateDisplayName(tplKey), tplKey);
        tplIdx = m_templateCombo->count() - 1;
    }
    m_templateCombo->setCurrentIndex(tplIdx);
    refreshTemplateExplanation();

    m_metaIdLabel->setText(m_rawConfig.id.isEmpty() ? tr("(unset)") : m_rawConfig.id);
    m_metaRelPathLabel->setText(m_isRoot ? tr("<Root>") : m_rawConfig.relativePath);
    m_metaDiskDirLabel->setText(m_rawConfig.absoluteDir.isEmpty() ? tr("(unknown)") : m_rawConfig.absoluteDir);

    const int directSubs = static_cast<int>(node->subprojects.size());
    const int totalSubs = countSubprojectsRecursive(*node);
    if (totalSubs == directSubs) {
        m_metaSubCountLabel->setText(QString::number(totalSubs));
    } else {
        m_metaSubCountLabel->setText(tr("%1 direct (%2 total)").arg(directSubs).arg(totalSubs));
    }

    // Page 1: Root subprojects table or Subproject inherits checkbox
    if (m_isRoot && m_subprojectsTable) {
        m_subprojectsTable->setRowCount(0);
        std::function<void(const ProjectNode&)> appendChildren = [&](const ProjectNode& parentNode) {
            for (const auto& sub : parentNode.subprojects) {
                const int row = m_subprojectsTable->rowCount();
                m_subprojectsTable->insertRow(row);

                auto* nameIt = new QTableWidgetItem(IconProvider::subproject(), sub.rawConfig.name);
                auto* prefIt = new QTableWidgetItem(sub.rawConfig.prefix);
                auto* pathIt = new QTableWidgetItem(sub.rawConfig.relativePath);

                const InheritanceFieldMap fmap = InheritanceService::inspectInheritance(sub, &parentNode);
                const bool allInherited = fmap.disciplinesInherited &&
                                          fmap.subsystemsInherited &&
                                          fmap.sprintsInherited &&
                                          fmap.programIncrementsInherited &&
                                          fmap.workItemStatusesInherited &&
                                          fmap.fmeaScalesInherited;
                QString modeText;
                SemanticTone modeTone = SemanticTone::MintGreen;
                if (!sub.rawConfig.inherits) {
                    modeText = tr("Custom");
                    modeTone = SemanticTone::Amber;
                } else if (allInherited) {
                    modeText = tr("Inherits");
                    modeTone = SemanticTone::MintGreen;
                } else {
                    modeText = tr("Inherits (Partial Override)");
                    modeTone = SemanticTone::Teal;
                }
                auto* modeIt = new QTableWidgetItem(modeText);
                modeIt->setForeground(semanticReadableForeground(modeTone, m_subprojectsTable->palette()));

                m_subprojectsTable->setItem(row, 0, nameIt);
                m_subprojectsTable->setItem(row, 1, prefIt);
                m_subprojectsTable->setItem(row, 2, pathIt);
                m_subprojectsTable->setItem(row, 3, modeIt);

                appendChildren(sub);
            }
        };
        appendChildren(*node);
        fitInteractiveTableColumns(m_subprojectsTable, 2, 180, {{0, 150}, {1, 70}, {3, 145}});
    } else if (m_inheritsCheck) {
        m_inheritsCheck->setChecked(m_rawConfig.inherits);
    }

    // Page 2 & 3: Populate effective lists so engineer always sees active values
    populateListWidget(m_disciplinesPanel.list, m_effectiveConfig.disciplines);
    populateListWidget(m_subsystemsPanel.list, m_effectiveConfig.subsystems);
    populateListWidget(m_statusesPanel.list, m_effectiveConfig.workItemStatuses);
    populateListWidget(m_sprintsPanel.list, m_effectiveConfig.sprints);
    populateListWidget(m_pisPanel.list, m_effectiveConfig.programIncrements);

    // Page 4: FMEA scales
    populateFmeaTable(m_fmeaSevTable, m_effectiveConfig.fmeaSeverityScale);
    populateFmeaTable(m_fmeaOccTable, m_effectiveConfig.fmeaOccurrenceScale);
    populateFmeaTable(m_fmeaDetTable, m_effectiveConfig.fmeaDetectionScale);

    m_loadingUi = false;

    refreshInheritanceUi();
    refreshValidation();
}

void ProjectPropertiesDialog::populateListWidget(QListWidget* list, const QStringList& values) {
    if (!list) return;
    list->clear();
    for (const QString& v : values) {
        list->addItem(v);
    }
}

QStringList ProjectPropertiesDialog::readListWidget(const QListWidget* list) const {
    QStringList out;
    if (!list) return out;
    out.reserve(list->count());
    for (int i = 0; i < list->count(); ++i) {
        const QString txt = list->item(i)->text().trimmed();
        if (!txt.isEmpty()) {
            out.append(txt);
        }
    }
    return out;
}

void ProjectPropertiesDialog::populateFmeaTable(QTableWidget* table, const QMap<int, QString>& scale) {
    if (!table) return;
    const bool prevLoading = m_loadingUi;
    m_loadingUi = true;
    for (int r = 0; r < 10; ++r) {
        QTableWidgetItem* descItem = table->item(r, 1);
        if (!descItem) {
            descItem = new QTableWidgetItem();
            descItem->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable);
            table->setItem(r, 1, descItem);
        }
        descItem->setText(scale.value(r + 1));
    }
    m_loadingUi = prevLoading;
}

QMap<int, QString> ProjectPropertiesDialog::readFmeaTable(const QTableWidget* table) const {
    QMap<int, QString> out;
    if (!table) return out;
    for (int r = 0; r < 10; ++r) {
        const QTableWidgetItem* descItem = table->item(r, 1);
        const QString txt = descItem ? descItem->text().trimmed() : QString();
        if (!txt.isEmpty()) {
            out.insert(r + 1, txt);
        }
    }
    return out;
}

ProjectConfig ProjectPropertiesDialog::buildCurrentRawConfig() const {
    ProjectConfig cfg = m_rawConfig; // Preserves id, customDefaults, relativePath, absoluteDir
    cfg.name = m_nameEdit ? m_nameEdit->text().trimmed() : cfg.name;
    cfg.prefix = m_prefixEdit ? m_prefixEdit->text().trimmed().toUpper() : cfg.prefix;
    cfg.templateName = m_templateCombo ? m_templateCombo->currentData().toString() : cfg.templateName;
    cfg.description = m_descEdit ? m_descEdit->toPlainText().trimmed() : cfg.description;
    cfg.inherits = m_isRoot ? false : (m_inheritsCheck && m_inheritsCheck->isChecked());

    auto assignListField = [&](QStringList& target,
                               const QListWidget* listWidget,
                               bool overridden,
                               const QStringList& parentValues) {
        const QStringList uiValues = readListWidget(listWidget);
        if (!m_isRoot && cfg.inherits) {
            if (!overridden || uiValues == parentValues) {
                target.clear(); // Keep raw field empty so inheritance stays intact
            } else {
                target = uiValues;
            }
        } else {
            target = uiValues;
        }
    };

    assignListField(cfg.disciplines, m_disciplinesPanel.list,
                    m_disciplinesOverridden, m_parentEffectiveConfig.disciplines);
    assignListField(cfg.subsystems, m_subsystemsPanel.list,
                    m_subsystemsOverridden, m_parentEffectiveConfig.subsystems);
    assignListField(cfg.workItemStatuses, m_statusesPanel.list,
                    m_statusesOverridden, m_parentEffectiveConfig.workItemStatuses);
    assignListField(cfg.sprints, m_sprintsPanel.list,
                    m_sprintsOverridden, m_parentEffectiveConfig.sprints);
    assignListField(cfg.programIncrements, m_pisPanel.list,
                    m_pisOverridden, m_parentEffectiveConfig.programIncrements);

    const QMap<int, QString> sev = readFmeaTable(m_fmeaSevTable);
    const QMap<int, QString> occ = readFmeaTable(m_fmeaOccTable);
    const QMap<int, QString> det = readFmeaTable(m_fmeaDetTable);

    if (!m_isRoot && cfg.inherits) {
        if (!m_fmeaOverridden ||
            (sev == m_parentEffectiveConfig.fmeaSeverityScale &&
             occ == m_parentEffectiveConfig.fmeaOccurrenceScale &&
             det == m_parentEffectiveConfig.fmeaDetectionScale)) {
            cfg.fmeaSeverityScale.clear();
            cfg.fmeaOccurrenceScale.clear();
            cfg.fmeaDetectionScale.clear();
        } else {
            cfg.fmeaSeverityScale = (sev == m_parentEffectiveConfig.fmeaSeverityScale) ? QMap<int, QString>{} : sev;
            cfg.fmeaOccurrenceScale = (occ == m_parentEffectiveConfig.fmeaOccurrenceScale) ? QMap<int, QString>{} : occ;
            cfg.fmeaDetectionScale = (det == m_parentEffectiveConfig.fmeaDetectionScale) ? QMap<int, QString>{} : det;
        }
    } else {
        cfg.fmeaSeverityScale = sev;
        cfg.fmeaOccurrenceScale = occ;
        cfg.fmeaDetectionScale = det;
    }

    return cfg;
}

ProjectConfig ProjectPropertiesDialog::computeEffectiveConfig(const ProjectConfig& raw) const {
    if (m_isRoot) {
        return raw;
    }
    return InheritanceService::resolveConfig(m_parentEffectiveConfig, raw);
}

void ProjectPropertiesDialog::resetFieldToParent(const QString& fieldKey) {
    if (m_isRoot) return;

    if (fieldKey == QLatin1String("disciplines")) {
        m_disciplinesOverridden = false;
        populateListWidget(m_disciplinesPanel.list, m_parentEffectiveConfig.disciplines);
    } else if (fieldKey == QLatin1String("subsystems")) {
        m_subsystemsOverridden = false;
        populateListWidget(m_subsystemsPanel.list, m_parentEffectiveConfig.subsystems);
    } else if (fieldKey == QLatin1String("sprints")) {
        m_sprintsOverridden = false;
        populateListWidget(m_sprintsPanel.list, m_parentEffectiveConfig.sprints);
    } else if (fieldKey == QLatin1String("programIncrements")) {
        m_pisOverridden = false;
        populateListWidget(m_pisPanel.list, m_parentEffectiveConfig.programIncrements);
    } else if (fieldKey == QLatin1String("workItemStatuses")) {
        m_statusesOverridden = false;
        populateListWidget(m_statusesPanel.list, m_parentEffectiveConfig.workItemStatuses);
    } else if (fieldKey == QLatin1String("fmeaScales")) {
        m_fmeaOverridden = false;
        populateFmeaTable(m_fmeaSevTable, m_parentEffectiveConfig.fmeaSeverityScale);
        populateFmeaTable(m_fmeaOccTable, m_parentEffectiveConfig.fmeaOccurrenceScale);
        populateFmeaTable(m_fmeaDetTable, m_parentEffectiveConfig.fmeaDetectionScale);
    }

    refreshInheritanceUi();
}

void ProjectPropertiesDialog::resetFmeaScales() {
    if (!m_isRoot && m_inheritsCheck && m_inheritsCheck->isChecked()) {
        resetFieldToParent(QStringLiteral("fmeaScales"));
        return;
    }
    const ProjectConfig defCfg = makeDefaultProjectConfig(
        m_nameEdit ? m_nameEdit->text().trimmed() : m_rawConfig.name,
        m_prefixEdit ? m_prefixEdit->text().trimmed() : m_rawConfig.prefix,
        m_templateCombo ? m_templateCombo->currentData().toString() : m_rawConfig.templateName);

    populateFmeaTable(m_fmeaSevTable, defCfg.fmeaSeverityScale);
    populateFmeaTable(m_fmeaOccTable, defCfg.fmeaOccurrenceScale);
    populateFmeaTable(m_fmeaDetTable, defCfg.fmeaDetectionScale);

    if (!m_isRoot) {
        m_fmeaOverridden = true;
    }
    refreshInheritanceUi();
}

void ProjectPropertiesDialog::refreshInheritanceUi() {
    const ProjectConfig raw = buildCurrentRawConfig();
    const ProjectConfig eff = computeEffectiveConfig(raw);

    ProjectNode probeNode;
    probeNode.rawConfig = raw;
    probeNode.effectiveConfig = eff;

    ProjectNode parentProbe;
    parentProbe.effectiveConfig = m_parentEffectiveConfig;

    const InheritanceFieldMap fmap = m_isRoot
        ? InheritanceFieldMap{}
        : InheritanceService::inspectInheritance(probeNode, &parentProbe);

    refreshHeaderBadge(raw);

    auto updatePanelStatus = [&](ListEditorPanel& panel, bool inherited) {
        if (!panel.statusLabel) return;
        if (m_isRoot) {
            panel.statusLabel->setText(tr("(Root project default — inherited by subprojects)"));
            if (panel.resetBtn) panel.resetBtn->setVisible(false);
            return;
        }
        if (inherited) {
            panel.statusLabel->setText(tr("(Inherited from parent — editing creates local override)"));
        } else {
            panel.statusLabel->setText(tr("(Custom)"));
        }
        if (panel.resetBtn) {
            panel.resetBtn->setVisible(true);
            panel.resetBtn->setEnabled(raw.inherits && !inherited);
        }
    };

    updatePanelStatus(m_disciplinesPanel, fmap.disciplinesInherited);
    updatePanelStatus(m_subsystemsPanel, fmap.subsystemsInherited);
    updatePanelStatus(m_statusesPanel, fmap.workItemStatusesInherited);
    updatePanelStatus(m_sprintsPanel, fmap.sprintsInherited);
    updatePanelStatus(m_pisPanel, fmap.programIncrementsInherited);

    if (m_fmeaStatusLabel) {
        if (m_isRoot) {
            m_fmeaStatusLabel->setText(tr("(Root project default FMEA 1\u201310 scales)"));
            if (m_fmeaResetBtn) m_fmeaResetBtn->setEnabled(true);
        } else if (fmap.fmeaScalesInherited) {
            m_fmeaStatusLabel->setText(tr("(Inherited from parent — editing creates local override)"));
            if (m_fmeaResetBtn) m_fmeaResetBtn->setEnabled(false);
        } else {
            m_fmeaStatusLabel->setText(tr("(Custom)"));
            if (m_fmeaResetBtn) m_fmeaResetBtn->setEnabled(true);
        }
    }

    // Update live Field Inheritance Table (subproject only)
    if (!m_isRoot && m_inheritanceTable) {
        struct FieldRowInfo {
            QString key;
            QString label;
            bool inherited;
            QString summary;
        };

        const QString fmeaSummary = tr("S: %1, O: %2, D: %3 ratings")
            .arg(eff.fmeaSeverityScale.size())
            .arg(eff.fmeaOccurrenceScale.size())
            .arg(eff.fmeaDetectionScale.size());

        const QList<FieldRowInfo> rows = {
            {QStringLiteral("disciplines"), tr("Disciplines"), fmap.disciplinesInherited,
             summarizeStringList(eff.disciplines)},
            {QStringLiteral("subsystems"), tr("Subsystems"), fmap.subsystemsInherited,
             summarizeStringList(eff.subsystems)},
            {QStringLiteral("sprints"), tr("Configured Sprints"), fmap.sprintsInherited,
             summarizeStringList(eff.sprints)},
            {QStringLiteral("programIncrements"), tr("Program Increments (PIs)"), fmap.programIncrementsInherited,
             summarizeStringList(eff.programIncrements)},
            {QStringLiteral("workItemStatuses"), tr("Work Item Statuses"), fmap.workItemStatusesInherited,
             summarizeStringList(eff.workItemStatuses)},
            {QStringLiteral("fmeaScales"), tr("FMEA Scales (S / O / D)"), fmap.fmeaScalesInherited,
             fmeaSummary}
        };

        m_inheritanceTable->setRowCount(static_cast<int>(rows.size()));
        const QPalette tblPal = m_inheritanceTable->palette();

        for (int r = 0; r < rows.size(); ++r) {
            const FieldRowInfo& info = rows.at(r);

            auto* settingIt = new QTableWidgetItem(info.label);
            settingIt->setFont(AppSettings::makeBoldFont(settingIt->font()));

            const QString sourceText = info.inherited ? tr("Inherited") : tr("Custom Override");
            auto* sourceIt = new QTableWidgetItem(sourceText);
            sourceIt->setForeground(semanticReadableForeground(
                info.inherited ? SemanticTone::MintGreen : SemanticTone::Amber, tblPal));

            auto* summaryIt = new QTableWidgetItem(info.summary);
            summaryIt->setToolTip(info.summary);

            m_inheritanceTable->setItem(r, 0, settingIt);
            m_inheritanceTable->setItem(r, 1, sourceIt);
            m_inheritanceTable->setItem(r, 2, summaryIt);

            auto* actionBtn = new QPushButton(tr("Reset to Parent"), m_inheritanceTable);
            actionBtn->setAutoDefault(false);
            actionBtn->setEnabled(raw.inherits && !info.inherited);
            const QString keyCopy = info.key;
            connect(actionBtn, &QPushButton::clicked, this, [this, keyCopy]() {
                resetFieldToParent(keyCopy);
            });
            m_inheritanceTable->setCellWidget(r, 3, actionBtn);
        }

        fitInteractiveTableColumns(m_inheritanceTable, 2, 180, {{0, 155}, {1, 115}, {3, 120}});
    }
}

void ProjectPropertiesDialog::refreshHeaderBadge(const ProjectConfig& raw) {
    if (!m_headerBadgeLabel) return;
    if (m_isRoot) {
        m_headerBadgeLabel->setText(tr("Root Project"));
        m_headerBadgeLabel->setToolTip(tr("Workspace root project defining default inherited settings."));
        applySemanticBadgePalette(m_headerBadgeLabel, SemanticTone::SteelBlue);
        return;
    }

    if (!raw.inherits) {
        m_headerBadgeLabel->setText(tr("Custom Override"));
        m_headerBadgeLabel->setToolTip(tr("Inheritance disabled; all configuration values are stored locally."));
        applySemanticBadgePalette(m_headerBadgeLabel, SemanticTone::Amber);
        return;
    }

    ProjectNode probeNode;
    probeNode.rawConfig = raw;
    probeNode.effectiveConfig = computeEffectiveConfig(raw);
    ProjectNode parentProbe;
    parentProbe.effectiveConfig = m_parentEffectiveConfig;

    const InheritanceFieldMap fmap = InheritanceService::inspectInheritance(probeNode, &parentProbe);
    const bool allInherited = fmap.disciplinesInherited &&
                              fmap.subsystemsInherited &&
                              fmap.sprintsInherited &&
                              fmap.programIncrementsInherited &&
                              fmap.workItemStatusesInherited &&
                              fmap.fmeaScalesInherited;

    if (allInherited) {
        m_headerBadgeLabel->setText(tr("Inherits from Parent"));
        m_headerBadgeLabel->setToolTip(tr("All inheritable fields resolve dynamically from the parent project."));
        applySemanticBadgePalette(m_headerBadgeLabel, SemanticTone::MintGreen);
    } else {
        m_headerBadgeLabel->setText(tr("Custom Override"));
        m_headerBadgeLabel->setToolTip(tr("Inherits from parent with one or more locally overridden fields."));
        applySemanticBadgePalette(m_headerBadgeLabel, SemanticTone::Amber);
    }
}

void ProjectPropertiesDialog::refreshTemplateExplanation() {
    if (!m_templateCombo || !m_templateExplainLabel) return;
    const QString key = m_templateCombo->currentData().toString();
    m_templateExplainLabel->setText(projectTemplateExplanation(key));
}

void ProjectPropertiesDialog::refreshValidation() {
    const bool hasProject = (m_ws && m_ws->findProjectNode(m_projectRelPath) != nullptr);
    const QString name = m_nameEdit ? m_nameEdit->text().trimmed() : QString();
    const QString prefix = m_prefixEdit ? m_prefixEdit->text().trimmed().toUpper() : QString();

    static const QRegularExpression kAlphaNum(QStringLiteral("^[A-Za-z0-9]+$"));

    bool prefixValid = false;
    QString validationMsg;
    SemanticTone tone = SemanticTone::Crimson;

    if (!hasProject) {
        validationMsg = tr("Project could not be located in the active workspace.");
    } else if (prefix.isEmpty()) {
        validationMsg = tr("ID Prefix is required (e.g. SYS, PT, EL).");
    } else if (!kAlphaNum.match(prefix).hasMatch() || !RepositoryManager::isSafeArtifactId(prefix)) {
        validationMsg = tr("ID Prefix must be non-empty alphanumeric (letters A\u2013Z and digits 0\u20139 only).");
    } else if (!m_ws->isPrefixUnique(prefix, m_projectRelPath)) {
        validationMsg = tr("ID Prefix '%1' is already in use by another project in this workspace.").arg(prefix);
    } else {
        prefixValid = true;
        tone = SemanticTone::MintGreen;
        validationMsg = tr("Prefix '%1' is valid and unique.").arg(prefix);
    }

    if (m_prefixValidationLabel) {
        m_prefixValidationLabel->setText(validationMsg);
        QPalette vp = m_prefixValidationLabel->palette();
        vp.setColor(QPalette::WindowText, semanticReadableForeground(tone, palette()));
        m_prefixValidationLabel->setPalette(vp);
    }

    const bool canSave = hasProject && !name.isEmpty() && prefixValid;
    if (m_buttonBox) {
        if (auto* okBtn = m_buttonBox->button(QDialogButtonBox::Ok)) {
            okBtn->setEnabled(canSave);
        }
        if (auto* applyBtn = m_buttonBox->button(QDialogButtonBox::Apply)) {
            applyBtn->setEnabled(canSave);
        }
    }
}

bool ProjectPropertiesDialog::applyChanges() {
    refreshValidation();
    if (!m_ws || !m_ws->findProjectNode(m_projectRelPath)) {
        QMessageBox::warning(this, tr("Project Properties"),
                             tr("No active project found to save."));
        return false;
    }

    const QString name = m_nameEdit->text().trimmed();
    const QString prefix = m_prefixEdit->text().trimmed().toUpper();
    static const QRegularExpression kAlphaNum(QStringLiteral("^[A-Za-z0-9]+$"));

    if (name.isEmpty()) {
        QMessageBox::warning(this, tr("Validation Error"), tr("Project Name cannot be empty."));
        m_navList->setCurrentRow(0);
        m_nameEdit->setFocus();
        return false;
    }
    if (prefix.isEmpty() || !kAlphaNum.match(prefix).hasMatch() || !RepositoryManager::isSafeArtifactId(prefix)) {
        QMessageBox::warning(this, tr("Validation Error"),
                             tr("ID Prefix must be non-empty alphanumeric (letters and digits only)."));
        m_navList->setCurrentRow(0);
        m_prefixEdit->setFocus();
        return false;
    }
    if (!m_ws->isPrefixUnique(prefix, m_projectRelPath)) {
        QMessageBox::warning(this, tr("Validation Error"),
                             tr("ID Prefix '%1' is already in use by another project.").arg(prefix));
        m_navList->setCurrentRow(0);
        m_prefixEdit->setFocus();
        return false;
    }

    const ProjectConfig updated = buildCurrentRawConfig();
    QString err;
    if (!m_ws->updateProjectConfig(m_projectRelPath, updated, &err)) {
        QMessageBox::warning(this,
                             tr("Save Project Properties"),
                             err.isEmpty() ? tr("Failed to update project configuration.") : err);
        return false;
    }

    m_changed = true;
    loadFromWorkspace();
    return true;
}

} // namespace plm
