#include <QtTest/QtTest>

#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WorkItem.h"
#include "core/service/AutoTagEngine.h"
#include "core/storage/YamlSerializer.h"
#include "ui/common/AppSettings.h"
#include "ui/common/CustomFilterBar.h"
#include "ui/common/TagEditorWidget.h"
#include "ui/common/TagPillDelegate.h"
#include "ui/common/TagRenderer.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDate>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStringListModel>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

using namespace plm;

namespace {

bool hasBadgeId(const QList<TagBadge>& badges, const char* id) {
    const QLatin1String target(id);
    for (const auto& b : badges) {
        if (b.id == target) return true;
    }
    return false;
}

const TagBadge* findBadge(const QList<TagBadge>& badges, const char* id) {
    const QLatin1String target(id);
    for (const auto& b : badges) {
        if (b.id == target) return &b;
    }
    return nullptr;
}

} // namespace

class TestTags : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        AppSettings::resetToDefaults();
    }

    void cleanupTestCase() {
        AppSettings::resetToDefaults();
    }

    void autoTagWorkItemRules() {
        const QDate today(2026, 6, 15);
        AutoTagConfig cfg;

        // 1. Overdue (past due date on open item)
        {
            WorkItem w;
            w.status = QStringLiteral("InProgress");
            w.owner = QStringLiteral("alice");
            w.dueDate = QStringLiteral("2026-06-10");
            w.updatedAt = QStringLiteral("2026-06-14T10:00:00Z");
            const auto badges = AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today);
            QVERIFY(hasBadgeId(badges, "overdue"));
            QVERIFY(!hasBadgeId(badges, "due_soon"));
            const auto* b = findBadge(badges, "overdue");
            QVERIFY(b != nullptr);
            QVERIFY(b->isAuto);
            QCOMPARE(b->label, QStringLiteral("Overdue"));
            QCOMPARE(b->category, QStringLiteral("danger"));
        }

        // 2. Due Soon (within dueSoonDays, including due today & exact boundary, excluding beyond)
        {
            WorkItem w;
            w.status = QStringLiteral("Open");
            w.owner = QStringLiteral("alice");
            w.updatedAt = QStringLiteral("2026-06-14");

            w.dueDate = QStringLiteral("2026-06-15"); // 0 days left
            auto b0 = AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today);
            QVERIFY(hasBadgeId(b0, "due_soon"));
            QVERIFY(!hasBadgeId(b0, "overdue"));

            w.dueDate = QStringLiteral("2026-06-18"); // 3 days left == cfg.dueSoonDays (3)
            auto b3 = AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today);
            QVERIFY(hasBadgeId(b3, "due_soon"));

            w.dueDate = QStringLiteral("2026-06-19"); // 4 days left > 3
            auto b4 = AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today);
            QVERIFY(!hasBadgeId(b4, "due_soon"));
        }

        // 3. Blocked
        {
            WorkItem w;
            w.status = QStringLiteral("Blocked");
            w.owner = QStringLiteral("alice");
            w.updatedAt = QStringLiteral("2026-06-15");
            const auto badges = AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today);
            QVERIFY(hasBadgeId(badges, "blocked"));
            QCOMPARE(findBadge(badges, "blocked")->label, QStringLiteral("Blocked"));
        }

        // 4. High Risk (Critical priority or Critical/Blocker severity)
        {
            WorkItem wPrio;
            wPrio.status = QStringLiteral("Open");
            wPrio.owner = QStringLiteral("alice");
            wPrio.priority = QStringLiteral("P1-Critical");
            wPrio.updatedAt = QStringLiteral("2026-06-15");
            QVERIFY(hasBadgeId(AutoTagEngine::evaluateWorkItem(wPrio, cfg, true, false, today), "high_risk"));

            WorkItem wSev;
            wSev.status = QStringLiteral("Open");
            wSev.owner = QStringLiteral("alice");
            wSev.priority = QStringLiteral("Medium");
            wSev.severity = QStringLiteral("Blocker");
            wSev.updatedAt = QStringLiteral("2026-06-15");
            QVERIFY(hasBadgeId(AutoTagEngine::evaluateWorkItem(wSev, cfg, true, false, today), "high_risk"));
        }

        // 5. Suspect Link
        {
            WorkItem w;
            w.status = QStringLiteral("Open");
            w.owner = QStringLiteral("alice");
            w.updatedAt = QStringLiteral("2026-06-15");
            const auto badges = AutoTagEngine::evaluateWorkItem(w, cfg, true, true, today);
            QVERIFY(hasBadgeId(badges, "suspect_link"));
            QCOMPARE(findBadge(badges, "suspect_link")->label, QStringLiteral("Suspect Link"));
        }

        // 6. Unassigned
        {
            WorkItem w;
            w.status = QStringLiteral("Open");
            w.owner = QStringLiteral("   ");
            w.updatedAt = QStringLiteral("2026-06-15");
            const auto badges = AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today);
            QVERIFY(hasBadgeId(badges, "unassigned"));
            QCOMPARE(findBadge(badges, "unassigned")->label, QStringLiteral("Unassigned"));
        }

        // 7. Stale (updatedAt older than or equal to staleDays, and fallback to createdAt)
        {
            WorkItem w;
            w.status = QStringLiteral("Open");
            w.owner = QStringLiteral("alice");
            w.updatedAt = QStringLiteral("2026-06-01T08:00:00Z"); // 14 days old == staleDays
            QVERIFY(hasBadgeId(AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today), "stale"));

            w.updatedAt = QStringLiteral("2026-06-02T08:00:00Z"); // 13 days old < 14
            QVERIFY(!hasBadgeId(AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today), "stale"));

            w.updatedAt.clear();
            w.createdAt = QStringLiteral("2026-05-20");
            QVERIFY(hasBadgeId(AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today), "stale"));
        }

        // 8. Terminal statuses do NOT trigger Overdue / Due Soon / Unassigned / Stale / High Risk
        const QStringList terminalStatuses = {
            QStringLiteral("Closed"),
            QStringLiteral("Resolved"),
            QStringLiteral("Verified"),
            QStringLiteral("Deferred")
        };
        for (const QString& st : terminalStatuses) {
            WorkItem w;
            w.status = st;
            w.priority = QStringLiteral("Critical");
            w.severity = QStringLiteral("Critical");
            w.dueDate = QStringLiteral("2026-06-01");
            w.owner.clear();
            w.updatedAt = QStringLiteral("2026-01-01");
            const auto badges = AutoTagEngine::evaluateWorkItem(w, cfg, true, false, today);
            QVERIFY2(!hasBadgeId(badges, "overdue"), qPrintable(st));
            QVERIFY2(!hasBadgeId(badges, "due_soon"), qPrintable(st));
            QVERIFY2(!hasBadgeId(badges, "unassigned"), qPrintable(st));
            QVERIFY2(!hasBadgeId(badges, "stale"), qPrintable(st));
            QVERIFY2(!hasBadgeId(badges, "high_risk"), qPrintable(st));

            WorkItem wSoon = w;
            wSoon.dueDate = QStringLiteral("2026-06-16");
            const auto badgesSoon = AutoTagEngine::evaluateWorkItem(wSoon, cfg, true, false, today);
            QVERIFY2(!hasBadgeId(badgesSoon, "due_soon"), qPrintable(st));
        }
    }

    void autoTagConfigToggles() {
        const QDate today(2026, 6, 15);

        // WorkItem triggering overdue, blocked, high_risk, suspect_link, unassigned, stale
        WorkItem wOverdue;
        wOverdue.status = QStringLiteral("Blocked");
        wOverdue.priority = QStringLiteral("Critical");
        wOverdue.dueDate = QStringLiteral("2026-06-10");
        wOverdue.owner.clear();
        wOverdue.updatedAt = QStringLiteral("2026-05-01");

        // WorkItem triggering due_soon
        WorkItem wSoon;
        wSoon.status = QStringLiteral("Open");
        wSoon.dueDate = QStringLiteral("2026-06-17");
        wSoon.owner = QStringLiteral("bob");
        wSoon.updatedAt = QStringLiteral("2026-06-15");

        // Requirement triggering untraced
        Requirement req;
        req.status = QStringLiteral("Approved");

        // 1. cfg.enabled = false -> 0 auto-tags & empty allAutoTagLabels
        {
            AutoTagConfig off;
            off.enabled = false;
            QCOMPARE(AutoTagEngine::evaluateWorkItem(wOverdue, off, true, true, today).size(), 0);
            QCOMPARE(AutoTagEngine::evaluateWorkItem(wSoon, off, true, false, today).size(), 0);
            QCOMPARE(AutoTagEngine::evaluateRequirement(req, off, false, true, today).size(), 0);
            QVERIFY(AutoTagEngine::allAutoTagLabels(off).isEmpty());
        }

        // 2. All enabled -> all 8 labels returned
        {
            AutoTagConfig allOn;
            const QStringList labels = AutoTagEngine::allAutoTagLabels(allOn);
            QCOMPARE(labels.size(), 8);
            QVERIFY(labels.contains(QStringLiteral("Overdue")));
            QVERIFY(labels.contains(QStringLiteral("Due Soon")));
            QVERIFY(labels.contains(QStringLiteral("Blocked")));
            QVERIFY(labels.contains(QStringLiteral("High Risk")));
            QVERIFY(labels.contains(QStringLiteral("Suspect Link")));
            QVERIFY(labels.contains(QStringLiteral("Untraced")));
            QVERIFY(labels.contains(QStringLiteral("Unassigned")));
            QVERIFY(labels.contains(QStringLiteral("Stale")));
        }

        // 3. Disabling each individual flag suppresses ONLY that auto-tag
        {
            AutoTagConfig cfg;
            cfg.overdue = false;
            const auto b = AutoTagEngine::evaluateWorkItem(wOverdue, cfg, true, true, today);
            QVERIFY(!hasBadgeId(b, "overdue"));
            QVERIFY(hasBadgeId(b, "blocked"));
            QVERIFY(hasBadgeId(b, "high_risk"));
            QVERIFY(hasBadgeId(b, "suspect_link"));
            QVERIFY(hasBadgeId(b, "unassigned"));
            QVERIFY(hasBadgeId(b, "stale"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("Overdue")));
            QCOMPARE(AutoTagEngine::allAutoTagLabels(cfg).size(), 7);
        }
        {
            AutoTagConfig cfg;
            cfg.dueSoon = false;
            const auto b = AutoTagEngine::evaluateWorkItem(wSoon, cfg, true, false, today);
            QVERIFY(!hasBadgeId(b, "due_soon"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("Due Soon")));
            QCOMPARE(AutoTagEngine::allAutoTagLabels(cfg).size(), 7);
        }
        {
            AutoTagConfig cfg;
            cfg.blocked = false;
            const auto b = AutoTagEngine::evaluateWorkItem(wOverdue, cfg, true, true, today);
            QVERIFY(hasBadgeId(b, "overdue"));
            QVERIFY(!hasBadgeId(b, "blocked"));
            QVERIFY(hasBadgeId(b, "high_risk"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("Blocked")));
        }
        {
            AutoTagConfig cfg;
            cfg.highRisk = false;
            const auto b = AutoTagEngine::evaluateWorkItem(wOverdue, cfg, true, true, today);
            QVERIFY(hasBadgeId(b, "overdue"));
            QVERIFY(hasBadgeId(b, "blocked"));
            QVERIFY(!hasBadgeId(b, "high_risk"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("High Risk")));
        }
        {
            AutoTagConfig cfg;
            cfg.suspectLink = false;
            const auto b = AutoTagEngine::evaluateWorkItem(wOverdue, cfg, true, true, today);
            QVERIFY(hasBadgeId(b, "overdue"));
            QVERIFY(!hasBadgeId(b, "suspect_link"));
            QVERIFY(hasBadgeId(b, "unassigned"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("Suspect Link")));
        }
        {
            AutoTagConfig cfg;
            cfg.unassigned = false;
            const auto b = AutoTagEngine::evaluateWorkItem(wOverdue, cfg, true, true, today);
            QVERIFY(hasBadgeId(b, "overdue"));
            QVERIFY(!hasBadgeId(b, "unassigned"));
            QVERIFY(hasBadgeId(b, "stale"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("Unassigned")));
        }
        {
            AutoTagConfig cfg;
            cfg.stale = false;
            const auto b = AutoTagEngine::evaluateWorkItem(wOverdue, cfg, true, true, today);
            QVERIFY(hasBadgeId(b, "overdue"));
            QVERIFY(hasBadgeId(b, "unassigned"));
            QVERIFY(!hasBadgeId(b, "stale"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("Stale")));
        }
        {
            AutoTagConfig cfg;
            cfg.untraced = false;
            const auto b = AutoTagEngine::evaluateRequirement(req, cfg, false, true, today);
            QVERIFY(!hasBadgeId(b, "untraced"));
            QVERIFY(hasBadgeId(b, "suspect_link"));
            QVERIFY(!AutoTagEngine::allAutoTagLabels(cfg).contains(QStringLiteral("Untraced")));
        }
    }

    void autoTagRequirementTestFmeaMilestone() {
        const QDate today(2026, 6, 15);
        AutoTagConfig cfg;

        // 1. Requirement: High Risk, Untraced, Suspect Link, Stale, skipping Headings
        {
            Requirement r;
            r.status = QStringLiteral("Draft");
            r.safetyLevel = QStringLiteral("ASIL-D");
            r.updatedAt = QStringLiteral("2026-05-01");
            const auto badges = AutoTagEngine::evaluateRequirement(r, cfg, false, true, today);
            QVERIFY(hasBadgeId(badges, "high_risk"));
            QVERIFY(hasBadgeId(badges, "untraced"));
            QVERIFY(hasBadgeId(badges, "suspect_link"));
            QVERIFY(hasBadgeId(badges, "stale"));

            // Approved requirement is not stale, and having a link clears untraced
            r.status = QStringLiteral("Approved");
            const auto bLinked = AutoTagEngine::evaluateRequirement(r, cfg, true, false, today);
            QVERIFY(hasBadgeId(bLinked, "high_risk"));
            QVERIFY(!hasBadgeId(bLinked, "untraced"));
            QVERIFY(!hasBadgeId(bLinked, "stale"));

            // Heading skips High Risk, Untraced, and Stale
            Requirement hd;
            hd.itemKind = QStringLiteral("Heading");
            hd.status = QStringLiteral("Draft");
            hd.safetyLevel = QStringLiteral("ASIL-D");
            hd.priority = QStringLiteral("Critical");
            hd.updatedAt = QStringLiteral("2026-05-01");
            const auto bHeading = AutoTagEngine::evaluateRequirement(hd, cfg, false, false, today);
            QVERIFY(!hasBadgeId(bHeading, "high_risk"));
            QVERIFY(!hasBadgeId(bHeading, "untraced"));
            QVERIFY(!hasBadgeId(bHeading, "stale"));
        }

        // 2. TestCase: Untraced, Suspect Link, Stale
        {
            TestCase tc;
            tc.status = QStringLiteral("Draft");
            tc.updatedAt = QStringLiteral("2026-05-01");
            const auto badges = AutoTagEngine::evaluateTestCase(tc, cfg, false, true, today);
            QVERIFY(hasBadgeId(badges, "untraced"));
            QVERIFY(hasBadgeId(badges, "suspect_link"));
            QVERIFY(hasBadgeId(badges, "stale"));

            tc.status = QStringLiteral("Deprecated");
            const auto bDep = AutoTagEngine::evaluateTestCase(tc, cfg, false, false, today);
            QVERIFY(!hasBadgeId(bDep, "untraced"));
            QVERIFY(!hasBadgeId(bDep, "stale"));
        }

        // 3. FmeaItem: High Risk AP/RPN, Suspect Link, Stale (overdue/due_soon/unassigned live on FmeaMitigation)
        {
            FmeaItem fOpen;
            fOpen.riskStatus = QStringLiteral("Open");
            fOpen.severity = 9;
            fOpen.occurrence = 5;
            fOpen.detection = 4; // RPN = 180 & AP = High
            fOpen.updatedAt = QStringLiteral("2026-05-01"); // stale (> 14 days before 2026-06-15)
            const auto bOpen = AutoTagEngine::evaluateFmeaItem(fOpen, cfg, false, true, today);
            QVERIFY(hasBadgeId(bOpen, "high_risk"));
            QVERIFY(hasBadgeId(bOpen, "suspect_link"));
            QVERIFY(hasBadgeId(bOpen, "stale"));
            QVERIFY(!hasBadgeId(bOpen, "overdue"));
            QVERIFY(!hasBadgeId(bOpen, "due_soon"));
            QVERIFY(!hasBadgeId(bOpen, "unassigned"));

            FmeaItem fMitigating;
            fMitigating.riskStatus = QStringLiteral("Mitigating");
            fMitigating.severity = 2;
            fMitigating.occurrence = 2;
            fMitigating.detection = 2; // RPN = 8, AP = Low
            fMitigating.updatedAt = QStringLiteral("2026-06-15");
            const auto bLow = AutoTagEngine::evaluateFmeaItem(fMitigating, cfg, true, false, today);
            QVERIFY(!hasBadgeId(bLow, "high_risk"));
            QVERIFY(!hasBadgeId(bLow, "stale"));
            QVERIFY(!hasBadgeId(bLow, "suspect_link"));

            fOpen.riskStatus = QStringLiteral("Mitigated");
            const auto bMit = AutoTagEngine::evaluateFmeaItem(fOpen, cfg, true, false, today);
            QVERIFY(!hasBadgeId(bMit, "high_risk"));
            QVERIFY(!hasBadgeId(bMit, "stale"));

            fOpen.riskStatus = QStringLiteral("Accepted");
            const auto bAcc = AutoTagEngine::evaluateFmeaItem(fOpen, cfg, true, false, today);
            QVERIFY(!hasBadgeId(bAcc, "high_risk"));
            QVERIFY(!hasBadgeId(bAcc, "stale"));
        }

        // 3b. FmeaMitigation: Overdue, Due Soon, Unassigned, Untraced, Suspect Link, Stale & closed suppression
        {
            FmeaMitigation mOver;
            mOver.status = QStringLiteral("Open");
            mOver.targetDate = QStringLiteral("2026-06-10"); // overdue relative to 2026-06-15
            mOver.owner.clear();
            mOver.updatedAt = QStringLiteral("2026-05-01"); // stale
            const auto bOver = AutoTagEngine::evaluateFmeaMitigation(mOver, cfg, false, true, today);
            QVERIFY(hasBadgeId(bOver, "overdue"));
            QVERIFY(!hasBadgeId(bOver, "due_soon"));
            QVERIFY(hasBadgeId(bOver, "unassigned"));
            QVERIFY(hasBadgeId(bOver, "untraced"));
            QVERIFY(hasBadgeId(bOver, "suspect_link"));
            QVERIFY(hasBadgeId(bOver, "stale"));

            FmeaMitigation mSoon;
            mSoon.status = QStringLiteral("InProgress");
            mSoon.targetDate = QStringLiteral("2026-06-17"); // within 3 days
            mSoon.owner = QStringLiteral("carol");
            mSoon.updatedAt = QStringLiteral("2026-06-15");
            const auto bSoon = AutoTagEngine::evaluateFmeaMitigation(mSoon, cfg, true, false, today);
            QVERIFY(hasBadgeId(bSoon, "due_soon"));
            QVERIFY(!hasBadgeId(bSoon, "overdue"));
            QVERIFY(!hasBadgeId(bSoon, "unassigned"));
            QVERIFY(!hasBadgeId(bSoon, "untraced"));
            QVERIFY(!hasBadgeId(bSoon, "suspect_link"));
            QVERIFY(!hasBadgeId(bSoon, "stale"));

            // Closed statuses (Completed, Verified, Rejected) suppress overdue, due_soon, unassigned, untraced, stale
            for (const QString& closedStatus : {QStringLiteral("Completed"), QStringLiteral("Verified"), QStringLiteral("Rejected")}) {
                FmeaMitigation mClosed = mOver;
                mClosed.status = closedStatus;
                const auto bClosed = AutoTagEngine::evaluateFmeaMitigation(mClosed, cfg, false, false, today);
                QVERIFY2(!hasBadgeId(bClosed, "overdue"), qPrintable(closedStatus));
                QVERIFY2(!hasBadgeId(bClosed, "due_soon"), qPrintable(closedStatus));
                QVERIFY2(!hasBadgeId(bClosed, "unassigned"), qPrintable(closedStatus));
                QVERIFY2(!hasBadgeId(bClosed, "untraced"), qPrintable(closedStatus));
                QVERIFY2(!hasBadgeId(bClosed, "stale"), qPrintable(closedStatus));

                // Suspect link still surfaces on closed mitigations if a linked artifact changed
                const auto bClosedSus = AutoTagEngine::evaluateFmeaMitigation(mClosed, cfg, true, true, today);
                QVERIFY2(hasBadgeId(bClosedSus, "suspect_link"), qPrintable(closedStatus));
            }
        }

        // 4. Milestone: Overdue/Missed, Due Soon, High Risk AtRisk, Unassigned
        {
            Milestone mOver;
            mOver.status = QStringLiteral("Missed");
            mOver.targetDate = QStringLiteral("2026-06-25"); // even with future date, Missed -> overdue
            mOver.owner.clear();
            const auto bMissed = AutoTagEngine::evaluateMilestone(mOver, cfg, today);
            QVERIFY(hasBadgeId(bMissed, "overdue"));
            QVERIFY(hasBadgeId(bMissed, "unassigned"));

            Milestone mSoon;
            mSoon.status = QStringLiteral("AtRisk");
            mSoon.targetDate = QStringLiteral("2026-06-17");
            mSoon.owner = QStringLiteral("dave");
            const auto bSoon = AutoTagEngine::evaluateMilestone(mSoon, cfg, today);
            QVERIFY(hasBadgeId(bSoon, "due_soon"));
            QVERIFY(hasBadgeId(bSoon, "high_risk"));
            QVERIFY(!hasBadgeId(bSoon, "unassigned"));

            Milestone mDone = mOver;
            mDone.status = QStringLiteral("Completed");
            QVERIFY(AutoTagEngine::evaluateMilestone(mDone, cfg, today).isEmpty());
        }
    }

    void mergeTagsAndFormatting() {
        QList<TagBadge> autoTags;
        TagBadge b1;
        b1.id = QStringLiteral("due_soon");
        b1.label = QStringLiteral("Due Soon");
        b1.isAuto = true;
        b1.category = QStringLiteral("warning");
        autoTags.append(b1);

        TagBadge b2;
        b2.id = QStringLiteral("high_risk");
        b2.label = QStringLiteral("High Risk");
        b2.isAuto = true;
        b2.category = QStringLiteral("risk");
        autoTags.append(b2);

        const QStringList manual = {
            QStringLiteral("  Safety  "),
            QStringLiteral("safety"),
            QStringLiteral(""),
            QStringLiteral("HV-600V"),
            QStringLiteral("hv-600v")
        };

        const QList<TagBadge> merged = AutoTagEngine::mergeTags(manual, autoTags);
        QCOMPARE(merged.size(), 4);
        QVERIFY(merged[0].isAuto);
        QVERIFY(merged[1].isAuto);
        QCOMPARE(merged[0].id, QStringLiteral("due_soon"));
        QCOMPARE(merged[1].id, QStringLiteral("high_risk"));
        QVERIFY(!merged[2].isAuto);
        QVERIFY(!merged[3].isAuto);
        QCOMPARE(merged[2].label, QStringLiteral("Safety"));
        QCOMPARE(merged[2].category, QStringLiteral("manual"));
        QCOMPARE(merged[3].label, QStringLiteral("HV-600V"));

        QCOMPARE(AutoTagEngine::toPlainText(merged),
                 QStringLiteral("Due Soon, High Risk, Safety, HV-600V"));

        const QString filterText = AutoTagEngine::toFilterText(merged);
        QVERIFY(filterText.contains(QStringLiteral("Due Soon")));
        QVERIFY(filterText.contains(QStringLiteral("due_soon")));
        QVERIFY(filterText.contains(QStringLiteral("due soon")));
        QVERIFY(filterText.contains(QStringLiteral("High Risk")));
        QVERIFY(filterText.contains(QStringLiteral("high_risk")));
        QVERIFY(filterText.contains(QStringLiteral("high risk")));
        QVERIFY(filterText.contains(QStringLiteral("Safety")));
        QVERIFY(filterText.contains(QStringLiteral("HV-600V")));
    }

    void yamlRoundTripFmeaAndMilestoneTags() {
        // 1. FmeaItem with tags & empty tags
        FmeaItem fm;
        fm.id = QStringLiteral("TAG-FM-001");
        fm.analysisId = QStringLiteral("TAG-FMEA-001");
        fm.itemComponent = QStringLiteral("HV Contactor");
        fm.failureMode = QStringLiteral("Welded contact");
        fm.tags = {QStringLiteral("HV"), QStringLiteral("Safety-Critical")};

        const QString fmYaml = YamlSerializer::toYaml(fm);
        QVERIFY(fmYaml.contains(QStringLiteral("tags:")));
        const auto fmParsed = YamlSerializer::fmeaItemFromYaml(fmYaml);
        QVERIFY(fmParsed.has_value());
        QCOMPARE(fmParsed->tags, fm.tags);
        QCOMPARE(YamlSerializer::toYaml(*fmParsed), fmYaml);

        FmeaItem fmEmpty = fm;
        fmEmpty.tags.clear();
        const QString fmEmptyYaml = YamlSerializer::toYaml(fmEmpty);
        QVERIFY(!fmEmptyYaml.contains(QStringLiteral("tags:")));
        const auto fmEmptyParsed = YamlSerializer::fmeaItemFromYaml(fmEmptyYaml);
        QVERIFY(fmEmptyParsed.has_value());
        QVERIFY(fmEmptyParsed->tags.isEmpty());

        // 2. FmeaMitigation with tags & empty tags
        FmeaMitigation mit;
        mit.id = QStringLiteral("TAG-MIT-001");
        mit.title = QStringLiteral("Install Contactor Weld Check");
        mit.recommendedAction = QStringLiteral("Measure bus voltage prior to pre-charge");
        mit.tags = {QStringLiteral("HV"), QStringLiteral("Safety-Action")};

        const QString mitYaml = YamlSerializer::toYaml(mit);
        QVERIFY(mitYaml.contains(QStringLiteral("tags:")));
        const auto mitParsed = YamlSerializer::fmeaMitigationFromYaml(mitYaml);
        QVERIFY(mitParsed.has_value());
        QCOMPARE(mitParsed->tags, mit.tags);
        QCOMPARE(YamlSerializer::toYaml(*mitParsed), mitYaml);

        FmeaMitigation mitEmpty = mit;
        mitEmpty.tags.clear();
        const QString mitEmptyYaml = YamlSerializer::toYaml(mitEmpty);
        QVERIFY(!mitEmptyYaml.contains(QStringLiteral("tags:")));
        const auto mitEmptyParsed = YamlSerializer::fmeaMitigationFromYaml(mitEmptyYaml);
        QVERIFY(mitEmptyParsed.has_value());
        QVERIFY(mitEmptyParsed->tags.isEmpty());

        // 3. Milestone with tags & empty tags
        Milestone ms;
        ms.id = QStringLiteral("MS-CDR-01");
        ms.title = QStringLiteral("Critical Design Review");
        ms.phaseId = QStringLiteral("PH-03");
        ms.gateCode = QStringLiteral("CDR");
        ms.targetDate = QStringLiteral("2026-08-01");
        ms.tags = {QStringLiteral("Gate"), QStringLiteral("Baseline-Target")};

        const QString msYaml = YamlSerializer::toYaml(ms);
        QVERIFY(msYaml.contains(QStringLiteral("tags:")));
        const auto msParsed = YamlSerializer::milestoneFromYaml(msYaml);
        QVERIFY(msParsed.has_value());
        QCOMPARE(msParsed->tags, ms.tags);
        QCOMPARE(YamlSerializer::toYaml(*msParsed), msYaml);

        Milestone msEmpty = ms;
        msEmpty.tags.clear();
        const QString msEmptyYaml = YamlSerializer::toYaml(msEmpty);
        QVERIFY(!msEmptyYaml.contains(QStringLiteral("tags:")));
        const auto msEmptyParsed = YamlSerializer::milestoneFromYaml(msEmptyYaml);
        QVERIFY(msEmptyParsed.has_value());
        QVERIFY(msEmptyParsed->tags.isEmpty());
    }

    void appSettingsAutoTagsPersistence() {
        AppSettings::resetToDefaults();

        // Check defaults
        const AutoTagConfig defCfg = AppSettings::autoTagConfig();
        QVERIFY(defCfg.enabled);
        QVERIFY(defCfg.overdue);
        QVERIFY(defCfg.dueSoon);
        QCOMPARE(defCfg.dueSoonDays, 3);
        QVERIFY(defCfg.blocked);
        QVERIFY(defCfg.highRisk);
        QVERIFY(defCfg.suspectLink);
        QVERIFY(defCfg.untraced);
        QVERIFY(defCfg.unassigned);
        QVERIFY(defCfg.stale);
        QCOMPARE(defCfg.staleDays, 14);

        // Mutate every setting & verify clamping
        AppSettings::setAutoTagsEnabled(false);
        AppSettings::setAutoTagOverdue(false);
        AppSettings::setAutoTagDueSoon(false);
        AppSettings::setAutoTagDueSoonDays(999); // clamped to 60
        AppSettings::setAutoTagBlocked(false);
        AppSettings::setAutoTagHighRisk(false);
        AppSettings::setAutoTagSuspectLink(false);
        AppSettings::setAutoTagUntraced(false);
        AppSettings::setAutoTagUnassigned(false);
        AppSettings::setAutoTagStale(false);
        AppSettings::setAutoTagStaleDays(0); // clamped to 1

        const AutoTagConfig modCfg = AppSettings::autoTagConfig();
        QVERIFY(!modCfg.enabled);
        QVERIFY(!modCfg.overdue);
        QVERIFY(!modCfg.dueSoon);
        QCOMPARE(modCfg.dueSoonDays, 60);
        QVERIFY(!modCfg.blocked);
        QVERIFY(!modCfg.highRisk);
        QVERIFY(!modCfg.suspectLink);
        QVERIFY(!modCfg.untraced);
        QVERIFY(!modCfg.unassigned);
        QVERIFY(!modCfg.stale);
        QCOMPARE(modCfg.staleDays, 1);

        // Reset restores defaults
        AppSettings::resetToDefaults();
        const AutoTagConfig resetCfg = AppSettings::autoTagConfig();
        QVERIFY(resetCfg.enabled);
        QVERIFY(resetCfg.overdue);
        QVERIFY(resetCfg.dueSoon);
        QCOMPARE(resetCfg.dueSoonDays, 3);
        QVERIFY(resetCfg.blocked);
        QVERIFY(resetCfg.highRisk);
        QVERIFY(resetCfg.suspectLink);
        QVERIFY(resetCfg.untraced);
        QVERIFY(resetCfg.unassigned);
        QVERIFY(resetCfg.stale);
        QCOMPARE(resetCfg.staleDays, 14);
    }

    void tagEditorWidgetInteraction() {
        TagEditorWidget editor;
        editor.show();
        QApplication::processEvents();

        QSignalSpy spy(&editor, &TagEditorWidget::tagsChanged);
        auto* lineEdit = editor.findChild<QLineEdit*>();
        auto* emptyLbl = editor.findChild<QLabel*>();
        QVERIFY(lineEdit != nullptr);
        QVERIFY(emptyLbl != nullptr);

        // setManualTags deduplicates case-insensitively and doesn't emit tagsChanged
        editor.setManualTags({QStringLiteral("Safety"), QStringLiteral("safety"), QStringLiteral("  HV  "), QStringLiteral("")});
        QCOMPARE(editor.manualTags(), QStringList({QStringLiteral("Safety"), QStringLiteral("HV")}));
        QCOMPARE(spy.count(), 0);

        // Add tag via QLineEdit + Return
        QTest::keyClicks(lineEdit, QStringLiteral("CAN-Bus"));
        QTest::keyClick(lineEdit, Qt::Key_Return);
        QCOMPARE(editor.manualTags(), QStringList({QStringLiteral("Safety"), QStringLiteral("HV"), QStringLiteral("CAN-Bus")}));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.last().first().toStringList(), editor.manualTags());
        QVERIFY(lineEdit->text().isEmpty());

        // Case-insensitive duplicate via Return is ignored
        QTest::keyClicks(lineEdit, QStringLiteral("can-bus"));
        QTest::keyClick(lineEdit, Qt::Key_Return);
        QCOMPARE(editor.manualTags().size(), 3);
        QCOMPARE(spy.count(), 1);

        // Comma-separated input via keyClicks
        QTest::keyClicks(lineEdit, QStringLiteral("Thermal, EMC, "));
        QCOMPARE(editor.manualTags(), QStringList({
            QStringLiteral("Safety"), QStringLiteral("HV"), QStringLiteral("CAN-Bus"),
            QStringLiteral("Thermal"), QStringLiteral("EMC")
        }));
        QCOMPARE(spy.count(), 3); // Thermal + EMC

        // commitPendingInput handles remaining comma-separated pending text
        lineEdit->setText(QStringLiteral("BMS, safety, HIL"));
        editor.commitPendingInput();
        QCOMPARE(editor.manualTags(), QStringList({
            QStringLiteral("Safety"), QStringLiteral("HV"), QStringLiteral("CAN-Bus"),
            QStringLiteral("Thermal"), QStringLiteral("EMC"), QStringLiteral("BMS"), QStringLiteral("HIL")
        }));
        QVERIFY(lineEdit->text().isEmpty());

        // Remove button on manual chip works
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto chipRemoveButtons = [&]() {
            QList<QToolButton*> out;
            for (auto* tb : editor.findChildren<QToolButton*>()) {
                if (tb->text() == QStringLiteral("×")) out.append(tb);
            }
            return out;
        };
        const auto rmButtons = chipRemoveButtons();
        QCOMPARE(rmButtons.size(), 7);
        rmButtons.first()->click();
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(editor.manualTags().size(), 6);

        // setReadOnly(true) hides lineEdit, hides remove buttons, blocks edits
        editor.setReadOnly(true);
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(editor.isReadOnly());
        QVERIFY(lineEdit->isHidden());
        QVERIFY(chipRemoveButtons().isEmpty());
        lineEdit->setText(QStringLiteral("ShouldNotAdd"));
        editor.commitPendingInput();
        QCOMPARE(editor.manualTags().size(), 6);

        // Clearing tags in read-only mode reveals "No tags" label
        editor.setManualTags({});
        editor.setAutoTags({});
        QApplication::processEvents();
        QVERIFY(!emptyLbl->isHidden());
    }

    void customFilterBarNonBlockingSuggestions() {
        AppSettings::resetToDefaults();
        AppSettings::setFloatingFilters(false);

        QWidget host;
        auto* lay = new QVBoxLayout(&host);
        auto* bar = new CustomFilterBar(
            QStringLiteral("test_tags_filter"),
            {
                {QStringLiteral("tags"),        QStringLiteral("Tags"),         FilterFieldDef::Kind::Text,   {}},
                {QStringLiteral("id"),          QStringLiteral("ID"),           FilterFieldDef::Kind::Text,   {}},
                {QStringLiteral("owner"),       QStringLiteral("Owner"),        FilterFieldDef::Kind::Text,   {}},
                {QStringLiteral("storyPoints"), QStringLiteral("Story Points"), FilterFieldDef::Kind::Number, {}},
                {QStringLiteral("title"),       QStringLiteral("Title"),        FilterFieldDef::Kind::Text,   {}}
            },
            {},
            &host);
        lay->addWidget(bar->viewCombo());
        lay->addWidget(bar->toggleButton());
        lay->addWidget(bar);

        QStringList manyTags = {
            QStringLiteral("Overdue"), QStringLiteral("  High Risk  "), QStringLiteral("high risk"),
            QStringLiteral("Safety"), QStringLiteral("")
        };
        for (int i = 1; i <= 25; ++i) {
            manyTags.append(QStringLiteral("Tag-%1").arg(i, 2, 10, QLatin1Char('0')));
        }
        QMap<QString, QStringList> suggestionsByField;
        suggestionsByField.insert(QStringLiteral("tags"), manyTags);
        suggestionsByField.insert(QStringLiteral("id"), {QStringLiteral("WI-002"), QStringLiteral("WI-001"), QStringLiteral("wi-001")});
        suggestionsByField.insert(QStringLiteral("owner"), {QStringLiteral("bob"), QStringLiteral("Alice")});
        suggestionsByField.insert(QStringLiteral("storyPoints"), {QStringLiteral("8"), QStringLiteral("3"), QStringLiteral("5")});
        bar->setAllFieldSuggestions(suggestionsByField);

        host.show();
        bar->toggleButton()->setChecked(true);
        QApplication::processEvents();

        // Click "+ Add Filter" button
        QPushButton* addBtn = nullptr;
        for (auto* pb : bar->findChildren<QPushButton*>()) {
            if (pb->text().contains(QStringLiteral("Add Filter"))) {
                addBtn = pb;
                break;
            }
        }
        QVERIFY(addBtn != nullptr);
        addBtn->click();
        QApplication::processEvents();

        // First field is "tags" -> QCompleter attached, scrollable popup configured, & dropdown button visible
        auto* valueEdit = bar->findChild<QLineEdit*>();
        QVERIFY(valueEdit != nullptr);
        QVERIFY(valueEdit->completer() != nullptr);
        QCOMPARE(valueEdit->completer()->completionMode(), QCompleter::PopupCompletion);
        QCOMPARE(valueEdit->completer()->maxVisibleItems(), 10);
        QVERIFY(valueEdit->completer()->popup() != nullptr);
        QCOMPARE(valueEdit->completer()->popup()->verticalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
        QCOMPARE(valueEdit->completer()->popup()->horizontalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
        if (auto* lv = qobject_cast<QListView*>(valueEdit->completer()->popup())) {
            QVERIFY(lv->uniformItemSizes());
        }
        auto* model = qobject_cast<QStringListModel*>(valueEdit->completer()->model());
        QVERIFY(model != nullptr);
        QCOMPARE(model->stringList().size(), 28); // 3 unique initial + 25 generated
        QVERIFY(model->stringList().contains(QStringLiteral("High Risk")));
        QVERIFY(model->stringList().contains(QStringLiteral("Tag-25")));

        QToolButton* dropBtn = nullptr;
        for (auto* tb : bar->findChildren<QToolButton*>()) {
            if (tb->text() == QStringLiteral("\u25BE")) {
                dropBtn = tb;
                break;
            }
        }
        QVERIFY(dropBtn != nullptr);
        QVERIFY(dropBtn->isVisible());

        // Clicking valueDropBtn opens the scrollable popup and toggles it closed on second click
        dropBtn->click();
        QApplication::processEvents();
        QVERIFY(valueEdit->completer()->popup()->isVisible());
        dropBtn->click();
        QApplication::processEvents();
        QVERIFY(!valueEdit->completer()->popup()->isVisible());

        // Arbitrary free-text input is NOT blocked even when popup was opened and filters via matches()
        dropBtn->click();
        QApplication::processEvents();
        valueEdit->setText(QStringLiteral("custom-free-tag"));
        QApplication::processEvents();
        QCOMPARE(valueEdit->text(), QStringLiteral("custom-free-tag"));
        QVERIFY(bar->hasActiveFilters());

        QVERIFY(bar->matches([](const QString& key) {
            return key == QLatin1String("tags")
                ? QStringLiteral("Overdue, custom-free-tag")
                : QString();
        }));
        QVERIFY(!bar->matches([](const QString& key) {
            return key == QLatin1String("tags")
                ? QStringLiteral("Overdue, Safety")
                : QString();
        }));

        auto combos = bar->findChildren<QComboBox*>();
        QComboBox* fieldCombo = nullptr;
        for (auto* cb : combos) {
            if (cb->findData(QStringLiteral("tags")) >= 0 && cb->findData(QStringLiteral("title")) >= 0) {
                fieldCombo = cb;
                break;
            }
        }
        QVERIFY(fieldCombo != nullptr);

        // Switching to "id" updates model (normalized & sorted) and keeps dropdown visible
        fieldCombo->setCurrentIndex(fieldCombo->findData(QStringLiteral("id")));
        QApplication::processEvents();
        QVERIFY(dropBtn->isVisible());
        QVERIFY(valueEdit->completer() != nullptr);
        QCOMPARE(model->stringList(), QStringList({QStringLiteral("WI-001"), QStringLiteral("WI-002")}));

        // Switching to "owner" updates model (case-insensitive sort) and keeps dropdown visible
        fieldCombo->setCurrentIndex(fieldCombo->findData(QStringLiteral("owner")));
        QApplication::processEvents();
        QVERIFY(dropBtn->isVisible());
        QVERIFY(valueEdit->completer() != nullptr);
        QCOMPARE(model->stringList(), QStringList({QStringLiteral("Alice"), QStringLiteral("bob")}));

        // Switching to "storyPoints" (Kind::Number) updates model and keeps dropdown visible
        fieldCombo->setCurrentIndex(fieldCombo->findData(QStringLiteral("storyPoints")));
        QApplication::processEvents();
        QVERIFY(dropBtn->isVisible());
        QVERIFY(valueEdit->completer() != nullptr);
        QCOMPARE(model->stringList(), QStringList({QStringLiteral("3"), QStringLiteral("5"), QStringLiteral("8")}));

        // Switching to "title" (no suggestions) hides dropdown & detaches completer
        fieldCombo->setCurrentIndex(fieldCombo->findData(QStringLiteral("title")));
        QApplication::processEvents();
        QVERIFY(!dropBtn->isVisible());
        QVERIFY(valueEdit->completer() == nullptr);

        // Switching back to "tags" restores completer & dropdown and matches suggested value
        fieldCombo->setCurrentIndex(fieldCombo->findData(QStringLiteral("tags")));
        QApplication::processEvents();
        QVERIFY(dropBtn->isVisible());
        QVERIFY(valueEdit->completer() != nullptr);
        QCOMPARE(model->stringList().size(), 28);

        valueEdit->setText(QStringLiteral("High Risk"));
        QApplication::processEvents();
        QVERIFY(bar->matches([](const QString& key) {
            return key == QLatin1String("tags")
                ? QStringLiteral("High Risk, high_risk, high risk")
                : QString();
        }));

        AppSettings::resetToDefaults();
    }

    void tagRendererLayoutModes() {
        auto makeBadge = [](const QString& id, const QString& label, bool isAuto, const QString& cat) {
            TagBadge b;
            b.id = id;
            b.label = label;
            b.isAuto = isAuto;
            b.category = cat;
            b.tooltip = label + QStringLiteral(" tip");
            return b;
        };

        const QList<TagBadge> badges = {
            makeBadge(QStringLiteral("overdue"), QStringLiteral("Overdue"), true, QStringLiteral("danger")),
            makeBadge(QStringLiteral("blocked"), QStringLiteral("Blocked"), true, QStringLiteral("blocked")),
            makeBadge(QStringLiteral("safety"), QStringLiteral("Safety-Critical"), false, QStringLiteral("manual")),
            makeBadge(QStringLiteral("hv"), QStringLiteral("High-Voltage-600V"), false, QStringLiteral("manual")),
            makeBadge(QStringLiteral("hil"), QStringLiteral("HIL-Verified"), false, QStringLiteral("manual"))
        };

        const QFont baseFont = QApplication::font();
        const QFont cFont = TagRenderer::chipFont(baseFont);
        const int chipH = TagRenderer::chipHeight(baseFont);

        // 1. Single-row fits all when wide enough
        {
            const QSize single = TagRenderer::measureSingleRow(badges, baseFont);
            QVERIFY(single.width() > 0);
            QVERIFY(single.height() >= chipH + 4);

            TagRenderer::LayoutOptions opts;
            opts.maxRows = 1;
            opts.marginX = 4;
            opts.centerVertically = true;
            const auto res = TagRenderer::layoutBadges(
                badges, QRect(0, 0, single.width() + 20, 28), baseFont, opts);
            QCOMPARE(res.hiddenCount, 0);
            QCOMPARE(res.chips.size(), badges.size());
            for (const auto& c : res.chips) {
                QVERIFY(!c.isOverflow);
                QCOMPARE(c.rect.height(), chipH);
                QCOMPARE(c.rect.top(), (28 - chipH) / 2);
            }
        }

        // 2. Single-row overflow with +N chip when moderately constrained
        {
            const int twoChipsW = 4 + TagRenderer::chipWidth(badges[0], cFont)
                                + 4 + TagRenderer::chipWidth(badges[1], cFont)
                                + 4 + TagRenderer::overflowChipWidth(3, cFont) + 4;
            TagRenderer::LayoutOptions opts;
            opts.maxRows = 1;
            opts.marginX = 4;
            const auto res = TagRenderer::layoutBadges(
                badges, QRect(0, 0, twoChipsW + 2, 24), baseFont, opts);
            QCOMPARE(res.hiddenCount, 3);
            QCOMPARE(res.chips.size(), 3);
            QVERIFY(!res.chips[0].isOverflow);
            QVERIFY(!res.chips[1].isOverflow);
            QVERIFY(res.chips[2].isOverflow);
            QCOMPARE(res.chips[2].overflowCount, 3);
            QCOMPARE(res.chips[2].text, QStringLiteral("+3"));
        }

        // 3. Single-row first-chip elision + +N overflow when first chip alone + overflow exceeds width
        {
            const int narrowW = TagRenderer::chipWidth(badges[0], cFont) + 12;
            TagRenderer::LayoutOptions opts;
            opts.maxRows = 1;
            opts.marginX = 4;
            const auto res = TagRenderer::layoutBadges(
                badges, QRect(0, 0, narrowW, 24), baseFont, opts);
            QCOMPARE(res.hiddenCount, 4);
            QCOMPARE(res.chips.size(), 2);
            QVERIFY(!res.chips[0].isOverflow);
            QVERIFY(res.chips[0].text.length() < badges[0].label.length()
                    || res.chips[0].text.contains(QChar(0x2026)));
            QVERIFY(res.chips[1].isOverflow);
            QCOMPARE(res.chips[1].overflowCount, 4);
            QCOMPARE(res.chips[1].text, QStringLiteral("+4"));
        }

        // 4. 2-row Kanban mode with +N overflow
        {
            TagRenderer::LayoutOptions opts;
            opts.maxRows = 2;
            opts.marginX = 0;
            opts.marginY = 0;
            opts.hGap = 4;
            opts.vGap = 3;
            opts.centerVertically = false;

            const int w0 = TagRenderer::chipWidth(badges[0], cFont);
            const int w1 = TagRenderer::chipWidth(badges[1], cFont);
            // Force wrap after 2nd badge onto row 1, and overflow before 4th/5th badges
            const int kanbanW = w0 + 4 + w1 + 8;
            const auto res = TagRenderer::layoutBadges(
                badges, QRect(0, 0, kanbanW, 1000), baseFont, opts);
            QVERIFY(res.hiddenCount > 0);
            QVERIFY(!res.chips.isEmpty());
            QVERIFY(res.chips.last().isOverflow);
            QCOMPARE(res.chips.last().overflowCount, res.hiddenCount);
            QCOMPARE(res.totalHeight, 2 * chipH + 3);

            QSet<int> rowYs;
            for (const auto& c : res.chips) {
                rowYs.insert(c.rect.top());
                QVERIFY(c.rect.right() < kanbanW);
            }
            QCOMPARE(rowYs.size(), 2);
            QVERIFY(rowYs.contains(0));
            QVERIFY(rowYs.contains(chipH + 3));
        }

        // 5. Unlimited wrapping mode (maxRows = 0): no overflow, elides wide single chip
        {
            TagRenderer::LayoutOptions opts;
            opts.maxRows = 0;
            opts.marginX = 0;
            opts.marginY = 0;
            opts.hGap = 4;
            opts.vGap = 4;
            opts.centerVertically = false;

            const int wrapW = 140;
            const auto res = TagRenderer::layoutBadges(
                badges, QRect(0, 0, wrapW, 0), baseFont, opts);
            QCOMPARE(res.hiddenCount, 0);
            QCOMPARE(res.chips.size(), badges.size());
            for (const auto& c : res.chips) {
                QVERIFY(!c.isOverflow);
                QVERIFY(c.rect.right() < wrapW);
            }
            QVERIFY(res.totalHeight >= 2 * chipH + 4);

            const QList<TagBadge> superWide = {
                makeBadge(QStringLiteral("wide"),
                          QStringLiteral("Extremely-Long-Single-Tag-Exceeding-Width"),
                          false,
                          QStringLiteral("manual"))
            };
            const auto elidedRes = TagRenderer::layoutBadges(
                superWide, QRect(0, 0, 90, 0), baseFont, opts);
            QCOMPARE(elidedRes.hiddenCount, 0);
            QCOMPARE(elidedRes.chips.size(), 1);
            QCOMPARE(elidedRes.chips[0].rect.width(), 90);
            QVERIFY(elidedRes.chips[0].text != superWide[0].label);
        }
    }

    void tagRendererOffscreenPainting() {
        TagBadge autoBadge;
        autoBadge.id = QStringLiteral("overdue");
        autoBadge.label = QStringLiteral("Overdue");
        autoBadge.isAuto = true;
        autoBadge.category = QStringLiteral("danger");
        autoBadge.tooltip = QStringLiteral("Past due date");

        TagBadge manualBadge;
        manualBadge.id = QStringLiteral("Safety");
        manualBadge.label = QStringLiteral("Safety");
        manualBadge.isAuto = false;
        manualBadge.category = QStringLiteral("manual");

        TagBadge extraBadge;
        extraBadge.id = QStringLiteral("Thermal-Test");
        extraBadge.label = QStringLiteral("Thermal-Test");
        extraBadge.isAuto = false;
        extraBadge.category = QStringLiteral("manual");

        const QList<TagBadge> badges = {autoBadge, manualBadge, extraBadge};
        const QPalette pal = QApplication::palette();
        const QFont baseFont = QApplication::font();

        // 1. TagRenderer::paintBadges renders chips and 3D bevels onto QImage
        {
            QImage img(220, 30, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            TagRenderer::LayoutOptions opts;
            opts.maxRows = 1;
            opts.marginX = 4;
            opts.centerVertically = true;
            const auto res = TagRenderer::paintBadges(&p, badges, img.rect(), baseFont, pal, opts);
            p.end();

            QVERIFY(!res.chips.isEmpty());
            const QRect firstRect = res.chips.first().rect;
            const SemanticStyle st = TagRenderer::styleFor(autoBadge, pal);
            QCOMPARE(img.pixelColor(firstRect.left(), firstRect.top()), st.bevelLight);
            QCOMPARE(img.pixelColor(firstRect.right(), firstRect.bottom()), st.bevelDark);
        }

        // 2. TagChipWidget (auto non-removable & manual removable)
        {
            TagChipWidget autoChip(autoBadge, false);
            QVERIFY(autoChip.findChildren<QToolButton*>().isEmpty());
            QVERIFY(autoChip.sizeHint().width() >= TagRenderer::kMinChipWidth);
            autoChip.resize(autoChip.sizeHint());
            QImage autoImg(autoChip.size(), QImage::Format_ARGB32_Premultiplied);
            autoImg.fill(Qt::transparent);
            autoChip.render(&autoImg);
            const SemanticStyle st = TagRenderer::styleFor(autoBadge, autoChip.palette());
            QCOMPARE(autoImg.pixelColor(0, 0), st.bevelLight);

            TagChipWidget manualChip(manualBadge, true);
            const auto btns = manualChip.findChildren<QToolButton*>();
            QCOMPARE(btns.size(), 1);
            QCOMPARE(btns.first()->text(), QStringLiteral("×"));
            QCOMPARE(btns.first()->size(), QSize(14, 14));
            QSignalSpy rmSpy(&manualChip, &TagChipWidget::removeRequested);
            btns.first()->click();
            QCOMPARE(rmSpy.count(), 1);

            manualChip.resize(manualChip.sizeHint());
            QImage manImg(manualChip.size(), QImage::Format_ARGB32_Premultiplied);
            manImg.fill(Qt::transparent);
            manualChip.render(&manImg);
            const SemanticStyle mst = TagRenderer::styleFor(manualBadge, manualChip.palette());
            QCOMPARE(manImg.pixelColor(0, 0), mst.bevelLight);
        }

        // 3. TagBadgeStripWidget heightForWidth, tooltip, and offscreen render
        {
            TagBadgeStripWidget strip(badges);
            QVERIFY(strip.hasHeightForWidth());
            QVERIFY(!strip.toolTip().isEmpty());
            QCOMPARE(strip.toolTip(), TagRenderer::buildTooltip(badges));
            const int narrowH = strip.heightForWidth(110);
            const int wideH = strip.heightForWidth(500);
            QVERIFY(narrowH > wideH);

            strip.resize(110, narrowH);
            QImage stripImg(strip.size(), QImage::Format_ARGB32_Premultiplied);
            stripImg.fill(Qt::transparent);
            strip.render(&stripImg);
            const SemanticStyle st = TagRenderer::styleFor(autoBadge, strip.palette());
            QCOMPARE(stripImg.pixelColor(0, 0), st.bevelLight);
        }

        // 4. TagPillDelegate sizeHint & offscreen paint
        {
            QTableWidget table(1, 1);
            auto* del = new TagPillDelegate(&table);
            table.setItemDelegateForColumn(0, del);
            auto* item = new QTableWidgetItem();
            TagPillDelegate::setBadges(item, badges);
            table.setItem(0, 0, item);

            QStyleOptionViewItem opt;
            opt.font = baseFont;
            opt.palette = pal;
            opt.rect = QRect(0, 0, 260, 28);
            const QModelIndex idx = table.model()->index(0, 0);
            const QSize hint = del->sizeHint(opt, idx);
            QCOMPARE(hint.width(), TagRenderer::measureSingleRow(badges, baseFont).width());

            QImage delImg(opt.rect.size(), QImage::Format_ARGB32_Premultiplied);
            delImg.fill(Qt::white);
            QPainter p(&delImg);
            del->paint(&p, opt, idx);
            p.end();

            const auto layout = TagRenderer::layoutBadges(badges, opt.rect, baseFont);
            QVERIFY(!layout.chips.isEmpty());
            const QRect firstRect = layout.chips.first().rect;
            const SemanticStyle st = TagRenderer::styleFor(autoBadge, pal);
            QCOMPARE(delImg.pixelColor(firstRect.left(), firstRect.top()), st.bevelLight);
        }
    }
};

QTEST_MAIN(TestTags)
#include "test_tags.moc"
