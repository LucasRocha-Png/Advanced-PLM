#include "core/service/LifecycleService.h"
#include "core/index/SqliteIndex.h"
#include "core/storage/RepositoryManager.h"

#include <QCoreApplication>
#include <QDate>
#include <QHash>
#include <QMap>

namespace plm {

QStringList LifecycleService::availableTemplates() {
    return {
        QStringLiteral("nasa_se"),
        QStringLiteral("fsae"),
        QStringLiteral("evt_dvt_pvt"),
        QStringLiteral("v_model"),
        QStringLiteral("custom")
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

    if (templateName == QLatin1String("v_model")) {
        // ISO 26262 / ARP4754 7-phase V-Model (Left leg: Decomposition -> Bottom: Build -> Right leg: V&V)
        return {
            makePhase(QStringLiteral("phase-v1"), QStringLiteral("V1"), trCore("Item Definition & Concept"), 0,
                      trCore("Define system boundaries, operational scenarios, hazard analysis & risk assessment (HARA/FHA), and top-level safety goals."),
                      trCore("Capture operational concept, stakeholders, and safety goals in Wiki and initial Requirement Specifications."),
                      {trCore("Document Item Definition in Wiki"), trCore("Identify top-level Safety Goals")},
                      QStringLiteral("G1"), trCore("Concept & Safety Goals Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("entry"), trCore("System scope, interfaces, and regulatory standards identified"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Hazard analysis and top-level safety/functional goals approved"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("wiki.pages_min"), trCore("Documentation pages in Wiki (>= 1)"), 1}
                      }),
            makePhase(QStringLiteral("phase-v2"), QStringLiteral("V2"), trCore("System Requirements & Architecture"), 1,
                      trCore("Decompose stakeholder and safety goals into verifiable System Requirements (SyRS) and logical architecture."),
                      trCore("Assign ASIL/SIL safety levels, verification methods, and link system requirements to high-level system tests."),
                      {trCore("Approve System Requirements"), trCore("Freeze System Requirements Baseline")},
                      QStringLiteral("G2"), trCore("System Requirements & Architecture Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("System Requirements (SyRS) baselined with bidirectional traceability"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("System architectural interfaces (ICD) defined and agreed"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("requirements.approved_min"), trCore("Approved requirements (>= 1)"), 1}
                      }),
            makePhase(QStringLiteral("phase-v3"), QStringLiteral("V3"), trCore("Subsystem & HW/SW Design"), 2,
                      trCore("Allocate requirements to hardware and software subsystems, complete Design FMEA, and author verification test cases."),
                      trCore("Perform DFMEA/SFMEA for safety-critical elements and verify test coverage against allocated requirements."),
                      {trCore("Complete Design FMEA"), trCore("Author Subsystem Test Cases")},
                      QStringLiteral("G3"), trCore("Detailed Design & Safety Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Hardware and software architectural designs reviewed against requirements"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("DFMEA high Action Priority items mitigated with assigned actions"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("fmea.high_ap_mitigated"), trCore("High-priority FMEA items without mitigation (0 recommended)"), 0},
                          {QStringLiteral("R-2"), QStringLiteral("coverage.req_to_test_pct"), trCore("Requirements covered by Test Cases (>= 50%)"), 50}
                      }),
            makePhase(QStringLiteral("phase-v4"), QStringLiteral("V4"), trCore("Implementation & Unit Build"), 3,
                      trCore("Implement hardware schematics/PCBs, mechanical parts, and firmware/software modules; freeze design baseline."),
                      trCore("Clear all suspect links before freezing the implementation baseline and releasing units for verification."),
                      {trCore("Clear Suspect Links"), trCore("Freeze Implementation Baseline")},
                      QStringLiteral("G4"), trCore("Implementation & Design Freeze Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("All implementation artifacts under configuration control"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Unit and integration test procedures reviewed and approved"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("links.suspect_max"), trCore("Pending suspect links (0 recommended)"), 0},
                          {QStringLiteral("R-2"), QStringLiteral("coverage.req_to_test_pct"), trCore("Requirements covered by Test Cases (>= 80%)"), 80}
                      }),
            makePhase(QStringLiteral("phase-v5"), QStringLiteral("V5"), trCore("Component & Unit Verification"), 4,
                      trCore("Verify implemented hardware components and software units against detailed design specifications."),
                      trCore("Execute unit and bench test plans, record objective measurements, and file defects for any failures."),
                      {trCore("Execute Component/Unit Test Plans"), trCore("Log and triage verification defects")},
                      QStringLiteral("G5"), trCore("Unit Verification Gate"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Unit/component test executions recorded with evidence attached"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("tests.executed_min"), trCore("Recorded test executions (>= 1)"), 1}
                      }),
            makePhase(QStringLiteral("phase-v6"), QStringLiteral("V6"), trCore("System Integration & Qualification"), 5,
                      trCore("Integrate verified subsystems and execute system-level integration and qualification tests against SyRS."),
                      trCore("Confirm zero open critical/blocker defects and full end-to-end requirement verification coverage."),
                      {trCore("Execute System Qualification Test Plan"), trCore("Close critical/blocker defects")},
                      QStringLiteral("G6"), trCore("Integration & Qualification Gate"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("System integration tests executed on representative hardware/software build"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("All critical and safety-related defects resolved and re-verified"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("tests.executed_min"), trCore("Recorded test executions (>= 1)"), 1},
                          {QStringLiteral("R-2"), QStringLiteral("tasks.open_blocker_bugs_max"), trCore("Open critical/blocker defects (0 recommended)"), 0}
                      }),
            makePhase(QStringLiteral("phase-v7"), QStringLiteral("V7"), trCore("Safety Validation & Production Release"), 6,
                      trCore("Validate system against top-level safety goals and operational needs, compile the safety case, and authorize release."),
                      trCore("Verify zero suspect links, archive the Release Baseline, and record sign-off minutes in the Wiki."),
                      {trCore("Compile Safety Case & Traceability Report"), trCore("Freeze Release Baseline")},
                      QStringLiteral("G7"), trCore("Release & Safety Case Sign-Off"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Traceability matrix complete with zero unresolved suspect links"), false, {}, {}, {}},
                          {QStringLiteral("CHK-2"), QStringLiteral("exit"), trCore("Safety validation report and release baseline archived"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("links.suspect_max"), trCore("Pending suspect links (0 recommended)"), 0},
                          {QStringLiteral("R-2"), QStringLiteral("tasks.open_blocker_bugs_max"), trCore("Open critical/blocker defects (0 recommended)"), 0}
                      })
        };
    }

    if (templateName == QLatin1String("custom")) {
        // Minimal 3-phase editable starter lifecycle
        return {
            makePhase(QStringLiteral("phase-custom-1"), QStringLiteral("Stage 1"), trCore("Initiation & Scope"), 0,
                      trCore("Establish project scope, initial documentation, and core requirements."),
                      trCore("Tailor this phase's checklist, objective, and readiness criteria to match your team's workflow."),
                      {trCore("Document project overview and scope"), trCore("Define initial requirements")},
                      QStringLiteral("Gate 1"), trCore("Scope & Kickoff Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Project scope and key milestones agreed"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("wiki.pages_min"), trCore("Documentation pages in Wiki (>= 1)"), 1}
                      }),
            makePhase(QStringLiteral("phase-custom-2"), QStringLiteral("Stage 2"), trCore("Design & Execution"), 1,
                      trCore("Execute engineering design, risk mitigation, and iterative build work."),
                      trCore("Track tasks across sprints, refine requirements, and capture risks in FMEA."),
                      {trCore("Approve key requirements"), trCore("Review open risks and tasks")},
                      QStringLiteral("Gate 2"), trCore("Design & Readiness Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Core design artifacts reviewed and ready for verification"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("requirements.approved_min"), trCore("Approved requirements (>= 1)"), 1}
                      }),
            makePhase(QStringLiteral("phase-custom-3"), QStringLiteral("Stage 3"), trCore("Verification & Release"), 2,
                      trCore("Verify deliverables against requirements, close critical issues, and archive release baseline."),
                      trCore("Run verification tests, resolve blocker defects, and freeze a final baseline."),
                      {trCore("Execute verification tests"), trCore("Freeze Release Baseline")},
                      QStringLiteral("Gate 3"), trCore("Release & Closeout Review"),
                      {
                          {QStringLiteral("CHK-1"), QStringLiteral("exit"), trCore("Verification evidence complete and release baseline frozen"), false, {}, {}, {}}
                      },
                      {
                          {QStringLiteral("R-1"), QStringLiteral("tasks.open_blocker_bugs_max"), trCore("Open critical/blocker defects (0 recommended)"), 0}
                      })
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

QString LifecycleService::generateGateMinutesMarkdown(const LifecyclePhase& phase,
                                                      const QList<ReadinessResult>& readiness,
                                                      const SqliteIndex& index,
                                                      const QString& projectPath) {
    auto escPipe = [](QString s) {
        s.replace(QLatin1Char('|'), QStringLiteral("\\|"));
        s.replace(QLatin1Char('\n'), QLatin1Char(' '));
        return s.trimmed();
    };

    const QString gateCode = phase.gateReview.gateCode.isEmpty() ? phase.code : phase.gateReview.gateCode;
    const QString gateTitle = phase.gateReview.title.isEmpty() ? phase.name : phase.gateReview.title;
    const QString reviewDate = phase.gateReview.reviewDate.isEmpty()
        ? QDate::currentDate().toString(Qt::ISODate)
        : phase.gateReview.reviewDate;
    const QString reviewers = phase.gateReview.reviewers.isEmpty()
        ? QStringLiteral("TBD")
        : phase.gateReview.reviewers.join(QStringLiteral(", "));
    const QString scopeLabel = projectPath.isEmpty() ? QStringLiteral("Root Workspace") : projectPath;

    QString md;
    md += QStringLiteral("# Gate Review Minutes: %1 — %2\n\n").arg(gateCode, gateTitle);

    // Gate metadata table
    md += QStringLiteral("## Gate Metadata\n\n");
    md += QStringLiteral("| Field | Value |\n");
    md += QStringLiteral("| --- | --- |\n");
    md += QStringLiteral("| **Phase** | %1 — %2 (`%3`) |\n").arg(escPipe(phase.code), escPipe(phase.name), escPipe(phase.id));
    md += QStringLiteral("| **Gate** | %1 — %2 |\n").arg(escPipe(gateCode), escPipe(gateTitle));
    md += QStringLiteral("| **Status** | %1 |\n").arg(escPipe(phase.gateReview.status));
    md += QStringLiteral("| **Review Date** | %1 |\n").arg(escPipe(reviewDate));
    md += QStringLiteral("| **Reviewers** | %1 |\n").arg(escPipe(reviewers));
    md += QStringLiteral("| **Scope** | `%1` |\n").arg(escPipe(scopeLabel));
    md += QStringLiteral("| **Generated At** | %1 |\n\n").arg(RepositoryManager::currentIsoTimestamp());

    if (!phase.objective.isEmpty()) {
        md += QStringLiteral("## Phase Objective\n\n%1\n\n").arg(phase.objective);
    }

    // Readiness checklist table
    md += QStringLiteral("## Readiness Evaluation\n\n");
    if (readiness.isEmpty()) {
        md += QStringLiteral("_No automated readiness rules configured for this phase._\n\n");
    } else {
        int metCount = 0;
        for (const auto& r : readiness) {
            if (r.met) ++metCount;
        }
        md += QStringLiteral("Passed **%1 / %2** readiness checks.\n\n").arg(metCount).arg(readiness.size());
        md += QStringLiteral("| Rule | Metric | Actual | Threshold | Result | Detail |\n");
        md += QStringLiteral("| --- | --- | ---: | ---: | --- | --- |\n");
        for (const auto& r : readiness) {
            md += QStringLiteral("| %1 | `%2` | %3 | %4 | %5 | %6 |\n")
                      .arg(escPipe(r.label.isEmpty() ? r.ruleId : r.label),
                           escPipe(r.metric))
                      .arg(r.actualValue)
                      .arg(r.threshold)
                      .arg(r.met ? QStringLiteral("PASS") : QStringLiteral("FAIL"),
                           escPipe(r.detail));
        }
        md += QLatin1Char('\n');
    }

    // Entry / Exit Checklist table
    md += QStringLiteral("## Phase Checklist\n\n");
    if (phase.checklist.isEmpty()) {
        md += QStringLiteral("_No checklist items defined for this phase._\n\n");
    } else {
        md += QStringLiteral("| ID | Category | Item | Done | Owner | Evidence | Notes |\n");
        md += QStringLiteral("| --- | --- | --- | --- | --- | --- | --- |\n");
        for (const auto& item : phase.checklist) {
            const QString evidence = item.evidenceArtifactId.trimmed().isEmpty()
                ? QStringLiteral("—")
                : QStringLiteral("[[%1]]").arg(item.evidenceArtifactId.trimmed());
            md += QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 |\n")
                      .arg(escPipe(item.id),
                           escPipe(item.category),
                           escPipe(item.text),
                           item.checked ? QStringLiteral("[x]") : QStringLiteral("[ ]"),
                           escPipe(item.owner.isEmpty() ? QStringLiteral("—") : item.owner),
                           evidence,
                           escPipe(item.notes.isEmpty() ? QStringLiteral("—") : item.notes));
        }
        md += QLatin1Char('\n');
    }

    // Live Requirement / Test / FMEA summary from SqliteIndex
    const int reqTotal = index.countArtifactsByTypeAndStatus(projectPath, ArtifactType::Requirement);
    const int reqApproved = index.countArtifactsByTypeAndStatus(
        projectPath, ArtifactType::Requirement,
        {QStringLiteral("Approved"), QStringLiteral("Implemented"), QStringLiteral("Verified")});
    const int reqCoveragePct = index.requirementTestCoveragePercent(projectPath);

    const int tcTotal = index.countArtifactsByTypeAndStatus(projectPath, ArtifactType::TestCase);
    const int texExecuted = index.countArtifactsByTypeAndStatus(
        projectPath, ArtifactType::TestExecution,
        {QStringLiteral("Pass"), QStringLiteral("Fail"), QStringLiteral("Blocked"), QStringLiteral("ConditionalPass")});
    const int texPassed = index.countArtifactsByTypeAndStatus(
        projectPath, ArtifactType::TestExecution, {QStringLiteral("Pass")});
    const int texFailed = index.countArtifactsByTypeAndStatus(
        projectPath, ArtifactType::TestExecution, {QStringLiteral("Fail")});

    const int fmeaTotal = index.countArtifactsByTypeAndStatus(projectPath, ArtifactType::FmeaItem);
    const int fmeaHighUnmitigated = index.countUnmitigatedHighApFmea(projectPath);
    const int fmeaMitTotal = index.countArtifactsByTypeAndStatus(projectPath, ArtifactType::FmeaMitigation);
    const int fmeaMitVerified = index.countArtifactsByTypeAndStatus(
        projectPath, ArtifactType::FmeaMitigation, {QStringLiteral("Verified")});
    const int openBlockerBugs = index.countOpenBlockerBugs(projectPath);
    const int suspectLinks = index.totalSuspectLinkCount();

    md += QStringLiteral("## Live Engineering Summary\n\n");
    md += QStringLiteral("| Domain | Metric | Value |\n");
    md += QStringLiteral("| --- | --- | --- |\n");
    md += QStringLiteral("| **Requirements** | Approved / Total | %1 / %2 |\n").arg(reqApproved).arg(reqTotal);
    md += QStringLiteral("| **Requirements** | Test Case Coverage | %1% |\n").arg(reqCoveragePct);
    md += QStringLiteral("| **Verification & Testing** | Test Cases | %1 |\n").arg(tcTotal);
    md += QStringLiteral("| **Verification & Testing** | Executions (Pass / Fail / Total) | %1 / %2 / %3 |\n")
              .arg(texPassed).arg(texFailed).arg(texExecuted);
    md += QStringLiteral("| **Risk / FMEA** | Unmitigated High-AP / Total FMEA Items | %1 / %2 |\n")
              .arg(fmeaHighUnmitigated).arg(fmeaTotal);
    md += QStringLiteral("| **Risk / FMEA** | Verified / Total FMEA Mitigations | %1 / %2 |\n")
              .arg(fmeaMitVerified).arg(fmeaMitTotal);
    md += QStringLiteral("| **Quality & Traceability** | Open Critical/Blocker Defects | %1 |\n").arg(openBlockerBugs);
    md += QStringLiteral("| **Quality & Traceability** | Pending Suspect Links | %1 |\n\n").arg(suspectLinks);

    // Key referenced artifacts with [[ID]] links
    const auto allArts = index.allArtifacts();
    QList<IndexedArtifactSummary> scopedArts;
    const QString subPrefix = projectPath.isEmpty() ? QString() : (projectPath + QLatin1Char('/'));
    for (const auto& a : allArts) {
        if (!projectPath.isEmpty() && a.projectPath != projectPath && !a.projectPath.startsWith(subPrefix)) {
            continue;
        }
        if (a.type == ArtifactType::Requirement ||
            a.type == ArtifactType::TestCase ||
            a.type == ArtifactType::FmeaItem ||
            a.type == ArtifactType::FmeaMitigation ||
            a.type == ArtifactType::WorkItem) {
            scopedArts.append(a);
        }
    }

    if (!scopedArts.isEmpty()) {
        md += QStringLiteral("## Referenced Engineering Artifacts\n\n");
        const int maxPerSection = 15;
        auto emitArtifactSection = [&](const QString& heading, ArtifactType type) {
            QStringList lines;
            int count = 0;
            for (const auto& a : scopedArts) {
                if (a.type != type) continue;
                ++count;
                if (lines.size() < maxPerSection) {
                    lines.append(QStringLiteral("- [[%1]] — %2 (`%3`, v%4)")
                                     .arg(a.id, a.title, a.status, a.version));
                }
            }
            if (!lines.isEmpty()) {
                md += QStringLiteral("### %1 (%2)\n\n").arg(heading).arg(count);
                md += lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
                if (count > maxPerSection) {
                    md += QStringLiteral("- _...and %1 more_\n").arg(count - maxPerSection);
                }
                md += QLatin1Char('\n');
            }
        };
        emitArtifactSection(QStringLiteral("Requirements"), ArtifactType::Requirement);
        emitArtifactSection(QStringLiteral("Test Cases"), ArtifactType::TestCase);
        emitArtifactSection(QStringLiteral("FMEA Items"), ArtifactType::FmeaItem);
        emitArtifactSection(QStringLiteral("FMEA Mitigations"), ArtifactType::FmeaMitigation);
        emitArtifactSection(QStringLiteral("Work Items"), ArtifactType::WorkItem);
    }

    // Suspect links callout with [[ID]] links if any exist
    const auto allSuspect = index.allSuspectLinks();
    if (!allSuspect.isEmpty()) {
        md += QStringLiteral("## Pending Suspect Links\n\n");
        for (const auto& lk : allSuspect) {
            md += QStringLiteral("- [[%1]] `%2` [[%3]] (recorded v%4 -> current v%5)\n")
                      .arg(lk.sourceId, lk.relation, lk.targetId, lk.recordedVersion, lk.currentTargetVersion);
        }
        md += QLatin1Char('\n');
    }

    md += QStringLiteral("## Decision, Waivers & Action Items\n\n");
    if (!phase.gateReview.waiverNotes.trimmed().isEmpty()) {
        md += QStringLiteral("**Waiver Notes:** %1\n\n").arg(phase.gateReview.waiverNotes.trimmed());
    }
    md += QStringLiteral("- **Gate Decision:** %1\n").arg(phase.gateReview.status);
    md += QStringLiteral("- **Follow-up Actions:** _Record owner, due date, and linked `[[TASK-ID]]` items._\n");

    return md;
}

Baseline LifecycleService::createBaselineSnapshot(const QString& id,
                                                  const QString& name,
                                                  const QString& description,
                                                  const QString& createdBy,
                                                  const QString& phaseId,
                                                  const QString& milestoneId,
                                                  const SqliteIndex& index,
                                                  const QString& projectPathFilter,
                                                  bool includeSubprojects) {
    Baseline bl;
    bl.id = id;
    bl.name = name;
    bl.description = description;
    bl.createdAt = RepositoryManager::currentIsoTimestamp();
    bl.createdBy = createdBy;
    bl.phaseId = phaseId;
    bl.milestoneId = milestoneId;

    // Precompute link counts per artifact (both outgoing and incoming links)
    QHash<QString, int> linkCounts;
    for (const auto& lk : index.allLinks()) {
        if (!lk.sourceId.isEmpty()) {
            linkCounts[lk.sourceId] += 1;
        }
        if (!lk.targetId.isEmpty() && lk.targetId != lk.sourceId) {
            linkCounts[lk.targetId] += 1;
        }
    }

    const auto arts = index.allArtifacts();
    const QString subPrefix = projectPathFilter.isEmpty()
        ? QString()
        : (projectPathFilter + QLatin1Char('/'));

    for (const auto& a : arts) {
        if (a.type == ArtifactType::Baseline || a.type == ArtifactType::Milestone) continue;
        if (includeSubprojects) {
            if (!projectPathFilter.isEmpty() &&
                a.projectPath != projectPathFilter &&
                !a.projectPath.startsWith(subPrefix)) {
                continue;
            }
        } else {
            if (a.projectPath != projectPathFilter) {
                continue;
            }
        }

        BaselineEntry e;
        e.artifactId = a.id;
        e.projectPath = a.projectPath;
        e.artifactType = artifactTypeToString(a.type);
        e.title = a.title;
        e.version = a.version;
        e.status = a.status;
        e.contentSha256 = a.contentHash;
        e.priority = a.priority;
        e.owner = a.owner;
        e.linkCount = linkCounts.value(a.id, 0);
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
            QStringList changed;
            if (oldE.title != newE.title)                 changed.append(QStringLiteral("title"));
            if (oldE.status != newE.status)               changed.append(QStringLiteral("status"));
            if (oldE.version != newE.version)             changed.append(QStringLiteral("version"));
            if (oldE.priority != newE.priority)           changed.append(QStringLiteral("priority"));
            if (oldE.owner != newE.owner)                 changed.append(QStringLiteral("owner"));
            if (oldE.contentSha256 != newE.contentSha256) changed.append(QStringLiteral("contentHash"));
            if (oldE.linkCount != newE.linkCount)         changed.append(QStringLiteral("linkCount"));

            if (!changed.isEmpty()) {
                BaselineDiffItem item;
                item.artifactId = it.key();
                item.artifactType = newE.artifactType;
                item.title = newE.title;
                item.changeType = QStringLiteral("Modified");
                item.oldVersion = oldE.version;
                item.newVersion = newE.version;
                item.oldStatus = oldE.status;
                item.newStatus = newE.status;
                item.changedFields = changed;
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
                                                          const QString& projectPathFilter,
                                                          bool includeSubprojects) {
    Baseline current = createBaselineSnapshot(
        QStringLiteral("CURRENT"),
        QCoreApplication::translate("plm::Core", "Current State"),
        {}, {}, {}, {}, index, projectPathFilter, includeSubprojects);
    return diffBaselines(base, current);
}

} // namespace plm
