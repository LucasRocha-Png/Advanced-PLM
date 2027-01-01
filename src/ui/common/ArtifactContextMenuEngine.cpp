#include "ui/common/ArtifactContextMenuEngine.h"

#include "core/model/ArtifactSchema.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"
#include "core/service/WorkspaceService.h"
#include "ui/common/IconProvider.h"

#include <QAction>
#include <QClipboard>
#include <QCoreApplication>
#include <QDate>
#include <QFileDialog>
#include <QGuiApplication>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QTableWidget>
#include <QTreeWidget>
#include <QWidget>
#include <memory>

namespace plm {

namespace {

WorkbenchActions& globalWorkbenchActions() {
    static WorkbenchActions s_actions;
    return s_actions;
}

QString trCtx(const char* sourceText) {
    return QCoreApplication::translate("plm::ArtifactContextMenuEngine", sourceText);
}

QString truncateHeaderText(const QString& text, int maxChars = 48) {
    const QString cleaned = text.simplified();
    if (cleaned.size() <= maxChars) return cleaned;
    return cleaned.left(maxChars - 1) + QChar(0x2026);
}

void notifyStatus(const QString& message, int timeoutMs = 3000) {
    const auto& wb = ArtifactContextMenuEngine::workbenchActions();
    if (wb.showStatusMessage && (!wb.owner || !wb.owner.isNull())) {
        wb.showStatusMessage(message, timeoutMs);
    }
}

void copyTextToClipboard(const QString& text, const QString& statusLabel) {
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
        notifyStatus(trCtx("Copied %1 to clipboard").arg(statusLabel), 2500);
    }
}

bool hasAnySuspectLinks(const WorkspaceService* ws, const QString& artifactId, int cachedSuspectCount) {
    if (cachedSuspectCount > 0) return true;
    if (!ws || !ws->isOpen() || artifactId.isEmpty()) return false;
    const auto outLinks = ws->index().outgoingLinks(artifactId);
    for (const auto& l : outLinks) {
        if (l.suspect) return true;
    }
    const auto inLinks = ws->index().incomingLinks(artifactId);
    for (const auto& l : inLinks) {
        if (l.suspect) return true;
    }
    return false;
}

void appendExtraActions(QMenu* menu, const QList<ExtraMenuAction>& actions) {
    for (const auto& ea : actions) {
        if (ea.separatorBefore && !menu->isEmpty()) {
            menu->addSeparator();
        }
        QAction* act = ea.icon.isNull()
            ? menu->addAction(ea.text)
            : menu->addAction(ea.icon, ea.text);
        if (!ea.objectName.isEmpty()) {
            act->setObjectName(ea.objectName);
        }
        act->setEnabled(ea.enabled);
        if (ea.checkable) {
            act->setCheckable(true);
            act->setChecked(ea.checked);
        }
        if (ea.triggered) {
            QObject::connect(act, &QAction::triggered, menu, [fn = ea.triggered]() { fn(); });
        }
        if (ea.separatorAfter) {
            menu->addSeparator();
        }
    }
}

QStringList statusesForWorkItem(const WorkspaceService* ws, const WorkItem& wi) {
    QStringList list;
    if (ws) {
        if (const auto* node = ws->findProjectNode(wi.projectPath)) {
            list = node->effectiveConfig.workItemStatuses;
        }
    }
    if (list.isEmpty()) {
        list = workItemProfile(wi.workItemType).recommendedStatuses;
    }
    if (list.isEmpty()) {
        list = {
            QStringLiteral("New"), QStringLiteral("Ready"), QStringLiteral("InProgress"),
            QStringLiteral("InReview"), QStringLiteral("Blocked"), QStringLiteral("Resolved"),
            QStringLiteral("Closed")
        };
    }
    if (!wi.status.isEmpty() && !list.contains(wi.status)) {
        list.prepend(wi.status);
    }
    return list;
}

QList<Sprint> sprintsForWorkItem(const WorkspaceService* ws, const WorkItem& wi) {
    if (!ws || !ws->isOpen()) return {};
    QList<Sprint> sprints = ws->collectSprints(wi.projectPath, true);
    if (!wi.projectPath.isEmpty()) {
        // Also include parent/root sprints so subproject tasks can join root sprints
        const auto rootSprints = ws->collectSprints(QString(), true);
        QStringList seen;
        for (const auto& s : sprints) seen.append(s.name);
        for (const auto& s : rootSprints) {
            if (!seen.contains(s.name)) {
                sprints.append(s);
                seen.append(s.name);
            }
        }
    }
    return sprints;
}

bool performDefaultDelete(WorkspaceService* ws,
                          QWidget* dialogParent,
                          const IndexedArtifactSummary& summary) {
    if (!ws || !ws->isOpen()) return false;
    const QString displayId = formatArtifactDisplayId(summary.id, summary.type, {}, summary.projectPath);
    const QString typeName = artifactTypeDisplayName(summary.type);
    const auto reply = QMessageBox::question(
        dialogParent,
        trCtx("Delete %1").arg(typeName),
        trCtx("Permanently delete %1 '%2'?\n\n%3")
            .arg(typeName, displayId, summary.title),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (reply != QMessageBox::Yes) return false;

    bool ok = false;
    switch (summary.type) {
    case ArtifactType::WorkItem:
        ok = ws->deleteWorkItem(summary.projectPath, summary.id);
        break;
    case ArtifactType::Requirement:
        ok = ws->deleteRequirement(summary.projectPath, summary.id);
        break;
    case ArtifactType::RequirementSpec:
        ok = ws->deleteRequirementSpec(summary.projectPath, summary.id);
        break;
    case ArtifactType::TestCase:
        ok = ws->deleteTestCase(summary.projectPath, summary.id);
        break;
    case ArtifactType::TestSuite:
        ok = ws->deleteTestSuite(summary.projectPath, summary.id);
        break;
    case ArtifactType::TestPlan:
        ok = ws->deleteTestPlan(summary.projectPath, summary.id);
        break;
    case ArtifactType::TestBuild:
        ok = ws->deleteTestBuild(summary.projectPath, summary.id);
        break;
    case ArtifactType::TestExecution:
        ok = ws->deleteTestExecution(summary.projectPath, summary.id);
        break;
    case ArtifactType::FmeaItem:
        ok = ws->deleteFmeaItem(summary.projectPath, summary.id);
        break;
    case ArtifactType::FmeaMitigation:
        ok = ws->deleteFmeaMitigation(summary.projectPath, summary.id);
        break;
    case ArtifactType::FmeaAnalysis:
        ok = ws->deleteFmeaAnalysis(summary.projectPath, summary.id);
        break;
    case ArtifactType::Milestone:
        ok = ws->deleteMilestone(summary.projectPath, summary.id);
        break;
    case ArtifactType::Sprint:
        ok = ws->deleteSprint(summary.projectPath, summary.id);
        break;
    case ArtifactType::Baseline:
        ok = ws->deleteBaseline(summary.projectPath, summary.id);
        break;
    case ArtifactType::WikiPage: {
        QString relMd = summary.id;
        const int wikiPos = relMd.indexOf(QStringLiteral("WIKI:"));
        if (wikiPos >= 0) relMd = relMd.mid(wikiPos + 5);
        if (!relMd.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
            relMd += QStringLiteral(".md");
        }
        ok = ws->deleteWikiPage(summary.projectPath, relMd);
        break;
    }
    }
    if (ok) {
        notifyStatus(trCtx("Deleted %1").arg(displayId), 3000);
    }
    return ok;
}

void addStatusSubmenu(QMenu* menu,
                      WorkspaceService* ws,
                      const IndexedArtifactSummary& summary,
                      const std::function<void(const QString&)>& onMutated) {
    if (!ws || !ws->isOpen()) return;
    const QString id = summary.id;

    QStringList statuses;
    QString currentStatus = summary.status;
    QString menuTitle = trCtx("Change Status");
    std::function<void(const QString&)> applyStatus;

    switch (summary.type) {
    case ArtifactType::WorkItem: {
        const auto wi = ws->findWorkItemById(id);
        if (!wi) return;
        statuses = statusesForWorkItem(ws, *wi);
        currentStatus = wi->status;
        applyStatus = [ws, id, onMutated](const QString& st) {
            if (auto w = ws->findWorkItemById(id)) {
                if (w->status == st) return;
                w->status = st;
                ws->saveWorkItem(w->projectPath, *w);
                notifyStatus(trCtx("Updated %1 status to %2").arg(id, st), 2500);
                if (onMutated) onMutated(id);
            }
        };
        break;
    }
    case ArtifactType::Requirement: {
        const auto req = ws->findRequirementById(id);
        if (!req || req->itemKind == QLatin1String("Heading")) return;
        statuses = requirementStatuses();
        currentStatus = req->status;
        if (!currentStatus.isEmpty() && !statuses.contains(currentStatus)) {
            statuses.prepend(currentStatus);
        }
        applyStatus = [ws, id, onMutated](const QString& st) {
            if (auto r = ws->findRequirementById(id)) {
                if (r->status == st) return;
                r->status = st;
                ws->saveRequirement(r->projectPath, *r);
                notifyStatus(trCtx("Updated %1 status to %2").arg(id, st), 2500);
                if (onMutated) onMutated(id);
            }
        };
        break;
    }
    case ArtifactType::TestCase: {
        const auto tc = ws->findTestCaseById(id);
        if (!tc) return;
        statuses = testCaseStatuses();
        currentStatus = tc->status;
        if (!currentStatus.isEmpty() && !statuses.contains(currentStatus)) {
            statuses.prepend(currentStatus);
        }
        applyStatus = [ws, id, onMutated](const QString& st) {
            if (auto t = ws->findTestCaseById(id)) {
                if (t->status == st) return;
                t->status = st;
                ws->saveTestCase(t->projectPath, *t);
                notifyStatus(trCtx("Updated %1 status to %2").arg(id, st), 2500);
                if (onMutated) onMutated(id);
            }
        };
        break;
    }
    case ArtifactType::TestBuild: {
        const auto tb = ws->findTestBuildById(id);
        if (!tb) return;
        statuses = testBuildStatuses();
        currentStatus = tb->status;
        if (!currentStatus.isEmpty() && !statuses.contains(currentStatus)) {
            statuses.prepend(currentStatus);
        }
        applyStatus = [ws, id, onMutated](const QString& st) {
            if (auto b = ws->findTestBuildById(id)) {
                if (b->status == st) return;
                b->status = st;
                ws->saveTestBuild(b->projectPath, *b);
                notifyStatus(trCtx("Updated %1 status to %2").arg(id, st), 2500);
                if (onMutated) onMutated(id);
            }
        };
        break;
    }
    case ArtifactType::FmeaItem: {
        const auto fi = ws->findFmeaItemById(id);
        if (!fi) return;
        menuTitle = trCtx("Risk Status");
        statuses = fmeaRiskStatuses();
        currentStatus = fi->riskStatus;
        if (!currentStatus.isEmpty() && !statuses.contains(currentStatus)) {
            statuses.prepend(currentStatus);
        }
        applyStatus = [ws, id, onMutated](const QString& st) {
            if (auto f = ws->findFmeaItemById(id)) {
                if (f->riskStatus == st) return;
                f->riskStatus = st;
                ws->saveFmeaItem(f->projectPath, *f);
                notifyStatus(trCtx("Updated %1 risk status to %2").arg(id, st), 2500);
                if (onMutated) onMutated(id);
            }
        };
        break;
    }
    case ArtifactType::FmeaMitigation: {
        const auto fm = ws->findFmeaMitigationById(id);
        if (!fm) return;
        menuTitle = trCtx("Mitigation Status");
        statuses = fmeaMitigationStatuses();
        currentStatus = fm->status;
        if (!currentStatus.isEmpty() && !statuses.contains(currentStatus)) {
            statuses.prepend(currentStatus);
        }
        applyStatus = [ws, id, onMutated](const QString& st) {
            if (auto m = ws->findFmeaMitigationById(id)) {
                if (m->status == st) return;
                m->status = st;
                if ((st == QLatin1String("Completed") || st == QLatin1String("Verified")) &&
                    m->completionDate.trimmed().isEmpty()) {
                    m->completionDate = QDate::currentDate().toString(Qt::ISODate);
                }
                ws->saveFmeaMitigation(m->projectPath, *m);
                notifyStatus(trCtx("Updated %1 mitigation status to %2").arg(id, st), 2500);
                if (onMutated) onMutated(id);
            }
        };
        break;
    }
    case ArtifactType::Milestone: {
        const auto allMs = ws->collectMilestones(summary.projectPath, false);
        std::optional<Milestone> found;
        for (const auto& m : allMs) {
            if (m.id == id) {
                found = m;
                break;
            }
        }
        if (!found) return;
        statuses = {
            QStringLiteral("Planned"), QStringLiteral("Active"),
            QStringLiteral("AtRisk"), QStringLiteral("Completed"), QStringLiteral("Missed")
        };
        currentStatus = found->status;
        if (!currentStatus.isEmpty() && !statuses.contains(currentStatus)) {
            statuses.prepend(currentStatus);
        }
        const QString projPath = found->projectPath;
        applyStatus = [ws, id, projPath, onMutated](const QString& st) {
            const auto msList = ws->collectMilestones(projPath, false);
            for (auto m : msList) {
                if (m.id == id) {
                    if (m.status == st) return;
                    m.status = st;
                    ws->saveMilestone(m.projectPath, m);
                    notifyStatus(trCtx("Updated %1 status to %2").arg(id, st), 2500);
                    if (onMutated) onMutated(id);
                    return;
                }
            }
        };
        break;
    }
    default:
        return;
    }

    if (statuses.isEmpty() || !applyStatus) return;

    auto* stMenu = menu->addMenu(IconProvider::reload(), menuTitle);
    stMenu->setObjectName(QStringLiteral("ctx.changeStatus"));
    for (const QString& st : statuses) {
        QAction* act = stMenu->addAction(st);
        act->setObjectName(QStringLiteral("ctx.status.%1").arg(st));
        act->setCheckable(true);
        act->setChecked(st.compare(currentStatus, Qt::CaseInsensitive) == 0);
        QObject::connect(act, &QAction::triggered, menu, [applyStatus, st]() {
            applyStatus(st);
        });
    }
}

void addSprintSubmenu(QMenu* menu,
                      WorkspaceService* ws,
                      const IndexedArtifactSummary& summary,
                      const std::function<void(const QString&)>& onMutated) {
    if (!ws || !ws->isOpen() || summary.type != ArtifactType::WorkItem) return;
    const auto wi = ws->findWorkItemById(summary.id);
    if (!wi) return;

    const QList<Sprint> sprints = sprintsForWorkItem(ws, *wi);
    const QString id = summary.id;

    auto* spMenu = menu->addMenu(IconProvider::sprint(), trCtx("Assign to Sprint"));
    spMenu->setObjectName(QStringLiteral("ctx.assignSprint"));

    QAction* backlogAct = spMenu->addAction(trCtx("(Backlog / None)"));
    backlogAct->setObjectName(QStringLiteral("ctx.sprint.none"));
    backlogAct->setCheckable(true);
    backlogAct->setChecked(wi->sprint.trimmed().isEmpty());
    QObject::connect(backlogAct, &QAction::triggered, menu, [ws, id, onMutated]() {
        if (auto w = ws->findWorkItemById(id)) {
            w->sprint.clear();
            ws->saveWorkItem(w->projectPath, *w);
            notifyStatus(trCtx("Moved %1 to Backlog").arg(id), 2500);
            if (onMutated) onMutated(id);
        }
    });

    if (!sprints.isEmpty()) {
        spMenu->addSeparator();
        for (const auto& sp : sprints) {
            QAction* act = spMenu->addAction(sp.name);
            act->setObjectName(QStringLiteral("ctx.sprint.%1").arg(sp.id.isEmpty() ? sp.name : sp.id));
            act->setCheckable(true);
            act->setChecked(wi->sprint == sp.name);
            const QString spName = sp.name;
            QObject::connect(act, &QAction::triggered, menu, [ws, id, spName, onMutated]() {
                if (auto w = ws->findWorkItemById(id)) {
                    w->sprint = spName;
                    ws->saveWorkItem(w->projectPath, *w);
                    notifyStatus(trCtx("Assigned %1 to %2").arg(id, spName), 2500);
                    if (onMutated) onMutated(id);
                }
            });
        }
    }
}

void addTestPlansSubmenu(QMenu* menu,
                         WorkspaceService* ws,
                         const IndexedArtifactSummary& summary,
                         const std::function<void(const QString&)>& onMutated) {
    if (!ws || !ws->isOpen() || summary.type != ArtifactType::TestCase) return;
    const auto plans = ws->collectTestPlans(QString(), true);
    if (plans.isEmpty()) return;

    const QString tcId = summary.id;
    auto* planMenu = menu->addMenu(IconProvider::testPlan(), trCtx("Test Plans"));
    planMenu->setObjectName(QStringLiteral("ctx.testPlans"));

    for (const auto& p : plans) {
        QAction* act = planMenu->addAction(QStringLiteral("%1 — %2").arg(p.id, p.title));
        act->setObjectName(QStringLiteral("ctx.testPlan.%1").arg(p.id));
        act->setCheckable(true);
        act->setChecked(p.testCaseIds.contains(tcId));
        const QString planId = p.id;
        QObject::connect(act, &QAction::triggered, menu, [ws, tcId, planId, onMutated](bool checked) {
            if (auto plan = ws->findTestPlanById(planId)) {
                if (checked && !plan->testCaseIds.contains(tcId)) {
                    plan->testCaseIds.append(tcId);
                } else if (!checked) {
                    plan->testCaseIds.removeAll(tcId);
                }
                ws->saveTestPlan(plan->projectPath, *plan);
                notifyStatus(checked
                    ? trCtx("Added %1 to %2").arg(tcId, planId)
                    : trCtx("Removed %1 from %2").arg(tcId, planId), 2500);
                if (onMutated) onMutated(tcId);
            }
        });
    }
}

void addAttachSubmenu(QMenu* menu,
                      QWidget* dialogParent,
                      WorkspaceService* ws,
                      const IndexedArtifactSummary& summary,
                      const std::function<void(const QString&)>& onMutated) {
    if (!ws || !ws->isOpen() || !ArtifactContextMenuEngine::supportsAttachments(summary.type)) return;
    const QString id = summary.id;

    auto* attachMenu = menu->addMenu(IconProvider::attachment(), trCtx("Attach File"));
    attachMenu->setObjectName(QStringLiteral("ctx.attachFile"));

    QAction* copyAct = attachMenu->addAction(
        IconProvider::attachment(), trCtx("Attach Image / File (Copy into Project)..."));
    copyAct->setObjectName(QStringLiteral("ctx.attachCopy"));
    QObject::connect(copyAct, &QAction::triggered, menu, [ws, dialogParent, id, onMutated]() {
        const QString file = QFileDialog::getOpenFileName(
            dialogParent, trCtx("Select Image or File to Attach"), ws->workspaceRoot());
        if (file.isEmpty()) return;
        if (ws->attachFileToArtifact(id, file, true)) {
            notifyStatus(trCtx("Attached file to %1").arg(id), 3000);
            if (onMutated) onMutated(id);
        }
    });

    QAction* refAct = attachMenu->addAction(
        IconProvider::link(), trCtx("Reference Existing Repo File..."));
    refAct->setObjectName(QStringLiteral("ctx.attachRef"));
    QObject::connect(refAct, &QAction::triggered, menu, [ws, dialogParent, id, onMutated]() {
        const QString file = QFileDialog::getOpenFileName(
            dialogParent, trCtx("Select Repository File to Reference"), ws->workspaceRoot());
        if (file.isEmpty()) return;
        if (ws->attachFileToArtifact(id, file, false)) {
            notifyStatus(trCtx("Referenced file on %1").arg(id), 3000);
            if (onMutated) onMutated(id);
        }
    });
}

void addCopySubmenu(QMenu* menu,
                    const QString& rawId,
                    const QString& displayId,
                    const QString& title) {
    auto* copyMenu = menu->addMenu(IconProvider::clone(), trCtx("Copy"));
    copyMenu->setObjectName(QStringLiteral("ctx.copy"));

    QAction* idAct = copyMenu->addAction(trCtx("Copy ID (%1)").arg(displayId));
    idAct->setObjectName(QStringLiteral("ctx.copyId"));
    QObject::connect(idAct, &QAction::triggered, menu, [displayId]() {
        copyTextToClipboard(displayId, displayId);
    });

    if (!title.trimmed().isEmpty()) {
        QAction* idTitleAct = copyMenu->addAction(trCtx("Copy ID && Title"));
        idTitleAct->setObjectName(QStringLiteral("ctx.copyIdTitle"));
        const QString combined = QStringLiteral("%1 — %2").arg(displayId, title.trimmed());
        QObject::connect(idTitleAct, &QAction::triggered, menu, [combined, displayId]() {
            copyTextToClipboard(combined, trCtx("%1 & title").arg(displayId));
        });
    }

    const QString wikiRef = QStringLiteral("[[%1]]").arg(rawId);
    QAction* wikiAct = copyMenu->addAction(trCtx("Copy Wiki Link (%1)").arg(wikiRef));
    wikiAct->setObjectName(QStringLiteral("ctx.copyWikiLink"));
    QObject::connect(wikiAct, &QAction::triggered, menu, [wikiRef]() {
        copyTextToClipboard(wikiRef, wikiRef);
    });
}

} // namespace

void ArtifactContextMenuEngine::registerWorkbenchActions(const WorkbenchActions& actions) {
    globalWorkbenchActions() = actions;
}

void ArtifactContextMenuEngine::clearWorkbenchActions(QObject* owner) {
    auto& wb = globalWorkbenchActions();
    if (!owner || wb.owner.isNull() || wb.owner == owner) {
        wb = WorkbenchActions{};
    }
}

const WorkbenchActions& ArtifactContextMenuEngine::workbenchActions() {
    return globalWorkbenchActions();
}

bool ArtifactContextMenuEngine::supportsEditor(ArtifactType type) {
    switch (type) {
    case ArtifactType::WorkItem:
    case ArtifactType::Requirement:
    case ArtifactType::TestCase:
    case ArtifactType::TestBuild:
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaMitigation:
        return true;
    default:
        return false;
    }
}

bool ArtifactContextMenuEngine::supportsClone(ArtifactType type) {
    switch (type) {
    case ArtifactType::WorkItem:
    case ArtifactType::Requirement:
    case ArtifactType::TestCase:
    case ArtifactType::TestBuild:
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaMitigation:
        return true;
    default:
        return false;
    }
}

bool ArtifactContextMenuEngine::supportsAttachments(ArtifactType type) {
    switch (type) {
    case ArtifactType::WorkItem:
    case ArtifactType::Requirement:
    case ArtifactType::TestCase:
    case ArtifactType::TestBuild:
    case ArtifactType::FmeaItem:
    case ArtifactType::FmeaMitigation:
        return true;
    default:
        return false;
    }
}

bool ArtifactContextMenuEngine::isInHomeModule(ArtifactMenuSource source, ArtifactType type) {
    switch (source) {
    case ArtifactMenuSource::TasksModule:
        return type == ArtifactType::WorkItem;
    case ArtifactMenuSource::RequirementsModule:
        return type == ArtifactType::Requirement || type == ArtifactType::RequirementSpec;
    case ArtifactMenuSource::TestsModule:
        return type == ArtifactType::TestCase || type == ArtifactType::TestSuite
            || type == ArtifactType::TestPlan || type == ArtifactType::TestBuild
            || type == ArtifactType::TestExecution;
    case ArtifactMenuSource::FmeaModule:
        return type == ArtifactType::FmeaItem || type == ArtifactType::FmeaMitigation
            || type == ArtifactType::FmeaAnalysis;
    case ArtifactMenuSource::WikiModule:
        return type == ArtifactType::WikiPage;
    case ArtifactMenuSource::LifecycleModule:
        return type == ArtifactType::Baseline;
    case ArtifactMenuSource::ScheduleModule:
        return type == ArtifactType::Milestone || type == ArtifactType::Sprint;
    default:
        return false;
    }
}

QMenu* ArtifactContextMenuEngine::buildMenu(const ArtifactMenuRequest& req) {
    auto* menu = new QMenu(req.parent);
    menu->setObjectName(QStringLiteral("ArtifactContextMenu"));

    const auto& wb = workbenchActions();
    const bool wbLive = !wb.owner || !wb.owner.isNull();
    QWidget* dialogParent = req.parent ? req.parent->window() : nullptr;

    const std::optional<IndexedArtifactSummary> summary =
        (req.ws && req.ws->isOpen() && !req.artifactId.isEmpty())
            ? req.ws->index().findArtifact(req.artifactId)
            : std::nullopt;

    const QString id = req.artifactId;
    const QString displayId = summary
        ? formatArtifactDisplayId(summary->id, summary->type, {}, summary->projectPath)
        : id;
    const QString title = summary ? summary->title : req.fallbackTitle;

    // -----------------------------------------------------------------------
    // 1. Artifact Identity Section Header (non-interactive native section)
    // -----------------------------------------------------------------------
    if (!id.isEmpty()) {
        const QIcon headerIcon = summary
            ? IconProvider::artifactType(summary->type, summary->subType)
            : IconProvider::inspector();
        const QString headerLabel = title.trimmed().isEmpty()
            ? displayId
            : QStringLiteral("%1 — %2").arg(displayId, truncateHeaderText(title));
        QAction* sec = menu->addSection(headerIcon, headerLabel);
        sec->setObjectName(QStringLiteral("ctx.header"));
    }

    // -----------------------------------------------------------------------
    // 2. Navigation & Primary Execution Actions (Open / Run / Locate / Trace)
    // -----------------------------------------------------------------------
    if (!id.isEmpty() && summary) {
        if (req.showOpen) {
            const bool isEditorArtifact = supportsEditor(summary->type);
            std::function<void()> openFn;
            if (req.onOpen) {
                openFn = [fn = req.onOpen, id]() { fn(id); };
            } else if (wbLive) {
                if (isEditorArtifact && wb.openEditor) {
                    openFn = [fn = wb.openEditor, id]() { fn(id, false); };
                } else if (wb.navigateToArtifact) {
                    openFn = [fn = wb.navigateToArtifact, id]() { fn(id); };
                }
            }
            if (openFn) {
                const QString openLabel = isEditorArtifact
                    ? trCtx("Open in Editor")
                    : trCtx("Open %1").arg(artifactTypeDisplayName(summary->type));
                const QIcon openIcon = isEditorArtifact
                    ? IconProvider::editPage()
                    : IconProvider::artifactType(summary->type, summary->subType);
                QAction* act = menu->addAction(openIcon, openLabel);
                act->setObjectName(QStringLiteral("ctx.open"));
                QObject::connect(act, &QAction::triggered, menu, [openFn]() { openFn(); });
            }
        }

        // Test Case: Run Test directly from any view
        if (summary->type == ArtifactType::TestCase && !req.readOnly) {
            std::function<void()> runFn;
            if (req.onRunTestCase) {
                runFn = [fn = req.onRunTestCase, id]() { fn(id); };
            } else if (wbLive && wb.openTestRunner) {
                runFn = [fn = wb.openTestRunner, id]() {
                    fn(id, QString(), QString(), QStringList{id});
                };
            }
            if (runFn) {
                QAction* act = menu->addAction(IconProvider::testRun(), trCtx("Run Test"));
                act->setObjectName(QStringLiteral("ctx.runTest"));
                QObject::connect(act, &QAction::triggered, menu, [runFn]() { runFn(); });
            }
        }

        // Locate in Home Module (shown when viewing from another module, dashboard, dock, graph, or editor)
        if (req.showLocateInModule && !isInHomeModule(req.source, summary->type)) {
            std::function<void()> locateFn;
            if (req.onLocate) {
                locateFn = [fn = req.onLocate, id]() { fn(id); };
            } else if (wbLive && wb.locateInModule) {
                locateFn = [fn = wb.locateInModule, id]() { fn(id); };
            }
            if (locateFn) {
                QAction* act = menu->addAction(IconProvider::search(), trCtx("Locate in Module"));
                act->setObjectName(QStringLiteral("ctx.locate"));
                QObject::connect(act, &QAction::triggered, menu, [locateFn]() { locateFn(); });
            }
        }

        // Open in Traceability Graph (hidden only when already inside TraceabilityGraph)
        if (req.showTraceability && req.source != ArtifactMenuSource::TraceabilityGraph) {
            std::function<void()> traceFn;
            if (req.onOpenTraceability) {
                traceFn = [fn = req.onOpenTraceability, id]() { fn(id); };
            } else if (wbLive && wb.openInTraceability) {
                traceFn = [fn = wb.openInTraceability, id]() { fn(id); };
            }
            if (traceFn) {
                QAction* act = menu->addAction(
                    IconProvider::traceability(), trCtx("Open in Traceability Graph"));
                act->setObjectName(QStringLiteral("ctx.traceability"));
                QObject::connect(act, &QAction::triggered, menu, [traceFn]() { traceFn(); });
            }
        }
    }

    // -----------------------------------------------------------------------
    // 3. View / Domain-Specific Primary Actions Slot
    // -----------------------------------------------------------------------
    if (!req.primaryActions.isEmpty() || req.populateCustomPrimary) {
        if (!menu->isEmpty()) menu->addSeparator();
        appendExtraActions(menu, req.primaryActions);
        if (req.populateCustomPrimary) {
            req.populateCustomPrimary(*menu);
        }
    }

    // -----------------------------------------------------------------------
    // 4. Unified Quick Edits (Status, Sprint, Test Plans, Attach, Suspect Links)
    // -----------------------------------------------------------------------
    if (!id.isEmpty() && summary && req.ws && req.ws->isOpen()) {
        const bool hasSuspect = req.forceSuspectAction
            || hasAnySuspectLinks(req.ws, id, summary->suspectLinkCount);
        const bool canReviewSuspect = hasSuspect
            && (req.onReviewSuspectLinks || (wbLive && wb.openSuspectLinksDialog));

        const int beforeQuickCount = menu->actions().size();
        QAction* quickSep = menu->isEmpty() ? nullptr : menu->addSeparator();

        if (!req.readOnly && req.showQuickEdits) {
            addStatusSubmenu(menu, req.ws, *summary, req.onMutated);
            addSprintSubmenu(menu, req.ws, *summary, req.onMutated);
            addTestPlansSubmenu(menu, req.ws, *summary, req.onMutated);
            addAttachSubmenu(menu, dialogParent, req.ws, *summary, req.onMutated);
        }

        if (canReviewSuspect) {
            QAction* suspectAct = menu->addAction(
                IconProvider::suspectLink(), trCtx("Review Suspect Links..."));
            suspectAct->setObjectName(QStringLiteral("ctx.suspectLinks"));
            std::function<void()> suspectFn = req.onReviewSuspectLinks
                ? req.onReviewSuspectLinks
                : wb.openSuspectLinksDialog;
            QObject::connect(suspectAct, &QAction::triggered, menu, [suspectFn]() {
                if (suspectFn) suspectFn();
            });
        }

        // Remove redundant separator if no quick-edit action was actually added
        if (quickSep && menu->actions().size() == beforeQuickCount + 1) {
            menu->removeAction(quickSep);
        }
    }

    // -----------------------------------------------------------------------
    // 5. Clone / Duplicate & Clipboard Copy Actions
    // -----------------------------------------------------------------------
    if (!id.isEmpty()) {
        const bool canClone = !req.readOnly && req.showClone && summary
            && req.ws && req.ws->isOpen() && supportsClone(summary->type);
        const bool canCopy = req.showCopy;

        if (canClone || canCopy) {
            if (!menu->isEmpty()) menu->addSeparator();
        }

        if (canClone) {
            QAction* cloneAct = menu->addAction(IconProvider::clone(), trCtx("Clone / Duplicate"));
            cloneAct->setObjectName(QStringLiteral("ctx.clone"));
            WorkspaceService* ws = req.ws;
            const auto onMutated = req.onMutated;
            QObject::connect(cloneAct, &QAction::triggered, menu, [ws, id, onMutated]() {
                if (!ws || !ws->isOpen()) return;
                const auto clonedId = ws->cloneArtifact(id);
                if (!clonedId) {
                    notifyStatus(trCtx("Artifact '%1' cannot be cloned.").arg(id), 3500);
                    return;
                }
                const auto& curWb = workbenchActions();
                const bool live = !curWb.owner || !curWb.owner.isNull();
                if (live && curWb.openEditor) {
                    curWb.openEditor(*clonedId, true);
                }
                if (live && curWb.selectArtifact) {
                    curWb.selectArtifact(*clonedId);
                }
                notifyStatus(trCtx("Cloned %1 → %2").arg(id, *clonedId), 4000);
                if (onMutated) onMutated(*clonedId);
            });
        }

        if (canCopy) {
            addCopySubmenu(menu, id, displayId, title);
        }
    }

    // -----------------------------------------------------------------------
    // 6. View / Domain-Specific Secondary Actions Slot
    // -----------------------------------------------------------------------
    if (!req.secondaryActions.isEmpty() || req.populateCustomSecondary) {
        if (!menu->isEmpty()) menu->addSeparator();
        appendExtraActions(menu, req.secondaryActions);
        if (req.populateCustomSecondary) {
            req.populateCustomSecondary(*menu);
        }
    }

    // -----------------------------------------------------------------------
    // 7. Table / View Configuration Footer (Configure Columns...)
    // -----------------------------------------------------------------------
    if (req.onConfigureColumns) {
        if (!menu->isEmpty()) menu->addSeparator();
        QAction* colAct = menu->addAction(IconProvider::columns(), trCtx("Configure Columns..."));
        colAct->setObjectName(QStringLiteral("ctx.configureColumns"));
        const QPoint gpos = req.globalPos;
        const auto colFn = req.onConfigureColumns;
        QObject::connect(colAct, &QAction::triggered, menu, [colFn, gpos]() {
            colFn(gpos);
        });
    }

    // -----------------------------------------------------------------------
    // 8. Destructive Action (Delete) — always isolated at the very bottom
    // -----------------------------------------------------------------------
    if (!id.isEmpty() && !req.readOnly && req.showDelete && (req.onDelete || (summary && req.ws && req.ws->isOpen()))) {
        if (!menu->isEmpty()) menu->addSeparator();
        const QString delLabel = summary
            ? trCtx("Delete %1").arg(artifactTypeDisplayName(summary->type))
            : trCtx("Delete");
        QAction* delAct = menu->addAction(IconProvider::del(), delLabel);
        delAct->setObjectName(QStringLiteral("ctx.delete"));
        if (req.onDelete) {
            const auto delFn = req.onDelete;
            QObject::connect(delAct, &QAction::triggered, menu, [delFn, id]() { delFn(id); });
        } else if (summary && req.ws) {
            WorkspaceService* ws = req.ws;
            const IndexedArtifactSummary sumCopy = *summary;
            const auto onMutated = req.onMutated;
            QObject::connect(delAct, &QAction::triggered, menu, [ws, dialogParent, sumCopy, onMutated]() {
                if (performDefaultDelete(ws, dialogParent, sumCopy)) {
                    if (onMutated) onMutated(sumCopy.id);
                }
            });
        }
    }

    return menu;
}

QAction* ArtifactContextMenuEngine::execMenu(const ArtifactMenuRequest& req) {
    std::unique_ptr<QMenu> menu(buildMenu(req));
    if (!menu || menu->isEmpty()) return nullptr;
    return menu->exec(req.globalPos);
}

void ArtifactContextMenuEngine::attachToTable(
    QTableWidget* table,
    QObject* owner,
    WorkspaceService* ws,
    std::function<QString(int row)> artifactIdForRow,
    ArtifactMenuSource source,
    std::function<void(ArtifactMenuRequest&, int row)> customize) {
    if (!table || !owner) return;
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(table, &QTableWidget::customContextMenuRequested, owner,
                     [table, ws, artifactIdForRow = std::move(artifactIdForRow),
                      source, customize = std::move(customize)](const QPoint& pos) {
        const QTableWidgetItem* hit = table->itemAt(pos);
        const int row = hit ? hit->row() : -1;
        if (row >= 0 && table->currentRow() != row) {
            table->selectRow(row);
        }

        ArtifactMenuRequest req;
        req.ws = ws;
        req.parent = table;
        req.source = source;
        req.globalPos = table->viewport()->mapToGlobal(pos);
        if (row >= 0 && artifactIdForRow) {
            req.artifactId = artifactIdForRow(row);
        }
        if (customize) {
            customize(req, row);
        }
        if (req.artifactId.isEmpty()
            && req.primaryActions.isEmpty()
            && req.secondaryActions.isEmpty()
            && !req.onConfigureColumns
            && !req.populateCustomPrimary
            && !req.populateCustomSecondary) {
            return;
        }
        execMenu(req);
    });
}

void ArtifactContextMenuEngine::attachToTree(
    QTreeWidget* tree,
    QObject* owner,
    WorkspaceService* ws,
    std::function<QString(QTreeWidgetItem*)> artifactIdForItem,
    ArtifactMenuSource source,
    std::function<void(ArtifactMenuRequest&, QTreeWidgetItem*)> customize) {
    if (!tree || !owner) return;
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(tree, &QTreeWidget::customContextMenuRequested, owner,
                     [tree, ws, artifactIdForItem = std::move(artifactIdForItem),
                      source, customize = std::move(customize)](const QPoint& pos) {
        QTreeWidgetItem* item = tree->itemAt(pos);
        if (item && tree->currentItem() != item) {
            tree->setCurrentItem(item);
        }

        ArtifactMenuRequest req;
        req.ws = ws;
        req.parent = tree;
        req.source = source;
        req.globalPos = tree->viewport()->mapToGlobal(pos);
        if (item && artifactIdForItem) {
            req.artifactId = artifactIdForItem(item);
        }
        if (customize) {
            customize(req, item);
        }
        if (req.artifactId.isEmpty()
            && req.primaryActions.isEmpty()
            && req.secondaryActions.isEmpty()
            && !req.onConfigureColumns
            && !req.populateCustomPrimary
            && !req.populateCustomSecondary) {
            return;
        }
        execMenu(req);
    });
}

void ArtifactContextMenuEngine::attachToList(
    QListWidget* list,
    QObject* owner,
    WorkspaceService* ws,
    std::function<QString(QListWidgetItem*)> artifactIdForItem,
    ArtifactMenuSource source,
    std::function<void(ArtifactMenuRequest&, QListWidgetItem*)> customize) {
    if (!list || !owner) return;
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(list, &QListWidget::customContextMenuRequested, owner,
                     [list, ws, artifactIdForItem = std::move(artifactIdForItem),
                      source, customize = std::move(customize)](const QPoint& pos) {
        QListWidgetItem* item = list->itemAt(pos);
        if (item && list->currentItem() != item) {
            list->setCurrentItem(item);
        }

        ArtifactMenuRequest req;
        req.ws = ws;
        req.parent = list;
        req.source = source;
        req.globalPos = list->viewport()->mapToGlobal(pos);
        if (item && artifactIdForItem) {
            req.artifactId = artifactIdForItem(item);
        }
        if (customize) {
            customize(req, item);
        }
        if (req.artifactId.isEmpty()
            && req.primaryActions.isEmpty()
            && req.secondaryActions.isEmpty()
            && !req.onConfigureColumns
            && !req.populateCustomPrimary
            && !req.populateCustomSecondary) {
            return;
        }
        execMenu(req);
    });
}

} // namespace plm
