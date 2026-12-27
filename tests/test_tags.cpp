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

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDate>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStringListModel>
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

        // 3. FmeaItem: Overdue, Due Soon, High Risk AP/RPN, Unassigned
        {
            FmeaItem fOver;
            fOver.actionStatus = QStringLiteral("Open");
            fOver.targetDate = QStringLiteral("2026-06-10");
            fOver.severity = 9;
            fOver.occurrence = 5;
            fOver.detection = 4; // RPN = 180 >= 100 & AP = High
            fOver.actionOwner.clear();
            const auto bOver = AutoTagEngine::evaluateFmeaItem(fOver, cfg, true, false, today);
            QVERIFY(hasBadgeId(bOver, "overdue"));
            QVERIFY(hasBadgeId(bOver, "high_risk"));
            QVERIFY(hasBadgeId(bOver, "unassigned"));

            FmeaItem fSoon;
            fSoon.actionStatus = QStringLiteral("InProgress");
            fSoon.targetDate = QStringLiteral("2026-06-17");
            fSoon.severity = 2;
            fSoon.occurrence = 2;
            fSoon.detection = 2; // RPN = 8, AP = Low
            fSoon.actionOwner = QStringLiteral("carol");
            fSoon.updatedAt = QStringLiteral("2026-06-15");
            const auto bSoon = AutoTagEngine::evaluateFmeaItem(fSoon, cfg, true, false, today);
            QVERIFY(hasBadgeId(bSoon, "due_soon"));
            QVERIFY(!hasBadgeId(bSoon, "high_risk"));
            QVERIFY(!hasBadgeId(bSoon, "unassigned"));

            fOver.actionStatus = QStringLiteral("Completed");
            const auto bComp = AutoTagEngine::evaluateFmeaItem(fOver, cfg, true, false, today);
            QVERIFY(!hasBadgeId(bComp, "overdue"));
            QVERIFY(!hasBadgeId(bComp, "high_risk"));
            QVERIFY(!hasBadgeId(bComp, "unassigned"));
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

        // 2. Milestone with tags & empty tags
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
};

QTEST_MAIN(TestTags)
#include "test_tags.moc"
