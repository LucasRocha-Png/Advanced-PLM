#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace plm {

enum class SchemaFieldKind {
    LineEdit,
    ComboBox,
    TextEdit
};

struct ArtifactFieldDef {
    QString key;
    QString label;
    SchemaFieldKind kind = SchemaFieldKind::LineEdit;
    QString placeholder;
    QStringList options;
    QString tooltip;
};

struct WorkItemTypeProfile {
    QString canonicalType; // Epic, Feature, Story, Task, Defect, ChangeRequest
    QString idCode;        // EPIC, FEAT, STORY, TASK, DEF, CR
    QString displayName;
    QString guidance;
    QString primaryTabTitle;
    QString summaryLabel;
    QString summaryPlaceholder;
    QString parentLabel;
    QString descriptionTitle;
    QString descriptionPlaceholder;
    QString checklistTitle;
    QString checklistCaption;
    QString notesLabel;
    QString notesPlaceholder;
    QStringList preferredParentTypes;
    QStringList recommendedStatuses;
};

struct FmeaTypeProfile {
    QString fmeaType; // DFMEA, PFMEA, SFMEA, UFMEA, SWFMEA
    QString guidance;
    QString componentLabel;
    QString componentPlaceholder;
    QString functionLabel;
    QString functionPlaceholder;
    QString failureModePlaceholder;
    QString localEffectLabel;
    QString localEffectPlaceholder;
    QString systemEffectLabel;
    QString systemEffectPlaceholder;
    QString endUserEffectLabel;
    QString endUserEffectPlaceholder;
    QString causePlaceholder;
    QString mechanismPlaceholder;
    QList<ArtifactFieldDef> extraFields;
};

// Normalize legacy/SAFe/ALM aliases to canonical work item types:
// PortfolioEpic -> Epic, Capability -> Feature, Enabler -> Story,
// Bug -> Defect, ECR/ECO -> ChangeRequest.
QString normalizeWorkItemType(const QString& code);

WorkItemTypeProfile workItemProfile(const QString& typeCode);

// Requirement category-specific engineering attributes (INCOSE / ISO 29148 / Polarion / Jama)
QString requirementCategoryGuidance(const QString& reqType);
QList<ArtifactFieldDef> requirementCategoryFields(const QString& reqType);

// FMEA methodology-specific profiles (DFMEA / PFMEA / SFMEA / UFMEA / SWFMEA)
FmeaTypeProfile fmeaTypeProfile(const QString& fmeaType);

// Test Case execution-method-specific attributes (IBM ETM / Polarion QA / NI TestStand)
QString testCaseExecutionGuidance(const QString& execType);
QList<ArtifactFieldDef> testCaseExecutionFields(const QString& execType);

// Lookup human-readable label for a dynamic typeField key (fallback: formatted key)
QString schemaFieldLabel(const QList<ArtifactFieldDef>& defs, const QString& key);
QString requirementTypeFieldLabel(const QString& reqType, const QString& key);
QString fmeaTypeFieldLabel(const QString& key);
QString testCaseTypeFieldLabel(const QString& execType, const QString& key);

} // namespace plm
