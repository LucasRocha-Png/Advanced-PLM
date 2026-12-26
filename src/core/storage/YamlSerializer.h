#pragma once

#include "core/model/CommonTypes.h"
#include "core/model/FmeaArtifacts.h"
#include "core/model/LifecycleArtifacts.h"
#include "core/model/ProjectConfig.h"
#include "core/model/Requirement.h"
#include "core/model/TestArtifacts.h"
#include "core/model/WikiPage.h"
#include "core/model/WorkItem.h"

#include <QString>
#include <optional>

namespace plm {

class YamlSerializer {
public:
    // Project Config
    static QString toYaml(const ProjectConfig& cfg);
    static std::optional<ProjectConfig> projectConfigFromYaml(const QString& yaml);

    // Lifecycle, Milestones, Baselines
    static QString toYaml(const LifecycleConfig& cfg);
    static std::optional<LifecycleConfig> lifecycleConfigFromYaml(const QString& yaml);

    static QString toYaml(const LifecyclePhase& phase);
    static std::optional<LifecyclePhase> lifecyclePhaseFromYaml(const QString& yaml);

    static QString toYaml(const Milestone& ms);
    static std::optional<Milestone> milestoneFromYaml(const QString& yaml);

    static QString toYaml(const Sprint& sp);
    static std::optional<Sprint> sprintFromYaml(const QString& yaml);

    static QString toYaml(const Baseline& bl);
    static std::optional<Baseline> baselineFromYaml(const QString& yaml);

    // WorkItem (SAFe / IBM EWM)
    static QString toYaml(const WorkItem& item);
    static std::optional<WorkItem> workItemFromYaml(const QString& yaml);

    // Requirements (DOORS Next / TestLink / INCOSE)
    static QString toYaml(const RequirementSpec& spec);
    static std::optional<RequirementSpec> requirementSpecFromYaml(const QString& yaml);

    static QString toYaml(const Requirement& req);
    static std::optional<Requirement> requirementFromYaml(const QString& yaml);

    // Tests (ETM / TestLink)
    static QString toYaml(const TestSuite& suite);
    static std::optional<TestSuite> testSuiteFromYaml(const QString& yaml);

    static QString toYaml(const TestCase& tc);
    static std::optional<TestCase> testCaseFromYaml(const QString& yaml);

    static QString toYaml(const TestPlan& plan);
    static std::optional<TestPlan> testPlanFromYaml(const QString& yaml);

    static QString toYaml(const TestExecution& exec);
    static std::optional<TestExecution> testExecutionFromYaml(const QString& yaml);

    // FMEA (IBM ELM / AIAG-VDA)
    static QString toYaml(const FmeaAnalysis& analysis);
    static std::optional<FmeaAnalysis> fmeaAnalysisFromYaml(const QString& yaml);

    static QString toYaml(const FmeaItem& item);
    static std::optional<FmeaItem> fmeaItemFromYaml(const QString& yaml);

    // Semantic SHA-256 hashes (excludes links & updatedAt to avoid circular suspect triggers)
    static QString semanticHash(const WorkItem& item);
    static QString semanticHash(const RequirementSpec& spec);
    static QString semanticHash(const Requirement& req);
    static QString semanticHash(const TestSuite& suite);
    static QString semanticHash(const TestCase& tc);
    static QString semanticHash(const TestPlan& plan);
    static QString semanticHash(const TestExecution& exec);
    static QString semanticHash(const FmeaAnalysis& analysis);
    static QString semanticHash(const FmeaItem& item);
    static QString semanticHashString(const QString& text);

    // Artifact History serialization
    static QString serializeHistory(const QList<ArtifactHistoryEntry>& entries);
    static QList<ArtifactHistoryEntry> deserializeHistory(const QString& yamlText);

    // Structured Field-Level Diffs (excludes createdAt, updatedAt, links, attachments)
    static QList<FieldChange> diffWorkItem(const WorkItem& before, const WorkItem& after);
    static QList<FieldChange> diffRequirement(const Requirement& before, const Requirement& after);
    static QList<FieldChange> diffTestCase(const TestCase& before, const TestCase& after);
    static QList<FieldChange> diffFmeaItem(const FmeaItem& before, const FmeaItem& after);
    static QList<FieldChange> diffWikiPage(const WikiPage& before, const WikiPage& after);
};

} // namespace plm
