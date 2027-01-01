#pragma once

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace plm {

enum class ArtifactType {
    WorkItem,
    RequirementSpec,
    Requirement,
    TestSuite,
    TestCase,
    TestPlan,
    TestBuild,
    TestExecution,
    FmeaAnalysis,
    FmeaItem,
    FmeaMitigation,
    WikiPage,
    Milestone,
    Sprint,
    Baseline
};

inline QString artifactTypeToString(ArtifactType type) {
    switch (type) {
    case ArtifactType::WorkItem:        return QStringLiteral("work_item");
    case ArtifactType::RequirementSpec: return QStringLiteral("requirement_spec");
    case ArtifactType::Requirement:     return QStringLiteral("requirement");
    case ArtifactType::TestSuite:       return QStringLiteral("test_suite");
    case ArtifactType::TestCase:        return QStringLiteral("test_case");
    case ArtifactType::TestPlan:        return QStringLiteral("test_plan");
    case ArtifactType::TestBuild:       return QStringLiteral("test_build");
    case ArtifactType::TestExecution:   return QStringLiteral("test_execution");
    case ArtifactType::FmeaAnalysis:    return QStringLiteral("fmea_analysis");
    case ArtifactType::FmeaItem:        return QStringLiteral("fmea_item");
    case ArtifactType::FmeaMitigation:  return QStringLiteral("fmea_mitigation");
    case ArtifactType::WikiPage:        return QStringLiteral("wiki_page");
    case ArtifactType::Milestone:       return QStringLiteral("milestone");
    case ArtifactType::Sprint:          return QStringLiteral("sprint");
    case ArtifactType::Baseline:        return QStringLiteral("baseline");
    }
    return QStringLiteral("work_item");
}

inline ArtifactType artifactTypeFromString(const QString& s) {
    if (s == QLatin1String("requirement_spec")) return ArtifactType::RequirementSpec;
    if (s == QLatin1String("requirement"))      return ArtifactType::Requirement;
    if (s == QLatin1String("test_suite"))       return ArtifactType::TestSuite;
    if (s == QLatin1String("test_case"))        return ArtifactType::TestCase;
    if (s == QLatin1String("test_plan"))        return ArtifactType::TestPlan;
    if (s == QLatin1String("test_build"))       return ArtifactType::TestBuild;
    if (s == QLatin1String("test_execution"))   return ArtifactType::TestExecution;
    if (s == QLatin1String("fmea_analysis"))    return ArtifactType::FmeaAnalysis;
    if (s == QLatin1String("fmea_item"))        return ArtifactType::FmeaItem;
    if (s == QLatin1String("fmea_mitigation"))  return ArtifactType::FmeaMitigation;
    if (s == QLatin1String("wiki_page"))        return ArtifactType::WikiPage;
    if (s == QLatin1String("milestone"))        return ArtifactType::Milestone;
    if (s == QLatin1String("sprint"))           return ArtifactType::Sprint;
    if (s == QLatin1String("baseline"))         return ArtifactType::Baseline;
    return ArtifactType::WorkItem;
}

inline QString artifactTypeDisplayName(ArtifactType type) {
    switch (type) {
    case ArtifactType::WorkItem:        return QCoreApplication::translate("plm::Core", "Work Item / Task");
    case ArtifactType::RequirementSpec: return QCoreApplication::translate("plm::Core", "Requirement Suite");
    case ArtifactType::Requirement:     return QCoreApplication::translate("plm::Core", "Requirement");
    case ArtifactType::TestSuite:       return QCoreApplication::translate("plm::Core", "Test Suite");
    case ArtifactType::TestCase:        return QCoreApplication::translate("plm::Core", "Test Case");
    case ArtifactType::TestPlan:        return QCoreApplication::translate("plm::Core", "Test Plan");
    case ArtifactType::TestBuild:       return QCoreApplication::translate("plm::Core", "Test Build");
    case ArtifactType::TestExecution:   return QCoreApplication::translate("plm::Core", "Test Execution");
    case ArtifactType::FmeaAnalysis:    return QCoreApplication::translate("plm::Core", "FMEA Suite");
    case ArtifactType::FmeaItem:        return QCoreApplication::translate("plm::Core", "FMEA Item");
    case ArtifactType::FmeaMitigation:  return QCoreApplication::translate("plm::Core", "FMEA Mitigation");
    case ArtifactType::WikiPage:        return QCoreApplication::translate("plm::Core", "Wiki Page");
    case ArtifactType::Milestone:       return QCoreApplication::translate("plm::Core", "Milestone");
    case ArtifactType::Sprint:          return QCoreApplication::translate("plm::Core", "Sprint");
    case ArtifactType::Baseline:        return QCoreApplication::translate("plm::Core", "Baseline");
    }
    return QCoreApplication::translate("plm::Core", "Artifact");
}

inline QString formatArtifactDisplayId(const QString& rawId,
                                       ArtifactType type,
                                       const QString& projectDisplayLabel = {},
                                       const QString& projectPath = {}) {
    if (rawId.isEmpty()) {
        return rawId;
    }

    const int wikiPos = rawId.indexOf(QStringLiteral("WIKI:"));
    if (type != ArtifactType::WikiPage && wikiPos < 0) {
        return rawId;
    }

    QString pageSlug = (wikiPos >= 0) ? rawId.mid(wikiPos + 5) : rawId;
    if (pageSlug.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        pageSlug.chop(3);
    }

    QString code;
    const int openBracket = projectDisplayLabel.lastIndexOf(QLatin1Char('['));
    const int closeBracket = (openBracket >= 0)
        ? projectDisplayLabel.indexOf(QLatin1Char(']'), openBracket + 1)
        : -1;
    if (openBracket >= 0 && closeBracket > openBracket + 1) {
        code = projectDisplayLabel.mid(openBracket + 1, closeBracket - openBracket - 1).trimmed();
    } else {
        QString pathSource = projectPath.trimmed();
        if (pathSource.isEmpty() && wikiPos > 0) {
            pathSource = rawId.left(wikiPos);
            while (pathSource.endsWith(QLatin1Char('/')) || pathSource.endsWith(QLatin1Char('\\'))) {
                pathSource.chop(1);
            }
        }
        if (!pathSource.isEmpty()) {
            QString normalized = pathSource;
            normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
            const QStringList segments = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            for (int i = segments.size() - 1; i >= 0; --i) {
                if (segments[i].compare(QStringLiteral("subprojects"), Qt::CaseInsensitive) != 0) {
                    code = segments[i].toUpper().left(8);
                    break;
                }
            }
        }
    }

    if (!code.isEmpty()) {
        return QStringLiteral("%1-WIKI:%2").arg(code, pageSlug);
    }
    return QStringLiteral("WIKI:%1").arg(pageSlug);
}

inline QStringList standardLinkRelations() {
    return {
        QStringLiteral("implements"),
        QStringLiteral("verifies"),
        QStringLiteral("mitigates"),
        QStringLiteral("derives_from"),
        QStringLiteral("refines"),
        QStringLiteral("analyzes"),
        QStringLiteral("blocks"),
        QStringLiteral("depends_on"),
        QStringLiteral("affects"),
        QStringLiteral("resolves"),
        QStringLiteral("relates_to")
    };
}

// Strict engineering traceability matrix: only semantically valid relations per source type
inline QStringList allowedLinkRelationsFor(ArtifactType source) {
    switch (source) {
    case ArtifactType::Requirement:
        return {
            QStringLiteral("derives_from"),
            QStringLiteral("refines"),
            QStringLiteral("verified_by"),
            QStringLiteral("implemented_by"),
            QStringLiteral("mitigated_by"),
            QStringLiteral("mitigates"),
            QStringLiteral("relates_to")
        };
    case ArtifactType::WorkItem:
        return {
            QStringLiteral("implements"),
            QStringLiteral("affects"),
            QStringLiteral("resolves"),
            QStringLiteral("blocks"),
            QStringLiteral("depends_on"),
            QStringLiteral("verified_by"),
            QStringLiteral("relates_to")
        };
    case ArtifactType::TestCase:
        return {
            QStringLiteral("verifies"),
            QStringLiteral("tests"),
            QStringLiteral("relates_to")
        };
    case ArtifactType::TestBuild:
        return {
            QStringLiteral("verified_by"),
            QStringLiteral("relates_to")
        };
    case ArtifactType::Sprint:
        return {
            QStringLiteral("relates_to")
        };
    case ArtifactType::FmeaItem:
        return {
            QStringLiteral("analyzes"),
            QStringLiteral("mitigated_by"),
            QStringLiteral("verified_by"),
            QStringLiteral("relates_to")
        };
    case ArtifactType::FmeaMitigation:
        return {
            QStringLiteral("mitigates"),
            QStringLiteral("implemented_by"),
            QStringLiteral("verified_by"),
            QStringLiteral("implements"),
            QStringLiteral("derives_from"),
            QStringLiteral("relates_to")
        };
    default:
        return {QStringLiteral("relates_to")};
    }
}

// Strict allowed target artifact types for a given (sourceType, relation) pair
inline QList<ArtifactType> allowedTargetTypesFor(ArtifactType source, const QString& relation) {
    if (relation == QLatin1String("implements")) {
        if (source == ArtifactType::WorkItem) {
            return {ArtifactType::Requirement, ArtifactType::FmeaMitigation};
        }
        return {ArtifactType::Requirement};
    }
    if (relation == QLatin1String("affects")) {
        return {
            ArtifactType::Requirement,
            ArtifactType::FmeaItem,
            ArtifactType::FmeaMitigation,
            ArtifactType::TestCase,
            ArtifactType::WorkItem,
            ArtifactType::TestBuild
        };
    }
    if (relation == QLatin1String("resolves")) {
        return {ArtifactType::WorkItem};
    }
    if (relation == QLatin1String("verifies")) {
        return {ArtifactType::Requirement, ArtifactType::FmeaMitigation};
    }
    if (relation == QLatin1String("derives_from") || relation == QLatin1String("refines") ||
        relation == QLatin1String("analyzes")) {
        return {ArtifactType::Requirement};
    }
    if (relation == QLatin1String("verified_by")) {
        return {ArtifactType::TestCase};
    }
    if (relation == QLatin1String("implemented_by") || relation == QLatin1String("blocks") ||
        relation == QLatin1String("depends_on")) {
        return {ArtifactType::WorkItem};
    }
    if (relation == QLatin1String("mitigates")) {
        return {ArtifactType::FmeaItem};
    }
    if (relation == QLatin1String("mitigated_by")) {
        if (source == ArtifactType::Requirement) {
            return {ArtifactType::FmeaItem, ArtifactType::FmeaMitigation, ArtifactType::Requirement};
        }
        return {ArtifactType::FmeaMitigation, ArtifactType::Requirement};
    }
    if (relation == QLatin1String("tests")) {
        return {ArtifactType::WorkItem, ArtifactType::FmeaItem, ArtifactType::FmeaMitigation};
    }
    // relates_to: same-domain or adjacent engineering artifacts
    switch (source) {
    case ArtifactType::Requirement:
        return {ArtifactType::Requirement, ArtifactType::FmeaItem, ArtifactType::FmeaMitigation};
    case ArtifactType::WorkItem:
        return {ArtifactType::WorkItem, ArtifactType::Requirement, ArtifactType::TestCase, ArtifactType::TestBuild, ArtifactType::FmeaItem, ArtifactType::FmeaMitigation};
    case ArtifactType::TestCase:
        return {ArtifactType::Requirement, ArtifactType::WorkItem, ArtifactType::TestBuild, ArtifactType::FmeaItem, ArtifactType::FmeaMitigation};
    case ArtifactType::TestBuild:
        return {ArtifactType::TestBuild, ArtifactType::TestCase, ArtifactType::WorkItem, ArtifactType::Requirement, ArtifactType::FmeaItem, ArtifactType::FmeaMitigation};
    case ArtifactType::FmeaItem:
        return {ArtifactType::Requirement, ArtifactType::WorkItem, ArtifactType::TestCase, ArtifactType::FmeaMitigation};
    case ArtifactType::FmeaMitigation:
        return {ArtifactType::FmeaItem, ArtifactType::Requirement, ArtifactType::WorkItem, ArtifactType::TestCase, ArtifactType::FmeaMitigation};
    default:
        return {ArtifactType::Requirement, ArtifactType::WorkItem, ArtifactType::TestCase, ArtifactType::TestBuild, ArtifactType::FmeaItem, ArtifactType::FmeaMitigation};
    }
}

struct ArtifactLink {
    QString targetId;
    QString relation = QStringLiteral("relates_to");
    QString targetVersion;     // Target version at link creation / last suspect clear
    QString targetHash;        // Semantic SHA-256 of target at link creation / last clear
    QString suspectClearedAt;  // ISO-8601 timestamp of last suspect review
    QString suspectClearedBy;  // Engineer who reviewed and cleared suspect flag
};

struct AttachmentRef {
    QString id;
    QString name;
    QString mode = QStringLiteral("managed"); // "managed" (copied) or "reference" (relative path)
    QString path;                              // Relative to project root (or repo root)
    QString sha256;
    qint64 sizeBytes = 0;
    QString description;
    QString addedAt;
};

struct CommentEntry {
    QString author;
    QString timestamp; // ISO-8601
    QString body;
};

struct AcceptanceCriterion {
    QString text;
    bool done = false;
};

struct WsjfScore {
    int businessValue = 1;
    int timeCriticality = 1;
    int riskReduction = 1;
    int jobSize = 1;

    double value() const {
        const int denom = jobSize > 0 ? jobSize : 1;
        return static_cast<double>(businessValue + timeCriticality + riskReduction) /
               static_cast<double>(denom);
    }
};

struct IndexedLinkRecord {
    QString sourceId;
    QString sourceProject;
    QString sourceTitle;
    ArtifactType sourceType = ArtifactType::WorkItem;
    QString sourceStatus;
    QString sourceVersion;
    QString targetId;
    QString targetProject;
    QString targetTitle;
    ArtifactType targetType = ArtifactType::WorkItem;
    QString targetStatus;
    QString relation;
    QString recordedVersion;
    QString recordedHash;
    QString currentTargetVersion;
    QString currentTargetHash;
    QString suspectClearedAt;
    QString suspectClearedBy;
    bool suspect = false;
    bool broken = false;
};

struct FieldChange {
    QString field;
    QString oldValue;
    QString newValue;
};

struct ArtifactHistoryEntry {
    int revision = 1;
    QString timestamp;
    QString author;
    QString version;
    QString contentHash;
    QString previousHash;
    QString changeSummary;
    QList<FieldChange> changes;
};

struct SuspectDiffResult {
    QString targetId;
    QString recordedVersion;
    QString currentVersion;
    QString recordedHash;
    QString currentHash;
    bool exactBaselineFound = false;
    QList<ArtifactHistoryEntry> revisionsSinceLink;
    QList<FieldChange> netChanges;
};

struct ParseWarning {
    QString filePath;
    QString message;
};

struct IndexedArtifactSummary {
    QString id;
    QString projectPath; // Relative subproject path ("" for root)
    ArtifactType type = ArtifactType::WorkItem;
    QString subType;     // e.g. "Epic", "Bug", "DFMEA", "Functional"
    QString title;
    QString status;
    QString version;
    QString discipline;
    QString subsystem;
    QString contentHash;
    QString filePath;    // Relative to workspace root
    QString updatedAt;   // ISO-8601 last update timestamp
    int suspectLinkCount = 0;
    QString priority;
    QString owner;
};

} // namespace plm
