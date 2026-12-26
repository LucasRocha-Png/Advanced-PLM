#include "core/service/LifecycleService.h"
#include "core/index/SqliteIndex.h"
#include "core/storage/RepositoryManager.h"

#include <QCoreApplication>
#include <QMap>

namespace plm {

QStringList LifecycleService::availableTemplates() {
    return {
        QStringLiteral("nasa_se"),
        QStringLiteral("fsae"),
        QStringLiteral("evt_dvt_pvt")
    };
}

static LifecyclePhase makePhase(const QString& id,
                                const QString& code,
                                const QString& name,
                                int order,
                                const QString& objective,
                                const QString& guidance,
                                const QStringList& actions,
                                const QString& gateCode,
                                const QString& gateTitle,
                                const QList<PhaseChecklistItem>& checks,
                                const QList<ReadinessRule>& rules) {
    LifecyclePhase p;
    p.id = id;
    p.code = code;
    p.name = name;
    p.order = order;
    p.objective = objective;
    p.guidanceNotes = guidance;
    p.recommendedActions = actions;
    p.gateReview.gateCode = gateCode;
    p.gateReview.title = gateTitle;
    p.checklist = checks;
    p.readinessRules = rules;
    return p;
}

QList<LifecyclePhase> LifecycleService::createTemplatePhases(const QString& templateName) {
    const auto trCore = [](const char* s) { return QCoreApplication::translate("plm::Core", s); };

    if (templateName == QLatin1String("fsae")) {
        return {
            makePhase(QStringLiteral("phase-pre-a"), QStringLiteral("Stage 1"), trCore("Concept & Goals"), 0,
                      trCore("Define overall system goals (mass, performance, reliability, budget) and review applicable regulations."),
                      trCore("Document lessons learned from prior iterations in the Wiki, establish high-level targets per subsystem, and capture major initiatives."),
                      {trCore("Document project goals in Wiki"), trCore("Create top-level initiatives per subsystem")},
                      QStringLiteral("Gate 1"), trCore("Concept Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("entry"), trCore("Applicable regulations and constraints collected and attached"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Target mass, power, and schedule milestones agreed across subsystems"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("wiki.pages_min"), trCore("Documentation pages in Wiki (>= 1)"), 1}
                      }),
            makePhase(QStringLiteral("phase-a"), QStringLiteral("Stage 2"), trCore("Requirements & Architecture"), 1,
                      trCore("Translate technical rules, safety constraints, and user needs into verifiable requirements and system architecture."),
                      trCore("Create Requirement Specifications for regulations and critical subsystems, defining clear acceptance thresholds and verification methods."),
                      {trCore("Create Requirement Specifications"), trCore("Approve safety and primary functional requirements")},
                      QStringLiteral("Gate 2"), trCore("Requirements Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Critical safety and compliance rules captured as traceable Requirements"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Initial requirements baseline snapshot frozen"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("requirements.approved_min"), trCore("Approved requirements (>= 1)"), 1}
                      }),
            makePhase(QStringLiteral("phase-b"), QStringLiteral("Stage 3"), trCore("Preliminary Design & Risk Analysis"), 2,
                      trCore("Develop subsystem architectures, preliminary calculations/simulations, and initial Failure Mode Analysis (FMEA)."),
                      trCore("Link potential failure modes to critical requirements and design preliminary test cases to verify high-risk areas."),
                      {trCore("Create Design Failure Analysis (FMEA)"), trCore("Link Test Cases to Requirements")},
                      QStringLiteral("Gate 3"), trCore("Preliminary Design Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Mechanical, electrical, and software interfaces reviewed across subprojects"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Preliminary FMEA reviewed by subsystem leads"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("fmea.high_ap_mitigated"), trCore("High-priority FMEA items without mitigation action (0 recommended)"), 0},
                          {QStringLiteral("R-2"), QStringLiteral("coverage.req_to_test_pct"), trCore("Requirements covered by Test Cases (>= 50%)"), 50}
                      }),
            makePhase(QStringLiteral("phase-c"), QStringLiteral("Stage 4"), trCore("Detailed Design & Manufacturing Release"), 3,
                      trCore("Finalize CAD drawings, schematics/PCBs, software design, complete FMEA mitigations, and release for manufacturing."),
                      trCore("Review and clear any suspect traceability links before freezing the design baseline."),
                      {trCore("Review and clear Suspect Links"), trCore("Create Design Freeze Baseline")},
                      QStringLiteral("Gate 4"), trCore("Critical Design Review (Design Freeze)"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Manufacturing files, schematics, and BOM attached or referenced"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Bench and system Test Plans approved"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("links.suspect_max"), trCore("Pending suspect links (0 recommended)"), 0},
                          {QStringLiteral("R-2"), QStringLiteral("coverage.req_to_test_pct"), trCore("Requirements covered by Test Cases (>= 80%)"), 80}
                      }),
            makePhase(QStringLiteral("phase-d"), QStringLiteral("Stage 5"), trCore("Assembly, Integration & Testing"), 4,
                      trCore("Assemble subsystems, run bench and field/track Test Plans against specific builds, and resolve defects."),
                      trCore("Record test executions with measured values and attach evidence logs; open linked Defects whenever a test fails."),
                      {trCore("Execute Test Plans on target build"), trCore("Resolve critical open defects")},
                      QStringLiteral("Gate 5"), trCore("Test & Inspection Readiness Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Pre-operation safety and compliance inspection completed"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("tests.executed_min"), trCore("Recorded test executions (>= 1)"), 1},
                          {QStringLiteral("R-2"), QStringLiteral("tasks.open_blocker_bugs_max"), trCore("Open critical/blocker defects (0 recommended)"), 0}
                      }),
            makePhase(QStringLiteral("phase-e"), QStringLiteral("Stage 6"), trCore("Field Operation & Deployment"), 5,
                      trCore("Operate the system in its target environment or event while tracking field issues and configuration changes."),
                      trCore("Log any operational anomaly as a Defect linked to the active hardware/software build."),
                      {trCore("Record operational results in Wiki")},
                      QStringLiteral("Gate 6"), trCore("Operational Readiness Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Engineering documentation and verification evidence ready"), false, {}, {}, {}}
                      },
                      {}),
            makePhase(QStringLiteral("phase-f"), QStringLiteral("Stage 7"), trCore("Closeout & Lessons Learned"), 6,
                      trCore("Capture lessons learned, archive final baseline snapshot, and prepare recommendations for the next generation."),
                      trCore("Write a structured post-project retrospective in the Wiki and freeze the final archive Baseline."),
                      {trCore("Document Lessons Learned in Wiki"), trCore("Freeze Final Archive Baseline")},
                      QStringLiteral("Gate 7"), trCore("Closeout Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Retrospective documented and repository tagged in Git"), false, {}, {}, {}}
                      },
                      {})
        };
    }

    if (templateName == QLatin1String("evt_dvt_pvt")) {
        return {
            makePhase(QStringLiteral("phase-concept"), QStringLiteral("Stage 1"), trCore("Product Definition & Requirements"), 0,
                      trCore("Define product scope, hardware/software requirements, and initial system architecture."),
                      trCore("Capture functional, safety, and interface requirements with measurable acceptance criteria."),
                      {trCore("Create Requirement Specifications")},
                      QStringLiteral("Gate 1"), trCore("Requirements Review"),
                      {{QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Core requirements reviewed and approved"), false, {}, {}, {}}},
                      {{QStringLiteral("R-1"), QStringLiteral("requirements.approved_min"), trCore("Approved requirements (>= 1)"), 1}}),
            makePhase(QStringLiteral("phase-evt"), QStringLiteral("Stage 2"), trCore("Engineering Prototype Validation"), 1,
                      trCore("Verify core technical feasibility on first engineering prototypes and perform initial FMEA."),
                      trCore("Run functional bench tests on prototype units and log failures as traceable Defects."),
                      {trCore("Create Design FMEA"), trCore("Execute prototype bench tests")},
                      QStringLiteral("Gate 2"), trCore("Prototype Exit Review"),
                      {{QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Primary functions verified on engineering prototype"), false, {}, {}, {}}},
                      {{QStringLiteral("R-1"), QStringLiteral("fmea.high_ap_mitigated"), trCore("High-priority FMEA items without mitigation (0 recommended)"), 0}}),
            makePhase(QStringLiteral("phase-dvt"), QStringLiteral("Stage 3"), trCore("Design Validation"), 2,
                      trCore("Validate frozen design against environmental, reliability, safety, and regulatory requirements."),
                      trCore("Ensure full requirement test coverage and zero suspect links prior to pilot production."),
                      {trCore("Freeze Design Validation Baseline"), trCore("Execute qualification test plan")},
                      QStringLiteral("Gate 3"), trCore("Design Validation Exit Review"),
                      {{QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Environmental, safety, and compliance tests passed"), false, {}, {}, {}}},
                      {{QStringLiteral("R-1"), QStringLiteral("links.suspect_max"), trCore("Pending suspect links (0 recommended)"), 0},
                       {QStringLiteral("R-2"), QStringLiteral("tasks.open_blocker_bugs_max"), trCore("Open critical/blocker defects (0)"), 0}}),
            makePhase(QStringLiteral("phase-pvt"), QStringLiteral("Stage 4"), trCore("Production Validation & Release"), 3,
                      trCore("Validate manufacturing assembly process (Process FMEA), quality checks, and release to production."),
                      trCore("Finalize Process FMEA and end-of-line test procedures."),
                      {trCore("Complete Process FMEA"), trCore("Freeze Production Baseline")},
                      QStringLiteral("Gate 4"), trCore("Production Readiness Review"),
                      {{QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Pilot production batch verified without critical defects"), false, {}, {}, {}}},
                      {{QStringLiteral("R-1"), QStringLiteral("tests.executed_min"), trCore("Recorded test executions (>= 1)"), 1}})
        };
    }

    // Default: 7-Phase Systems Engineering Lifecycle
    return {
        makePhase(QStringLiteral("phase-pre-a"), QStringLiteral("Pre-A"), trCore("Concept Studies"), 0,
                  trCore("Explore feasible concepts, clarify stakeholder needs, and evaluate initial technical feasibility."),
                  trCore("Document the operational concept in the Wiki and capture high-level objectives before committing to a specific design."),
                  {trCore("Document operational concept in Wiki"), trCore("Create top-level project initiatives")},
                  QStringLiteral("MCR"), trCore("Concept Review"),
                  {
                      {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Stakeholder needs and operational concept documented"), false, {}, {}, {}},
                      {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Candidate architectures compared for feasibility and risk"), false, {}, {}, {}}
                  },
                  {
                      {QStringLiteral("R-1"), QStringLiteral("wiki.pages_min"), trCore("Initial documentation in Wiki (>= 1 page)"), 1}
                  }),
        makePhase(QStringLiteral("phase-a"), QStringLiteral("Phase A"), trCore("Requirements & Architecture Definition"), 1,
                  trCore("Establish verifiable system requirements, baseline architecture, and initial risk/failure identification."),
                  trCore("Write clear, testable requirements with explicit verification methods and freeze an initial requirements baseline."),
                  {trCore("Create System Requirements"), trCore("Create Requirements Baseline")},
                  QStringLiteral("SRR"), trCore("System Requirements Review"),
                  {
                      {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Requirements reviewed for clarity, consistency, and verifiability"), false, {}, {}, {}},
                      {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Verification approach defined for critical requirements"), false, {}, {}, {}}
                  },
                  {
                      {QStringLiteral("R-1"), QStringLiteral("requirements.approved_min"), trCore("Approved requirements (>= 1)"), 1}
                  }),
        makePhase(QStringLiteral("phase-b"), QStringLiteral("Phase B"), trCore("Preliminary Design"), 2,
                  trCore("Allocate requirements to subprojects/subsystems, complete preliminary design, and run initial FMEA."),
                  trCore("Decompose system requirements into subprojects, identify high-severity failure modes, and draft verification test cases."),
                  {trCore("Create Design FMEA"), trCore("Link Test Cases to Requirements")},
                  QStringLiteral("PDR"), trCore("Preliminary Design Review"),
                  {
                      {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Preliminary design satisfies requirements with acceptable margins"), false, {}, {}, {}},
                      {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Interfaces between subprojects defined and agreed"), false, {}, {}, {}}
                  },
                  {
                      {QStringLiteral("R-1"), QStringLiteral("fmea.high_ap_mitigated"), trCore("High-priority FMEA items without mitigation action (0 recommended)"), 0},
                      {QStringLiteral("R-2"), QStringLiteral("coverage.req_to_test_pct"), trCore("Requirements covered by Test Cases (>= 50%)"), 50}
                  }),
        makePhase(QStringLiteral("phase-c"), QStringLiteral("Phase C"), trCore("Detailed Design & Fabrication"), 3,
                  trCore("Complete detailed hardware/software design, freeze configuration, build units, and finalize test procedures."),
                  trCore("Resolve all suspect traceability links, complete FMEA mitigations, and freeze the Detailed Design Baseline."),
                  {trCore("Clear all Suspect Links"), trCore("Freeze Critical Design Baseline")},
                  QStringLiteral("CDR"), trCore("Critical Design Review"),
                  {
                      {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Detailed design schematics, CAD, and source code under version control"), false, {}, {}, {}},
                      {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Step-by-step test procedures and required equipment approved"), false, {}, {}, {}}
                  },
                  {
                      {QStringLiteral("R-1"), QStringLiteral("links.suspect_max"), trCore("Pending suspect links (0 recommended)"), 0},
                      {QStringLiteral("R-2"), QStringLiteral("coverage.req_to_test_pct"), trCore("Requirements covered by Test Cases (>= 80%)"), 80}
                  }),
        makePhase(QStringLiteral("phase-d"), QStringLiteral("Phase D"), trCore("Integration, Verification & Validation"), 4,
                  trCore("Integrate subsystems, execute Test Plans against specific builds/serial numbers, and close defects."),
                  trCore("Execute assigned test cases in Test Plans, attach test logs/measurements, and resolve critical defects."),
                  {trCore("Execute Test Plans"), trCore("Close critical/blocker defects")},
                  QStringLiteral("TRR"), trCore("Test & Operational Readiness Review"),
                  {
                      {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("All mandatory requirements verified with recorded execution evidence"), false, {}, {}, {}}
                  },
                  {
                      {QStringLiteral("R-1"), QStringLiteral("tests.executed_min"), trCore("Recorded test executions (>= 1)"), 1},
                      {QStringLiteral("R-2"), QStringLiteral("tasks.open_blocker_bugs_max"), trCore("Open critical/blocker defects (0 recommended)"), 0}
                  }),
        makePhase(QStringLiteral("phase-e"), QStringLiteral("Phase E"), trCore("Operations & Sustainment"), 5,
                  trCore("Operate the delivered system, monitor field performance, and manage controlled engineering changes."),
                  trCore("Track operational defects and use Change Requests when modifying baselined requirements."),
                  {trCore("Log operational issues or change requests")},
                  QStringLiteral("ORR"), trCore("Operational Review"),
                  {
                      {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("System operating nominally with active issue tracking"), false, {}, {}, {}}
                  },
                  {}),
        makePhase(QStringLiteral("phase-f"), QStringLiteral("Phase F"), trCore("Closeout"), 6,
                  trCore("Archive final project records, baselines, and lessons learned."),
                  trCore("Summarize engineering lessons learned in the Wiki and freeze a final archival baseline."),
                  {trCore("Document Lessons Learned in Wiki"), trCore("Freeze Final Baseline")},
                  QStringLiteral("CR"), trCore("Closeout Review"),
                  {
                      {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Lessons learned and verification records archived"), false, {}, {}, {}}
                  },
                  {})
    };
}

QList<ReadinessResult> LifecycleService::evaluateReadiness(const LifecyclePhase& phase,
                                                           const SqliteIndex& index,
                                                           const QString& projectPath) {
    const auto trCore = [](const char* s) { return QCoreApplication::translate("plm::Core", s); };
    QList<ReadinessResult> out;
    for (const auto& rule : phase.readinessRules) {
        ReadinessResult r;
        r.ruleId = rule.id;
        r.label = rule.label;
        r.metric = rule.metric;
        r.threshold = rule.threshold;

        if (rule.metric == QLatin1String("requirements.approved_min")) {
            r.actualValue = index.countArtifactsByTypeAndStatus(
                projectPath, ArtifactType::Requirement,
                {QStringLiteral("Approved"), QStringLiteral("Implemented"), QStringLiteral("Verified")});
            r.met = r.actualValue >= rule.threshold;
            r.detail = trCore("%1 approved (recommended >= %2)").arg(r.actualValue).arg(rule.threshold);
        } else if (rule.metric == QLatin1String("wiki.pages_min")) {
            r.actualValue = index.countArtifactsByTypeAndStatus(projectPath, ArtifactType::WikiPage);
            r.met = r.actualValue >= rule.threshold;
            r.detail = trCore("%1 Wiki page(s) found").arg(r.actualValue);
        } else if (rule.metric == QLatin1String("fmea.high_ap_mitigated")) {
            r.actualValue = index.countUnmitigatedHighApFmea(projectPath);
            r.met = r.actualValue <= rule.threshold;
            r.detail = trCore("%1 high-priority FMEA item(s) without mitigation").arg(r.actualValue);
        } else if (rule.metric == QLatin1String("coverage.req_to_test_pct")) {
            r.actualValue = index.requirementTestCoveragePercent(projectPath);
            r.met = r.actualValue >= rule.threshold;
            r.detail = trCore("Current coverage: %1% (target: %2%)").arg(r.actualValue).arg(rule.threshold);
        } else if (rule.metric == QLatin1String("links.suspect_max")) {
            r.actualValue = index.totalSuspectLinkCount();
            r.met = r.actualValue <= rule.threshold;
            r.detail = trCore("%1 suspect link(s) across workspace").arg(r.actualValue);
        } else if (rule.metric == QLatin1String("tests.executed_min")) {
            r.actualValue = index.countArtifactsByTypeAndStatus(
                projectPath, ArtifactType::TestExecution,
                {QStringLiteral("Pass"), QStringLiteral("Fail"), QStringLiteral("Blocked"), QStringLiteral("ConditionalPass")});
            r.met = r.actualValue >= rule.threshold;
            r.detail = trCore("%1 recorded test execution(s)").arg(r.actualValue);
        } else if (rule.metric == QLatin1String("tasks.open_blocker_bugs_max")) {
            r.actualValue = index.countOpenBlockerBugs(projectPath);
            r.met = r.actualValue <= rule.threshold;
            r.detail = trCore("%1 open critical/blocker defect(s)").arg(r.actualValue);
        } else {
            r.met = true;
            r.detail = trCore("Custom advisory check");
        }
        out.append(r);
    }
    return out;
}

Baseline LifecycleService::createBaselineSnapshot(const QString& id,
                                                  const QString& name,
                                                  const QString& description,
                                                  const QString& createdBy,
                                                  const QString& phaseId,
                                                  const QString& milestoneId,
                                                  const SqliteIndex& index,
                                                  const QString& projectPathFilter) {
    Baseline bl;
    bl.id = id;
    bl.name = name;
    bl.description = description;
    bl.createdAt = RepositoryManager::currentIsoTimestamp();
    bl.createdBy = createdBy;
    bl.phaseId = phaseId;
    bl.milestoneId = milestoneId;

    const auto arts = index.allArtifacts();
    for (const auto& a : arts) {
        if (a.type == ArtifactType::Baseline || a.type == ArtifactType::Milestone) continue;
        if (!projectPathFilter.isEmpty() &&
            a.projectPath != projectPathFilter &&
            !a.projectPath.startsWith(projectPathFilter + QLatin1Char('/'))) {
            continue;
        }
        BaselineEntry e;
        e.artifactId = a.id;
        e.projectPath = a.projectPath;
        e.artifactType = artifactTypeToString(a.type);
        e.title = a.title;
        e.version = a.version;
        e.status = a.status;
        e.contentSha256 = a.contentHash;
        bl.entries.append(e);
    }
    return bl;
}

BaselineDiff LifecycleService::diffBaselines(const Baseline& base, const Baseline& target) {
    BaselineDiff diff;
    diff.baseLabel = QStringLiteral("%1 (%2)").arg(base.id, base.name);
    diff.targetLabel = QStringLiteral("%1 (%2)").arg(target.id, target.name);

    QMap<QString, BaselineEntry> baseMap;
    for (const auto& e : base.entries) baseMap.insert(e.artifactId, e);

    QMap<QString, BaselineEntry> targetMap;
    for (const auto& e : target.entries) targetMap.insert(e.artifactId, e);

    for (auto it = targetMap.cbegin(); it != targetMap.cend(); ++it) {
        if (!baseMap.contains(it.key())) {
            BaselineDiffItem item;
            item.artifactId = it.key();
            item.artifactType = it.value().artifactType;
            item.title = it.value().title;
            item.changeType = QStringLiteral("Added");
            item.newVersion = it.value().version;
            item.newStatus = it.value().status;
            diff.items.append(item);
        } else {
            const auto& oldE = baseMap.value(it.key());
            const auto& newE = it.value();
            if (oldE.version != newE.version || oldE.contentSha256 != newE.contentSha256 || oldE.status != newE.status) {
                BaselineDiffItem item;
                item.artifactId = it.key();
                item.artifactType = newE.artifactType;
                item.title = newE.title;
                item.changeType = QStringLiteral("Modified");
                item.oldVersion = oldE.version;
                item.newVersion = newE.version;
                item.oldStatus = oldE.status;
                item.newStatus = newE.status;
                diff.items.append(item);
            } else {
                ++diff.unchangedCount;
            }
        }
    }

    for (auto it = baseMap.cbegin(); it != baseMap.cend(); ++it) {
        if (!targetMap.contains(it.key())) {
            BaselineDiffItem item;
            item.artifactId = it.key();
            item.artifactType = it.value().artifactType;
            item.title = it.value().title;
            item.changeType = QStringLiteral("Removed");
            item.oldVersion = it.value().version;
            item.oldStatus = it.value().status;
            diff.items.append(item);
        }
    }
    return diff;
}

BaselineDiff LifecycleService::diffBaselineAgainstCurrent(const Baseline& base,
                                                          const SqliteIndex& index,
                                                          const QString& projectPathFilter) {
    Baseline current = createBaselineSnapshot(
        QStringLiteral("CURRENT"),
        QCoreApplication::translate("plm::Core", "Current State"),
        {}, {}, {}, {}, index, projectPathFilter);
    return diffBaselines(base, current);
}

} // namespace plm
